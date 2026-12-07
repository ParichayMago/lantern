# Checks taking and dropping several things in one command.

start: loft

room: loft
name: Loft
desc: A dusty loft.
down: pit

object: brass
name: a brass key

object: iron
name: an iron key

object: hook
name: a hook

object: lamp
name: an oil lamp

# "and" in a name doesn't make the name a list.
object: cruet
name: a salt and pepper set

# A story's action for taking a thing is carried out for it in a list.
object: wasp
name: a dead wasp

action: take wasp
text: You would rather not.

scenery: beam
name: a beam

scenery: nest
name: an old nest

action: take nest
text: It falls to dust in your fingers.

scenery: box
name: a box
holds: anything

object: coin
name: a coin
in: box

object: ring
name: a ring
in: box

room: pit
name: Pit
dark: It is pitch dark.
up: loft

object: bone
name: a bone

action: light lamp
text: The wick catches.
then: lamp is lit
