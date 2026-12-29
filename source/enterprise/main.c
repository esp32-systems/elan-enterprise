// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Enterprise 128 emulator
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the Enterprise in real time, a frame (about a 50th of a second) at a time. Scroll Lock stops
//      it, in the debugger (the runtime's -debug starts it stopped), and Print Screen opens the menu.
//
//      In the runtime, these options can be given too (help.txt) ; files are on the PC if there is one
//      of that name, otherwise on the storage :
//
//          -load <file>        A program, cartridge, disk or tape, by its extension
//          -cart <file>        The cartridge (a 16K-64K ROM file) ; "none", or "basic" (the default)
//          -disk <image>       The disk in drive A: ; -diskb, -diskc, -diskd the others
//          -tape <file>        A tape (.tap or .wav), and LOAD "TAPE:" typed
//          -com <file>         Run a program (.com) : see enterprise_media.c
//          -memory <K>         64, 128 (the default), 256, 512, 1024 or 2048
//          -speed <MHz>        4 (the default), 8 .. 32 ; 0 (or max) is flat out
//          -type <text>        Type it once started : \n is ENTER
//          -fastboot <on|off>  Start flat out, past the logo (on, the default)
//          -frames <n>         Run for n frames, then close
//          -screenshot <file>  Save the display (a PPM file) when it closes
//          -dump <file>        Save memory, all 64K as the Z80 sees it, when it closes
//          -wav <file>         Record the sound, and don't play it
//

#include "enterprise.h"
#include "input.h"
#include "menu.h"
#include "roms_module.h"
#include "dave_module.h"                                                            // (-wav : the sound source)
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "z80_debugger.h"
#endif

static ROMFILE romFiles[] = {                                                       // In /systems/roms/elan-enterprise
    { "exos21.rom",EP_EXOS_SIZE,NULL },
    { "exdos13.rom",EP_EXDOS_SIZE,NULL },
    { "basic21.rom",EP_BASIC_SIZE,NULL },
    { NULL,0,NULL }
};

static const char *cartOption = NULL,*tapeOption = NULL,*comOption = NULL,*typeOption = NULL;
static const char *diskOption[4] = { NULL,NULL,NULL,NULL };
static const char *screenshot = NULL,*dumpFile = NULL;
static int memoryOption = 0,speedOption = -1,framesOption = 0,fastBootOption = -1;
#ifdef RUNTIME
static const char *wavOption = NULL;                                                // -wav <file> : record the sound
static FILE *wavFile = NULL;
static uint32_t wavSamples = 0;                                                     // Written so far
static uint64_t wavDue = 0;                                                         // Samples x 1,000,000 owed
#endif

/**
 * @brief      -load : it is what its extension says.
 */
static void _LoadOption(const char *name) {
    const char *dot = strrchr(name,'.');
    if (dot == NULL) dot = "";
    if (strcasecmp(dot,".img") == 0 || strcasecmp(dot,".dsk") == 0) diskOption[0] = name;
    else if (strcasecmp(dot,".tap") == 0 || strcasecmp(dot,".wav") == 0) tapeOption = name;
    else if (strcasecmp(dot,".rom") == 0 || strcasecmp(dot,".bin") == 0) cartOption = name;
    else comOption = name;
}

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    static const struct { const char *name,**value; } texts[] = {
        { "-cart",&cartOption },{ "-tape",&tapeOption },{ "-com",&comOption },{ "-type",&typeOption },
        { "-disk",&diskOption[0] },{ "-diska",&diskOption[0] },{ "-diskb",&diskOption[1] },
        { "-diskc",&diskOption[2] },{ "-diskd",&diskOption[3] },
        #ifdef RUNTIME
        { "-wav",&wavOption },
        #endif
        { "-screenshot",&screenshot },{ "-dump",&dumpFile }
    };
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (value == NULL) continue;
        for (unsigned n = 0;n < sizeof(texts) / sizeof(texts[0]);n++) if (strcmp(option,texts[n].name) == 0) *texts[n].value = value;
        if (strcmp(option,"-load") == 0) _LoadOption(value);
        if (strcmp(option,"-memory") == 0) memoryOption = atoi(value);
        if (strcmp(option,"-speed") == 0) speedOption = (strcasecmp(value,"max") == 0) ? 0 : atoi(value);
        if (strcmp(option,"-fastboot") == 0) fastBootOption = (strcasecmp(value,"off") != 0);
        if (strcmp(option,"-frames") == 0) framesOption = atoi(value);
    }
}

