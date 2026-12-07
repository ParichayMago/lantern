# Checks scenery that is in more than one room.

start: store

room: store
name: Store
east if door is open: office
no east: The office door is shut.
west: yard

room: office
name: Office
dark:
west if door is open: store
no west: The door is shut.

room: yard
name: Yard
east: store

# One door, seen from both of the rooms it stands between.
scenery: door
name: the office door
desc: The door is shut.
desc if door is open: The door stands open.
in: store, office

scenery: lock
name: the lock
in: store and office

# Lit, it lights every room it is in.
scenery: fanlight
name: the fanlight
in: office  store

scenery: bell
name: the bell
desc if bell is in yard: The bell lies in the yard.
desc if bell is in office: The bell hangs over the door.
in: store office

object: key
name: a key
in: inventory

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

action: put key in lock
if: key is not in lock
text: The key slides into the lock.
then: key is in lock

action: polish fanlight
text: Light pours through the clean glass.
then: fanlight is lit

action: break door
text: The door falls off its hinges and is carried away.
then: door is nowhere
then: door is open

action: ring bell
if: key is in store
if: key is in office
text: The key jumps in the lock.

action: move bell
text: You carry the bell out to the yard.
then: bell is in yard
