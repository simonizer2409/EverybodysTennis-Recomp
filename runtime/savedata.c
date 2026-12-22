// sceUtilitySavedata: saves live in <exe>\memstick\PSP\SAVEDATA\<gameName><saveName>\.
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "hle.h"
#include "log.h"
#include "savecrypt.h"

enum {
    SD_RESULT = 0x1C, SD_MODE = 0x30, SD_GAMENAME = 0x3C, SD_SAVENAME = 0x4C, SD_NAMELIST = 0x60, SD_FILENAME = 0x64,
    SD_DATABUF = 0x74, SD_DATABUFSIZE = 0x78, SD_DATASIZE = 0x7C, SD_SFO = 0x80, SD_ICON0 = 0x584, SD_ICON1 = 0x594,
    SD_PIC1 = 0x5A4, SD_SND0 = 0x5B4, SD_MSFREE = 0x5D0, SD_MSDATA = 0x5D4, SD_UTILDATA = 0x5D8,
};
#define ERR_NO_DATA 0x80110307
#define ERR_SIZES_NO_DATA 0x801103C7
#define ERR_RW_NO_DATA 0x80110327

static int g_status;   // 0 none, 2 running, 3 finished, 4 shutdown
static uint32_t g_param;
void ps2char_saveload(uint32_t buf, uint32_t size, const char *dir);  // ps2char.c: Jun's own loyalty
void ps2char_save(uint32_t buf, uint32_t size, const char *dir);

static void cstr(uint32_t a, char *out, int max) {
    int i = 0;
    for (; i < max - 1; i++) { char ch = (char)RD8(a + i); if (!ch) break; out[i] = ch; }
    out[i] = 0;
}

static void save_dir(uint32_t p, const char *savename, char *out, size_t n) {
    char game[16];
    cstr(p + SD_GAMENAME, game, sizeof(game));
    snprintf(out, n, "%s\\%s\\PSP\\SAVEDATA\\%s%s", io_root(), io_memstick(), game, savename);
}

static int file_exists(const char *path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

static int64_t file_size(const char *path) {
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa)) return -1;
    return ((int64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
}

static int write_file(const char *path, uint32_t addr, uint32_t size) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    if (size) fwrite(ADDR(addr), 1, size, f);
    fclose(f);
    return 1;
}

static int64_t read_file(const char *path, uint32_t addr, uint32_t max) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(ADDR(addr), 1, max, f);
    fclose(f);
    return (int64_t)n;
}

static void write_extra(const char *dir, const char *name, uint32_t fdata) {
    uint32_t buf = RD32(fdata), size = RD32(fdata + 8);
    if (!buf || !size) return;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\%s", dir, name);
    write_file(path, buf, size);
}

