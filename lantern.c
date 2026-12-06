/*
 * lantern - a small engine for old-style text adventures.
 *
 * It reads a story file describing rooms, exits and objects, then lets the
 * player walk around, look at things, and pick them up and drop them.
 * README.md describes the story file format.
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

typedef struct {
    char *target;  /* id of the room the exit leads to, NULL if no exit */
    char *refusal; /* what to say when there is no exit, NULL for the usual */
    int line;
    int to; /* index of that room, -1 if no exit */
} Exit;

typedef struct {
    char *id, *name, *desc;
    int line;
    Exit exits[DIR_COUNT];
} Room;

typedef struct {
    char *id, *name, *desc;
    int line;
    char *words;  /* extra words the player may call it by, or NULL */
    char *untouched; /* how it appears in its room until taken, or NULL */
    bool moved;      /* the player has picked it up at some time */
    bool scenery; /* part of its room: can be examined but not taken */
    char *where;  /* "in:" value: a room id or "inventory"; NULL if none */
    int home;     /* index of the room above it in the story file, or -1 */
    int where_line;
    int room; /* index of the room it is in now, or CARRIED */
} Object;

static struct {
    char *title, *intro;
    char *start;
    int start_line;
    Room *rooms;
    int room_count;
    Object *objects;
    int object_count;
} story;

static int here;     /* index of the room the player is in */
static int *matches; /* scratch space for find_objects, one per object */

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
    K_DESC, K_WORDS, K_UNTOUCHED, K_IN, K_EXIT, K_NO_EXIT
} Key;

typedef struct {
    const char *path;
    int line;
    int errors;
    enum { TOP, IN_ROOM, IN_OBJECT } block;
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
    "desc", "words", "untouched", "in"
};

