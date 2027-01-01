# Using the Enterprise emulator

This emulates the Elan Enterprise 128, a 1985 Z80 home computer. It starts EXOS 2.1 and IS-BASIC 2.1, with EXDOS 1.3 for disks.

There are two ways to run it, and they behave the same :

- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard and an SD card. USB gamepads (the joysticks) are optional.
- **The PC** : the same emulator in an SDL3 window, on Linux (or Windows).

## What you need

- The source, and the tools to build it : CMake, a C compiler and SDL3 for the PC; PlatformIO for the board. The makefiles are in `source/environment`.
- The three ROMs. `roms.md` lists them and says where they go. They aren't included.

`install.md` has how to install a ready made version instead.

## Running it on the PC

In `source/enterprise` :

```
make run
```

This builds it and opens a window, and IS-BASIC is ready in about a second. That is fast boot : after a cold reset the machine runs flat out through EXOS's memory test (`TESTING FF`, `FE` … one 16K segment at a time), a key is pressed for the ENTERPRISE logo, and it goes back to its normal speed once BASIC has started. With fast boot off (`-fastboot off`, or the menu), it starts as a real Enterprise does : about 5 seconds of memory test, then the logo, which waits for a key.

Options go after `ARGS=`, in quotes : `make run ARGS="-disk games.img -speed 8"`. The built program is `build/enterprise` (at the top level), and `make run` uses `disks/` as its storage.

| Option | Does |
| --- | --- |
| `<file>` | Start this file, from anywhere on the PC. It can be before or after the options |
| `-start <file>` | Start one that is on the storage |
| `-cart <file>` | Put a cartridge (a 16K to 64K ROM file) in. `-cart none` for no cartridge (EXOS starts the word processor); `-cart basic` for BASIC 2.1, which is the default |
| `-load <file>` | A program, cartridge, disk or tape, as its extension says |
| `-disk <image>` | The disk in drive A: (`-diska` also works) |
| `-diskb`, `-diskc`, `-diskd <image>` | The disks in drives B:, C: and D: |
| `-com <file>` | Run a program (`.com`). See below |
| `-tape <file>` | Put a tape (`.tap` or `.wav`) in, and type `LOAD "TAPE:"` |
| `-memory <K>` | 64, 128 (the default), 256, 512, 1024 or 2048 |
| `-speed <MHz>` | 4 (the default), 8, 12 … 32, 0 or `max` for as fast as it will go |
| `-type <text>` | Type this once BASIC has started. `\n` is ENTER |
| `-fastboot <on\|off>` | Fast boot (see above) : on, the default, or off |
| `-debug` | Start in the debugger, stopped |
| `-headless` | No window or sound (for testing) |
| `-frames <n>` | Close after n frames (a 50th of a second each) |
| `-screenshot <file>` | Save the display, as a PPM file, when it closes |
| `-dump <file>` | Save the 64K that the Z80 sees, when it closes |
| `-wav <file>` | Record the sound, and don't play it |
| `-control [port]` | Listen for `control.py` on TCP port 6565, or another |

A file named on the command line is looked for on the PC first (relative to the current directory, or a full path); if it isn't there, it is looked for in the storage directory (the current directory, or the one `-storage` gives ; `disks` with `make run`). For example :

```
make run ARGS="-disk disks/games.img"
make run ARGS="-com com/jammin.com"
make run ARGS="-cart none -memory 512"
make run ARGS="-cart carts/mygame.rom"
make run ARGS="-headless -speed max -frames 1300 -type 'print 6*7\n' -screenshot out.ppm"
```

While `-com`, `-tape` or `-type` wait for the machine to start, it runs as fast as it can, so this only takes a second or two.

### Running it without make

`make emulator` in `source/enterprise` builds it as `build/enterprise` (at the top level) without running it ; `make emulators` at the top builds every application. It can be run from anywhere : its storage (the SD card) is the current directory, or the directory `-storage <dir>` gives. File names can have directories in them (`games/name`), and a full path on the PC is used as it is. `--help` lists the options.

```
build/enterprise --help
build/enterprise -storage disks -disk disks/games.img
```

## Running it on the board

1. Put a FAT-formatted SD card in the board, holding the files you want : cartridges, disk images, programs and tapes, in any directories.
2. Connect the board's USB-C port to the PC, and in `source/enterprise` :

    ```
    make upload
    ```

   This builds it, writes it to the board and restarts the board. `make serial` then shows its log. `make compile` only builds it.

## Loading things

### Disks

