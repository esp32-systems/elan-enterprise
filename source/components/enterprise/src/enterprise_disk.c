// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      enterprise_disk.c
//      Purpose :   The EXDOS card : a WD1770 floppy controller and up to four drives.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Ports $10-$13 (and $14-$17) are the WD1770's command/status, track, sector and data
//      registers ; $18-$1F the card's own register. Written : bits 0-3 select drive A-D,
//      bit 4 the side, bit 6 clears the disk change flag. Read : bit 0 set if the drive is
//      not ready, bit 1 the WD1770's interrupt request, bit 6 clear if the disk has been
//      changed, bit 7 its data request.
//
//      The disks are images : every sector of every track (and side), 512 bytes each, in
//      order. The geometry is from the boot sector's (MS-DOS) parameters, or the size.
//      The controller is only emulated as far as the software sees it : a command is done
//      at once, with the data a byte at a time through the data register, and no timing.
//      Sectors written are written to the image file at once.
//

#include "storage_module.h"
#include "enterprise_local.h"

#define DRIVES          (4)
#define SECTOR_SIZE     (512)

typedef struct {
    uint8_t     *image;                                                             // NULL : no disk
    uint32_t    size;
    char        name[FS_NAME_SIZE];
    bool        fromFile;                                                           // Write sectors back to the file
    int         tracks,sides,sectors;
    int         head;                                                               // The track the head is on
    bool        changed;                                                            // Disk change flag
} DRIVE;

static DRIVE drives[DRIVES];
static int selected = -1;                                                           // The drive, -1 none
static int side;

static uint8_t status,trackReg,sectorReg,dataReg,command;
static bool intrq,drq;
static bool stepIn = true;
static uint64_t motorOffAt;                                                         // (T-states)

enum { XFER_NONE,XFER_READ,XFER_WRITE,XFER_ADDRESS,XFER_FORMAT };
static int transfer = XFER_NONE;
static uint8_t *transferData;                                                       // Where the bytes go / come from
static int transferPos,transferSize;
static uint32_t transferOffset;                                                     // In the image (writing)
static bool multiple;
static uint8_t addressBytes[6];

static uint8_t formatId[4];                                                         // Write track's state
static int formatState,formatMarks,formatCount;
static uint32_t formatTarget;

// *******************************************************************************************
//
//                                      Disk images
//
// *******************************************************************************************

/**
 * @brief      Work out an image's tracks, sides and sectors : from the boot sector if it
 *             has sensible MS-DOS parameters, or from its size.
 */
static void _Geometry(DRIVE *d) {
    uint8_t *b = d->image;
    int bps = b[11] | (b[12] << 8),spt = b[24] | (b[25] << 8),heads = b[26] | (b[27] << 8);
    int total = b[19] | (b[20] << 8);
    if (d->size >= 512 && bps == 512 && spt >= 8 && spt <= 21 && heads >= 1 && heads <= 2 && total > 0) {
        d->sectors = spt;d->sides = heads;
        d->tracks = total / (spt * heads);
    } else {
        d->sectors = 9;d->sides = 2;
        if (d->size == 368640) { d->sectors = 9;d->sides = 2; }
        if (d->size == 819200) d->sectors = 10;
        if (d->size == 1474560) d->sectors = 18;
        if (d->size == 163840) { d->sectors = 8;d->sides = 1; }
        if (d->size == 184320) { d->sectors = 9;d->sides = 1; }
        d->tracks = d->size / (d->sectors * d->sides * SECTOR_SIZE);
    }
    if (d->tracks < 1) d->tracks = 1;
    if (d->tracks > 84) d->tracks = 84;
}

/**
 * @brief      Put a disk image in a drive (or take it out, with image NULL).
 *
 * @param[in]  drive     0-3 : A: to D:
 * @param[in]  name      Its name (written back to, if fromFile)
 * @param      image     The image (malloc'd ; the drive keeps it)
 * @param[in]  size      Its size
 * @param[in]  fromFile  Write sectors back to the file
 *
 * @return     true if it is in the drive.
 */
