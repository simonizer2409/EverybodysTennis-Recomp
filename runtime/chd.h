// Disc images in CHD format. One thread at a time.
#pragma once
#include <stdint.h>
#include <stdio.h>

typedef struct Chd Chd;
int chd_is(FILE *f);
Chd *chd_open(FILE *f);   // NULL: damaged or a kind that is not supported; the file stays open
void chd_close(Chd *c);
int64_t chd_size(const Chd *c);
uint32_t chd_read(Chd *c, int64_t off, void *dst, uint32_t len);   // bytes read
