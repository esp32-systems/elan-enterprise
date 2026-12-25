// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nick_module.h
//      Purpose :   Nick, the Enterprise's video chip.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Nick reads the 64K of video RAM (segments $FC-$FF) itself, a scanline at a time,
//      from the line parameter table. NickScanline() makes one scanline (64us) ; the frame
//      is drawn on the display when the vertical sync comes round, or every 312 lines if
//      there is none. See documents/components/nick.md.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define NICK_LINES_PER_FRAME    (312)                                               // Without a vertical sync

void NickInitialise(const uint8_t *videoRAM);                                       // The 64K Nick sees
void NickReset(void);
void NickWrite(uint8_t port,uint8_t data);                                          // Ports $80-$83 (and mirrors)
bool NickScanline(void);                                                            // One line : true at a frame's end
bool NickVideoInterrupt(void);                                                      // VINT : the line's LPB asks for one
void NickSkipDrawing(bool skip);                                                    // Run without drawing (flat out)
void NickRedrawAll(void);                                                           // Draw every line next frame
uint8_t NickGetBorder(void);
uint16_t NickGetLPT(void);                                                          // The line parameter table (debugger)
bool NickSpeakerOff(void);                                                          // FIXBIAS bit 7 (internal speaker)
uint32_t NickColourToRGB(uint8_t colour);                                           // $RRGGBB
