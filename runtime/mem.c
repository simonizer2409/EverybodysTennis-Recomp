// User memory partition allocator + SysMemUserForUser.
#include <stdlib.h>
#include <string.h>
#include "hle.h"
#include "log.h"

#define USER_START 0x08800000u
#define USER_END 0x0A000000u

typedef struct Block { uint32_t addr, size, uid; int used; char name[32]; struct Block *next; } Block;
static Block *g_blocks;

void mem_init(void) {
    // whole user partition free, minus the module image
    Block *pre = calloc(1, sizeof(Block)), *mod = calloc(1, sizeof(Block)), *post = calloc(1, sizeof(Block));
    uint32_t mend = (g_mod_base + g_mod_size + 0xFF) & ~0xFFu;
    pre->addr = USER_START; pre->size = g_mod_base - USER_START;
    mod->addr = g_mod_base; mod->size = mend - g_mod_base; mod->used = 1; strcpy(mod->name, "module");
    post->addr = mend; post->size = USER_END - mend;
    pre->next = mod; mod->next = post;
    g_blocks = pre;
}

static Block *split(Block *b, uint32_t off, uint32_t size) {
    // carve [b->addr+off, +size) out of free block b, return the new used block
    if (off) {
        Block *n = calloc(1, sizeof(Block));
        n->addr = b->addr + off; n->size = b->size - off; n->next = b->next;
        b->size = off; b->next = n; b = n;
    }
    if (b->size > size) {
        Block *n = calloc(1, sizeof(Block));
        n->addr = b->addr + size; n->size = b->size - size; n->next = b->next;
        b->size = size; b->next = n;
    }
    b->used = 1;
    return b;
}

static Block *alloc_block(int type, uint32_t size, uint32_t addr, uint32_t align) {
    size = (size + 0xFF) & ~0xFFu;
    if (align < 0x100) align = 0x100;
    Block *best = NULL;
    uint32_t bestoff = 0;
    for (Block *b = g_blocks; b; b = b->next) {
        if (b->used) continue;
        if (type == 2) {
            if (addr >= b->addr && addr + size <= b->addr + b->size) { best = b; bestoff = addr - b->addr; break; }
            continue;
        }
        if (type == 1) {  // high
            if (b->size < size) continue;
            uint32_t a = (b->addr + b->size - size) & ~(align - 1);
            if (a < b->addr) continue;
            best = b; bestoff = a - b->addr;
        } else {  // low: first fit
            uint32_t a = (b->addr + align - 1) & ~(align - 1);
            if (a + size > b->addr + b->size) continue;
            best = b; bestoff = a - b->addr;
            break;
        }
    }
    if (!best) return NULL;
    return split(best, bestoff, size);
}

static void merge(void) {
    for (Block *b = g_blocks; b && b->next;) {
        if (!b->used && !b->next->used) {
            Block *n = b->next;
            b->size += n->size; b->next = n->next; free(n);
        } else b = b->next;
    }
}

uint32_t mem_alloc(int partition, int type, uint32_t size, uint32_t addr, const char *name) {
    (void)partition;
    uint32_t align = 0x100;
    if (type == 3 || type == 4) { align = addr; type = type == 3 ? 0 : 1; }
    Block *b = alloc_block(type, size, addr, align);
    if (!b) return 0;
    b->uid = kernel_alloc_uid();
    if (name) { strncpy(b->name, name, 31); }
    return b->uid;
}

uint32_t mem_alloc_raw(uint32_t size, int high) {
    Block *b = alloc_block(high ? 1 : 0, size, 0, 0x100);
    if (!b) fatal("out of guest memory allocating %u bytes", size);
    b->uid = 0;
    return b->addr;
}

void mem_free_raw(uint32_t addr) {
    for (Block *b = g_blocks; b; b = b->next)
        if (b->used && b->addr == addr) { b->used = 0; b->uid = 0; merge(); return; }
}

int mem_free_block(uint32_t uid) {
    for (Block *b = g_blocks; b; b = b->next)
        if (b->used && b->uid == uid && uid) { b->used = 0; b->uid = 0; merge(); return 0; }
    return (int)0x800200CB;  // SCE_KERNEL_ERROR_UNKNOWN_UID
}

uint32_t mem_block_addr(uint32_t uid) {
    for (Block *b = g_blocks; b; b = b->next)
        if (b->used && b->uid == uid && uid) return b->addr;
    return 0;
}

static uint32_t free_total(void) {
    uint32_t t = 0;
    for (Block *b = g_blocks; b; b = b->next) if (!b->used) t += b->size;
    return t;
}
static uint32_t free_max(void) {
    uint32_t t = 0;
    for (Block *b = g_blocks; b; b = b->next) if (!b->used && b->size > t) t = b->size;
    return t;
}

// ---------------------------------------------------------------- HLE

static void sceKernelAllocPartitionMemory(Ctx *c) {
    const char *name = A1 ? (const char *)ADDR(A1) : "";
    uint32_t uid = mem_alloc(A0, A2, A3, T0, name);
    log_msg("AllocPartitionMemory(part=%u, '%s', type=%u, size=%08X) -> uid %u at %08X", A0, name, A2, A3, uid,
            mem_block_addr(uid));
    RET(uid ? uid : SCE_KERNEL_ERROR_NO_MEMORY);
}
static void sceKernelFreePartitionMemory(Ctx *c) { RET(mem_free_block(A0)); }
static void sceKernelGetBlockHeadAddr(Ctx *c) { RET(mem_block_addr(A0)); }
static void sceKernelMaxFreeMemSize(Ctx *c) { RET(free_max()); }
static void sceKernelTotalFreeMemSize(Ctx *c) { RET(free_total()); }
static void sceKernelPrintf(Ctx *c) { log_msg("[guest printf] %s", (const char *)ADDR(A0)); RET(0); }
static void ret0(Ctx *c) { RET(0); }

void mem_register(void) {
    static const HleReg regs[] = {
        { 0x237DBD4F, sceKernelAllocPartitionMemory },
        { 0xB6D61D02, sceKernelFreePartitionMemory },
        { 0x9D9A5BA1, sceKernelGetBlockHeadAddr },
        { 0xA291F107, sceKernelMaxFreeMemSize },
        { 0xF919F628, sceKernelTotalFreeMemSize },
        { 0x13A5ABEF, sceKernelPrintf },
        { 0xF77D77CB, ret0 },  // sceKernelSetCompilerVersion
        { 0x35669D4C, ret0 },  // sceKernelSetCompiledSdkVersion600_602
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
