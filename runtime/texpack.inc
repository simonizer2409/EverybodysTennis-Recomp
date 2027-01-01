// Texture packs (graphics card): included by render_vk.inc.
//
// A pack is a folder as PPSSPP uses it: KTX2 pictures (UASTC) whose names are checksums, and textures.ini. Packs are looked
// for in <root>\textures or a folder the user chose: that folder itself and those in it. The packs are the user's own; none
// comes with the program. The picture is read and unpacked on worker threads (ktx.dll or libktx.so, from KTX-Software) to
// what the graphics unit knows: BC7 on a PC, ASTC on a phone. The game shows its own texture until the other one is there.
// The switch in the menu takes effect at once.
//
// On Android an app may only read a folder the user chose through the system: such a pack has the folder name "@<n>", and
// Java opens its files (GameActivity.packFile). It may be slow, so the packs are looked for on a thread there.
//
// File names: 24 hexadecimal digits, made from a texture as PPSSPP does it (TextureReplacer, TextureCacheCommon):
//   8  address in the game's memory; not used here (ignoreAddress)
//   8  palette: XXH32 of what was loaded ^ the command CLUTFORMAT ^ the texture's size (log2 h << 8 | log2 w)
//   8  pixels: the low half of XXH64; row by row if a row in memory is longer than the texture
// Palette or pixels may be 0: then only the other one has to fit. The picture covers the whole texture as the game declares
// it. Of textures.ini only "hash" is read: it has to be xxh64, which is also taken if there is no such file.

#include <stdio.h>
#ifdef __ANDROID__
#include <dlfcn.h>
#include <unistd.h>
#include <sys/resource.h>
int platform_packs(char (*name)[64], int max);          // folders in the chosen one, -1: none chosen (platform_android.c)
int platform_pack_open(int folder, const char *name);  // file descriptor or -1
char *platform_pack_names(int folder);                 // its pictures, one in a line; to be freed
void platform_java_detach(void);
#endif
typedef struct { uint64_t id; uint32_t addr, dir; } HdTex;  // id: palette << 32 | pixels
typedef struct HdJob {
    struct HdJob *next;
    char path[340];
    int state, drop, W, H, levels;  // state 0: waiting, 1: ready, 2: failed; state and drop under hd_cs
    uint8_t *data;
    size_t size, off[16];
    double ms;
} HdJob;

#define HD_DIRS 32

static HdTex *hd_list;         // sorted by id
static int hd_n;               // textures in all packs
static int hd_room_for;        // in hd_list
static volatile int hd_ready;  // 0 not looked yet, 1 looking (Android), 2 done
static size_t hd_budget = (size_t)768 << 20;  // graphics memory for the pictures of the packs
static VkFormat hd_format = VK_FORMAT_BC7_UNORM_BLOCK;
static int hd_target = 6;      // the same for libktx: 6 BC7, 10 ASTC 4x4, 13 four bytes per pixel
static int hd_state;   // see gpu_texpack_state
static int hd_ndir;
static char hd_dir[HD_DIRS][300];
static size_t hd_bytes;
static CRITICAL_SECTION hd_cs;
static HANDLE hd_wake;
static HdJob *hd_first, *hd_last;
static int (*k_create)(const uint8_t *, size_t, uint32_t, void **);
static int (*k_transcode)(void *, int, uint32_t);
static int (*k_offset)(void *, uint32_t, uint32_t, uint32_t, size_t *);
static uint8_t *(*k_data)(void *);
static size_t (*k_size)(void *);
static void (*k_destroy)(void *);

// ---- worker threads

