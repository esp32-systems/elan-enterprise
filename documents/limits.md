# Limits of the emulation

The aim is a basic emulation that runs the Enterprise's software, not cycle accuracy. Software that depends on exact timing may not behave as on the real machine.

## The machine

- **ROMs** : EXOS 2.1, EXDOS 1.3 and IS-BASIC 2.1 are built in. Other EXOS versions and other extension ROMs (the printer and other ROMs in `documents/ep128`) are not used.
- **Memory** : 64K to 2048K of RAM, at the top segments ($FF downwards). Segments that don't exist read $FF. ROM can't be written.
- **Wait states** : none. A real Enterprise slows the Z80 when it uses video RAM, and on every M1 cycle (depending on port $BF); here the Z80 always runs at full speed, so the machine is a little faster than a real one.
- **Port $BF** (the system configuration) is ignored.
- **PAL only**, 50 frames a second.
- **No** printer port, serial/network port, light pen or external memory/ROM cartridges beyond the cartridge slot.

## The Z80

- Every instruction, including the undocumented ones (IX/IY halves, SLL, the DD CB / FD CB forms that store to a register), and the undocumented flags (bits 3 and 5, including MEMPTR for `BIT n,(HL)`). It passes ZEXDOC and ZEXALL (which also tests bits 3 and 5).
- It runs a scanline's worth of cycles (256 at 4MHz), then Nick and Dave catch up. An interrupt is seen at the end of the scanline it happens in.
- Interrupt modes 0 and 1 both go to $0038 (the Enterprise uses IM 1).

## The video (Nick)

- All the video modes : pixel (2, 4, 16 and 256 colours), attribute, the character modes (CH64, CH128, CH256), LPIXEL and VSYNC, with ALTIND0/1, MSBALT and LSBALT.
- **A scanline at a time** : changes to the line parameter table or the palette in the middle of a line show from the next one. Effects that change the border or FIXBIAS in the middle of a line won't look right.
- **The visible area** : 48 of the 57 columns of slots (from slot 7), and 288 lines, scaled to 960 × 720 on the 1280 × 720 display.
- A frame ends at the start of Nick's vertical sync, or after 340 lines if there isn't one.

## Sound (Dave)

- Three tone channels and the noise channel, with the polynomial counters (4, 5, 7 and 17 bits, with the 17-bit one switchable to 15, 11 or 9), the high-pass and low-pass filters, ring modulators and the D/A mode.
- It is worked out in 4µs steps (250kHz) and averaged down to the output rate (48kHz on the PC), so very high-pitched sounds are approximate.
- The output has no DC filtering : silence is 0, and a sound goes from 0 up.
- Running flat out, the sound buffer fills up and later sound is dropped.

## Disks (EXDOS, WD1770)

- Each WD1770 command completes at once : seek, step, read and write sector (single and multiple), read address, write track (formatting), force interrupt. Read track always fails (record not found). There is no head-settling, rotation or step timing, except index pulses, which are simulated.
- Up to four drives (A: to D:). The menu changes A: and B:; the command line can set all four.
- Disk images are a plain series of sectors (`.img`, `.dsk`). Extended or copy-protected formats are not supported.
- On the board, disks come from the SD card (or a USB key, if built with `USESDCARD` 0). The internal flash is not used for files.

## Tapes

- Loading only. Nothing is recorded when the Enterprise saves to tape.
- The tape's position advances while the remote (motor) bit is on, in the emulated time. While the motor is on, the machine runs as fast as it can.
- No `.tap` files were in the software collection used for testing, so tape loading is less tested than the rest.

## Starting and typing

- Fast boot, `-type`, `-tape` and `-com` wait until EXOS has set up its interrupts, press a key to pass the logo, then wait another 600 frames (with the machine running flat out) before typing. Software that starts differently (with another cartridge, say) may need a different `-type`, or fast boot off.
