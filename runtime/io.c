// IoFileMgrForUser: disc0:/umd0:/umd1: are served from the game's ISO image (files, LBN windows and the
// raw block device); ms0:/host0: map to a local memory-stick folder next to the executable.
#include <ctype.h>
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "hle.h"
#include "log.h"

enum { FD_FREE = 0, FD_HOST, FD_ISO, FD_BLOCK, FD_DIR_HOST, FD_DIR_ISO };

typedef struct { char name[128]; uint32_t lba, size; int isdir; } IsoEnt;

#define MAX_FDS 64
typedef struct {
    int type;
    int closing;          // CloseAsync issued, freed on result collection
    FILE *f;
    uint32_t lba;         // FD_ISO: first sector
    int64_t size;         // FD_ISO: byte size
    int64_t pos;          // bytes (FD_BLOCK: sectors)
    int64_t async_result;
    int async_pending;
    char path[256];
    HANDLE find;
    WIN32_FIND_DATAA fd;
    int find_first;
    IsoEnt *ents;
    int nents, cur;
} Fd;

static Fd g_fds[MAX_FDS];
static char g_root[MAX_PATH];
static char g_cwd[256] = "disc0:/PSP_GAME/USRDIR";
static FILE *g_iso;
static int64_t g_iso_size;
static uint32_t g_root_lba, g_root_size;
static CRITICAL_SECTION g_iso_cs;

const char *io_root(void) { return g_root; }
const char *io_memstick(void) { return "memstick"; }

static void iso_read(int64_t off, void *dst, uint32_t len) {
    EnterCriticalSection(&g_iso_cs);
    _fseeki64(g_iso, off, SEEK_SET);
    size_t n = fread(dst, 1, len, g_iso);
    if (n < len) memset((uint8_t *)dst + n, 0, len - n);
    LeaveCriticalSection(&g_iso_cs);
}

void io_init(const char *root) {
    strncpy(g_root, root, sizeof(g_root) - 1);
    InitializeCriticalSection(&g_iso_cs);
    char p[MAX_PATH];
    snprintf(p, sizeof(p), "%s\\data\\disc.iso", g_root);
    g_iso = fopen(p, "rb");
    if (!g_iso) fatal("cannot open %s", p);
    _fseeki64(g_iso, 0, SEEK_END);
    g_iso_size = _ftelli64(g_iso);
    uint8_t pvd[2048];
    iso_read(16 * 2048, pvd, 2048);
    if (memcmp(pvd + 1, "CD001", 5)) fatal("disc.iso: no ISO9660 volume descriptor");
    memcpy(&g_root_lba, pvd + 156 + 2, 4);
    memcpy(&g_root_size, pvd + 156 + 10, 4);
    const char *dirs[] = { "", "\\PSP", "\\PSP\\SAVEDATA", "\\PSP\\GAME" };
    for (int i = 0; i < 4; i++) { snprintf(p, sizeof(p), "%s\\%s%s", g_root, io_memstick(), dirs[i]); _mkdir(p); }
}

// list an ISO directory; returns malloc'd array
static IsoEnt *iso_list(uint32_t lba, uint32_t size, int *count) {
    uint8_t *buf = malloc(size);
    iso_read((int64_t)lba * 2048, buf, size);
    int cap = 64, n = 0;
    IsoEnt *e = malloc(sizeof(IsoEnt) * cap);
    uint32_t i = 0;
    while (i < size) {
        uint8_t len = buf[i];
        if (len == 0) { i = (i / 2048 + 1) * 2048; continue; }
        uint8_t nl = buf[i + 32];
        const char *nm = (const char *)buf + i + 33;
        if (!(nl == 1 && (nm[0] == 0 || nm[0] == 1))) {
            if (n == cap) { cap *= 2; e = realloc(e, sizeof(IsoEnt) * cap); }
            int k = 0;
            for (; k < nl && k < 127 && nm[k] != ';'; k++) e[n].name[k] = nm[k];
            e[n].name[k] = 0;
            memcpy(&e[n].lba, buf + i + 2, 4);
            memcpy(&e[n].size, buf + i + 10, 4);
            e[n].isdir = (buf[i + 25] & 2) != 0;
            n++;
        }
        i += len;
    }
    free(buf);
    *count = n;
    return e;
}

