// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      z80_execute.h
//      Purpose :   The Z80's run loop, included by the machine.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Before including this the machine defines :
//
//          Z80_READ(a)         Read memory (a is a uint16_t)
//          Z80_WRITE(a,d)      Write memory
//          Z80_FETCH(a)        Read an opcode or operand (may be Z80_READ)
//          Z80_IN(p)           Read an I/O port (p is the 16 bit port, BC or A:n)
//          Z80_OUT(p,d)        Write an I/O port
//
//      Written from the Z80's documentation (Zilog's Z80 CPU User Manual, and "The
//      Undocumented Z80 Documented" by Sean Young for the flags' bits 3 and 5 and MEMPTR).
//      The instructions themselves are in z80_main.h etc, made by scripts/z80gen.py.
//

#include "z80_module.h"

#define FC  0x01
#define FN  0x02
#define FP  0x04
#define FX  0x08
#define FH  0x10
#define FY  0x20
#define FZ  0x40
#define FS  0x80

extern const uint8_t z80SZ[256];                                                    // S, Z, X and Y for a result
extern const uint8_t z80SZP[256];                                                   // and parity

#define A   z80.af.b.h
#define F   z80.af.b.l
#define B   z80.bc.b.h
#define C   z80.bc.b.l
#define D   z80.de.b.h
#define E   z80.de.b.l
#define H   z80.hl.b.h
#define L   z80.hl.b.l
#define AF  z80.af.w
#define BC  z80.bc.w
#define DE  z80.de.w
#define HL  z80.hl.w
#define SP  z80.sp.w
#define PC  z80.pc
#define WZ  z80.wz.w

static inline __attribute__((always_inline)) uint8_t FETCH(uint16_t a) { return Z80_FETCH(a); }
static inline __attribute__((always_inline)) uint8_t READ(uint16_t a) { return Z80_READ(a); }
static inline __attribute__((always_inline)) void WRITE(uint16_t a,uint8_t d) { Z80_WRITE(a,d); }
static inline uint16_t FETCH16(void) { return FETCH(PC) | (FETCH((uint16_t)(PC + 1)) << 8); }
static inline uint16_t READ16(uint16_t a) { return READ(a) | (READ((uint16_t)(a + 1)) << 8); }
static inline void WRITE16(uint16_t a,uint16_t d) { WRITE(a,d & 0xFF);WRITE((uint16_t)(a + 1),d >> 8); }
static inline uint8_t INPORT(uint16_t p) { return Z80_IN(p); }
static inline void OUTPORT(uint16_t p,uint8_t d) { Z80_OUT(p,d); }
static inline void PUSH(uint16_t v) { SP -= 2;WRITE16(SP,v); }
static inline uint16_t POP(void) { uint16_t v = READ16(SP);SP += 2;return v; }

// *******************************************************************************************
//
//                                      Arithmetic
//
// *******************************************************************************************

static inline void ADD8(uint8_t v) {
    unsigned r = A + v;
    F = z80SZ[r & 0xFF] | ((r >> 8) & FC) | ((A ^ v ^ r) & FH) | (((A ^ ~v) & (A ^ r) & 0x80) >> 5);
    A = r;
}

static inline void ADC8(uint8_t v) {
    unsigned r = A + v + (F & FC);
    F = z80SZ[r & 0xFF] | ((r >> 8) & FC) | ((A ^ v ^ r) & FH) | (((A ^ ~v) & (A ^ r) & 0x80) >> 5);
    A = r;
}

static inline void SUB8(uint8_t v) {
    unsigned r = A - v;
    F = z80SZ[r & 0xFF] | ((r >> 8) & FC) | FN | ((A ^ v ^ r) & FH) | (((A ^ v) & (A ^ r) & 0x80) >> 5);
    A = r;
}

static inline void SBC8(uint8_t v) {
    unsigned r = A - v - (F & FC);
    F = z80SZ[r & 0xFF] | ((r >> 8) & FC) | FN | ((A ^ v ^ r) & FH) | (((A ^ v) & (A ^ r) & 0x80) >> 5);
    A = r;
}

static inline void CP8(uint8_t v) {                                                 // X and Y from the operand
    unsigned r = A - v;
    F = (z80SZ[r & 0xFF] & (FS | FZ)) | (v & (FX | FY)) | ((r >> 8) & FC) | FN | ((A ^ v ^ r) & FH) |
                                                            (((A ^ v) & (A ^ r) & 0x80) >> 5);
}

