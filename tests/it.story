# Checks that "it" stands for the thing the player last named.

start: hut

room: hut
name: Hut
desc: A fisherman's hut.
north: yard

object: lantern
name: a storm lantern
desc: It smells of paraffin.

action: light lantern
if: lantern is not in inventory
text: You would need it in your hand.

action: light lantern
text: It catches.
then: lantern is lit

action: put out lantern
text: It goes out.
then: lantern is not lit

action: push/topple lantern
text: Better not.

object: brass
name: a brass key

object: iron
name: an iron key

scenery: hook
name: a hook
words: peg
desc: A cup hook, screwed into a beam.

scenery: nail
name: a rusty nail
words: peg

action: hang/put brass on hook
text: You hang the brass key on the hook.
then: brass is on hook

scenery: stove
name: a cold stove

room: yard
name: Yard
desc: A cobbled yard.
south: hut

object: bucket
name: a tin bucket

scenery: pump
name: a pump

action: take/work pump
text: The handle is rusted solid.