bool EPDiskInsertImage(int drive,const char *name,uint8_t *image,uint32_t size,bool fromFile) {
    if (drive < 0 || drive >= DRIVES) return false;
    DRIVE *d = &drives[drive];
    if (d->image != NULL) free(d->image);
    d->image = NULL;d->name[0] = '\0';
    d->changed = true;
    if (image == NULL) return true;
    if (size < SECTOR_SIZE * 8) { free(image);return false; }
    d->image = image;d->size = size;d->fromFile = fromFile;
    strncpy(d->name,name,FS_NAME_SIZE - 1);d->name[FS_NAME_SIZE - 1] = '\0';
    _Geometry(d);
    LOG("Drive %c: %s (%d tracks, %d sides, %d sectors)",'A' + drive,name,d->tracks,d->sides,d->sectors);
    return true;
}

const char *EPGetDisk(int drive) {
    if (drive < 0 || drive >= DRIVES || drives[drive].image == NULL) return NULL;
    return drives[drive].name;
}

void EPDiskInitialise(void) {
    memset(drives,0,sizeof(drives));
    EPDiskReset();
}

void EPDiskReset(void) {
    selected = -1;side = 0;
    status = 0;trackReg = 0;sectorReg = 1;dataReg = 0;command = 0;
    intrq = drq = false;transfer = XFER_NONE;
}

// *******************************************************************************************
//
//                                      The controller
//
// *******************************************************************************************

static DRIVE *_Drive(void) {
    return (selected >= 0 && drives[selected].image != NULL) ? &drives[selected] : NULL;
}

static void _MotorOn(void) {
    STGLoading();
    motorOffAt = z80.totalCycles + 4000000 * 2;                                     // (About 2 seconds.)
}

static bool _MotorIsOn(void) {
    return z80.totalCycles < motorOffAt;
}

//
//      A command has finished : not busy, no data, and an interrupt.
//
static void _Finish(uint8_t flags) {
    status = (status & ~0x03) | flags;
    drq = false;
    transfer = XFER_NONE;
    intrq = true;
}

//
//      Where a sector is in the image : -1 if it isn't there.
//
static int32_t _SectorOffset(DRIVE *d,int sector) {
    if (d == NULL || d->head >= d->tracks || side >= d->sides) return -1;
    if (trackReg != d->head) return -1;                                             // (The ID's track must match.)
    if (sector < 1 || sector > d->sectors) return -1;
    return ((d->head * d->sides + side) * d->sectors + sector - 1) * SECTOR_SIZE;
}

//
//      Start a sector's transfer (reading or writing) : false if there is no such sector.
//
static bool _StartSector(int mode) {
    DRIVE *d = _Drive();
    int32_t offset = _SectorOffset(d,sectorReg);
    if (offset < 0) return false;
    transfer = mode;
    transferData = d->image + offset;transferOffset = offset;
    transferPos = 0;transferSize = SECTOR_SIZE;
    drq = true;
    status |= 0x02;
    return true;
}

//
//      Type I : restore, seek, step. The head moves at once.
//
static void _TypeI(uint8_t n) {
    DRIVE *d = _Drive();
    status = 0xA1;                                                                  // Motor on, spun up, busy
    if ((n & 0xF0) == 0x00) {                                                       // RESTORE
        trackReg = 0;
        if (d != NULL) d->head = 0;
    } else if ((n & 0xF0) == 0x10) {                                                // SEEK, to the data register
        int move = dataReg - trackReg;
        trackReg = dataReg;
        if (d != NULL) { d->head += move;if (d->head < 0) d->head = 0;if (d->head > 83) d->head = 83; }
    } else {                                                                        // STEP, STEP IN, STEP OUT
        if ((n & 0xE0) == 0x40) stepIn = true;
        if ((n & 0xE0) == 0x60) stepIn = false;
        int move = stepIn ? 1 : -1;
        if (n & 0x10) trackReg += move;
        if (d != NULL) { d->head += move;if (d->head < 0) d->head = 0;if (d->head > 83) d->head = 83; }
    }
    if (d != NULL && d->head == 0) { status |= 0x04;trackReg = 0; }
    if ((n & 0x04) && (d == NULL || trackReg != d->head || d->head >= d->tracks)) status |= 0x10;   // Verify
    _Finish(0);
}

