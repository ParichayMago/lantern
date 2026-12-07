# Checks paragraphs and lines kept on their own in text.

title: Saltreach
  | A Tide Mill Story
intro: The first paragraph of the intro is long enough that it has to
  be wrapped when it is printed, and it carries on over
  three lines of the story file.

  The second paragraph.

  # A comment between paragraphs is ignored.


  The third paragraph, after two blank lines and a comment.

room: yard
name: Mill Yard
desc: A cobbled yard. Over the door hangs a sign:
  |    SALTREACH MILL
  |   FLOUR AND MEAL
  The paint is flaking.

  | north: this line is text, not an exit
  |# and this is not a comment
  |
  A bar line too long to fit is still wrapped, like this one:
  |   one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen
  |no space after the bar
north: store
NO  Down: An iron grating covers the shaft.
  It is rusted shut.

  | CLANG
no up:
  You are not a gull.

room: store
name: Store
desc:

  | Only a sign.
south: yard

object: card
name: a calling
  card
desc:
  |   J. Pell
  |   Miller

  Nothing on the back.
  Then if you tilt it: still nothing.
untouched: A calling card is wedged in the door frame.
in: yard

object: sack
name: a sack of flour
untouched: A sack of flour slumps against the wall,
  split at one corner.

  | (It looks heavy.)
in: yard

object: pebble
name: a pebble
in: yard

object: rope
name: a coil of rope
untouched:
in: yard
