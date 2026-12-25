// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      enterprise_media.c
//      Purpose :   Files : cartridges, disks, programs, and typing once it has started.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Media files are on the storage (the SD card ; the runtime's storage directory). In
//      the runtime, a name that is a file on the PC is that file instead, so the command
//      line can name anything.
//
//      A program (.com, or any EXOS file) is run by making a disk for it : a 720K MS-DOS
//      disk image, in memory, with the program and the files beside it whose names are
//      MS-DOS names (8.3), as multi part programs load their other parts. It goes in drive
//      A:, the machine is reset, and when it has started LOAD "A:NAME" is typed.
//

#include "enterprise_local.h"
#include "storage_module.h"
#include <ctype.h>
#ifdef RUNTIME
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
#endif

#define LOGO_FRAMES     (60)                                                        // After EXOS starts : a key, for the logo
#define STARTUP_FRAMES  (600)                                                       // then this long, to type

const uint8_t *epBasicROM = NULL;
static char cartridgeName[FS_NAME_SIZE];
static bool haveCartridge = false;
static char pendingText[128];
static int pendingFrames = -1;                                                      // Frames before typing it, -1 none
static bool pendingStarted = false;                                                 // EXOS has started, the logo key typed

// *******************************************************************************************
//
//                                          Files
//
// *******************************************************************************************

#ifdef RUNTIME
static bool _IsHostFile(const char *name) {
    struct stat st;
    return stat(name,&st) == 0 && S_ISREG(st.st_mode);
}
#endif

/**
 * @brief      Read a whole file.
 *
 * @param[in]  name  The file
 * @param      size  Its size
 *
 * @return     Its bytes (malloc'd), or NULL.
 */
uint8_t *EPLoadFile(const char *name,uint32_t *size) {
    uint8_t *data = NULL;
    uint32_t n = 0,room = 0;
    #ifdef RUNTIME
    if (_IsHostFile(name)) {
        FILE *f = fopen(name,"rb");
        if (f == NULL) return NULL;
        fseek(f,0,SEEK_END);n = ftell(f);fseek(f,0,SEEK_SET);
        data = malloc(n + 1);
        if (data != NULL && fread(data,1,n,f) != n) { free(data);data = NULL; }
        fclose(f);
        *size = n;
        return data;
    }
    #endif
    if (!STGIsAvailable()) return NULL;
    int32_t h = FSOpen((char *)name);
    if (h < 0) return NULL;
    while (true) {
        if (n == room) {
            room = (room == 0) ? 65536 : room * 2;
            uint8_t *more = realloc(data,room);
            if (more == NULL) { free(data);FSClose(h);return NULL; }
            data = more;
        }
        int32_t got = FSRead(h,data + n,room - n);
        if (got <= 0) break;
        n += got;
    }
    FSClose(h);
    *size = n;
    return data;
}

/**
 * @brief      Write part of a file (which is there already).
 *
 * @return     true if it was written.
 */
bool EPWriteFile(const char *name,uint32_t offset,const uint8_t *data,uint32_t size) {
    #ifdef RUNTIME
    if (_IsHostFile(name)) {
        FILE *f = fopen(name,"rb+");
        if (f == NULL) return false;
        bool ok = fseek(f,offset,SEEK_SET) == 0 && fwrite(data,1,size,f) == size;
        fclose(f);
        return ok;
    }
    #endif
    if (!STGIsAvailable()) return false;
    int32_t h = FSOpen((char *)name);
    if (h < 0) return false;
    bool ok = FSSeek(h,offset) >= 0 && FSWrite(h,(void *)data,size) == (int32_t)size;
    FSClose(h);
    return ok;
}

// *******************************************************************************************
//
//                                      Cartridges
//
// *******************************************************************************************

/**
 * @brief      The cartridge : a ROM file (16K to 64K) in segments 4-7.
 *
 * @param[in]  name  The file ; "" BASIC 2.1 ; NULL none.
 *
 * @return     true if it is in. It is used from the next reset.
 */
bool EPInsertCartridge(const char *name) {
    uint8_t *area = EPCartridgeArea();
    if (name == NULL) {
        memset(area,0xFF,0x10000);
        EPMapCartridge(0);
        haveCartridge = false;
        LOG("Cartridge : none");
        return true;
    }
    uint32_t size = EP_BASIC_SIZE;
    const uint8_t *data = epBasicROM;
    uint8_t *loaded = NULL;
    if (name[0] != '\0') {
        loaded = EPLoadFile(name,&size);
        if (loaded == NULL) { LOG("Can't load %s",name);return false; }
        if (size == 0 || size > 0x10000 + 1) { LOG("%s isn't a cartridge (16K to 64K)",name);free(loaded);return false; }
        data = loaded;
    }
    if (size > 0x10000) size = 0x10000;                                             // (Some ROM files have a byte extra.)
    memset(area,0xFF,0x10000);
    memcpy(area,data,size);
    if (loaded != NULL) free(loaded);
    EPMapCartridge((size + 0x3FFF) & ~0x3FFF);
    strncpy(cartridgeName,name[0] == '\0' ? "BASIC 2.1" : name,FS_NAME_SIZE - 1);
    cartridgeName[FS_NAME_SIZE - 1] = '\0';
    haveCartridge = true;
    LOG("Cartridge : %s",cartridgeName);
    return true;
}

