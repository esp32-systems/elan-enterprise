// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      enterprise_local.h
//      Purpose :   The Enterprise 128, shared between its files.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdlib.h>
#include <string.h>
#include "enterprise_module.h"
#include "z80_module.h"
#include "nick_module.h"
#include "dave_module.h"

#define FS_NAME_SIZE    (192)                                                       // Media file names kept
#define SEGMENT_SIZE    (0x4000)
#define EXOS_SEGMENT    (0x00)                                                      // EXOS 2.1, 32K
#define CART_SEGMENT    (0x04)                                                      // The cartridge, up to 64K
#define EXDOS_SEGMENT   (0x20)                                                      // EXDOS 1.3, 32K
#define VIDEO_SEGMENT   (0xFC)                                                      // $FC-$FF : what Nick sees

//
//      The ROMs built in (made from documents/ep128 by the application's Makefile).
//
extern const uint8_t exosRom[],exdosRom[],basicRom[];
extern const uint32_t exosRom_size,exdosRom_size,basicRom_size;

//
//      Keyboard and joysticks (enterprise_keyboard.c)
//
void EPKeyboardInitialise(void);
void EPKeyboardUpdate(void);                                                        // Each frame
uint8_t EPKeyboardRow(int row);                                                     // $B5 : a row, 0 bits pressed
uint8_t EPJoystickBits(int row);                                                    // $B6 bit 0 : the joysticks
bool EPKeyboardReleased(void);                                                      // No key down (after the menu)

//
//      Disks (enterprise_disk.c) : the EXDOS card's WD1770, ports $10-$1F
//
void EPDiskInitialise(void);
void EPDiskReset(void);
uint8_t EPDiskRead(uint8_t port);
void EPDiskWrite(uint8_t port,uint8_t data);
bool EPDiskInsertImage(int drive,const char *name,uint8_t *image,uint32_t size,bool fromFile);

//
//      Tape (enterprise_tape.c)
//
void EPTapeRun(int microseconds,bool motor);                                        // Plays while the motor is on
bool EPTapeInput(void);                                                             // The level read
bool EPTapeMotorOn(void);                                                           // Playing

//
//      The cartridge area (enterprise_machine.c)
//
uint8_t *EPCartridgeArea(void);                                                     // 64K, segments 4-7
void EPMapCartridge(int size);                                                      // Which of them are there

//
//      Media (enterprise_media.c)
//
extern bool epInterruptsStarted;                                                    // EXOS has set its interrupts up
void EPStartupUpdate(void);
void EPStartupCancel(void);                                                         // Nothing waiting to be typed                                                         // Each frame : typing once started

//
//      Debugger
//
uint8_t EPPeek(uint16_t address);                                                   // Read, without side effects
