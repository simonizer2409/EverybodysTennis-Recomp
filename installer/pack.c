// Release tool: pack <folder> <setup.exe> <out.exe>
// Appends every file below <folder> (LZMS-compressed) to a copy of the bare setup program.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <compressapi.h>
#include "payload.h"

static FILE *g_out;
static uint8_t *g_index;
static size_t g_ilen, g_icap;
static uint32_t g_count;
static uint64_t g_total_in, g_total_out;

static void ix_put(const void *d, size_t n) {
    if (g_ilen + n > g_icap) { g_icap = (g_icap + n) * 2; g_index = realloc(g_index, g_icap); }
    memcpy(g_index + g_ilen, d, n);
    g_ilen += n;
}

static uint8_t *read_all(const wchar_t *path, size_t *n) {
    FILE *f = _wfopen(path, L"rb");
    if (!f) return NULL;
    _fseeki64(f, 0, SEEK_END);
    *n = (size_t)_ftelli64(f);
    _fseeki64(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n ? *n : 1);
    if (b && fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

static int add_file(const wchar_t *full, const wchar_t *rel) {
    size_t n;
    uint8_t *data = read_all(full, &n);
    if (!data) { fwprintf(stderr, L"cannot read %ls\n", full); return 0; }
    uint32_t method = 0;
    uint8_t *store = data;
    size_t stored = n;
    if (n > 64) {
        COMPRESSOR_HANDLE c = NULL;
        SIZE_T cap = n + n / 8 + 65536, got = 0;
        uint8_t *buf = malloc(cap);
        if (buf && CreateCompressor(COMPRESS_ALGORITHM_LZMS, NULL, &c) && Compress(c, data, n, buf, cap, &got) && got < n) {
            method = 1; store = buf; stored = got;
        } else free(buf);
        if (c) CloseCompressor(c);
    }
    uint64_t off = (uint64_t)_ftelli64(g_out);
    fwrite(store, 1, stored, g_out);
    char path[260];
    int pl = WideCharToMultiByte(CP_UTF8, 0, rel, -1, path, sizeof(path), NULL, NULL) - 1;
    uint16_t l16 = (uint16_t)pl;
    uint64_t st = stored, sz = n;
    ix_put(&l16, 2); ix_put(path, (size_t)pl); ix_put(&off, 8); ix_put(&st, 8); ix_put(&sz, 8); ix_put(&method, 4);
    g_count++;
    g_total_in += n;
    g_total_out += stored;
    if (store != data) free(store);
    free(data);
    return 1;
}

static int walk(const wchar_t *base, const wchar_t *rel) {
    wchar_t pat[1024];
    swprintf(pat, 1024, L"%ls%ls%ls\\*", base, rel[0] ? L"\\" : L"", rel);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 1;
    int ok = 1;
    do {
        if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
        wchar_t r[1024], full[1024];
        swprintf(r, 1024, L"%ls%ls%ls", rel, rel[0] ? L"\\" : L"", fd.cFileName);
        swprintf(full, 1024, L"%ls\\%ls", base, r);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok &= walk(base, r);
        else ok &= add_file(full, r);
    } while (ok && FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

int wmain(int argc, wchar_t **argv) {
    if (argc < 4) { fprintf(stderr, "usage: pack <folder> <setup.exe> <out.exe>\n"); return 2; }
    size_t n;
    uint8_t *stub = read_all(argv[2], &n);
    if (!stub) { fprintf(stderr, "cannot read setup program\n"); return 1; }
    g_out = _wfopen(argv[3], L"wb");
    if (!g_out) { fprintf(stderr, "cannot write output\n"); return 1; }
    fwrite(stub, 1, n, g_out);
    uint32_t zero = 0;
    ix_put(&zero, 4);
    if (!walk(argv[1], L"")) return 1;
    memcpy(g_index, &g_count, 4);
    uint64_t ioff = (uint64_t)_ftelli64(g_out), isz = g_ilen, start = n;
    fwrite(g_index, 1, g_ilen, g_out);
    fwrite(PAK_MAGIC, 1, 8, g_out);
    fwrite(&start, 8, 1, g_out); fwrite(&ioff, 8, 1, g_out); fwrite(&isz, 8, 1, g_out);
    fclose(g_out);
    printf("%u files, %.1f MB -> %.1f MB\n", g_count, g_total_in / 1048576.0, g_total_out / 1048576.0);
    return 0;
}
