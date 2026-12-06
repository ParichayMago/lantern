# Checks that the player can answer a "Which do you mean" question.

room: loft
name: Loft
north: stair

room: stair
name: Stair
south: loft

object: key
name: an iron key
desc: A heavy key.
in: loft

object: hook
name: an iron hook
desc: A sharp hook.
in: loft

object: bead1
name: a red glass bead
in: loft

object: bead2
name: a red clay bead
in: loft

object: bead3
name: a blue glass bead
in: loft

# "north" answers a question about these doors, though it is also a command.
scenery: door1
name: the north door
desc: The north door is ajar.
in: loft

scenery: door2
name: the south door
desc: The south door is nailed shut.
in: loft
