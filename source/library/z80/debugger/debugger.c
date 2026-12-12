// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debugger.c
//      Purpose :   Z80 debugger : keys, running, stopping, stepping and breakpoints.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Running, the Z80 runs at full speed, with the breakpoint and the step over address
//      in z80.breakAddress[] : it stops before running either. F10 is checked between
//      calls of Z80Execute() (a scanline's worth). Stopped, Z80Execute() waits here
//      (keeping the display, USB and keys going) until it is told to step or run.
//
//          F10         Stop (running), and show the debugger
//          F5          Run
//          F7          Step one instruction
//          F8          Step over a CALL, RST, DJNZ or repeating block instruction
//          F9          Breakpoint at the top of the disassembly (again : none)
//          F2          The disassembly back to the PC
//          F1          Reset the machine
//          0-9 A-F     The disassembly's address ; with SHIFT or CTRL, the memory's
//          TAB         Held, shows the machine's display
//

#include "common_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "usb_keycodes.h"
#include "z80_module.h"
#include "z80_debugger.h"
#include "debugger_local.h"

DEBUGGERSTATE dbg = {
    .running = true,
    .breakpoint = -1,
    .stepBreakpoint = -1
};

uint8_t (*dbgPeek)(uint16_t address) = NULL;
DBGINFOFUNCTION dbgInfo = NULL;
static void (*machineReset)(void) = NULL;

static bool startStopped = false,started = false;
static bool stepRequest = false,resetRequest = false,runRequest = false;
static uint32_t lastKeyCheck,lastDraw;
static bool wasDown[256];

/**
 * @brief      The machine's part : reading memory, its own lines, and resetting it.
 */
void DBGSetMachine(uint8_t (*peek)(uint16_t address),DBGINFOFUNCTION info,void (*reset)(void)) {
    dbgPeek = peek;dbgInfo = info;machineReset = reset;
}

void DBGStartStopped(void) {
    startStopped = true;
}

bool DBGIsShowing(void) {
    return dbg.showing;
}

bool DBGIsStopped(void) {
    return !dbg.running;
}

// *******************************************************************************************
//
//                                  Running and stopping
//
// *******************************************************************************************

static void _SetBreaks(bool on) {
    z80.breakAddress[0] = on ? dbg.breakpoint : -1;
    z80.breakAddress[1] = on ? dbg.stepBreakpoint : -1;
    z80.breakEnabled = on && (dbg.breakpoint >= 0 || dbg.stepBreakpoint >= 0);
}

static void _Redraw(void) {
    DBGDrawScreen();
    DBGPlatformShow();
    lastDraw = COMClock();
}

/**
 * @brief      Stop : sound off, the screen showing the PC.
 */
static void _Stop(void) {
    _SetBreaks(false);
    dbg.running = false;
    dbg.stepBreakpoint = -1;
    dbg.codeAddress = z80.pc;
    DBGPlatformSound(false);
    dbg.showing = true;
    for (int i = 0;i < 256;i++) wasDown[i] = KBDIsUSBKeyDown(i);                    // (F10 is down.)
    _Redraw();
}

/**
 * @brief      One instruction (and an interrupt before it, if there is one).
 *
 * @return     T-states
 */
static int _StepOne(void) {
    _SetBreaks(false);
    return Z80ExecuteInstructions(1);
}

/**
 * @brief      Run (F5, or stepping over). If the PC is on a breakpoint, that instruction is
 *             run first.
 *
 * @return     T-states run getting off it.
 */
static int _Run(void) {
    int cycles = 0;
    if (z80.pc == dbg.breakpoint || z80.pc == dbg.stepBreakpoint) cycles = _StepOne();
    _SetBreaks(true);
    dbg.running = true;
    dbg.showing = false;
    DBGPlatformShow();
    DBGPlatformSound(true);
    return cycles;
}

/**
 * @brief      Where step over stops : after a CALL, RST, DJNZ or a repeating block
 *             instruction at the address, else -1 (it is just a step).
 */
