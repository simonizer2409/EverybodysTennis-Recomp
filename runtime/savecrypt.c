// PSP savedata encryption (sceChnnlsv on top of the KIRK crypto engine), for importing saves made on a
// real PSP or in PPSSPP. Written after the publicly documented algorithm (as implemented in PPSSPP's
// sceChnnlsv.cpp / libkirk). Only the modes that use fixed keys are possible: 1 (no game key), 3 and
// 5 (with the game's key); modes 2, 4 and 6 depend on the individual console's key.
// AES-128-CBC with a zero IV comes from Windows (BCrypt).
#include <stdint.h>
#include <string.h>
#include <windows.h>
#ifndef __ANDROID__
#include <bcrypt.h>
#endif
#include "savecrypt.h"

static const uint8_t hash198C[16] = { 0xFA, 0xAA, 0x50, 0xEC, 0x2F, 0xDE, 0x54, 0x93, 0xAD, 0x14, 0xB2, 0xCE, 0xA5, 0x30, 0x05, 0xDF };
static const uint8_t hash19BC[16] = { 0xCB, 0x15, 0xF4, 0x07, 0xF9, 0x6A, 0x52, 0x3C, 0x04, 0xB9, 0xB2, 0xEE, 0x5C, 0x53, 0xFA, 0x86 };
static const uint8_t key19CC[16] = { 0x70, 0x44, 0xA3, 0xAE, 0xEF, 0x5D, 0xA5, 0xF2, 0x85, 0x7F, 0xF2, 0xD6, 0x94, 0xF5, 0x36, 0x3B };
static const uint8_t key19DC[16] = { 0xEC, 0x6D, 0x29, 0x59, 0x26, 0x35, 0xA5, 0x7F, 0x97, 0x2A, 0x0D, 0xBC, 0xA3, 0x26, 0x33, 0x00 };
static const uint8_t key199C[16] = { 0x36, 0xA5, 0x3E, 0xAC, 0xC5, 0x26, 0x9E, 0xA3, 0x83, 0xD9, 0xEC, 0x25, 0x6C, 0x48, 0x48, 0x72 };
static const uint8_t key19AC[16] = { 0xD8, 0xC0, 0xB0, 0xF3, 0x3E, 0x6B, 0x76, 0x85, 0xFD, 0xFB, 0x4D, 0x7D, 0x45, 0x1E, 0x92, 0x03 };

// KIRK key vault entries reachable from the fixed-key modes
static const uint8_t *kirk_key(int id) {
    static const uint8_t k03[16] = { 0x98, 0x02, 0xC4, 0xE6, 0xEC, 0x9E, 0x9E, 0x2F, 0xFC, 0x63, 0x4C, 0xE4, 0x2F, 0xBB, 0x46, 0x68 };
    static const uint8_t k04[16] = { 0x99, 0x24, 0x4C, 0xD2, 0x58, 0xF5, 0x1B, 0xCB, 0xB0, 0x61, 0x9C, 0xA7, 0x38, 0x30, 0x07, 0x5F };
    static const uint8_t k0C[16] = { 0x84, 0x85, 0xC8, 0x48, 0x75, 0x08, 0x43, 0xBC, 0x9B, 0x9A, 0xEC, 0xA7, 0x9C, 0x7F, 0x60, 0x18 };
    static const uint8_t k0E[16] = { 0xC8, 0x71, 0xFD, 0xB3, 0xBC, 0xC5, 0xD2, 0xF2, 0xE2, 0xD7, 0x72, 0x9D, 0xDF, 0x82, 0x68, 0x82 };
    static const uint8_t k10[16] = { 0x32, 0x29, 0x5B, 0xD5, 0xEA, 0xF7, 0xA3, 0x42, 0x16, 0xC8, 0x8E, 0x48, 0xFF, 0x50, 0xD3, 0x71 };
    static const uint8_t k12[16] = { 0x5D, 0xC7, 0x11, 0x39, 0xD0, 0x19, 0x38, 0xBC, 0x02, 0x7F, 0xDD, 0xDC, 0xB0, 0x83, 0x7D, 0x9D };
    // 0x64 (100) is the stream key of modes 5/6 (sub_15B0 uses the mode's type as key);
    // modes 1-4 would need 0x53 / 0x57, which are not included
    static const uint8_t k64[16] = { 0x03, 0xB3, 0x02, 0xE8, 0x5F, 0xF3, 0x81, 0xB1, 0x3B, 0x8D, 0xAA, 0x2A, 0x90, 0xFF, 0x5E, 0x61 };
    switch (id) {
    case 0x64: return k64;
    case 0x03: return k03;
    case 0x04: return k04;
    case 0x0C: return k0C;
    case 0x0E: return k0E;
    case 0x10: return k10;
    case 0x12: return k12;
    }
    return NULL;
}

