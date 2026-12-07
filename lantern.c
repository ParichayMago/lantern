/*
 * lantern - a small engine for old-style text adventures.
 *
 * It reads a story file describing rooms, exits and objects, then lets the
 * player walk around, look at things, pick them up and drop them, and do
 * whatever else the story's own actions allow. README.md describes the
 * story file format.
 */

#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#define DEFAULT_WIDTH 76 /* columns to wrap text to when not on a terminal */
#define MAX_WORDS 16 /* most words the player may type in one command */
#define CARRIED (-1) /* an object's room when the player is holding it */
#define NOWHERE (-2) /* an object's room when it is not in the game */
#define LIGHT "lit"  /* a thing the story says this word of gives light */

enum { DIR_COUNT = 10 };

static const struct {
    const char *name;
    const char *abbrev;
} directions[DIR_COUNT] = {
    {"north", "n"},      {"south", "s"},      {"east", "e"},
    {"west", "w"},       {"northeast", "ne"}, {"northwest", "nw"},
    {"southeast", "se"}, {"southwest", "sw"}, {"up", "u"},
    {"down", "d"},
};

/*
 * Something a story says is so, as in "gate is raised" or "crank is on
 * post". An action's "if:" lines test statements and its "then:" lines make
 * them true. A statement is either about a fact, which is a word the story
 * makes up for a room or a thing, or about where a thing is.
 */
typedef struct {
    char *text; /* as written in the story file */
    int line;
    bool negated;     /* it says "is not" */
    int fact;         /* index of the fact it is about, or -1 */
    int thing;        /* otherwise, the object whose place it is about */
    int room;         /* that place: a room, CARRIED or NOWHERE ... */
    int holder;       /* ... or the scenery the thing is on, else -1 */
    const char *prep; /* "on" or "in", as the story wrote it */
} Statement;

/*
 * A "desc if ...:" or "north if ...:" line: the description to use, or the
 * room an exit leads to, while a statement holds. A "holds:" line is kept
 * the same way: the kinds of thing a container takes, while its statement
 * holds or, if when.text is NULL, always.
 */
typedef struct {
    Statement when;
    char *text; /* the description, the id of the room, or the kinds */
    int to;     /* for an exit, the index of that room */
} Variant;

typedef struct {
    char *target;  /* id of the room the exit leads to, NULL if no exit */
    char *refusal; /* what to say when there is no exit, NULL for the usual */
    int line;
    int to; /* index of that room, -1 if no exit */
    Variant *variants; /* exits that are only there while something is so */
    int variant_count;
} Exit;

typedef struct {
    char *id, *name, *desc;
    int line;
    char *dark; /* what to print when the room is dark; NULL if it never is */
    int dark_line;
    char *is; /* "is:" value: words that are so of it from the start */
    int is_line;
    Variant *variants;
    int variant_count;
    Exit exits[DIR_COUNT];
} Room;

typedef struct {
    char *id, *name, *desc;
    int line;
    char *words;  /* extra words the player may call it by, or NULL */
    char *untouched; /* how it appears in its room until taken, or NULL */
    bool moved;      /* the player has carried it at some time */
    bool scenery; /* part of its room: can be examined but not taken */
    char *where;  /* "in:" value: room ids, "inventory", "nowhere"; or NULL */
    int home;     /* index of the room above it in the story file, or -1 */
    int where_line;
    int room; /* index of the room it is in now, CARRIED or NOWHERE */
    int *also;        /* the other rooms scenery is in, if it is in several */
    int also_count;
    char *is; /* "is:" value: words that are so of it from the start */
    int is_line;
    Variant *takes; /* "holds:" lines, which make scenery a container */
    int take_count;
    int start; /* index of the scenery it starts in, else -1 */
    int holder;       /* index of the scenery it is on or in, else -1 */
    const char *prep; /* "on" or "in" that scenery */
    Variant *variants;
    int variant_count;
} Object;

/* A word the story makes up for a room or a thing, as in "gate is raised". */
typedef struct {
    char *subject, *word;
    int room, thing; /* the room and the thing with that id, -1 if none */
    bool on;         /* it is true now */
    bool made;       /* some action's "then:" line makes it true */
} Fact;

/*
 * An "action:" block: a command the story adds, such as "turn crank" or
 * "put crank on post", with what the player reads and what changes.
 */
typedef struct {
    char *command; /* as written after "action:" */
    int line;
    char **verbs; /* the verbs the player may use for it: "turn", "put out" */
    int verb_count;
    unsigned preps;  /* the joining words allowed, one bit each; 0 if none */
    char *ids[2];    /* ids of the thing or two things it is done to */
    int things[2];   /* their indices; things[1] is -1 if there is only one */
    Statement *needs; /* "if:" lines, which must all hold */
    int need_count;
    Statement *changes; /* "then:" lines */
    int change_count;
    char *text;
    bool faulty; /* its "action:" line was wrong, and has been reported */
} StoryAction;

/* The commands the engine carries out itself, and "pick" and "put". */
typedef enum {
    V_UNKNOWN, V_GO, V_LOOK, V_EXAMINE, V_TAKE, V_DROP, V_PICK, V_PUT,
    V_INVENTORY, V_HELP, V_QUIT
} Verb;

/* A word the player can type for one of those commands. */
typedef struct {
    const char *word;
    Verb verb;
} VerbWord;

static struct {
    char *title, *intro;
    char *start;
    int start_line;
    VerbWord *verbs; /* the words that "words for" lines add to the engine's */
    int verb_count;
    Room *rooms;
    int room_count;
    Object *objects;
    int object_count;
    Fact *facts;
    int fact_count;
    StoryAction *actions;
    int action_count;
} story;

static int here;     /* index of the room the player is in */
static int *matches; /* scratch space for find_objects, one per object */

/*
 * The thing the player last named, and the thing "it" stands for in the
 * command being carried out, which is the one named before that command:
 * in "unlock door with it" the door is named before "it" is looked for.
 * Each is -1 if there is none.
 */
static int named = -1, it = -1;

typedef void Action(int object);

/*
 * The "Which do you mean" question the player has just been asked: the
 * objects offered, and what to do with the one chosen. count is 0 when no
 * question is waiting for an answer.
 */
static struct {
    Action *action;
    int *choices;
    int count;
} question;

/* ---------------------------------------------------------------- helpers */

static void *xrealloc(void *p, size_t size)
{
    p = realloc(p, size ? size : 1);
    if (!p) {
        fputs("lantern: out of memory\n", stderr);
        exit(1);
    }
    return p;
}

static char *copy_string(const char *s)
{
    return strcpy(xrealloc(NULL, strlen(s) + 1), s);
}

/* Reads one line of any length, without its newline. NULL at end of file. */
static char *read_line(FILE *f)
{
    size_t size = 128, len = 0;
    char *line = xrealloc(NULL, size);
    int c;

    while ((c = fgetc(f)) != EOF && c != '\n') {
        if (len + 1 == size)
            line = xrealloc(line, size *= 2);
        line[len++] = (char)c;
    }
    if (c == EOF && len == 0) {
        free(line);
        return NULL;
    }
    line[len] = '\0';
    return line;
}

/* Removes white space from both ends of s, in place. */
static char *trim(char *s)
{
    char *end;

    while (isspace((unsigned char)*s))
        s++;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        end--;
    *end = '\0';
    return s;
}

/* Letters, digits, ' and - make up words; so do the bytes of UTF-8 text. */
static bool is_word_char(char c)
{
    unsigned char u = (unsigned char)c;

    return isalnum(u) || u >= 0x80 || u == '\'' || u == '-';
}

/* True if the len characters at text spell the lower-case word, in any case. */
static bool same_word(const char *word, const char *text, size_t len)
{
    size_t i;

    if (strlen(word) != len)
        return false;
    for (i = 0; i < len; i++)
        if (tolower((unsigned char)text[i]) != (unsigned char)word[i])
            return false;
    return true;
}

static bool is_article(const char *text, size_t len)
{
    return same_word("a", text, len) || same_word("an", text, len) ||
           same_word("the", text, len) || same_word("some", text, len);
}

/* Steps through the words of a piece of text. NULL when there are no more. */
static const char *next_word(const char **cursor, size_t *len)
{
    const char *p = *cursor;

    while (*p && !is_word_char(*p))
        p++;
    if (!*p)
        return NULL;
    *len = 0;
    while (is_word_char(p[*len]))
        (*len)++;
    *cursor = p + *len;
    return p;
}

static int find_direction(const char *word, bool allow_abbrev)
{
    int i;

    for (i = 0; i < DIR_COUNT; i++)
        if (strcmp(word, directions[i].name) == 0 ||
            (allow_abbrev && strcmp(word, directions[i].abbrev) == 0))
            return i;
    return -1;
}

/*
 * The words that join the two things of a command, as in "put crank on
 * post". Each row is one meaning: its first word, then other ways to say it.
 */
static const char *const prepositions[][3] = {
    {"on", "onto", "upon"},  {"in", "into", "inside"}, {"with", "using"},
    {"to"},                  {"at"},                   {"from", "off"},
    {"under", "beneath"},    {"over"},                 {"through"},
    {"behind"},
};

enum { PREP_COUNT = sizeof prepositions / sizeof prepositions[0] };

/* The row of prepositions a word is in, or -1 if it isn't one. */
static int find_preposition(const char *word)
{
    int i, j;

    for (i = 0; i < PREP_COUNT; i++)
        for (j = 0; j < 3 && prepositions[i][j]; j++)
            if (strcmp(word, prepositions[i][j]) == 0)
                return i;
    return -1;
}

/* The engine's own words for its commands. Each command's name is first. */
static const VerbWord own_verbs[] = {
    {"go", V_GO},           {"walk", V_GO},         {"look", V_LOOK},
    {"l", V_LOOK},          {"examine", V_EXAMINE}, {"x", V_EXAMINE},
    {"inspect", V_EXAMINE}, {"take", V_TAKE},       {"get", V_TAKE},
    {"grab", V_TAKE},       {"remove", V_TAKE},     {"drop", V_DROP},
    {"pick", V_PICK},       {"put", V_PUT},         {"inventory", V_INVENTORY},
    {"inv", V_INVENTORY},   {"i", V_INVENTORY},     {"help", V_HELP},
    {"quit", V_QUIT},       {"q", V_QUIT},
};

enum { OWN_VERB_COUNT = sizeof own_verbs / sizeof own_verbs[0] };

/* The command a word is for, in the engine's words or the story's. */
static Verb find_verb(const char *word)
{
    int i;

    for (i = 0; i < OWN_VERB_COUNT; i++)
        if (strcmp(word, own_verbs[i].word) == 0)
            return own_verbs[i].verb;
    for (i = 0; i < story.verb_count; i++)
        if (strcmp(word, story.verbs[i].word) == 0)
            return story.verbs[i].verb;
    return V_UNKNOWN;
}

static const char *verb_name(Verb verb)
{
    int i;

    for (i = 0; own_verbs[i].verb != verb; i++)
        ;
    return own_verbs[i].word;
}

/*
 * True if the word has a meaning of its own in what the player types,
 * other than as a verb: a direction, a joining word and the like.
 */
static bool is_reserved(const char *word)
{
    static const char *const others[] = {
        "all", "everything", "it", "and", "then", "around",
    };
    size_t i;

    for (i = 0; i < sizeof others / sizeof others[0]; i++)
        if (strcmp(word, others[i]) == 0)
            return true;
    return find_direction(word, true) >= 0 || find_preposition(word) >= 0 ||
           is_article(word, strlen(word));
}

static int find_room(const char *id)
{
    int i;

    for (i = 0; i < story.room_count; i++)
        if (strcmp(story.rooms[i].id, id) == 0)
            return i;
    return -1;
}

static int find_object_id(const char *id)
{
    int i;

    for (i = 0; i < story.object_count; i++)
        if (strcmp(story.objects[i].id, id) == 0)
            return i;
    return -1;
}

/* ----------------------------------------------------- loading the story */

typedef enum {
    K_UNKNOWN, K_TITLE, K_INTRO, K_START, K_ROOM, K_OBJECT, K_SCENERY, K_NAME,
    K_DESC, K_WORDS, K_UNTOUCHED, K_IN, K_ACTION, K_IF, K_THEN, K_TEXT,
    K_DARK, K_IS, K_HOLDS, K_EXIT, K_NO_EXIT, K_WORDS_FOR
} Key;

typedef struct {
    const char *path;
    int line;
    int errors;
    enum { TOP, IN_ROOM, IN_OBJECT, IN_ACTION } block;
    char **text;     /* the text an indented line would continue, if any */
    Key text_key;    /* which key that text belongs to */
    bool blank_seen; /* a blank line has come since that text's last line */
    bool after_bar;  /* that text's last line was a "|" line */
} Parser;

static void story_error(Parser *p, int line, const char *format, ...)
{
    va_list args;

    if (line > 0)
        fprintf(stderr, "%s:%d: ", p->path, line);
    else
        fprintf(stderr, "%s: ", p->path);
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    p->errors++;
}

/* The keys other than exits, in the order of the Key values. */
static const char *const key_names[] = {
    "", "title", "intro", "start", "room", "object", "scenery", "name",
    "desc", "words", "untouched", "in", "action", "if", "then", "text",
    "dark", "is", "holds"
};

/* What a key starts with if it gives a command more words. */
#define WORDS_FOR "words for"

