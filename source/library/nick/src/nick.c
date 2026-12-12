// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      nick.c
//      Purpose :   Nick, the Enterprise's video chip, a scanline at a time.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from the Nick Chip Programmer's Guide (documents/nick.html). Each scanline
//      is 57 slots of 1us ; between the margins of its line parameter block each slot is
//      16 pixels at the highest resolution (pixel mode, 2 colours). A scanline is made as
//      a line of colour bytes, one for each of those pixels, then turned into the
//      display's pixels.
//
//      The display shows VISIBLE_SLOTS slots across, from FIRST_SLOT, 20 pixels each (so 4
//      Nick pixels make 5), and VISIBLE_LINES lines down from TOP_LINE lines after the
//      vertical sync starts, each 2.5 lines high (alternately 2 and 3). That is the
//      picture a TV would show, 960 x 720, in the middle of the 1280 x 720 display. A line
//      is only copied to the display if it has changed.
//

#include <string.h>
#include "nick_module.h"
#include "display_module.h"

#define SLOTS           (57)                                                        // In a scanline
#define FIRST_SLOT      (7)                                                         // The first shown
#define VISIBLE_SLOTS   (48)
#define LINE_PIXELS     (VISIBLE_SLOTS * 16)                                        // Nick's pixels, across
#define OUT_WIDTH       (VISIBLE_SLOTS * 20)                                        // The display's
#define OUT_X           ((DSP_WIDTH - OUT_WIDTH) / 2)
#define TOP_LINE        (22)                                                        // Lines after sync starts
#define VISIBLE_LINES   (288)
#define OUT_HEIGHT      (VISIBLE_LINES * 5 / 2)                                     // (720)
#define OUT_Y           ((DSP_HEIGHT - OUT_HEIGHT) / 2)
#define FREE_RUN_LINES  (340)                                                       // No sync this long : a frame anyway
#define MIN_FRAME_LINES (200)                                                       // Sync sooner : not a new frame

enum { MODE_VSYNC,MODE_PIXEL,MODE_ATTRIBUTE,MODE_CH256,MODE_CH128,MODE_CH64,MODE_UNUSED,MODE_LPIXEL };

static const uint8_t *vram;                                                         // The 64K Nick sees
static uint8_t fixBias,borderColour,lpl,lph;
static uint16_t lptBase;                                                            // The line parameter table

static uint16_t lpbAddress;                                                         // The LPB now
static uint8_t lpb[16];                                                             // and its bytes
static int linesLeft;                                                               // In this mode line
static bool needLoad,forceReload;                                                   // The next line starts a new LPB
static uint16_t ld1,ld2;                                                            // The data pointers, now
static uint8_t palette[16];                                                         // Colours 0-7 the LPB's, 8-15 FIXBIAS

static bool syncOn;                                                                 // Vertical sync now
static int frameLine;                                                               // Lines since sync started
static bool skipDrawing;

static uint8_t line[LINE_PIXELS];                                                   // The scanline's colour bytes
static uint8_t colourBytes[256][3];                                                 // Colour -> blue, green, red
static uint16_t xMap[OUT_WIDTH];                                                    // Display pixel -> Nick pixel
static uint32_t lineHash[VISIBLE_LINES];                                            // What each display line shows
static bool lineValid[VISIBLE_LINES];

//
//      The pixels of a byte in 4 and 16 colour modes, made at the start : bits b3,b7
//      (first pixel) b2,b6 b1,b5 b0,b4 ; and b1,b5,b3,b7 then b0,b4,b2,b6, highest first.
//
static uint8_t fourColours[256][4],sixteenColours[256][2];

/**
 * @brief      The colour a colour byte makes : red bits 0,3,6, green 1,4,7, blue 2,5, the
 *             first the most significant.
 *
 * @return     $RRGGBB
 */