#ifdef __ANDROID__
// small AES-128 (FIPS 197); only a few kilobytes are ever processed
static uint8_t aes_s[256], aes_i[256];
static uint8_t xt(uint8_t a) { return (uint8_t)((a << 1) ^ ((a & 0x80) ? 0x1B : 0)); }
static uint8_t gm(uint8_t a, uint8_t b) { uint8_t r = 0; for (; b; b >>= 1, a = xt(a)) if (b & 1) r ^= a; return r; }
static void aes_tables(void) {
    if (aes_s[0]) return;
    for (int i = 0; i < 256; i++) {
        uint8_t v = 0;
        if (i) for (int k = 1; k < 256; k++) if (gm((uint8_t)i, (uint8_t)k) == 1) { v = (uint8_t)k; break; }
        uint8_t r = v;
        for (int k = 0; k < 4; k++) { v = (uint8_t)((v << 1) | (v >> 7)); r ^= v; }
        r ^= 0x63;
        aes_i[r] = (uint8_t)i;
        aes_s[i] = r;
    }
}
static void aes_expand(const uint8_t *k, uint8_t *w) {
    memcpy(w, k, 16);
    uint8_t rc = 1;
    for (int i = 16; i < 176; i += 4) {
        uint8_t t[4] = { w[i - 4], w[i - 3], w[i - 2], w[i - 1] };
        if (i % 16 == 0) {
            uint8_t a = t[0];
            t[0] = (uint8_t)(aes_s[t[1]] ^ rc); t[1] = aes_s[t[2]]; t[2] = aes_s[t[3]]; t[3] = aes_s[a];
            rc = xt(rc);
        }
        for (int j = 0; j < 4; j++) w[i + j] = w[i - 16 + j] ^ t[j];
    }
}
static void aes_block(const uint8_t *w, uint8_t *s, int enc) {
    uint8_t t[16];
    if (enc) {
        for (int i = 0; i < 16; i++) s[i] ^= w[i];
        for (int r = 1; r <= 10; r++) {
            for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) t[c * 4 + k] = aes_s[s[((c + k) & 3) * 4 + k]];
            for (int c = 0; c < 4; c++) {
                uint8_t *a = t + c * 4;
                if (r < 10) {
                    uint8_t b[4] = { a[0], a[1], a[2], a[3] };
                    for (int k = 0; k < 4; k++) a[k] = (uint8_t)(xt(b[k]) ^ xt(b[(k + 1) & 3]) ^ b[(k + 1) & 3] ^ b[(k + 2) & 3] ^ b[(k + 3) & 3]);
                }
                for (int k = 0; k < 4; k++) s[c * 4 + k] = a[k] ^ w[r * 16 + c * 4 + k];
            }
        }
    } else {
        for (int i = 0; i < 16; i++) s[i] ^= w[160 + i];
        for (int r = 9; r >= 0; r--) {
            for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) t[((c + k) & 3) * 4 + k] = aes_i[s[c * 4 + k]];
            for (int c = 0; c < 4; c++) {
                uint8_t a[4];
                for (int k = 0; k < 4; k++) a[k] = t[c * 4 + k] ^ w[r * 16 + c * 4 + k];
                for (int k = 0; k < 4; k++)
                    s[c * 4 + k] = r ? (uint8_t)(gm(a[k], 14) ^ gm(a[(k + 1) & 3], 11) ^ gm(a[(k + 2) & 3], 13) ^ gm(a[(k + 3) & 3], 9)) : a[k];
            }
        }
    }
}
static int aes_cbc(int id, uint8_t *buf, int len, int encrypt) {
    const uint8_t *key = kirk_key(id);
    if (!key || len <= 0 || (len & 15)) return -1;
    uint8_t w[176], iv[16] = { 0 }, c[16];
    aes_tables();
    aes_expand(key, w);
    for (int p = 0; p < len; p += 16) {
        if (encrypt) {
            for (int i = 0; i < 16; i++) buf[p + i] ^= iv[i];
            aes_block(w, buf + p, 1);
            memcpy(iv, buf + p, 16);
        } else {
            memcpy(c, buf + p, 16);
            aes_block(w, buf + p, 0);
            for (int i = 0; i < 16; i++) buf[p + i] ^= iv[i];
            memcpy(iv, c, 16);
        }
    }
    return 0;
}
#else
// AES-128-CBC, IV 0, in place (len multiple of 16)
static int aes_cbc(int id, uint8_t *buf, int len, int encrypt) {
    const uint8_t *key = kirk_key(id);
    if (!key || len <= 0 || (len & 15)) return -1;
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_KEY_HANDLE k = NULL;
    int ok = 0;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, NULL, 0) == 0 &&
        BCryptSetProperty(alg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0) == 0 &&
        BCryptGenerateSymmetricKey(alg, &k, NULL, 0, (PUCHAR)key, 16, 0) == 0) {
        uint8_t iv[16] = { 0 };
        ULONG out = 0;
        NTSTATUS st = encrypt ? BCryptEncrypt(k, buf, (ULONG)len, NULL, iv, 16, buf, (ULONG)len, &out, 0)
                              : BCryptDecrypt(k, buf, (ULONG)len, NULL, iv, 16, buf, (ULONG)len, &out, 0);
        ok = st == 0;
    }
    if (k) BCryptDestroyKey(k);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok ? 0 : -1;
}
#endif

