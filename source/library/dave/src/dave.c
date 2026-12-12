// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dave.c
//      Purpose :   Dave : sound, timers and interrupts.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from the DPC Sound Chip document (documents/dave.html). Dave is run in
//      ticks of 4us (250kHz, the rate its tone counters count at) : a tone channel with
//      period n changes every n+1 ticks, so its square wave is 125,000 / (n+1) Hz.
//
//      The polynomial counters are clocked every tick ; a distorted channel takes the
//      counter's bit when it would change, rather than changing. The filters and ring
//      modulators are done simply : a high pass filter holds its channel's output on the
//      rising edge of its clock channel, and gives what has changed since (exclusive or) ;
//      the noise's low pass filter only lets the noise change on channel 2's rising edge ;
//      a ring modulator is an exclusive or with the other channel.
//
//      The samples are made as the machine runs (in its time, not the PC's) into a
//      buffer, so sound and the program stay together, and programs that play samples
//      through the D/A mode work. Each sample is the average of the ticks it covers.
//

#include <string.h>
#include "dave_module.h"

#define TICKS_PER_MS        (250)
#define BUFFER_FRAMES       (4096)                                                  // Samples waiting to be played
#define LEVEL_SCALE         (120)                                                   // 4 x 63 -> 30240

typedef struct {
    int         period;                                                             // 12 bits
    int         counter;
    int         distortion;                                                         // 0 none, 1 4-bit, 2 5-bit, 3 7-bit
    bool        highPass,ringModulate;
    bool        output;                                                             // Before filters
    bool        rising;                                                             // Rose this tick
    bool        latch;                                                              // High pass filter's
} CHANNEL;

static CHANNEL tone[3];
static uint8_t regs[16];                                                            // $A0-$AF as written
static int sampleRate;

static uint32_t poly4,poly5,poly7,poly17;                                           // The polynomial counters
static int poly17Length;
static bool noiseOutput,noiseRising,noiseLatch,noiseHeld;
static int noiseDivider;

static int msCounter,fiftyCounter,secondCounter;                                    // Timers, in ticks
static bool timerState,secondState;                                                 // The dividers' square waves
static bool timerLatch,secondLatch,int1Latch,int2Latch;
static bool timerEnable,secondEnable,int1Enable,int2Enable;
static bool int1Low,int2Low;                                                        // The inputs (active low)
static int extraLeft,extraRight;

static int16_t buffer[BUFFER_FRAMES * 2];                                           // Samples, stereo
static volatile int writeIndex,readIndex;
static uint32_t sampleAcc;                                                          // Ticks into the next sample * rate
static int32_t sumLeft,sumRight,sumCount;
static int16_t lastLeft,lastRight;

/**
 * @brief      Set up Dave.
 *
 * @param[in]  rate  The sound output's sample rate.
 */
void DaveInitialise(int rate) {
    sampleRate = rate;
    DaveReset();
}

/**
 * @brief      Reset : every register cleared, interrupts off.
 */
void DaveReset(void) {
    memset(tone,0,sizeof(tone));
    memset(regs,0,sizeof(regs));
    poly4 = poly5 = poly7 = poly17 = 1;poly17Length = 17;
    noiseOutput = noiseRising = noiseLatch = noiseHeld = false;
    noiseDivider = 0;
    msCounter = fiftyCounter = secondCounter = 0;
    timerState = secondState = false;
    timerLatch = secondLatch = int1Latch = int2Latch = false;
    timerEnable = secondEnable = int1Enable = int2Enable = false;
    int1Low = int2Low = false;
    extraLeft = extraRight = 0;
}

/**
 * @brief      Write a register : $A0-$AF the sound, $B4 the interrupts.
 */
