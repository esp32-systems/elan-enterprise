# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   The Enterprise emulator : the board (make compile / upload) or the PC
#                   (make emulator / run)
#       Date :      12th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

include ../environment/system.make

APPNAME = enterprise
CPU_DEBUGGER = 1
#
#       make run : disks/ is the storage.
#
RUNARGS = -storage $(abspath $(ROOTDIR)../disks)

include $(BUILDENVDIR)board.make
