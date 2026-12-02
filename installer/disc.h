#pragma once
#include <stdint.h>
#include <wchar.h>
// The user's own disc image: ISO 9660 files, disc ID, program decryption (disc.c).

uint8_t *iso_read_file(const wchar_t *iso, const char *path, uint32_t *size);  // malloc'd, or NULL
int sfo_disc_id(const uint8_t *sfo, uint32_t size, char *out, int max);
// EBOOT.BIN -> ELF (malloc'd); NULL with *err: 1 not encrypted, 2 other tag, 3/5 bad header, 4 crypto,
// 6 memory, 7 sizes, 8 result is no ELF
uint8_t *eboot_decrypt(const uint8_t *in, uint32_t size, uint32_t *out_size, int *err);
int sha256_hex(const uint8_t *data, size_t len, char out[65]);