static Key classify_key(const char *key, int *dir)
{
    int i;

    *dir = -1;
    for (i = 1; i < (int)(sizeof key_names / sizeof key_names[0]); i++)
        if (strcmp(key, key_names[i]) == 0)
            return (Key)i;
    if (strncmp(key, WORDS_FOR, strlen(WORDS_FOR)) == 0 &&
        (isspace((unsigned char)key[strlen(WORDS_FOR)]) ||
         !key[strlen(WORDS_FOR)]))
        return K_WORDS_FOR;
    *dir = find_direction(key, false);
    if (*dir >= 0)
        return K_EXIT;
    if (strncmp(key, "no", 2) == 0 && isspace((unsigned char)key[2])) {
        for (key += 3; isspace((unsigned char)*key); key++)
            ;
        *dir = find_direction(key, false);
    }
    return *dir >= 0 ? K_NO_EXIT : K_UNKNOWN;
}

/*
 * Splits "key: value" in place. A key may be followed by "if" and a
 * statement, as in "desc if gate is raised: ..."; *when is then set to the
 * statement and otherwise to NULL. Returns false if the line has no colon.
 */
static bool split_entry(char *line, char **key, char **when, char **value)
{
    char *colon = strchr(line, ':'), *c;

    if (!colon)
        return false;
    *colon = '\0';
    *key = trim(line);
    *when = NULL;
    for (c = *key; *c && !*when; c++) {
        if (isspace((unsigned char)c[0]) &&
            tolower((unsigned char)c[1]) == 'i' &&
            tolower((unsigned char)c[2]) == 'f' &&
            (isspace((unsigned char)c[3]) || !c[3])) {
            *c = '\0';
            *when = trim(c + 3);
        }
    }
    /* The statement keeps its capitals, because ids are told apart by them. */
    *key = trim(*key);
    for (c = *key; *c; c++)
        *c = (char)tolower((unsigned char)*c);
    *value = trim(colon + 1);
    return true;
}

static void start_text(Parser *p, char **field, Key key, const char *value)
{
    if (*field) {
        story_error(p, p->line, "\"%s:\" is given twice", key_names[key]);
        free(*field);
    }
    *field = copy_string(value);
    p->text = field;
    p->text_key = key;
}

/*
 * Adds an indented line to the text above it. Lines are joined with a
 * space, except that a blank line before this one starts a new paragraph
 * and a line starting with "|" is kept as a line of its own.
 */
static void continue_text(Parser *p, char *more)
{
    char *probe = copy_string(more), *key, *when, *value;
    const char *gap = " ";
    bool bar = more[0] == '|';
    bool breaks_allowed = p->text_key != K_NAME && p->text_key != K_WORDS;
    Key kind;
    int dir;
    size_t len;

    /*
     * An indented "north: hall" would silently become part of a description.
     * "Then if that fails: run" is only prose, though: no key but "desc",
     * "holds" and the exits takes an "if".
     */
    if (!bar && split_entry(probe, &key, &when, &value) &&
        (kind = classify_key(key, &dir)) != K_UNKNOWN &&
        (!when || kind == K_DESC || kind == K_EXIT || kind == K_HOLDS)) {
        story_error(p, p->line,
                    "this line starts with \"%s:\" but is indented, which "
                    "would make it part of the text above; remove the "
                    "indentation", key);
    } else if (!p->text) {
        story_error(p, p->line,
                    "an indented line continues the text above it, but "
                    "there is no text above this one");
    } else {
        if (bar)
            more += more[1] == ' ' ? 2 : 1;
        len = strlen(*p->text);
        if ((bar || p->blank_seen) && !breaks_allowed)
            story_error(p, p->line,
                        "\"%s:\" text cannot have a blank line or a \"|\" "
                        "line in it", key_names[p->text_key]);
        else if (len == 0)
            gap = "";
        else if (p->blank_seen)
            gap = "\n\n";
        else if (bar || p->after_bar)
            gap = "\n";
        *p->text = xrealloc(*p->text, len + strlen(gap) + strlen(more) + 1);
        sprintf(*p->text + len, "%s%s", gap, more);
        p->after_bar = bar;
    }
    p->blank_seen = false;
    free(probe);
}

static void add_room(Parser *p, const char *id)
{
    Room *room;
    int old = find_room(id);

    if (strpbrk(id, " \t"))
        story_error(p, p->line, "room id \"%s\" must be a single word", id);
    else if (strcmp(id, "inventory") == 0)
        story_error(p, p->line, "a room cannot have the id \"inventory\"; "
                    "that means the things the player is carrying");
    else if (old >= 0)
        story_error(p, p->line, "room \"%s\" is already defined on line %d",
                    id, story.rooms[old].line);

    story.rooms = xrealloc(
        story.rooms, ((size_t)story.room_count + 1) * sizeof *story.rooms);
    room = &story.rooms[story.room_count++];
    memset(room, 0, sizeof *room);
    room->id = copy_string(id);
    room->line = p->line;
    p->block = IN_ROOM;
}

static const char *kind_of(const Object *object)
{
    return object->scenery ? "scenery" : "object";
}

/* Objects and scenery are kept together and share their ids. */
static void add_object(Parser *p, const char *id, bool scenery)
{
    Object *object;
    int old = find_object_id(id);

    if (strpbrk(id, " \t"))
        story_error(p, p->line, "%s id \"%s\" must be a single word",
                    scenery ? "scenery" : "object", id);
    else if (old >= 0)
        story_error(p, p->line, "the id \"%s\" is already used by the %s on "
                    "line %d", id, kind_of(&story.objects[old]),
                    story.objects[old].line);

    story.objects = xrealloc(
        story.objects,
        ((size_t)story.object_count + 1) * sizeof *story.objects);
    object = &story.objects[story.object_count++];
    memset(object, 0, sizeof *object);
    object->id = copy_string(id);
    object->line = p->line;
    object->scenery = scenery;
    object->home = story.room_count - 1;
    object->holder = object->start = -1;
    p->block = IN_OBJECT;
}

/* Starts an action. Its "action:" line is made sense of by parse_action. */
static void add_action(Parser *p, const char *value)
{
    StoryAction *action;

    story.actions = xrealloc(
        story.actions,
        ((size_t)story.action_count + 1) * sizeof *story.actions);
    action = &story.actions[story.action_count++];
    memset(action, 0, sizeof *action);
    action->command = copy_string(value);
    action->line = p->line;
    action->things[0] = action->things[1] = -1;
    p->block = IN_ACTION;
}

/* Adds an "if:" or "then:" line to a list, to be made sense of later. */
static void add_statement(Parser *p, Statement **list, int *count,
                          const char *text)
{
    Statement *statement;

    *list = xrealloc(*list, ((size_t)*count + 1) * sizeof **list);
    statement = &(*list)[(*count)++];
    memset(statement, 0, sizeof *statement);
    statement->text = copy_string(text);
    statement->line = p->line;
}

/*
 * Adds a "desc if ...:" description to a room's or a thing's list, or a
 * "north if ...:" exit to a direction's.
 */
static Variant *add_variant(Parser *p, Variant **list, int *count,
                            const char *when, const char *value)
{
    Variant *variant;

    *list = xrealloc(*list, ((size_t)*count + 1) * sizeof **list);
    variant = &(*list)[(*count)++];
    memset(variant, 0, sizeof *variant);
    variant->when.text = when ? copy_string(when) : NULL;
    variant->when.line = p->line;
    variant->text = copy_string(value);
    return variant;
}

/* Reports an exit or "no" line that is not among a room's own lines. */
static void misplaced_exit(Parser *p, const char *key, const Object *object)
{
    if (p->block == IN_ACTION && story.room_count > 0)
        story_error(p, p->line, "\"%s:\" belongs to a room, but here it "
                    "comes under an action; move it up to the room's own "
                    "lines", key);
    else if (object && object->home >= 0)
        story_error(p, p->line, "\"%s:\" belongs to a room, but here it "
                    "comes under the %s \"%s\"; move it up to the room's own "
                    "lines, above the things in the room", key,
                    kind_of(object), object->id);
    else
        story_error(p, p->line, "\"%s:\" belongs to a room, so it must come "
                    "after a \"room:\" line", key);
}

/*
 * Makes sense of a line such as "words for examine: search, check", which
 * gives one of the engine's own commands more words for the player to type.
 */
static void add_verb_words(Parser *p, const char *key, const char *value)
{
    const char *command = key + strlen(WORDS_FOR), *word;
    Verb verb, meaning;
    size_t len, i;
    char *copy;

    while (isspace((unsigned char)*command))
        command++;
    verb = find_verb(command);
    if (!*command) {
        story_error(p, p->line, "\"" WORDS_FOR ":\" needs the command the "
                    "words are for, as in \"" WORDS_FOR " examine: search, "
                    "check\"");
        return;
    }
    if (verb == V_UNKNOWN || verb == V_PICK || verb == V_PUT) {
        story_error(p, p->line, "\"%s:\" is not for one of lantern's own "
                    "commands, which are go, look, examine, take, drop, "
                    "inventory, help and quit; a command the story adds can "
                    "list several verbs in its \"action:\" line, as in "
                    "\"action: climb/scale ladder\"", key);
        return;
    }
    while ((word = next_word(&value, &len)) != NULL) {
        copy = copy_string(word);
        copy[len] = '\0';
        for (i = 0; i < len; i++)
            copy[i] = (char)tolower((unsigned char)copy[i]);
        meaning = find_verb(copy);
        if (meaning == verb) {
            free(copy);
            continue;
        }
        if (meaning == V_PICK || meaning == V_PUT || is_reserved(copy)) {
            story_error(p, p->line, "\"%s\" cannot be another word for "
                        "\"%s\", because it already has a meaning of its own "
                        "in what the player types", copy, verb_name(verb));
        } else if (meaning != V_UNKNOWN) {
            story_error(p, p->line, "\"%s\" cannot be another word for "
                        "\"%s\", because it is already a word for \"%s\"",
                        copy, verb_name(verb), verb_name(meaning));
        } else {
            i = (size_t)story.verb_count++;
            story.verbs = xrealloc(story.verbs, (i + 1) * sizeof *story.verbs);
            story.verbs[i].word = copy;
            story.verbs[i].verb = verb;
            continue;
        }
        free(copy);
    }
}