//
//      Type II : read and write sectors.
//
static void _TypeII(uint8_t n) {
    status = 0x81;
    multiple = (n & 0x10) != 0;
    if ((n & 0x20) == 0) {                                                          // READ SECTOR
        if (!_StartSector(XFER_READ)) { status |= 0x10;_Finish(0); }
    } else {                                                                        // WRITE SECTOR
        if (!_StartSector(XFER_WRITE)) { status |= 0x10;_Finish(0); }
    }
}

//
//      Type III : read address, read track (not done), write track (formatting).
//
static void _TypeIII(uint8_t n) {
    DRIVE *d = _Drive();
    status = 0x81;
    if ((n & 0x20) == 0) {                                                          // READ ADDRESS
        if (d == NULL || d->head >= d->tracks || side >= d->sides) { status |= 0x10;_Finish(0);return; }
        addressBytes[0] = d->head;addressBytes[1] = side;addressBytes[2] = 1;
        addressBytes[3] = 2;addressBytes[4] = addressBytes[5] = 0;
        sectorReg = d->head;                                                        // (As the WD1770 does.)
        transfer = XFER_ADDRESS;transferData = addressBytes;transferPos = 0;transferSize = 6;
        drq = true;status |= 0x02;
    } else if ((n & 0x10) == 0) {                                                   // READ TRACK
        status |= 0x10;_Finish(0);
    } else {                                                                        // WRITE TRACK
        if (d == NULL) { status |= 0x10;_Finish(0);return; }
        transfer = XFER_FORMAT;transferPos = 0;transferSize = 6250;                 // A track's bytes
        formatState = formatMarks = formatCount = 0;
        drq = true;status |= 0x02;
    }
}

//
//      Write track : find the sectors' IDs ($F5 $F5 $F5 $FE C H R N) and data ($F5 $F5
//      $F5 $FB, then the bytes), and put the data in the image.
//
static void _FormatByte(uint8_t b) {
    DRIVE *d = _Drive();
    if (formatState == 1) {                                                         // An ID
        formatId[formatCount++] = b;
        if (formatCount == 4) formatState = 0;
        return;
    }
    if (formatState == 2) {                                                         // Data
        if (formatTarget != 0xFFFFFFFF && d != NULL && formatTarget < d->size) d->image[formatTarget] = b;
        if (formatTarget != 0xFFFFFFFF) formatTarget++;
        if (++formatCount == SECTOR_SIZE) formatState = 0;
        return;
    }
    if (b == 0xF5) { formatMarks++;return; }
    if (formatMarks >= 3 && b == 0xFE) { formatState = 1;formatCount = 0; }
    if (formatMarks >= 3 && b == 0xFB) {
        formatState = 2;formatCount = 0;formatTarget = 0xFFFFFFFF;
        if (d != NULL && formatId[0] == d->head && formatId[2] >= 1 && formatId[2] <= d->sectors && side < d->sides) {
            formatTarget = ((d->head * d->sides + side) * d->sectors + formatId[2] - 1) * SECTOR_SIZE;
        }
    }
    formatMarks = 0;
}

//
//      Write the track just formatted back to the file.
//
static void _FlushTrack(void) {
    DRIVE *d = _Drive();
    if (d == NULL || !d->fromFile || d->head >= d->tracks || side >= d->sides) return;
    uint32_t offset = (d->head * d->sides + side) * d->sectors * SECTOR_SIZE;
    EPWriteFile(d->name,offset,d->image + offset,d->sectors * SECTOR_SIZE);
}