static uint32_t dir_usage_kb(const char *dir) {
    char pat[MAX_PATH];
    snprintf(pat, sizeof(pat), "%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    uint64_t total = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            total += ((((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow) + 0x7FFF) & ~0x7FFFull;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return (uint32_t)((total + 1023) / 1024);
}

static void put_kb_str(uint32_t a, uint32_t kb) {
    char s[8];
    snprintf(s, sizeof(s), "%u KB", kb);
    for (int i = 0; i < 8; i++) WR8(a + i, i < (int)strlen(s) ? s[i] : 0);
}

// ---------------------------------------------------------------- saves from a real PSP / PPSSPP
// A save folder copied from a PSP or PPSSPP has PARAM.SFO and an encrypted DATA0.BIN (and no sfo.bin
// of our own). When the game loads it, it is decrypted with the key the game passes (param +0x5DC),
// checked against the hash in SAVEDATA_FILE_LIST and converted to our format once: plain DATA0.BIN +
// sfo.bin; the originals are kept as DATA0.BIN.psp and PARAM.SFO.psp.

static uint8_t *load_host(const char *path, int *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 ? malloc((size_t)n + 16) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    *len = (int)n;
    return b;
}

// PARAM.SFO value by key: pointer into sfo and its length, or NULL
static const uint8_t *sfo_get(const uint8_t *sfo, int size, const char *key, int *len) {
    if (size < 20 || memcmp(sfo, "\0PSF", 4)) return NULL;
    uint32_t kt, dt, n;
    memcpy(&kt, sfo + 8, 4); memcpy(&dt, sfo + 12, 4); memcpy(&n, sfo + 16, 4);
    for (uint32_t i = 0; i < n && 20 + 16 * i + 16 <= (uint32_t)size; i++) {
        const uint8_t *e = sfo + 20 + 16 * i;
        uint16_t ko; uint32_t ln, off;
        memcpy(&ko, e, 2); memcpy(&ln, e + 4, 4); memcpy(&off, e + 12, 4);
        if (kt + ko >= (uint32_t)size || dt + off + ln > (uint32_t)size) continue;
        if (!strcmp((const char *)sfo + kt + ko, key)) { *len = (int)ln; return sfo + dt + off; }
    }
    return NULL;
}

static void sfo_str(const uint8_t *sfo, int size, const char *key, uint32_t dst, int max) {
    int len = 0;
    const uint8_t *v = sfo_get(sfo, size, key, &len);
    for (int i = 0; i < max; i++) WR8(dst + i, (v && i < len && i < max - 1) ? v[i] : 0);
}

static uint32_t import_psp_save(uint32_t p, const char *dir, const char *fname) {
    char path[MAX_PATH], psfo[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\%s", dir, fname);
    snprintf(psfo, sizeof(psfo), "%s\\PARAM.SFO", dir);
    int slen = 0, dlen = 0;
    uint8_t *sfo = load_host(psfo, &slen), *data = load_host(path, &dlen);
    if (!sfo || !data) { free(sfo); free(data); return ERR_NO_DATA; }
    int plen = 0, flen = 0;
    const uint8_t *params = sfo_get(sfo, slen, "SAVEDATA_PARAMS", &plen);
    const uint8_t *files = sfo_get(sfo, slen, "SAVEDATA_FILE_LIST", &flen);
    int mode = params && plen ? savecrypt_mode_of_params(params[0]) : 0;
    const uint8_t *hash = NULL;
    for (int i = 0; files && (i + 1) * 32 <= flen; i++)  // entries: name[13], hash[16], pad[3]
        if (!strncmp((const char *)files + i * 32, fname, 13)) { hash = files + i * 32 + 13; break; }
    uint8_t key[16];
    int haskey = 0;
    if (RD32(p) >= 0x5EC) {
        for (int i = 0; i < 16; i++) { key[i] = (uint8_t)RD8(p + 0x5DC + i); haskey |= key[i]; }
    }
    int len = dlen, res = 0;
    if (mode) {
        res = savecrypt_decrypt(mode, data, &len, haskey ? key : NULL, hash);
        if (res == -5) {  // hash does not match: decrypt anyway and say so
            log_msg("Savedata import: file hash differs, loading anyway");
            len = dlen;
            res = savecrypt_decrypt(mode, data, &len, haskey ? key : NULL, NULL);
        }
    }
    if (res) {
        log_msg("Savedata import: cannot decrypt %s (mode %d, error %d)", path, mode, res);
        free(sfo); free(data);
        return ERR_NO_DATA;
    }
    log_msg("Savedata import: %s from a PSP/PPSSPP save (mode %d, %d bytes)", fname, mode, len);
    // to the game
    uint32_t bufsize = RD32(p + SD_DATABUFSIZE), n = (uint32_t)len < bufsize ? (uint32_t)len : bufsize;
    memcpy(ADDR(RD32(p + SD_DATABUF)), data, n);
    WR32(p + SD_DATASIZE, n);
    sfo_str(sfo, slen, "TITLE", p + SD_SFO, 0x80);
    sfo_str(sfo, slen, "SAVEDATA_TITLE", p + SD_SFO + 0x80, 0x80);
    sfo_str(sfo, slen, "SAVEDATA_DETAIL", p + SD_SFO + 0x100, 0x400);
    int pl = 0;
    const uint8_t *par = sfo_get(sfo, slen, "PARENTAL_LEVEL", &pl);
    WR8(p + SD_SFO + 0x500, par && pl ? par[0] : 0);
    // convert once: keep the originals, write ours
    char bak[MAX_PATH], info[MAX_PATH];
    snprintf(bak, sizeof(bak), "%s.psp", path);
    MoveFileExA(path, bak, MOVEFILE_REPLACE_EXISTING);
    snprintf(bak, sizeof(bak), "%s.psp", psfo);
    MoveFileExA(psfo, bak, MOVEFILE_REPLACE_EXISTING);
    FILE *f = fopen(path, "wb");
    if (f) { fwrite(data, 1, (size_t)len, f); fclose(f); }
    snprintf(info, sizeof(info), "%s\\sfo.bin", dir);
    write_file(info, p + SD_SFO, 0x504);
    free(sfo);
    free(data);
    return 0;
}

// resolve the save name (list modes pick the first existing / first entry)
static void pick_savename(uint32_t p, int mode, char *out) {
    cstr(p + SD_SAVENAME, out, 20);
    uint32_t list = RD32(p + SD_NAMELIST);
    if ((mode == 4 || mode == 5 || mode == 6 || mode == 11) && list && !out[0]) {
        char dir[MAX_PATH], cand[20];
        for (int i = 0; i < 64; i++) {
            cstr(list + i * 20, cand, 20);
            if (!cand[0]) break;
            save_dir(p, cand, dir, sizeof(dir));
            if (mode == 5 || file_exists(dir)) { strcpy(out, cand); return; }
        }
    }
}

static uint32_t do_savedata(uint32_t p) {
    int mode = (int)RD32(p + SD_MODE);
    char savename[24], fname[16], dir[MAX_PATH], path[MAX_PATH];
    pick_savename(p, mode, savename);
    cstr(p + SD_FILENAME, fname, sizeof(fname));
    save_dir(p, savename, dir, sizeof(dir));
    snprintf(path, sizeof(path), "%s\\%s", dir, fname);
    log_msg("Savedata mode %d '%s' file '%s'", mode, dir, fname);
    if (g_debug) {  // param size, encryption key (+0x5DC) and secure version (+0x5EC)
        uint32_t size = RD32(p);
        char k[40] = "";
        if (size >= 0x5F0) for (int i = 0; i < 16; i++) snprintf(k + 2 * i, 3, "%02X", RD8(p + 0x5DC + i));
        log_msg("Savedata param size %u key %s secure %u", size, k, size >= 0x5F0 ? RD32(p + 0x5EC) : 0);
    }
    switch (mode) {
    case 0: case 2: case 4: case 15: case 16: {  // load
        if (!file_exists(path)) return mode >= 15 ? ERR_RW_NO_DATA : ERR_NO_DATA;
        {
            char own[MAX_PATH], psfo[MAX_PATH];
            snprintf(own, sizeof(own), "%s\\sfo.bin", dir);
            snprintf(psfo, sizeof(psfo), "%s\\PARAM.SFO", dir);
            if (!file_exists(own) && file_exists(psfo)) {
                uint32_t r = import_psp_save(p, dir, fname);
                if (!r) ps2char_saveload(RD32(p + SD_DATABUF), RD32(p + SD_DATASIZE), dir);
                return r;
            }
        }
        int64_t n = read_file(path, RD32(p + SD_DATABUF), RD32(p + SD_DATABUFSIZE));
        WR32(p + SD_DATASIZE, (uint32_t)(n < 0 ? 0 : n));
        if (n > 0) ps2char_saveload(RD32(p + SD_DATABUF), (uint32_t)n, dir);
        char info[MAX_PATH];
        snprintf(info, sizeof(info), "%s\\sfo.bin", dir);
        read_file(info, p + SD_SFO, 0x504);
        return 0;
    }
    case 1: case 3: case 5: case 13: case 14: case 17: case 18: {  // save
        CreateDirectoryA(dir, NULL);
        if (fname[0]) ps2char_save(RD32(p + SD_DATABUF), RD32(p + SD_DATASIZE), dir);  // Amorette's own loyalty in the save
        if (fname[0]) write_file(path, RD32(p + SD_DATABUF), RD32(p + SD_DATASIZE));
        char info[MAX_PATH];
        snprintf(info, sizeof(info), "%s\\sfo.bin", dir);
        write_file(info, p + SD_SFO, 0x504);
        write_extra(dir, "ICON0.PNG", p + SD_ICON0);
        write_extra(dir, "ICON1.PMF", p + SD_ICON1);
        write_extra(dir, "PIC1.PNG", p + SD_PIC1);
        write_extra(dir, "SND0.AT3", p + SD_SND0);
        return 0;
    }
    case 6: case 7: case 19: case 20: case 21: {  // delete
        if (!file_exists(dir)) return ERR_NO_DATA;
        char pat[MAX_PATH];
        snprintf(pat, sizeof(pat), "%s\\*", dir);
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                char f[MAX_PATH];
                snprintf(f, sizeof(f), "%s\\%s", dir, fd.cFileName);
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileA(f);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        RemoveDirectoryA(dir);
        return 0;
    }
    case 8: {  // sizes
        uint32_t result = 0;
        uint32_t msfree = RD32(p + SD_MSFREE), msdata = RD32(p + SD_MSDATA), util = RD32(p + SD_UTILDATA);
        if (msfree) {
            WR32(msfree + 0, 0x8000);         // cluster size
            WR32(msfree + 4, 0x8000);         // free clusters (1 GB)
            WR32(msfree + 8, 0x100000);       // free KB
            put_kb_str(msfree + 12, 0x100000);
        }
        if (msdata) {
            char game[16], sname[24], d2[MAX_PATH];
            cstr(msdata, game, 13);
            cstr(msdata + 16, sname, 20);
            snprintf(d2, sizeof(d2), "%s\\%s\\PSP\\SAVEDATA\\%s%s", io_root(), io_memstick(), game, sname);
            if (file_exists(d2)) {
                uint32_t kb = dir_usage_kb(d2);
                WR32(msdata + 36, (kb + 31) / 32);
                WR32(msdata + 40, kb);
                put_kb_str(msdata + 44, kb);
                WR32(msdata + 52, kb);
                put_kb_str(msdata + 56, kb);
            } else {
                for (int i = 36; i < 64; i++) WR8(msdata + i, 0);
                result = ERR_SIZES_NO_DATA;
            }
        }
        if (util) {
            uint32_t need = (RD32(p + SD_DATASIZE) + RD32(p + SD_ICON0 + 8) + RD32(p + SD_PIC1 + 8) + 0x1000 + 0x7FFF) & ~0x7FFFu;
            uint32_t kb = need / 1024;
            WR32(util + 0, need / 0x8000);
            WR32(util + 4, kb);
            put_kb_str(util + 8, kb);
            WR32(util + 16, kb);
            put_kb_str(util + 20, kb);
        }
        return result;
    }
    case 11: case 12: case 22: {  // list / files / getsize
        return file_exists(dir) ? 0 : ERR_NO_DATA;
    }
    }
    log_msg("Savedata: unhandled mode %d", mode);
    return 0;
}

static void sceUtilitySavedataInitStart(Ctx *c) {
    g_param = A0;
    WR32(g_param + SD_RESULT, do_savedata(g_param));
    g_status = 1;
    RET(0);
}
static void sceUtilitySavedataUpdate(Ctx *c) { if (g_status == 2) g_status = 3; RET(0); }
static void sceUtilitySavedataShutdownStart(Ctx *c) { g_status = 4; RET(0); }
static void sceUtilitySavedataGetStatus(Ctx *c) {
    int s = g_status;
    RET(s);
    if (s == 1) g_status = 2;
    else if (s == 2) g_status = 3;
    else if (s == 4) g_status = 0;
}

void savedata_register(void) {
    static const HleReg regs[] = {
        { 0x50C4CD57, sceUtilitySavedataInitStart }, { 0xD4B95FFB, sceUtilitySavedataUpdate },
        { 0x9790B33C, sceUtilitySavedataShutdownStart }, { 0x8874DBE0, sceUtilitySavedataGetStatus },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