static void parse_entry(Parser *p, const char *key, const char *when,
                        const char *value)
{
    Room *room =
        p->block == IN_ROOM ? &story.rooms[story.room_count - 1] : NULL;
    Object *object =
        p->block == IN_OBJECT ? &story.objects[story.object_count - 1] : NULL;
    StoryAction *action =
        p->block == IN_ACTION ? &story.actions[story.action_count - 1] : NULL;
    int dir;
    Key kind = classify_key(key, &dir);
    const char *name;
    Variant *variant = NULL;
    bool is_text = kind == K_TITLE || kind == K_INTRO || kind == K_NAME ||
                   kind == K_DESC || kind == K_WORDS ||
                   kind == K_UNTOUCHED || kind == K_TEXT || kind == K_DARK ||
                   kind == K_NO_EXIT;

    if (kind == K_UNKNOWN && when) {
        story_error(p, p->line, "unknown key \"%s if%s%s\"", key,
                    *when ? " " : "", when);
        return;
    }
    if (kind == K_UNKNOWN) {
        story_error(p, p->line, "unknown key \"%s\"", key);
        return;
    }
    if (when && kind != K_DESC && kind != K_EXIT && kind != K_HOLDS) {
        story_error(p, p->line, "\"%s\" cannot be followed by \"if\"; only "
                    "\"desc\", \"holds\" and the exits can, as in \"desc if "
                    "gate is raised:\" or \"north if gate is raised:\"", key);
        return;
    }
    if (when && !*when) {
        story_error(p, p->line, "\"%s if\" needs something to test, as in "
                    "\"%s if gate is raised:\"", key, key);
        return;
    }
    /* Text may start on the next line, indented; everything else may not. */
    if (!*value && !is_text) {
        story_error(p, p->line, "\"%s%s%s:\" needs a value", key,
                    when ? " if " : "", when ? when : "");
        return;
    }

    switch (kind) {
    case K_TITLE:
        start_text(p, &story.title, kind, value);
        break;
    case K_INTRO:
        start_text(p, &story.intro, kind, value);
        break;
    case K_WORDS_FOR:
        add_verb_words(p, key, value);
        break;
    case K_START:
        if (story.start)
            story_error(p, p->line, "\"start:\" is given twice");
        free(story.start);
        story.start = copy_string(value);
        story.start_line = p->line;
        break;
    case K_ROOM:
        add_room(p, value);
        break;
    case K_OBJECT:
    case K_SCENERY:
        add_object(p, value, kind == K_SCENERY);
        break;
    case K_NAME:
    case K_DESC:
        if (!room && !object)
            story_error(p, p->line, "\"%s:\" must come after a \"room:\", "
                        "\"object:\" or \"scenery:\" line", key);
        else if (when && room)
            variant = add_variant(p, &room->variants, &room->variant_count,
                                  when, value);
        else if (when)
            variant = add_variant(p, &object->variants,
                                  &object->variant_count, when, value);
        else if (room)
            start_text(p, kind == K_NAME ? &room->name : &room->desc, kind,
                       value);
        else
            start_text(p, kind == K_NAME ? &object->name : &object->desc,
                       kind, value);
        if (variant) {
            p->text = &variant->text;
            p->text_key = kind;
        }
        break;
    case K_WORDS:
        if (object)
            start_text(p, &object->words, kind, value);
        else
            story_error(p, p->line, "\"words:\" lists extra words for an "
                        "object or scenery, so it must come after an "
                        "\"object:\" or \"scenery:\" line");
        break;
    case K_UNTOUCHED:
        if (!object)
            story_error(p, p->line, "\"untouched:\" says how an object looks "
                        "in its room before the player takes it, so it must "
                        "come after an \"object:\" line");
        else if (object->scenery)
            story_error(p, p->line, "scenery is never listed in its room, so "
                        "it cannot have \"untouched:\" text; mention it in "
                        "the room's \"desc:\" instead");
        else
            start_text(p, &object->untouched, kind, value);
        break;
    case K_IN:
        if (!object) {
            story_error(p, p->line, "\"in:\" says where something is, so it "
                        "must come after an \"object:\" or \"scenery:\" line");
        } else if (object->where) {
            story_error(p, p->line, "\"in:\" is given twice");
        } else {
            object->where = copy_string(value);
            object->where_line = p->line;
        }
        break;
    case K_ACTION:
        add_action(p, value);
        break;
    case K_IF:
        if (action)
            add_statement(p, &action->needs, &action->need_count, value);
        else
            story_error(p, p->line, "\"if:\" says when an action can happen, "
                        "so it must come after an \"action:\" line");
        break;
    case K_THEN:
        if (action)
            add_statement(p, &action->changes, &action->change_count, value);
        else
            story_error(p, p->line, "\"then:\" says what an action changes, "
                        "so it must come after an \"action:\" line");
        break;
    case K_TEXT:
        if (action)
            start_text(p, &action->text, kind, value);
        else
            story_error(p, p->line, "\"text:\" is what the player reads when "
                        "an action happens, so it must come after an "
                        "\"action:\" line");
        break;
    case K_IS:
        if (!room && !object) {
            story_error(p, p->line, "\"is:\" says what is so of a room or a "
                        "thing from the start, so it must come after a "
                        "\"room:\", \"object:\" or \"scenery:\" line");
        } else if (room ? room->is != NULL : object->is != NULL) {
            story_error(p, p->line, "\"is:\" is given twice; put all the "
                        "words on one line");
        } else if (room) {
            room->is = copy_string(value);
            room->is_line = p->line;
        } else {
            object->is = copy_string(value);
            object->is_line = p->line;
        }
        break;
    case K_HOLDS:
        if (!object)
            story_error(p, p->line, "\"holds:\" lets the player put things "
                        "in a piece of scenery, so it must come after a "
                        "\"scenery:\" line");
        else if (!object->scenery)
            story_error(p, p->line, "\"holds:\" is for scenery; object "
                        "\"%s\" can be carried off, so nothing can be put in "
                        "it", object->id);
        else
            add_variant(p, &object->takes, &object->take_count, when, value);
        break;
    case K_DARK:
        if (room) {
            start_text(p, &room->dark, kind, value);
            room->dark_line = p->line;
        } else {
            story_error(p, p->line, "\"dark:\" makes a room dark, so it must "
                        "come among a room's own lines, after \"room:\" and "
                        "above the things in the room");
        }
        break;
    case K_EXIT:
        if (!room) {
            misplaced_exit(p, key, object);
        } else if (when) {
            add_variant(p, &room->exits[dir].variants,
                        &room->exits[dir].variant_count, when, value);
        } else if (room->exits[dir].target) {
            story_error(p, p->line, "this room already has an exit %s", key);
        } else if (room->exits[dir].refusal) {
            story_error(p, p->line, "this room has a \"no %s:\" line, so it "
                        "cannot also have an exit %s", key, key);
        } else {
            room->exits[dir].target = copy_string(value);
            room->exits[dir].line = p->line;
        }
        break;
    case K_NO_EXIT:
        name = directions[dir].name;
        if (!room) {
            misplaced_exit(p, key, object);
        } else if (room->exits[dir].refusal) {
            story_error(p, p->line, "this room already has a \"no %s:\" line",
                        name);
        } else if (room->exits[dir].target) {
            story_error(p, p->line, "this room has an exit %s, so it cannot "
                        "also have a \"no %s:\" line", name, name);
        } else {
            room->exits[dir].refusal = copy_string(value);
            room->exits[dir].line = p->line;
            p->text = &room->exits[dir].refusal;
            p->text_key = kind;
        }
        break;
    case K_UNKNOWN:
        break;
    }
}

/* The index of the fact that says `word` of a room or a thing. */
static int find_fact(const char *subject, const char *word)
{
    Fact *fact;
    int i;

    for (i = 0; i < story.fact_count; i++)
        if (strcmp(story.facts[i].subject, subject) == 0 &&
            strcmp(story.facts[i].word, word) == 0)
            return i;
    story.facts = xrealloc(
        story.facts, ((size_t)story.fact_count + 1) * sizeof *story.facts);
    fact = &story.facts[story.fact_count];
    memset(fact, 0, sizeof *fact);
    fact->subject = copy_string(subject);
    fact->word = copy_string(word);
    fact->room = find_room(subject);
    fact->thing = find_object_id(subject);
    return story.fact_count++;
}

/*
 * Makes sense of a statement, which reads "ID is WORD", "ID is in PLACE",
 * "ID is on THING" or "ID is nowhere", with "are" allowed for "is" and
 * "not" allowed after it. `key` is the key it was written with. A "then:"
 * line is a change, which has more rules than a test. Returns false, having
 * explained why, if the statement can't be used.
 */
static bool resolve_statement(Parser *p, Statement *s, const char *key,
                              bool change)
{
    char *text = copy_string(s->text), *parts[6], *c, *id, *place;
    const Object *thing;
    int count = 0, rest;
    bool placed, ok = false;

    s->fact = s->thing = s->holder = -1;
    for (c = strtok(text, " \t"); c && count < 6; c = strtok(NULL, " \t"))
        parts[count++] = c;
    id = parts[0];
    s->negated = count > 2 && strcmp(parts[2], "not") == 0;
    rest = s->negated ? 3 : 2;
    placed = count == rest + 2 && (strcmp(parts[rest], "in") == 0 ||
                                   strcmp(parts[rest], "on") == 0);

    if (count < 3 || (strcmp(parts[1], "is") != 0 &&
                      strcmp(parts[1], "are") != 0) ||
        !(placed || count == rest + 1)) {
        story_error(p, s->line, "\"%s:\" should read like \"gate is "
                    "raised\", \"gate is not raised\", \"crank is on post\" "
                    "or \"crank is nowhere\", one to a line, but this is "
                    "\"%s\"", key, s->text);
    } else if (!placed && strcmp(parts[rest], "nowhere") != 0) {
        /* A fact about a room or a thing. */
        if (find_room(id) < 0 && find_object_id(id) < 0)
            story_error(p, s->line, "\"%s\": \"%s\" is not a room, an "
                        "object or scenery", s->text, id);
        else if (strcmp(parts[rest], "in") == 0 ||
                 strcmp(parts[rest], "on") == 0 ||
                 strcmp(parts[rest], "not") == 0 ||
                 strcmp(parts[rest], "inventory") == 0)
            story_error(p, s->line, "\"%s\" does not say enough; to say "
                        "where a thing is, write it like \"crank is in "
                        "inventory\" or \"crank is on post\"", s->text);
        else
            ok = true;
        if (ok) {
            s->fact = find_fact(id, parts[rest]);
            if (change && !s->negated)
                story.facts[s->fact].made = true;
        }
    } else if ((s->thing = find_object_id(id)) < 0) {
        story_error(p, s->line, "\"%s\": \"%s\" is not an object or "
                    "scenery, so it cannot be put anywhere", s->text, id);
    } else if (change && s->negated) {
        story_error(p, s->line, "\"%s\" says where a thing is not, but "
                    "\"then:\" has to say where it goes", s->text);
    } else if (!placed) {
        s->room = NOWHERE;
        ok = true;
    } else {
        thing = &story.objects[s->thing];
        place = parts[rest + 1];
        s->prep = strcmp(parts[rest], "on") == 0 ? "on" : "in";
        s->room = find_room(place);
        if (strcmp(place, "inventory") == 0) {
            s->room = CARRIED;
            if (thing->scenery)
                story_error(p, s->line, "\"%s\": scenery cannot be in "
                            "\"inventory\"; it has to be in a room",
                            s->text);
            else
                ok = true;
        } else if (strcmp(s->prep, "in") == 0 && s->room >= 0) {
            ok = true;
        } else if ((s->holder = find_object_id(place)) < 0) {
            story_error(p, s->line, "\"%s\": \"%s\" is not %s", s->text,
                        place, strcmp(s->prep, "on") == 0
                            ? "a piece of scenery"
                            : "a room, a piece of scenery or \"inventory\"");
        } else if (!story.objects[s->holder].scenery) {
            story_error(p, s->line, "\"%s\": \"%s\" is an object the "
                        "player can carry off, so nothing can be put on or "
                        "in it; only scenery can hold things", s->text,
                        place);
        } else if (thing->scenery) {
            story_error(p, s->line, "\"%s\": scenery cannot be put on or in "
                        "another thing; only an object can", s->text);
        } else {
            s->room = NOWHERE;
            ok = true;
        }
    }
    free(text);
    return ok;
}

/* Makes sense of the statements of "desc if" lines, or of one exit's. */
static void resolve_variants(Parser *p, Variant *variants, int count,
                             const char *key)
{
    int i;

    for (i = 0; i < count; i++)
        if (variants[i].when.text &&
            !resolve_statement(p, &variants[i].when, key, false))
            variants[i].when.line = 0;
}

/* The separators between the words of an "is:" or a "holds:" line. */
#define BETWEEN_WORDS ", \t"

/* True if the word is one of those in such a list. */
static bool lists_word(const char *list, const char *word)
{
    size_t len = strlen(word), n;

    for (list += strspn(list, BETWEEN_WORDS); *list;
         list += n + strspn(list + n, BETWEEN_WORDS)) {
        n = strcspn(list, BETWEEN_WORDS);
        if (n == len && strncmp(list, word, len) == 0)
            return true;
    }
    return false;
}

/* Makes the words of an "is:" line so of the room or thing with the id. */
static void apply_is(Parser *p, const char *id, const char *words, int line)
{
    char *text, *word;
    Fact *fact;
    int i;

    if (!words)
        return;
    text = copy_string(words);
    for (word = strtok(text, BETWEEN_WORDS); word;
         word = strtok(NULL, BETWEEN_WORDS)) {
        if (strcmp(word, "in") == 0 || strcmp(word, "on") == 0 ||
            strcmp(word, "not") == 0 || strcmp(word, "inventory") == 0 ||
            strcmp(word, "nowhere") == 0) {
            story_error(p, line, "\"is:\" lists words of your own, such as "
                        "\"is: small\"; \"%s\" says where a thing is, which "
                        "is what \"in:\" is for", word);
            continue;
        }
        i = find_fact(id, word);
        fact = &story.facts[i];
        fact->on = fact->made = true;
    }
    free(text);
}

/*
 * Reports a kind on a "holds:" line that nothing in the story ever is.
 * This comes after the actions, whose "then:" lines can make a thing so.
 */
static void check_kinds(Parser *p, const Object *object)
{
    char *text, *kind;
    int i, j;

    for (i = 0; i < object->take_count; i++) {
        text = copy_string(object->takes[i].text);
        for (kind = strtok(text, BETWEEN_WORDS); kind;
             kind = strtok(NULL, BETWEEN_WORDS)) {
            for (j = 0; j < story.fact_count; j++)
                if (story.facts[j].made && story.facts[j].thing >= 0 &&
                    strcmp(story.facts[j].word, kind) == 0)
                    break;
            if (j == story.fact_count && strcmp(kind, "anything") != 0)
                story_error(p, object->takes[i].when.line, "scenery \"%s\" "
                            "holds things that are \"%s\", but nothing in "
                            "the story ever is: no object has \"is: %s\"; "
                            "write \"holds: anything\" to let it take any "
                            "object", object->id, kind, kind);
        }
        free(text);
    }
}

/* True if the first list of words has every word of the second. */
static bool has_all(char **list, int count, char **wanted, int wanted_count)
{
    int i, j;

    for (i = 0; i < wanted_count; i++) {
        for (j = 0; j < count && strcmp(list[j], wanted[i]) != 0; j++)
            ;
        if (j == count)
            return false;
    }
    return true;
}

static bool is_command_word(const char *word);
static const char *own_verb(const char *verb);

/*
 * True if the text can be one of an action's verbs: one word such as
 * "turn", or two such as "put out". Explains why if it can't.
 */
static bool check_verb(Parser *p, int line, const char *verb)
{
    const char *second = strchr(verb, ' '), *c;
    char *first = copy_string(verb);
    bool ok = false;

    first[strcspn(first, " ")] = '\0';
    for (c = verb; *c && (is_word_char(*c) || c == second); c++)
        ;
    if (*c)
        story_error(p, line, "\"%s\" cannot be an action's verb; a verb is "
                    "one word, such as \"turn\", or two, such as \"put "
                    "out\"", verb);
    else if (own_verb(verb))
        ok = true;
    else if (own_verb(first))
        story_error(p, line, "an action cannot use the verb \"%s\", "
                    "because \"%s\" is a command lantern already carries out "
                    "itself; an action can be for \"%s\" alone, as in \"%s "
                    "crank\"", verb, first, first, first);
    else if (is_command_word(first) || find_direction(first, true) >= 0)
        story_error(p, line, "an action cannot use the verb \"%s\", "
                    "because \"%s\" is a command lantern already carries out "
                    "itself", verb, first);
    else if (find_preposition(first) >= 0 || is_article(first, strlen(first)))
        story_error(p, line, "\"%s\" cannot be an action's verb; start the "
                    "action with what the player does, as in \"turn crank\"",
                    verb);
    else
        ok = true;
    free(first);
    return ok;
}

