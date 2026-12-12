# Sources

The emulator was written from the documents and information below. No code was copied from another emulator. ep128emu and MAME were used only for facts : port numbers, bit layouts, the keyboard matrix and file formats.

## Documents in this repository

| Document | Used for |
| --- | --- |
| `documents/nick.html` | The Nick chip : the line parameter table, video modes, colour modes, palette, character modes, the ALTIND/MSBALT/LSBALT bits, the ports $80–$83 |
| `documents/dave.html` | The Dave chip : the sound registers ($A0–$AF), the polynomial counters, filters and ring modulation, memory paging ($B0–$B3), interrupts ($B4), the keyboard and joystick ports ($B5, $B6) |
| `documents/EXOS20_Technical_Information.pdf` | EXOS : how it uses the hardware, its start-up, and the memory map |
| `documents/ep128/` | The ROM images, named as in MAME (see below) |

## Other sources

| Source | Used for |
| --- | --- |
| ep128emu, by István Varga : https://github.com/istvan-v/ep128emu | Information only. The keyboard matrix (`ep_keys.cfg`), the EXDOS card's ports ($10–$1F) and status bits, the `.tap` file header, how Dave's timer and 1Hz interrupts behave, and checking the Nick pixel bit order |
| MAME (the `ep64` / `ep128` driver) | The ROM file names, and which chip holds which ROM |
| The C65 emulator (`/aux/claude/c65-emulator`, by the same author) | The framework : display, USB keyboard and gamepads, sound output, storage, the SDL runtime, the build system, the debugger's display code and font |
| "Decoding Z80 Opcodes", by Cristian Dinu : http://www.z80.info/decoding.htm | The x/y/z/p/q opcode structure that `source/scripts/z80gen.py` uses to generate the Z80 |
| "The Undocumented Z80 Documented", by Sean Young | The undocumented instructions and flags (bits 3 and 5, MEMPTR, block instructions) |
| ZEXDOC and ZEXALL, by Frank Cringle (the Z80 instruction exercisers) | Testing the Z80 : every ZEXDOC and ZEXALL test passes |
| The WD1770 data sheet (Western Digital) | The floppy controller's commands and status bits |
| Microsoft FAT12 / BPB description | The disk made in memory for `.com` programs, and reading a disk's geometry from its boot sector |

## ROMs

| File | ROM |
| --- | --- |
| `9256ds-0019_enter08-45-a.u2` | EXOS 2.1 (used) |
| `9256ds-0038_enter05-23-a.u2` | EXOS 2.0 (not used) |
| `exdos13.rom` | EXDOS 1.3, the disk controller card (used) |
| `basic21.rom` | IS-BASIC 2.1 (used : from the TOSEC firmware set, "BASIC Interpreter v2.1 (1985)(Intelligent Software)") |

## Software used for testing

From the TOSEC Enterprise 64 & 128 collection : the games compilation disks (EP-Forever-Forum), and the `.com` games Grid Trouble, Jammin', Heathrow ATC and Dot Breaker.
