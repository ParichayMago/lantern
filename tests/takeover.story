# Checks actions that take over "take", "drop" and "examine" for a thing.

start: shore

room: shore
name: Shore
desc: Shingle and weed.
north: sluice

# Scenery can't be taken, but an action can say something better.
scenery: crab
name: a dead crab
words: smelly
desc: It has been dead some time.

action: take crab
text: You get as far as bending down. The smell changes your mind.

# Only the scenery that has an action for taking it is asked about.
scenery: rock
name: a wet rock
words: smelly

scenery: pool
name: a rock pool
words: smelly

scenery: pot
name: a crab pot
words: smelly

action: grab pot
text: It is chained to the rock.

action: take/drain pool
if: bucket is in inventory
text: You bail the pool into the bucket, and tip it back.

object: shell
name: a whelk shell

object: bucket
name: a tin bucket

object: lantern
name: a storm lantern

action: put down lantern
if: lantern is lit
text: Not while it is burning; the wet would crack the glass.

action: light lantern
text: It catches.
then: lantern is lit

# An action can change things, whichever command it takes over.
action: look at/shake shell
if: pearl is nowhere
text: Something rattles in the shell, and a pearl drops into your palm.
then: pearl is in inventory

object: pearl
name: a small pearl
in: nowhere

# Taking the first of these takes the second out of the game.
object: weed
name: a strand of weed

object: fly
name: a sand fly

action: take weed
if: fly is in shore
text: A sand fly jumps off it and is gone.
then: fly is nowhere
then: weed is in inventory

room: sluice
name: Sluice
desc: A sluice gate and a winding post.
south: shore

scenery: gate
name: the sluice gate

scenery: post
name: the winding post

scenery: drawer
name: the drawer
holds: anything

object: crank
name: an iron crank

object: tin
name: a tin of grease
in: drawer

object: rag
name: an oily rag
in: drawer

action: pick up rag
text: It is too foul to touch.

action: put crank on post
if: crank is not on post
text: The crank slides onto the post.
then: crank is on post

action: turn crank
if: crank is on post
text: The gate lifts.
then: gate is raised

action: get crank
if: gate is raised
if: crank is on post
text: The weight of the gate holds the crank fast on the post.