uint32_t NickColourToRGB(uint8_t c) {
    int r = ((c & 1) << 2) | ((c >> 2) & 2) | ((c >> 6) & 1);
    int g = ((c & 2) << 1) | ((c >> 3) & 2) | ((c >> 7) & 1);
    int b = ((c >> 1) & 2) | ((c >> 5) & 1);
    return ((r * 255 / 7) << 16) | ((g * 255 / 7) << 8) | (b * 255 / 3);
}

/**
 * @brief      Set up Nick.
 *
 * @param[in]  videoRAM  The 64K it sees : segments $FC-$FF.
 */
void NickInitialise(const uint8_t *videoRAM) {
    vram = videoRAM;
    for (int i = 0;i < 256;i++) {
        uint32_t rgb = NickColourToRGB(i);
        colourBytes[i][0] = rgb & 0xFF;colourBytes[i][1] = (rgb >> 8) & 0xFF;colourBytes[i][2] = rgb >> 16;
        for (int p = 0;p < 4;p++) {
            fourColours[i][p] = (((i >> (3 - p)) & 1) << 1) | ((i >> (7 - p)) & 1);
        }
        for (int p = 0;p < 2;p++) {
            sixteenColours[i][p] = (((i >> (1 - p)) & 1) << 3) | (((i >> (5 - p)) & 1) << 2) |
                                   (((i >> (3 - p)) & 1) << 1) | ((i >> (7 - p)) & 1);
        }
    }
    for (int i = 0;i < OUT_WIDTH;i++) xMap[i] = i * 16 / 20;
    NickReset();
}

/**
 * @brief      Reset : the registers are cleared, and the table starts again.
 */
void NickReset(void) {
    fixBias = borderColour = lpl = lph = 0;
    lptBase = 0;lpbAddress = 0;
    needLoad = true;forceReload = true;
    linesLeft = 0;syncOn = false;frameLine = 0;
    memset(lpb,0,sizeof(lpb));
    NickRedrawAll();
}

/**
 * @brief      Write a register : ports $80-$8F, the register is the bottom 2 bits.
 */
void NickWrite(uint8_t port,uint8_t data) {
    switch (port & 3) {
        case 0: fixBias = data;break;                                               // FIXBIAS
        case 1: borderColour = data;break;                                          // BORDER
        case 2: lpl = data;break;                                                   // LPL
        case 3:                                                                     // LPH
            lph = data;
            if ((data & 0x80) == 0) { forceReload = true;needLoad = true; }         // Start the table now
            break;
    }
    lptBase = ((lph & 0x0F) << 12) | (lpl << 4);
}

bool NickVideoInterrupt(void) { return (lpb[1] & 0x80) != 0; }
uint8_t NickGetBorder(void) { return borderColour; }
uint16_t NickGetLPT(void) { return lptBase; }
bool NickSpeakerOff(void) { return (fixBias & 0x80) != 0; }
void NickSkipDrawing(bool skip) { skipDrawing = skip; }

void NickRedrawAll(void) {
    memset(lineValid,0,sizeof(lineValid));
}

// *******************************************************************************************
//
//                                  Making a scanline
//
// *******************************************************************************************

//
//      Pixels into the line, if they are in the part shown. x is in Nick's pixels from the
//      start of the slot shown first ; each pixel is `width` of them.
//
static inline void _Pixels(int x,int width,uint8_t colour) {
    for (int i = 0;i < width;i++,x++) {
        if ((unsigned)x < LINE_PIXELS) line[x] = colour;
    }
}

//
//      A byte of a palette colour mode (or 256 colours), 8 (pixel) or 16 (one byte a slot)
//      Nick pixels across.
//
static void _Byte(int x,uint8_t b,int colourMode,int scale,int offset) {
    switch (colourMode) {
        case 0:                                                                     // 2 colours
            for (int i = 0;i < 8;i++) _Pixels(x + i * scale,scale,palette[((b >> (7 - i)) & 1) | offset]);
            break;
        case 1:                                                                     // 4
            for (int i = 0;i < 4;i++) _Pixels(x + i * 2 * scale,2 * scale,palette[fourColours[b][i] | offset]);
            break;
        case 2:                                                                     // 16
            for (int i = 0;i < 2;i++) _Pixels(x + i * 4 * scale,4 * scale,palette[sixteenColours[b][i]]);
            break;
        default:                                                                    // 256
            _Pixels(x,8 * scale,b);
            break;
    }
}

