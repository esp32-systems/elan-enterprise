# Nick

`source/components/nick`

The Nick video chip, written from the Nick documentation (`documents/reference/nick.html`).

## Usage

```c
NickInitialise(videoRAM);           // The 64K Nick sees (segments $FC-$FF)
NickReset();
NickWrite(port,data);               // $80-$8F : FIXBIAS, BORDER, LPL, LPH (port & 3)
bool frameEnd = NickScanline();     // Draw one 64µs line ; true when a frame has ended
bool vint = NickVideoInterrupt();   // The current LPB's VINT bit : to Dave's INT1
NickSkipDrawing(skip);              // Run without drawing (flat out, or the debugger showing)
NickRedrawAll();                    // Draw every line next frame (after the menu)
```

## How it works

- Nick reads the line parameter table (LPT) from LPL/LPH. Each 16-byte block (LPB) gives a number of scanlines (SC), the mode byte (VINT, colour mode, VRES, video mode, RELOAD), the left and right margins, the two data pointers (LD1, LD2) and the eight palette colours.
- Each scanline is drawn into a line of 48 slots × 16 pixels, starting at slot 7. Colours are converted from Nick's 8-bit colour byte to RGB. Palette entries 8–15 come from FIXBIAS.
- The modes : VSYNC, pixel, LPIXEL, attribute, CH256, CH128 and CH64 (mode 6, unused, draws nothing between the margins). The colour modes : 2, 4, 16 and 256 colours, with ALTIND0/1, MSBALT and LSBALT.
- A frame ends when a VSYNC line starts (after at least 200 lines since the last), or after 340 lines with no sync.
- A line is only redrawn on the display when its pixels have changed (an FNV hash of each line is kept), which saves a lot of time on the board.
- Writing LPH with bit 7 clear restarts the table, as on the real chip.

## Display

The 288 visible lines are drawn 2.5 display lines high (720), the 960 pixels across centred on the 1280 × 720 display.

## Files

| File | |
| --- | --- |
| `include/nick_module.h` | The interface |
| `src/nick.c` | The emulation |
