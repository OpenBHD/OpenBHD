#!/bin/sh
# Run two local Wine clients. Only loopback exists in the child network.
set -eu
umask 077
if [ "$#" -ne 2 ]; then
    echo 'Usage: sh pair.sh /path/to/CampaignCoop/LAN /path/to/bhd-lan' >&2
    exit 2
fi
game=$(realpath "$1")
client=$(realpath "$2")
test -x "$client"
test -f "$game/ccbh01.bms"
test -f "$game/dfbhd.exe"
work=$(mktemp -d /var/tmp/bhd-pair.XXXXXXXX)
echo "Private test directory $work"
cp "$(dirname "$0")/isolated.sh" "$work/"
cd "$work"
exec unshare --user --map-current-user --keep-caps --net sh ./isolated.sh "$game" "$client"