//
//      Read the next LPB, from the start of the table if the last one said so (or LPH was
//      written to start it again).
//
static void _LoadLPB(void) {
    if (forceReload || (lpb[1] & 1)) lpbAddress = lptBase;
    else lpbAddress += 16;
    forceReload = false;
    for (int i = 0;i < 16;i++) lpb[i] = vram[(uint16_t)(lpbAddress + i)];
    linesLeft = 256 - lpb[0];                                                       // (0 : 256 lines)
    ld1 = lpb[4] | (lpb[5] << 8);
    ld2 = lpb[6] | (lpb[7] << 8);
    needLoad = false;
}

/**
 * @brief      Make the active part of the line, between the margins, moving the data
 *             pointers on.
 */
static void _Active(void) {
    int mode = (lpb[1] >> 1) & 7,colourMode = (lpb[1] >> 5) & 3;
    int left = lpb[2] & 0x3F,right = lpb[3] & 0x3F;
    if (right > SLOTS) right = SLOTS;
    bool msbAlt = (lpb[2] & 0x80) != 0,lsbAlt = (lpb[2] & 0x40) != 0;
    bool altInd1 = (lpb[3] & 0x40) != 0,altInd0 = (lpb[3] & 0x80) != 0;
    for (int slot = left;slot < right;slot++) {
        int x = (slot - FIRST_SLOT) * 16;
        bool shown = (slot >= FIRST_SLOT && slot < FIRST_SLOT + VISIBLE_SLOTS);
        switch (mode) {
            case MODE_PIXEL:                                                        // Two bytes, each 8 pixels
                for (int n = 0;n < 2;n++) {
                    uint8_t b = vram[ld1++];
                    int offset = 0;
                    if (colourMode == 0) {
                        if (msbAlt && (b & 0x80)) { offset |= 2;b &= 0x7F; }
                        if (lsbAlt && (b & 0x01)) { offset |= 4;b &= 0xFE; }
                    }
                    if (shown) _Byte(x + n * 8,b,colourMode,1,offset);
                }
                break;
            case MODE_LPIXEL: {                                                     // One byte, 16 pixels
                uint8_t b = vram[ld1++];
                int offset = 0;
                if (colourMode == 0) {
                    if (msbAlt && (b & 0x80)) { offset |= 2;b &= 0x7F; }
                    if (lsbAlt && (b & 0x01)) { offset |= 4;b &= 0xFE; }
                }
                if (shown) _Byte(x,b,colourMode,2,offset);
                break;
            }
            case MODE_ATTRIBUTE: {                                                  // LD1 attributes, LD2 pixels
                uint8_t attribute = vram[ld1++],b = vram[ld2++];
                if (shown) {
                    uint8_t ink = palette[attribute & 0x0F],paper = palette[attribute >> 4];
                    for (int i = 0;i < 8;i++) _Pixels(x + i * 2,2,(b & (0x80 >> i)) ? ink : paper);
                }
                break;
            }
            case MODE_CH256:                                                        // A character code from LD1,
            case MODE_CH128:                                                        // its font byte from LD2's
            case MODE_CH64: {                                                       // line of the font.
                uint8_t ch = vram[ld1++];
                uint16_t address;
                if (mode == MODE_CH256) address = (ld2 << 8) | ch;
                else if (mode == MODE_CH128) address = (ld2 << 7) | (ch & 0x7F);
                else address = (ld2 << 6) | (ch & 0x3F);
                int offset = 0;
                if (altInd1 && (ch & 0x80)) offset |= 2;
                if (altInd0 && (ch & 0x40)) offset |= 4;
                if (shown) _Byte(x,vram[address],colourMode,2,offset);
                break;
            }
            default:                                                                // (Unused : nothing.)
                break;
        }
    }
}

