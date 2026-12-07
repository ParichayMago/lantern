# Checks containers: scenery with "holds:" lines, and "is:" lines.

start: office

room: office
name: Office
desc: An untidy office.
desc if office is tidy: A tidy office.
is: tidy
down: cellar

scenery: desk
name: the desk

# Shut until an action opens it, and then it takes whatever is small.
scenery: drawer
name: the desk drawer
desc: The drawer is shut.
desc if drawer is open: The drawer is open.
holds if drawer is open: small

object: tin
name: a tin of grease
is: small
in: drawer

object: key
name: a key
is: small, flat

object: ledger
name: a heavy ledger

# Never shut, and takes anything.
scenery: basket
name: the basket
holds: anything

# Takes two kinds of thing, one of them only once the drawer is open.
scenery: slot
name: the slot
holds: flat
holds if drawer is open: heavy

action: open drawer
if: drawer is open
text: It is open already.

action: open drawer
text: The drawer slides open.
then: drawer is open

action: close/shut drawer
if: drawer is open
text: The drawer slides shut.
then: drawer is not open

action: rattle drawer
if: tin is in drawer
text: Something slides about inside.

action: rattle drawer
text: Nothing rattles.

action: weigh ledger
text: It is heavy.
then: ledger is heavy

# A story's own action comes before the container.
action: put key in basket
text: The key drops through the weave and lands on the floor.
then: key is in office

room: cellar
name: Cellar
desc: A bare cellar.
dark:
up: office

# Starts open, with something lit inside it.
scenery: chest
name: the chest
is: open
holds if chest is open: anything

object: candle
name: a candle
is: lit small
in: chest

action: shut chest
if: chest is open
text: The lid drops.
then: chest is not open

action: open chest
text: The lid creaks up.
then: chest is open
