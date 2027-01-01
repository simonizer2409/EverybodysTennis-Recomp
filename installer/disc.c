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

#include "../runtime/eboot.inc"
