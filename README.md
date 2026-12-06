# lantern

A small engine for old-style text adventures, the kind where you type
`go north` or `take lamp`. You describe rooms, exits and objects in a plain
text story file, and lantern lets you play it in the terminal.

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
| `examine lamp`, `x lamp`, `look at lamp` | Look closely at something in the room or in your hands. |
| `take lamp`, `get lamp`, `pick up lamp` | Pick something up. `take all` picks up everything in the room. |
| `drop lamp`, `put down lamp` | Put something down. `drop all` puts down everything. |
| `inventory` or `i` | List what you are carrying. |
| `help` | Show the commands. |
| `quit` or `q` | Stop playing. |

The player can name an object by any words from its name, so a brass lamp
answers to `lamp`, `brass` or `brass lamp`. Capitals and words like `the`
are ignored.

If the words fit more than one thing, the game asks which one is meant, and
the player can answer with a word or two that picks one out:

```
> take iron
Which do you mean: an iron key or an iron hook?

> hook
Taken.
```

An answer that still fits several of them gets the question again with
fewer choices. Anything that fits none of them is treated as a new command.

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
- `room:` starts a room, `object:` starts an object and `scenery:` starts
  a piece of scenery. The lines after it belong to that room, object or
  scenery, until the next one starts.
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

Keys for a room:

| Key | Meaning |
| --- | --- |
| `name` | The heading printed for the room. Without it, the id. |
| `desc` | The description printed under the name. Optional. |
| `north`, `south`, `east`, `west`, `northeast`, `northwest`, `southeast`, `southwest`, `up`, `down` | An exit: the id of the room that direction leads to. |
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
an exit and a `no` line for the same direction.

Keys for an object:

| Key | Meaning |
| --- | --- |
| `name` | What the object is called, written as it should read in a sentence: `a brass lamp`, `some bread`. Without it, the id. |
| `desc` | What the player reads when examining it. Optional. |
| `words` | Extra words the player can call it by, separated by spaces. Optional. |
| `untouched` | A sentence printed for the object in its room until the player first picks it up. Optional. |
| `in` | Where the object starts, if not in the room it is written under: the id of a room, or `inventory` if the player starts out carrying it. Optional. |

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

Scenery takes the same `name`, `desc`, `words` and `in` keys as an object,
except that `in` can only name a room.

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
among its extra words. Otherwise the game asks which one is meant.

If the story file has mistakes, such as an exit to a room that doesn't
exist, lantern lists them with their line numbers and doesn't start the
game.