static void memxor(uint8_t *d, const uint8_t *s, int n) { while (n-- > 0) *d++ ^= *s++; }

// KIRK command 4 / 7 on a buffer with the 20-byte header in front: data at +20; command 4 leaves the
// result at +20, command 7 at +0 (as the hardware does)
static int kirk_cmd(uint8_t *buf, int len, int keyid, int encrypt) {
    if (encrypt) return aes_cbc(keyid, buf + 20, len, 1);
    if (aes_cbc(keyid, buf + 20, len, 0)) return -1;
    memmove(buf, buf + 20, (size_t)len);
    return 0;
}

static int mac_key(int mode) {
    switch (mode) { case 1: return 3; case 2: return 5; case 3: return 12; case 4: return 13; case 6: return 17; default: return 16; }
}
static int cipher_key(int mode) { return mode == 1 ? 4 : mode == 3 ? 14 : 18; }
static int type_of(int mode) { return (mode == 1 || mode == 2) ? 83 : (mode == 3 || mode == 4) ? 87 : 100; }

typedef struct { int mode; uint8_t result[16], key[16]; int keyLength; } Mac;
typedef struct { int mode, unkn; uint8_t crypted[16]; } Cipher;

static uint8_t g_buf[20 + 2048];

static int sub_1510(uint8_t *data, int size, uint8_t *result, int num) {
    memxor(data + 20, result, 16);
    if (kirk_cmd(data, size, num, 1)) return -1;
    memcpy(result, data + size + 4, 16);
    return 0;
}

static void mac_init(Mac *m, int mode) { memset(m, 0, sizeof(*m)); m->mode = mode; }

static int mac_update(Mac *m, const uint8_t *data, int length) {
    if (m->keyLength + length < 17) {
        memcpy(m->key + m->keyLength, data, (size_t)length);
        m->keyLength += length;
        return 0;
    }
    int num = mac_key(m->mode);
    uint8_t *buf2 = g_buf + 20;
    memset(buf2, 0, 2048);
    memcpy(buf2, m->key, (size_t)m->keyLength);
    int len = (m->keyLength + length) & 15;
    if (len == 0) len = 16;
    int newSize = m->keyLength;
    m->keyLength = len;
    int diff = length - len;
    memcpy(m->key, data + diff, (size_t)len);
    for (int i = 0; i < diff; i++) {
        if (newSize == 2048) {
            if (sub_1510(g_buf, 2048, m->result, num)) return -1;
            newSize = 0;
        }
        buf2[newSize++] = data[i];
    }
    if (newSize && sub_1510(g_buf, newSize, m->result, num)) return -1;
    return 0;
}

static void shift_left(uint8_t d[16]) {
    int tmp = (d[0] & 0x80) ? 135 : 0;
    for (int i = 0; i < 15; i++) d[i] = (uint8_t)((d[i] << 1) | (d[i + 1] >> 7));
    d[15] = (uint8_t)((d[15] << 1) ^ tmp);
}

