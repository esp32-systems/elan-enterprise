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
//      counter's bit when it would change, rather than changing. Each counter's sequence of
//      bits is made once, as a table, so the counters are just positions in them. The filters and ring
//      modulators are done simply : a high pass filter holds its channel's output on the
//      rising edge of its clock channel, and gives what has changed since (exclusive or) ;
//      the noise's low pass filter only lets the noise change on channel 2's rising edge ;
//      a ring modulator is an exclusive or with the other channel.
//
//      The samples are made as the machine runs (in its time, not the PC's) into a
//      buffer, so sound and the program stay together, and programs that play samples
//      through the D/A mode work. Each sample is the average of the ticks it covers.
//
//      For speed, only the ticks where something happens (a tone channel's counter running
//      out, the noise clock, the 1ms timer) are worked out one by one. Between them the
//      outputs can't change, so those ticks are counted all at once. A channel (or the noise)
//      that nothing heard, the timer or the noise depends on isn't followed edge by edge at
//      all : only where it has got to is worked out. (Its filter latch isn't updated
//      meanwhile ; it is again from its next edge.)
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

typedef struct {
    uint32_t    *bits;                                                              // The sequence, a bit a tick
    int         period;                                                             // Its length
} POLYTABLE;

static uint32_t bits4[1],bits5[1],bits7[4],bits9[16],bits11[64],bits15[1024],bits17[4096];
static POLYTABLE poly4 = { bits4 },poly5 = { bits5 },poly7 = { bits7 },
                 poly17s[4] = { { bits17 },{ bits15 },{ bits11 },{ bits9 } };       // 17, 15, 11, 9 bits
static int poly17Select;                                                            // Which of those
static uint32_t polyTicks;                                                          // Ticks since reset
static bool noiseOutput,noiseRising,noiseLatch,noiseHeld;
static int noiseDivider;

static int msCounter,fiftyCounter,secondCounter;                                    // Timers, in ticks
static bool timerState,secondState;                                                 // The dividers' square waves
static bool timerLatch,secondLatch,int1Latch,int2Latch;
static bool timerEnable,secondEnable,int1Enable,int2Enable;
static bool int1Low,int2Low;                                                        // The inputs (active low)
static int extraLeft,extraRight;
static int remainder = 0;                                                           // Microseconds, not yet a tick
static bool changed = true;                                                          // Registers written since the last run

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
static uint32_t _Shift(uint32_t v,int length,int tap);
static void _MakeTable(POLYTABLE *t,int length,int tap,int maxBits) {
    uint32_t v = 1;
    int n = 0;
    memset(t->bits,0,(maxBits + 31) / 32 * 4);
    do {                                                                            // Bit n : after n shifts,
        if (v & 1) t->bits[n >> 5] |= 1u << (n & 31);                              // until it repeats.
        v = _Shift(v,length,tap);
        n++;
    } while (v != 1 && n < maxBits);
    t->period = n;
}

void DaveInitialise(int rate) {
    sampleRate = rate;
    _MakeTable(&poly4,4,3,15);
    _MakeTable(&poly5,5,3,31);
    _MakeTable(&poly7,7,6,127);
    _MakeTable(&poly17s[0],17,14,131071);
    _MakeTable(&poly17s[1],15,14,32767);
    _MakeTable(&poly17s[2],11,9,2047);
    _MakeTable(&poly17s[3],9,5,511);
    DaveReset();
}

/**
 * @brief      Reset : every register cleared, interrupts off.
 */
