# Changes

Newest first.

## 1st January 2027 : version 1.5

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.4

- **On the SD card, everything but the ROMs is in `/software/elan-enterprise`**, which was `/elan-enterprise`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/elan-enterprise`.
- **The function keys are the computer's own again** : of those that controlled the emulator only Ctrl-F12 (turbo) is left, and the rest is in the menu (Print Screen).
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.3

- **On the SD card, the ROMs go in `/systems/roms/elan-enterprise`**, which were in `/roms`. **Everything else is in `/elan-enterprise`**, which was `/enterprise`. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The menu's lists start in `/elan-enterprise`**, if it is there and nothing has been chosen yet, and not at the top of the card.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.2

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `joy up 10` is `joy up:10`, `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 26th December 2026 : version 1.1

- **Reset works.** It took about a minute, with nothing on the screen and no keyboard. The video chip was cleared too, which the button doesn't do : EXOS changes the address of its line table, and waits for it to get to the end of the one it has.
- **Tapes load.** They never had : EXOS times a tape with the sound chip's interrupts, which came at the wrong times. The other kind of `.tap` file can be read too, and games that load more files find them on the tape.
- **The board's green LED flashes while something loads.**
- **The menu doesn't flash** as the selection moves : only the rows that changed are drawn.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

## 25th December 2026 : version 1.0

- **Version 1.0 is released.**

## 25th December 2026 : the reference design

- It is called elan-enterprise. It was enterprise-plus.

It now follows `common/reference.md`. No program's picture, memory or sound changed (`../validation.md`).

- **The ROMs are files**, in `/roms/enterprise` on the SD card, and no longer built in or committed (`../roms.md`).
- **Layout** : `source/enterprise` is the application, `source/components` the library, and `disks/` has media.
- **The shared parts** (common, display, USB, HID, keyboard, sound, storage, ROMs, network, the build and the runtime) are the X16's.
- **The Z80** and its debugger are the Aquarius+'s, which reads its code through pointers.
- **Keys** : Print Screen is the menu (F12 still is too), and Scroll Lock the debugger, which was F10. Ctrl-F12 is turbo, and Ctrl-Escape resets. Escape is the Enterprise's ESC, and no longer closes the window.
- **The menu** is the same as the other systems'. The memory, speed and fast boot are kept in `enterprise.cfg`.
- **Options** : `-load`, `-dump`, `-wav` and `-control` are new. `-screenshot` is a PPM file, not a BMP, and doesn't need `-frames`.
- **`control.py`** is new.
- **Speed** : a frame that is late is run but not drawn.
- **Put right** : changing the memory's size took the cartridge out, so `-memory 512` started in the word processor.
