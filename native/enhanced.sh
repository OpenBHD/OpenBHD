#!/bin/sh
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
if [ "$#" -eq 0 ]; then
    exec wine "$here/BHD64.exe" --enhanced
fi
game=$(winepath -w "$1")
shift
exec wine "$here/BHD64.exe" --enhanced "$game" "$@"
