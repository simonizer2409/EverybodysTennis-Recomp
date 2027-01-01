// Decryption of the encrypted program on the user's own disc, for the setup (installer/disc.c) and the Android app
// (translate.c). The including file has aes_cbc_decrypt(key, buf, len) and sha1(parts, lens, n, out).
// Written after the publicly documented PSP formats (as implemented in PPSSPP's PrxDecrypter / libkirk).
// ---------------------------------------------------------------- EBOOT ("~PSP", type 2)

static const uint8_t kirk1_key[16] = { 0x98, 0xC9, 0x40, 0x97, 0x5C, 0x1D, 0x10, 0xE8, 0x7F, 0xE6, 0x0E, 0xA3, 0xFD, 0x03, 0xA8, 0xBA };
static const uint8_t kirk_key_5D[16] = { 0x11, 0x5A, 0x5D, 0x20, 0xD5, 0x3A, 0x8D, 0xD3, 0x9C, 0xC5, 0xAF, 0x41, 0x0F, 0x0F, 0x18, 0x6F };
static const uint32_t TAG_D91613F0 = 0xD91613F0u;
static const uint8_t key_D91613F0[16] = { 0xEB, 0xFF, 0x40, 0xD8, 0xB4, 0x1A, 0xE1, 0x66, 0x91, 0x3B, 0x8F, 0x64, 0xB6, 0xFC, 0xB7, 0x12 };

// decrypts the EBOOT; returns the ELF (malloc) and its size, or NULL with an error code in *err
uint8_t *eboot_decrypt(const uint8_t *in, uint32_t size, uint32_t *out_size, int *err) {
    *err = 0;
    if (size < 0x150 || memcmp(in, "~PSP", 4)) { *err = 1; return NULL; }
    uint32_t tag, decsize;
    memcpy(&tag, in + 0xD0, 4);
    memcpy(&decsize, in + 0xB0, 4);
    if (tag != TAG_D91613F0) { *err = 2; return NULL; }
    for (int i = 0; i < 0x58; i++) if (in[0xD4 + i]) { *err = 3; return NULL; }
    // seed expansion: 9 blocks of the tag key, first byte = block number, AES-CBC decrypted with key 0x5D
    uint8_t xorbuf[0x90];
    for (int i = 0; i < 0x90; i += 16) { memcpy(xorbuf + i, key_D91613F0, 16); xorbuf[i] = (uint8_t)(i / 16); }
    if (!aes_cbc_decrypt(kirk_key_5D, xorbuf, sizeof(xorbuf))) { *err = 4; return NULL; }
    // the type 2 header: tag, empty, id, sha1, kirk header (0x80..0xB0 + 0xC0..0xD0), kirk metadata, prx header
    uint8_t t2[0x150];
    uint8_t *tag4 = t2, *empty = t2 + 4, *id = t2 + 0x5C, *hash = t2 + 0x6C, *kh = t2 + 0x80, *km = t2 + 0xC0, *ph = t2 + 0xD0;
    memcpy(tag4, in + 0xD0, 4);
    memset(empty, 0, 0x58);
    memcpy(id, in + 0x140, 0x10);
    memcpy(hash, in + 0x12C, 0x14);
    memcpy(kh, in + 0x80, 0x30);
    memcpy(kh + 0x30, in + 0xC0, 0x10);
    memcpy(km, in + 0xB0, 0x10);
    memcpy(ph, in, 0x80);
    if (!aes_cbc_decrypt(kirk_key_5D, id, 0x60)) { *err = 4; return NULL; }
    uint8_t digest[20];
    const uint8_t *parts[] = { tag4, xorbuf, empty, id, kh, km, ph };
    const size_t lens[] = { 4, 0x10, 0x58, 0x10, 0x40, 0x10, 0x80 };
    if (!sha1(parts, lens, 7, digest) || memcmp(digest, hash, 20)) { *err = 5; return NULL; }
    // build the KIRK command 1 block at +0x40: header (0x90), prx header (0x80), encrypted data
    uint8_t *buf = malloc(size);
    if (!buf) { *err = 6; return NULL; }
    memcpy(buf, in, size);
    uint8_t *hdr = buf + 0x40;
    memset(hdr, 0, 0x90);
    memcpy(hdr + 0x70, km, 0x10);  // data_size, data_offset, ...
    memcpy(hdr + 0x90, ph, 0x80);
    for (int i = 0; i < 0x40; i++) hdr[i] = kh[i] ^ xorbuf[0x10 + i];
    if (!aes_cbc_decrypt(kirk_key_5D, hdr, 0x40)) { free(buf); *err = 4; return NULL; }
    for (int i = 0; i < 0x40; i++) hdr[i] ^= xorbuf[0x50 + i];
    uint32_t mode = 1;
    memcpy(hdr + 0x60, &mode, 4);
    uint32_t data_size, data_offset;
    memcpy(&data_size, hdr + 0x70, 4);
    memcpy(&data_offset, hdr + 0x74, 4);
    uint32_t aligned = (data_size + 15) & ~15u;
    if ((uint64_t)0x40 + 0x90 + data_offset + aligned > size || data_size < decsize) { free(buf); *err = 7; return NULL; }
    // KIRK command 1: the header's first 32 bytes (AES key, CMAC key) are encrypted with the kirk1 key
    uint8_t keys[32];
    memcpy(keys, hdr, 32);
    if (!aes_cbc_decrypt(kirk1_key, keys, 32)) { free(buf); *err = 4; return NULL; }
    uint8_t *data = hdr + 0x90 + data_offset;
    if (!aes_cbc_decrypt(keys, data, aligned)) { free(buf); *err = 4; return NULL; }
    uint8_t *elf = malloc(decsize);
    if (!elf) { free(buf); *err = 6; return NULL; }
    memcpy(elf, data, decsize);
    free(buf);
    if (memcmp(elf, "\x7F" "ELF", 4)) { free(elf); *err = 8; return NULL; }
    *out_size = decsize;
    return elf;
}
