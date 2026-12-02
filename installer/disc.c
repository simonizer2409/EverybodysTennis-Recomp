// Reading the user's own game disc image: ISO 9660 files, the disc ID from PARAM.SFO, and decryption of
// the encrypted program (PSP_GAME/SYSDIR/EBOOT.BIN, "~PSP" container, tag 0xD91613F0 = "type 2").
// Written after the publicly documented PSP formats (as implemented in PPSSPP's PrxDecrypter /
// libkirk). AES and SHA-1 come from Windows (BCrypt).
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <bcrypt.h>
#include "disc.h"

// ---------------------------------------------------------------- ISO 9660

static int read_at(FILE *f, uint64_t off, void *buf, size_t n) {
    if (_fseeki64(f, (long long)off, SEEK_SET)) return 0;
    return fread(buf, 1, n, f) == n;
}

// finds a file by path ("PSP_GAME/SYSDIR/EBOOT.BIN"); returns its data (malloc) or NULL
uint8_t *iso_read_file(const wchar_t *iso, const char *path, uint32_t *size) {
    FILE *f = _wfopen(iso, L"rb");
    if (!f) return NULL;
    uint8_t pvd[2048];
    uint8_t *out = NULL;
    if (!read_at(f, 16 * 2048, pvd, sizeof(pvd)) || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5)) goto done;
    uint32_t lba = pvd[156 + 2] | pvd[156 + 3] << 8 | pvd[156 + 4] << 16 | (uint32_t)pvd[156 + 5] << 24;
    uint32_t len = pvd[156 + 10] | pvd[156 + 11] << 8 | pvd[156 + 12] << 16 | (uint32_t)pvd[156 + 13] << 24;
    char part[64];
    const char *p = path;
    for (;;) {
        const char *slash = strchr(p, '/');
        size_t n = slash ? (size_t)(slash - p) : strlen(p);
        if (n >= sizeof(part)) goto done;
        memcpy(part, p, n);
        part[n] = 0;
        // look through the directory
        uint8_t *dir = malloc(len);
        if (!dir || !read_at(f, (uint64_t)lba * 2048, dir, len)) { free(dir); goto done; }
        int found = 0;
        for (uint32_t o = 0; o < len;) {
            uint8_t rl = dir[o];
            if (!rl) { o = (o / 2048 + 1) * 2048; continue; }
            uint8_t nl = dir[o + 32];
            const char *name = (const char *)dir + o + 33;
            size_t cmp = nl;
            for (size_t k = 0; k < nl; k++) if (name[k] == ';') { cmp = k; break; }
            if (cmp == n && !_strnicmp(name, part, n)) {
                lba = dir[o + 2] | dir[o + 3] << 8 | dir[o + 4] << 16 | (uint32_t)dir[o + 5] << 24;
                len = dir[o + 10] | dir[o + 11] << 8 | dir[o + 12] << 16 | (uint32_t)dir[o + 13] << 24;
                found = 1;
                break;
            }
            o += rl;
        }
        free(dir);
        if (!found) goto done;
        if (!slash) break;
        p = slash + 1;
    }
    out = malloc(len ? len : 1);
    if (out && !read_at(f, (uint64_t)lba * 2048, out, len)) { free(out); out = NULL; }
    if (out) *size = len;
done:
    fclose(f);
    return out;
}

// DISC_ID from PARAM.SFO (e.g. "UCES01420")
int sfo_disc_id(const uint8_t *sfo, uint32_t size, char *out, int max) {
    if (size < 20 || memcmp(sfo, "\0PSF", 4)) return 0;
    uint32_t kt, dt, n;
    memcpy(&kt, sfo + 8, 4); memcpy(&dt, sfo + 12, 4); memcpy(&n, sfo + 16, 4);
    for (uint32_t i = 0; i < n && 20 + 16 * i + 16 <= size; i++) {
        const uint8_t *e = sfo + 20 + 16 * i;
        uint16_t ko; uint32_t ln, off;
        memcpy(&ko, e, 2); memcpy(&ln, e + 4, 4); memcpy(&off, e + 12, 4);
        if (kt + ko >= size || dt + off + ln > size) continue;
        if (!strcmp((const char *)sfo + kt + ko, "DISC_ID")) {
            int k = 0;
            for (; k < max - 1 && k < (int)ln && sfo[dt + off + k]; k++) out[k] = (char)sfo[dt + off + k];
            out[k] = 0;
            return 1;
        }
    }
    return 0;
}

// ---------------------------------------------------------------- crypto helpers (BCrypt)

static int aes_cbc_decrypt(const uint8_t key[16], uint8_t *buf, size_t len) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_KEY_HANDLE k = NULL;
    int ok = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, NULL, 0) == 0 &&
        BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0) == 0 &&
        BCryptGenerateSymmetricKey(alg, &k, NULL, 0, (PUCHAR)key, 16, 0) == 0) {
        uint8_t iv[16] = { 0 };
        ULONG out = 0;
        ok = BCryptDecrypt(k, buf, (ULONG)len, NULL, iv, 16, buf, (ULONG)len, &out, 0) == 0;
    }
    if (k) BCryptDestroyKey(k);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

static int sha1(const uint8_t *const parts[], const size_t lens[], int n, uint8_t out[20]) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    int ok = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, NULL, 0) == 0 &&
        BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0) {
        ok = 1;
        for (int i = 0; i < n && ok; i++) ok = BCryptHashData(h, (PUCHAR)parts[i], (ULONG)lens[i], 0) == 0;
        if (ok) ok = BCryptFinishHash(h, out, 20, 0) == 0;
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

int sha256_hex(const uint8_t *data, size_t len, char out[65]) {
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    uint8_t d[32];
    int ok = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0 &&
        BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0 &&
        BCryptHashData(h, (PUCHAR)data, (ULONG)len, 0) == 0 && BCryptFinishHash(h, d, 32, 0) == 0) ok = 1;
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (ok) for (int i = 0; i < 32; i++) snprintf(out + 2 * i, 3, "%02x", d[i]);
    return ok;
}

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
