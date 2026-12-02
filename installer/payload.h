#pragma once
// Files appended to Setup.exe: [setup program][file data...][index][footer]
// footer (32 bytes): "ETRPAK01", u64 payload start (= size of the bare setup program), u64 index offset, u64 index size
// index: u32 count, then per file: u16 path length, path (UTF-8, '\\'), u64 offset, u64 stored size,
//        u64 original size, u32 method (0 stored, 1 LZMS via the Windows Compression API)
#include <stdint.h>
#include <wchar.h>

#define PAK_MAGIC "ETRPAK01"

typedef struct {
    char path[260];
    uint64_t offset, stored, size;
    uint32_t method;
} PakEntry;

typedef struct {
    void *file;            // HANDLE of the setup program
    uint64_t start;        // size of the bare setup program (for the uninstaller copy)
    uint32_t count;
    PakEntry *e;
} Pak;

int pak_open(Pak *p, const wchar_t *exe);  // 0 if there is no payload
void pak_close(Pak *p);
// writes one file below dir (creating folders); returns 0 on failure
int pak_extract(Pak *p, const PakEntry *e, const wchar_t *dir);
