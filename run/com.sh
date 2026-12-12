#!/bin/sh
# *******************************************************************************************
#
#       An example : run a program (.com) from the storage (source/runtime/storage) on the
#       Enterprise. The name can be in a directory on the storage, or a full path on the PC.
#       Options after it are passed on.
#
#           run/com.sh "com/Jammin (1985)(Enterprise Computers).com"
#           run/com.sh com/mygame.com -memory 512
#
#       For a disk : run/enterprise.sh -disk disks/blank.img
#
# *******************************************************************************************

[ -n "$1" ] || { echo "Usage : $0 <program.com> [options]";exit 1; }
PROGRAM="$1";shift
exec "$(dirname "$0")/enterprise.sh" -com "$PROGRAM" "$@"
