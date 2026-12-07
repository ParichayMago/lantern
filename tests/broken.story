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

# Mistakes in actions, and in the things they test and change.

if: lamp is lit
then: lamp is lit
text: Nothing to do with an action.

room: mill
name: Mill
desc if: The wheel turns.
desc if wheel is turning: The wheel turns.
name if wheel is turning: Noisy Mill
north if gate is raised: yard
colour if wet: blue

object: crank
name: a crank

object: bucket
name: a bucket

scenery: post
name: the post
desc if crank is on bucket: A bucket hangs from it.
desc if post is in inventory: You are holding the post.
desc if crank is on mill: Never.
desc if crank is under post: Never.

scenery: gate
name: the gate
desc if gate is not raised: Shut.
desc if gate is open: Open.

action: turn
action: turn the crank
action: go crank
action: n crank
action: put crank down
action: on crank
action: turn/ crank
action: tu?rn crank
action: put crank beside post
action: put crank on/ post

action: turn crank
text: It turns.
text: It turns again.
  north: mill
north: mill
name: Turning

action: turn handle
text: It turns.

action: put crank on shelf
text: It balances there.
if: crank
if: crank is
if: crank is in
if: crank is not in inventory or post
if: winch is wound
if: winch is in mill
if: crank is in cellar
then: crank is not on post
then: gate is on post
then: gate is not raised
then: crank is nowhere and gate is raised
then: bucket is on gate

action: turn/wind crank
if: crank is on gate
text: Only "wind" can reach this one.

action: turn crank
if: crank is on gate
text: This one is never reached.

action: wind crank
if: post is oiled

# Mistakes in exits that have an "if".

room: race
north if: mill
no north if gate is raised: Shut.
south if gate is raised: weir
east if gate: mill
west if crank is on post: mill
up if crank is in inventory:

scenery: weed
down if gate is raised: mill

# Mistakes in dark rooms and in verbs of two words.

room: vault
name: Vault
dark: Black.
dark: Blacker.

object: torch
dark: Dim.

action: pick up/prise torch from weed
action: take off torch
action: blow out the torch
action: put out/ torch
action: blow right out torch
action: wave torch at/the weed

# Mistakes in putting scenery in several rooms.

object: rug
in: mill, vault

scenery: arch
in: mill, attic

scenery: beam
in: mill vault, mill

scenery: pipe
in: mill, nowhere

scenery: duct
in: inventory and mill

scenery: flue
in: ,

# Mistakes in containers and in "is:" lines.

action: fill bin
is: small
holds: small

object: purse
holds: small
is: small
is: flat
in: rug

scenery: bin
holds: tiny
holds if bin: small
holds if bin is open: small
is: in, nowhere
in: beam

object: pin
untouched: A pin glints.
in: bin

# Mistakes in "words for" lines, which give a command more words.

words for examine:
words for: search
words for climb: scale
words for examine: get, north, with, it, put
words for look: gaze
words for take: gaze
words for examine if bin is open: check
words for examine: peruse

action: gaze crank
text: It stares back.

action: peruse out crank
text: Nothing is written on it.
