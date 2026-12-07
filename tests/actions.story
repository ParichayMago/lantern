# Checks actions: the commands a story adds, and what they change.

start: yard

room: yard
name: Mill Yard
desc: The mill wheel hangs still in its pit.
desc if wheel is turning: The mill wheel rumbles round in its pit.
up: loft
north: sluice
# The first "if" exit that is so is the one used, and the plain one if none
# of them is.
east if grating is open: sluice
east if wheel is turning: loft
east: yard
down if grating is open: sluice
no down: The grating is rusted shut.

scenery: wheel
name: the mill wheel
desc: The wheel hangs still.

  Its paddles are dry.
desc if wheel is turning:
  The wheel turns steadily.

# The first "desc if" that is so is the one used, even above the plain one.
scenery: lever
name: the lever
desc if coin is in inventory: The lever has done its work.
desc if lever is down: The lever is down.
desc: The lever is up.

# Not in the game until the lever puts it in the yard.
object: coin
name: a silver coin
untouched: A silver coin lies where it fell.
in: nowhere

action: Pull/PUSH lever
if: lever is not down
text: The lever drops, and something falls out of the wall.
then: lever is down
then: coin is in yard

action: pull/push lever
if: coin is not in yard
if: lever is down
text: The lever comes back up.
then: lever is not down

action: pull/push lever
if: lever is down
text: The lever comes back up. The wall swallows the coin again.
then: lever is not down
then: coin is nowhere

room: loft
name: Loft
down: yard

object: crank
name: an iron crank
words: handle
untouched: An iron crank hangs from a nail.

object: bar
name: an iron bar

object: sack
name: an old sack
desc: It is coming apart at the seams.

object: nail
name: a bent nail
in: nowhere

action: shake sack
if: sack is in inventory
text: A bent nail drops out of the sack into your hand, and the sack
  falls to pieces.

  | Clink.
then: nail is in inventory
then: sack is nowhere

action: shake sack
text: You would have to pick it up first.

room: sluice
name: Sluice
desc: A sluice gate holds back the pond.
desc if gate is raised: The pond pours away under the raised sluice gate.
south: yard
UP IF grating is open: yard
no up: The grating at the top of the rungs is shut.

# An exit that an action opens, and another closes again.
scenery: grating
name: the grating
desc: The grating is shut.
desc if grating is open: The grating stands open.

action: push/open grating
if: grating is open
text: It is open already.

action: push/open grating
text: The grating swings up and over with a clang.
then: grating is open

action: pull/shut grating
if: grating is open
text: You drag the grating shut over your head.
then: grating is not open

scenery: gate
name: the sluice gate
desc: The gate is shut tight.
desc if gate is raised: The gate hangs clear of the water.

scenery: post
name: the rusty winding post
desc: Its top is squared off to take a handle.

# "in" is part of this name as well as a word that joins two things.
scenery: ring
name: the rusty ring in the wall

action: put/fit crank on/over post
if: crank is not on post
text: The crank slides onto the top of the post.
then: crank is on post

action: put bar in ring
text: The bar slots through the ring.
then: bar is in ring

action: turn/wind crank
if: crank is not on post
text: The crank turns nothing by itself.

action: turn/wind crank
if: gate is raised
text: The gate is as high as it will go.

action: turn/wind crank
text: The gate lifts, and down in the yard the mill wheel begins to turn.
then: gate is raised
then: wheel is turning

action: turn post
if: crank is not on post
text: You can't get a grip on it with your bare hands.

# A thing resting on scenery in a room counts as being in that room.
action: knock post
if: crank is in sluice
if: crank is not in inventory
text: The crank rattles.

action: tie sack to post
text: You tie the sack to the post, then think better of it and untie it.
