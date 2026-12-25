// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      enterprise_keyboard.c
//      Purpose :   The Enterprise's keyboard and joysticks, from the USB keyboard and pads.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The keyboard is 10 rows of 8 keys : $B5 selects a row (bits 0-3), and reading $B5
//      gives its keys, a 0 bit for a key that is down. PC keys are mapped by position.
//
//      The external joysticks are read through bit 0 of $B6, with the keyboard row : row 0
//      joystick 1's fire, 1-4 its up, down, left and right ; rows 5-9 joystick 2 the same.
//      0 is pressed.
//
//      The cursor keys are the Enterprise's cursor keys (its built in joystick), and joystick
//      1 too. The first USB gamepad is joystick 1 and the cursor keys, its buttons fire
//      (and the space bar, the built in joystick's fire) ; the second is joystick 2.
//

#include "enterprise_local.h"
#include "keyboard_module.h"
#include "hid_module.h"
#include "usb_keycodes.h"

#define K(row,bit)  (((row) << 3) | (bit) | 0x80)                                   // A key : 0x80 marks it as one

//
//      USB key -> Enterprise key (row, bit). By position : the PC's [ ] are @ and [, its '
//      is :, its # (or \ beside Enter) is ], = is ^, and \ beside Z is \.
//
static const struct { uint8_t usb,key; } keyMap[] = {
    { KEY_N,K(0,0) },{ KEY_102ND,K(0,1) },{ KEY_B,K(0,2) },{ KEY_C,K(0,3) },
    { KEY_V,K(0,4) },{ KEY_X,K(0,5) },{ KEY_Z,K(0,6) },{ KEY_LEFTSHIFT,K(0,7) },
    { KEY_H,K(1,0) },{ KEY_CAPSLOCK,K(1,1) },{ KEY_G,K(1,2) },{ KEY_D,K(1,3) },
    { KEY_F,K(1,4) },{ KEY_S,K(1,5) },{ KEY_A,K(1,6) },{ KEY_LEFTCTRL,K(1,7) },{ KEY_RIGHTCTRL,K(1,7) },
    { KEY_U,K(2,0) },{ KEY_Q,K(2,1) },{ KEY_Y,K(2,2) },{ KEY_R,K(2,3) },
    { KEY_T,K(2,4) },{ KEY_E,K(2,5) },{ KEY_W,K(2,6) },{ KEY_TAB,K(2,7) },
    { KEY_7,K(3,0) },{ KEY_1,K(3,1) },{ KEY_6,K(3,2) },{ KEY_4,K(3,3) },
    { KEY_5,K(3,4) },{ KEY_3,K(3,5) },{ KEY_2,K(3,6) },{ KEY_ESC,K(3,7) },
    { KEY_F4,K(4,0) },{ KEY_F8,K(4,1) },{ KEY_F3,K(4,2) },{ KEY_F6,K(4,3) },
    { KEY_F5,K(4,4) },{ KEY_F7,K(4,5) },{ KEY_F2,K(4,6) },{ KEY_F1,K(4,7) },
    { KEY_8,K(5,0) },{ KEY_9,K(5,2) },{ KEY_MINUS,K(5,3) },{ KEY_0,K(5,4) },
    { KEY_EQUAL,K(5,5) },{ KEY_BACKSPACE,K(5,6) },
    { KEY_J,K(6,0) },{ KEY_K,K(6,2) },{ KEY_SEMICOLON,K(6,3) },{ KEY_L,K(6,4) },
    { KEY_APOSTROPHE,K(6,5) },{ KEY_HASHTILDE,K(6,6) },{ KEY_BACKSLASH,K(6,6) },
    { KEY_END,K(7,0) },{ KEY_DOWN,K(7,1) },{ KEY_RIGHT,K(7,2) },{ KEY_UP,K(7,3) },
    { KEY_HOME,K(7,4) },{ KEY_PAUSE,K(7,4) },{ KEY_LEFT,K(7,5) },{ KEY_ENTER,K(7,6) },{ KEY_KPENTER,K(7,6) },
    { KEY_LEFTALT,K(7,7) },{ KEY_RIGHTALT,K(7,7) },
    { KEY_M,K(8,0) },{ KEY_DELETE,K(8,1) },{ KEY_COMMA,K(8,2) },{ KEY_SLASH,K(8,3) },
    { KEY_DOT,K(8,4) },{ KEY_RIGHTSHIFT,K(8,5) },{ KEY_SPACE,K(8,6) },{ KEY_INSERT,K(8,7) },
    { KEY_I,K(9,0) },{ KEY_O,K(9,2) },{ KEY_LEFTBRACE,K(9,3) },{ KEY_P,K(9,4) },{ KEY_RIGHTBRACE,K(9,5) },
};

