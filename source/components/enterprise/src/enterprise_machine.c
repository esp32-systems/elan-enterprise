// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      enterprise_machine.c
//      Purpose :   The Enterprise 128 : memory, I/O, and running a scanline at a time.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The Z80 sees four 16K pages, each any of 256 16K segments, as Dave's paging
//      registers ($B0-$B3) say. Segments 0-1 are EXOS 2.1, 4-7 the cartridge, $20-$21
//      EXDOS ; the RAM is the top segments, $FC-$FF (the 64K Nick sees) and down from
//      there. Anything else reads $FF, and writes to it (or a ROM) go nowhere.
//
//      A scanline is 64us : the Z80 runs for its share of the time (256 T-states at
//      4MHz), Dave for 64us (timers, interrupts, sound), the tape too, then Nick makes the
//      line. Wait states aren't done, nor is the Z80 being slowed by Nick in the video
//      RAM : basic emulation, not cycle accurate.
//

#include "enterprise_local.h"
#include "sound_module.h"
#include <stdio.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define LINE_US         (64)
#define MAX_FRAME_LINES (400)                                                       // A frame ends by then, whatever Nick does

static uint8_t *ram = NULL;                                                         // The RAM, $FC-$FF last
static int ramK = 0;
static uint8_t *romArea = NULL;                                                     // EXOS, EXDOS, the cartridge (in RAM)
static uint8_t *segmentMap[256];                                                    // Each segment, NULL : nothing
static bool segmentWritable[256];
static uint8_t *readPage[4],*writePage[4];
static const uint8_t *codePages[4];                                                 // readPage, less its address
static uint8_t pageSegment[4];
static uint8_t *nothing,*discard;                                                   // Reads $FF ; writes go here
static uint8_t keyboardRow,portB5;
static int speedMHz = EP_DEFAULT_MHZ;
static bool turbo = false;
static int cyclesOver = 0;
static int daveDone = 0;                                                            // How much of the line Dave has run, in microseconds
static uint32_t frameMicroseconds;
uint64_t epTimeCPU,epTimeVideo,epTimeOther;
uint64_t epTStates = 0;
bool epInterruptsStarted = false;                                                   // EXOS has set the interrupts up
static bool fastBoot = true;                                                        // Cold resets flat out (see EPSetFastBoot)
static uint32_t frameCount = 0;
static int cartridgeSize = 0;

#define ROM_SIZE        (0x8000 + 0x8000 + 0x10000)                                 // EXOS, EXDOS, cartridge
#define CART_AREA       (romArea + 0x10000)

// *******************************************************************************************
//
//                                  Memory, as the Z80 sees it
//
// *******************************************************************************************

static void _SetPage(int page,uint8_t segment) {
    pageSegment[page] = segment;
    uint8_t *p = segmentMap[segment];
    readPage[page] = (p != NULL) ? p : nothing;
    codePages[page] = readPage[page] - page * SEGMENT_SIZE;
    writePage[page] = (p != NULL && segmentWritable[segment]) ? p : discard;
}

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t a) {
    return readPage[a >> 14][a & 0x3FFF];
}

static inline __attribute__((always_inline)) void _Write(uint16_t a,uint8_t d) {
    writePage[a >> 14][a & 0x3FFF] = d;
}

uint8_t EPReadMemory(uint16_t address) { return _Read(address); }
void EPWriteMemory(uint16_t address,uint8_t data) { _Write(address,data); }
uint8_t EPPeek(uint16_t address) { return _Read(address); }
uint8_t EPGetPage(int page) { return pageSegment[page & 3]; }
uint8_t *EPSegment(uint8_t segment) { return segmentMap[segment]; }

// *******************************************************************************************
//
//                                          I/O
//
// *******************************************************************************************

static void _UpdateIRQ(void) {
    Z80SetIRQ(DaveIRQ());
}

//
//      Dave is run a line at a time. But EXOS times the tape with interrupts from a tone channel, much
//      closer together than that, so while a motor is on Dave is kept up to date all the time.
//
static inline bool _IsTapeTiming(void) { return (portB5 & 0xC0) != 0; }

static int _InLine(void) {                                                          // Microseconds into this line
    const int us = (cyclesOver + z80.elapsed) / ((speedMHz == 0) ? EP_DEFAULT_MHZ : speedMHz);
    return us < LINE_US ? us : LINE_US;
}

