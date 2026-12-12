// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Enterprise 128.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the Enterprise in real time, a frame (about a 50th of a second) at a time. F12
//      is the menu, F10 the debugger.
//
//      In the runtime, these options can be given too (as make run ARGS="...") ; files are
//      a file on the PC if there is one, otherwise on the storage (source/runtime/storage) :
//
//          -cart <file>        The cartridge (a 16K-64K ROM file) ; "none" for none,
//                              "basic" for BASIC 2.1 (built in, and the default)
//          -disk <image>       The disk in drive A: ; -diskb, -diskc, -diskd the others
//          -tape <file>        A tape (.tap or .wav), and LOAD "TAPE:" typed
//          -com <file>         Run a program (.com) : see enterprise_media.c
//          -memory <K>         64, 128 (the default), 256, 512, 1024 or 2048
//          -speed <MHz>        4 (the default), 8 .. 32 ; "max" as fast as it goes
//          -type <text>        Type it once started : \n is ENTER
//          -fastboot <on|off>  Start flat out, past the logo (on, the default)
//          -screenshot <file>  With -frames : save the display (.bmp) then
//          -frames <n>         stop after n frames
//
//      The runtime's own : -debug starts in the debugger, -headless has no window.
//

#include "enterprise.h"
#include <string.h>
#include <strings.h>
#include <stdlib.h>

static const char *cartOption = NULL,*tapeOption = NULL,*comOption = NULL,*typeOption = NULL;
static const char *diskOption[4] = { NULL,NULL,NULL,NULL };
static const char *screenshot = NULL;
static int memoryOption = 0,speedOption = -1,framesOption = 0,fastBootOption = -1;

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        if (strcmp(option,"-cart") == 0) cartOption = value;
        if (strcmp(option,"-disk") == 0 || strcmp(option,"-diska") == 0) diskOption[0] = value;
        if (strcmp(option,"-diskb") == 0) diskOption[1] = value;
        if (strcmp(option,"-diskc") == 0) diskOption[2] = value;
        if (strcmp(option,"-diskd") == 0) diskOption[3] = value;
        if (strcmp(option,"-tape") == 0) tapeOption = value;
        if (strcmp(option,"-com") == 0) comOption = value;
        if (strcmp(option,"-type") == 0) typeOption = value;
        if (strcmp(option,"-memory") == 0) memoryOption = atoi(value);
        if (strcmp(option,"-speed") == 0) speedOption = (strcasecmp(value,"max") == 0) ? 0 : atoi(value);
        if (strcmp(option,"-fastboot") == 0) fastBootOption = (strcasecmp(value,"off") != 0);
        if (strcmp(option,"-screenshot") == 0) screenshot = value;
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
    }
}

/**
 * @brief      Text from the command line, with \n made a new line.
 */
static void _Unescape(char *out,const char *in,int size) {
    int n = 0;
    while (*in != '\0' && n < size - 1) {
        if (in[0] == '\\' && in[1] == 'n') { out[n++] = '\n';in += 2; }
        else out[n++] = *in++;
    }
    out[n] = '\0';
}

/**
 * @brief      Save the display as a 24 bit BMP (-screenshot).
 */
static void _Screenshot(const char *name) {
    uint8_t *fb = DSPGetFrameBuffer();
    FILE *f = fopen(name,"wb");
    if (f == NULL || fb == NULL) { LOG("Can't write %s",name);if (f) fclose(f);return; }
    uint32_t size = 54 + DSP_STRIDE * DSP_HEIGHT;
    uint8_t header[54] = { 'B','M' };
    #define PUT32(o,v) { header[o] = (v) & 0xFF;header[o+1] = ((v) >> 8) & 0xFF;header[o+2] = ((v) >> 16) & 0xFF;header[o+3] = (v) >> 24; }
    PUT32(2,size);PUT32(10,54);PUT32(14,40);PUT32(18,DSP_WIDTH);PUT32(22,DSP_HEIGHT);
    header[26] = 1;header[28] = 24;
    PUT32(34,DSP_STRIDE * DSP_HEIGHT);
    fwrite(header,1,54,f);
    for (int y = DSP_HEIGHT - 1;y >= 0;y--) fwrite(fb + y * DSP_STRIDE,1,DSP_STRIDE,f);
    fclose(f);
    LOG("Saved %s",name);
}

/**
 * @brief      Put in the media, and set it up, as the command line says.
 */
static void _Setup(void) {
    if (memoryOption != 0) EPSetMemory(memoryOption);
    if (speedOption >= 0) EPSetSpeed(speedOption);
    if (fastBootOption >= 0) EPSetFastBoot(fastBootOption);
    if (cartOption != NULL) {
        if (strcasecmp(cartOption,"none") == 0) EPInsertCartridge(NULL);
        else if (strcasecmp(cartOption,"basic") == 0) EPInsertCartridge("");
        else EPInsertCartridge(cartOption);
    }
    for (int d = 0;d < 4;d++) if (diskOption[d] != NULL) EPInsertDisk(d,diskOption[d]);
    EPReset(true);
    static char typing[256];
    typing[0] = '\0';
    if (tapeOption != NULL && EPInsertTape(tapeOption)) strcpy(typing,"load \"tape:\"\n");
    if (typeOption != NULL) _Unescape(typing + strlen(typing),typeOption,sizeof(typing) - strlen(typing));
    if (comOption != NULL) {
        EPLoadProgram(comOption);                                                   // (It types its own LOAD.)
    } else if (typing[0] != '\0') {
        EPTypeWhenReady(typing);
    }
}

/**
 * @brief      Run the Enterprise.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    _Options();
    if (!EPInitialise()) {
        LOG("Cannot start the Enterprise");
        while (COMAppRunning()) COMUpdate();
        return 1;
    }
    _Setup();
    LOG("Enterprise 128 running : F12 the menu, F10 the debugger");
    uint64_t next = COMClockMicroseconds(),busy = 0,emulated = 0;
    uint32_t frames = 0,totalFrames = 0;
    while (COMAppRunning()) {
        bool menu = EPMenuUpdate();
        uint64_t now = COMClockMicroseconds();
        if (EPIsFlatOut()) next = now;                                              // Flat out : no waiting.
        if (now >= next && !menu) {
            if (now - next > 200000) next = now;                                    // Too far behind : catch up.
            EPRunFrame();
            next += EPFrameMicroseconds();
            emulated += EPFrameMicroseconds();
            busy += COMClockMicroseconds() - now;
            totalFrames++;
            if (framesOption > 0 && (int)totalFrames >= framesOption) {
                if (screenshot != NULL) _Screenshot(screenshot);
                #ifdef RUNTIME
                SYSExit(0);
                #endif
                framesOption = 0;
            }
            if (++frames == 250) {                                                  // Every 250 frames, how busy.
                LOG("%u%% busy for %u%% of real time (Z80 %u%%, Nick %u%%, Dave %u%%), %uK free",
                    (unsigned)(busy * 100 / emulated),(unsigned)(emulated * 100 / (emulated > busy ? emulated : busy)),
                    (unsigned)(epTimeCPU * 100 / emulated),(unsigned)(epTimeVideo * 100 / emulated),
                    (unsigned)(epTimeOther * 100 / emulated),(unsigned)(COMGetFreeSystemMemory() / 1024));
                frames = 0;busy = emulated = 0;epTimeCPU = epTimeVideo = epTimeOther = 0;
            }
        }
        COMUpdate();
    }
    return 0;
}
