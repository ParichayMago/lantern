# Checks several commands on one line, with "then" or full stops between.

start: loft

room: loft
name: Loft
desc: A dusty loft.
down: cellar

object: lantern
name: a storm lantern

action: light lantern
text: The wick catches.
then: lantern is lit

action: put out lantern
text: The flame dies.
then: lantern is not lit

object: hook
name: a hook

object: brass
name: a brass key

object: iron
name: an iron key

scenery: beam
name: a beam

room: cellar
name: Cellar
desc: A low cellar.
dark: It is pitch dark.
up: loft

object: cask
name: a cask
