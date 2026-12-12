#!/bin/sh
# *******************************************************************************************
#
#       Run enterprise on the PC, with source/runtime/storage as its storage (SD card).
#
#       It is run in that directory, so file names are in it, and can have directories in
#       them ; a full path on the PC also works. Options are passed on, e.g.
#
#           run/enterprise.sh -disk disks/games.img -speed 8
#           run/enterprise.sh --help
#
#       The emulator itself is build/enterprise (make emulator in source/apps/enterprise, or make
#       emulators at the top) ; it can be run in any directory, which is then its storage,
#       or given one : build/enterprise -storage <dir> ...
#
# *******************************************************************************************

ROOT=$(cd "$(dirname "$0")/.." && pwd)
[ -x "$ROOT/build/enterprise" ] || make -C "$ROOT/source/apps/enterprise" emulator || exit 1
mkdir -p "$ROOT/source/runtime/storage"
cd "$ROOT/source/runtime/storage" || exit 1
exec "$ROOT/build/enterprise" "$@"