const char *EPGetCartridge(void) {
    return haveCartridge ? cartridgeName : NULL;
}

// *******************************************************************************************
//
//                                          Disks
//
// *******************************************************************************************

/**
 * @brief      Put a disk image in a drive (NULL : take it out).
 */
bool EPInsertDisk(int drive,const char *name) {
    if (name == NULL) return EPDiskInsertImage(drive,NULL,NULL,0,false);
    uint32_t size;
    uint8_t *image = EPLoadFile(name,&size);
    if (image == NULL) { LOG("Can't load %s",name);return false; }
    return EPDiskInsertImage(drive,name,image,size,true);
}

// *******************************************************************************************
//
//                          Programs : a disk made for them, in memory
//
// *******************************************************************************************

#define DISK_SIZE       (737280)                                                    // 720K : 80 tracks, 2 sides, 9 sectors
#define ROOT_ENTRIES    (112)
#define FAT_SECTORS     (3)
#define DATA_SECTOR     (1 + 2 * FAT_SECTORS + ROOT_ENTRIES * 32 / 512)
#define CLUSTER_SIZE    (1024)
#define MAX_CLUSTERS    ((DISK_SIZE / 512 - DATA_SECTOR) / 2)

static uint8_t *disk;
static int nextCluster,nextEntry;

static void _SetFAT(int cluster,int value) {
    for (int copy = 0;copy < 2;copy++) {
        uint8_t *fat = disk + 512 * (1 + copy * FAT_SECTORS);
        int offset = cluster * 3 / 2;
        if (cluster & 1) {
            fat[offset] = (fat[offset] & 0x0F) | ((value << 4) & 0xF0);
            fat[offset + 1] = value >> 4;
        } else {
            fat[offset] = value & 0xFF;
            fat[offset + 1] = (fat[offset + 1] & 0xF0) | ((value >> 8) & 0x0F);
        }
    }
}

static void _NewDisk(void) {
    memset(disk,0,DISK_SIZE);
    static const uint8_t boot[] = { 0xEB,0x3C,0x90,'E','X','D','O','S',' ',' ',' ',
                                    0x00,0x02,2,1,0,2,ROOT_ENTRIES,0,0xA0,0x05,0xF9,FAT_SECTORS,0,9,0,2,0 };
    memcpy(disk,boot,sizeof(boot));
    disk[510] = 0x55;disk[511] = 0xAA;
    _SetFAT(0,0xFF9);_SetFAT(1,0xFFF);
    nextCluster = 2;nextEntry = 0;
}

//
//      An MS-DOS name for a file : as it is if it is one, otherwise made from it (if
//      makeOne), in capitals.
//
static bool _ShortName(const char *name,char *base,char *ext,bool makeOne) {
    const char *leaf = strrchr(name,'/');
    leaf = (leaf == NULL) ? name : leaf + 1;
    const char *dot = strrchr(leaf,'.');
    int baseLength = (dot == NULL) ? (int)strlen(leaf) : (int)(dot - leaf);
    int extLength = (dot == NULL) ? 0 : (int)strlen(dot + 1);
    bool valid = baseLength >= 1 && baseLength <= 8 && extLength <= 3;
    for (int i = 0;i < baseLength;i++) if (!isalnum((uint8_t)leaf[i]) && leaf[i] != '_' && leaf[i] != '-') valid = false;
    for (int i = 0;i < extLength;i++) if (!isalnum((uint8_t)dot[1 + i])) valid = false;
    if (!valid && !makeOne) return false;
    int n = 0;
    for (int i = 0;i < baseLength && n < 8;i++) if (isalnum((uint8_t)leaf[i])) base[n++] = toupper((uint8_t)leaf[i]);
    if (n == 0) base[n++] = 'P';
    base[n] = '\0';
    n = 0;
    for (int i = 0;i < extLength && n < 3;i++) if (isalnum((uint8_t)dot[1 + i])) ext[n++] = toupper((uint8_t)dot[1 + i]);
    ext[n] = '\0';
    return true;
}

