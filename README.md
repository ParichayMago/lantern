# lantern

A small engine for old-style text adventures, the kind where you type
`go north` or `take lamp`. You describe rooms, exits, objects and what the
player can do with them in a plain text story file, and lantern lets you
play it in the terminal.

## Building and playing

You need a C compiler and `make`.

```sh
make
./lantern stories/cottage.story
```

Text is wrapped to fit the terminal window, and follows the window if you
resize it while playing.

`make test` plays a few scripted sessions and checks what the engine prints.
One check, that text wraps to the window's width, needs `python3` and is
skipped without it.

## What the player can type

| Command | What it does |
| --- | --- |
| `north`, `south`, `east`, `west`, `up`, `down`, `northeast`, `northwest`, `southeast`, `southwest` | Walk that way. `go north` and the short forms `n`, `s`, `e`, `w`, `u`, `d`, `ne`, `nw`, `se`, `sw` work too. |
| `look` or `l` | Describe the room again. |
| `examine lamp`, `x lamp`, `look at lamp` | Look closely at something in the room or in your hands. `look in drawer` and `look on shelf` do the same, and show what is in or on it. |
| `take lamp`, `get lamp`, `pick up lamp` | Pick something up. `take key and hook` or `take key, hook, lamp` picks up each of them, and `take all` picks up everything in the room. `take crank from post` takes something off or out of a thing it has been put on or in, and `take all from drawer` takes everything. |
| `drop lamp`, `put down lamp` | Put something down. `drop key and hook` puts down each of them, and `drop all` puts down everything. |
| `put tin in drawer` | Put something into a container, if the story has one that takes it. `put all in drawer` puts in everything you are carrying that will go. |
| `inventory` or `i` | List what you are carrying. |
| `turn crank`, `put crank on post` and the like | Whatever else the story lets the player do. Each story adds its own commands; see [Making things happen](#making-things-happen). |
| `help` | Show the commands. |
| `quit` or `q` | Stop playing. |

The player can name an object by any words from its name, so a brass lamp
answers to `lamp`, `brass` or `brass lamp`. Capitals and words like `the`
are ignored.

When the game can't find a thing the player names, it says what it could
not match. A word that nothing in the story goes by is most likely a slip
of the fingers, and the game says which word it is. Words it knows, for a
thing that isn't in the room or in the player's hands, are given back:

```
> unlock dor with key
I don't know the word "dor".

> unlock door with key
You can't see any key here.
```

The first word of a command is treated the same way, so a command the story
has no word for is told from one that is put in a way the game can't follow:

```
> climb ladder
I don't know the word "climb". Type "help" to see what you can do.

> ladder climb
I don't understand that. Type "help" to see what you can do.
```

`it` is the thing the player last named in a command, so there is no need
to name it twice:

```
> take lamp
Taken.

> light it
You turn up the wick and put a match to it. The flame steadies behind the
glass.
```

That is the thing last taken, dropped or examined, or the first thing in a
command like `put crank on post`, whether or not the command could be done.
In such a command `it` can be either thing, and still means what it meant
before: after `examine post`, `put crank on it` puts the crank on the post.
`take all` and `drop all` only change what `it` is when there is just one
thing to take or drop. Until the player has named something, the game says
it doesn't know what `it` means.

If the words fit more than one thing equally well, the game asks which one
is meant, and the player can answer with a word or two that picks one out:

```
> take iron
Which do you mean: an iron key or an iron hook?

> hook
Taken.
```

An answer that still fits several of them gets the question again with
fewer choices. Anything that fits none of them is treated as a new command.

The player can take or drop several things in one command, with `and` or
commas between them, and is told what came of each:

```
> take key, hook and anchor
a brass key: taken.
an iron hook: taken.
I don't know the word "anchor".
```

`take key and coin from drawer` works the same way. If the game has to ask
which thing is meant by one of them, it goes on with the rest once the
player has answered. A name with `and` in it, such as a salt and pepper
set, is still one thing. Other commands are for one thing at a time.

A line can hold several commands, with `then` or a full stop between them.
They are carried out in order:

```
> take lamp then go north. drop lamp
Taken.

Garden
A small walled garden, more beans than flowers. The kitchen door is to the
south, and a tarred shed leans against the east wall.

You can see a green apple here.
Exits: south and east.

Dropped.
```

`and then` and `, then` do the same as `then`. If the game doesn't
understand one of the commands, or can't find the thing it names, it stops
there and says that it has left the rest of the line undone. A command it
understands but can't carry out, such as walking where there is no exit,
doesn't stop the rest. If it has to ask which thing is meant, the rest are
carried out once the player has answered.

## Writing a story

[stories/cottage.story](stories/cottage.story) is a complete small story
and the quickest way to see the format. A story file looks like this:

```
title: The Keeper's Cottage
intro: The lighthouse keeper has gone to the mainland for a few days and
  left you to mind her cottage.
start: kitchen

room: kitchen
name: Kitchen
desc: A warm kitchen with a flagstone floor. A door leads north into
  the garden.
north: garden

object: lamp
name: a brass lamp
desc: An old brass lamp with a glass chimney.

room: garden
name: Garden
desc: A small walled garden.
south: kitchen

object: note
name: a folded note
in: inventory
```

The rules:

- Every line is `key: value`. Lines that start with `#` are ignored, and
  so are blank lines, except inside text as described below.
- A line that starts with spaces continues the text of the line above, so
  a long description can run over several lines. This works for every key
  whose value is text to print, and for `words`. The lines are joined into
  one paragraph, which is wrapped to fit when it is printed.
- `room:` starts a room, `object:` starts an object, `scenery:` starts a
  piece of scenery and `action:` starts an action. The lines after it
  belong to that room, object, scenery or action, until the next one
  starts.
- The value after `room:`, `object:` or `scenery:` is its id, a single word
  that the rest of the file uses to refer to it. The player never sees ids.
  An object and a piece of scenery can't use the same id.
- An object or a piece of scenery is in the room it is written under, which
  is the nearest `room:` above it in the file. So write a room's own lines
  first, its name, description and exits, and then the things in it. An
  `in:` line puts a thing somewhere else instead.

Keys for the whole story, which can go anywhere in the file:

| Key | Meaning |
| --- | --- |
| `title` | Printed when the game starts. Optional. |
| `intro` | Printed after the title. Optional. |
| `start` | Id of the room the player starts in. Without it, the first room in the file. |
| `words for examine`, `words for take` and so on | More words the player can type for one of lantern's own commands. See [More words for a command](#more-words-for-a-command). |

Keys for a room:

| Key | Meaning |
| --- | --- |
| `name` | The heading printed for the room. Without it, the id. |
| `desc` | The description printed under the name. Optional. |
| `desc if ...` | A description to use in place of `desc` once something has happened. See [Descriptions that change](#descriptions-that-change). |
| `dark` | Makes the room dark, and is what the player reads there without a light. See [Dark rooms](#dark-rooms). |
| `is` | Words that are so of the room from the start, as in `is: lit`. See [Containers](#containers). |
| `north`, `south`, `east`, `west`, `northeast`, `northwest`, `southeast`, `southwest`, `up`, `down` | An exit: the id of the room that direction leads to. |
| `north if ...`, `down if ...` and so on | An exit that is only there once something has happened. See [Exits that open and close](#exits-that-open-and-close). |
| `no north`, `no down` and so on | What the player reads on trying to go that way when there is no exit, in place of "You can't go that way." |

Exits are one way. For the player to walk back, give the other room an
exit in the opposite direction.

A `no` line is for a direction the description suggests but the player
can't take:

```
room: yard
name: Mill Yard
desc: A cobbled yard. An iron grating covers a shaft in one corner.
north: store
no down: The grating is rusted shut.
```

```
> down
The grating is rusted shut.
```

The direction is not listed among the room's exits. A room can't have both
an exit and a `no` line for the same direction, unless the exit has an
`if`, as described under
[Exits that open and close](#exits-that-open-and-close).

Keys for an object:

| Key | Meaning |
| --- | --- |
| `name` | What the object is called, written as it should read in a sentence: `a brass lamp`, `some bread`. Without it, the id. |
| `desc` | What the player reads when examining it. Optional. |
| `desc if ...` | A description to use in place of `desc` once something has happened. See [Descriptions that change](#descriptions-that-change). |
| `words` | Extra words the player can call it by, separated by spaces. Optional. |
| `untouched` | A sentence printed for the object in its room until the player first picks it up. Optional. |
| `in` | Where the object starts, if not in the room it is written under: the id of a room, the id of a piece of scenery it starts inside, `inventory` if the player starts out carrying it, or `nowhere` if it is not in the game until an action brings it in. Optional. |
| `is` | Words that are so of the object from the start, as in `is: small`. See [Containers](#containers). |

### Objects that start somewhere particular

An object lying in a room is normally listed under the description, as in
"You can see a storm lantern here." `untouched` replaces that with a
sentence of your own for as long as nobody has moved the object:

```
object: lantern
name: a storm lantern
untouched: A storm lantern hangs on a nail by the mill door.
in: quay
```

```
Quay
Tarred planks run out over the mud.

A storm lantern hangs on a nail by the mill door.
Exits: south.
```

Once the player has picked the lantern up, it is listed the plain way
wherever it is dropped, even back on the quay.

### Paragraphs and line breaks

In any text except `name` and `words`, a blank line starts a new paragraph,
and a line that starts with `|` is printed on a line of its own instead of
being joined to the lines around it:

```
room: yard
name: Mill Yard
desc: A cobbled yard, slick with spray.

  Over the door hangs a sign:
  |    SALTREACH MILL
  |   FLOUR AND MEAL
  The paint is flaking.
```

```
Mill Yard
A cobbled yard, slick with spray.

Over the door hangs a sign:
   SALTREACH MILL
  FLOUR AND MEAL
The paint is flaking.
```

Like other text lines, a `|` line has to be indented. One space after the
`|` is dropped and any more are kept, so they can be used to indent or
centre the line. A `|` with nothing after it prints an empty line. A `|`
line too long for the window is wrapped like other text, and the wrapped
part keeps the line's indent.

### Scenery

Scenery is for the things a room's description mentions that the player
may want to look at: the millstones, the stove, the view from the window.
The player can examine scenery but can't pick it up, and it is left out of
the "You can see ... here" line, because the description already covers it.

```
room: kitchen
name: Kitchen
desc: A warm kitchen with a flagstone floor and a black iron stove.

scenery: stove
name: the black iron stove
desc: The stove ticks quietly as it cools. A kettle sits on top.
```

Scenery takes the same `name`, `desc`, `desc if`, `words`, `in` and `is`
keys as an object, except that `in` can't be `inventory` or another piece
of scenery. A `holds` line makes it a container, as described under
[Containers](#containers).

Unlike an object, a piece of scenery can be in several rooms at once. List
them all on its `in` line, with commas or spaces between them:

```
scenery: door
name: the office door
in: store, office
```

This is how to write something that stands between two rooms, as shown
under [A door between two rooms](#a-door-between-two-rooms).

### Extra words

The player can call an object or a piece of scenery by any words from its
name. `words` adds more, for other things the player is likely to type:

```
scenery: millstones
name: the great millstones
words: millstone stones stone
desc: Two wheels of French burr stone, each taller than you are.
in: grinding
```

Now `x millstone`, `x stones` and `x great stones` all work, as well as
`x millstones`. Each word is matched whole, so list the singular and the
plural if you want both. The extra words are never shown to the player.

This is also the way to make a detail of something answer to its own word.
If a desk's description mentions a drawer, `words: drawer` on the desk
makes `x drawer` show the desk. To give the drawer a description of its
own, make it a separate piece of scenery instead.

When the player's words fit more than one thing, a thing whose whole name
was typed wins, so `x key` means "a key" even if a door nearby has `key`
among its extra words. Failing that, a thing wins if the words have the
noun of its name among them. The noun is the last word of the name, or the
last before `of` or a joining word such as `from`: `crab` in "a dead crab",
`tin` in "a tin of grease". So `take crab` means the dead crab and not "a
crab pot". Otherwise the game asks which one is meant, as it does for
`take key` with "an iron key" and "a brass key" in the room.

The player can also use a thing's id as a word for it, but the id counts
for no more than one of its extra words. Calling the iron key `key` and the
brass one `brasskey` does not make `key` mean the iron one.

### More words for a command

Players reach for their own words: `search shelves`, `check hook`. A
`words for` line gives one of lantern's own commands more words, so that
they mean the same as the command wherever the player types them:

```
words for examine: search, check
words for take: steal
```

Now `search shelves`, `check the hook` and `search in drawer` do what
`examine` does. The line can go anywhere in the file, with commas or spaces
between the words, and a command can have several such lines.

The commands that can be given more words are `go`, `look`, `examine`,
`take`, `drop`, `inventory`, `help` and `quit`. Each word is a single word,
and can't be one that already means something else in what the player
types, such as `get`, `north` or `with`. A command of the story's own
needs no such line: its `action:` line lists as many verbs as you like, as
in `action: climb/scale ladder`.

In an `action:` line a new word means the command it was given to, just as
`get` means `take`. So with the line above, `action: search desk` is an
action for `examine desk`, as described under
[Changing what take, drop and examine do](#changing-what-take-drop-and-examine-do).

### Making things happen

An action is a command the story adds for the player, together with what
it changes. Here the player has to put a crank on a winding post and turn
it, which lifts a sluice gate and starts the mill wheel. The crank is an
object lying somewhere else in the mill, and the wheel is scenery in the
yard.

```
room: sluice
name: Sluice
desc: A plank walkway crosses the head of the millrace. A heavy sluice
  gate holds back the pond, and a rusty winding post stands beside it.
south: yard

scenery: gate
name: the sluice gate
desc: Oak boards black with age, shut tight in their grooves.

scenery: post
name: the rusty winding post
desc: An iron post geared to the gate. Its top is squared off to take a
  handle.

action: put crank on post
if: crank is not on post
text: The crank slides onto the squared top of the post with a clunk.
then: crank is on post

action: turn crank
if: crank is not on post
text: The crank turns nothing by itself. It needs something to fit on.

action: turn crank
if: gate is raised
text: The gate is as high as it will go.

action: turn crank
text: You throw your weight on the crank. The gate lifts a hand's breadth
  at a time, and the pond pours into the race.

  Down in the yard, the mill wheel groans and begins to turn.
then: gate is raised
then: wheel is turning
```

```
> turn crank
The crank turns nothing by itself. It needs something to fit on.

> put crank on post
The crank slides onto the squared top of the post with a clunk.

> turn crank
You throw your weight on the crank. The gate lifts a hand's breadth at a
time, and the pond pours into the race.

Down in the yard, the mill wheel groans and begins to turn.

> turn crank
The gate is as high as it will go.
```

Keys for an action:

| Key | Meaning |
| --- | --- |
| `action` | The command: a verb and the id of the thing it is done to, as in `turn crank`. With a second thing, a joining word goes between the two, as in `put crank on post`. |
| `if` | Something that has to be so for the action to happen. Optional, and there can be several `if` lines, which must all be so. |
| `text` | What the player reads when the action happens. |
| `then` | Something the action changes. Optional, and there can be several `then` lines. |

An action can be written anywhere in the file. It works wherever the
player can see the things it names, in the room or in their hands. If one
of them is somewhere else, the player reads "You can't see any crank here."

#### The command

The verb is a word of your choosing, or two words, as in `put out lantern`
or `turn on lamp`. With a verb of two words, the player can type the second
word before the thing or after it: `put out lantern` or `put lantern out`.

The verb can't start with a word that lantern carries out itself, such as
`go` or `look`. `put` is free to use, because lantern only acts on it in
`put down`. `take`, `drop` and `examine` can be used in one way, described
under
[Changing what take, drop and examine do](#changing-what-take-drop-and-examine-do).

The things are named by their ids. The player names them the usual way, so
if the crank has `words: handle`, then `turn handle` works too.

The joining word is one of `on`, `in`, `with`, `to`, `at`, `from`, `under`,
`over`, `through` and `behind`. The player can also type `onto` or `upon`
for `on`, `into` or `inside` for `in`, `using` for `with`, `off` for `from`
and `beneath` for `under`.

To let the player use other words for the same action, list them with `/`:

```
action: put/fit/hang crank on/over post
action: put out/blow out/douse lantern
```

Now `fit crank over post` and `hang crank on post` work as well, and so do
`blow out lantern` and `douse lantern`.

#### What `if` and `then` can say

| Line | As `if`, the action happens only when | As `then`, the action makes it so that |
| --- | --- | --- |
| `gate is raised` | the gate is raised | the gate is raised |
| `gate is not raised` | the gate is not raised | the gate is no longer raised |
| `crank is on post` | the crank is on the post | the crank is on the post |
| `crank is in loft` | the crank is in the room `loft` | the crank is in the room `loft` |
| `crank is in inventory` | the player is carrying the crank | the player is carrying the crank |
| `crank is nowhere` | the crank is not in the game | the crank is gone from the game |
| `crank is not on post`, `crank is not in inventory` and so on | the crank is not there | *(not allowed: say where it goes instead)* |

`raised` in `gate is raised` is a word you make up. Lantern doesn't know
what it means; it only remembers that an action has said it of the gate, so
that `if` lines can ask. The one word it does know is `lit`, which makes a
thing give light, as described under [Dark rooms](#dark-rooms). You can say such a word of a room, an object or a
piece of scenery, and say as many different words of it as you like.
Nothing is so when the game starts, unless an `is` line says it, as in
`is: small`. You can write `are` for `is` where it reads better, as in
`beans are watered`.

Each `if` or `then` line says one thing. For more, add more lines.

#### Which action happens

Several actions can be for the same command, like the three for
`turn crank` above. When the player types the command, lantern goes down
the file and carries out the first of them whose `if` lines are all so. So
write the special cases first and the usual case last.

If none of them can happen, or the story has no action for those things,
the player reads a plain refusal such as "You can't turn the rusty winding
post." To say something better, add an action that only has text:

```
action: turn post
text: You can't get a grip on the squared top with your bare hands.
```

#### Putting things on things

`then: crank is on post` leaves the crank on the post. It is listed there
when the player looks at the room or examines the post:

```
> look
Sluice
A plank walkway crosses the head of the millrace. A heavy sluice gate holds
back the pond, and a rusty winding post stands beside it.

On the rusty winding post is an iron crank.
Exits: south.
```

The player can still examine it and use it in commands, and can take it
back with `take crank` or `take crank from post`. Write `in` for something
that goes inside, as in `then: coin is in slot`, and it is listed as "In the
slot is a silver coin."

Only scenery can have things put on it or in it, and only objects can be
put there. A thing on scenery is also in the scenery's room, so with the
crank on the post, `if: crank is in sluice` is so.

An action like this puts one particular thing in one particular place. For
a drawer or a box that takes whatever the player chooses to put in it, see
[Containers](#containers).

#### Changing what take, drop and examine do

Lantern carries out `take`, `drop` and `examine` itself, but an action can
take one of them over for one particular thing. The player then reads the
action's text in place of the usual reply, and the thing stays where it is
unless a `then` line moves it. Here a dead crab on the shore can't be
picked up, and the crank won't come back off the post once the gate is up:

```
scenery: crab
name: a dead crab

action: take crab
text: You get as far as bending down. The smell changes your mind.

action: take crank
if: gate is raised
if: crank is on post
text: The weight of the gate holds the crank fast on the post.
```

```
> take crab
You get as far as bending down. The smell changes your mind.
```

```
> take crank
The weight of the gate holds the crank fast on the post.

> take all
an iron crank: The weight of the gate holds the crank fast on the post.
```

The action is used however the player asks: `get crab`, `pick up crab`,
`take crank from post` and `take all` all come to it. When its `if` lines
are not all so, lantern does the usual thing, so until the gate is raised
the crank comes off the post with "Taken."

- The action names one thing. `action: take crank from post` is not
  allowed; say where the thing has to be with an `if` line, as above.
- Any of the player's words for the command will do as the verb, and they
  all mean the same: `take`, `get`, `grab`, `remove` and `pick up`; `drop`
  and `put down`; `examine`, `x`, `inspect` and `look at`. You can list
  words of your own beside them, as in `action: take/prise crab`.
- An action for `take` is for a thing the player can see and isn't
  carrying, and it works for scenery as well as objects. An action for
  `drop` is for a thing the player is carrying.
- To let the thing be taken but say something of your own, move it
  yourself with `then: crank is in inventory`.
- An action for `examine` replaces the whole reply, including the list of
  what is on or in the thing. For a description that only needs to change,
  `desc if` is simpler; use an action when examining should change
  something, such as finding a key.

The other commands lantern carries out itself, such as `go`, `look` and
`inventory`, can't be taken over.

#### Descriptions that change

A room, an object or a piece of scenery can have `desc if` lines as well as
its `desc`. Each gives the description to use once something is so, written
the same way as an `if` line:

```
scenery: gate
name: the sluice gate
desc: Oak boards black with age, shut tight in their grooves.
desc if gate is raised: The gate hangs clear of the water, dripping.
```

```
> x gate
The gate hangs clear of the water, dripping.
```

If there are several, the first one in the file that is so is used, and the
plain `desc` is used when none of them is. Use this for a room whose
description mentions something an action changes, such as the gate here or
the mill wheel in the yard.

#### Exits that open and close

An exit can have an `if` in the same way. The exit is only there while
what the `if` says is so. Here an iron grating at the top of some rungs
is shut until the player pushes it open from underneath, in the sluice.
After that the player can climb up into the yard, and back down again:

```
room: sluice
name: Sluice
desc: A plank walkway crosses the head of the millrace. Iron rungs climb
  the wall to a grating overhead.
south: mill
up if grating is open: yard
no up: The grating at the top of the rungs is shut.

scenery: grating
name: the iron grating
desc: A square of iron bars at the top of the rungs, shut.
desc if grating is open: The grating stands open at the top of the rungs.

action: push/open/lift grating
if: grating is open
text: It is open already.

action: push/open/lift grating
text: You climb the rungs, set your shoulder to the bars and heave. The
  grating swings up and over with a clang.
then: grating is open

room: yard
name: Mill Yard
desc: A cobbled yard. An iron grating covers a shaft in one corner.
desc if grating is open: A cobbled yard. In one corner a shaft drops away
  beside an iron grating that has been thrown back.
north: store
down if grating is open: sluice
no down: The grating is rusted shut.
```

```
> up
The grating at the top of the rungs is shut.

> push grating
You climb the rungs, set your shoulder to the bars and heave. The grating
swings up and over with a clang.

> up
Mill Yard
A cobbled yard. In one corner a shaft drops away beside an iron grating that
has been thrown back.

Exits: north and down.
```

While the grating is shut, `up` is not listed among the sluice's exits and
the player reads the `no up` line on trying it. Without a `no` line the
player reads "You can't go that way."

Both rooms ask about the same `grating is open`, so one push opens the way
in both directions. An action with `then: grating is not open` would shut
it again.

The grating can only be pushed from the sluice, because that is the room
the scenery `grating` is in. In the yard the player can't see it to push
it. To let them look at it from above as well, give the yard a piece of
scenery of its own, with another id; its `desc if` can ask about
`grating is open` too. If it should open from either side, make it one
piece of scenery in both rooms instead, like the door in the next section.

A direction can have several `if` exits, and a plain exit as well. The
first `if` exit in the file that is so is the one the player takes, and
the plain exit when none of them is.

When an action lists both `push` and `open` among its verbs, as this one
does, the player can also type `push grating open` or `push open grating`.

#### A door between two rooms

A door is one thing seen from two rooms. Write it once, as scenery that is
in both, and its actions work from either side:

```
room: store
name: Store
east if door is open: office
no east: The office door is shut.

room: office
name: Office
west if door is open: store
no west: The door is shut.

scenery: door
name: the office door
desc: A panelled door, shut.
desc if door is open: The door stands open.
in: store, office

action: open door
if: door is open
text: It is open already.

action: open door
text: The door swings open.
then: door is open

action: close/shut door
if: door is open
text: The door clicks shut.
then: door is not open
```

The player can examine, open and close the door from the store and from
the office. Anything an action puts on or in scenery like this, such as a
key in its lock, can be seen and taken from every room the scenery is in.

An action that moves the scenery, as in `then: door is in yard`, leaves it
in that one room only.

#### Containers

A piece of scenery with a `holds` line is a container. The player can put
things in it and take them out again, without an action for each one. With
an `if`, the container is only open while what the `if` says is so:

```
scenery: drawer
name: the desk drawer
desc: The drawer is shut.
desc if drawer is open: The drawer is open.
holds if drawer is open: small

object: tin
name: a tin of grease
is: small
in: drawer

object: key
name: a brass key
is: small

object: ledger
name: a heavy ledger

action: open drawer
if: drawer is open
text: It is open already.

action: open drawer
text: The drawer slides open.
then: drawer is open

action: close/shut drawer
if: drawer is open
text: The drawer slides shut.
then: drawer is not open
```

```
> take tin
You can't see any tin here.

> put key in drawer
The desk drawer isn't open.

> open drawer
The drawer slides open.

> look in drawer
The drawer is open.
In the desk drawer is a tin of grease.

> put key in drawer
You put the brass key in the desk drawer.

> put ledger in drawer
The heavy ledger won't go in the desk drawer.

> close drawer
The drawer slides shut.

> take key
You can't see any key here.
```

What goes after `holds` is the kind of thing the container takes: here,
any object that `is small`. `small` is a word you make up, like `raised`.
An object's `is` line says such words of it from the start, and it can
list several: `is: small, flat`. A `holds` line can list several kinds
too, and takes an object that is any of them. `holds: anything` takes
every object.

While the drawer is not open, nothing in it is listed in the room, and the
player can't examine, take or use what is inside or put anything in. A
container whose `holds` line has no `if` is never shut:

```
scenery: basket
name: the wicker basket
holds: anything
```

`in: drawer` starts an object inside a piece of scenery, whether or not it
is a container.

An `is` line works for anything an action could make so. `is: open` on the
drawer would start it open, and `is: lit` on a lantern starts it lit. A
room can have an `is` line as well.

If the story has an action of its own for the command, such as
`action: put key in drawer`, that action happens instead whenever its `if`
lines are so.

Something lit gives no light while it is shut in a container.

#### Dark rooms

A room with a `dark` line is dark. Without a light the player can't see
the room, the things in it or its exits, and reads the `dark` text in
place of all of them:

```
room: pit
name: Wheel Pit
desc: Green walls drop to black water under the great wheel.
dark: It is black dark. Water drips somewhere close by.
up: yard
east: tunnel
```

The player can see in a dark room while something that `is lit` is in the
room or in their hands. So a lantern needs an action to light it, and
another to put it out:

```
object: lantern
name: a storm lantern
desc: A tin storm lantern. It is not lit.
desc if lantern is lit: The storm lantern burns with a steady flame.

action: light lantern
if: lantern is lit
text: It is burning already.

action: light lantern
text: You strike a match and the wick catches.
then: lantern is lit

action: put out/blow out/douse lantern
if: lantern is not lit
text: It isn't lit.

action: put out/blow out/douse lantern
text: You turn down the wick and the flame dies.
then: lantern is not lit
```

```
> down
It is black dark. Water drips somewhere close by.

> light lantern
You strike a match and the wick catches.

Wheel Pit
Green walls drop to black water under the great wheel.

Exits: east and up.

> put out lantern
You turn down the wick and the flame dies.

It is black dark. Water drips somewhere close by.
```

When a command brings light to the room the player is in, or takes it
away, the room is shown again, as it is here.

In the dark:

- The player can still walk. The exits work, and `no` lines still answer,
  but the exits aren't listed.
- The player can use what they are carrying, so the lantern can be lit in
  the dark.
- Anything else in the room is out of reach. On trying to examine, take or
  use it, the player reads "It is too dark to see."
- The one thing the player can do with something in the room is pick up
  again what they once carried and have put down there. So a player who
  drops the lantern unlit, or puts it out on the floor, can find it again
  by `take lantern` and is not stuck.

A lit thing lights the room it is lying in as well as the one the player
carries it into, and it goes on burning when it is put down. A room can be
lit too: `then: tunnel is lit` lights the room `tunnel` whatever the player
is carrying, until an action says `tunnel is not lit`.

A `dark:` line with nothing after it gives the room the text "It is pitch
dark. You can't see a thing."

#### Things that appear and disappear

An object or a piece of scenery with `in: nowhere` is not in the game when
it starts. An action brings it in by saying where it is, and takes
something out again with `is nowhere`:

```
object: coin
name: a silver coin
in: nowhere

action: shake sack
text: A silver coin drops out of the sack and rolls across the yard. The
  sack falls to pieces in your hands.
then: coin is in yard
then: sack is nowhere
```

### Mistakes in a story file

If the story file has mistakes, such as an exit to a room that doesn't
exist, lantern lists them with their line numbers and doesn't start the
game. Among the mistakes it catches in actions are an id that nothing has,
an `if` that asks about something no action's `then` ever makes so, an
action that can never happen because an earlier one for the same command
has no `if` lines, a dark room in a story where nothing is ever `lit`,
and a container for a kind of thing that nothing ever is.
