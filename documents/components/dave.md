# Dave

`source/components/dave`

The Dave chip's sound and interrupts, written from the Dave documentation (`documents/reference/dave.html`). Its memory paging and the keyboard and joystick ports are in the machine (`source/components/enterprise`).

## Usage

```c
DaveInitialise(sampleRate);         // The output rate (48000 on the PC)
DaveReset();
DaveWrite(reg,data);                // $A0-$AF the sound ; $B4 the interrupts
uint8_t b4 = DaveReadInterrupts();  // $B4 read
DaveRun(microseconds);              // The timers, interrupts and sound, in emulated time
bool irq = DaveIRQ();               // The Z80's INT line
DaveSetInt1(low);                   // Nick's VINT ; DaveSetInt2 the other input
DaveSetExtraLevel(left,right);      // Added to the output (the tape)
DaveRender(stereo,frames);          // The sound source : called by the sound output
DaveClearSound();                   // Empty the buffer (after the menu or debugger)
```

## Sound

- Runs in 4µs ticks (250kHz). Three tone channels, each with a 12-bit divider and a choice of output : square, or the 4, 5 or 7 bit polynomial counter clocked by it. The noise channel uses the 17-bit polynomial counter (or 15, 11 or 9 bits), or is clocked by one of the tone channels.
- The high-pass filter, low-pass filter and ring modulator for each channel are simplified versions of what the documentation describes.
- D/A mode : the left and right channels are 4 × the channel 0 amplitudes (R8, R12).
- Samples are made in emulated time, as the average of their ticks, into a 4096-frame ring buffer that `DaveRender` empties.

## Interrupts

- Four sources : the timer (1kHz, 50Hz, or tone channel 0 or 1, from R7), the 1Hz timer, INT1 (Nick's VINT, on the falling edge) and INT2.
- Each has an enable bit and a reset bit in $B4. A latch is set when its source fires and it is enabled, and cleared by its reset bit, or by being disabled. The Z80's INT line is on while any latch is set.

## Files

| File | |
| --- | --- |
| `include/dave_module.h` | The interface |
| `src/dave.c` | The emulation |