/*
 * Lists in *list the verbs written in the first `count` words of an
 * "action:" line, as in "put out/douse": the choices are separated by "/"
 * and each is one or two words. Returns how many there are, or 0 if they
 * are not written that way, having explained why if `p` is not NULL.
 */
static int split_verbs(Parser *p, const StoryAction *action, char **parts,
                       int count, char ***list)
{
    char *joined, *verb, *c, *slash;
    size_t size = 1;
    int i, n = 0, words, line = action->line;
    bool ok = true;

    for (i = 0; i < count; i++)
        size += strlen(parts[i]) + 1;
    joined = xrealloc(NULL, size);
    joined[0] = '\0';
    for (i = 0; i < count; i++)
        sprintf(joined + strlen(joined), "%s ", parts[i]);
    for (c = joined; *c; c++)
        *c = (char)tolower((unsigned char)*c);

    *list = NULL;
    for (slash = joined - 1; slash && ok;) {
        verb = slash + 1;
        slash = strchr(verb, '/');
        if (slash)
            *slash = '\0';
        verb = trim(verb);
        words = *verb != '\0';
        for (c = verb; *c; c++)
            if (isspace((unsigned char)*c)) {
                /* Leave one space between the two words. */
                memmove(c + 1, trim(c), strlen(trim(c)) + 1);
                *c = ' ';
                words++;
            }
        if (words == 0 && p)
            story_error(p, line, "action \"%s\" has a \"/\" with no verb "
                        "beside it", action->command);
        else if (words > 2 && p)
            story_error(p, line, "\"%s\" cannot be an action's verb; a verb "
                        "is one word, such as \"turn\", or two, such as "
                        "\"put out\"", verb);
        ok = words == 1 || words == 2;
        if (ok && p)
            ok = check_verb(p, line, verb);
        if (ok) {
            /* "get" and "pick up" are kept as the "take" they stand for. */
            const char *own = own_verb(verb);

            *list = xrealloc(*list, ((size_t)n + 1) * sizeof **list);
            (*list)[n++] = copy_string(own ? own : verb);
        }
    }
    free(joined);
    if (!ok) {
        while (n > 0)
            free((*list)[--n]);
        free(*list);
        *list = NULL;
    }
    return n;
}

/*
 * The joining words written in one word of an "action:" line, as in
 * "on/over": one bit for each row of prepositions. Returns 0 if any of
 * them is not a joining word, having explained that if `p` is not NULL.
 */
static unsigned joining_words(Parser *p, int line, const char *part)
{
    char *text = copy_string(part), *word, *slash, *c;
    unsigned rows = 0;
    bool ok = true;
    int row;

    for (c = text; *c; c++)
        *c = (char)tolower((unsigned char)*c);
    for (slash = text - 1; slash;) {
        word = slash + 1;
        slash = strchr(word, '/');
        if (slash)
            *slash = '\0';
        row = find_preposition(word);
        if (row >= 0)
            rows |= 1u << row;
        else if (p && !*word)
            story_error(p, line, "\"%s\" has a \"/\" with no word beside "
                        "it", part);
        else if (p)
            story_error(p, line, "\"%s\" is not a word lantern knows for "
                        "joining two things; use one such as \"on\", \"in\", "
                        "\"with\", \"to\", \"at\", \"from\", \"under\", "
                        "\"over\", \"through\" or \"behind\"", word);
        ok = ok && row >= 0;
    }
    free(text);
    return ok ? rows : 0;
}

/*
 * Makes sense of an "action:" line, which is a verb and the id of a thing,
 * as in "turn crank", or a verb and two ids with a joining word between
 * them, as in "put crank on post". The verb and the joining word may each
 * give several choices, as in "put out/douse lantern". This waits until
 * the whole file has been read, because whether "turn off lamp" has a
 * joining word in it depends on whether "turn" is the id of a thing.
 */
static void parse_action(Parser *p, StoryAction *action)
{
    enum { MAX_PARTS = 24 };
    char *text = copy_string(action->command), *parts[MAX_PARTS], *c;
    char **verbs;
    int count = 0, errors = p->errors, n, i;
    bool two = false, one = false;

    for (c = strtok(text, " \t"); c && count < MAX_PARTS;
         c = strtok(NULL, " \t")) {
        if (is_article(c, strlen(c))) {
            story_error(p, action->line, "action \"%s\": leave out \"%s\"; "
                        "an action names a thing by its id alone, as in "
                        "\"turn crank\"", action->command, c);
            action->faulty = true;
            free(text);
            return;
        }
        parts[count++] = c;
    }

    /* It names two things if it can't be read as naming only one. */
    if (count >= 2) {
        n = split_verbs(NULL, action, parts, count - 1, &verbs);
        one = n > 0;
        for (i = 0; i < n; i++)
            free(verbs[i]);
        free(verbs);
    }
    if (count >= 4 && (!one || (find_object_id(parts[count - 3]) >= 0 &&
                                joining_words(NULL, 0, parts[count - 2]))))
        two = true;

    if (two) {
        action->verb_count =
            split_verbs(p, action, parts, count - 3, &action->verbs);
        action->ids[0] = copy_string(parts[count - 3]);
        action->preps = joining_words(p, action->line, parts[count - 2]);
        action->ids[1] = copy_string(parts[count - 1]);
    } else if (count >= 2 && c == NULL) {
        action->verb_count =
            split_verbs(p, action, parts, count - 1, &action->verbs);
        action->ids[0] = copy_string(parts[count - 1]);
    }
    for (i = 0; two && i < action->verb_count; i++)
        if (own_verb(action->verbs[i])) {
            story_error(p, action->line, "action \"%s\": an action for "
                        "\"%s\" names one thing, as in \"%s %s\", and is "
                        "used however the player words that command; an "
                        "\"if:\" line can say where the thing has to be",
                        action->command, action->verbs[i], action->verbs[i],
                        action->ids[0]);
            break;
        }
    if (count < 2 || c != NULL || (action->verb_count == 0 &&
                                   p->errors == errors))
        story_error(p, action->line, "an action is a verb and the id of a "
                    "thing, as in \"turn crank\", or a verb and two things "
                    "with a word such as \"on\" between them, as in \"put "
                    "crank on post\"; this one is \"%s\"", action->command);
    action->faulty = p->errors > errors;
    free(text);
}

static void resolve_action(Parser *p, StoryAction *action)
{
    const StoryAction *other;
    int i;

    parse_action(p, action);
    for (i = 0; i < action->need_count; i++)
        if (!resolve_statement(p, &action->needs[i], "if", false))
            action->needs[i].line = 0;
    for (i = 0; i < action->change_count; i++)
        resolve_statement(p, &action->changes[i], "then", true);
    if (action->faulty)
        return;

    for (i = 0; i < 2; i++) {
        if (!action->ids[i])
            continue;
        action->things[i] = find_object_id(action->ids[i]);
        if (action->things[i] < 0)
            story_error(p, action->line, "action \"%s\": \"%s\" is not an "
                        "object or scenery", action->command, action->ids[i]);
    }
    if (!action->text || !*action->text)
        story_error(p, action->line, "action \"%s\" has no \"text:\" line, "
                    "so the player would not be told what happened",
                    action->command);

    /*
     * The first action that fits is the one carried out, so one that comes
     * after an action for the same command with no "if:" is never reached.
     */
    for (other = story.actions; other < action; other++)
        if (!other->faulty && other->need_count == 0 &&
            action->things[0] >= 0 &&
            other->things[0] == action->things[0] &&
            other->things[1] == action->things[1] &&
            (other->preps & action->preps) == action->preps &&
            has_all(other->verbs, other->verb_count, action->verbs,
                    action->verb_count)) {
            story_error(p, action->line, "action \"%s\" can never happen: "
                        "the action on line %d is for the same command, comes "
                        "first and has no \"if:\" line, so it is always the "
                        "one used; put the action that should be tried first "
                        "above it", action->command, other->line);
            break;
        }
}

/*
 * Reports a test that can never come out any other way: of a fact that no
 * action makes true, or of a thing being on scenery that no action puts it
 * on. Everything else a test can ask about, the player can bring about.
 */
static void check_test(Parser *p, const Statement *s)
{
    char *text, *is;
    int i, j;

    if (!s->text || s->line == 0 || (s->fact < 0 && s->holder < 0))
        return;
    if (s->fact >= 0 && story.facts[s->fact].made)
        return;
    if (s->fact < 0 && (story.objects[s->thing].start == s->holder ||
                        story.objects[s->holder].take_count > 0))
        return;
    for (i = 0; s->fact < 0 && i < story.action_count; i++)
        for (j = 0; j < story.actions[i].change_count; j++) {
            const Statement *change = &story.actions[i].changes[j];

            if (change->fact < 0 && change->thing == s->thing &&
                change->holder == s->holder)
                return;
        }
    text = copy_string(s->text);
    strtok(text, " \t");
    is = strtok(NULL, " \t");
    if (s->fact >= 0)
        story_error(p, s->line, "\"%s\" is tested here, but no action has "
                    "a \"then: %s %s %s\" line to make it so", s->text,
                    story.facts[s->fact].subject, is,
                    story.facts[s->fact].word);
    else
        story_error(p, s->line, "\"%s\" is tested here, but no action has "
                    "a \"then: %s %s %s %s\" line to put it there", s->text,
                    story.objects[s->thing].id, is, s->prep,
                    story.objects[s->holder].id);
    free(text);
}

static void check_tests(Parser *p)
{
    int i, j, d;

    for (i = 0; i < story.room_count; i++) {
        for (j = 0; j < story.rooms[i].variant_count; j++)
            check_test(p, &story.rooms[i].variants[j].when);
        for (d = 0; d < DIR_COUNT; d++)
            for (j = 0; j < story.rooms[i].exits[d].variant_count; j++)
                check_test(p, &story.rooms[i].exits[d].variants[j].when);
    }
    for (i = 0; i < story.object_count; i++) {
        for (j = 0; j < story.objects[i].variant_count; j++)
            check_test(p, &story.objects[i].variants[j].when);
        for (j = 0; j < story.objects[i].take_count; j++)
            check_test(p, &story.objects[i].takes[j].when);
    }
    for (i = 0; i < story.action_count; i++)
        for (j = 0; j < story.actions[i].need_count; j++)
            check_test(p, &story.actions[i].needs[j]);
}

/* Starts an object in the piece of scenery its "in:" line names. */
static void start_in_scenery(Parser *p, Object *object)
{
    int holder = find_object_id(object->where);

    if (holder < 0)
        story_error(p, object->where_line, "%s \"%s\" is in \"%s\", which "
                    "is not a room%s", kind_of(object), object->id,
                    object->where,
                    object->scenery ? "" : " or a piece of scenery");
    else if (!story.objects[holder].scenery)
        story_error(p, object->where_line, "object \"%s\" is in \"%s\", "
                    "which is an object the player can carry off, so "
                    "nothing can be put in it; only scenery can hold things",
                    object->id, object->where);
    else if (object->scenery)
        story_error(p, object->where_line, "scenery \"%s\" cannot be in "
                    "another piece of scenery; only an object can",
                    object->id);
    else if (object->untouched)
        story_error(p, object->where_line, "object \"%s\" starts in \"%s\", "
                    "so its \"untouched:\" text would never be printed",
                    object->id, object->where);
    else {
        object->room = NOWHERE;
        object->holder = object->start = holder;
        object->prep = "in";
    }
}

/*
 * Puts a piece of scenery in each of the rooms its "in:" line lists, as in
 * "in: store, office" for a door that is seen from both.
 */
static void resolve_rooms(Parser *p, Object *object)
{
    char *text = copy_string(object->where), *id;
    int room, i, count = 0, errors = p->errors;

    if (!object->scenery)
        story_error(p, object->where_line, "object \"%s\" is in \"%s\", "
                    "but an object can only be in one place; only scenery "
                    "can be in several rooms", object->id, object->where);
    for (id = strtok(text, ", \t"); id && object->scenery;
         id = strtok(NULL, ", \t")) {
        room = find_room(id);
        for (i = 0; i < object->also_count && object->also[i] != room; i++)
            ;
        if (room < 0 && strcmp(id, "and") == 0)
            continue;
        if (strcmp(id, "inventory") == 0 || (room < 0 &&
                                             strcmp(id, "nowhere") == 0))
            story_error(p, object->where_line, "scenery \"%s\" is in "
                        "several rooms, so \"%s\" cannot be one of them",
                        object->id, id);
        else if (room < 0)
            story_error(p, object->where_line,
                        "scenery \"%s\" is in \"%s\", which is not a room",
                        object->id, id);
        else if (count > 0 && (object->room == room ||
                               i < object->also_count))
            story_error(p, object->where_line, "scenery \"%s\" is in "
                        "\"%s\" twice", object->id, id);
        else if (count++ == 0)
            object->room = room;
        else {
            object->also = xrealloc(
                object->also,
                ((size_t)object->also_count + 1) * sizeof *object->also);
            object->also[object->also_count++] = room;
        }
    }
    if (count == 0 && p->errors == errors)
        story_error(p, object->where_line, "\"in:\" needs a value");
    free(text);
}

