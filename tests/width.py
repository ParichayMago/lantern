# Checks that text is wrapped to the width of the terminal, and follows it
# when the terminal is resized. This needs a terminal, so the game is run
# on a pseudo-terminal whose width the test sets.

import fcntl
import os
import pty
import select
import struct
import subprocess
import sys
import termios


def set_width(fd, columns):
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 24, columns, 0, 0))


def read_reply(fd):
    """Returns the lines the game prints up to its next prompt."""
    text = ""
    while not text.endswith("\n> "):
        if not select.select([fd], [], [], 10)[0]:
            sys.exit("width: the game stopped answering after: %r" % text)
        text += os.read(fd, 4096).decode().replace("\r\n", "\n")
    return text.split("\n")[:-1]


def check(lines, columns, what):
    longest = max(len(line) for line in lines)
    # The game leaves the last column free, and a line of prose should come
    # within a long word of filling the rest.
    if not columns - 15 <= longest <= columns - 1:
        print("\n".join(lines))
        sys.exit("width: %s at %d columns has a longest line of %d"
                 % (what, columns, longest))


master, slave = pty.openpty()
set_width(slave, 40)
game = subprocess.Popen(["./lantern", "stories/cottage.story"],
                        stdin=subprocess.PIPE, stdout=slave, stderr=slave)
check(read_reply(master), 40, "the opening")

for columns in 100, 60, 25:
    set_width(slave, columns)
    game.stdin.write(b"look\n")
    game.stdin.flush()
    check(read_reply(master), columns, "the room")
    game.stdin.write(b"help\n")
    game.stdin.flush()
    check(read_reply(master), columns, "the help")

game.stdin.close()
sys.exit(game.wait())