#define EPKEY_SHIFT     K(0,7)
#define EPKEY_SPACE     K(8,6)
#define EPKEY_ENTER     K(7,6)
#define EPKEY_UP        K(7,3)
#define EPKEY_DOWN      K(7,1)
#define EPKEY_LEFT      K(7,5)
#define EPKEY_RIGHT     K(7,2)

static uint8_t rows[10];                                                            // The keys, 0 down
static uint8_t joystick[2];                                                         // Fire 0x10, up 8, down 4, left 2, right 1
static uint8_t usbToKey[256];

//
//      Typing : characters waiting, and the one being typed.
//
#define TYPE_DOWN_FRAMES    (3)
#define TYPE_UP_FRAMES      (3)
static char typing[256];
static int typeHead = 0,typeTail = 0;
static uint8_t typeKey = 0;                                                         // Being held, 0 none
static bool typeShift;
static int typeFrames = 0;

void EPKeyboardInitialise(void) {
    memset(usbToKey,0,sizeof(usbToKey));
    for (unsigned i = 0;i < sizeof(keyMap)/sizeof(keyMap[0]);i++) usbToKey[keyMap[i].usb] = keyMap[i].key;
    memset(rows,0xFF,sizeof(rows));
}

static inline void _Press(uint8_t key) {
    if (key & 0x80) rows[(key >> 3) & 15] &= ~(1 << (key & 7));
}

// *******************************************************************************************
//
//                                          Typing
//
// *******************************************************************************************

/**
 * @brief      The key (and SHIFT) a character is typed with, US / UK as the Enterprise's.
 *
 * @return     The key, 0 if none.
 */
static uint8_t _KeyFor(char c,bool *shift) {
    *shift = false;
    if (c >= 'a' && c <= 'z') return usbToKey[KEY_A + c - 'a'];
    if (c >= 'A' && c <= 'Z') { *shift = true;return usbToKey[KEY_A + c - 'A']; }
    if (c >= '1' && c <= '9') return usbToKey[KEY_1 + c - '1'];
    switch (c) {
        case '0': return usbToKey[KEY_0];
        case ' ': return EPKEY_SPACE;
        case '\n': case '\r': return EPKEY_ENTER;
        case '.': return K(8,4);
        case ',': return K(8,2);
        case '/': return K(8,3);
        case ';': return K(6,3);
        case ':': return K(6,5);
        case '-': return K(5,3);
        case '"': *shift = true;return usbToKey[KEY_2];
        case '!': *shift = true;return usbToKey[KEY_1];
        case '$': *shift = true;return usbToKey[KEY_4];
        case '(': *shift = true;return usbToKey[KEY_8];
        case ')': *shift = true;return usbToKey[KEY_9];
        case '=': *shift = true;return K(5,3);
        case '+': *shift = true;return K(6,3);
        case '*': *shift = true;return K(6,5);
    }
    return 0;
}

/**
 * @brief      Type text, as on the keyboard : \n is ENTER.
 */
void EPTypeText(const char *text) {
    while (*text != '\0') {
        int next = (typeTail + 1) % sizeof(typing);
        if (next == typeHead) break;
        typing[typeTail] = *text++;
        typeTail = next;
    }
}

int EPTypingLeft(void) {
    return (typeTail - typeHead + (int)sizeof(typing)) % (int)sizeof(typing);
}

bool EPIsTyping(void) {
    return typeHead != typeTail || typeKey != 0;
}

/**
 * @brief      The next step of typing, once a frame : a key is held down, then let go.
 */