/* Turns the ids used by exits, objects, actions and "start:" into indices. */
static void resolve_story(Parser *p)
{
    int i, j, d;
    char key[16]; /* long enough for "northwest if" */

    if (story.room_count == 0) {
        story_error(p, 0, "the story has no rooms");
        return;
    }
    for (i = 0; i < story.room_count; i++) {
        Room *room = &story.rooms[i];

        if (!room->name || !*room->name) {
            free(room->name);
            room->name = copy_string(room->id);
        }
        for (d = 0; d < DIR_COUNT; d++) {
            Exit *way = &room->exits[d];

            way->to = way->target ? find_room(way->target) : -1;
            if (way->target && way->to < 0)
                story_error(p, way->line,
                            "exit %s leads to \"%s\", which is not a room",
                            directions[d].name, way->target);
            if (way->refusal && !*way->refusal)
                story_error(p, way->line, "\"no %s:\" needs some text to "
                            "print", directions[d].name);
            sprintf(key, "%s if", directions[d].name);
            resolve_variants(p, way->variants, way->variant_count, key);
            for (j = 0; j < way->variant_count; j++) {
                Variant *variant = &way->variants[j];

                variant->to = find_room(variant->text);
                if (variant->to < 0)
                    story_error(p, variant->when.line,
                                "exit %s leads to \"%s\", which is not a "
                                "room", directions[d].name, variant->text);
            }
        }
        resolve_variants(p, room->variants, room->variant_count, "desc if");
        apply_is(p, room->id, room->is, room->is_line);
    }
    for (i = 0; i < story.object_count; i++) {
        Object *object = &story.objects[i];

        if (!object->name || !*object->name) {
            free(object->name);
            object->name = copy_string(object->id);
        }
        if (!object->where) {
            /* Without "in:" it belongs to the room it is written under. */
            object->room = object->home;
            if (object->home < 0)
                story_error(p, object->line, "%s \"%s\" is not in any room: "
                            "it has no \"in:\" line and no room above it",
                            kind_of(object), object->id);
        } else if (strpbrk(object->where, ", \t")) {
            resolve_rooms(p, object);
        } else if (strcmp(object->where, "inventory") != 0) {
            object->room = find_room(object->where);
            if (object->room < 0 && strcmp(object->where, "nowhere") == 0)
                object->room = NOWHERE;
            else if (object->room < 0)
                start_in_scenery(p, object);
        } else if (object->scenery) {
            story_error(p, object->where_line, "scenery \"%s\" cannot be in "
                        "\"inventory\"; it has to be in a room", object->id);
        } else if (object->untouched) {
            story_error(p, object->where_line, "object \"%s\" starts in "
                        "\"inventory\", so its \"untouched:\" text would never "
                        "be printed", object->id);
        } else {
            object->room = CARRIED;
            object->moved = true;
        }
        resolve_variants(p, object->variants, object->variant_count,
                         "desc if");
        resolve_variants(p, object->takes, object->take_count, "holds if");
        apply_is(p, object->id, object->is, object->is_line);
    }
    for (i = 0; i < story.action_count; i++)
        resolve_action(p, &story.actions[i]);
    for (i = 0; i < story.object_count; i++)
        check_kinds(p, &story.objects[i]);
    check_tests(p);
    for (j = 0; j < story.fact_count; j++)
        if (story.facts[j].made && strcmp(story.facts[j].word, LIGHT) == 0)
            break;
    for (i = 0; i < story.room_count && j == story.fact_count; i++)
        if (story.rooms[i].dark)
            story_error(p, story.rooms[i].dark_line, "room \"%s\" is dark, "
                        "but nothing could ever light it: no action has a "
                        "\"then:\" line that makes something \"" LIGHT
                        "\", such as \"then: lantern is " LIGHT "\"",
                        story.rooms[i].id);
    here = 0;
    if (story.start) {
        here = find_room(story.start);
        if (here < 0)
            story_error(p, story.start_line,
                        "start room \"%s\" is not a room", story.start);
    }
}

/* Loads the story file, or explains what is wrong with it and exits. */
static void load_story(const char *path)
{
    Parser parser = {0};
    Parser *p = &parser;
    FILE *file = fopen(path, "r");
    char *line;

    if (!file) {
        fprintf(stderr, "lantern: cannot open %s: %s\n", path, strerror(errno));
        exit(1);
    }
    p->path = path;

    while ((line = read_line(file)) != NULL) {
        char *s = line, *key, *when, *value;
        bool indented;

        p->line++;
        if (p->line == 1 && strncmp(s, "\xEF\xBB\xBF", 3) == 0)
            s += 3; /* byte order mark left by some editors */
        indented = isspace((unsigned char)*s);
        s = trim(s);

        if (*s == '\0') {
            p->blank_seen = true;
        } else if (*s == '#') {
            /* comment */
        } else if (indented) {
            continue_text(p, s);
        } else {
            p->text = NULL;
            p->blank_seen = false;
            p->after_bar = false;
            if (split_entry(s, &key, &when, &value))
                parse_entry(p, key, when, value);
            else
                story_error(p, p->line, "expected \"key: value\"; to continue "
                            "the text above, start the line with spaces");
        }
        free(line);
    }
    if (ferror(file)) {
        fprintf(stderr, "lantern: cannot read %s: %s\n", path, strerror(errno));
        exit(1);
    }
    fclose(file);

    resolve_story(p);
    if (p->errors)
        exit(1);
    matches = xrealloc(NULL, (size_t)story.object_count * sizeof *matches);
    question.choices = xrealloc(
        NULL, (size_t)story.object_count * sizeof *question.choices);
}

/* ------------------------------------------------------------- the game */

/*
 * The number of columns to wrap text to. On a terminal this is asked for
 * every time, so that it follows the window when the player resizes it.
 */
static size_t wrap_width(void)
{
#ifdef TIOCGWINSZ
    struct winsize size;

    /* Stop a column short: some terminals wrap a line that fills the last. */
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 1)
        return (size_t)size.ws_col - 1;
#endif
    return DEFAULT_WIDTH;
}

/*
 * Prints text wrapped to the width of the terminal. A newline in the text
 * starts a new line. Spaces at the start of such a line are kept as an
 * indent, which the line keeps if it has to be wrapped.
 */
static void print_wrapped(const char *text)
{
    size_t width = wrap_width();
    size_t column = 0, indent = 0;
    bool line_start = true;

    while (*text) {
        size_t len = strcspn(text, " \n");

        if (len) {
            if (column > indent && column + 1 + len > width) {
                putchar('\n');
                column = 0;
            } else if (column > indent) {
                putchar(' ');
                column++;
            }
            for (; column < indent; column++)
                putchar(' ');
            fwrite(text, 1, len, stdout);
            column += len;
            text += len;
            line_start = false;
        } else if (*text++ == '\n') {
            putchar('\n');
            column = 0;
            indent = 0;
            line_start = true;
        } else if (line_start) {
            indent++;
        }
    }
    if (column)
        putchar('\n');
}

/* vprintf, but word-wrapped and followed by a newline. */
static void vsay(const char *format, va_list args)
{
    va_list again;
    char *text;
    int len;

    va_copy(again, args);
    len = vsnprintf(NULL, 0, format, again);
    va_end(again);
    text = xrealloc(NULL, (size_t)len + 1);
    vsnprintf(text, (size_t)len + 1, format, args);
    print_wrapped(text);
    free(text);
}

/* printf, but word-wrapped and followed by a newline. */
static void say(const char *format, ...)
{
    va_list args;

    va_start(args, format);
    vsay(format, args);
    va_end(args);
}

/*
 * True once the command being carried out has turned out to be one the game
 * can't make out, or to name a thing that isn't to be found. The commands
 * after it on the same line are then left undone.
 */
static bool baffled;

/* Like say, for telling the player that the command is such a one. */
static void stumped(const char *format, ...)
{
    va_list args;

    va_start(args, format);
    vsay(format, args);
    va_end(args);
    baffled = true;
}

/* Joins items as "a, b and c" (or "... or c"). The caller frees the result. */
static char *join_list(const char **items, int count, const char *last)
{
    size_t size = 1;
    char *out;
    int i;

    for (i = 0; i < count; i++)
        size += strlen(items[i]) + strlen(last) + 2;
    out = xrealloc(NULL, size);
    out[0] = '\0';
    for (i = 0; i < count; i++) {
        if (i > 0 && i == count - 1)
            sprintf(out + strlen(out), " %s ", last);
        else if (i > 0)
            strcat(out, ", ");
        strcat(out, items[i]);
    }
    return out;
}

/* Names the given objects as a list. The caller frees the result. */
static char *name_objects(const int *indices, int count, const char *last)
{
    const char **names = xrealloc(NULL, (size_t)count * sizeof *names);
    char *list;
    int i;

    for (i = 0; i < count; i++)
        names[i] = story.objects[indices[i]].name;
    list = join_list(names, count, last);
    free(names);
    return list;
}

/*
 * An object's name for the middle of a sentence about that one object:
 * "the iron crank" for "an iron crank". The caller frees the result.
 */
static char *the_name(int i)
{
    const char *name = story.objects[i].name, *cursor = name, *word;
    char *out = xrealloc(NULL, strlen(name) + 5);
    size_t len;

    word = next_word(&cursor, &len);
    if (word == name && is_article(word, len) && !same_word("the", word, len))
        sprintf(out, "the%s", cursor);
    else
        strcpy(out, name);
    return out;
}

/*
 * The places an object can be for the player to act on it. Functions that
 * take a scope accept any of these added together.
 */
enum {
    LOOSE = 1,   /* lying in the current room, free to be taken */
    SCENERY = 2, /* part of the current room */
    HELD = 4,    /* carried by the player */
    RESTING = 8, /* on or in a piece of scenery in the current room */
    REACH = LOOSE | SCENERY | HELD | RESTING, /* anywhere the player can see */
    FELT = 16 /* also what the player can find again in the dark, by feel */
};

/*
 * True if an object is in a place: a room, CARRIED or NOWHERE. Scenery may
 * be in several rooms, and a thing resting on scenery is wherever that is.
 */
static bool is_at(const Object *object, int place)
{
    int i;

    if (object->holder >= 0)
        object = &story.objects[object->holder];
    for (i = 0; i < object->also_count; i++)
        if (object->also[i] == place)
            return true;
    return object->room == place;
}

/* True if what a statement says is so at the moment. */
static bool holds(const Statement *s)
{
    const Object *object;
    bool so;

    if (s->fact >= 0) {
        so = story.facts[s->fact].on;
    } else {
        object = &story.objects[s->thing];
        so = s->holder >= 0 ? object->holder == s->holder
                            : is_at(object, s->room);
    }
    return so != s->negated;
}

/*
 * True if a container can be got into now: one of its "holds:" lines has
 * no "if", or an "if" that holds. Scenery that is no container is always
 * open, whatever actions have put on it or in it.
 */
static bool is_open(const Object *container)
{
    int i;

    for (i = 0; i < container->take_count; i++)
        if (!container->takes[i].when.text ||
            holds(&container->takes[i].when))
            return true;
    return container->take_count == 0;
}

/* True if an object is shut away in a container. */
static bool shut_away(const Object *object)
{
    return object->holder >= 0 && !is_open(&story.objects[object->holder]);
}

/*
 * True if the player can't see: the room is dark and nothing lit is in it
 * or in the player's hands. A room or a thing is lit while the story's
 * actions have said so, as in "then: lantern is lit".
 */
static bool in_the_dark(void)
{
    int i;

    if (!story.rooms[here].dark)
        return false;
    for (i = 0; i < story.fact_count; i++) {
        const Fact *fact = &story.facts[i];

        if (!fact->on || strcmp(fact->word, LIGHT) != 0)
            continue;
        if (fact->room == here)
            return false;
        if (fact->thing >= 0 && !shut_away(&story.objects[fact->thing]) &&
            (is_at(&story.objects[fact->thing], here) ||
             is_at(&story.objects[fact->thing], CARRIED)))
            return false;
    }
    return true;
}

static bool in_scope(const Object *object, int scope)
{
    if (shut_away(object))
        return false;
    /*
     * In the dark the player has only what they are carrying, but can pick
     * up again by feel a thing they have carried and put down there.
     */
    if (object->room != CARRIED && in_the_dark())
        return (scope & FELT) != 0 && object->moved && !object->scenery &&
               is_at(object, here);
    if (object->room == CARRIED)
        return (scope & HELD) != 0;
    if (!is_at(object, here))
        return false;
    if (object->holder >= 0)
        return (scope & RESTING) != 0;
    return (scope & (object->scenery ? SCENERY : LOOSE)) != 0;
}

/* Lists the objects in a scope into matches. Returns how many there are. */
static int objects_in(int scope)
{
    int i, count = 0;

    for (i = 0; i < story.object_count; i++)
        if (in_scope(&story.objects[i], scope))
            matches[count++] = i;
    return count;
}

/* True if the lower-case word is one of the words of the text. */
static bool has_word(const char *text, const char *word)
{
    const char *found;
    size_t len;

    while ((found = next_word(&text, &len)) != NULL)
        if (same_word(word, found, len))
            return true;
    return false;
}

/* True if the len characters at text spell "of" or a joining word. */
static bool starts_more(const char *text, size_t len)
{
    int i, j;

    for (i = 0; i < PREP_COUNT; i++)
        for (j = 0; j < 3 && prepositions[i][j]; j++)
            if (same_word(prepositions[i][j], text, len))
                return true;
    return same_word("of", text, len);
}

