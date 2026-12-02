// Reading the files appended to Setup.exe (format in payload.h).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <compressapi.h>
#include "payload.h"

static int rd(HANDLE f, uint64_t off, void *buf, DWORD n) {
    LARGE_INTEGER li;
    li.QuadPart = (LONGLONG)off;
    DWORD got = 0;
    return SetFilePointerEx(f, li, NULL, FILE_BEGIN) && ReadFile(f, buf, n, &got, NULL) && got == n;
}

int pak_open(Pak *p, const wchar_t *exe) {
    memset(p, 0, sizeof(*p));
    HANDLE f = CreateFileW(exe, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER size;
    uint8_t foot[32];
    if (!GetFileSizeEx(f, &size) || size.QuadPart < 64 || !rd(f, (uint64_t)size.QuadPart - 32, foot, 32) ||
        memcmp(foot, PAK_MAGIC, 8)) { CloseHandle(f); return 0; }
    uint64_t ioff, isize;
    memcpy(&p->start, foot + 8, 8);
    memcpy(&ioff, foot + 16, 8);
    memcpy(&isize, foot + 24, 8);
    uint8_t *ix = malloc(isize ? isize : 1);
    if (!ix || isize > 16u << 20 || !rd(f, ioff, ix, (DWORD)isize)) { free(ix); CloseHandle(f); return 0; }
    memcpy(&p->count, ix, 4);
    p->e = calloc(p->count ? p->count : 1, sizeof(PakEntry));
    size_t o = 4;
    for (uint32_t i = 0; i < p->count; i++) {
        uint16_t pl;
        if (o + 2 > isize) break;
        memcpy(&pl, ix + o, 2); o += 2;
        if (pl >= sizeof(p->e[i].path) || o + pl + 28 > isize) break;
        memcpy(p->e[i].path, ix + o, pl); o += pl;
        memcpy(&p->e[i].offset, ix + o, 8); memcpy(&p->e[i].stored, ix + o + 8, 8);
        memcpy(&p->e[i].size, ix + o + 16, 8); memcpy(&p->e[i].method, ix + o + 24, 4);
        o += 28;
    }
    free(ix);
    p->file = f;
    return 1;
}

void pak_close(Pak *p) {
    if (p->file) CloseHandle(p->file);
    free(p->e);
    memset(p, 0, sizeof(*p));
}

static void make_dirs(wchar_t *path) {  // creates all parent folders of a file path
    for (wchar_t *s = path + 3; *s; s++)
        if (*s == L'\\') { *s = 0; CreateDirectoryW(path, NULL); *s = L'\\'; }
}

int pak_extract(Pak *p, const PakEntry *e, const wchar_t *dir) {
    wchar_t rel[260], out[1024];
    MultiByteToWideChar(CP_UTF8, 0, e->path, -1, rel, 260);
    swprintf(out, 1024, L"%ls\\%ls", dir, rel);
    make_dirs(out);
    uint8_t *in = malloc(e->stored ? e->stored : 1);
    if (!in || !rd(p->file, e->offset, in, (DWORD)e->stored)) { free(in); return 0; }
    uint8_t *data = in;
    if (e->method == 1) {
        data = malloc(e->size ? e->size : 1);
        DECOMPRESSOR_HANDLE d = NULL;
        SIZE_T got = 0;
        int ok = data && CreateDecompressor(COMPRESS_ALGORITHM_LZMS, NULL, &d) &&
                 Decompress(d, in, (SIZE_T)e->stored, data, (SIZE_T)e->size, &got) && got == e->size;
        if (d) CloseDecompressor(d);
        free(in);
        if (!ok) { free(data); return 0; }
    }
    HANDLE f = CreateFileW(out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD put = 0;
    int ok = f != INVALID_HANDLE_VALUE && WriteFile(f, data, (DWORD)e->size, &put, NULL) && put == e->size;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    free(data);
    return ok;
}
