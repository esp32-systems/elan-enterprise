# ROMs

The Enterprise needs three. None is in the repository, or built in.

## Where they go

**`/systems/roms/elan-enterprise/` on the SD card**, each as a file of its own, with the name it has below. Make the two directories, and put them there. There is nothing to build or join.

- If any is missing, or is the wrong size, the display lists it. It starts by itself when they are all there.
- Or send them from the PC to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/elan-enterprise/` in that. If they aren't there, `build/roms/elan-enterprise/`, beside the program, is looked in. That is where `getroms.py` puts them.

## What is needed

| File | Bytes | What it is | Its name in MAME | SHA-256 |
| --- | --- | --- | --- | --- |
| `exos21.rom` | 32768 | EXOS 2.1, the operating system | `9256ds-0019_enter08-45-a.u2` | `ff370bb0bb0ae85f87861d837d82071d64257b129731c5e549ef5da8ade4356b` |
| `exdos13.rom` | 32768 | EXDOS 1.3, the disk card | `exdos13.rom` | `01d4fe14304d175e7cef9e324ae2e9a6cdcfa498b845b926debd529e362c8056` |
| `basic21.rom` | 16384 | IS-BASIC 2.1, the cartridge it starts with | `basic21.rom` | `c46ffd233b473092c99af3ca8aa321c3bf0605208157738ae46af661eeda7ccf` |

## Getting them

- **From your own Enterprise** : EXOS is in the machine, EXDOS on the disk card, and BASIC in its cartridge.
- No place was found that is known to be allowed to give them away.

If you have them under other names, or in a zip file, this finds them by their SHA-256, and puts them in `build/roms/elan-enterprise` with the right ones :

```
python3 source/scripts/getroms.py <directory or .zip>
```

## May they be published?

No. They are Intelligent Software's, and no permission is known of. That goes for games as well. They were in this repository until 25th December 2026 : see `development/sources.md`.

## Checking

```
sha256sum <file>
```