/*
 * How well the player's words describe an object: 3 if they are its whole
 * name, or "it" and this is the thing that stands for; 2 if they fit and
 * one of them is the noun of its name; 1 if they only fit, each being a
 * word of its name, one of its extra words or its id; 0 if they don't.
 *
 * The noun is the last word of the name, or of what comes before "of" or a
 * joining word: "crab" in "a dead crab", "tin" in "a tin of grease". So
 * "crab" is the dead crab and not "a crab pot", while "key" fits "an iron
 * key" and "a brass key" equally and the player is asked which is meant.
 */
static int describes(char **words, int count, const Object *object)
{
    const char *cursor, *word, *noun = NULL;
    size_t len, noun_len = 0;
    int i, name_words = 0;
    bool all_in_name = true, more = false, has_noun = false;

    if (count == 1 && strcmp(words[0], "it") == 0 && it >= 0 &&
        object == &story.objects[it])
        return 3;

    cursor = object->name;
    while ((word = next_word(&cursor, &len)) != NULL) {
        if (is_article(word, len))
            continue;
        name_words++;
        if (noun && starts_more(word, len))
            more = true;
        if (!more) {
            noun = word;
            noun_len = len;
        }
    }

    for (i = 0; i < count; i++) {
        if (has_word(object->name, words[i])) {
            if (noun && same_word(words[i], noun, noun_len))
                has_noun = true;
            continue;
        }
        if (!(object->words && has_word(object->words, words[i])) &&
            !same_word(words[i], object->id, strlen(object->id)))
            return 0;
        all_in_name = false;
    }
    if (all_in_name && count == name_words)
        return 3;
    return has_noun ? 2 : 1;
}

/*
 * Lists into matches the objects in a scope that the words describe best.
 * Returns how many there are.
 */
static int find_objects(char **words, int count, int scope)
{
    int i, found = 0, best = 0;

    for (i = 0; i < story.object_count; i++) {
        int score;

        if (!in_scope(&story.objects[i], scope))
            continue;
        score = describes(words, count, &story.objects[i]);
        if (score > best) {
            best = score;
            found = 0;
        }
        if (score && score == best)
            matches[found++] = i;
    }
    return found;
}

/*
 * Takes the player to have named the thing listed in matches, if there is
 * just one of the `found` of them. Returns found.
 */
static int name_match(int found)
{
    if (found == 1)
        named = matches[0];
    return found;
}

/* True if the word by itself is what the story calls some thing. */
static bool names_a_thing(char *word)
{
    int i;

    for (i = 0; i < story.object_count; i++)
        if (describes(&word, 1, &story.objects[i]))
            return true;
    return false;
}

enum { NOTHING = -1, UNCLEAR = -2 };

static void ask_question(void)
{
    char *list = name_objects(question.choices, question.count, "or");

    say("Which do you mean: %s?", list);
    free(list);
}

/*
 * Settles on one of the `found` objects listed in matches. Returns its
 * index, or NOTHING if there are none. If there are several it asks the
 * player which one is meant and returns UNCLEAR; answer() carries out the
 * action on the one the player then chooses.
 */
static int pick_match(int found, Action *action)
{
    if (found == 0)
        return NOTHING;
    if (found == 1)
        return matches[0];
    memcpy(question.choices, matches, (size_t)found * sizeof *matches);
    question.count = found;
    question.action = action;
    ask_question();
    return UNCLEAR;
}

/* Works out which single object in a scope the player means, likewise. */
static int pick_object(char **words, int count, int scope, Action *action)
{
    return pick_match(find_objects(words, count, scope), action);
}

/*
 * Takes the player's words as the answer to the question just asked, which
 * offered `choices` objects. Returns false if the words fit none of them,
 * in which case they are an ordinary command.
 */
static bool answer(char **words, int count, int choices)
{
    int i, found = 0, best = 0;

    for (i = 0; i < choices; i++) {
        const Object *object = &story.objects[question.choices[i]];
        int score = describes(words, count, object);

        if (score > best) {
            best = score;
            found = 0;
        }
        if (score && score == best)
            question.choices[found++] = question.choices[i];
    }
    if (found == 1) {
        question.action(question.choices[0]);
    } else if (found > 1) {
        /* Still not clear, so ask again about the ones that are left. */
        question.count = found;
        ask_question();
    }
    return found > 0;
}

/* Puts an object in a room, in the player's hands or nowhere. */
static void move_object(int i, int room)
{
    story.objects[i].room = room;
    story.objects[i].also_count = 0;
    story.objects[i].holder = -1;
    if (room == CARRIED)
        story.objects[i].moved = true;
}

/* Makes what a statement says so. */
static void make_so(const Statement *s)
{
    if (s->fact >= 0) {
        story.facts[s->fact].on = !s->negated;
        return;
    }
    move_object(s->thing, s->room);
    if (s->holder >= 0) {
        story.objects[s->thing].holder = s->holder;
        story.objects[s->thing].prep = s->prep;
        story.objects[s->thing].moved = true;
    }
}

/* The description to print now: the first "desc if" that holds, or desc. */
static const char *current_desc(const char *desc, const Variant *variants,
                                int count)
{
    int i;

    for (i = 0; i < count; i++)
        if (holds(&variants[i].when))
            return variants[i].text;
    return desc;
}

/*
 * Says what is resting on a piece of scenery, as in "On the winding post is
 * an iron crank." Returns false, saying nothing, if nothing is.
 */
static bool say_contents(int holder)
{
    char *list, *name;
    const char *prep;
    int i, count = 0;

    for (i = 0; i < story.object_count; i++)
        if (story.objects[i].holder == holder && !shut_away(&story.objects[i]))
            matches[count++] = i;
    if (count == 0)
        return false;
    list = name_objects(matches, count, "and");
    name = the_name(holder);
    prep = story.objects[matches[0]].prep;
    say("%c%s %s %s %s.", toupper((unsigned char)prep[0]), prep + 1, name,
        count == 1 ? "is" : "are", list);
    free(name);
    free(list);
    return true;
}

/*
 * The room an exit leads to now, or -1 if there is no way through: the
 * first "if" exit whose statement holds, or else the plain one.
 */
static int exit_to(const Exit *way)
{
    int i;

    for (i = 0; i < way->variant_count; i++)
        if (holds(&way->variants[i].when))
            return way->variants[i].to;
    return way->to;
}

static void look(void)
{
    const Room *room = &story.rooms[here];
    const char *exits[DIR_COUNT], *desc;
    char *list;
    int d, i, found, count = 0;

    if (in_the_dark()) {
        say("%s", *room->dark ? room->dark
                              : "It is pitch dark. You can't see a thing.");
        return;
    }
    say("%s", room->name);
    desc = current_desc(room->desc, room->variants, room->variant_count);
    if (desc && *desc)
        say("%s", desc);
    putchar('\n');

    /* Things nobody has moved yet may have a sentence of their own. */
    found = objects_in(LOOSE);
    for (i = 0; i < found; i++) {
        const Object *object = &story.objects[matches[i]];

        if (object->untouched && *object->untouched && !object->moved)
            say("%s", object->untouched);
        else
            matches[count++] = matches[i];
    }
    if (count) {
        list = name_objects(matches, count, "and");
        say(count < found ? "You can also see %s here."
                          : "You can see %s here.", list);
        free(list);
    }
    for (i = 0; i < story.object_count; i++)
        if (in_scope(&story.objects[i], SCENERY))
            say_contents(i);

    count = 0;
    for (d = 0; d < DIR_COUNT; d++)
        if (exit_to(&room->exits[d]) >= 0)
            exits[count++] = directions[d].name;
    if (count) {
        list = join_list(exits, count, "and");
        say("Exits: %s.", list);
        free(list);
    } else {
        say("There are no exits.");
    }
}

static void go(int dir)
{
    const Exit *way = &story.rooms[here].exits[dir];
    int to = exit_to(way);

    if (to < 0) {
        say("%s", way->refusal ? way->refusal : "You can't go that way.");
        return;
    }
    here = to;
    look();
}

static bool has_verb(const StoryAction *action, const char *verb)
{
    int i;

    for (i = 0; i < action->verb_count; i++)
        if (strcmp(action->verbs[i], verb) == 0)
            return true;
    return false;
}

/*
 * Carries out the first action in the story that is for this command and
 * whose "if:" lines all hold. `also` is NULL if the player used one verb,
 * and `second` is -1 if the player named one thing. If `item` is not NULL
 * it is put before the text, as each thing's name is in what "take all"
 * prints. Returns false if there is no such action.
 */
static bool run_action(const char *verb, const char *also, int first,
                       int prep_row, int second, const char *item)
{
    int i, j;

    for (i = 0; i < story.action_count; i++) {
        const StoryAction *action = &story.actions[i];

        if (!has_verb(action, verb) || (also && !has_verb(action, also)) ||
            action->things[0] != first || action->things[1] != second)
            continue;
        if (second >= 0 && !(action->preps & 1u << prep_row))
            continue;
        for (j = 0; j < action->need_count; j++)
            if (!holds(&action->needs[j]))
                break;
        if (j < action->need_count)
            continue;
        if (item)
            say("%s: %s", item, action->text);
        else
            say("%s", action->text);
        for (j = 0; j < action->change_count; j++)
            make_so(&action->changes[j]);
        return true;
    }
    return false;
}

/*
 * Lets the story take over "take", "drop" or "examine" for one thing: it
 * carries out the story's action for that, if there is one whose "if:"
 * lines all hold. `listed` is true if the thing is one of several, as in
 * "take all". Returns false if the engine is to do the usual.
 */
static bool story_does(const char *verb, int i, bool listed)
{
    return run_action(verb, NULL, i, -1, -1,
                      listed ? story.objects[i].name : NULL);
}

static void examine_object(int i)
{
    const Object *object = &story.objects[i];
    const char *desc =
        current_desc(object->desc, object->variants, object->variant_count);
    bool described = desc && *desc;

    named = i;
    if (story_does("examine", i, false))
        return;
    if (described)
        say("%s", desc);
    if (!say_contents(i) && !described)
        say("You see nothing special about it.");
}

/*
 * The things the player named to take or drop in one command, as in "take
 * key, hook and lamp": the words for them, with "and" between one thing and
 * the next, and the words after "from" if there are any. count is 0 while
 * the command is for one thing or for "all". They are kept between lines in
 * case the player has to be asked which thing is meant by one of them.
 */
static struct {
    char *words[MAX_WORDS];
    int count;
    int next; /* the first of the words not yet dealt with */
    bool taking;
    char *holder[MAX_WORDS];
    int holder_count;
} several;

/*
 * Says what came of taking or dropping a thing. If it is one of several
 * the player named, `label` goes first to show which one.
 */
static void say_of(const char *label, const char *text)
{
    if (several.count)
        say("%s: %s", label, text);
    else
        say("%s", text);
}

/* The words with spaces between them. The caller frees the result. */
static char *join_words(char **words, int count)
{
    size_t size = 1;
    char *out;
    int i;

    for (i = 0; i < count; i++)
        size += strlen(words[i]) + 1;
    out = xrealloc(NULL, size);
    out[0] = '\0';
    for (i = 0; i < count; i++) {
        if (i > 0)
            strcat(out, " ");
        strcat(out, words[i]);
    }
    return out;
}

/*
 * Says why the thing the player's words are for can't be taken or dropped.
 * If it is one of several, those words go first to show which one.
 */
static void refuse(char **words, int count, const char *why)
{
    char *label = join_words(words, count);

    say_of(label, why);
    free(label);
}

static bool is_known(char *word);

/*
 * If one of the words is none the game knows, tells the player which, so
 * that a slip of the fingers can be told from a thing that is somewhere
 * else. Returns false if it knows them all.
 */
static bool unknown_word(char **words, int count)
{
    int i;

    for (i = 0; i < count; i++)
        if (!is_known(words[i])) {
            stumped("I don't know the word \"%s\".", words[i]);
            return true;
        }
    return false;
}

/*
 * Tells the player that the thing their words are for isn't to be seen
 * `where` it was looked for, which is "here" or "there". The words are
 * given back as the thing's name if each is a word some thing goes by,
 * which "it", "and" and "all" are not taken to be.
 */
static void cant_see(char **words, int count, const char *where)
{
    char *name, that[32];
    bool plain = true;
    int i;

    if (unknown_word(words, count))
        return;
    baffled = true;
    for (i = 0; i < count; i++)
        if (strcmp(words[i], "it") == 0 || strcmp(words[i], "and") == 0 ||
            !names_a_thing(words[i]))
            plain = false;
    name = join_words(words, count);
    sprintf(that, "You can't see that %s.", where);
    if (in_the_dark())
        say_of(name, "It is too dark to see.");
    else if (plain)
        say("You can't see any %s %s.", name, where);
    else
        say_of(name, that);
    free(name);
}

static void take_object(int i)
{
    named = i;
    if (story_does("take", i, several.count > 0))
        return;
    move_object(i, CARRIED);
    say_of(story.objects[i].name, several.count ? "taken." : "Taken.");
}

static void drop_object(int i)
{
    named = i;
    if (story_does("drop", i, several.count > 0))
        return;
    move_object(i, here);
    say_of(story.objects[i].name, several.count ? "dropped." : "Dropped.");
}

