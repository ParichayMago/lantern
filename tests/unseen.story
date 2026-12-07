# Checks what the player is told when a thing they name isn't found: which
# word the game doesn't know, or which thing isn't to be seen.

start: store

room: store
name: Store
desc: A store room, with a door to the north.
north: office
down: vault

scenery: door
name: the office door

object: sacks
name: some sacks

action: unlock door with key
text: The lock turns.

room: office
name: Office
south: store

object: key
name: a small key

scenery: shelf
name: a shelf

room: vault
name: Vault
dark: It is pitch dark.
up: store

object: lamp
name: a lamp

action: light lamp
text: It catches.
then: lamp is lit