static int iso_lookup(const char *path, uint32_t *lba, uint32_t *size, int *isdir) {
    uint32_t cl = g_root_lba, cs = g_root_size;
    int cd = 1;
    char part[128];
    const char *p = path;
    while (*p) {
        while (*p == '/') p++;
        if (!*p) break;
        int k = 0;
        while (*p && *p != '/' && k < 127) part[k++] = *p++;
        part[k] = 0;
        if (!strcmp(part, ".")) continue;
        if (!cd) return 0;
        int n;
        IsoEnt *e = iso_list(cl, cs, &n);
        int found = 0;
        for (int i = 0; i < n; i++)
            if (!_stricmp(e[i].name, part)) { cl = e[i].lba; cs = e[i].size; cd = e[i].isdir; found = 1; break; }
        free(e);
        if (!found) return 0;
    }
    *lba = cl; *size = cs; *isdir = cd;
    return 1;
}

// Find a disc file whose first `n` bytes equal `hdr` (used to identify streamed ATRAC files).
// Only .sgb/.at3/.oma files are considered. Returns a malloc'd copy of the whole file or NULL.
static int match_dir(uint32_t lba, uint32_t size, const uint8_t *hdr, size_t n, uint32_t *flba, uint32_t *fsize, int depth) {
    if (depth > 8) return 0;
    int cnt;
    IsoEnt *e = iso_list(lba, size, &cnt);
    int found = 0;
    for (int i = 0; i < cnt && !found; i++) {
        if (e[i].isdir) { found = match_dir(e[i].lba, e[i].size, hdr, n, flba, fsize, depth + 1); continue; }
        const char *dot = strrchr(e[i].name, '.');
        if (!dot || (_stricmp(dot, ".sgb") && _stricmp(dot, ".at3") && _stricmp(dot, ".oma"))) continue;
        if (e[i].size < n) continue;
        uint8_t tmp[512];
        iso_read((int64_t)e[i].lba * 2048, tmp, (uint32_t)n);
        if (!memcmp(tmp, hdr, n)) { *flba = e[i].lba; *fsize = e[i].size; found = 1; }
    }
    free(e);
    return found;
}

uint8_t *io_load_disc_file_by_header(const uint8_t *hdr, size_t n, uint32_t *size_out) {
    uint32_t lba, size;
    if (n > 512) n = 512;
    if (!match_dir(g_root_lba, g_root_size, hdr, n, &lba, &size, 0)) return NULL;
    uint8_t *buf = malloc(size);
    iso_read((int64_t)lba * 2048, buf, size);
    *size_out = size;
    return buf;
}

typedef struct { int kind; char rest[256]; char host[MAX_PATH]; } PathInfo;  // kind 1 disc, 2 memstick
static int map_path(const char *in, PathInfo *pi);

// load a whole disc file by its PSP path (used by the PSMF player)
uint8_t *io_load_disc_path(const char *psp_path, uint32_t *size_out) {
    PathInfo pi;
    if (map_path(psp_path, &pi) != 1) return NULL;
    uint32_t lba, size;
    int isdir;
    if (!iso_lookup(pi.rest, &lba, &size, &isdir) || isdir) return NULL;
    uint8_t *buf = malloc(size);
    if (!buf) return NULL;
    iso_read((int64_t)lba * 2048, buf, size);
    *size_out = size;
    return buf;
}