//
//      Add a file to the disk : false if it doesn't fit (or is there already).
//
static bool _AddFile(const char *base,const char *ext,const uint8_t *data,uint32_t size) {
    uint8_t *root = disk + 512 * (1 + 2 * FAT_SECTORS);
    char name[11];
    memset(name,' ',11);
    memcpy(name,base,strlen(base));memcpy(name + 8,ext,strlen(ext));
    for (int i = 0;i < nextEntry;i++) if (memcmp(root + i * 32,name,11) == 0) return false;
    int clusters = (size + CLUSTER_SIZE - 1) / CLUSTER_SIZE;
    if (nextEntry >= ROOT_ENTRIES || nextCluster + clusters > MAX_CLUSTERS + 2) return false;
    uint8_t *e = root + 32 * nextEntry++;
    memcpy(e,name,11);
    e[11] = 0x20;                                                                   // Archive
    e[24] = 0x21;e[25] = 0x00;                                                      // 1st January 1980
    if (clusters > 0) { e[26] = nextCluster & 0xFF;e[27] = nextCluster >> 8; }
    e[28] = size & 0xFF;e[29] = (size >> 8) & 0xFF;e[30] = (size >> 16) & 0xFF;e[31] = size >> 24;
    for (int i = 0;i < clusters;i++) {
        _SetFAT(nextCluster + i,(i == clusters - 1) ? 0xFFF : nextCluster + i + 1);
    }
    memcpy(disk + 512 * (DATA_SECTOR + (nextCluster - 2) * 2),data,size);
    nextCluster += clusters;
    return true;
}

//
//      Add a file beside the program, if it has an MS-DOS name.
//
static void _AddSibling(const char *directory,const char *leaf) {
    char base[9],ext[4],full[FS_NAME_SIZE * 2];
    if (!_ShortName(leaf,base,ext,false)) return;
    snprintf(full,sizeof(full),"%s%s%s",directory,(directory[0] == '\0' || directory[strlen(directory)-1] == '/') ? "" : "/",leaf);
    uint32_t size;
    uint8_t *data = EPLoadFile(full,&size);
    if (data == NULL) return;
    if (size <= DISK_SIZE / 2) _AddFile(base,ext,data,size);                        // (Not if it's huge.)
    free(data);
}

/**
 * @brief      Add the files beside the program (in its directory).
 */
static void _AddSiblings(const char *program) {
    char directory[FS_NAME_SIZE];
    strncpy(directory,program,FS_NAME_SIZE - 1);directory[FS_NAME_SIZE - 1] = '\0';
    char *slash = strrchr(directory,'/');
    if (slash != NULL) *slash = '\0'; else strcpy(directory,"");
    #ifdef RUNTIME
    if (_IsHostFile(program)) {
        DIR *d = opendir(directory[0] == '\0' ? "." : directory);
        if (d == NULL) return;
        struct dirent *e;
        int count = 0;
        while ((e = readdir(d)) != NULL && count++ < 200) {
            if (e->d_name[0] != '.') _AddSibling(directory,e->d_name);
        }
        closedir(d);
        return;
    }
    #endif
    int32_t h = FSOpenDirectory(directory[0] == '\0' ? "/" : directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int count = 0;
    while (FSReadDirectory(h,&info) == 0 && count++ < 200) {
        if (!info.isDirectory && info.name[0] != '.') _AddSibling(directory,info.name);
    }
    FSCloseDirectory(h);
}

/**
 * @brief      Run a program : a disk is made with it on, in drive A:, the machine reset,
 *             and LOAD typed when it has started.
 *
 * @return     false if it can't be loaded.
 */
bool EPLoadProgram(const char *name) {
    uint32_t size;
    uint8_t *data = EPLoadFile(name,&size);
    if (data == NULL) { LOG("Can't load %s",name);return false; }
    disk = malloc(DISK_SIZE);
    if (disk == NULL) { free(data);return false; }
    char base[9],ext[4];
    _ShortName(name,base,ext,true);
    _NewDisk();
    bool ok = _AddFile(base,ext,data,size);
    free(data);
    if (!ok) { free(disk);LOG("%s is too big",name);return false; }
    _AddSiblings(name);
    EPDiskInsertImage(0,name,disk,DISK_SIZE,false);                                 // (Written to memory only.)
    char command[64];
    snprintf(command,sizeof(command),"load \"a:%s%s%s\"\n",base,ext[0] ? "." : "",ext);
    EPReset(true);
    EPTypeWhenReady(command);
    return true;
}

// *******************************************************************************************
//
//                                  Typing once started
//
// *******************************************************************************************

/**
 * @brief      Type something when the machine has started : it runs flat out until then.
 */
void EPTypeWhenReady(const char *text) {
    strncpy(pendingText,text,sizeof(pendingText) - 1);pendingText[sizeof(pendingText) - 1] = '\0';
    pendingFrames = LOGO_FRAMES;pendingStarted = false;
    EPSetTurbo(true);
}

void EPStartupCancel(void) {
    pendingFrames = -1;
    EPSetTurbo(false);
}

/**
 * @brief      Each frame : count down to typing, then type ; flat out until it is typed.
 */
void EPStartupUpdate(void) {
    if (pendingFrames > 0 && epInterruptsStarted && --pendingFrames == 0) {
        if (!pendingStarted) {                                                      // EXOS's logo waits for a key.
            EPTypeText(" ");
            pendingStarted = true;pendingFrames = STARTUP_FRAMES;
        } else {
            EPTypeText(pendingText);
            pendingFrames = -1;
        }
    }
    if (pendingFrames < 0 && EPIsTurbo() && !EPIsTyping()) EPSetTurbo(false);
}
