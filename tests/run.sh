#!/bin/sh
# Plays each test through the engine and compares what it prints with the
# matching tests/*.expected file. Run it with "make test".

cd "$(dirname "$0")/.." || exit 1
failed=0

check() {
    name=$1
    shift
    if "$@" 2>&1 | diff -u "tests/$name.expected" -; then
        echo "ok    $name"
    else
        echo "FAIL  $name"
        failed=1
    fi
}

play() {
    ./lantern "$1" < "$2"
}

check walkthrough play stories/cottage.story tests/walkthrough.in
check words play tests/words.story tests/words.in
check nouns play tests/nouns.story tests/nouns.in
check answers play tests/answers.story tests/answers.in
check text play tests/text.story tests/text.in
check actions play tests/actions.story tests/actions.in
check dark play tests/dark.story tests/dark.in
check shared play tests/shared.story tests/shared.in
check container play tests/container.story tests/container.in
check takeover play tests/takeover.story tests/takeover.in
check it play tests/it.story tests/it.in
check several play tests/several.story tests/several.in
check then play tests/then.story tests/then.in
check unseen play tests/unseen.story tests/unseen.in
check verbs play tests/verbs.story tests/verbs.in
check broken ./lantern tests/broken.story

if ! command -v python3 > /dev/null; then
    echo "skip  width (it needs python3)"
elif python3 tests/width.py; then
    echo "ok    width"
else
    echo "FAIL  width"
    failed=1
fi

if ./lantern tests/broken.story 2>/dev/null; then
    echo "FAIL  a broken story should make lantern exit with an error"
    failed=1
fi

exit $failed
