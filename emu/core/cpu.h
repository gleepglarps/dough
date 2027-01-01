// ARM926EJ-S (ARMv5TE, ARM + Thumb) interpreter with MMU, TCM-as-RAM and exceptions. Written for the KP500 project.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64; typedef int64_t s64; typedef uint16_t u16; typedef int16_t s16; typedef uint8_t u8; typedef int8_t s8;
#define INL static inline __attribute__((always_inline))
#define PN __attribute__((preserve_none))      // instruction functions: nothing to save and restore
#define PM __attribute__((preserve_most))      // rare helpers: they save everything, so the common path does not have to
#define COLD __attribute__((noinline,cold))
enum { USR=0x10,FIQ=0x11,IRQ=0x12,SVC=0x13,ABT=0x17,UND=0x1B,SYS=0x1F };
#define N_ 0x80000000u
#define Z_ 0x40000000u
#define C_ 0x20000000u
#define V_ 0x10000000u
#define Q_ 0x08000000u
#define T_ 0x20u
typedef struct { u32 tag; u32 pad; u8 *host; } Tlb;                 // host + va = pointer
#define TLBN 4096
typedef struct Cpu {
  u32 r[16], cpsr, pc; int fault;                                   // pc = next instruction; fault set by memory access
  u32 b13[6], b14[6], spsr[6], fiq8[5], usr8[5];
  u32 sctlr, ttbr, dacr, dfsr, ifsr, far_, tcmd, tcmi, pid, c15;
  Tlb rt[2][TLBN], wt[2][TLBN], ct[2][TLBN]; Tlb *rd, *wr;
  u32 cpage; u8 *chost; int attn, left, irq, fiq, halted; u64 count, swi, aborts, irqs, undefs;
  u32 lastund, lastundpc;
} Cpu;
extern Cpu cpu;
u8 *phys(u32 pa);                                                    // host pointer for RAM, 0 for peripherals
u32 io_read(u32 pa,int size); void io_write(u32 pa,u32 v,int size);  // supplied by the chip model
void note_abort(int data,u32 va,u32 fsr,u32 pc);
int cpu_run(int n);                                                  // run up to n instructions, returns number executed
void cpu_reset(void); void cpu_flush(void); int cpu_translate(u32 va,int write,int priv,u32 *pa,int *fsr);
u32 cpu_peek(u32 va);
void cpu_mode(u32 newcpsr);
int ctl_trap(u32 at);   // ctl.h: the phone reached the place where its own functions can be run