static void _Typing(void) {
    if (typeKey != 0) {                                                             // Holding a key, then a gap.
        typeFrames++;
        if (typeFrames < TYPE_DOWN_FRAMES) {
            _Press(typeKey);
            if (typeShift) _Press(EPKEY_SHIFT);
        }
        if (typeFrames >= TYPE_DOWN_FRAMES + TYPE_UP_FRAMES) typeKey = 0;
        return;
    }
    while (typeHead != typeTail && typeKey == 0) {
        char c = typing[typeHead];
        typeHead = (typeHead + 1) % sizeof(typing);
        typeKey = _KeyFor(c,&typeShift);
    }
    if (typeKey != 0) {
        typeFrames = 0;
        _Press(typeKey);
        if (typeShift) _Press(EPKEY_SHIFT);
    }
}

// *******************************************************************************************
//
//                                      Each frame
//
// *******************************************************************************************

static void _CursorJoystick(void) {
    if (KBDIsUSBKeyDown(KEY_UP)) joystick[0] |= 8;                                  // The cursor keys are joystick 1 too
    if (KBDIsUSBKeyDown(KEY_DOWN)) joystick[0] |= 4;
    if (KBDIsUSBKeyDown(KEY_LEFT)) joystick[0] |= 2;
    if (KBDIsUSBKeyDown(KEY_RIGHT)) joystick[0] |= 1;
    if (KBDIsUSBKeyDown(KEY_RIGHTALT)) joystick[0] |= 0x10;                         // (Alt Gr : fire)
}

static bool waitForUp = false;
void EPKeyboardWait(void) { waitForUp = true; }

static uint8_t held[2];                                                             // Held by control.py : up 1, down 2, left 4,
static int heldFrames[2];                                                           // right 8, fire $10. Frames left, 0 until changed

void EPJoystickHold(int player,uint8_t buttons,int frames) {
    if (player < 0 || player > 1) return;
    held[player] = buttons;heldFrames[player] = frames;
}

/**
 * @brief      Read the keyboard and pads into the matrix and joysticks. Once a frame. The key that
 *             closed the menu isn't seen until it has gone up.
 */
void EPKeyboardUpdate(void) {
    memset(rows,0xFF,sizeof(rows));
    joystick[0] = joystick[1] = 0;
    bool anyDown = false;
    for (int i = 0;i < 256;i++) {
        if (!KBDIsUSBKeyDown(i)) continue;
        anyDown = true;
        if (usbToKey[i] != 0 && !waitForUp) _Press(usbToKey[i]);
    }
    if (!anyDown) waitForUp = false;
    if (!waitForUp) _CursorJoystick();
    for (int p = 0;p < 2;p++) {                                                     // control.py's
        if (held[p] & 1) joystick[p] |= 8;
        if (held[p] & 2) joystick[p] |= 4;
        if (held[p] & 4) joystick[p] |= 2;
        if (held[p] & 8) joystick[p] |= 1;
        joystick[p] |= held[p] & 0x10;
        if (heldFrames[p] > 0 && --heldFrames[p] == 0) held[p] = 0;
    }
    for (int p = 0;p < 2;p++) {                                                     // USB gamepads
        HIDGAMEPAD *pad = HIDReadGamepad(p);
        if (pad == NULL || !pad->connected) continue;
        uint8_t j = 0;
        if (pad->dy < 0) j |= 8;
        if (pad->dy > 0) j |= 4;
        if (pad->dx < 0) j |= 2;
        if (pad->dx > 0) j |= 1;
        if (pad->a || pad->b || pad->x || pad->y) j |= 0x10;
        joystick[p] |= j;
        if (p == 0) {                                                               // The built in joystick too
            if (j & 8) _Press(EPKEY_UP);
            if (j & 4) _Press(EPKEY_DOWN);
            if (j & 2) _Press(EPKEY_LEFT);
            if (j & 1) _Press(EPKEY_RIGHT);
            if (j & 0x10) _Press(EPKEY_SPACE);
        }
    }
    _Typing();
}

uint8_t EPKeyboardRow(int row) {
    return rows[row];
}

/**
 * @brief      $B6's joystick bits for a keyboard row : bit 0 (0 pressed), the others 1.
 */
uint8_t EPJoystickBits(int row) {
    uint8_t j = (row < 5) ? joystick[0] : joystick[1];
    static const uint8_t bit[5] = { 0x10,8,4,2,1 };                                 // Fire, up, down, left, right
    if (row >= 10) return 0x07;
    return (j & bit[row % 5]) ? 0x06 : 0x07;
}
