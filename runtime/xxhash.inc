// The checksums XXH32 and XXH64 (algorithm by Yann Collet), as in the file names of PPSSPP's texture packs (texpack.inc).
// Included by render.c.

static inline uint32_t xx_r32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline uint64_t xx_r64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static inline uint32_t xx_rot32(uint32_t v, int n) { return v << n | v >> (32 - n); }
static inline uint64_t xx_rot64(uint64_t v, int n) { return v << n | v >> (64 - n); }

static uint32_t xxh32(const uint8_t *p, size_t n, uint32_t seed) {
    const uint32_t A = 0x9E3779B1u, B = 0x85EBCA77u, C = 0xC2B2AE3Du, D = 0x27D4EB2Fu, E = 0x165667B1u;
    uint32_t h = seed + E;
    size_t left = n;
    if (n >= 16) {
        uint32_t v[4] = { seed + A + B, seed + B, seed, seed - A };
        for (; left >= 16; left -= 16)
            for (int k = 0; k < 4; k++, p += 4) v[k] = xx_rot32(v[k] + xx_r32(p) * B, 13) * A;
        h = xx_rot32(v[0], 1) + xx_rot32(v[1], 7) + xx_rot32(v[2], 12) + xx_rot32(v[3], 18);
    }
    h += (uint32_t)n;
    for (; left >= 4; left -= 4, p += 4) h = xx_rot32(h + xx_r32(p) * C, 17) * D;
    for (; left; left--, p++) h = xx_rot32(h + *p * E, 11) * A;
    h = (h ^ h >> 15) * B;
    h = (h ^ h >> 13) * C;
    return h ^ h >> 16;
}
static uint64_t xxh64(const uint8_t *p, size_t n, uint64_t seed) {
    const uint64_t A = 0x9E3779B185EBCA87u, B = 0xC2B2AE3D27D4EB4Fu, C = 0x165667B19E3779F9u, D = 0x85EBCA77C2B2AE63u, E = 0x27D4EB2F165667C5u;
    uint64_t h = seed + E;
    size_t left = n;
    if (n >= 32) {
        uint64_t v[4] = { seed + A + B, seed + B, seed, seed - A };
        for (; left >= 32; left -= 32)
            for (int k = 0; k < 4; k++, p += 8) v[k] = xx_rot64(v[k] + xx_r64(p) * B, 31) * A;
        h = xx_rot64(v[0], 1) + xx_rot64(v[1], 7) + xx_rot64(v[2], 12) + xx_rot64(v[3], 18);
        for (int k = 0; k < 4; k++) h = (h ^ xx_rot64(v[k] * B, 31) * A) * A + D;
    }
    h += n;
    for (; left >= 8; left -= 8, p += 8) h = xx_rot64(h ^ xx_rot64(xx_r64(p) * B, 31) * A, 27) * A + D;
    if (left >= 4) { h = xx_rot64(h ^ xx_r32(p) * A, 23) * B + C; left -= 4; p += 4; }
    for (; left; left--, p++) h = xx_rot64(h ^ *p * E, 11) * A;
    h = (h ^ h >> 33) * B;
    h = (h ^ h >> 29) * C;
    return h ^ h >> 32;
}