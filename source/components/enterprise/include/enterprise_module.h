// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      enterprise_module.h
//      Purpose :   The Enterprise 128 : the machine, and its media.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"

#define EP_DEFAULT_MHZ      (4)                                                     // The Z80's speed
#define EP_MAX_MHZ          (32)                                                    // The fastest step ; 0 is flat out
#define EP_DEFAULT_MEMORY   (128)                                                   // K of RAM

//
//      The machine (enterprise_machine.c)
//
#define EP_EXOS_SIZE        (0x8000)                                                // Its ROMs
#define EP_EXDOS_SIZE       (0x8000)
#define EP_BASIC_SIZE       (0x4000)

bool EPInitialise(const uint8_t *exos,const uint8_t *exdos,const uint8_t *basic);   // Set up, and reset
void EPReset(bool cold);                                                            // A cold reset clears the RAM
void EPRunFrame(bool draw);                                                         // Until the next frame : about 20ms
uint32_t EPGetFrameCount(void);                                                     // Frames run since it started
uint32_t EPFrameMicroseconds(void);                                                 // How long that frame was
bool EPSetMemory(int kilobytes);                                                    // 64, 128, 256 .. 2048 (resets)
int EPGetMemory(void);
void EPSetSpeed(int mhz);                                                           // 4, 8 .. 32 ; 0 flat out
int EPGetSpeed(void);
bool EPIsFlatOut(void);
void EPSetTurbo(bool on);                                                           // Flat out for now (starting up)
bool EPIsTurbo(void);
void EPSetFastBoot(bool on);                                                        // Cold resets : flat out, past the logo
bool EPGetFastBoot(void);
uint8_t EPReadMemory(uint16_t address);                                             // As the Z80 sees it
void EPWriteMemory(uint16_t address,uint8_t data);
uint8_t EPGetPage(int page);                                                        // The segment in page 0-3
uint8_t *EPSegment(uint8_t segment);                                                // A segment's 16K (NULL : none)
extern uint64_t epTimeCPU,epTimeVideo,epTimeOther;                                  // Microseconds in each, ever
extern uint64_t epTStates;                                                          // Run, ever
//
//      Running it at the right speed (enterprise_run.c)
//
bool EPUpdate(void);                                                                // Run a frame if it is time : true if it did
void EPPause(bool on);
bool EPIsPaused(void);
void EPRunFrames(uint32_t frames);                                                  // Run them, then pause
uint32_t EPFramesLeft(void);
uint32_t EPGetFramesDrawn(void);                                                    // Ever
void EPDrawNextFrame(void);                                                         // Whatever the speed (a screenshot)
void EPStartClock(void);                                                            // Time starts again from now
const char *EPBuildCommit(void);

//
//      Media : file names are on the storage (the SD card) ; in the runtime, a file on
//      the PC is used if there is one of that name.
//
uint8_t *EPLoadFile(const char *name,uint32_t *size);                               // The whole file (malloc'd), or NULL
bool EPWriteFile(const char *name,uint32_t offset,const uint8_t *data,uint32_t size);

bool EPInsertCartridge(const char *name);                                           // NULL : none, "" : BASIC 2.1
const char *EPGetCartridge(void);
bool EPInsertDisk(int drive,const char *name);                                      // Drive 0 (A:) - 3 ; NULL : out
const char *EPGetDisk(int drive);
bool EPInsertTape(const char *name);                                                // ep128emu .tap, or .wav ; NULL out
const char *EPGetTape(void);
void EPRewindTape(void);
bool EPLoadProgram(const char *name);                                               // A .com (or other) file : runs it
void EPTypeText(const char *text);                                                  // As on the keyboard (\n : ENTER)
bool EPIsTyping(void);
int EPTypingLeft(void);                                                             // Characters not yet typed
#define EP_TYPING_SIZE      (250)                                                   // The most there can be
void EPKeyboardWait(void);                                                          // Ignore the keys down now, until they go up
void EPJoystickHold(int player,uint8_t buttons,int frames);                         // control.py ; 0 frames : until changed
void EPTypeWhenReady(const char *text);                                             // Once it has started up

