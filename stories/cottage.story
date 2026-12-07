# The Keeper's Cottage - a tiny example story for lantern.
#
# Lines that start with # are comments. Every other line is "key: value".
# A line that starts with spaces carries on the text of the line above,
# so long descriptions can be spread over several lines. A blank line in
# the middle of such text starts a new paragraph.

title: The Keeper's Cottage
intro: The lighthouse keeper has gone to the mainland for a few days and
  left you to mind her cottage.

  "Make yourself at home," she said, and pressed a note into your hand.

# The room the player begins in. Without this line it is the first room.
start: kitchen


# A room starts with "room:" and an id, which is a single word that the
# rest of the file uses to refer to it. The player never sees the id.
# Exits name a direction and the id of the room it leads to.

room: kitchen
name: Kitchen
desc: A warm kitchen with a flagstone floor and a black iron stove. A door
  leads north into the garden, with a hook beside it for keys, and worn
  steps go down to the cellar.
north: garden
down: cellar

# The things in a room are written under it. An object starts with
# "object:" and an id. Write its name the way it should read in a
# sentence, with "a" or "some".
#
# "words:" lists extra words the player can use for something, on top of
# the words in its name. Here "take lantern" works as well as "take lamp".
#
# "untouched:" is a sentence printed for the object in its room until the
# player first picks it up. After that it is listed as "You can see a brass
# lamp here" wherever it is dropped.

object: lamp
name: a brass lamp
words: lantern
untouched: A brass lamp stands on the windowsill.
desc: An old brass lamp with a glass chimney. It is dented, but somebody
  polishes it often.
desc if lamp is lit: An old brass lamp with a glass chimney, burning with
  a steady yellow flame.

# A thing gives light while it "is lit". "lit" is the one word of this
# kind that lantern knows the meaning of: the cellar below is dark, and
# the player can only see there with something lit in the room or in
# their hands.
#
# A verb can be two words, like "put out". The player can type the second
# word before the thing or after it: "put out lamp" or "put lamp out".

action: light lamp
if: lamp is lit
text: The lamp is burning already.

action: light lamp
text: You turn up the wick and put a match to it. The flame steadies
  behind the glass.
then: lamp is lit

action: put out/blow out/douse lamp
if: lamp is not lit
text: The lamp isn't lit.

action: put out/blow out/douse lamp
text: You turn down the wick until the flame goes out.
then: lamp is not lit

# Scenery is something a room's description mentions that the player may
# want to look at. It is written like an object, but it can't be picked up
# and it isn't listed under the description, which already describes it.

scenery: stove
name: the black iron stove
words: kettle range
desc: The stove ticks quietly as it cools. A kettle sits on top.

scenery: hook
name: the hook
desc: A brass cup hook screwed into the door frame.


# "dark:" makes a room dark, and is what the player reads there without
# a light, in place of everything else about the room.

room: cellar
name: Cellar
desc: A cool, low cellar that smells of apples and damp stone. Empty
  shelves line the walls. Steps lead back up to the kitchen.
dark: It is too dark to see anything. The air is cool, and smells of
  apples and damp stone.
up: kitchen

object: key
name: a brass key
desc: A small brass key on a loop of string.

# An action is something more the player can do, here "put key on hook".
# It starts with "action:", a verb, and the id of the thing it is done to.
# With a second thing, a word such as "on", "in" or "with" goes between
# the two. A "/" gives the player a choice of words: "hang key on hook"
# works as well.
#
# "text:" is what the player reads. "then:" is what changes: here the key
# goes on the hook, where the player can see it and take it off again.
# "if:" lets the action happen only while what it says is so. Once the key
# is on the hook, the player is told it is already there.

action: put/hang key on hook
if: key is not on hook
text: You hang the key on the hook, where the keeper will look for it.
then: key is on hook


# A "no" line, like "no north:" here, gives the reply for a direction that
# has no exit, in place of "You can't go that way."

room: garden
name: Garden
desc: A small walled garden, more beans than flowers. The kitchen door is
  to the south, and a tarred shed leans against the east wall.
south: kitchen
east: shed
no north: The garden wall is too high to climb.

object: apple
name: a green apple

# "desc if" gives the description to use once something is so, in place
# of the plain "desc". Nothing is so until an action's "then:" makes it so.

scenery: beans
name: the beans
words: bean poles soil
desc: Rows of runner beans climb their poles. The soil looks dry.
desc if beans are watered: Rows of runner beans climb their poles, still
  dripping. The soil is dark and wet.


room: shed
name: Shed
desc: A cramped shed full of coiled rope and lobster pots. The only way
  out is back west to the garden.
west: garden

object: can
name: a watering can
desc: A dented zinc watering can, heavy with rainwater.
desc if beans are watered: A dented zinc watering can, empty now.

# "then: beans are watered" makes up the word "watered" for the beans and
# remembers it, so that "if:" and "desc if" can ask about it afterwards.
#
# When several actions are for the same command, the first one in the file
# whose "if:" lines are all so is the one that happens. So the action for
# beans that are already watered comes first, and the one with no "if:",
# which can always happen, comes last.

action: water beans with can
if: beans are watered
text: The soil is wet through already.

action: water beans with can
text: You tip the can along the rows until the soil is dark and the can
  runs dry.
then: beans are watered


# "in:" puts an object somewhere other than the room it is written under:
# in the room with that id, or in "inventory" if the player starts out
# carrying it.
#
# In the note's description, the lines that start with | are each printed
# on a line of their own instead of being joined into the sentence. Extra
# spaces after the | indent the line.

object: note
name: a folded note
desc: The note is in the keeper's square handwriting:
  |   Back on Thursday.
  |   Please water the beans.
in: inventory