/* Scenery is only taken, or not, as a story's own action for it says. */
static void take_scenery(int i)
{
    named = i;
    if (!story_does("take", i, several.count > 0))
        say_of(story.objects[i].name, "You can't take that.");
}

static void examine(char **words, int count)
{
    int i;

    if (count == 0) {
        stumped("Examine what?");
        return;
    }
    i = pick_object(words, count, REACH, examine_object);
    if (i == NOTHING)
        cant_see(words, count, "here");
    else if (i != UNCLEAR)
        examine_object(i);
}

static void inventory(void)
{
    int count = objects_in(HELD);
    char *list;

    if (count == 0) {
        say("You are carrying nothing.");
        return;
    }
    list = name_objects(matches, count, "and");
    say("You are carrying %s.", list);
    free(list);
}

/* True if the words are "all" or "everything". */
static bool is_all(char **words, int count)
{
    return count == 1 && (strcmp(words[0], "all") == 0 ||
                          strcmp(words[0], "everything") == 0);
}

/*
 * Lists into matches the scenery the words describe that the story has an
 * action for taking. Returns how many there are.
 */
static int scenery_to_take(char **words, int count)
{
    int i, j, n = 0, found = find_objects(words, count, SCENERY);

    for (i = 0; i < found; i++)
        for (j = 0; j < story.action_count; j++)
            if (has_verb(&story.actions[j], "take") &&
                story.actions[j].things[0] == matches[i] &&
                story.actions[j].things[1] < 0) {
                matches[n++] = matches[i];
                break;
            }
    return n;
}

static bool take_several(char **words, int count, bool taking, char **holder,
                         int holder_count);

/* Takes things from the room, or drops things into it. */
static void take_or_drop(char **words, int count, bool taking)
{
    int from = taking ? LOOSE | RESTING | FELT : HELD;
    int to = taking ? CARRIED : here;
    Action *action = taking ? take_object : drop_object;
    int i, n;

    if (count == 0) {
        stumped(taking ? "Take what?" : "Drop what?");
        return;
    }
    if (take_several(words, count, taking, NULL, 0))
        return;

    if (is_all(words, count)) {
        n = name_match(objects_in(from));
        if (n == 0 && taking && in_the_dark())
            say("It is too dark to see what there is to take.");
        else if (n == 0)
            say(taking ? "There is nothing here to take."
                       : "You are carrying nothing.");
        for (i = 0; i < n; i++) {
            /* An action for an earlier one may have moved this one away. */
            if (!in_scope(&story.objects[matches[i]], from) ||
                story_does(taking ? "take" : "drop", matches[i], true))
                continue;
            move_object(matches[i], to);
            say("%s: %s", story.objects[matches[i]].name,
                taking ? "taken." : "dropped.");
        }
        return;
    }

    i = pick_object(words, count, from, action);
    if (i == UNCLEAR)
        return;
    if (i == NOTHING && taking) {
        if (name_match(find_objects(words, count, HELD))) {
            refuse(words, count, "You already have that.");
        } else if (name_match(find_objects(words, count, SCENERY))) {
            i = pick_match(scenery_to_take(words, count), take_scenery);
            if (i == NOTHING)
                refuse(words, count, "You can't take that.");
            else if (i != UNCLEAR)
                take_scenery(i);
        } else {
            cant_see(words, count, "here");
        }
        return;
    }
    if (i == NOTHING) {
        n = find_objects(words, count, LOOSE | SCENERY | RESTING);
        if (name_match(n)) {
            refuse(words, count, "You aren't carrying that.");
        } else if (!unknown_word(words, count)) {
            baffled = true;
            refuse(words, count, "You don't have that.");
        }
        return;
    }
    action(i);
}

/* Takes everything off or out of a piece of scenery. */
static void take_all_from(int holder)
{
    char *name;
    int i, n = 0;

    if (!is_open(&story.objects[holder])) {
        name = the_name(holder);
        say("%c%s isn't open.", toupper((unsigned char)name[0]), name + 1);
        free(name);
        return;
    }
    for (i = 0; i < story.object_count; i++)
        if (story.objects[i].holder == holder &&
            in_scope(&story.objects[i], RESTING))
            matches[n++] = i;
    name_match(n);
    if (n == 0)
        say("There is nothing there to take.");
    for (i = 0; i < n; i++) {
        /* An action for an earlier one may have moved this one away. */
        if (story.objects[matches[i]].holder != holder ||
            story_does("take", matches[i], true))
            continue;
        move_object(matches[i], CARRIED);
        say("%s: taken.", story.objects[matches[i]].name);
    }
}

/*
 * Takes something off or out of the scenery it is resting on, as in "take
 * crank from post", or everything, as in "take all from drawer".
 */
static void take_from(char **words, int count, char **holder, int holder_count)
{
    int found, i, on, n = 0;

    if (take_several(words, count, true, holder, holder_count))
        return;
    if (is_all(words, count)) {
        i = pick_object(holder, holder_count, SCENERY, take_all_from);
        if (i == NOTHING)
            cant_see(holder, holder_count, "here");
        else if (i != UNCLEAR)
            take_all_from(i);
        return;
    }
    found = find_objects(words, count, RESTING | FELT);
    for (i = 0; i < found; i++) {
        on = story.objects[matches[i]].holder;
        if (on >= 0 && describes(holder, holder_count, &story.objects[on]))
            matches[n++] = matches[i];
    }
    i = pick_match(n, take_object);
    if (i == UNCLEAR || (i == NOTHING && unknown_word(words, count)))
        return;
    if (i != NOTHING)
        take_object(i);
    else if (in_the_dark() || find_objects(holder, holder_count, SCENERY))
        cant_see(words, count, "there");
    else
        cant_see(holder, holder_count, "here");
}

/*
 * Takes or drops those of the several things the player named that are
 * still to be done, until there are no more or the player has to be asked
 * which thing is meant by one of them.
 */
static void take_rest(void)
{
    while (several.next < several.count && !question.count) {
        char **words = several.words + several.next;
        int n = 0;

        while (several.next + n < several.count &&
               strcmp(words[n], "and") != 0)
            n++;
        several.next += n + 1;
        if (n == 0)
            continue;
        if (several.holder_count)
            take_from(words, n, several.holder, several.holder_count);
        else
            take_or_drop(words, n, several.taking);
    }
}

static void forget_several(void)
{
    while (several.count > 0)
        free(several.words[--several.count]);
    while (several.holder_count > 0)
        free(several.holder[--several.holder_count]);
    several.next = 0;
}

/*
 * Carries out a command to take or drop several things, as in "take key,
 * hook and lamp from drawer"; a comma has been read as "and". Returns
 * false if the words are for one thing, as they are if they have no "and"
 * or are the name of something: "the salt and pepper".
 */
static bool take_several(char **words, int count, bool taking, char **holder,
                         int holder_count)
{
    int i, things = 0;

    for (i = 0; i < count; i++)
        if (strcmp(words[i], "and") != 0)
            things++;
    if (things == 0 || things == count ||
        find_objects(words, count, REACH | FELT) > 0)
        return false;

    for (i = 0; i < count; i++)
        several.words[several.count++] = copy_string(words[i]);
    for (i = 0; i < holder_count; i++)
        several.holder[several.holder_count++] = copy_string(holder[i]);
    several.taking = taking;
    take_rest();
    return true;
}

/* ------------------------------------------- the commands a story adds */

/*
 * Removes a particle such as the "up" of "pick up lamp" or "pick lamp up".
 * Returns false if it isn't there.
 */
static bool remove_particle(char **words, int *count, const char *particle)
{
    if (*count > 0 && strcmp(words[0], particle) == 0)
        memmove(words, words + 1, (size_t)(*count - 1) * sizeof *words);
    else if (*count == 0 || strcmp(words[*count - 1], particle) != 0)
        return false;
    (*count)--;
    return true;
}

/*
 * The story command being carried out: the verb and the joining word as
 * the player typed them, and the things named. It is kept between lines in
 * case the player has to be asked which thing is meant.
 */
static struct {
    char *verb;
    char *also;   /* a second verb, as in "push grating open", or NULL */
    char *prep;   /* NULL if the command names only one thing */
    int prep_row; /* that word's row in prepositions */
    char *second[MAX_WORDS]; /* the words for the second thing */
    int second_count;
    int first; /* the first thing, once it is known */
} command;

/* True if some action has the verb, and also the second verb if not NULL. */
static bool is_story_verb(const char *verb, const char *also)
{
    int i;

    for (i = 0; i < story.action_count; i++)
        if (has_verb(&story.actions[i], verb) &&
            (!also || has_verb(&story.actions[i], also)))
            return true;
    return false;
}

/*
 * Finds a verb of the story's actions that starts with the word. If
 * `after` is not NULL the verb must have a second word, and *after is set
 * to it; verbs before `from` in the story are passed over. Returns NULL if
 * there is none.
 */
static const char *find_story_verb(const char *word, const char **after,
                                   const char *from)
{
    size_t len = strlen(word);
    bool passed = from == NULL;
    int i, j;

    for (i = 0; i < story.action_count; i++)
        for (j = 0; j < story.actions[i].verb_count; j++) {
            const char *verb = story.actions[i].verbs[j];

            if (!passed) {
                passed = verb == from;
                continue;
            }
            if (strncmp(verb, word, len) != 0)
                continue;
            if (!after && (verb[len] == '\0' || verb[len] == ' '))
                return verb;
            if (after && verb[len] == ' ') {
                *after = verb + len + 1;
                return verb;
            }
        }
    return NULL;
}

/*
 * The joining word to ask for when the player has given a verb one thing
 * and the story only has actions that give it two. NULL if the story has
 * an action for the verb and that thing alone, or none that take two.
 */
static const char *joining_word(const char *verb, int first)
{
    const StoryAction *found = NULL;
    int i, row;

    for (i = 0; i < story.action_count; i++) {
        const StoryAction *action = &story.actions[i];

        if (!has_verb(action, verb))
            continue;
        if (action->things[0] == first && action->things[1] < 0)
            return NULL;
        if (action->things[1] >= 0 &&
            (!found || (found->things[0] != first &&
                        action->things[0] == first)))
            found = action;
    }
    if (!found)
        return NULL;
    for (row = 0; !(found->preps & 1u << row); row++)
        ;
    return prepositions[row][0];
}

/* True if a container takes a thing now: the thing is of a kind it holds. */
static bool takes_in(const Object *container, int thing)
{
    int i, j;

    for (i = 0; i < container->take_count; i++) {
        const Variant *line = &container->takes[i];

        if (line->when.text && !holds(&line->when))
            continue;
        if (lists_word(line->text, "anything"))
            return true;
        for (j = 0; j < story.fact_count; j++)
            if (story.facts[j].on && story.facts[j].thing == thing &&
                lists_word(line->text, story.facts[j].word))
                return true;
    }
    return false;
}

/*
 * Puts an object in a container, as in "put tin in drawer", or says why it
 * can't be done. `first` and `other` are their names. Returns false,
 * saying nothing, if the second thing is no container or the first is no
 * object.
 */
static bool put_in(int thing, int container, const char *first,
                   const char *other)
{
    Object *object = &story.objects[thing];
    const Object *holder = &story.objects[container];

    if (strcmp(command.verb, "put") != 0 || holder->take_count == 0 ||
        command.prep_row != find_preposition("in") || object->scenery)
        return false;
    if (!is_open(holder)) {
        say("%c%s isn't open.", toupper((unsigned char)other[0]), other + 1);
    } else if (!takes_in(holder, thing)) {
        say("%c%s won't go in %s.", toupper((unsigned char)first[0]),
            first + 1, other);
    } else {
        move_object(thing, NOWHERE);
        object->holder = container;
        object->prep = "in";
        object->moved = true;
        say("You put %s in %s.", first, other);
    }
    return true;
}

/* Does the command to the things the player named, if the story lets it. */
static void perform(int second)
{
    char *first, *other;
    const char *verb = command.verb, *prep;

    if (run_action(verb, command.also, command.first, command.prep_row,
                   second, NULL))
        return;
    first = the_name(command.first);
    if (second >= 0) {
        const Object *object = &story.objects[command.first];

        other = the_name(second);
        if (object->holder == second &&
            (command.prep_row == find_preposition("on") ||
             command.prep_row == find_preposition("in")))
            say("%c%s is already %s %s.", toupper((unsigned char)first[0]),
                first + 1, object->prep, other);
        else if (!put_in(command.first, second, first, other))
            say("You can't %s %s %s %s.", verb, first, command.prep, other);
        free(other);
    } else if ((prep = joining_word(verb, command.first)) != NULL) {
        stumped("%c%s %s %s what?", toupper((unsigned char)verb[0]),
                verb + 1, first, prep);
    } else if (strcmp(verb, "put") == 0) {
        stumped("Put %s where?", first);
    } else {
        say("You can't %s %s.", verb, first);
    }
    free(first);
}

static void first_chosen(int i)
{
    command.first = named = i;
    if (!command.prep) {
        perform(-1);
        return;
    }
    i = pick_object(command.second, command.second_count, REACH, perform);
    if (i == NOTHING)
        cant_see(command.second, command.second_count, "here");
    else if (i != UNCLEAR)
        perform(i);
}

/* Puts everything the player is carrying where they said: "put all in box". */
static void put_all(int second)
{
    int *held, i, n = objects_in(HELD);

    if (n == 0)
        say("You are carrying nothing.");
    /* A container that isn't open says so once, not for each thing. */
    if (n > 1 && !is_open(&story.objects[second]))
        n = 1;
    held = xrealloc(NULL, (size_t)n * sizeof *held);
    memcpy(held, matches, (size_t)n * sizeof *held);
    for (i = 0; i < n; i++) {
        command.first = held[i];
        perform(second);
    }
    free(held);
}

