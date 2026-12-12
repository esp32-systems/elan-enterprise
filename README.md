# enterprise-plus

### Enterprise 128 Emulation on the ESP32-P4-PC board

This is an emulator for the Elan Enterprise 128 : its Z80, Nick (video) and Dave (sound, memory paging, interrupts) chips, the EXDOS disk card with its WD1770, the keyboard, joysticks and the tape input. It runs on the Olimex ESP32-P4-PC (HDMI, USB keyboard) and, with the same code, on a PC. EXOS 2.1, EXDOS 1.3 and IS-BASIC 2.1 are built in. `documents/limits.md` says how close it is to the real machine.

It is a basic emulation of the hardware, not cycle-exact : the Z80 runs a scanline's worth of cycles, then Nick and Dave catch up. The Z80 passes the ZEXDOC and ZEXALL instruction exercisers.

| | |
| :-: | --- |
| **Cartridges** | IS-BASIC 2.1 is built in and is the default. Any 16K to 64K cartridge ROM can be put in instead, or none (EXOS then starts its word processor). |
| **Disks** | Up to four drives (A: to D:) of disk images (`.img`, `.dsk`, 720K and other sizes), through EXDOS 1.3. Whatever is written to a disk goes into its image file straight away. |
| **Programs (.com)** | A `.com` file, plus any files next to it, is put on a disk made in memory, and loaded with `LOAD "A:NAME.COM"`. |
| **Tapes** | ep128emu `.tap` files and `.wav` recordings, on the tape input. |
| **Fast boot** | A cold start runs flat out through EXOS's memory test and logo, so BASIC is ready in about a second. It can be turned off. |
| **The menu (F12)** | Choose a cartridge, disk A: or B:, a tape or a program to run; reset; the memory size (64K to 2048K); fast boot; the CPU speed (4MHz to 32MHz in 4MHz steps, or as fast as it will go). The Enterprise stops while the menu is open. |
| **The debugger (F10)** | The Z80's registers, its code disassembled, the paging and memory. Step, step over, run to a breakpoint, reset. |
| **A PC keyboard** | Mapped to the Enterprise's by position. The arrow keys are the cursor keys and also joystick 1, with Right Alt as fire. |
| **USB gamepads** | Gamepad 1 is joystick 1 (and the cursor keys, fire is SPACE); gamepad 2 is joystick 2. |
| **The command line** | On the PC, everything the menu does is also a command-line option. |

### PC based emulator

The emulator is one set of library code. On the board the Enterprise runs on one of the ESP32-P4's cores; on a PC the same code runs in an SDL3 window, with the same menu and debugger. The SD card is a directory : the current directory, or `-storage <dir>` (`make run` uses `source/runtime/storage`). `build/enterprise --help` lists the options, and `run/` has scripts that show how to run it.

## Documents

- `documents/gettingstarted.md` : how to build and run it, the command line, loading disks, cartridges, programs and tapes, the menu and the debugger.
- `documents/limits.md` : what isn't emulated, or isn't emulated exactly.
- `documents/sources.md` : the information used to write it.
- `documents/library/*.md` : one page per part (z80, nick, dave, enterprise).
