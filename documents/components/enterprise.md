# Enterprise

`source/components/enterprise`

The machine : memory, I/O, the keyboard and joysticks, the EXDOS disk card, the tape, the media (cartridges, disks, programs), and running at the right speed.

## Usage

```c
EPInitialise(exos,exdos,basic);     // Set up (128K, with BASIC in) and cold reset
EPReset(cold);
bool ran = EPUpdate();              // Call it all the time : it runs a frame when one is due
EPSetMemory(kilobytes);             // 64 .. 2048 : resets
EPSetSpeed(mhz);                    // 4, 8 .. 32 ; 0 is flat out
EPInsertCartridge(name);            // NULL none, "" BASIC
EPInsertDisk(drive,name);           // 0-3 (A:-D:), NULL to take it out
EPInsertTape(name);                 // .tap or .wav, NULL to take it out
EPLoadProgram(name);                // Run a .com
EPTypeText(text);                   // Type now
EPTypeWhenReady(text);              // Type once EXOS and BASIC have started
```

The application (`source/enterprise/main.c`) calls these, and has the ROMs, the menu, the keys and the command line.

## Memory

256 segments of 16K. Dave's ports $B0–$B3 choose the segment in each of the Z80's four 16K pages.

| Segments | |
| --- | --- |
| $00–$01 | EXOS 2.1 |
| $04–$07 | The cartridge (BASIC 2.1 in $04) |
| $20–$21 | EXDOS 1.3 |
| $FF downwards | RAM : 64K to 2048K. $FC–$FF is the video RAM that Nick sees |

The Z80 reads its code through a pointer for each of its pages (`codePages[]`), set when the segment is. Segments that don't exist read $FF. Writes to ROM are ignored.

## I/O

| Port | |
| --- | --- |
| $10–$17 | WD1770 : status/command, track, sector, data |
| $18–$1F | EXDOS card : drive select, side, disk change (write) ; ready, INTRQ, change, DRQ (read) |
| $80–$8F | Nick |
| $A0–$AF | Dave sound |
| $B0–$B3 | Paging |
| $B4 | Dave interrupts |
| $B5 | Write : keyboard row (bits 0–3), tape motors (bits 6–7). Read : the row's keys (0 = pressed) |
| $B6 | Read : joystick bits, tape input (bits 6–7) |

## Keyboard and joysticks

`enterprise_keyboard.c` maps the USB keyboard by position onto the Enterprise's 10 × 8 matrix (the matrix is from ep128emu's key configuration). The arrow keys press the cursor keys and also move joystick 1. Gamepads come from the HID module. The typing queue holds each key down for 3 frames and up for 3.

## Disks

`enterprise_disk.c` : the WD1770 at the level of commands. Each command completes at once, reading or writing the image in memory. Images that came from a file are written back at once when changed. The geometry comes from the boot sector's BPB, or from the image size.

## Programs

`enterprise_media.c` builds a 720K FAT12 disk in memory holding the `.com` file and its neighbours, puts it in drive A:, resets, and types `LOAD "A:NAME.COM"` once BASIC has started.

## Tape

`enterprise_tape.c` turns a `.tap` (ep128emu's format : a 4096-byte header, then 1, 2, 4 or 8 bit samples) or `.wav` into one bit per sample, and plays it in emulated time while the motor is on.

## Files

| File | |
| --- | --- |
| `include/enterprise_module.h` | The interface |
| `include/enterprise_local.h` | Shared between the files |
| `src/enterprise_machine.c` | Memory, I/O, the Z80, frames, the debugger's hooks |
| `src/enterprise_keyboard.c` | Keyboard, joysticks, typing |
| `src/enterprise_disk.c` | The EXDOS card and WD1770 |
| `src/enterprise_tape.c` | The tape input |
| `src/enterprise_media.c` | Files, cartridges, disks, programs, starting up |
| `src/enterprise_run.c` | Frames at the right speed, pausing |
