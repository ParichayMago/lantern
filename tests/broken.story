# Every mistake the loader should catch, one per line where possible.

title: Broken
title: Broken again
name: Nowhere
north: hall
no north: A wall.
in: hall
  stray continuation
this line has no colon
colour: red

object: orphan

room: hall
desc: A hall.
words: corridor
  north: attic
north: attic
north: hall
south:

room: hall
room: two words
room: inventory

object: lamp
in: attic
in: hall

object: lamp
in: hall

object: ghost

scenery: lamp
in: hall

scenery: fog
in: inventory

scenery: mist
in: attic

scenery: haze

room: yard
untouched: A yard.
down: hall
no down: Rusted shut.
no up: Too high.
no up: Much too high.
up: hall
no east:
no sideways: What?

object: jar
north: hall
no  south: Shelves.

scenery: shelf
west: hall

object: sign
name: a painted

  sign
words: board
  | notice
untouched: A sign leans here.
untouched: A sign leans there.
in: inventory

scenery: wall
untouched: A wall stands here.
in: hall

start: attic
