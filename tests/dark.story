# Checks dark rooms, the things that light them, and verbs of two words.

start: yard

room: yard
name: Mill Yard
down: pit

object: lantern
name: a storm lantern
desc: A tin storm lantern. It is not lit.
desc if lantern is lit: The storm lantern burns with a steady flame.

object: sack
name: an old sack

object: rope
name: a coil of rope
in: inventory

room: pit
name: Wheel Pit
desc: Green walls drop to black water under the wheel.
dark: It is black dark, and something is dripping.
up: yard
east: tunnel
no west: You walk into a wet wall.

scenery: wheel
name: the mill wheel
desc: It hangs over you like a roof.

object: coin
name: a silver coin

# A dark room with no text of its own, which a lit room counts as light in.
room: tunnel
name: Tunnel
desc: A brick tunnel, ankle deep in water.
dark:
west: pit

scenery: bracket
name: the iron bracket

scenery: switch
name: the brass switch

action: light lantern
if: lantern is lit
text: It is burning already.

action: light lantern
text: The wick catches.
then: lantern is lit

action: put out / blow  out/douse/Turn Off lantern
if: lantern is not lit
text: It isn't lit.

action: put out/blow out/douse/turn off lantern
text: The flame dies.
then: lantern is not lit

action: put lantern on bracket
text: You hang the lantern on the bracket.
then: lantern is on bracket

action: turn on/press switch
text: Lamps flicker on along the tunnel roof.
then: tunnel is lit

action: turn off switch
text: The lamps go out.
then: tunnel is not lit

action: turn sack
text: You turn the sack inside out and back.
