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

`make test` plays a few scripted sessions and checks what the engine prints.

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
are ignored. If the words fit more than one thing, the game asks which one
is meant.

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

room: garden
name: Garden
desc: A small walled garden.
south: kitchen

object: lamp
name: a brass lamp
desc: An old brass lamp with a glass chimney.
in: kitchen
```

The rules:

- Every line is `key: value`. Blank lines are ignored, and so are lines
  that start with `#`.
- A line that starts with spaces continues the text of the line above, so
  a long description can run over several lines. This works for `title`,
  `intro`, `name` and `desc`.
- `room:` starts a room, `object:` starts an object and `scenery:` starts
  a piece of scenery. The lines after it belong to that room, object or
  scenery, until the next one starts.
- The value after `room:`, `object:` or `scenery:` is its id, a single word
  that the rest of the file uses to refer to it. The player never sees ids.
  An object and a piece of scenery can't use the same id.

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

Exits are one way. For the player to walk back, give the other room an
exit in the opposite direction.

Keys for an object:

| Key | Meaning |
| --- | --- |
| `name` | What the object is called, written as it should read in a sentence: `a brass lamp`, `some bread`. Without it, the id. |
| `desc` | What the player reads when examining it. Optional. |
| `in` | Id of the room the object starts in, or `inventory` if the player starts out carrying it. Required. |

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
in: kitchen
```

Scenery takes the same `name`, `desc` and `in` keys as an object, except
that `in` must be a room. The player can use any words from the name, so
this stove answers to `stove`, `iron stove` and so on.

If the story file has mistakes, such as an exit to a room that doesn't
exist, lantern lists them with their line numbers and doesn't start the
game.