static FILE *hd_open(const char *path) {
#ifdef __ANDROID__
    const char *n = path[0] == '@' ? strchr(path, '\\') : NULL;
    if (n) { int fd = platform_pack_open(atoi(path + 1), n + 1); return fd < 0 ? NULL : fdopen(fd, "rb"); }
#endif
    return fopen(path, "rb");
}
static size_t hd_level_size(int W, int H, int l) {
    size_t w = (size_t)(W >> l ? W >> l : 1), h = (size_t)(H >> l ? H >> l : 1);
    return hd_target == 13 ? w * h * 4 : (w + 3) / 4 * ((h + 3) / 4) * 16;
}
static void hd_job_run(HdJob *j) {
    LARGE_INTEGER a, b, fr;
    QueryPerformanceCounter(&a);
    int ok = 0;
    FILE *q = hd_open(j->path);
    if (q) {
        fseek(q, 0, SEEK_END);
        long n = ftell(q);
        fseek(q, 0, SEEK_SET);
        uint8_t *f = n > 80 && n < (256 << 20) ? malloc((size_t)n) : NULL;
        void *t = NULL;
        if (f && fread(f, 1, (size_t)n, q) == (size_t)n) {
            memcpy(&j->W, f + 20, 4); memcpy(&j->H, f + 24, 4); memcpy(&j->levels, f + 40, 4);
            int big = j->W > j->H ? j->W : j->H;
            if (j->W > 0 && j->H > 0 && big <= 8192 && big <= (int)vk_lim.maxImageDimension2D && j->levels >= 1 && j->levels <= 14 && big >> (j->levels - 1) &&
                !k_create(f, (size_t)n, 1, &t) && !k_transcode(t, hd_target, 0)) {
                j->size = k_size(t);
                ok = 1;
                for (int l = 0; l < j->levels && ok; l++)
                    if (k_offset(t, (uint32_t)l, 0, 0, &j->off[l]) || j->off[l] + hd_level_size(j->W, j->H, l) > j->size) ok = 0;
                if (ok && (j->data = malloc(j->size))) memcpy(j->data, k_data(t), j->size); else ok = 0;
            }
        }
        if (t) k_destroy(t);
        free(f);
        fclose(q);
    }
    QueryPerformanceCounter(&b); QueryPerformanceFrequency(&fr);
    j->ms = (b.QuadPart - a.QuadPart) * 1000.0 / fr.QuadPart;
    EnterCriticalSection(&hd_cs);
    int drop = j->drop;
    j->state = ok ? 1 : 2;
    LeaveCriticalSection(&hd_cs);
    if (drop) { free(j->data); free(j); }
}
static DWORD WINAPI hd_worker(void *u) {
    (void)u;
#ifdef __ANDROID__
    setpriority(PRIO_PROCESS, (id_t)gettid(), 5);
#endif
    for (;;) {
        EnterCriticalSection(&hd_cs);
        HdJob *j = hd_first;
        if (j) { hd_first = j->next; if (!hd_first) hd_last = NULL; }
        int drop = j && j->drop;
        LeaveCriticalSection(&hd_cs);
        if (drop) free(j);
        else if (j) hd_job_run(j);
        else WaitForSingleObject(hd_wake, INFINITE);  // wakes one thread, which works until nothing is left
    }
    return 0;
}

// ---- looking for packs