static void _Command(uint8_t n) {
    if ((n & 0xF0) == 0xD0) {                                                       // FORCE INTERRUPT
        DRIVE *d = _Drive();
        if (transfer == XFER_FORMAT) _FlushTrack();
        transfer = XFER_NONE;drq = false;
        status = 0x20 | (d != NULL && d->head == 0 ? 0x04 : 0);
        if (n & 0x0C) intrq = true;
        command = n;
        return;
    }
    if (status & 0x01) return;                                                      // Busy : only force interrupt
    command = n;
    intrq = false;drq = false;
    _MotorOn();
    if ((n & 0x80) == 0) _TypeI(n);
    else if ((n & 0xC0) == 0x80) _TypeII(n);
    else _TypeIII(n);
}

//
//      A byte has been read from, or written to, the data register.
//
static void _TransferNext(void) {
    if (++transferPos < transferSize) return;
    DRIVE *d = _Drive();
    if (transfer == XFER_WRITE && d != NULL && d->fromFile) {
        EPWriteFile(d->name,transferOffset,transferData,SECTOR_SIZE);
    }
    if (transfer == XFER_FORMAT) { _FlushTrack();_Finish(0);return; }
    if ((transfer == XFER_READ || transfer == XFER_WRITE) && multiple) {            // The next sector
        int mode = transfer;
        sectorReg++;
        if (_StartSector(mode)) return;
        status |= 0x10;                                                             // (Past the last : not found.)
    }
    _Finish(0);
}

// *******************************************************************************************
//
//                                          Ports
//
// *******************************************************************************************

uint8_t EPDiskRead(uint8_t port) {
    if (port & 0x08) {                                                              // The card's register
        DRIVE *d = _Drive();
        uint8_t n = 0x3C;
        if (intrq) n |= 0x02;
        if (selected < 0 || !drives[selected].changed) n |= 0x40;
        if (drq) n |= 0x80;
        if (d == NULL) n |= 0x01;
        return n;
    }
    switch (port & 3) {
        case 0: {                                                                   // Status : clears the interrupt
            intrq = false;
            uint8_t n = status & 0x7F;
            if (_MotorIsOn() || (status & 1)) n |= 0x80;
            if (!(command & 0x80) || (command & 0xF0) == 0xD0) {                    // Type I : index pulses
                DRIVE *d = _Drive();
                n &= ~0x02;
                if (d != NULL && _MotorIsOn() && (z80.totalCycles % 800000) < 16000) n |= 0x02;
                if (d != NULL && d->head == 0) n |= 0x04;
            } else {
                n = (n & ~0x02) | (drq ? 0x02 : 0);
            }
            return n;
        }
        case 1: return trackReg;
        case 2: return sectorReg;
        default:                                                                    // Data
            if (drq && (transfer == XFER_READ || transfer == XFER_ADDRESS)) {
                dataReg = transferData[transferPos];
                _TransferNext();
            }
            return dataReg;
    }
}

void EPDiskWrite(uint8_t port,uint8_t data) {
    if (port & 0x08) {                                                              // The card's register
        int was = selected;
        selected = -1;
        for (int i = 0;i < DRIVES && selected < 0;i++) if (data & (1 << i)) selected = i;
        side = (data >> 4) & 1;
        if (selected >= 0 && (data & 0x40)) drives[selected].changed = false;
        if (was != selected && transfer != XFER_NONE) { status |= 0x04;_Finish(0); }   // Lost data
        return;
    }
    switch (port & 3) {
        case 0: _Command(data);break;
        case 1: if (!(status & 1)) trackReg = data;break;
        case 2: if (!(status & 1)) sectorReg = data;break;
        default:
            dataReg = data;
            if (drq && transfer == XFER_WRITE) { transferData[transferPos] = data;_TransferNext(); }
            else if (drq && transfer == XFER_FORMAT) { _FormatByte(data);_TransferNext(); }
            break;
    }
}