static int map_path(const char *in, PathInfo *pi) {
    char full[512];
    if (!strchr(in, ':')) {
        if (in[0] == '/') snprintf(full, sizeof(full), "%.*s%s", (int)(strchr(g_cwd, ':') - g_cwd + 1), g_cwd, in);
        else snprintf(full, sizeof(full), "%s/%s", g_cwd, in);
    } else snprintf(full, sizeof(full), "%s", in);
    char dev[16] = { 0 };
    const char *colon = strchr(full, ':');
    size_t dl = (size_t)(colon - full);
    if (dl >= sizeof(dev)) return 0;
    for (size_t i = 0; i < dl; i++) dev[i] = (char)tolower((unsigned char)full[i]);
    const char *rest = colon + 1;
    while (*rest == '/') rest++;
    if (!strncmp(dev, "disc", 4) || !strncmp(dev, "umd", 3)) pi->kind = 1;
    else if (!strncmp(dev, "ms", 2) || !strncmp(dev, "fatms", 5) || !strncmp(dev, "host", 4)) pi->kind = 2;
    else return 0;
    snprintf(pi->rest, sizeof(pi->rest), "%s", rest);
    size_t n = strlen(pi->rest);
    while (n && pi->rest[n - 1] == '/') pi->rest[--n] = 0;
    snprintf(pi->host, sizeof(pi->host), "%s\\%s\\%s", g_root, io_memstick(), pi->rest);
    for (char *p = pi->host; *p; p++) if (*p == '/') *p = '\\';
    n = strlen(pi->host);
    while (n && pi->host[n - 1] == '\\') pi->host[--n] = 0;
    return pi->kind;
}

static int alloc_fd(int type) {
    for (int i = 3; i < MAX_FDS; i++)
        if (g_fds[i].type == FD_FREE) { memset(&g_fds[i], 0, sizeof(Fd)); g_fds[i].type = type; return i; }
    return -1;
}
static Fd *get_fd(int fd) { return (fd >= 0 && fd < MAX_FDS && g_fds[fd].type) ? &g_fds[fd] : NULL; }

static int64_t do_open(const char *path, uint32_t flags) {
    PathInfo pi;
    if (!map_path(path, &pi)) { log_msg("io: open('%s') unsupported device", path); return (int32_t)SCE_KERNEL_ERROR_NOFILE; }
    int wr = (flags & 2) != 0;
    if (pi.kind == 1) {
        if (wr) return (int32_t)0x8001000D;
        int fd;
        if (!pi.rest[0]) {  // raw block device
            fd = alloc_fd(FD_BLOCK);
            if (fd < 0) return (int32_t)0x80010018;
        } else if (!_strnicmp(pi.rest, "sce_lbn", 7)) {
            unsigned lba = 0, size = 0;
            sscanf(pi.rest, "sce_lbn0x%x_size0x%x", &lba, &size);
            fd = alloc_fd(FD_ISO);
            if (fd < 0) return (int32_t)0x80010018;
            g_fds[fd].lba = lba; g_fds[fd].size = size;
        } else {
            uint32_t lba, size;
            int isdir;
            if (!iso_lookup(pi.rest, &lba, &size, &isdir) || isdir) {
                log_msg("io: open('%s') -> not found", path);
                return (int32_t)SCE_KERNEL_ERROR_NOFILE;
            }
            fd = alloc_fd(FD_ISO);
            if (fd < 0) return (int32_t)0x80010018;
            g_fds[fd].lba = lba; g_fds[fd].size = size;
        }
        strncpy(g_fds[fd].path, path, sizeof(g_fds[fd].path) - 1);
        if (g_debug) log_msg("io: open('%s') -> fd %d", path, fd);
        return fd;
    }
    int creat = (flags & 0x200) != 0, trunc = (flags & 0x400) != 0, app = (flags & 0x100) != 0;
    const char *mode = "rb";
    if (wr) {
        int exists = GetFileAttributesA(pi.host) != INVALID_FILE_ATTRIBUTES;
        if (!exists && !creat) return (int32_t)SCE_KERNEL_ERROR_NOFILE;
        mode = (trunc || !exists) ? ((flags & 1) ? "w+b" : "wb") : (app ? "ab" : "r+b");
    }
    FILE *f = fopen(pi.host, mode);
    if (!f) { log_msg("io: open('%s') -> not found", path); return (int32_t)SCE_KERNEL_ERROR_NOFILE; }
    int fd = alloc_fd(FD_HOST);
    if (fd < 0) { fclose(f); return (int32_t)0x80010018; }
    g_fds[fd].f = f;
    strncpy(g_fds[fd].path, path, sizeof(g_fds[fd].path) - 1);
    if (g_debug) log_msg("io: open('%s', %X) -> fd %d", path, flags, fd);
    return fd;
}