int DBGStepOverAddress(uint16_t address) {
    uint8_t op = dbgPeek(address);
    char buffer[32];
    int length = Z80Disassemble(address,buffer,dbgPeek);
    bool over = (op == 0xCD) || ((op & 0xC7) == 0xC4) || ((op & 0xC7) == 0xC7) || op == 0x10;
    if (op == 0xED) {
        uint8_t op2 = dbgPeek(address + 1);
        over = (op2 & 0xF4) == 0xB0;                                                // LDIR, CPIR, INIR, OTIR and the D ones
    }
    return over ? (uint16_t)(address + length) : -1;
}

// *******************************************************************************************
//
//                                          Keys
//
// *******************************************************************************************

static const uint8_t hexKeys[16] = {
    KEY_0,KEY_1,KEY_2,KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_A,KEY_B,KEY_C,KEY_D,KEY_E,KEY_F
};

/**
 * @brief      Check the keys (at most once a millisecond), acting on those that have gone
 *             down.
 */
static void _Keys(void) {
    uint32_t now = COMClock();
    if (now == lastKeyCheck) return;
    lastKeyCheck = now;
    bool keys[256];
    for (int i = 0;i < 256;i++) keys[i] = KBDIsUSBKeyDown(i);
    #define PRESSED(k)  (keys[k] && !wasDown[k])
    bool changed = false;
    if (dbg.running) {
        if (PRESSED(KEY_F10)) _Stop();
    } else {
        if (PRESSED(KEY_F1)) resetRequest = true;
        for (int i = 0;i < 16;i++) {                                                // Hex digits into the code address,
            if (PRESSED(hexKeys[i])) {                                              // with SHIFT or CTRL the data address.
                bool data = KBDIsKeyDown(KBD_MODIFIER);
                uint16_t *a = data ? &dbg.dataAddress : &dbg.codeAddress;
                *a = (uint16_t)((*a << 4) | i);
                changed = true;
            }
        }
        if (PRESSED(KEY_F2)) { dbg.codeAddress = z80.pc;changed = true; }
        if (PRESSED(KEY_F5)) runRequest = true;
        if (PRESSED(KEY_F7)) stepRequest = true;
        if (PRESSED(KEY_F8)) {
            dbg.stepBreakpoint = DBGStepOverAddress(z80.pc);
            if (dbg.stepBreakpoint < 0) stepRequest = true; else runRequest = true;
        }
        if (PRESSED(KEY_F9)) {
            dbg.breakpoint = (dbg.breakpoint == dbg.codeAddress) ? -1 : dbg.codeAddress;
            changed = true;
        }
        bool showing = !keys[KEY_TAB];                                              // TAB held : the display.
        if (showing != dbg.showing) { dbg.showing = showing;changed = true; }
    }
    for (int i = 0;i < 256;i++) wasDown[i] = keys[i];
    if (changed) _Redraw();
}

// *******************************************************************************************
//
//                                      Z80Execute()
//
// *******************************************************************************************

/**
 * @brief      Z80Execute(), under the debugger.
 *
 * @param[in]  cycles  T-states to run
 *
 * @return     T-states run : stopped, it waits here, returning 0 only if the application
 *             is being closed.
 */
int DBGExecute(int cycles) {
    if (!started) {
        started = true;
        DBGPlatformStart();
        _SetBreaks(true);
        if (startStopped) _Stop();
    }
    _Keys();
    int done = 0;
    while (true) {
        if (resetRequest) {                                                         // F1
            resetRequest = false;
            if (machineReset != NULL) machineReset(); else Z80Reset();
            dbg.codeAddress = z80.pc;
            _Redraw();
        }
        if (dbg.running) break;
        if (runRequest) {
            runRequest = false;
            done += _Run();
            break;
        }
        if (stepRequest) {
            stepRequest = false;
            done += _StepOne();
            dbg.codeAddress = z80.pc;
            _Redraw();
            return done;
        }
        if (!COMAppRunning()) return done;                                          // Closed : let the application end.
        COMUpdate();
        _Keys();
        if (COMClock() - lastDraw >= 100) _Redraw();
    }
    done += Z80ExecuteInstructions(cycles);
    if (z80.breakHit) {
        z80.breakHit = false;
        _Stop();
    }
    return done;
}