static inline void AND8(uint8_t v) { A &= v;F = z80SZP[A] | FH; }
static inline void XOR8(uint8_t v) { A ^= v;F = z80SZP[A]; }
static inline void OR8(uint8_t v) { A |= v;F = z80SZP[A]; }

static inline uint8_t INC8(uint8_t v) {
    uint8_t r = v + 1;
    F = (F & FC) | z80SZ[r] | ((r & 0x0F) == 0 ? FH : 0) | (v == 0x7F ? FP : 0);
    return r;
}

static inline uint8_t DEC8(uint8_t v) {
    uint8_t r = v - 1;
    F = (F & FC) | FN | z80SZ[r] | ((v & 0x0F) == 0 ? FH : 0) | (v == 0x80 ? FP : 0);
    return r;
}

static inline uint16_t ADD16(uint16_t a,uint16_t b) {
    uint32_t r = a + b;
    F = (F & (FS | FZ | FP)) | ((r >> 16) & FC) | (((a ^ b ^ r) >> 8) & FH) | ((r >> 8) & (FX | FY));
    WZ = a + 1;
    return r;
}

static inline uint16_t ADC16(uint16_t a,uint16_t b) {
    uint32_t r = a + b + (F & FC);
    F = ((r >> 8) & (FS | FX | FY)) | ((r & 0xFFFF) ? 0 : FZ) | ((r >> 16) & FC) |
            (((a ^ b ^ r) >> 8) & FH) | (((a ^ ~b) & (a ^ r) & 0x8000) >> 13);
    WZ = a + 1;
    return r;
}

static inline uint16_t SBC16(uint16_t a,uint16_t b) {
    uint32_t r = a - b - (F & FC);
    F = ((r >> 8) & (FS | FX | FY)) | ((r & 0xFFFF) ? 0 : FZ) | ((r >> 16) & FC) | FN |
            (((a ^ b ^ r) >> 8) & FH) | (((a ^ b) & (a ^ r) & 0x8000) >> 13);
    WZ = a + 1;
    return r;
}

static inline void NEG(void) { uint8_t v = A;A = 0;SUB8(v); }

static inline void DAA(void) {
    uint8_t a = A,correct = 0,carry = F & FC,half;
    if ((F & FH) || (a & 0x0F) > 9) correct = 0x06;
    if (carry || a > 0x99) { correct |= 0x60;carry = FC; }
    if (F & FN) {
        half = ((F & FH) && (a & 0x0F) < 6) ? FH : 0;
        A = a - correct;
    } else {
        half = ((a & 0x0F) > 9) ? FH : 0;
        A = a + correct;
    }
    F = z80SZP[A] | half | carry | (F & FN);
}

static inline void CPL(void) { A ^= 0xFF;F = (F & (FS | FZ | FP | FC)) | FH | FN | (A & (FX | FY)); }
static inline void SCF(void) { F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | FC; }
static inline void CCF(void) { F = ((F & (FS | FZ | FP | FC)) | ((F & FC) << 4) | (A & (FX | FY))) ^ FC; }

// *******************************************************************************************
//
//                                  Rotates, shifts and bits
//
// *******************************************************************************************