static void _CatchUp(int us) {
    if (us > daveDone) { DaveRun(us - daveDone);daveDone = us; }
}

static uint8_t _In(uint16_t port) {
    uint8_t p = port & 0xFF;
    if (p >= 0x10 && p <= 0x1F) return EPDiskRead(p);
    switch (p) {
        case 0xB0: case 0xB1: case 0xB2: case 0xB3:
            return pageSegment[p & 3];
        case 0xB4:
            if (_IsTapeTiming()) _CatchUp(_InLine());
            return DaveReadInterrupts();
        case 0xB5:                                                                  // The keyboard row selected
            return keyboardRow < 10 ? EPKeyboardRow(keyboardRow) : 0xFF;
        case 0xB6: {                                                                // Joysticks (bit 0), tape (bits 6, 7)
            uint8_t n = 0x0F & (0xF8 | EPJoystickBits(keyboardRow));
            if (!EPTapeInput(_InLine())) n |= 0xC0;
            return n;
        }
    }
    return 0xFF;
}

static void _Out(uint16_t port,uint8_t data) {
    uint8_t p = port & 0xFF;
    if (p >= 0x10 && p <= 0x1F) { EPDiskWrite(p,data);return; }
    if (p >= 0x80 && p <= 0x8F) { NickWrite(p,data);return; }
    if (_IsTapeTiming() && ((p >= 0xA0 && p <= 0xAF) || p == 0xB4)) { _CatchUp(_InLine());z80.stop = true; }   // (Its next interrupt may be sooner.)
    if (p >= 0xA0 && p <= 0xAF) { DaveWrite(p,data);return; }
    switch (p) {
        case 0xB0: case 0xB1: case 0xB2: case 0xB3:
            _SetPage(p & 3,data);
            break;
        case 0xB4:
            epInterruptsStarted = true;                                             // (EXOS has started.)
            DaveWrite(p,data);
            _UpdateIRQ();
            break;
        case 0xB5:                                                                  // Keyboard row, tape motors (6, 7)
            keyboardRow = data & 0x0F;
            if ((portB5 ^ data) & 0xC0) z80.stop = true;                            // (It may be timed differently now.)
            portB5 = data;
            break;
    }
}

#define Z80_READ(a)         _Read(a)
#define Z80_FETCH(a)        _Read(a)
#define Z80_WRITE(a,d)      _Write(a,d)
#define Z80_M1(a)           _Read(a)
#define Z80_IN(p)           _In(p)
#define Z80_OUT(p,d)        _Out(p,d)
#define Z80_NEXTREG(r,d)    ((void)(d))                                             // (There is none.)
#define Z80_RETN()          { }
#define Z80_RETI()          { }
#define Z80_IM()            { }
#define Z80_ACKNOWLEDGE()   (0xFF)                                                  // Nothing drives the bus
#define Z80_TRAPS           (0)                                                     // No address needs Z80_M1
#define Z80_PAGES(p)        (codePages[p])                                          // Code is read through pointers
#define Z80_PAGE_SHIFT      (14)
#include "z80_execute.h"

#ifdef CPU_DEBUGGER
int Z80Execute(int cycles) { return DBGExecute(cycles); }
#else
int Z80Execute(int cycles) { return Z80ExecuteInstructions(cycles); }
#endif

// *******************************************************************************************
//
//                                      Set up
//
// *******************************************************************************************

#ifdef CPU_DEBUGGER
//
//      The debugger's lines : the segments in pages 0-3, and Nick's line parameter table.
//
static void _DebugInfo(int line,char *buffer) {
    if (line == 0) sprintf(buffer,"PG\t%02X %02X %02X %02X",pageSegment[0],pageSegment[1],pageSegment[2],pageSegment[3]);
    if (line == 1) sprintf(buffer,"LP\t%04X",NickGetLPT());
}

static void _DebugReset(void) {
    EPReset(false);
}
#endif

static void *_Allocate(size_t size,bool fast) {
    #ifndef RUNTIME
    void *p = fast ? heap_caps_malloc(size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) : NULL;
    if (p == NULL) p = heap_caps_malloc(size,MALLOC_CAP_SPIRAM);
    return p;
    #else
    return malloc(size);
    #endif
}

/**
 * @brief      Work out which segments are what : ROMs, the cartridge and the RAM.
 */