/**
 * @brief      Copy the line to the display, if it is shown and has changed.
 *
 * @param[in]  row   The display line (0 to VISIBLE_LINES-1)
 */
static void _Output(int row) {
    uint32_t hash = 2166136261u;                                                    // (FNV-1a)
    for (int i = 0;i < LINE_PIXELS;i++) hash = (hash ^ line[i]) * 16777619u;
    if (lineValid[row] && lineHash[row] == hash) return;
    lineValid[row] = true;lineHash[row] = hash;
    uint8_t *out = DSPRowBuffer();
    uint8_t *p = out + OUT_X * DSP_BYTES_PER_PIXEL;
    for (int i = 0;i < OUT_WIDTH;i++) {
        const uint8_t *c = colourBytes[line[xMap[i]]];
        *p++ = c[0];*p++ = c[1];*p++ = c[2];
    }
    int y = OUT_Y + row * 5 / 2,rows = OUT_Y + (row + 1) * 5 / 2 - y;
    DSPRowOutput(out,OUT_X * DSP_BYTES_PER_PIXEL,OUT_WIDTH * DSP_BYTES_PER_PIXEL,y,rows);
}

/**
 * @brief      Make one scanline.
 *
 * @return     true if a frame has ended : the vertical sync has started.
 */
bool NickScanline(void) {
    if (needLoad) _LoadLPB();
    int mode = (lpb[1] >> 1) & 7;
    for (int i = 0;i < 8;i++) palette[i] = lpb[8 + i];
    for (int i = 8;i < 16;i++) palette[i] = ((fixBias & 0x1F) << 3) | (i & 7);
    //
    //      The vertical sync : in vsync mode it starts at the left margin, and stops at the
    //      right (which may be in a later line). A margin of 57 or more is never reached.
    //
    bool frameEnd = false;
    if (mode == MODE_VSYNC) {
        bool was = syncOn;
        if ((lpb[2] & 0x3F) < SLOTS) syncOn = true;
        if (syncOn && !was && frameLine >= MIN_FRAME_LINES) { frameEnd = true;frameLine = 0; }
        if ((lpb[3] & 0x3F) < SLOTS && (lpb[3] & 0x3F) >= (lpb[2] & 0x3F)) syncOn = false;
        else if ((lpb[3] & 0x3F) < SLOTS && was) syncOn = false;
    } else {
        syncOn = false;
    }
    if (!frameEnd && ++frameLine >= FREE_RUN_LINES) { frameEnd = true;frameLine = 0; }

    int row = frameLine - TOP_LINE;
    bool draw = !skipDrawing && row >= 0 && row < VISIBLE_LINES;
    uint16_t ld1Start = ld1;
    if (mode == MODE_VSYNC) {
        if (draw) { memset(line,0,sizeof(line));_Output(row); }
    } else {
        if (draw) memset(line,borderColour,sizeof(line));
        if (draw) _Active();
        else {                                                                      // Only the pointers.
            int left = lpb[2] & 0x3F,right = lpb[3] & 0x3F;
            if (right > SLOTS) right = SLOTS;
            int n = right > left ? right - left : 0;
            if (mode == MODE_PIXEL) ld1 += 2 * n;
            else if (mode == MODE_ATTRIBUTE) { ld1 += n;ld2 += n; }
            else if (mode != MODE_UNUSED) ld1 += n;
        }
        if (draw) _Output(row);
    }
    //
    //      The pointers for the next line : character modes go to the next line of the
    //      font, and read the same characters ; the others carry on (VRES), or read the
    //      same data again (but attribute mode's pixels always carry on).
    //
    bool vres = (lpb[1] & 0x10) != 0;
    if (mode == MODE_CH256 || mode == MODE_CH128 || mode == MODE_CH64) {
        ld1 = ld1Start;ld2++;
    } else if (!vres) {
        ld1 = ld1Start;
    }
    if (--linesLeft <= 0) needLoad = true;
    return frameEnd;
}
