# Checks how the player's words are matched to objects.

room: vault

object: key
name: a key
desc: A plain key.
in: vault

object: small
name: a small key
desc: A small key.
in: vault

object: bigkey
name: The Big Iron Key
desc: A big key.
in: vault

object: widget
name: some odd machinery
words: machine, gears
  cogs
in: vault

object: cup
name: a Café cup
in: vault

scenery: door
name: the big door
in: vault

# "key" here must not stop "x key" from meaning the object named "a key".
scenery: keyhole
name: the keyhole
words: hole lock key
desc: Too dark to see through.
in: vault