static void _MapSegments(void) {
    for (int i = 0;i < 256;i++) { segmentMap[i] = NULL;segmentWritable[i] = false; }
    segmentMap[EXOS_SEGMENT] = romArea;segmentMap[EXOS_SEGMENT + 1] = romArea + SEGMENT_SIZE;
    segmentMap[EXDOS_SEGMENT] = romArea + 0x8000;segmentMap[EXDOS_SEGMENT + 1] = romArea + 0xC000;
    int segments = ramK / 16;
    for (int i = 0;i < segments;i++) {
        int s = 256 - segments + i;
        segmentMap[s] = ram + i * SEGMENT_SIZE;
        segmentWritable[s] = true;
    }
    EPMapCartridge(cartridgeSize);                                                  // (It sets the pages.)
}

/**
 * @brief      The cartridge's segments : those with something in (not all $FF) are
 *             there, from segment 4.
 */
void EPMapCartridge(int size) {
    cartridgeSize = size;
    for (int i = 0;i < 4;i++) segmentMap[CART_SEGMENT + i] = (i * SEGMENT_SIZE < size) ? CART_AREA + i * SEGMENT_SIZE : NULL;
    for (int p = 0;p < 4;p++) _SetPage(p,pageSegment[p]);
}

uint8_t *EPCartridgeArea(void) { return CART_AREA; }

/**
 * @brief      Set up the machine (64K, 128K ...), and reset it.
 *
 * @param[in]  exos   EXOS (EP_EXOS_SIZE). It and EXDOS are copied
 * @param[in]  exdos  EXDOS (EP_EXDOS_SIZE)
 * @param[in]  basic  BASIC (EP_BASIC_SIZE), the cartridge to start with. It must stay where it is
 *
 * @return     false if there isn't the memory.
 */
bool EPInitialise(const uint8_t *exos,const uint8_t *exdos,const uint8_t *basic) {
    romArea = _Allocate(ROM_SIZE,true);
    nothing = _Allocate(SEGMENT_SIZE,true);
    discard = _Allocate(SEGMENT_SIZE,true);
    if (romArea == NULL || nothing == NULL || discard == NULL) return false;
    memset(romArea,0xFF,ROM_SIZE);
    memset(nothing,0xFF,SEGMENT_SIZE);
    memcpy(romArea,exos,EP_EXOS_SIZE);
    memcpy(romArea + 0x8000,exdos,EP_EXDOS_SIZE);
    epBasicROM = basic;
    if (!EPSetMemory(EP_DEFAULT_MEMORY)) return false;
    #ifdef CPU_DEBUGGER
    DBGSetMachine(EPPeek,_DebugInfo,_DebugReset);
    #endif
    DaveInitialise(SNDGetSampleFrequency());
    EPKeyboardInitialise();
    EPDiskInitialise();
    EPInsertCartridge("");                                                          // BASIC
    SNDSetSource(DaveRender);
    EPReset(true);
    return true;
}

/**
 * @brief      The RAM : 64K to 2MB, in 16K segments down from $FF. Resets the machine.
 *
 * @return     false if there isn't the memory (the size is as it was).
 */
bool EPSetMemory(int kilobytes) {
    if (kilobytes < 64) kilobytes = 64;
    if (kilobytes > 2048) kilobytes = 2048;
    kilobytes &= ~15;
    if (kilobytes != ramK) {
        uint8_t *newRam = _Allocate(kilobytes * 1024,kilobytes <= 128);
        if (newRam == NULL) { LOG("No memory for %dK",kilobytes);return false; }
        if (ram != NULL) free(ram);
        ram = newRam;ramK = kilobytes;
        NickInitialise(ram + (ramK - 64) * 1024);                                   // $FC-$FF, the last 64K
    }
    _MapSegments();
    EPReset(true);
    LOG("Memory : %dK",ramK);
    return true;
}

int EPGetMemory(void) { return ramK; }

/**
 * @brief      Reset. A cold reset clears the RAM, so EXOS starts as at power on ; a warm
 *             one is the reset button.
 */