void DaveWrite(uint8_t reg,uint8_t data) {
    if (reg >= 0xA0 && reg <= 0xAF) {
        int r = reg - 0xA0;
        regs[r] = data;
        if (r < 6) {                                                                // Tone channels : period and type
            CHANNEL *c = &tone[r >> 1];
            c->period = regs[r & 0xFE] | ((regs[r | 1] & 0x0F) << 8);
            c->distortion = (regs[r | 1] >> 4) & 3;
            c->highPass = (regs[r | 1] & 0x40) != 0;
            c->ringModulate = (regs[r | 1] & 0x80) != 0;
        }
        if (r == 6) poly17Length = (int[]){ 17,15,11,9 }[(data >> 2) & 3];
        return;
    }
    if (reg == 0xB4) {                                                              // Interrupt enables and resets : a
        timerEnable = (data & 0x01) != 0;                                           // latch is cleared by its reset bit,
        if ((data & 0x02) || !timerEnable) timerLatch = false;                      // or while it is not enabled.
        secondEnable = (data & 0x04) != 0;
        if ((data & 0x08) || !secondEnable) secondLatch = false;
        int1Enable = (data & 0x10) != 0;
        if ((data & 0x20) || !int1Enable) int1Latch = false;
        int2Enable = (data & 0x40) != 0;
        if ((data & 0x80) || !int2Enable) int2Latch = false;
    }
}

/**
 * @return     $B4 : the dividers' states and the latches, and the inputs.
 */
uint8_t DaveReadInterrupts(void) {
    return (timerState ? 0x01 : 0) | (timerLatch ? 0x02 : 0) |
           (secondState ? 0x04 : 0) | (secondLatch ? 0x08 : 0) |
           (int1Low ? 0 : 0x10) | (int1Latch ? 0x20 : 0) |
           (int2Low ? 0 : 0x40) | (int2Latch ? 0x80 : 0);
}

bool DaveIRQ(void) {
    return timerLatch || secondLatch || int1Latch || int2Latch;
}

/**
 * @brief      The external interrupt inputs : a latch is set when one goes low.
 */
void DaveSetInt1(bool low) {
    if (low && !int1Low && int1Enable) int1Latch = true;
    int1Low = low;
}

void DaveSetInt2(bool low) {
    if (low && !int2Low && int2Enable) int2Latch = true;
    int2Low = low;
}

void DaveSetExtraLevel(int left,int right) {
    extraLeft = left;extraRight = right;
}

// *******************************************************************************************
//
//                                      Running
//
// *******************************************************************************************

//
//      Linear feedback shift registers : the bit out is bit 0.
//
static inline uint32_t _Shift(uint32_t v,int length,int tap) {
    uint32_t bit = ((v >> 0) ^ (v >> (length - tap))) & 1;
    v = (v >> 1) | (bit << (length - 1));
    return v == 0 ? 1 : v;
}

//
//      The timer interrupt (1kHz, 50Hz, or a tone channel) : the divider changes, and the
//      latch is set if it is enabled.
//
static inline void _TimerTick(void) {
    timerState = !timerState;
    if (timerEnable) timerLatch = true;
}

/**
 * @brief      One tick (4us).
 */
static void _Tick(void) {
    bool swap = (regs[6] & 0x10) != 0;                                              // Swap the 17 and 7 bit counters
    poly4 = _Shift(poly4,4,3);
    poly5 = _Shift(poly5,5,3);
    poly7 = _Shift(poly7,7,6);
    poly17 = _Shift(poly17,poly17Length,poly17Length == 9 ? 5 : (poly17Length == 11 ? 9 : (poly17Length == 15 ? 14 : 14)));
    uint8_t sync = regs[7];
    int timerSource = (regs[7] >> 5) & 3;
    for (int i = 0;i < 3;i++) {                                                     // The tone channels
        CHANNEL *c = &tone[i];
        c->rising = false;
        if (sync & (1 << i)) { c->counter = c->period;continue; }                   // Held
        if (--c->counter >= 0) continue;
        c->counter = c->period;
        bool was = c->output;
        switch (c->distortion) {
            case 0: c->output = !c->output;break;
            case 1: c->output = poly4 & 1;break;
            case 2: c->output = poly5 & 1;break;
            case 3: c->output = (swap ? poly17 : poly7) & 1;break;
        }
        c->rising = c->output && !was;
        if (timerSource == 2 + i) _TimerTick();                                     // Tone 0 or 1 as the timer
    }
    noiseRising = false;                                                            // The noise channel
    bool clock;
    switch (regs[6] & 3) {
        case 0: clock = (++noiseDivider & 7) == 0;break;                            // 31.25kHz
        default: clock = tone[(regs[6] & 3) - 1].rising;break;
    }
    if (clock) {
        bool was = noiseOutput;
        noiseOutput = ((swap ? poly7 : poly17) & 1) != 0;
        noiseRising = noiseOutput && !was;
    }
    if (++msCounter == TICKS_PER_MS) {                                              // 1kHz, 50Hz, 1Hz
        msCounter = 0;
        if (timerSource == 0) _TimerTick();
        if (++fiftyCounter == 20) {
            fiftyCounter = 0;
            if (timerSource == 1) _TimerTick();
            if (++secondCounter == 50) {
                secondCounter = 0;
                secondState = !secondState;
                if (secondEnable) secondLatch = true;
            }
        }
    }
}

