// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      enterprise_run.c
//      Purpose :   Running the Enterprise in real time, or faster.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A frame is about 20ms, as Nick's line parameter table says, so the next is due that long after the
//      last one was.
//
//      One that is late is still run, but isn't drawn, though 10 a second always are. If it is very late
//      it starts again from now. Flat out, only as many are drawn as can be seen. While it is paused
//      (control.py) nothing runs, but for the frames RUN asked for.
//

#include "storage_module.h"
#include "enterprise_local.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)
#include "sound_module.h"

#define SEEN_US         (16000)                                                     // Flat out, one is only drawn this often.
#define ALWAYS_US       (100000)                                                    // However late, one is drawn this often.
#define VERY_LATE_US    (200000)

static bool paused = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first
static bool drawNext = false;                                                       // Whatever else, draw the next
static uint64_t next = 0;                                                           // When it is due
static uint32_t framesDrawn = 0;

void EPStartClock(void) { next = COMClockMicroseconds(); }

void EPPause(bool on) {
    paused = on;framesLeft = 0;
    SNDMute(on);
    EPStartClock();
}

bool EPIsPaused(void) { return paused; }

/**
 * @brief      Run some frames, then pause.
 */
void EPRunFrames(uint32_t frames) { EPPause(true);framesLeft = frames; }

uint32_t EPFramesLeft(void) { return framesLeft; }
uint32_t EPGetFramesDrawn(void) { return framesDrawn; }
void EPDrawNextFrame(void) { drawNext = true; }
const char *EPBuildCommit(void) { return BUILD_COMMIT; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did.
 */
bool EPUpdate(void) {
    static uint64_t lastDrawn = 0;
    if (paused && framesLeft == 0) return false;
    const uint64_t now = COMClockMicroseconds();
    bool draw = now - lastDrawn >= SEEN_US;
    if (EPIsFlatOut()) next = now;
    else {
        if (now < next) return false;
        const uint64_t late = now - next;
        if (late > VERY_LATE_US) next = now;
        draw = late < EPFrameMicroseconds() || late > VERY_LATE_US || now - lastDrawn >= ALWAYS_US;
    }
    if (drawNext) { drawNext = false;draw = true; }
    if (draw) { lastDrawn = now;framesDrawn++; }
    EPRunFrame(draw);
    if (EPTapeMotorOn()) STGLoading();                                              // Flash the LED
    next += EPFrameMicroseconds();
    if (framesLeft != 0) framesLeft--;
    return true;
}