static int hd_library(void) {  // ktx.dll next to the program, else from an installed KTX-Software
    static int ok = -1;
    if (ok >= 0) return ok;
#ifdef __ANDROID__
    HMODULE m = dlopen("libktx.so", RTLD_NOW);
    if (!m) { log_msg("textures: %s", dlerror()); return 0; }
#else
    char p[MAX_PATH + 40];
    DWORD n = GetModuleFileNameA(NULL, p, MAX_PATH);
    while (n && p[n - 1] != '\\') n--;
    strcpy(p + n, "ktx.dll");
    HMODULE m = LoadLibraryExA(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m && GetEnvironmentVariableA("ProgramFiles", p, MAX_PATH)) {
        strcat(p, "\\KTX-Software\\bin\\ktx.dll");
        m = LoadLibraryExA(p, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
    }
    if (!m) return 0;  // asked again when the switch is used
#endif
    *(FARPROC *)&k_create = GetProcAddress(m, "ktxTexture2_CreateFromMemory");
    *(FARPROC *)&k_transcode = GetProcAddress(m, "ktxTexture2_TranscodeBasis");
    *(FARPROC *)&k_offset = GetProcAddress(m, "ktxTexture2_GetImageOffset");
    *(FARPROC *)&k_data = GetProcAddress(m, "ktxTexture_GetData");
    *(FARPROC *)&k_size = GetProcAddress(m, "ktxTexture_GetDataSize");
    *(FARPROC *)&k_destroy = GetProcAddress(m, "ktxTexture2_Destroy");
    ok = k_create && k_transcode && k_offset && k_data && k_size && k_destroy;
    if (!ok) { log_msg("textures: this KTX library does not fit"); return 0; }
    InitializeCriticalSection(&hd_cs);
    hd_wake = CreateEventA(NULL, 0, 0, NULL);
#ifdef __ANDROID__
    int threads = 1;  // and the one that looks for the packs
#else
    int threads = 3;
#endif
    for (int i = 0; i < threads; i++) {
        HANDLE th = CreateThread(NULL, 0, hd_worker, NULL, 0, NULL);
        if (th) { SetThreadPriority(th, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(th); }
    }
    return 1;
}
static int hd_hex(const char *s, uint32_t *v) {  // eight digits, small letters as PPSSPP writes them
    *v = 0;
    for (int i = 0; i < 8; i++) {
        int c = s[i], d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) return 0;
        *v = *v << 4 | (uint32_t)d;
    }
    return 1;
}
static void hd_add(const char *name) {  // 24 digits and .ktx2
    uint32_t addr, pal, px;
    if (strlen(name) != 29 || !hd_hex(name, &addr) || !hd_hex(name + 8, &pal) || !hd_hex(name + 16, &px) || !(pal | px)) return;
    if (hd_n == hd_room_for) {
        int n = hd_room_for ? hd_room_for * 2 : 8192;
        HdTex *l = realloc(hd_list, sizeof(HdTex) * (size_t)n);
        if (!l) return;
        hd_list = l;
        hd_room_for = n;
    }
    hd_list[hd_n++] = (HdTex){ (uint64_t)pal << 32 | px, addr, (uint32_t)hd_ndir };
}
static int hd_ini(const char *dir) {  // 0: the names in this pack are made with another checksum
    char p[340], l[256], v[32];
    int ok = 1;
    snprintf(p, sizeof(p), "%s\\textures.ini", dir);
    FILE *f = hd_open(p);
    if (!f) return 1;
    while (fgets(l, sizeof(l), f))
        if (sscanf(l, " hash = %31[a-zA-Z0-9]", v) == 1 && _stricmp(v, "xxh64")) { log_msg("textures: %s has hash = %s, only xxh64 is supported", dir, v); ok = 0; }
    fclose(f);
    return ok;
}
static void hd_pack(const char *dir) {
    int from = hd_n;
    if (hd_ndir >= HD_DIRS) return;
#ifdef __ANDROID__
    if (dir[0] == '@') {
        char *all = platform_pack_names(atoi(dir + 1));
        for (char *s = all, *e; s && *s; s = e) {
            e = s + strcspn(s, "\n");
            if (*e) *e++ = 0;
            hd_add(s);
        }
        free(all);
    } else
#endif
    {
        char pat[320];
        WIN32_FIND_DATAA fd;
        snprintf(pat, sizeof(pat), "%s\\*.ktx2", dir);
        HANDLE f = FindFirstFileA(pat, &fd);
        if (f == INVALID_HANDLE_VALUE) return;
        do hd_add(fd.cFileName); while (FindNextFileA(f, &fd));
        FindClose(f);
    }
    if (hd_n == from) return;
    if (!hd_ini(dir)) { hd_n = from; return; }
    snprintf(hd_dir[hd_ndir++], sizeof(hd_dir[0]), "%s", dir);
    log_msg("textures: %d in %s", hd_n - from, dir);
}
static int hd_by_id(const void *a, const void *b) {  // the same texture in two packs: the first folder wins
    const HdTex *x = a, *y = b;
    return x->id != y->id ? (x->id < y->id ? -1 : 1) : x->dir != y->dir ? (x->dir < y->dir ? -1 : 1) : 0;
}
static int hd_first_of(uint64_t id) {  // place of the first one that is not smaller
    int a = 0, b = hd_n;
    while (a < b) { int m = (a + b) / 2; if (hd_list[m].id < id) a = m + 1; else b = m; }
    return a;
}
static int hd_find(uint64_t id) { int i = hd_first_of(id); return i < hd_n && hd_list[i].id == id ? i : -1; }
static int hd_other_game(const char *s) {  // PPSSPP names the folders after the game: UCES01420 is this one
    if (strlen(s) != 9 || !_stricmp(s, "UCES01420")) return 0;
    for (int i = 0; i < 9; i++) if (i < 4 ? s[i] < 'A' || s[i] > 'Z' : s[i] < '0' || s[i] > '9') return 0;
    return 1;
}
static int hd_by_name(const void *a, const void *b) { return _stricmp(a, b); }
static void hd_folder(const char *dir) {  // the folder itself and those in it, in the order of their names
    char pat[320], sub[300], name[HD_DIRS][64];
    WIN32_FIND_DATAA fd;
    int n = 0;
    hd_pack(dir);
    snprintf(pat, sizeof(pat), "%s\\*", dir);
    HANDLE f = FindFirstFileA(pat, &fd);
    if (f == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == '.' || strlen(fd.cFileName) > 63 || n == HD_DIRS || hd_other_game(fd.cFileName)) continue;
        strcpy(name[n++], fd.cFileName);
    } while (FindNextFileA(f, &fd));
    FindClose(f);
    qsort(name, (size_t)n, sizeof(name[0]), hd_by_name);
    for (int i = 0; i < n; i++) { snprintf(sub, sizeof(sub), "%s\\%s", dir, name[i]); hd_pack(sub); }
}
static void hd_scan(void) {
    extern const char *io_root(void);
    char dir[300];
    hd_n = hd_ndir = hd_state = 0;
#ifdef __ANDROID__
    char name[HD_DIRS][64];
    int n = platform_packs(name, HD_DIRS);
    for (int i = 0; i < n; i++) {
        int had = hd_n;
        snprintf(dir, sizeof(dir), "@%d", i);
        hd_pack(dir);
        log_msg("textures: folder \"%s\", %d", name[i], hd_n - had);
    }
    if (n >= 0) goto found;
#endif
    if (g_cfg.tex_dir[0]) {
        hd_folder(g_cfg.tex_dir);
        if (!hd_n) { snprintf(dir, sizeof(dir), "%s\\textures", g_cfg.tex_dir); hd_folder(dir); }
    } else {
        snprintf(dir, sizeof(dir), "%s\\textures", io_root());
        hd_folder(dir);
    }
#ifdef __ANDROID__
found:
#endif
    if (hd_n) {
        qsort(hd_list, (size_t)hd_n, sizeof(HdTex), hd_by_id);
        hd_state = !hd_target ? 3 : !hd_library() ? 2 : 1;
        if (hd_state != 1) {
            log_msg("textures: %s", hd_state == 3 ? "the graphics card does not know BC7" : "the KTX library is missing");
            hd_n = 0;
        }
    }
    hd_ready = 2;
}
#ifdef __ANDROID__
static DWORD WINAPI hd_scan_thread(void *u) {  // later one of the workers
    hd_scan();
    if (hd_state == 1) hd_worker(u);
    platform_java_detach();
    return 0;
}
#endif
static void hd_start(void) {
#ifdef __ANDROID__
    hd_target = vk_astc ? 10 : vk_bc ? 6 : 13;
    hd_format = vk_astc ? VK_FORMAT_ASTC_4x4_UNORM_BLOCK : vk_bc ? VK_FORMAT_BC7_UNORM_BLOCK : VK_FORMAT_R8G8B8A8_UNORM;
    size_t gb = (size_t)sysconf(_SC_PHYS_PAGES) / 1024 * (size_t)sysconf(_SC_PAGESIZE) >> 20;  // the graphics unit shares it
    hd_budget = (size_t)(gb >= 7 ? 768 : gb >= 5 ? 512 : 320) << 20;
    hd_ready = 1;
    log_msg("textures: %s, at most %u MB", vk_astc ? "ASTC" : vk_bc ? "BC7" : "uncompressed", (unsigned)(hd_budget >> 20));
    if (!CreateThread(NULL, 0, hd_scan_thread, NULL, 0, NULL)) hd_ready = 2;
#else
    hd_target = vk_bc ? 6 : 0;
    hd_scan();
#endif
}
// 0 no pack, 1 ready, 2 ktx.dll is missing, 3 the graphics card does not know BC7; look: search again if there was none
int gpu_texpack_state(int look) {
    if (!g_gpu) return 0;
    if (hd_ready != 2 || (look && hd_state != 1)) hd_start();
    return hd_state;
}