static int mac_final(Mac *m, uint8_t *hash, const uint8_t *gamekey) {
    if (m->mode == 2 || m->mode == 4 || m->mode == 6) return -1;  // console key
    int num = mac_key(m->mode);
    uint8_t *buf2 = g_buf + 20;
    memset(buf2, 0, 16);
    if (kirk_cmd(g_buf, 16, num, 1)) return -1;
    uint8_t d1[16], d2[16];
    memcpy(d1, buf2, 16);
    shift_left(d1);
    if (m->keyLength < 16) {
        shift_left(d1);
        m->key[m->keyLength] = 0x80;
        if (m->keyLength + 1 < 16) memset(m->key + m->keyLength + 1, 0, (size_t)(15 - m->keyLength));
    }
    memxor(m->key, d1, 16);
    memcpy(buf2, m->key, 16);
    memcpy(d2, m->result, 16);
    if (sub_1510(g_buf, 16, d2, num)) return -1;
    if (m->mode == 3) memxor(d2, hash198C, 16);
    else if (m->mode == 5) memxor(d2, hash19BC, 16);
    if (gamekey) {
        for (int i = 0; i < 16; i++) d2[i] ^= gamekey[i];
        memcpy(buf2, d2, 16);
        if (kirk_cmd(g_buf, 16, num, 1)) return -1;
        memcpy(d2, buf2, 16);
    }
    memcpy(hash, d2, 16);
    return 0;
}

static int sub_15B0(uint8_t *data, int len, uint8_t *buf, int val) {
    uint8_t sp0[16];
    memcpy(sp0, data + len + 4, 16);
    if (kirk_cmd(data, len, val, 0)) return -1;
    memxor(data, buf, 16);
    memcpy(buf, sp0, 16);
    return 0;
}

static int sub_0000(uint8_t *out, uint8_t *data, int len, const uint8_t *crypted, int *counter, int mode) {
    memcpy(out + 20, crypted, 16);
    int type = type_of(mode);
    if (type == 87) memxor(out + 20, key19AC, 16);
    else if (type == 100) memxor(out + 20, key19DC, 16);
    int res = kirk_cmd(out, 16, cipher_key(mode), 0);
    if (type == 87) memxor(out, key199C, 16);
    else if (type == 100) memxor(out, key19CC, 16);
    if (res) return res;
    uint8_t sp0[16], sp16[16];
    memcpy(sp16, out, 16);
    if (*counter == 1) memset(sp0, 0, 16);
    else { memcpy(sp0, sp16, 12); uint32_t v = (uint32_t)(*counter - 1); memcpy(sp0 + 12, &v, 4); }
    for (int i = 20; i < len + 20; i += 16) {
        memcpy(out + i, sp16, 12);
        uint32_t v = (uint32_t)*counter;
        memcpy(out + 12 + i, &v, 4);
        (*counter)++;
    }
    if (sub_15B0(out, len, sp0, type)) return -1;
    memxor(data, out, len);
    return 0;
}

static int cipher_update(Cipher *c, uint8_t *data, int len) {
    static uint8_t kd[20 + 2048];
    if (len & 15) return -1;
    int i = 0;
    while (len >= 2048) {
        if (sub_0000(kd, data + i, 2048, c->crypted, &c->unkn, c->mode)) return -1;
        i += 2048;
        len -= 2048;
    }
    if (len && sub_0000(kd, data + i, len, c->crypted, &c->unkn, c->mode)) return -1;
    return 0;
}

int savecrypt_mode_of_params(uint8_t params0) {
    switch (params0) { case 0: return 0; case 0x01: return 1; case 0x21: return 3; case 0x41: return 5; default: return 1; }
}

int savecrypt_decrypt(int mode, uint8_t *data, int *len, const uint8_t *gamekey, const uint8_t *expected_hash) {
    if (mode == 2 || mode == 4 || mode == 6) return -10;
    int total = *len;
    if (total <= 16 || (total & 15)) return -1;
    int body = total - 16;
    Mac m;
    Cipher c;
    mac_init(&m, mode);
    c.mode = mode;
    c.unkn = 1;
    memcpy(c.crypted, data, 16);
    if (gamekey) memxor(c.crypted, gamekey, 16);
    if (mac_update(&m, data, 16) || mac_update(&m, data + 16, body)) return -2;
    if (cipher_update(&c, data + 16, body)) return -3;
    if (expected_hash) {
        uint8_t h[16];
        if (mac_final(&m, h, gamekey)) return -4;
        if (memcmp(h, expected_hash, 16)) return -5;
    }
    memmove(data, data + 16, (size_t)body);
    *len = body;
    return 0;
}
