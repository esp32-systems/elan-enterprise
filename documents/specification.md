Using /aux/claude/c65-emulator as a working base, implement a reproduction of the elan enterprise 128 as a dual design machine here - SDL3 + ESP32-P4-PC

Documentation is in this directory. Additionally you may consult mame and especially ep128emu https://github.com/istvan-v/ep128emu which is the most reliable source.

Add the debugger

Document in a similar fashion to the c65, write a sources.md documenting any sources you use.

create a system for loading cartridges such as BASIC. Cartridges and other games are at /home/paulr/Downloads/epsw

get the disk system working, and document how to load disks and carts from the command line. 

F12 should popup the menu, which should offer the choice of carts and disks in the runtime directory (SDL3) or SDCard or Flash (Hardware), reset, or memory size, also it should allow changing of the CPU Speed from the default in steps of 4Mhz up to as fast as it will go.

F10 should bring up the debugger.

Use the gamepad code to implement the joystick. The joystick should also be operateable by the Arrow keys, so cursor movement works as normal. 

Disks and carts should be insertable from the command line

Do not implement a control.py construct yet.

Hardware should be basic emulation, not cycle level accuracy. Disk I/O only needs to be emulated to a sufficient level to work, it does not have to implement the internals of the disk drive.

Do not copy code, but use it to produce new code in conjunction with the Nick and Dave technical documentation, the Exos2.0 documentation and other included.

Binaries are in the ep128 directory, these are the mame file names. Use as you think best.

Handle .com files and .tap tape files, selectable from the menu.

All menu options should be avvailable in the SDL3 version as command line options.