// ---- pictures of the texture cache

static void hd_free(VTex *t) {  // the picture and a job for it
    HdJob *j = t->job;
    if (j) {
        t->job = NULL;
        EnterCriticalSection(&hd_cs);
        int done = j->state;
        j->drop = 1;
        LeaveCriticalSection(&hd_cs);
        if (done) { free(j->data); free(j); }
    }
    if (t->hd.img) { vk_img_free(&t->hd); hd_bytes -= t->hd_size; }
    t->hd_size = 0;
    t->hd_tried = t->hd_id = 0;
}
static void hd_room(size_t need) {  // makes room: the pictures not used for longest go first
    while (hd_bytes + need > hd_budget) {
        VTex *o = NULL;
        for (int i = 0; i < MAX_VTEX; i++)
            if (vk_tex[i].hd.img && vk_tex[i].used_frame + 30 < g_gpu_frame && (!o || vk_tex[i].used_frame < o->used_frame)) o = &vk_tex[i];
        if (!o) return;
        hd_free(o);
    }
}
static void hd_poll(VTex *t) {  // takes over a finished picture
    static uint64_t frame;
    static size_t sent;
    HdJob *j = t->job;
    EnterCriticalSection(&hd_cs);
    int st = j->state;
    LeaveCriticalSection(&hd_cs);
    if (!st) return;
    if (frame != g_gpu_frame) { frame = g_gpu_frame; sent = 0; }
    if (sent > (6u << 20)) return;  // not too much in one frame
    if (st == 1) {
        hd_room(j->size);
        vk_mips = j->levels;
        int ok = vk_img_make(&t->hd, j->W, j->H, hd_format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
        vk_mips = 1;
        if (ok) {
            VkBuffer buf;
            VkDeviceSize off;
            memcpy(vk_alloc(j->size, 16, &buf, &off), j->data, j->size);
            VkBufferImageCopy c[16];
            memset(c, 0, sizeof(c));
            for (int l = 0; l < j->levels; l++) {
                c[l].bufferOffset = off + j->off[l];
                c[l].imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c[l].imageSubresource.mipLevel = (uint32_t)l; c[l].imageSubresource.layerCount = 1;
                c[l].imageExtent.width = (uint32_t)(j->W >> l ? j->W >> l : 1); c[l].imageExtent.height = (uint32_t)(j->H >> l ? j->H >> l : 1); c[l].imageExtent.depth = 1;
            }
            VkCommandBuffer cb = vk_f()->up;
            vk_barrier(cb, t->hd.img, t->hd.asp, t->hd.lay, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            p_vkCmdCopyBufferToImage(cb, buf, t->hd.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (uint32_t)j->levels, c);
            vk_barrier(cb, t->hd.img, t->hd.asp, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            t->hd.lay = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            t->hd_size = j->size;
            hd_bytes += j->size;
            sent += j->size;
        }
    }
    static int bad;
    if (g_debug || (st == 2 && bad++ < 20)) {
        const char *nm = strrchr(j->path, '\\');
        log_msg("hdk: %s %s, %dx%d, worker %.1f ms, all %u MB", nm ? nm + 1 : j->path, st == 1 ? "used" : "FAILED", j->W, j->H, j->ms, (unsigned)(hd_bytes >> 20));
    }
    free(j->data); free(j);
    t->job = NULL;
}
// checksum of the pixels as in the names of the packs. Asked for up to three times in a row: remembered for this picture.
static uint32_t hd_sum(const DS *st, const uint8_t *px, int pitch) {
    static const int bits[8] = { 16, 16, 16, 32, 4, 8, 16, 32 };
    static struct { const uint8_t *px; int w, h, fmt, bufw; uint64_t frame; uint32_t v; } was;
    int w = st->tex.w, h = st->tex.h, fmt = st->tex.fmt;
    if (was.px == px && was.w == w && was.h == h && was.fmt == fmt && was.bufw == (int)st->tex.bufw && was.frame == g_gpu_frame + 1) return was.v;
    uint32_t v = 0;
    if ((int)st->tex.bufw <= w) v = (uint32_t)xxh64(px, (size_t)bits[fmt] * (st->tex.bufw * (size_t)h + (size_t)w - st->tex.bufw) / 8, 0xBACD7814u);
    else for (int y = 0; y < h; y++) v = v * 11 ^ (uint32_t)xxh64(px + (size_t)y * (size_t)pitch, (size_t)(bits[fmt] * w / 8), 0xBACD7814u);
    was.px = px; was.w = w; was.h = h; was.fmt = fmt; was.bufw = (int)st->tex.bufw; was.frame = g_gpu_frame + 1; was.v = v;
    return v;
}
// looks for the texture in the packs; px, pitch: as it is in the game's memory. Returns its place in hd_list or -1
static int hd_match(const DS *st, const uint8_t *px, int pitch, uint64_t *id) {
    static const int bits[8] = { 16, 16, 16, 32, 4, 8, 16, 32 };
    int w = st->tex.w, h = st->tex.h, fmt = st->tex.fmt, lw = 0, lh = 0, i;
    *id = 0;
    if (w > 512 || h > 512 || fmt > 7) return -1;
    while (1 << lw < w) lw++;
    while (1 << lh < h) lh++;
    uint32_t pal = (fmt >= 4 ? st->clut_id : 0) ^ (uint32_t)(lh << 8 | lw), v = 0;
    *id = (uint64_t)pal << 32;
    i = hd_first_of(*id);
    if ((i == hd_n || hd_list[i].id >> 32 != pal) && hd_list[0].id >> 32) return -1;  // none with this palette or for all
    v = hd_sum(st, px, pitch);
    *id |= v;
    if ((i = hd_find(*id)) < 0 && (i = hd_find(*id & ~0xFFFFFFFFull)) < 0) i = hd_find(v);
    return i;
}
// Also called when the texture's memory changed: a picture of 480x272 is declared as 512x512, and what lies behind it
// changes all the time (title screen), so the picture from the pack stays as long as it is still the same one
static void hd_load(VTex *t, const DS *st, const uint8_t *px, int pitch) {
    if (!g_cfg.texpack) { hd_free(t); return; }
    if (hd_ready != 2) {
        if (!hd_ready) hd_start();
        if (hd_ready != 2) return;  // asked again with the next picture
    }
    uint64_t id = 0;
    int i = hd_n ? hd_match(st, px, pitch, &id) : -1;
    if (i >= 0 && t->hd_id == i + 1 && (t->hd.img || t->job)) return;
    hd_free(t);
    t->hd_tried = 1;
    if (i < 0) {
        if (g_debug && hd_n) log_msg("hdk: none for 00000000%016llx, format %d, %dx%d, pitch %d", (unsigned long long)id, st->tex.fmt, st->tex.w, st->tex.h, pitch);
        return;
    }
    t->hd_id = i + 1;
    HdJob *j = calloc(1, sizeof(*j));
    if (!j) return;
    snprintf(j->path, sizeof(j->path), "%s\\%08x%016llx.ktx2", hd_dir[hd_list[i].dir], hd_list[i].addr, (unsigned long long)hd_list[i].id);
    t->job = j;
    EnterCriticalSection(&hd_cs);
    if (hd_last) hd_last->next = j; else hd_first = j;
    hd_last = j;
    LeaveCriticalSection(&hd_cs);
    SetEvent(hd_wake);
}
#ifndef __ANDROID__
void gpu_texpack_folder(void) {  // another folder was chosen
    if (!g_gpu) return;
    for (int i = 0; i < MAX_VTEX; i++) hd_free(&vk_tex[i]);
    hd_start();
}
#endif