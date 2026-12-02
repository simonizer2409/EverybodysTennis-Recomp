// Test: disctest <game.iso> <out.elf> -> extracts and decrypts the program, prints disc ID and SHA-256
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "disc.h"

int wmain(int argc, wchar_t **argv) {
    if (argc < 3) { fprintf(stderr, "usage: disctest game.iso out.elf\n"); return 2; }
    uint32_t n = 0;
    uint8_t *sfo = iso_read_file(argv[1], "PSP_GAME/PARAM.SFO", &n);
    char id[16] = "?";
    if (sfo) sfo_disc_id(sfo, n, id, sizeof(id));
    printf("disc id: %s\n", id);
    uint8_t *eb = iso_read_file(argv[1], "PSP_GAME/SYSDIR/EBOOT.BIN", &n);
    if (!eb) { printf("EBOOT.BIN not found\n"); return 1; }
    int err;
    uint32_t elfsize;
    uint8_t *elf = eboot_decrypt(eb, n, &elfsize, &err);
    if (!elf) { printf("decrypt failed: %d\n", err); return 1; }
    char h[65];
    sha256_hex(elf, elfsize, h);
    printf("ELF %u bytes, sha256 %s\n", elfsize, h);
    FILE *f = _wfopen(argv[2], L"wb");
    if (f) { fwrite(elf, 1, elfsize, f); fclose(f); }
    return 0;
}
