# Sources

The emulator was written from the documents and information below. No code was copied from another emulator. ep128emu and MAME were used only for facts : port numbers, bit layouts, the keyboard matrix and file formats.

## Documents

These are others', so they are kept in `documents/reference` and `documents/ep128` on the owner's PC, and aren't committed.

| Document | Used for |
| --- | --- |
| `documents/reference/nick.html` | The Nick chip : the line parameter table, video modes, colour modes, palette, character modes, the ALTIND/MSBALT/LSBALT bits, the ports $80–$83 |
| `documents/reference/dave.html` | The Dave chip : the sound registers ($A0–$AF), the polynomial counters, filters and ring modulation, memory paging ($B0–$B3), interrupts ($B4), the keyboard and joystick ports ($B5, $B6) |
| `documents/reference/EXOS20_Technical_Information.pdf` | EXOS : how it uses the hardware, its start-up, and the memory map |
| `documents/ep128/` | The ROM images, named as in MAME (see below) |

## Other sources

| Source | Used for |
| --- | --- |
| ep128emu, by István Varga : https://github.com/istvan-v/ep128emu | Information only. The keyboard matrix (`ep_keys.cfg`), the EXDOS card's ports ($10–$1F) and status bits, the `.tap` file header, how Dave's timer and 1Hz interrupts behave, and checking the Nick pixel bit order |
| MAME (the `ep64` / `ep128` driver) | The ROM file names, and which chip holds which ROM |
| "Decoding Z80 Opcodes", by Cristian Dinu : http://www.z80.info/decoding.htm | The x/y/z/p/q opcode structure that `source/scripts/z80gen.py` uses to generate the Z80 |
| "The Undocumented Z80 Documented", by Sean Young | The undocumented instructions and flags (bits 3 and 5, MEMPTR, block instructions) |
| ZEXDOC and ZEXALL, by Frank Cringle (the Z80 instruction exercisers) | Testing the Z80 : every ZEXDOC and ZEXALL test passes |
| The WD1770 data sheet (Western Digital) | The floppy controller's commands and status bits |
| Microsoft FAT12 / BPB description | The disk made in memory for `.com` programs, and reading a disk's geometry from its boot sector |

## The framework

| Source | Used for |
| --- | --- |
| commander-x16, `2750120` (the owner's) | common, display, usb, hid, keyboard, sound, storage, roms, network, the build and the runtime |
| aquarius-plus, `9bd64d0` (the owner's) | The Z80, its debugger and `z80gen.py` ; the menu, settings and much of `control` and `control.py`, by way of the PV-1000 |
| c65-emulator (the owner's) | What this was first made from |

## Software used for testing

From the TOSEC Enterprise 64 & 128 collection : the games compilation disks (EP-Forever-Forum), and the `.com` games Grid Trouble, Jammin', Heathrow ATC and Dot Breaker.

## The licence, and what may be published

- **MIT** (`LICENSE`), with the parts by others in `NOTICE`. No code is from ep128emu, MAME or any other emulator.
- **Fifteen ROM images, two web pages and the EXOS manual were committed until 25th December 2026** (`documents/ep128`, `dave.html`, `nick.html`, `EXOS20_Technical_Information.pdf`). They are still in older commits, and those are on Codeberg. Taking them out means rewriting the history, or a new repository, and is for the owner to decide.