static int64_t fd_size(Fd *d) {
    if (d->type == FD_ISO) return d->size;
    if (d->type == FD_BLOCK) return g_iso_size / 2048;
    int64_t cur = _ftelli64(d->f);
    _fseeki64(d->f, 0, SEEK_END);
    int64_t s = _ftelli64(d->f);
    _fseeki64(d->f, cur, SEEK_SET);
    return s;
}

static int64_t do_read(int fd, uint32_t buf, uint32_t len) {
    Fd *d = get_fd(fd);
    if (!d) return (int32_t)0x80020323;
    if (d->type == FD_BLOCK) {  // length and position in sectors
        int64_t total = g_iso_size / 2048;
        if (d->pos + len > total) len = d->pos < total ? (uint32_t)(total - d->pos) : 0;
        kernel_note_disc_read();
        iso_read(d->pos * 2048, ADDR(buf), len * 2048);
        d->pos += len;
        return len;
    }
    if (d->type == FD_ISO) {
        if (d->pos + len > d->size) len = d->pos < d->size ? (uint32_t)(d->size - d->pos) : 0;
        kernel_note_disc_read();
        iso_read((int64_t)d->lba * 2048 + d->pos, ADDR(buf), len);
        d->pos += len;
        return len;
    }
    if (d->type != FD_HOST) return (int32_t)0x80020323;
    _fseeki64(d->f, d->pos, SEEK_SET);
    size_t n = fread(ADDR(buf), 1, len, d->f);
    d->pos += n;
    return (int64_t)n;
}

static int64_t do_lseek(int fd, int64_t off, int whence) {
    Fd *d = get_fd(fd);
    if (!d || d->type >= FD_DIR_HOST) return (int32_t)0x80020323;
    int64_t np = whence == 0 ? off : whence == 1 ? d->pos + off : fd_size(d) + off;
    if (np < 0) return (int32_t)0x80010016;
    d->pos = np;
    return np;
}

static int do_close(int fd) {
    Fd *d = get_fd(fd);
    if (!d) return (int)0x80020323;
    if (d->f) fclose(d->f);
    if (d->find && d->find != INVALID_HANDLE_VALUE) FindClose(d->find);
    free(d->ents);
    memset(d, 0, sizeof(*d));
    return 0;
}

// ---------------------------------------------------------------- HLE

