# AI status

**Version 1.1 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Read this first. It is for whoever picks the project up.

## What it is

An emulator of the Elan Enterprise 128, a Z80 home computer of 1985, for the Olimex ESP32-P4-PC and for the PC with SDL3. It works : EXOS, IS-BASIC, EXDOS and the games tried all run. It isn't cycle exact (`../limits.md`).

It follows the reference design, `/aux/systems/common/reference.md`, and `/aux/systems/commodore-128`, which it describes.

## Where things are

| | |
| --- | --- |
| `source/enterprise` | The application : options, ROMs, keys, menu, settings |
| `source/components/enterprise` | The machine : `_machine` (memory, ports, a frame), `_run` (frames at the right speed), `_keyboard`, `_disk`, `_tape`, `_media` (files, cartridges, programs, starting up) |
| `source/components/nick`, `dave` | The video, and the sound and interrupts |
| `source/shared/parts/z80` | The Aquarius+'s |
| The other components | The X16's |
| `documents/reference`, `documents/ep128` | Others' documents and ROMs, not committed (`sources.md`) |

`specification.md` is what the owner first asked for.

## Working rules

- **The board is shared.** Use it only when the owner says so for that time. `make compile` is always all right.
- Build for the PC and the board, and run `tests.md`, before each commit.
- **Commit at the end of each stage, and push it.** It is https://github.com/esp32-systems/elan-enterprise. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- Change a document in the same commit as what it describes. Take things out of `todo.md` when they are done.

## Known traps

- Code is read through `codePages[]`, which `_SetPage()` sets. Anything new that changes what is at an address must go through that.
- The start-up types a key for the logo, then waits 600 frames, flat out, before it types what was asked for. So `-frames` under about 1,000 shows a blank display.
- Changing the memory's size maps the segments again, the cartridge as well.
