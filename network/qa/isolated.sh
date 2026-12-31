#!/bin/sh
# Invoked by pair.sh inside a newly created user and network namespace.
set -eu
umask 077
test "$(readlink /proc/self/ns/net)" != "$(readlink /proc/1/ns/net)"
test "$(ip -o link show | wc -l)" -eq 1
ip link set lo up
test -z "$(ip route)"
ip route add broadcast 255.255.255.255 dev lo src 127.0.0.1
ip -o addr show > addresses.txt
base=$1
browser=$2
work=$PWD
unset WAYLAND_DISPLAY WAYLAND_SOCKET DBUS_SESSION_BUS_ADDRESS SESSION_MANAGER
export TMPDIR="$work" WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d"
export PULSE_SERVER="unix:$work/none" XDG_SESSION_TYPE=x11
xservers=""
finish() {
    for role in host guest; do
        if test -d "$work/$role/prefix"; then
            WINEPREFIX="$work/$role/prefix" wineserver -k || true
        fi
    done
    for pid in $xservers; do kill "$pid" 2>/dev/null || true; done
}
trap finish EXIT
trap 'exit 1' TERM INT HUP
launch() {
    role=$1
    display=$2
    test ! -e "/tmp/.X11-unix/X$display"
    dir="$work/$role"
    mkdir -m700 "$dir" "$dir/home" "$dir/runtime"
    export DISPLAY=":$display" HOME="$dir/home" XAUTHORITY="$dir/auth"
    export WINEPREFIX="$dir/prefix" XDG_RUNTIME_DIR="$dir/runtime"
    touch "$XAUTHORITY"
    xauth add "$DISPLAY" . "$(mcookie)"
    Xvnc "$DISPLAY" -geometry 1280x1024 -depth 24 -auth "$XAUTHORITY" -nolisten tcp \
        -rfbport -1 -rfbunixpath "$dir/view" -rfbunixmode 0600 -SecurityTypes None \
        >"$dir/display.log" 2>&1 &
    pid=$!
    xservers="$xservers $pid"
    sleep 1
    kill -0 "$pid"
    xdpyinfo >/dev/null
    wineboot -i >"$dir/boot.log" 2>&1
    target="$WINEPREFIX/drive_c/Test"
    mkdir "$target"
    for file in "$base"/*.pff "$base"/*.PFF "$base"/*.dll "$base"/*.DLL \
                "$base"/dfbhd.exe "$base"/dfv.cfg "$base"/dfvplr.sav "$base"/ccbh01.*; do
        test -f "$file" || continue
        cp --reflink=auto "$file" "$target/"
    done
    if [ "$role" = host ]; then
        if [ ! -f "$target/ccbh01.wac" ]; then
            cp "$base/HostScripts/ccbh01.wac" "$target/"
        fi
    else
        rm -f -- "$target/ccbh01.wac"
    fi
    chmod u+w "$target/dfv.cfg" "$target/dfvplr.sav"
    sed -i -E 's/^dedicated[[:space:]]*=.*/dedicated        = 0\r/;s/^mp_service[[:space:]]*=.*/mp_service       = 2\r/;s/^mp_gametype[[:space:]]*=.*/mp_gametype      = 2\r/;s/^maxplayers[[:space:]]*=.*/maxplayers       = 4\r/' "$target/dfv.cfg"
    (cd "$target"; exec wine dfbhd.exe) >"$dir/client.log" 2>&1 &
    echo "$!" >"$dir/client.pid"
}
launch host 273
launch guest 274
echo 'Both clients launched'
while [ ! -e stop ]; do
    stamp=$(date -u '+%T')
    result=$("$browser" --host 127.0.0.1 --coop)
    printf '%s  %s\n' "$stamp" "$result" >>listings.txt
    sleep 1
done