/**
 * @brief      Text from the command line, with \\n made a new line.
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
    if (comOption != NULL) EPLoadProgram(comOption);                                // (It types its own LOAD.)
    else if (typing[0] != '\0') EPTypeWhenReady(typing);
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(screenshot,"wb");
    if (f == NULL) { LOG("Can't write %s",screenshot);return false; }
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Save memory, for -dump.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(EPReadMemory(a),f);
    return fclose(f) == 0;
}

#ifdef RUNTIME
//
//      -wav <file> : the sound recorded, as a WAV (16 bit stereo, at the sound output's rate).
//      The sound output isn't used, so it is right whatever the speed is : each frame, the samples
//      its time is worth are taken from the sound source, and written. The header is written again at
//      the end, with the size.
//
static void _WavHeader(void) {
    uint32_t rate = SNDGetSampleFrequency(),bytes = wavSamples * 4;
    uint8_t h[44] = { 'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
                      1,0,2,0 };                                                    // PCM, stereo
    #define WPUT32(o,v) { h[o] = (v) & 0xFF;h[o+1] = ((v) >> 8) & 0xFF;h[o+2] = ((v) >> 16) & 0xFF;h[o+3] = (v) >> 24; }
    WPUT32(4,36 + bytes);WPUT32(24,rate);WPUT32(28,rate * 4);
    h[32] = 4;h[34] = 16;                                                           // 4 bytes a sample, 16 bits
    memcpy(h + 36,"data",4);WPUT32(40,bytes);
    fseek(wavFile,0,SEEK_SET);
    fwrite(h,1,sizeof(h),wavFile);
    fseek(wavFile,0,SEEK_END);
}

static void _WavOpen(void) {
    wavFile = fopen(wavOption,"wb");
    if (wavFile == NULL) { LOG("Can't write %s",wavOption);return; }
    _WavHeader();                                                                   // (Room for it : filled in later.)
}

static void _WavFrame(void) {
    if (wavFile == NULL) return;
    wavDue += (uint64_t)SNDGetSampleFrequency() * EPFrameMicroseconds();          // This frame's samples
    int16_t stereo[2 * 256];
    while (wavDue >= 1000000) {
        int n = (int)(wavDue / 1000000);
        if (n > 256) n = 256;
        DaveRender(stereo,n);
        for (int i = 0;i < n;i++) fwrite(&stereo[2 * i],2,2,wavFile);
        wavSamples += n;wavDue -= (uint64_t)n * 1000000;
    }
}

static void _WavClose(void) {
    if (wavFile == NULL) return;
    _WavHeader();
    fclose(wavFile);
    LOG("Saved %s",wavOption);
    wavFile = NULL;
}
#endif

/**
 * @brief      Get its ROMs, from the storage : it waits until they are all there.
 *
 * @return     false if they never will be, or it is being closed.
 */
static bool _LoadROMs(void) {
    CTLSetWaiting(true);
    if (!ROMLoad("elan-enterprise",romFiles,CTLUpdate)) return false;
    CTLSetWaiting(false);
    return true;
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
    if (!_LoadROMs()) return 1;
    static const CTLMENU menu = { MEN_ROWS,MEN_COLUMNS,MENIsOpen,MENGetSelected,MENGetText };
    CTLSetMenu(&menu);INPInitialise();
    if (!EPInitialise(romFiles[0].data,romFiles[1].data,romFiles[2].data)) { LOG("There isn't the memory");return 1; }
    ROMFree(&romFiles[0]);ROMFree(&romFiles[1]);                                    // (BASIC is kept, to be put in again.)
    SETLoad();
    _Options();
    #ifdef RUNTIME
    if (wavOption != NULL) { SNDMute(true);_WavOpen(); }                            // (Or it would be taken twice.)
    #endif
    _Setup();
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    LOG("Enterprise 128 running : Print Screen the menu, Scroll Lock the debugger");
    EPStartClock();
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from control.py
        if (MENUpdate()) { COMUpdate();continue; }                                  // It is open : the Enterprise is stopped
        INPUpdate();
        if (framesOption > 0 && (int)EPGetFrameCount() + 1 >= framesOption) EPDrawNextFrame();
        const bool frame = EPUpdate();
        #ifdef RUNTIME
        if (frame) _WavFrame();
        #endif
        if (frame && framesOption > 0 && (int)EPGetFrameCount() >= framesOption) break;
        COMUpdate();
    }
    #ifdef RUNTIME
    _WavClose();
    #endif
    if (screenshot != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    return 0;
}