EXDOS works with disk images : a copy of the disk, sector by sector, usually 737,280 bytes (720K, 80 tracks, 2 sides, 9 sectors). The geometry is taken from the disk's boot sector, or otherwise from the image's size. Put one in with `-disk`, or from the menu (Ctrl-F11, Disk A:).

If a disk is in drive A: when the machine starts, EXDOS boots from it and runs its start-up file if it has one (the games compilation disks start a loader menu). Otherwise, from BASIC :

```
:dir a:              list the disk
load "a:name.bas"    load a BASIC program
load "a:game.com"    load and run a machine code program
```

Writes (`SAVE`, formatting) go into the image file at once.

### Cartridges

The cartridge occupies segments 4 to 7. Any ROM file from 16K to 64K can be used. Changing the cartridge resets the machine with the memory cleared.

### Programs (.com)

A `.com` file is put on a 720K disk made in memory, together with the other files in its directory whose names fit in 8.3. That disk goes in drive A:, the machine is reset, and `LOAD "A:NAME.COM"` is typed. The extra files are there for programs that load more files (multipart games). The program file itself is not changed.

### Tapes

`.tap` files are either kind : ep128emu's own, which are sound, or those that start with `ENTERPRISE 128K TAPE FILE` a little way in, which are the bytes. `.wav` files are recordings (8- or 16-bit PCM). The tape plays while the Enterprise's tape motor is on, and the machine runs as fast as it can meanwhile. Choosing a tape types `LOAD "TAPE:"`.

Many games load more files, without saying from where, so while a tape is in and drive A is empty, the tape is the default device. Take the disk out of drive A for those.

## Keys

| Key | Does |
| --- | --- |
| Ctrl-F11 | The menu |
| Scroll Lock | The debugger : stop, and run again |
| Ctrl-F12 | Turbo : as fast as it will go, and back to 4MHz |
| Ctrl-Escape | Reset, clearing the memory |

## The menu

Ctrl-F11 opens it over the display, and the Enterprise stops until it is closed. Up and Down choose, Left and Right change, Return does it, and Ctrl-F11 or Escape closes it. In a list of files Page Up and Page Down move faster, and Escape goes back.

| Item | |
| --- | --- |
| Reset | What the Enterprise's reset button does. The memory is kept, and it is back at BASIC at once |
| Reset, clearing the memory | As if it had been turned off and on |
| Cartridge | Choose one, none, or BASIC 2.1. The machine is reset |
| Disk A:, Disk B: | Choose a disk image, or none |
| Tape | Choose a tape (`LOAD "TAPE:"` is typed), or none |
| Run a program | Choose a `.com` file to run |
| Memory | 64K to 2048K. The machine is reset |
| Speed | 4MHz to 32MHz in 4MHz steps, then Turbo |
| Fast boot | Used from the next reset that clears the memory |

The memory, speed and fast boot are kept, in `enterprise.cfg` (on the SD card, in `/software/elan-enterprise`). The files listed are those on the SD card, or on the PC the storage directory.

## The keyboard and joysticks

The PC keyboard is mapped to the Enterprise's by position. The keys that differ :

| Enterprise | PC |
| --- | --- |
| ERASE | Backspace |
| DEL | Delete |
| INS | Insert |
| STOP | End |
| HOLD | Home or Pause |
| LOCK | Caps Lock |
| ALT | Left Alt |
| F1–F8 | F1–F8 |
| `@` `[` | `[` `]` |
| `:` | `'` |
| `]` | `#` or `\` |
| `^` | `=` |

The **arrow keys** are both the Enterprise's cursor keys and joystick 1 (the built-in one), so they move the cursor in BASIC and steer games. **Right Alt** is fire. USB gamepad 1 is joystick 1 too, and gamepad 2 is external joystick 2.

## The debugger

Scroll Lock stops the Z80 and shows the debugger : the registers (with the alternate set, I, R and the interrupt mode), the code around PC, memory, and the paging (`PG`, the segments in the four pages) and Nick's line parameter table address (`LP`).

| Key | |
| --- | --- |
| F5, Escape, Scroll Lock | Run (until Scroll Lock or a breakpoint) |
| F7 | Step one instruction |
| F8 | Step over (CALL, RST, DJNZ and the repeating block instructions) |
| F9 | Set a breakpoint at the code address |
| F2 | Code address back to PC |
| F1 | Reset |
| 0–9, A–F | Type a code address; with SHIFT or CTRL, the memory address |
| Up, Down | The memory, a screenful back or on |
| TAB (held) | Show the Enterprise's display |

`-debug` starts the PC version in the debugger.

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py put games.img disks/      copy a disk to the SD card
control.py disk a /disks/games.img   and put it in drive A
control.py type 'print 6*7\n'        type
control.py shot                      save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
