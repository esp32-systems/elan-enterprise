// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      enterprise_tape.c
//      Purpose :   The cassette : tape images, played when the motor is on.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Three kinds of file :
//
//      .tap    ep128emu's tape files : a 4096 byte header of big endian 32 bit words,
//              $0275CD72 $1C445126, the bits a sample (1, 2, 4 or 8), the samples a second,
//              then (after cue points) $FFFFFFFF to the end. Then the samples, packed into
//              bytes, the first in the highest bits.
//      .tap    "ENTERPRISE 128K TAPE FILE" : the bytes, and not the sound. A 512 byte header has
//              where up to 32 blocks start (little endian, from the header's end) and that name
//              at 128. A block is all that is between two leaders, the checksums included.
//              Each is made into sound here, as EXOS's fast save would have.
//      .wav    PCM, 8 or 16 bit, mono or stereo (the left channel).
//
//      Either is made into one bit a sample, high or low, when loaded. The tape plays
//      when either of the remote control outputs ($B5 bits 6 and 7, which EXOS uses for
//      the motor) is on, as if PLAY were pressed. The level is read through $B6 bits 6
//      and 7. While the motor runs the machine runs flat out, so loading is quick.
//

#include "enterprise_local.h"

static uint8_t *bits = NULL;                                                        // A bit a sample, the first in bit 7
static uint32_t sampleCount,sampleRate;
static uint64_t position;                                                           // In samples, * 1000000
static char tapeName[FS_NAME_SIZE];
static bool motor = false;

static uint32_t _BE32(const uint8_t *p) { return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static uint32_t _LE32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24); }
static uint16_t _LE16(const uint8_t *p) { return p[0] | (p[1] << 8); }

static bool _Allocate(uint32_t count) {
    bits = calloc((count + 7) / 8,1);
    sampleCount = count;
    return bits != NULL;
}

static inline void _SetBit(uint32_t n) { bits[n >> 3] |= 0x80 >> (n & 7); }

/**
 * @brief      An ep128emu tape file.
 */
static bool _FromTap(const uint8_t *data,uint32_t size) {
    if (size < 4096 || _BE32(data) != 0x0275CD72 || _BE32(data + 4) != 0x1C445126) return false;
    uint32_t perSample = _BE32(data + 8),rate = _BE32(data + 12);
    if (perSample != 1 && perSample != 2 && perSample != 4 && perSample != 8) return false;
    if (rate < 10000 || rate > 120000) return false;
    uint32_t count = (size - 4096) * 8 / perSample;
    if (!_Allocate(count)) return false;
    sampleRate = rate;
    uint32_t half = 1 << (perSample - 1);                                           // High : at least half way
    const uint8_t *p = data + 4096;
    for (uint32_t i = 0;i < count;i++) {
        uint32_t bitPos = i * perSample;
        uint8_t byte = p[bitPos >> 3];
        uint32_t v = (byte >> (8 - perSample - (bitPos & 7))) & ((1 << perSample) - 1);
        if (v >= half) _SetBit(i);
    }
    return true;
}

//
//      How a block sounds, in samples for each half of a wave. The byte's lowest bit is first.
//
#define BLOCK_RATE      (24000)                                                     // Samples a second
#define HALF_LEADER     (5)
#define HALF_SYNC       (8)                                                         // One wave of it ends the leader
#define HALF_0          (6)
#define HALF_1          (4)
#define LEADER_WAVES    (BLOCK_RATE * 5 / (HALF_LEADER * 2))                        // 5 seconds
#define BLOCKS          (32)
#define BLOCKS_HEADER   (512)

static uint32_t _Wave(uint32_t at,int half,bool isWritten) {                        // High, then low. Returns the end.
    if (isWritten) for (int i = 0;i < half;i++) _SetBit(at + i);
    return at + half * 2;
}

/**
 * @brief      Make the sound of a file of blocks, or find how long it would be.
 *
 * @return     Its samples
 */
static uint32_t _Blocks(const uint8_t *data,uint32_t size,bool isWritten) {
    uint32_t at = 0;
    for (int b = 0;b < BLOCKS;b++) {
        const uint32_t start = BLOCKS_HEADER + _LE32(data + b * 4);
        uint32_t end = (b < BLOCKS - 1) ? _LE32(data + b * 4 + 4) : 0;
        end = (end == 0 || end > size - BLOCKS_HEADER) ? size : end + BLOCKS_HEADER;
        if (start >= end || (b > 0 && start == BLOCKS_HEADER)) break;
        for (int i = 0;i < LEADER_WAVES;i++) at = _Wave(at,HALF_LEADER,isWritten);
        at = _Wave(at,HALF_SYNC,isWritten);
        for (uint32_t p = start;p < end;p++)
            for (int i = 0;i < 8;i++) at = _Wave(at,(data[p] >> i) & 1 ? HALF_1 : HALF_0,isWritten);
        for (int i = 0;i < 100;i++) at = _Wave(at,HALF_LEADER,isWritten);          // So that the last bit has an end
    }
    return at;
}