void EPReset(bool cold) {
    if (ram == NULL) return;
    if (cold) {
        memset(ram,0,ramK * 1024);
        uint8_t *top = ram + (ramK - 16) * 1024;                                    // Segment $FF : EXOS's flags
        memset(top + 0x3200,0xFF,0x100);
    }
    for (int p = 0;p < 4;p++) _SetPage(p,0);
    keyboardRow = 0;portB5 = 0;
    epInterruptsStarted = false;
    DaveReset();
    if (cold) NickReset();                                                          // The button leaves Nick going : EXOS changes
    EPDiskReset();                                                                  // its table's address, but doesn't start it.
    Z80Reset();
    cyclesOver = 0;
    EPStartupCancel();
    if (cold && fastBoot) EPTypeWhenReady("");                                      // (Nothing to type.)
}

// *******************************************************************************************
//
//                                      Speed
//
// *******************************************************************************************

void EPSetSpeed(int mhz) {
    if (mhz < 0) mhz = 0;
    if (mhz > EP_MAX_MHZ) mhz = EP_MAX_MHZ;
    speedMHz = mhz;
}

int EPGetSpeed(void) { return speedMHz; }
bool EPIsFlatOut(void) { return speedMHz == 0 || turbo || EPTapeMotorOn(); }
void EPSetTurbo(bool on) { turbo = on; }

//
//      Fast boot : a cold reset runs flat out through EXOS's memory test, a key is pressed
//      for the logo, and it goes back to its speed once BASIC (or whatever) has started.
//
void EPSetFastBoot(bool on) { fastBoot = on; }
bool EPGetFastBoot(void) { return fastBoot; }
bool EPIsTurbo(void) { return turbo; }

// *******************************************************************************************
//
//                                      Running
//
// *******************************************************************************************

/**
 * @brief      Run one scanline.
 *
 * @return     true if the frame has ended (Nick's vertical sync).
 */
static bool _Scanline(void) {
    uint64_t t0 = COMClockMicroseconds();
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;                                                 // Not over the debugger : all
    bool showing = DBGIsShowing();                                                  // drawn again when it goes.
    if (showing) NickSkipDrawing(true);
    if (wasShowing && !showing) NickRedrawAll();
    wasShowing = showing;
    #endif
    int mhz = (speedMHz == 0) ? EP_DEFAULT_MHZ : speedMHz;                          // (Flat out : at 4MHz, as fast as can be.)
    int cycles = mhz * LINE_US;
    while (cyclesOver < cycles) {
        int limit = cycles;
        if (_IsTapeTiming()) limit = (daveDone + DaveNextTimer()) * mhz;            // To the timer's next interrupt
        if (limit > cycles) limit = cycles;
        if (limit <= cyclesOver) limit = cyclesOver + 1;
        z80.elapsed = 0;
        int done = Z80Execute(limit - cyclesOver);
        if (done == 0) break;                                                       // (The debugger : closing.)
        cyclesOver += done;epTStates += done;z80.elapsed = 0;
        if (_IsTapeTiming()) { _CatchUp(_InLine());_UpdateIRQ(); }
    }
    cyclesOver -= cycles;
    if (cyclesOver < 0) cyclesOver = 0;
    uint64_t t1 = COMClockMicroseconds();
    _CatchUp(LINE_US);daveDone = 0;
    EPTapeRun(LINE_US,(portB5 & 0xC0) != 0);
    uint64_t t2 = COMClockMicroseconds();
    bool frameEnd = NickScanline();
    DaveSetInt1(NickVideoInterrupt());
    _UpdateIRQ();
    uint64_t t3 = COMClockMicroseconds();
    epTimeCPU += t1 - t0;epTimeOther += t2 - t1;epTimeVideo += t3 - t2;
    return frameEnd;
}

/**
 * @brief      Run a frame : until Nick's next vertical sync (312 lines, 20ms, as EXOS
 *             sets it up), then read the keyboard.
 *
 * @param[in]  draw  false : run it, but don't draw it
 */
void EPRunFrame(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    #ifdef CPU_DEBUGGER
    if (DBGIsShowing()) draw = false;                                               // Not over the debugger.
    #endif
    NickSkipDrawing(!draw);
    int lines = 0;
    while (!_Scanline() && ++lines < MAX_FRAME_LINES) {}
    frameMicroseconds = (lines + 1) * LINE_US;
    EPKeyboardUpdate();
    EPStartupUpdate();
    frameCount++;
}

uint32_t EPGetFrameCount(void) { return frameCount; }

uint32_t EPFrameMicroseconds(void) {
    return frameMicroseconds;
}