static void sceIoOpen(Ctx *c) { RET((uint32_t)do_open((const char *)ADDR(A0), A1)); }
static void sceIoClose(Ctx *c) { RET(do_close((int)A0)); }
static void sceIoRead(Ctx *c) { RET((uint32_t)do_read((int)A0, A1, A2)); }
static void sceIoWrite(Ctx *c) {
    int fd = (int)A0;
    if (fd == 1 || fd == 2) {
        char tmp[1024];
        uint32_t n = A2 < sizeof(tmp) - 1 ? A2 : sizeof(tmp) - 1;
        memcpy(tmp, ADDR(A1), n);
        tmp[n] = 0;
        while (n && (tmp[n - 1] == '\n' || tmp[n - 1] == '\r')) tmp[--n] = 0;
        log_msg("[guest] %s", tmp);
        RET(A2);
        return;
    }
    Fd *d = get_fd(fd);
    if (!d || d->type != FD_HOST) { RET(0x80020323); return; }
    _fseeki64(d->f, d->pos, SEEK_SET);
    size_t n = fwrite(ADDR(A1), 1, A2, d->f);
    fflush(d->f);
    d->pos += n;
    RET(n);
}
static void sceIoLseek(Ctx *c) {
    int64_t off = (int64_t)(((uint64_t)A3 << 32) | A2);  // (fd, pad, offset64 in a2:a3, whence in t0)
    RET64(do_lseek((int)A0, off, (int)T0));
}
static void sceIoLseek32(Ctx *c) { RET((uint32_t)do_lseek((int)A0, (int32_t)A1, (int)A2)); }

static void set_async(int fd, int64_t r) {
    Fd *d = get_fd(fd);
    if (d) { d->async_result = r; d->async_pending = 1; }
}
static void sceIoOpenAsync(Ctx *c) {
    int64_t fd = do_open((const char *)ADDR(A0), A1);
    if (fd >= 0) set_async((int)fd, fd);
    RET((uint32_t)fd);
}
static void sceIoReadAsync(Ctx *c) { set_async((int)A0, do_read((int)A0, A1, A2)); RET(0); }
static void sceIoLseekAsync(Ctx *c) {
    int64_t off = (int64_t)(((uint64_t)A3 << 32) | A2);
    set_async((int)A0, do_lseek((int)A0, off, (int)T0));
    RET(0);
}
static void sceIoCloseAsync(Ctx *c) {
    Fd *d = get_fd((int)A0);
    if (!d) { RET(0x80020323); return; }
    d->async_result = 0;
    d->async_pending = 1;
    d->closing = 1;
    RET(0);
}
static void collect_async(Ctx *c, int poll) {
    int fd = (int)A0;
    Fd *d = get_fd(fd);
    if (!d) { RET(0x80020323); return; }
    if (!d->async_pending) { RET(poll ? 1 : 0x80020329); return; }
    if (A1) { WR32(A1, (uint32_t)d->async_result); WR32(A1 + 4, (uint32_t)((uint64_t)d->async_result >> 32)); }
    d->async_pending = 0;
    if (d->closing) do_close(fd);
    if (!poll) kernel_delay(c, 200, 0);
    RET(0);
}
static void sceIoWaitAsync(Ctx *c) { collect_async(c, 0); }
static void sceIoWaitAsyncCB(Ctx *c) { collect_async(c, 0); }
static void sceIoPollAsync(Ctx *c) { collect_async(c, 1); }

static void fill_stat(uint32_t st, const FILETIME *ft, int isdir, uint64_t size) {
    memset(ADDR(st), 0, 0x58);
    WR32(st + 0, isdir ? (0x1000 | 0x1FF) : (0x2000 | 0x1B6));
    WR32(st + 4, isdir ? 0x10 : 0x20);
    WR32(st + 8, (uint32_t)size);
    WR32(st + 12, (uint32_t)(size >> 32));
    SYSTEMTIME s = { 2009, 1, 0, 1, 0, 0, 0, 0 };
    if (ft) FileTimeToSystemTime(ft, &s);
    for (int k = 0; k < 3; k++) {
        uint32_t o = st + 16 + k * 16;
        WR16(o + 0, s.wYear); WR16(o + 2, s.wMonth); WR16(o + 4, s.wDay);
        WR16(o + 6, s.wHour); WR16(o + 8, s.wMinute); WR16(o + 10, s.wSecond);
        WR32(o + 12, s.wMilliseconds * 1000);
    }
}