static bool _FromBlocks(const uint8_t *data,uint32_t size) {
    if (size <= BLOCKS_HEADER || memcmp(data + 128,"ENTERPRISE 128K TAPE FILE",25) != 0) return false;
    if (!_Allocate(_Blocks(data,size,false))) return false;
    sampleRate = BLOCK_RATE;
    _Blocks(data,size,true);
    return true;
}

/**
 * @brief      A WAV file : high or low around the middle, with a little hysteresis.
 */
static bool _FromWav(const uint8_t *data,uint32_t size) {
    if (size < 44 || memcmp(data,"RIFF",4) != 0 || memcmp(data + 8,"WAVE",4) != 0) return false;
    uint32_t pos = 12,channels = 0,rate = 0,perSample = 0;
    const uint8_t *samples = NULL;
    uint32_t length = 0;
    while (pos + 8 <= size) {
        uint32_t chunk = _LE32(data + pos + 4);
        if (memcmp(data + pos,"fmt ",4) == 0 && pos + 24 <= size) {
            if (_LE16(data + pos + 8) != 1) return false;                           // PCM only
            channels = _LE16(data + pos + 10);rate = _LE32(data + pos + 12);perSample = _LE16(data + pos + 22);
        }
        if (memcmp(data + pos,"data",4) == 0) {
            samples = data + pos + 8;
            length = (chunk > size - pos - 8) ? size - pos - 8 : chunk;
        }
        pos += 8 + chunk + (chunk & 1);
    }
    if (samples == NULL || channels == 0 || (perSample != 8 && perSample != 16) || rate == 0) return false;
    uint32_t step = channels * perSample / 8;
    if (!_Allocate(length / step)) return false;
    sampleRate = rate;
    bool high = false;
    for (uint32_t i = 0;i < sampleCount;i++) {
        int v = (perSample == 8) ? (samples[i * step] - 128) * 256 : (int16_t)_LE16(samples + i * step);
        if (v > 1024) high = true;
        if (v < -1024) high = false;
        if (high) _SetBit(i);
    }
    return true;
}

/**
 * @brief      Put a tape in (rewound), or take it out (NULL).
 *
 * @return     true if it is in.
 */
bool EPInsertTape(const char *name) {
    if (bits != NULL) free(bits);
    bits = NULL;sampleCount = 0;tapeName[0] = '\0';position = 0;
    if (name == NULL) return true;
    uint32_t size;
    uint8_t *data = EPLoadFile(name,&size);
    if (data == NULL) { LOG("Can't load %s",name);return false; }
    bool ok = _FromTap(data,size) || _FromBlocks(data,size) || _FromWav(data,size);
    free(data);
    if (!ok) { LOG("%s is not a tape file",name);if (bits) free(bits);bits = NULL;return false; }
    strncpy(tapeName,name,FS_NAME_SIZE - 1);tapeName[FS_NAME_SIZE - 1] = '\0';
    LOG("Tape : %s (%u seconds)",name,(unsigned)(sampleCount / sampleRate));
    return true;
}

const char *EPGetTape(void) {
    return bits != NULL ? tapeName : NULL;
}

void EPRewindTape(void) {
    position = 0;
}

//
//      Games on tape open their other files without saying where, which is EXOS's default device. EXOS
//      starts with TAPE, but EXDOS makes it DISK, each time that a program starts too. So while a tape is in,
//      and no disk in A:, it is kept at TAPE, as on an Enterprise that has only a tape recorder.
//
#define SYSTEM_SEGMENT  (0xFF)                                                      // EXOS's variables
#define DEFAULT_DEVICE  (0x3F19)                                                    // The name's length, and the name

static void _UseTape(void) {
    uint8_t *name = EPSegment(SYSTEM_SEGMENT) + DEFAULT_DEVICE;
    if (EPGetDisk(0) == NULL && memcmp(name,"\004DISK",5) == 0) memcpy(name,"\004TAPE",5);
}

/**
 * @brief      Play the tape for a time, if the motor is on.
 */
void EPTapeRun(int microseconds,bool motorOn) {
    if (bits != NULL) _UseTape();
    motor = motorOn && bits != NULL;
    if (motor) position += (uint64_t)microseconds * sampleRate;
}

bool EPTapeMotorOn(void) {
    return motor && position / 1000000 < sampleCount;
}

/**
 * @param[in]  microseconds  How long since EPTapeRun() : it is called once a line, and half a wave is only 2 or 3 of them.
 *
 * @return     The level on the tape now (low with no tape, or past its end).
 */
bool EPTapeInput(int microseconds) {
    if (bits == NULL) return false;
    uint64_t n = (position + (motor ? (uint64_t)microseconds * sampleRate : 0)) / 1000000;
    if (n >= sampleCount) return false;
    return (bits[n >> 3] & (0x80 >> (n & 7))) != 0;
}