void DaveReset(void) {
    memset(tone,0,sizeof(tone));
    memset(regs,0,sizeof(regs));changed = true;
    polyTicks = 0;poly17Select = 0;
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
        regs[r] = data;changed = true;
        if (r < 6) {                                                                // Tone channels : period and type
            CHANNEL *c = &tone[r >> 1];
            c->period = regs[r & 0xFE] | ((regs[r | 1] & 0x0F) << 8);
            c->distortion = (regs[r | 1] >> 4) & 3;
            c->highPass = (regs[r | 1] & 0x40) != 0;
            c->ringModulate = (regs[r | 1] & 0x80) != 0;
        }
        if (r == 6) poly17Select = (data >> 2) & 3;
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
 * @return     How long until the timer's divider next changes, which may be an interrupt, in microseconds.
 */
int DaveNextTimer(void) {
    const int source = (regs[7] >> 5) & 3;
    int ticks = TICKS_PER_MS - msCounter;                                           // (50Hz changes with one of these.)
    if (source >= 2 && !(regs[7] & (1 << (source - 2))) && tone[source - 2].counter < ticks) ticks = tone[source - 2].counter + 1;
    return ticks * 4 - remainder;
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
    if (left != extraLeft || right != extraRight) changed = true;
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
static uint32_t _Shift(uint32_t v,int length,int tap) {
    uint32_t bit = ((v >> 0) ^ (v >> (length - tap))) & 1;
    v = (v >> 1) | (bit << (length - 1));
    return v == 0 ? 1 : v;
}

//
//      A counter's bit now : where it is in its sequence.
//
static inline bool _PolyBit(const POLYTABLE *t) {
    uint32_t n = polyTicks % t->period;
    return (t->bits[n >> 5] >> (n & 31)) & 1;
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
    polyTicks++;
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
            case 1: c->output = _PolyBit(&poly4);break;
            case 2: c->output = _PolyBit(&poly5);break;
            case 3: c->output = _PolyBit(swap ? &poly17s[poly17Select] : &poly7);break;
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
        noiseOutput = _PolyBit(swap ? &poly7 : &poly17s[poly17Select]);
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

//
//      The output level of each side now.
//
static void _Level(int *left,int *right) {
    int out[4];
    _Outputs(out);
    *left = *right = 0;
    if (regs[7] & 0x08) *left = 4 * (regs[8] & 0x3F);                               // D/A : channel 0's amplitude
    else for (int i = 0;i < 4;i++) if (out[i]) *left += regs[8 + i] & 0x3F;
    if (regs[7] & 0x10) *right = 4 * (regs[12] & 0x3F);
    else for (int i = 0;i < 4;i++) if (out[i]) *right += regs[12 + i] & 0x3F;
    *left += extraLeft;*right += extraRight;
}

//
//      n ticks at this level into the samples.
//
static void _Accumulate(int n,int left,int right) {
    while (n > 0) {
        int toSample = (TICKS_PER_MS * 1000 - sampleAcc + sampleRate - 1) / sampleRate;
        int t = n < toSample ? n : toSample;
        sumLeft += left * t;sumRight += right * t;sumCount += t;
        sampleAcc += t * sampleRate;n -= t;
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

//
//      Which of the tone channels (bits 0-2) and the noise (bit 3) must be followed edge by
//      edge : those that can be heard, and those that something heard, the timer or the
//      noise depends on. The rest are only moved on (_SkipChannel, _SkipNoise).
//
static int _Needed(void) {
    bool left = !(regs[7] & 0x08),right = !(regs[7] & 0x10);                        // (Not the D/A mode.)
    bool heard[4];
    for (int i = 0;i < 4;i++) heard[i] = (left && (regs[8 + i] & 0x3F)) || (right && (regs[12 + i] & 0x3F));
    int timer = ((regs[7] >> 5) & 3) - 2,noiseClock = (regs[6] & 3) - 1;
    bool noise = heard[3] || (heard[1] && tone[1].ringModulate) || (heard[2] && tone[2].highPass);
    bool t0 = heard[0] || (heard[2] && tone[2].ringModulate) || (heard[3] && (regs[6] & 0x40));
    bool t1 = heard[1] || (heard[3] && (regs[6] & 0x80)) || (heard[0] && tone[0].highPass);
    bool t2 = heard[2] || (heard[0] && tone[0].ringModulate) || (heard[1] && tone[1].highPass) ||
              (heard[3] && (regs[6] & 0x20));
    if (timer == 0 || noiseClock == 0) t0 = true;                                  // (The noise's clock always, so
    if (timer == 1 || noiseClock == 1) t1 = true;                                  // the noise is right when heard.)
    if (noiseClock == 2) t2 = true;
    return (t0 ? 1 : 0) | (t1 ? 2 : 0) | (t2 ? 4 : 0) | (noise ? 8 : 0);
}

//
//      Move a channel on n ticks (in which it isn't followed) : its counter, and its output
//      as it was set the last time the counter ran out.
//
static void _SkipChannel(int i,int n) {
    CHANNEL *c = &tone[i];
    c->rising = false;
    if (regs[7] & (1 << i)) { c->counter = c->period;return; }                      // Held
    if (c->counter + 1 > n) { c->counter -= n;return; }                             // Doesn't run out
    int after = n - (c->counter + 1);                                               // Ticks after it first does
    int times = 1 + after / (c->period + 1);
    int last = (c->counter + 1) + (times - 1) * (c->period + 1);                    // When it last does (1 = next tick)
    c->counter = c->period - after % (c->period + 1);
    uint32_t saved = polyTicks;
    polyTicks += last;                                                              // (The counters, at that tick.)
    switch (c->distortion) {
        case 0: if (times & 1) c->output = !c->output;break;
        case 1: c->output = _PolyBit(&poly4);break;
        case 2: c->output = _PolyBit(&poly5);break;
        case 3: c->output = _PolyBit((regs[6] & 0x10) ? &poly17s[poly17Select] : &poly7);break;
    }
    polyTicks = saved;
}

//
//      The same for the noise, when it is clocked at 31.25kHz.
//
static void _SkipNoise(int n) {
    noiseRising = false;
    if ((regs[6] & 3) != 0) return;
    int first = 8 - (noiseDivider & 7);                                             // Ticks to its next clock
    if (first <= n) {
        uint32_t saved = polyTicks;
        polyTicks += first + (n - first) / 8 * 8;                                   // Its last clock
        noiseOutput = _PolyBit((regs[6] & 0x10) ? &poly7 : &poly17s[poly17Select]);
        polyTicks = saved;
    }
    noiseDivider += n;
}

/**
 * @brief      Run for a time : the timers, interrupts and the sound.
 *
 * @param[in]  microseconds  The time (in the machine's time)
 */
void DaveRun(int microseconds) {
    remainder += microseconds;
    int ticks = remainder / 4;
    remainder -= ticks * 4;
    static int left,right,needed;                                                   // The level, as the last run left it
    if (changed) {                                                                  // (Unless the registers changed.)
        changed = false;
        for (int i = 0;i < 3;i++) tone[i].rising = false;
        noiseRising = false;
        _Level(&left,&right);
        needed = _Needed();
    }
    while (ticks > 0) {
        int n = ticks;                                                              // Ticks to the next thing that happens
        for (int i = 0;i < 3;i++) {
            if (!(needed & (1 << i))) continue;                                     // (Not followed.)
            if (!(regs[7] & (1 << i)) && tone[i].counter + 1 < n) n = tone[i].counter + 1;
        }
        if ((needed & 8) && (regs[6] & 3) == 0 && 8 - (noiseDivider & 7) < n) n = 8 - (noiseDivider & 7);
        if (TICKS_PER_MS - msCounter < n) n = TICKS_PER_MS - msCounter;
        int quiet = n - 1;                                                          // Nothing happens in these.
        if (quiet > 0) {
            for (int i = 0;i < 3;i++) {
                if (!(needed & (1 << i))) _SkipChannel(i,quiet);
                else if (regs[7] & (1 << i)) tone[i].counter = tone[i].period;
                else tone[i].counter -= quiet;
            }
            if (!(needed & 8)) _SkipNoise(quiet);
            else if ((regs[6] & 3) == 0) noiseDivider += quiet;                     // (Only counts for the noise.)
            msCounter += quiet;polyTicks += quiet;
            _Accumulate(quiet,left,right);
        }
        _Tick();                                                                    // The one where it does.
        _Level(&left,&right);
        _Accumulate(1,left,right);
        ticks -= n;                                                                 // (It stays at that level.)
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