static void sceIoGetstat(Ctx *c) {
    PathInfo pi;
    const char *path = (const char *)ADDR(A0);
    if (!map_path(path, &pi)) { RET(SCE_KERNEL_ERROR_NOFILE); return; }
    if (pi.kind == 1) {
        uint32_t lba, size;
        int isdir;
        if (!iso_lookup(pi.rest, &lba, &size, &isdir)) { log_msg("io: getstat('%s') -> not found", path); RET(SCE_KERNEL_ERROR_NOFILE); return; }
        fill_stat(A1, NULL, isdir, size);
        WR32(A1 + 0x40, lba);  // private[0] holds the start sector, as on hardware
        RET(0);
        return;
    }
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (!GetFileAttributesExA(pi.host, GetFileExInfoStandard, &fa)) { log_msg("io: getstat('%s') -> not found", path); RET(SCE_KERNEL_ERROR_NOFILE); return; }
    fill_stat(A1, &fa.ftLastWriteTime, (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
              ((uint64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow);
    RET(0);
}

static void sceIoDopen(Ctx *c) {
    PathInfo pi;
    const char *path = (const char *)ADDR(A0);
    if (!map_path(path, &pi)) { RET(SCE_KERNEL_ERROR_NOFILE); return; }
    if (pi.kind == 1) {
        uint32_t lba, size;
        int isdir;
        if (!iso_lookup(pi.rest, &lba, &size, &isdir) || !isdir) { RET(SCE_KERNEL_ERROR_NOFILE); return; }
        int id = alloc_fd(FD_DIR_ISO);
        g_fds[id].ents = iso_list(lba, size, &g_fds[id].nents);
        RET(id);
        return;
    }
    char pat[MAX_PATH];
    snprintf(pat, sizeof(pat), "%s\\*", pi.host);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) { log_msg("io: dopen('%s') -> not found", path); RET(SCE_KERNEL_ERROR_NOFILE); return; }
    int id = alloc_fd(FD_DIR_HOST);
    g_fds[id].find = h;
    g_fds[id].fd = fd;
    g_fds[id].find_first = 1;
    RET(id);
}
static void sceIoDread(Ctx *c) {
    Fd *d = get_fd((int)A0);
    uint32_t ent = A1;
    if (!d) { RET(0x80020323); return; }
    if (d->type == FD_DIR_ISO) {
        if (d->cur >= d->nents) { RET(0); return; }
        IsoEnt *e = &d->ents[d->cur++];
        fill_stat(ent, NULL, e->isdir, e->size);
        memset(ADDR(ent + 0x58), 0, 256);
        strncpy((char *)ADDR(ent + 0x58), e->name, 255);
        RET(1);
        return;
    }
    if (d->type != FD_DIR_HOST) { RET(0x80020323); return; }
    if (!d->find_first && !FindNextFileA(d->find, &d->fd)) { RET(0); return; }
    d->find_first = 0;
    fill_stat(ent, &d->fd.ftLastWriteTime, (d->fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0,
              ((uint64_t)d->fd.nFileSizeHigh << 32) | d->fd.nFileSizeLow);
    memset(ADDR(ent + 0x58), 0, 256);
    strncpy((char *)ADDR(ent + 0x58), d->fd.cFileName, 255);
    RET(1);
}
static void sceIoDclose(Ctx *c) { RET(do_close((int)A0)); }

static int host_path(uint32_t a, PathInfo *pi) { return map_path((const char *)ADDR(a), pi) == 2; }
static void sceIoMkdir(Ctx *c) { PathInfo p; if (host_path(A0, &p)) { _mkdir(p.host); RET(0); } else RET(0x8001000D); }
static void sceIoRmdir(Ctx *c) { PathInfo p; RET(host_path(A0, &p) && _rmdir(p.host) == 0 ? 0 : SCE_KERNEL_ERROR_NOFILE); }
static void sceIoRemove(Ctx *c) { PathInfo p; RET(host_path(A0, &p) && remove(p.host) == 0 ? 0 : SCE_KERNEL_ERROR_NOFILE); }
static void sceIoRename(Ctx *c) {
    PathInfo a, b;
    RET(host_path(A0, &a) && host_path(A1, &b) && rename(a.host, b.host) == 0 ? 0 : SCE_KERNEL_ERROR_NOFILE);
}
static void sceIoChstat(Ctx *c) { RET(0); }
static void sceIoIoctl(Ctx *c) {
    Fd *d = get_fd((int)A0);
    uint32_t cmd = A1;
    if (d && d->type == FD_ISO) {
        switch (cmd) {
        case 0x01020006: if (T0) WR32(T0, d->lba); RET(0); return;        // file start sector
        case 0x01020007: if (T0) WR32(T0, (uint32_t)d->size); RET(0); return;
        case 0x01010005: if (A2) d->pos = RD32(A2); RET(0); return;      // seek (umd file)
        case 0x01F30003: if (A2) WR32(A2, (uint32_t)(d->size - d->pos)); RET(0); return;
        }
    }
    log_msg("io: ioctl(fd=%d, cmd=%08X)", (int)A0, cmd);
    RET(0);
}
static void sceIoDevctl(Ctx *c) {
    const char *dev = (const char *)ADDR(A0);
    uint32_t cmd = A1;
    // args: (dev, cmd, inPtr, inLen, outPtr, outLen)
    if (cmd == 0x02425818 && A2) {  // free space: in points to a pointer to {maxClusters, freeClusters, maxSectors, sectorSize, sectorsPerCluster}
        uint32_t p = RD32(A2);
        if (p) { WR32(p + 0, 0x40000); WR32(p + 4, 0x20000); WR32(p + 8, 0x20000); WR32(p + 12, 512); WR32(p + 16, 64); }
    } else if (cmd == 0x02025806 && T0) WR32(T0, 1);  // memory stick inserted
    else if (cmd == 0x02025801 && T0) WR32(T0, 4);    // memory stick state: ready
    else log_msg("io: devctl('%s', %08X)", dev, cmd);
    RET(0);
}
static void sceIoChdir(Ctx *c) { strncpy(g_cwd, (const char *)ADDR(A0), sizeof(g_cwd) - 1); RET(0); }
static void sceKernelStdin(Ctx *c) { RET(0); }
static void sceKernelStdout(Ctx *c) { RET(1); }
static void sceKernelStderr(Ctx *c) { RET(2); }

void io_register(void) {
    static const HleReg regs[] = {
        { 0x109F50BC, sceIoOpen }, { 0x810C4BC3, sceIoClose }, { 0x6A638D83, sceIoRead },
        { 0x42EC03AC, sceIoWrite }, { 0x27EB27B8, sceIoLseek }, { 0x68963324, sceIoLseek32 },
        { 0x89AA9906, sceIoOpenAsync }, { 0xA0B5A7C2, sceIoReadAsync }, { 0x71B19E77, sceIoLseekAsync },
        { 0xFF5940B6, sceIoCloseAsync }, { 0xE23EEC33, sceIoWaitAsync }, { 0x35DBD746, sceIoWaitAsyncCB },
        { 0x3251EA56, sceIoPollAsync }, { 0xACE946E8, sceIoGetstat }, { 0xB8A740F4, sceIoChstat },
        { 0xB29DDF9C, sceIoDopen }, { 0xE3EB004C, sceIoDread }, { 0xEB092469, sceIoDclose },
        { 0x06A70004, sceIoMkdir }, { 0x1117C65F, sceIoRmdir }, { 0xF27A9C51, sceIoRemove },
        { 0x779103A0, sceIoRename }, { 0x63632449, sceIoIoctl }, { 0x54F5FB11, sceIoDevctl },
        { 0x55F4717D, sceIoChdir },
        { 0x172D316E, sceKernelStdin }, { 0xA6BAB2E9, sceKernelStdout }, { 0xF78BA90A, sceKernelStderr },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
