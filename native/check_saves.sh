#!/bin/sh
# Use two independent builds to exchange saves. The Wine prefix must be isolated.
set -eu
if [ "$#" != 3 ]; then
    echo "Usage: sh native/check_saves.sh GAME LINUX_TEST WINDOWS_TEST" >&2
    exit 2
fi
game=$(realpath "$1")
linux=$(realpath "$2")
windows=$(realpath "$3")
work=$(mktemp -d "${TMPDIR:-/tmp}/bhd-saves.XXXXXXXX")
echo "Save exchange in $work"
root=$(winepath -w "$game")
mkdir "$work/linux" "$work/windows"
"$linux" "$game" --write "$work/linux" > "$work/linux.log"
wine "$windows" "$root" --read "$(winepath -w "$work/linux")" > "$work/linux-to-windows.log"
wine "$windows" "$root" --write "$(winepath -w "$work/windows")" > "$work/windows.log"
"$linux" "$game" --read "$work/windows" > "$work/windows-to-linux.log"
for log in "$work"/*.log; do
    test "$(grep -c ' restored ' "$log")" = 28
done
for log in "$work"/*.log; do
    tr -d '\r' < "$log" | diff "$work/linux.log" -
done
echo "28 checkpoints exchanged in both directions"
