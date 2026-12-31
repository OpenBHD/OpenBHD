#!/bin/sh
# Fixed coordinates for the private 1024x768 Wine clients.
set -eu
if [ "$#" -ne 3 ]; then
    echo 'Usage: sh control.sh TEST_DIRECTORY host|guest screenshot|host|join|leave' >&2
    exit 2
fi
case "$2" in
    host) export DISPLAY=:273 ;;
    guest) export DISPLAY=:274 ;;
    *) exit 2 ;;
esac
cd "$1"
test -f addresses.txt && test -f "$2/client.pid" && test ! -e stop || exit 1
export XAUTHORITY="$PWD/$2/auth"
test -f "$XAUTHORITY"
if [ "$3" = screenshot ]; then
    umask 077
    import -window root "$2/screen.png"
    echo "$PWD/$2/screen.png"
    exit
fi
window=$(xdotool search --onlyvisible --name '^Delta Force,  V1[.]4[.]0[.]20' | head -1)
test -n "$window"
geometry=$(xdotool getwindowgeometry --shell "$window")
echo "$geometry" | grep -qx 'WIDTH=1024'
echo "$geometry" | grep -qx 'HEIGHT=768'
xdotool windowfocus "$window"
click() {
    xdotool mousemove "$1" "$2" sleep .18 mousedown 1 sleep .14 mouseup 1 sleep .55
}
case "$2-$3" in
    host-host)
        click 565 686
        click 752 384
        click 759 734
        ;;
    guest-join)
        click 552 511
        sleep 2
        click 554 508
        click 555 294
        click 554 638
        ;;
    host-leave|guest-leave)
        xdotool key Escape sleep .55 key y
        ;;
    *) exit 2 ;;
esac