static void not_understood(void)
{
    stumped("I don't understand that. Type \"help\" to see what you can "
            "do.");
}

/*
 * Carries out a command whose verb comes from the story's actions: the
 * verb and a thing, or the verb and two things with a joining word between.
 */
static void story_command(char **words, int count)
{
    const char *verb = NULL, *particle, *also = NULL;
    Action *action;
    int i, split = 0, n = count - 1;

    /*
     * A verb of two words has its second word straight after the first or
     * at the end: "put out lantern", "put lantern out". The word is left
     * alone if it is part of a name: "the out tray".
     */
    if (n > 0 && find_objects(words + 1, n, REACH) == 0)
        while ((verb = find_story_verb(words[0], &particle, verb)) != NULL)
            if (remove_particle(words + 1, &n, particle))
                break;
    if (!verb)
        verb = words[0];
    count = n + 1;
    if (count == 1) {
        stumped("%c%s what?", toupper((unsigned char)verb[0]), verb + 1);
        return;
    }
    /*
     * "push grating open" and "push open grating" use two of an action's
     * verbs at once, unless the second is part of a name: "the open door".
     */
    if (count > 2 && find_objects(words + 1, count - 1, REACH) == 0) {
        if (is_story_verb(verb, words[count - 1])) {
            also = words[--count];
        } else if (is_story_verb(verb, words[1])) {
            also = words[1];
            count--;
            memmove(words + 1, words + 2,
                    (size_t)(count - 1) * sizeof *words);
        }
    }
    /* A joining word may also be part of a name: "the letter from home". */
    for (i = 1; i < count && !split; i++)
        if (find_preposition(words[i]) >= 0 &&
            find_objects(words + 1, count - 1, REACH) == 0)
            split = i;
    if (split == 1 || split == count - 1) {
        not_understood();
        return;
    }

    free(command.verb);
    command.verb = copy_string(verb);
    free(command.also);
    command.also = also ? copy_string(also) : NULL;
    free(command.prep);
    command.prep = split ? copy_string(words[split]) : NULL;
    command.prep_row = split ? find_preposition(words[split]) : -1;
    for (i = 0; i < command.second_count; i++)
        free(command.second[i]);
    command.second_count = 0;
    for (i = split + 1; split && i < count; i++)
        command.second[command.second_count++] = copy_string(words[i]);

    if (split && is_all(words + 1, split - 1) && strcmp(verb, "put") == 0) {
        words = command.second;
        n = command.second_count;
        action = put_all;
    } else {
        words++;
        n = (split ? split : count) - 1;
        action = first_chosen;
    }
    i = pick_object(words, n, REACH, action);
    if (i == NOTHING)
        cant_see(words, n, "here");
    else if (i != UNCLEAR)
        action(i);
}

static void help(void)
{
    say("Things you can type:\n"
        "  north, south, east, west, up, down, northeast and so on (or n, s, "
        "e, w, u, d, ne ...) to walk that way\n"
        "  look (or l) to describe where you are\n"
        "  examine THING (or x THING) to look closely at something\n"
        "  take THING to pick something up, or take all\n"
        "  drop THING to put something down, or drop all\n"
        "  inventory (or i) to list what you are carrying\n"
        "  anything else the story lets you do, such as turn THING or put "
        "THING on THING\n"
        "  quit (or q) to stop playing");
}

/*
 * Splits what the player typed into lower-case words, in place, leaving out
 * "the", "a" and the like. A comma counts as the word "and", as in "take
 * key, hook". Returns the number of words, or -1 if there are more than
 * MAX_WORDS.
 */
static int split_words(char *line, char **words)
{
    static char and_word[] = "and";
    char *p = line;
    int count = 0;

    for (;;) {
        char *word;

        while (*p && !is_word_char(*p) && *p != ',')
            p++;
        if (!*p)
            return count;
        if (*p == ',') {
            *p++ = '\0'; /* which also ends a word that it comes after */
            word = and_word;
        } else {
            size_t len;

            word = p;
            for (; is_word_char(*p); p++)
                *p = (char)tolower((unsigned char)*p);
            len = (size_t)(p - word);
            if (*p && *p != ',')
                *p++ = '\0';
            if (is_article(word, len))
                continue;
        }
        if (count == MAX_WORDS)
            return -1;
        words[count++] = word;
    }
}

/*
 * The command of the engine's own that a verb of one or two words stands
 * for, if it is one that is done to a thing, so that a story's action can
 * take it over for that thing: "take", "drop" or "examine". NULL if not.
 */
static const char *own_verb(const char *verb)
{
    if (strcmp(verb, "pick up") == 0)
        return "take";
    if (strcmp(verb, "put down") == 0)
        return "drop";
    if (strcmp(verb, "look at") == 0)
        return "examine";
    switch (find_verb(verb)) {
    case V_TAKE:
        return "take";
    case V_DROP:
        return "drop";
    case V_EXAMINE:
        return "examine";
    default:
        return NULL;
    }
}

/*
 * True if the word is a verb the engine carries out itself, which a story's
 * actions therefore can't start another verb with. "put" is left free for
 * "put crank on post"; the engine only takes it as "put down".
 */
static bool is_command_word(const char *word)
{
    Verb verb = find_verb(word);

    return verb != V_UNKNOWN && verb != V_PUT;
}

/*
 * True if the word is one the game knows: one that some thing in the story
 * goes by, or one that commands are made of.
 */
static bool is_known(char *word)
{
    int i, j;

    if (names_a_thing(word) || find_verb(word) != V_UNKNOWN ||
        is_reserved(word))
        return true;
    for (i = 0; i < story.action_count; i++)
        for (j = 0; j < story.actions[i].verb_count; j++)
            if (has_word(story.actions[i].verbs[j], word))
                return true;
    return false;
}

/*
 * True if one of the words is "it" and it can't stand for anything: the
 * player has named no thing yet, and no thing in the story is called that.
 */
static bool it_is_nothing(char **words, int count)
{
    int i;

    for (i = 0; i < count; i++)
        if (strcmp(words[i], "it") == 0)
            return it < 0 && !names_a_thing(words[i]);
    return false;
}

/*
 * The commands of a line that come after one the player was asked a
 * question about, as "go down" does in "take key then go down". They are
 * carried out once the player has answered. NULL if there are none.
 */
static char *waiting;

/* Carries out one line typed by the player. Returns false to stop playing. */
static bool carry_out(char *line)
{
    char *words[MAX_WORDS], **rest = words + 1;
    int count = split_words(line, words), n = count - 1, dir, i;
    int choices = question.count;
    bool story_verb;
    Verb verb;

    baffled = false;
    /* A question only waits for the very next line. */
    question.count = 0;
    if (choices && count > 0 && answer(words, count, choices)) {
        /* The question may have been about one of several things. */
        if (!question.count)
            take_rest();
        return true;
    }
    /* An answer is part of the command that asked, so "it" is as it was. */
    it = named;
    forget_several();
    free(waiting);
    waiting = NULL;

    if (count < 0) {
        stumped("That is too many words for me.");
        return true;
    }
    if (count == 0) {
        say("Type something to do, or \"help\" to see what you can do.");
        return true;
    }
    if (count == 1 && (dir = find_direction(words[0], true)) >= 0) {
        go(dir);
        return true;
    }

    verb = find_verb(words[0]);
    if (verb == V_PICK)
        verb = remove_particle(rest, &n, "up") ? V_TAKE : V_UNKNOWN;
    else if (verb == V_PUT)
        verb = remove_particle(rest, &n, "down") ? V_DROP : V_UNKNOWN;
    /* "put" is always a command, for "put tin in drawer". */
    story_verb = verb == V_UNKNOWN && (find_story_verb(words[0], NULL, NULL) ||
                                       strcmp(words[0], "put") == 0);
    if ((story_verb || verb != V_UNKNOWN) && it_is_nothing(rest, n)) {
        stumped("I don't know what you mean by \"it\".");
        return true;
    }
    if (story_verb) {
        story_command(words, count);
        return true;
    }

    switch (verb) {
    case V_GO:
        if (n == 0)
            stumped("Go where?");
        else if (n == 1 && (dir = find_direction(rest[0], true)) >= 0)
            go(dir);
        else
            stumped("I don't know which way that is.");
        break;
    case V_LOOK:
    case V_EXAMINE:
        if (verb == V_LOOK &&
            (n == 0 || (n == 1 && strcmp(rest[0], "around") == 0)))
            look();
        else if (n > 0 && find_preposition(rest[0]) >= 0 &&
                 find_objects(rest, n, REACH) == 0)
            /* "look at lamp", "look in drawer", "search in drawer" */
            examine(rest + 1, n - 1);
        else
            examine(rest, n);
        break;
    case V_TAKE:
        /* "take crank from post": the joining word, if any, is at rest[i]. */
        for (i = 1; i < n; i++)
            if (find_preposition(rest[i]) == find_preposition("from"))
                break;
        if (i >= n || find_objects(rest, n, REACH) > 0)
            take_or_drop(rest, n, true);
        else if (i == n - 1)
            take_or_drop(rest, n - 1, true); /* "take crank off" */
        else
            take_from(rest, i, rest + i + 1, n - i - 1);
        break;
    case V_DROP:
        take_or_drop(rest, n, false);
        break;
    case V_INVENTORY:
        inventory();
        break;
    case V_HELP:
        help();
        break;
    case V_QUIT:
        say("Goodbye.");
        return false;
    default:
        /*
         * The game knows the first word of "pick lock", and of "brass one"
         * in answer to a question, but not what to make of the command.
         */
        if (is_known(words[0]))
            not_understood();
        else
            stumped("I don't know the word \"%s\". Type \"help\" to see what "
                    "you can do.", words[0]);
        break;
    }
    return true;
}

/*
 * Carries out one command typed by the player, then shows the room again
 * if the command turned its darkness to light or its light to darkness.
 * Returns false to stop playing.
 */
static bool obey(char *line)
{
    int room = here;
    bool dark = in_the_dark();

    if (!carry_out(line))
        return false;
    if (here == room && in_the_dark() != dark) {
        putchar('\n');
        look();
    }
    return true;
}

/*
 * Steps through the commands of a line, cutting it up in place. A full
 * stop or the word "then" comes between one command and the next, as in
 * "take lamp, then go down. light lamp", unless "then" is what the story
 * calls some thing. NULL when there are no more commands.
 */
static char *next_command(char **cursor)
{
    static char then[] = "then";
    bool by_then = !names_a_thing(then);
    char *p = *cursor;

    for (;;) {
        char *start = p, *end = NULL, *word;

        while (*p && !end) {
            if (*p == '.') {
                end = p++;
            } else if (!is_word_char(*p)) {
                p++;
            } else {
                for (word = p; is_word_char(*p); p++)
                    ;
                if (by_then && same_word(then, word, (size_t)(p - word)))
                    end = word;
            }
        }
        if (!end)
            end = p;
        /* "take lamp, and then ..." is no more than "take lamp". */
        while (start < end && !is_word_char(*start))
            start++;
        for (;;) {
            while (start < end && !is_word_char(end[-1]))
                end--;
            for (word = end; start < word && is_word_char(word[-1]); word--)
                ;
            if (word == end || !same_word("and", word, (size_t)(end - word)))
                break;
            end = word;
        }
        *cursor = p;
        if (start < end) {
            *end = '\0';
            return start;
        }
        if (!*p)
            return NULL;
    }
}

/*
 * Carries out the commands of a line typed by the player, one after
 * another. It stops at one the player has to be asked a question about,
 * to go on with the rest when that is answered, and for good at one that
 * can't be made out. Returns false to stop playing.
 */
static bool obey_all(const char *line)
{
    char *todo = copy_string(line), *rest = todo, *text, *more;
    bool playing = true, later = false;

    while (playing && (text = next_command(&rest)) != NULL) {
        if (later)
            putchar('\n');
        later = true;
        playing = obey(text);
        if (waiting) {
            /* That was an answer, so what waited for it comes next. */
            more = xrealloc(NULL, strlen(waiting) + strlen(rest) + 2);
            sprintf(more, "%s.%s", waiting, rest);
            free(waiting);
            waiting = NULL;
            free(todo);
            rest = todo = more;
        }
        if (question.count) {
            waiting = copy_string(rest);
            break;
        }
        if (baffled) {
            if (playing && next_command(&rest))
                say("I stopped there, and left the rest of the line undone.");
            break;
        }
    }
    if (!later) {
        *todo = '\0';
        playing = obey(todo);
    }
    free(todo);
    return playing;
}

int main(int argc, char **argv)
{
    char *line;
    bool playing = true;

    if (argc != 2) {
        fputs("usage: lantern STORY-FILE\n", stderr);
        return 2;
    }
    load_story(argv[1]);

    if (story.title && *story.title) {
        say("%s", story.title);
        putchar('\n');
    }
    if (story.intro && *story.intro) {
        say("%s", story.intro);
        putchar('\n');
    }
    look();

    while (playing) {
        fputs("\n> ", stdout);
        fflush(stdout);
        line = read_line(stdin);
        if (!line) {
            putchar('\n');
            break;
        }
        playing = obey_all(line);
        free(line);
    }
    return 0;
}
