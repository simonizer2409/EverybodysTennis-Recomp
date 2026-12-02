#pragma once
#include <stdint.h>
// buttons: PSP button bits (fixed layout); raw: the same bits for the pad's own buttons without the triggers
// merged into L/R, plus the PR_ bits; id: stable name of the device
enum { PR_L2 = 0x10000, PR_R2 = 0x20000, PR_L3 = 0x40000, PR_R3 = 0x80000 };
typedef struct { uint32_t buttons, raw; uint8_t lx, ly; int connected; char id[24]; int kind; } PadState;  // kind 0 Xbox, 1 DualSense, 2 DualShock 4

void pad_init(void);
int pad_read(int index, PadState *out);  // 0 when there is no controller with that number
int pad_count(void);