static inline void RLCA(void) { A = (A << 1) | (A >> 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY | FC)); }
static inline void RRCA(void) { uint8_t c = A & 1;A = (A >> 1) | (c << 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }
static inline void RLA(void) { uint8_t c = A >> 7;A = (A << 1) | (F & FC);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }
static inline void RRA(void) { uint8_t c = A & 1;A = (A >> 1) | ((F & FC) << 7);F = (F & (FS | FZ | FP)) | (A & (FX | FY)) | c; }

static inline uint8_t RLC8(uint8_t v) { uint8_t r = (v << 1) | (v >> 7);F = z80SZP[r] | (v >> 7);return r; }
static inline uint8_t RRC8(uint8_t v) { uint8_t r = (v >> 1) | (v << 7);F = z80SZP[r] | (v & 1);return r; }
static inline uint8_t RL8(uint8_t v) { uint8_t r = (v << 1) | (F & FC);F = z80SZP[r] | (v >> 7);return r; }
static inline uint8_t RR8(uint8_t v) { uint8_t r = (v >> 1) | ((F & FC) << 7);F = z80SZP[r] | (v & 1);return r; }
static inline uint8_t SLA8(uint8_t v) { uint8_t r = v << 1;F = z80SZP[r] | (v >> 7);return r; }
static inline uint8_t SRA8(uint8_t v) { uint8_t r = (v >> 1) | (v & 0x80);F = z80SZP[r] | (v & 1);return r; }
static inline uint8_t SLL8(uint8_t v) { uint8_t r = (v << 1) | 1;F = z80SZP[r] | (v >> 7);return r; }
static inline uint8_t SRL8(uint8_t v) { uint8_t r = v >> 1;F = z80SZP[r] | (v & 1);return r; }

static inline void _BITFlags(int n,uint8_t v,uint8_t xy) {
    uint8_t f = (F & FC) | FH | (xy & (FX | FY));
    if (v & (1 << n)) { if (n == 7) f |= FS; } else f |= FZ | FP;
    F = f;
}
#define BIT(n,v)        _BITFlags(n,v,v)
#define BITMEM(n,v)     _BITFlags(n,v,z80.wz.b.h)                                   // X, Y from MEMPTR

static inline void LDAIR(void) { F = (F & FC) | z80SZ[A] | (z80.iff2 ? FP : 0); }
static inline uint8_t INC_FLAGS(uint8_t v) { F = (F & FC) | z80SZP[v];return v; }

static inline void RRD(void) {
    uint8_t v = READ(HL);
    WRITE(HL,(A << 4) | (v >> 4));
    A = (A & 0xF0) | (v & 0x0F);
    F = (F & FC) | z80SZP[A];WZ = HL + 1;
}

static inline void RLD(void) {
    uint8_t v = READ(HL);
    WRITE(HL,(v << 4) | (A & 0x0F));
    A = (A & 0xF0) | (v >> 4);
    F = (F & FC) | z80SZP[A];WZ = HL + 1;
}

static inline void EXAFAF(void) { uint16_t t = AF;AF = z80.af_.w;z80.af_.w = t; }
static inline void EXX(void) {
    uint16_t t;
    t = BC;BC = z80.bc_.w;z80.bc_.w = t;
    t = DE;DE = z80.de_.w;z80.de_.w = t;
    t = HL;HL = z80.hl_.w;z80.hl_.w = t;
}
static inline void HALT(void) { z80.halted = true; }

// *******************************************************************************************
//
//                  Block instructions : they return the extra T-states of a repeat
//
// *******************************************************************************************

static inline void _LDBlock(int dir) {
    uint8_t v = READ(HL);
    WRITE(DE,v);
    HL += dir;DE += dir;BC--;
    uint8_t n = v + A;
    F = (F & (FS | FZ | FC)) | (BC ? FP : 0) | (n & FX) | ((n << 4) & FY);
}

static inline void _CPBlock(int dir) {
    uint8_t v = READ(HL);
    uint8_t r = A - v;
    HL += dir;BC--;WZ += dir;
    F = (F & FC) | FN | (z80SZ[r] & (FS | FZ)) | ((A ^ v ^ r) & FH) | (BC ? FP : 0);
    uint8_t n = r - ((F & FH) ? 1 : 0);
    F |= (n & FX) | ((n << 4) & FY);
}

static inline void _IOFlags(uint8_t v,unsigned k) {
    F = z80SZ[B] | ((v >> 6) & FN) | (k > 0xFF ? (FH | FC) : 0) | (z80SZP[(k & 7) ^ B] & FP);
}

static inline void _INBlock(int dir) {
    uint8_t v = INPORT(BC);
    WZ = BC + dir;
    WRITE(HL,v);
    HL += dir;B--;
    _IOFlags(v,v + (uint8_t)(C + dir));
}

static inline void _OUTBlock(int dir) {
    uint8_t v = READ(HL);
    B--;
    OUTPORT(BC,v);
    HL += dir;
    WZ = BC + dir;
    _IOFlags(v,v + L);
}

#define REPEAT(cond)    if (cond) { PC -= 2;WZ = PC + 1;return 5; } return 0;

static inline int LDI(void) { _LDBlock(1);return 0; }
static inline int LDD(void) { _LDBlock(-1);return 0; }
static inline int LDIR(void) { _LDBlock(1);REPEAT(BC != 0); }
static inline int LDDR(void) { _LDBlock(-1);REPEAT(BC != 0); }
static inline int CPI(void) { _CPBlock(1);return 0; }
static inline int CPD(void) { _CPBlock(-1);return 0; }
static inline int CPIR(void) { _CPBlock(1);REPEAT(BC != 0 && !(F & FZ)); }
static inline int CPDR(void) { _CPBlock(-1);REPEAT(BC != 0 && !(F & FZ)); }
static inline int INI(void) { _INBlock(1);return 0; }
static inline int IND(void) { _INBlock(-1);return 0; }
static inline int INIR(void) { _INBlock(1);REPEAT(B != 0); }
static inline int INDR(void) { _INBlock(-1);REPEAT(B != 0); }
static inline int OUTI(void) { _OUTBlock(1);return 0; }
static inline int OUTD(void) { _OUTBlock(-1);return 0; }
static inline int OTIR(void) { _OUTBlock(1);REPEAT(B != 0); }
static inline int OTDR(void) { _OUTBlock(-1);REPEAT(B != 0); }

// *******************************************************************************************
//
//                                      The run loop
//
// *******************************************************************************************

/**
 * @brief      Take an interrupt, if there is one and it can be.
 *
 * @return     T-states it took, 0 if none.
 */
static inline int _Z80Interrupt(void) {
    if (z80.nmi) {
        z80.nmi = false;
        z80.halted = false;
        z80.iff1 = false;
        z80.r++;
        PUSH(PC);PC = 0x0066;WZ = PC;
        return 11;
    }
    if (!z80.irq || !z80.iff1 || z80.eiDelay) return 0;
    z80.halted = false;
    z80.iff1 = z80.iff2 = false;
    z80.r++;
    if (z80.im == 2) {
        PUSH(PC);
        PC = READ16((z80.i << 8) | z80.vector);WZ = PC;
        return 19;
    }
    PUSH(PC);                                                                       // IM 1, and IM 0 : the bus is $FF, RST 38
    PC = (z80.im == 1) ? 0x38 : (z80.vector & 0x38);WZ = PC;
    return 13;
}

/**
 * @brief      Run instructions for (at least) a number of T-states.
 *
 * @param[in]  cyclesWanted  T-states to run
 *
 * @return     T-states run.
 */
int Z80ExecuteInstructions(int cyclesWanted) {
    int cycles = 0;
    uint16_t ea;
    while (cycles < cyclesWanted) {
        if (z80.irq | z80.nmi) cycles += _Z80Interrupt();
        z80.eiDelay = false;
        if (z80.halted) {                                                           // HALT : NOPs, to the end
            int n = (cyclesWanted - cycles + 3) / 4;                                // (an interrupt can only come
            z80.r += n;cycles += n * 4;                                             // between calls).
            break;
        }
        #ifdef CPU_DEBUGGER
        if (z80.breakEnabled && (PC == z80.breakAddress[0] || PC == z80.breakAddress[1])) {
            z80.breakHit = true;
            break;
        }
        #endif
        z80.r++;
        uint8_t opcode = FETCH(PC++);
        switch (opcode) {
            #include "../src/z80_main.h"
            case 0xCB:                                                              // CB : bit instructions
                opcode = FETCH(PC++);z80.r++;
                ea = HL;
                switch (opcode) {
                    #include "../src/z80_cb.h"
                }
                break;
            case 0xED:                                                              // ED : the others
                opcode = FETCH(PC++);z80.r++;
                switch (opcode) {
                    #include "../src/z80_ed.h"
                    default:
                        cycles += 8;break;                                          // (NOP)
                }
                break;
            case 0xDD:                                                              // DD and FD : IX and IY
            case 0xFD: {
                Z80PAIR *xy = (opcode == 0xDD) ? &z80.ix : &z80.iy;
                #define XY  (*xy)
                opcode = FETCH(PC++);z80.r++;
                if (opcode == 0xCB) {                                               // DD CB d op
                    ea = (uint16_t)(XY.w + (int8_t)FETCH(PC));WZ = ea;
                    opcode = FETCH((uint16_t)(PC + 1));
                    PC += 2;
                    switch (opcode) {
                        #include "../src/z80_indexcb.h"
                    }
                    break;
                }
                switch (opcode) {
                    #include "../src/z80_index.h"
                    default:                                                        // Not indexed : the prefix is
                        cycles += 4;                                                // a NOP, the instruction runs
                        PC--;z80.r--;                                               // as it is next time round.
                        break;
                }
                #undef XY
                break;
            }
        }
    }
    z80.totalCycles += cycles;
    return cycles;
}

#undef A
#undef F
#undef B
#undef C
#undef D
#undef E
#undef H
#undef L
#undef AF
#undef BC
#undef DE
#undef HL
#undef SP
#undef PC
#undef WZ
