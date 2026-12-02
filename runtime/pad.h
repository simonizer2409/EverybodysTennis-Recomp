#pragma once
#include <stdint.h>
typedef struct { uint32_t buttons; uint8_t lx, ly; int connected; } PadState;  // PSP button bits, stick 0..255
void pad_init(void);
int pad_read(int index, PadState *out);  // 0 when there is no controller with that number
int pad_count(void);
