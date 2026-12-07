# Checks "words for" lines, which give the engine's own commands more words.

words for examine: search, Check
words for take: nab

room: store
name: Store
north: yard

scenery: shelves
name: the shelves
desc: Bare boards.

object: hook
name: a hook
desc: A bent hook.

# An action can use the new word, and takes over the command by it.
object: sack
name: a sack

action: search sack
text: Nothing but dust in it.

room: yard
name: Yard
south: store

# The lines can come anywhere, and a command can have several.
words for go: run
words for look: gaze
words for examine: study
words for drop: ditch
words for inventory: stuff, pockets
words for quit: bye
words for help: hint
words for x: peer
words for take: get