static Key classify_key(const char *key, int *dir)
{
    int i;

    *dir = -1;
    for (i = 1; i < (int)(sizeof key_names / sizeof key_names[0]); i++)
        if (strcmp(key, key_names[i]) == 0)
            return (Key)i;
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

/* Splits "key: value" in place. Returns false if the line has no colon. */
static bool split_entry(char *line, char **key, char **value)
{
    char *colon = strchr(line, ':'), *c;

    if (!colon)
        return false;
    *colon = '\0';
    *key = trim(line);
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
    char *probe = copy_string(more), *key, *value;
    const char *gap = " ";
    bool bar = more[0] == '|';
    bool breaks_allowed = p->text_key != K_NAME && p->text_key != K_WORDS;
    int dir;
    size_t len;

    /* An indented "north: hall" would silently become part of a description. */
    if (!bar && split_entry(probe, &key, &value) && classify_key(key, &dir)) {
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
    p->block = IN_OBJECT;
}

/* Reports an exit or "no" line that is not among a room's own lines. */
static void misplaced_exit(Parser *p, const char *key, const Object *object)
{
    if (object && object->home >= 0)
        story_error(p, p->line, "\"%s:\" belongs to a room, but here it "
                    "comes under the %s \"%s\"; move it up to the room's own "
                    "lines, above the things in the room", key,
                    kind_of(object), object->id);
    else
        story_error(p, p->line, "\"%s:\" belongs to a room, so it must come "
                    "after a \"room:\" line", key);
}

static void parse_entry(Parser *p, const char *key, const char *value)
{
    Room *room =
        p->block == IN_ROOM ? &story.rooms[story.room_count - 1] : NULL;
    Object *object =
        p->block == IN_OBJECT ? &story.objects[story.object_count - 1] : NULL;
    int dir;
    Key kind = classify_key(key, &dir);
    const char *name;
    bool is_text = kind == K_TITLE || kind == K_INTRO || kind == K_NAME ||
                   kind == K_DESC || kind == K_WORDS ||
                   kind == K_UNTOUCHED || kind == K_NO_EXIT;

    if (kind == K_UNKNOWN) {
        story_error(p, p->line, "unknown key \"%s\"", key);
        return;
    }
    /* Text may start on the next line, indented; everything else may not. */
    if (!*value && !is_text) {
        story_error(p, p->line, "\"%s:\" needs a value", key);
        return;
    }

    switch (kind) {
    case K_TITLE:
        start_text(p, &story.title, kind, value);
        break;
    case K_INTRO:
        start_text(p, &story.intro, kind, value);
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
        if (room)
            start_text(p, kind == K_NAME ? &room->name : &room->desc, kind,
                       value);
        else if (object)
            start_text(p, kind == K_NAME ? &object->name : &object->desc,
                       kind, value);
        else
            story_error(p, p->line, "\"%s:\" must come after a \"room:\", "
                        "\"object:\" or \"scenery:\" line", key);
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
    case K_EXIT:
        if (!room) {
            misplaced_exit(p, key, object);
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

/* Turns the room ids used by exits, objects and "start:" into indices. */
static void resolve_story(Parser *p)
{
    int i, d;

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
        }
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
        } else if (strcmp(object->where, "inventory") != 0) {
            object->room = find_room(object->where);
            if (object->room < 0)
                story_error(p, object->where_line,
                            "%s \"%s\" is in \"%s\", which is not a room",
                            kind_of(object), object->id, object->where);
        } else if (object->scenery) {
            story_error(p, object->where_line, "scenery \"%s\" cannot be in "
                        "\"inventory\"; it has to be in a room", object->id);
        } else if (object->untouched) {
            story_error(p, object->where_line, "object \"%s\" starts in "
                        "\"inventory\", so its \"untouched:\" text would never "
                        "be printed", object->id);
        } else {
            object->room = CARRIED;
        }
    }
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
        char *s = line, *key, *value;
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
            if (split_entry(s, &key, &value))
                parse_entry(p, key, value);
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

/* printf, but word-wrapped and followed by a newline. */
static void say(const char *format, ...)
{
    va_list args, again;
    char *text;
    int len;

    va_start(args, format);
    va_copy(again, args);
    len = vsnprintf(NULL, 0, format, args);
    va_end(args);
    text = xrealloc(NULL, (size_t)len + 1);
    vsnprintf(text, (size_t)len + 1, format, again);
    va_end(again);
    print_wrapped(text);
    free(text);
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
 * The places an object can be for the player to act on it. Functions that
 * take a scope accept any of these added together.
 */
enum {
    LOOSE = 1,   /* lying in the current room, free to be taken */
    SCENERY = 2, /* part of the current room */
    HELD = 4     /* carried by the player */
};

static bool in_scope(const Object *object, int scope)
{
    if (object->room == CARRIED)
        return (scope & HELD) != 0;
    if (object->room != here)
        return false;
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

/*
 * How well the player's words describe an object: 2 if they are its whole
 * name or its id, 1 if each is in its name or its extra words, 0 if they
 * don't fit.
 */
static int describes(char **words, int count, const Object *object)
{
    const char *cursor, *word;
    size_t len;
    int i, name_words = 0;
    bool all_in_name = true;

    if (count == 1 && same_word(words[0], object->id, strlen(object->id)))
        return 2;

    cursor = object->name;
    while ((word = next_word(&cursor, &len)) != NULL)
        if (!is_article(word, len))
            name_words++;

    for (i = 0; i < count; i++) {
        if (has_word(object->name, words[i]))
            continue;
        if (!object->words || !has_word(object->words, words[i]))
            return 0;
        all_in_name = false;
    }
    return all_in_name && count == name_words ? 2 : 1;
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

enum { NOTHING = -1, UNCLEAR = -2 };

static void ask_question(void)
{
    char *list = name_objects(question.choices, question.count, "or");

    say("Which do you mean: %s?", list);
    free(list);
}

/*
 * Works out which single object in a scope the player means. Returns its
 * index, or NOTHING if no object fits. If several fit equally well it asks
 * the player which one is meant and returns UNCLEAR; answer() carries out
 * the action on the one the player then chooses.
 */
static int pick_object(char **words, int count, int scope, Action *action)
{
    int found = find_objects(words, count, scope);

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

static void look(void)
{
    const Room *room = &story.rooms[here];
    const char *exits[DIR_COUNT];
    char *list;
    int d, i, found, count = 0;

    say("%s", room->name);
    if (room->desc && *room->desc)
        say("%s", room->desc);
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

    count = 0;
    for (d = 0; d < DIR_COUNT; d++)
        if (room->exits[d].to >= 0)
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

    if (way->to < 0) {
        say("%s", way->refusal ? way->refusal : "You can't go that way.");
        return;
    }
    here = way->to;
    look();
}

static void examine_object(int i)
{
    const Object *object = &story.objects[i];

    if (object->desc && *object->desc)
        say("%s", object->desc);
    else
        say("You see nothing special about it.");
}

static void take_object(int i)
{
    story.objects[i].room = CARRIED;
    story.objects[i].moved = true;
    say("Taken.");
}

static void drop_object(int i)
{
    story.objects[i].room = here;
    say("Dropped.");
}

static void examine(char **words, int count)
{
    int i;

    if (count == 0) {
        say("Examine what?");
        return;
    }
    i = pick_object(words, count, LOOSE | SCENERY | HELD, examine_object);
    if (i == NOTHING)
        say("You can't see that here.");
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

/* Takes things from the room, or drops things into it. */
static void take_or_drop(char **words, int count, bool taking)
{
    int from = taking ? LOOSE : HELD;
    int to = taking ? CARRIED : here;
    Action *action = taking ? take_object : drop_object;
    int i, n;

    if (count == 0) {
        say(taking ? "Take what?" : "Drop what?");
        return;
    }

    if (count == 1 && (strcmp(words[0], "all") == 0 ||
                       strcmp(words[0], "everything") == 0)) {
        n = objects_in(from);
        if (n == 0)
            say(taking ? "There is nothing here to take."
                       : "You are carrying nothing.");
        for (i = 0; i < n; i++) {
            story.objects[matches[i]].room = to;
            story.objects[matches[i]].moved = true;
            say("%s: %s", story.objects[matches[i]].name,
                taking ? "taken." : "dropped.");
        }
        return;
    }

    i = pick_object(words, count, from, action);
    if (i == UNCLEAR)
        return;
    if (i == NOTHING && taking) {
        if (find_objects(words, count, HELD))
            say("You already have that.");
        else if (find_objects(words, count, SCENERY))
            say("You can't take that.");
        else
            say("You can't see that here.");
        return;
    }
    if (i == NOTHING) {
        if (find_objects(words, count, LOOSE | SCENERY))
            say("You aren't carrying that.");
        else
            say("You don't have that.");
        return;
    }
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
        "  quit (or q) to stop playing");
}

/*
 * Splits what the player typed into lower-case words, in place, leaving out
 * "the", "a" and the like. Returns the number of words, or -1 if there are
 * more than MAX_WORDS.
 */
static int split_words(char *line, char **words)
{
    char *p = line;
    int count = 0;

    for (;;) {
        char *word;

        while (*p && !is_word_char(*p))
            p++;
        if (!*p)
            return count;
        word = p;
        for (; is_word_char(*p); p++)
            *p = (char)tolower((unsigned char)*p);
        if (*p)
            *p++ = '\0';
        if (is_article(word, strlen(word)))
            continue;
        if (count == MAX_WORDS)
            return -1;
        words[count++] = word;
    }
}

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

typedef enum {
    V_UNKNOWN, V_GO, V_LOOK, V_EXAMINE, V_TAKE, V_DROP, V_PICK, V_PUT,
    V_INVENTORY, V_HELP, V_QUIT
} Verb;

static Verb find_verb(const char *word)
{
    static const struct {
        const char *word;
        Verb verb;
    } verbs[] = {
        {"go", V_GO},          {"walk", V_GO},          {"look", V_LOOK},
        {"l", V_LOOK},         {"examine", V_EXAMINE},  {"x", V_EXAMINE},
        {"inspect", V_EXAMINE}, {"take", V_TAKE},       {"get", V_TAKE},
        {"grab", V_TAKE},      {"drop", V_DROP},        {"pick", V_PICK},
        {"put", V_PUT},        {"inventory", V_INVENTORY},
        {"inv", V_INVENTORY},  {"i", V_INVENTORY},      {"help", V_HELP},
        {"quit", V_QUIT},      {"q", V_QUIT},
    };
    size_t i;

    for (i = 0; i < sizeof verbs / sizeof verbs[0]; i++)
        if (strcmp(word, verbs[i].word) == 0)
            return verbs[i].verb;
    return V_UNKNOWN;
}

/* Carries out one line typed by the player. Returns false to stop playing. */
static bool obey(char *line)
{
    char *words[MAX_WORDS], **rest = words + 1;
    int count = split_words(line, words), n = count - 1, dir;
    int choices = question.count;
    Verb verb;

    /* A question only waits for the very next line. */
    question.count = 0;
    if (choices && count > 0 && answer(words, count, choices))
        return true;

    if (count < 0) {
        say("That is too many words for me.");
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

    switch (verb) {
    case V_GO:
        if (n == 0)
            say("Go where?");
        else if (n == 1 && (dir = find_direction(rest[0], true)) >= 0)
            go(dir);
        else
            say("I don't know which way that is.");
        break;
    case V_LOOK:
        if (n == 0 || (n == 1 && strcmp(rest[0], "around") == 0))
            look();
        else if (strcmp(rest[0], "at") == 0)
            examine(rest + 1, n - 1);
        else
            examine(rest, n);
        break;
    case V_EXAMINE:
        examine(rest, n);
        break;
    case V_TAKE:
        take_or_drop(rest, n, true);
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
        say("I don't understand that. Type \"help\" to see what you can do.");
        break;
    }
    return true;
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
        playing = obey(line);
        free(line);
    }
    return 0;
}
