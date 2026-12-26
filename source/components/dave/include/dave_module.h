// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dave_module.h
//      Purpose :   Dave : the Enterprise's sound generator, timers and interrupts.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The sound registers ($A0-$AF) and the interrupt register ($B4). The memory paging
//      ($B0-$B3), the keyboard, tape and the system register are the machine's (they are
//      Dave's too, but are connections rather than workings). DaveRun() runs it for a time,
//      making samples into a buffer, which DaveRender() (the sound output) takes from.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

void DaveInitialise(int sampleRate);
void DaveReset(void);
void DaveWrite(uint8_t reg,uint8_t data);                                           // $A0-$AF, $B4
uint8_t DaveReadInterrupts(void);                                                   // $B4 read
void DaveRun(int microseconds);                                                     // Timers, interrupts and sound
int DaveNextTimer(void);                                                            // Microseconds to the timer's next change
bool DaveIRQ(void);                                                                 // A latch set and enabled
void DaveSetInt1(bool low);                                                         // Nick's VINT (falling edge)
void DaveSetInt2(bool low);                                                         // The other external input
void DaveSetExtraLevel(int left,int right);                                         // Added to the output (tape, 0-63)
void DaveRender(int16_t *stereo,int frames);                                        // The sound source
void DaveClearSound(void);                                                          // Empty the buffer (after a stop)