/**
 * @brief      The channels' outputs after the filters and ring modulators.
 *
 * @param      out   Tone 0, 1, 2 and noise : 1 or 0
 */
static void _Outputs(int *out) {
    bool t0 = tone[0].output,t1 = tone[1].output,t2 = tone[2].output;
    if (tone[2].rising) noiseHeld = noiseOutput;                                    // Low pass : changes on tone 2
    bool noise = (regs[6] & 0x20) ? noiseHeld : noiseOutput;
    //
    //      High pass : the output held on the clock's rising edge.
    //
    if (tone[1].rising) tone[0].latch = t0;
    if (tone[2].rising) tone[1].latch = t1;
    if (noiseRising) tone[2].latch = t2;
    if (tone[0].rising) noiseLatch = noise;
    bool o0 = tone[0].highPass ? (t0 ^ tone[0].latch) : t0;
    bool o1 = tone[1].highPass ? (t1 ^ tone[1].latch) : t1;
    bool o2 = tone[2].highPass ? (t2 ^ tone[2].latch) : t2;
    bool on = (regs[6] & 0x40) ? (noise ^ noiseLatch) : noise;
    if (tone[0].ringModulate) o0 ^= t2;                                             // Ring modulators
    if (tone[1].ringModulate) o1 ^= noise;
    if (tone[2].ringModulate) o2 ^= t0;
    if (regs[6] & 0x80) on ^= t1;
    out[0] = o0;out[1] = o1;out[2] = o2;out[3] = on;
}

/**
 * @brief      Run for a time : the timers, interrupts and the sound.
 *
 * @param[in]  microseconds  The time (in the machine's time)
 */
void DaveRun(int microseconds) {
    static int remainder = 0;
    remainder += microseconds;
    int ticks = remainder / 4;
    remainder -= ticks * 4;
    while (ticks-- > 0) {
        _Tick();
        int out[4],left = 0,right = 0;
        _Outputs(out);
        if (regs[7] & 0x08) left = 4 * (regs[8] & 0x3F);                            // D/A : channel 0's amplitude
        else for (int i = 0;i < 4;i++) if (out[i]) left += regs[8 + i] & 0x3F;
        if (regs[7] & 0x10) right = 4 * (regs[12] & 0x3F);
        else for (int i = 0;i < 4;i++) if (out[i]) right += regs[12 + i] & 0x3F;
        sumLeft += left + extraLeft;sumRight += right + extraRight;sumCount++;
        sampleAcc += sampleRate;
        if (sampleAcc >= TICKS_PER_MS * 1000) {                                     // A sample's worth of ticks
            sampleAcc -= TICKS_PER_MS * 1000;
            int next = (writeIndex + 1) % BUFFER_FRAMES;
            if (next != readIndex) {                                                // (Full : running flat out.)
                int l = sumLeft * LEVEL_SCALE / sumCount,r = sumRight * LEVEL_SCALE / sumCount;
                buffer[writeIndex * 2] = l > 32767 ? 32767 : l;
                buffer[writeIndex * 2 + 1] = r > 32767 ? 32767 : r;
                writeIndex = next;
            }
            sumLeft = sumRight = sumCount = 0;
        }
    }
}

/**
 * @brief      The sound source : the samples made, the last one repeated if there are
 *             not enough. (Called by the sound output, on its own thread or core.)
 */
void DaveRender(int16_t *stereo,int frames) {
    for (int i = 0;i < frames;i++) {
        if (readIndex != writeIndex) {
            lastLeft = buffer[readIndex * 2];lastRight = buffer[readIndex * 2 + 1];
            readIndex = (readIndex + 1) % BUFFER_FRAMES;
        }
        stereo[i * 2] = lastLeft;stereo[i * 2 + 1] = lastRight;
    }
}

void DaveClearSound(void) {
    readIndex = writeIndex;
}
