// Vulkan backend for the GE renderer (Android and Windows; included at the end of render.c, shares its statics).
//
// Vertex work (decode, transform, lighting, clipping) stays on the CPU in render.c; the queued
// screen-space primitives are drawn by the graphics card here. Every PSP colour buffer the game draws into gets
// a GPU render target of 512N x 512N pixels (N = internal resolution), every depth buffer a matching
// depth texture.
//
// VRAM stays the CPU's view. g_mirror holds the VRAM bytes as last synchronised with the GPU:
//   - before the GPU uses a target, rows whose VRAM differs from g_mirror (written by the CPU, e.g.
//     videos or block transfers) are uploaded into the target;
//   - the GPU picture is only written back to VRAM when something on the CPU side needs it (a block
//     transfer from a target, a palette texture read from a target).
// Textures that point into a target are sampled straight from the GPU copy (render-to-texture).
//
// Per frame there are two command buffers: "up" (texture uploads, runs first) and "cmd" (drawing). Vertices,
// constants and upload data come from memory blocks of the frame, which are reused when the frame is done.

#define VK_NO_PROTOTYPES
#ifdef __ANDROID__
#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/native_window.h>
#else
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <vulkan/vulkan.h>
#include "vk/shaders.h"

#define VK_FUNCS_I(X) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceFeatures) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceFormatProperties) \
    X(vkEnumerateDeviceExtensionProperties) X(vkCreateDevice) X(vkGetDeviceProcAddr) X(vkDestroySurfaceKHR) X(vkDestroyInstance) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)
#define VK_FUNCS_D(X) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkQueueSubmit) X(vkCreateFence) X(vkResetFences) X(vkWaitForFences) \
    X(vkGetFenceStatus) X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkResetCommandBuffer) X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkCreateBuffer) X(vkGetBufferMemoryRequirements) \
    X(vkBindBufferMemory) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) \
    X(vkDestroyImageView) X(vkCreateSampler) X(vkCreateShaderModule) X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) \
    X(vkCreateDescriptorPool) X(vkResetDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateRenderPass) \
    X(vkCreateFramebuffer) X(vkDestroyFramebuffer) X(vkCreateGraphicsPipelines) X(vkCreatePipelineCache) X(vkGetPipelineCacheData) X(vkCreateQueryPool) X(vkCmdResetQueryPool) \
    X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults) X(vkCmdPipelineBarrier) \
    X(vkCmdBeginRenderPass) X(vkCmdEndRenderPass) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdBindVertexBuffers) \
    X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdSetBlendConstants) X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdBindIndexBuffer) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) \
    X(vkCmdCopyImage) X(vkCmdBlitImage) X(vkCreateComputePipelines) X(vkDestroyPipeline) X(vkDestroyShaderModule) X(vkCmdDispatch) X(vkCmdPushConstants) X(vkCmdResolveImage) X(vkCmdClearColorImage) X(vkCmdClearDepthStencilImage) X(vkCreateSwapchainKHR) \
    X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) X(vkQueuePresentKHR)
#define X(n) static PFN_##n p_##n;
VK_FUNCS_I(X) VK_FUNCS_D(X)
#undef X

typedef struct {
    VkImage img;
    VkImageView view;
    VkDeviceMemory mem;
    int w, h;
    VkFormat fmt;
    VkImageLayout lay;
    VkImageAspectFlags asp;
} VImg;

typedef struct { VkBuffer buf; VkDeviceMemory mem; uint8_t *map; VkDeviceSize size, pos; } VChunk;
typedef struct { VImg img; VkFramebuffer fb; } VTrash;
typedef struct { VkImageView view, view2; VkSampler smp; VkBuffer buf; VkDescriptorSet set; } VSet;
#define VK_FRAMES 4
#define MAX_CHUNKS 64
#define MAX_POOLS 32
#define SETS_PER_POOL 1024
#define SET_HASH 4096
typedef struct {
    VkCommandBuffer cmd, up;
    VkFence fence;
    VkSemaphore acq;
    int pending, timed;
    int32_t given;               // which job of vq_give
    uint64_t serial;
    VChunk ch[MAX_CHUNKS];
    int nch, curch;
    VkDescriptorPool pool[MAX_POOLS];
    int npool, curpool, poolused, nset;
    VSet set[SET_HASH];
    VTrash *trash;
    int ntrash, captrash;
} VFrame;

static VkInstance vki;
static VkPhysicalDevice vkp;
static VkDevice vkd;
static VkQueue vkq;
static uint32_t vkqf;
static VkPhysicalDeviceMemoryProperties vk_memp;
static VkPhysicalDeviceLimits vk_lim;
static int vk_dual, vk_aniso_ok, vk_compute, vk_wwf;  // vk_wwf: shaders may write pictures without naming the format
static int vk_f16;               // shaders may use 16 bit maths
static VkFormat vk_depth_fmt;
static VkCommandPool vk_cpool[4];  // one for each VFrame: one may be on its way while the next is written
static VkDescriptorSetLayout vk_dsl;
static VkPipelineLayout vk_pl;
static VkPipelineCache vk_pcache;
static VkSampler vk_smp[8];  // bit0 linear, bit1 clamp u, bit2 clamp v
static VFrame vk_fr[VK_FRAMES];
static int vk_fi, vk_rec, vk_lost;
static VkRenderPass vk_pass;       // the pass being recorded (0: none)
static VkFramebuffer vk_pass_fb;
static int vk_pass_w, vk_pass_h;   // the part of the picture it covers
static VkPipeline vk_bound;
static VkBuffer vk_vb_bound;       // vertices of the game (vk_draw_run)
static VkSurfaceKHR vk_surf;
static VkSwapchainKHR vk_sc;
static VkFormat vk_sc_fmt;
static VkExtent2D vk_ext;
static VkImage vk_sc_img[8];
static VkImageView vk_sc_view[8];
static VkFramebuffer vk_sc_fb[8];
static VkSemaphore vk_sc_done[8];
static uint32_t vk_sc_n;
static int vk_sc_old;              // make a new swap chain at the next picture
static int g_hdr_chain;            // the pictures are drawn for HDR (16 bit float)
static int vk_sc_hdr;              // the swap chain: 1 linear (scRGB), 2 HDR10 (PQ)
static int vk_sc_src;              // ... can be read back (--debug)
static float g_hdr_max = 600;      // brightest the screen can show, nits
static int hdr_on(void);           // the screen is in HDR mode
static VkFormat vk_rtf = VK_FORMAT_R8G8B8A8_UNORM;  // the pictures drawn into; 16 bit float with HDR
static VkImageView vk_glow_view;   // second picture of the shaders (0: white)
static float vk_enc_in;            // the picture sampled by vk_blit is from the frame generation (HDR)

static void vk_check(VkResult r, const char *what) {
    if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) return;
    if (r == VK_ERROR_DEVICE_LOST) { vk_lost = 1; fatal("Vulkan: the graphics driver stopped (%s)", what); }
    fatal("Vulkan: %s failed (%d)", what, (int)r);
}

static uint32_t vk_memtype(uint32_t bits, VkMemoryPropertyFlags want) {
    for (uint32_t i = 0; i < vk_memp.memoryTypeCount; i++)
        if ((bits >> i & 1) && (vk_memp.memoryTypes[i].propertyFlags & want) == want) return i;
    return ~0u;
}

// what a picture costs, for the log
static struct { int miss, changed, imgs, sets, pipes, draws, passes, waits; double kb, gpu_wait, acquire, present, pipe_ms; } vk_st;
static double vk_ms_now(void) { return (double)kernel_time_us() / 1000.0; }
double g_vk_wait_ms;               // waiting for the graphics card or the screen so far

// ---------------------------------------------------------------- frames

static VFrame *vk_f(void) { return &vk_fr[vk_fi]; }

static void vk_img_destroy(VImg *m) {
    if (m->view) p_vkDestroyImageView(vkd, m->view, NULL);
    if (m->img) p_vkDestroyImage(vkd, m->img, NULL);
    if (m->mem) p_vkFreeMemory(vkd, m->mem, NULL);
}
static void rm_dropped(VkImageView v);
static void vk_trash(const VImg *m, VkFramebuffer fb) {
    VFrame *f = vk_f();
    if (m && m->view) rm_dropped(m->view);
    if (m && m->view)  // sets with this picture must not be found again
        for (int k = 0; k < VK_FRAMES; k++)
            for (int i = 0; i < SET_HASH; i++) {
                VSet *s = &vk_fr[k].set[i];
                if (s->view == m->view || s->view2 == m->view) s->smp = 0;
            }
    if (f->ntrash == f->captrash) { f->captrash = f->captrash ? f->captrash * 2 : 64; f->trash = realloc(f->trash, sizeof(VTrash) * (size_t)f->captrash); }
    VTrash *t = &f->trash[f->ntrash++];
    memset(t, 0, sizeof(*t));
    if (m) t->img = *m;
    t->fb = fb;
}

// --debug: how long the graphics card works
static VkQueryPool vk_qp;
static double vk_gpu_ms;
// and how long for each step: vk_mark("name") ends a step
#define VK_MARKS 24
#define VK_QUERIES (2 + VK_MARKS)
static const char *vk_mark_name[VK_FRAMES][VK_MARKS];
static int vk_nmark[VK_FRAMES];
static struct { const char *name; double ms; } vk_step[VK_MARKS];
static void vk_mark(const char *name) {
    if (!vk_qp || !g_debug || vk_nmark[vk_fi] == VK_MARKS) return;
    vk_mark_name[vk_fi][vk_nmark[vk_fi]] = name;
    p_vkCmdWriteTimestamp(vk_f()->cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vk_qp, (uint32_t)(vk_fi * VK_QUERIES + 2 + vk_nmark[vk_fi]++));
}
static int32_t vq_us[2];         // handing over (below), us: work, pictures
static int vq_on = -1;
static void vk_time_read(VFrame *f) {
    uint64_t t[VK_QUERIES];
    int fi = (int)(f - vk_fr), nm = vk_nmark[fi];
    if (f->timed && p_vkGetQueryPoolResults(vkd, vk_qp, (uint32_t)(fi * VK_QUERIES), (uint32_t)(2 + nm), sizeof(t), t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && t[1] > t[0]) {
        vk_gpu_ms += (double)(t[1] - t[0]) * vk_lim.timestampPeriod / 1e6;
        uint64_t was = t[0];
        for (int i = 0; i < nm; i++) {
            int k = 0;
            while (k < VK_MARKS - 1 && vk_step[k].name && strcmp(vk_step[k].name, vk_mark_name[fi][i])) k++;
            vk_step[k].name = vk_mark_name[fi][i];
            if (t[2 + i] > was) { vk_step[k].ms += (double)(t[2 + i] - was) * vk_lim.timestampPeriod / 1e6; was = t[2 + i]; }
        }
    }
    vk_nmark[fi] = 0;
    f->timed = 0;
    static DWORD last;
    static uint64_t fr;
    DWORD now = GetTickCount();
    if (now - last < 5000) return;
    double n = (double)(g_gpu_frame - fr);
    if (last && n > 0) {
        log_msg("gpu: %.2f ms per picture", vk_gpu_ms / n);
        char line[600];
        int at = 0;
        for (int k = 0; k < VK_MARKS && vk_step[k].name; k++) at += snprintf(line + at, sizeof(line) - (size_t)at, " %s %.2f", vk_step[k].name, vk_step[k].ms / n);
        if (at) log_msg("gpu steps:%s", line);
        log_msg("gpu: per picture %.1f draws, %.1f passes, %.1f new and %.1f changed textures, %.0f KB, %.1f images, %.1f sets, %.2f waits; "
                "waiting %.2f ms for the card, %.2f for the screen, %.2f to show; %d pipelines %.0f ms", vk_st.draws / n, vk_st.passes / n, vk_st.miss / n,
                vk_st.changed / n, vk_st.kb / n, vk_st.imgs / n, vk_st.sets / n, vk_st.waits / n, vk_st.gpu_wait / n, vk_st.acquire / n, vk_st.present / n,
                vk_st.pipes, vk_st.pipe_ms);
        log_msg("handing over: %.2f ms for the card, %.2f for the screen%s; jobs: %.2f ms waiting for the others", __atomic_exchange_n(&vq_us[0], 0, __ATOMIC_RELAXED) / 1e3 / n,
                __atomic_exchange_n(&vq_us[1], 0, __ATOMIC_RELAXED) / 1e3 / n, vq_on > 0 ? ", on a thread of its own" : "", g_job_wait_us / 1e3 / n);
        g_job_wait_us = 0;
    }
    memset(&vk_st, 0, sizeof(vk_st));
    last = now; fr = g_gpu_frame; vk_gpu_ms = 0;
    for (int k = 0; k < VK_MARKS; k++) vk_step[k].ms = 0;
}

// ---------------------------------------------------------------- handing over
//
// Giving the finished work to the graphics card and the finished picture to the screen can take milliseconds (Android
// answers slowly), and the game would stand still meanwhile. A thread of its own does it, in the same order. Nothing else
// touches the queue; the swapchain only after vq_wait().
typedef struct { int show; VkCommandBuffer cb[2]; VkSemaphore wait, done; VkFence fence; VkSwapchainKHR sc; uint32_t idx; } VqJob;
#define VQ_N 16
static VqJob vq_job[VQ_N];
static int32_t vq_put, vq_done, vq_err, vq_shown;  // jobs so far, all counted; the first error; the last answer of the screen
static HANDLE vq_evt, vq_evt_done;
#define VQ_GET(x) __atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define VQ_SET(x, v) __atomic_store_n(&(x), (v), __ATOMIC_RELEASE)

static void vq_do(const VqJob *j) {
    uint64_t t0 = kernel_time_us();
    if (j->show) {
        VkPresentInfoKHR pi = { VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
        pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &j->done; pi.swapchainCount = 1; pi.pSwapchains = &j->sc; pi.pImageIndices = &j->idx;
        VkResult r = p_vkQueuePresentKHR(vkq, &pi);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) VQ_SET(vq_shown, (int32_t)r);
    } else {
        VkPipelineStageFlags st = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
        si.commandBufferCount = 2; si.pCommandBuffers = j->cb;
        if (j->wait) { si.waitSemaphoreCount = 1; si.pWaitSemaphores = &j->wait; si.pWaitDstStageMask = &st; }
        if (j->done) { si.signalSemaphoreCount = 1; si.pSignalSemaphores = &j->done; }
        VkResult r = p_vkQueueSubmit(vkq, 1, &si, j->fence);
        if (r != VK_SUCCESS && !VQ_GET(vq_err)) VQ_SET(vq_err, (int32_t)r);
    }
    __atomic_add_fetch(&vq_us[j->show], (int32_t)(kernel_time_us() - t0), __ATOMIC_RELAXED);
}
#ifdef __ANDROID__
int32_t g_show_tid;              // for platform_android.c
#endif
static DWORD WINAPI vq_thread(LPVOID p) {
    (void)p;
#ifdef __ANDROID__
    nice(-4);
    __atomic_store_n(&g_show_tid, (int32_t)gettid(), __ATOMIC_RELEASE);
#endif
    for (int32_t n = 0;; n++) {
        while (VQ_GET(vq_put) == n) WaitForSingleObject(vq_evt, INFINITE);
        vq_do(&vq_job[(uint32_t)n % VQ_N]);
        VQ_SET(vq_done, n + 1);
        SetEvent(vq_evt_done);
    }
    return 0;
}
static int vq_busy(int32_t upto) { return vq_on > 0 && VQ_GET(vq_done) - upto < 0; }  // not handed over yet
static void vq_wait_for(int32_t upto) {
    while (vq_busy(upto)) WaitForSingleObject(vq_evt_done, INFINITE);
    vk_check((VkResult)VQ_GET(vq_err), "submit");
}
static void vq_wait(void) { vq_wait_for(vq_put); }
static int32_t vq_give(const VqJob *j) {
    if (vq_on < 0) {
#ifdef __ANDROID__
        vq_on = 1;
#else
        vq_on = getenv("TENNIS_SHOW_THREAD") != NULL;  // the PC answers at once
#endif
        if (vq_on) {
            vq_evt = CreateEventA(NULL, FALSE, FALSE, NULL);
            vq_evt_done = CreateEventA(NULL, FALSE, FALSE, NULL);
            HANDLE h = CreateThread(NULL, 0, vq_thread, NULL, 0, NULL);
            if (!h) vq_on = 0;
            else SetThreadPriority(h, THREAD_PRIORITY_ABOVE_NORMAL);
        }
    }
    if (!vq_on) { vq_do(j); vk_check((VkResult)vq_err, "submit"); return 0; }
    vq_wait_for(vq_put - VQ_N + 1);
    vq_job[(uint32_t)vq_put % VQ_N] = *j;
    VQ_SET(vq_put, vq_put + 1);
    SetEvent(vq_evt);
    return vq_put;
}
static void vk_idle(void) { vq_wait(); p_vkDeviceWaitIdle(vkd); }

static void vk_begin(void) {
    if (vk_rec) return;
    VFrame *f = vk_f();
    if (f->pending) {
        double t = vk_ms_now();
        vq_wait_for(f->given);
        vk_check(p_vkWaitForFences(vkd, 1, &f->fence, VK_TRUE, 5000000000ull), "waiting for a frame");
        f->pending = 0;
        t = vk_ms_now() - t;
        vk_st.gpu_wait += t; g_vk_wait_ms += t;
    }
    if (vk_qp) vk_time_read(f);
    p_vkResetFences(vkd, 1, &f->fence);
    for (int i = 0; i < f->ntrash; i++) {
        if (f->trash[i].fb) p_vkDestroyFramebuffer(vkd, f->trash[i].fb, NULL);
        vk_img_destroy(&f->trash[i].img);
    }
    f->ntrash = 0;
    static uint64_t serial;
    f->serial = ++serial;
    for (int i = 0; i < f->nch; i++) f->ch[i].pos = 0;
    f->curch = 0;
    // the sets are kept: most pictures need the same ones again
    if (f->nset > SET_HASH / 2) {
        for (int i = 0; i < f->npool; i++) p_vkResetDescriptorPool(vkd, f->pool[i], 0);
        f->curpool = f->poolused = f->nset = 0;
        memset(f->set, 0, sizeof(f->set));
    }
    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    p_vkBeginCommandBuffer(f->cmd, &bi);
    p_vkBeginCommandBuffer(f->up, &bi);
    if (vk_qp) {
        p_vkCmdResetQueryPool(f->up, vk_qp, (uint32_t)(vk_fi * VK_QUERIES), VK_QUERIES);
        p_vkCmdWriteTimestamp(f->up, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vk_qp, (uint32_t)(vk_fi * VK_QUERIES));
    }
    vk_rec = 1;
    vk_bound = 0;
    vk_vb_bound = 0;
}

static void vk_end_pass(void) {
    if (!vk_pass) return;
    p_vkCmdEndRenderPass(vk_f()->cmd);
    vk_pass = 0;
    vk_pass_fb = 0;
}

static void vk_submit(VkSemaphore wait, VkSemaphore done, int wait_idle) {
    if (!vk_rec) return;
    VFrame *f = vk_f();
    vk_end_pass();
    if (vk_qp) { p_vkCmdWriteTimestamp(f->cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, vk_qp, (uint32_t)(vk_fi * VK_QUERIES + 1)); f->timed = 1; }
    p_vkEndCommandBuffer(f->up);
    p_vkEndCommandBuffer(f->cmd);
    VqJob j = { 0, { f->up, f->cmd }, wait, done, f->fence };
    f->given = vq_give(&j);
    f->pending = 1;
    vk_rec = 0;
    if (wait_idle) {
        double t = vk_ms_now();
        vq_wait_for(f->given);
        vk_check(p_vkWaitForFences(vkd, 1, &f->fence, VK_TRUE, 5000000000ull), "waiting");
        f->pending = 0;
        t = vk_ms_now() - t;
        vk_st.waits++; vk_st.gpu_wait += t; g_vk_wait_ms += t;
    }
    else vk_fi = (vk_fi + 1) % VK_FRAMES;
}

// memory of the frame for vertices, constants and uploads
static VkBuffer vk_rb_buf;
static const uint8_t *vk_rb_map;
static void vk_rb_make(void) {  // reading from ordinary shared memory is slow on phones
    if (vk_rb_map) return;
    VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bi.size = 512 * 512 * 4; bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    vk_check(p_vkCreateBuffer(vkd, &bi, NULL, &vk_rb_buf), "create buffer");
    VkMemoryRequirements mr;
    p_vkGetBufferMemoryRequirements(vkd, vk_rb_buf, &mr);
    VkMemoryPropertyFlags c = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, c | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    if (ai.memoryTypeIndex == ~0u) ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, c);
    VkDeviceMemory mem;
    vk_check(p_vkAllocateMemory(vkd, &ai, NULL, &mem), "allocate memory");
    p_vkBindBufferMemory(vkd, vk_rb_buf, mem, 0);
    vk_check(p_vkMapMemory(vkd, mem, 0, VK_WHOLE_SIZE, 0, (void **)&vk_rb_map), "map memory");
}
static void *vk_alloc(VkDeviceSize size, VkDeviceSize align, VkBuffer *buf, VkDeviceSize *off) {
    VFrame *f = vk_f();
    for (;; f->curch++) {
        if (f->curch >= MAX_CHUNKS) fatal("Vulkan: out of upload memory");
        VChunk *c = &f->ch[f->curch];
        if (f->curch >= f->nch) {
            VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
            bi.size = size > (4u << 20) ? size : (4u << 20);
            bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            vk_check(p_vkCreateBuffer(vkd, &bi, NULL, &c->buf), "create buffer");
            VkMemoryRequirements mr;
            p_vkGetBufferMemoryRequirements(vkd, c->buf, &mr);
            VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
            ai.allocationSize = mr.size;
            ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            vk_check(p_vkAllocateMemory(vkd, &ai, NULL, &c->mem), "allocate memory");
            p_vkBindBufferMemory(vkd, c->buf, c->mem, 0);
            vk_check(p_vkMapMemory(vkd, c->mem, 0, VK_WHOLE_SIZE, 0, (void **)&c->map), "map memory");
            c->size = bi.size;
            c->pos = 0;
            f->nch++;
        }
        VkDeviceSize p = (c->pos + align - 1) / align * align;
        if (p + size <= c->size) { c->pos = p + size; *buf = c->buf; *off = p; return c->map + p; }
    }
}

// ---------------------------------------------------------------- images

static int vk_mips = 1;  // levels of the next picture
static int vk_img_make(VImg *m, int w, int h, VkFormat fmt, VkImageUsageFlags use, int samples) {
    memset(m, 0, sizeof(*m));
    vk_st.imgs++;
    m->w = w; m->h = h; m->fmt = fmt;
    m->asp = use & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
    VkImageCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt;
    ci.extent.width = (uint32_t)w; ci.extent.height = (uint32_t)h; ci.extent.depth = 1;
    ci.mipLevels = (uint32_t)vk_mips; ci.arrayLayers = 1; ci.samples = (VkSampleCountFlagBits)samples; ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = use;
    if (p_vkCreateImage(vkd, &ci, NULL, &m->img) != VK_SUCCESS) return 0;
    VkMemoryRequirements mr;
    p_vkGetImageMemoryRequirements(vkd, m->img, &mr);
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == ~0u) ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, 0);
    if (p_vkAllocateMemory(vkd, &ai, NULL, &m->mem) != VK_SUCCESS) { vk_img_destroy(m); memset(m, 0, sizeof(*m)); return 0; }
    p_vkBindImageMemory(vkd, m->img, m->mem, 0);
    VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = m->img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
    vi.subresourceRange.aspectMask = m->asp; vi.subresourceRange.levelCount = (uint32_t)vk_mips; vi.subresourceRange.layerCount = 1;
    if (p_vkCreateImageView(vkd, &vi, NULL, &m->view) != VK_SUCCESS) { vk_img_destroy(m); memset(m, 0, sizeof(*m)); return 0; }
    return 1;
}

// who works with an image in a layout: only they have to wait for each other
static VkPipelineStageFlags vk_users(VkImageLayout l, VkAccessFlags *acc) {
    switch (l) {
    case VK_IMAGE_LAYOUT_UNDEFINED: *acc = 0; return VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL: *acc = VK_ACCESS_SHADER_READ_BIT; return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
        *acc = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT; return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
        *acc = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        return VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL: *acc = VK_ACCESS_TRANSFER_READ_BIT; return VK_PIPELINE_STAGE_TRANSFER_BIT;
    case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL: *acc = VK_ACCESS_TRANSFER_WRITE_BIT; return VK_PIPELINE_STAGE_TRANSFER_BIT;
    case VK_IMAGE_LAYOUT_GENERAL: *acc = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT; return VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;  // framegen.inc
    default: *acc = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT; return VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    }
}
static void vk_barrier(VkCommandBuffer cb, VkImage img, VkImageAspectFlags asp, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    VkPipelineStageFlags s = vk_users(from, &b.srcAccessMask), d = vk_users(to, &b.dstAccessMask);
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = asp; b.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS; b.subresourceRange.layerCount = 1;
    p_vkCmdPipelineBarrier(cb, s, d, 0, 0, NULL, 0, NULL, 1, &b);
}

// brings an image into a layout (ends the pass being recorded if something has to be done)
static void vk_to(VImg *m, VkImageLayout l) {
    if (m->lay == l && (l == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL || l == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL ||
                        l == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL)) return;
    vk_end_pass();
    vk_barrier(vk_f()->cmd, m->img, m->asp, m->lay, l);
    m->lay = l;
}
static void vk_clear(VImg *m) {
    vk_to(m, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageSubresourceRange r = { m->asp, 0, 1, 0, 1 };
    if (m->asp == VK_IMAGE_ASPECT_COLOR_BIT) {
        VkClearColorValue z = { { 0, 0, 0, 0 } };
        p_vkCmdClearColorImage(vk_f()->cmd, m->img, m->lay, &z, 1, &r);
    } else {
        VkClearDepthStencilValue z = { 0.f, 0 };
        p_vkCmdClearDepthStencilImage(vk_f()->cmd, m->img, m->lay, &z, 1, &r);
    }
}
// rows y0.. of an image from memory; early: in the command buffer that runs before all drawing of the frame
static void vk_upload(VImg *m, const uint32_t *px, int stride, int y0, int rows, int early) {
    VkBuffer b;
    VkDeviceSize off;
    uint8_t *d = vk_alloc((VkDeviceSize)m->w * 4 * rows, 16, &b, &off);
    vk_st.kb += m->w * 4.0 * rows / 1024;
    for (int y = 0; y < rows; y++) memcpy(d + (size_t)y * m->w * 4, px + (size_t)(y0 + y) * stride, (size_t)m->w * 4);
    VkBufferImageCopy c = { 0 };
    c.bufferOffset = off;
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageOffset.y = y0;
    c.imageExtent.width = (uint32_t)m->w; c.imageExtent.height = (uint32_t)rows; c.imageExtent.depth = 1;
    if (early) {
        VkCommandBuffer cb = vk_f()->up;
        vk_barrier(cb, m->img, m->asp, m->lay, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        p_vkCmdCopyBufferToImage(cb, b, m->img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        vk_barrier(cb, m->img, m->asp, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        m->lay = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        return;
    }
    vk_to(m, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    p_vkCmdCopyBufferToImage(vk_f()->cmd, b, m->img, m->lay, 1, &c);
}

// ---------------------------------------------------------------- passes, framebuffers, pipelines

typedef struct { VkFormat fmt; int samples, depth, present, fresh; VkRenderPass p; } VPass;
static VPass vk_passes[32];
static int vk_npasses;
// fresh: what is completely drawn over and need not be read first (1 colour, 2 depth). Phones draw in tiles, where
// reading and writing whole pictures is expensive. Passes that only differ in this fit the same pipelines.
static VkRenderPass vk_get_pass(VkFormat fmt, int samples, int depth, int present, int fresh) {
    for (int i = 0; i < vk_npasses; i++) {
        VPass *q = &vk_passes[i];
        if (q->fmt == fmt && q->samples == samples && q->depth == depth && q->present == present && q->fresh == fresh) return q->p;
    }
    if (vk_npasses == 32) fatal("Vulkan: too many passes");
    VkAttachmentDescription a[2] = { { 0 } };
    a[0].format = fmt; a[0].samples = (VkSampleCountFlagBits)samples;
    a[0].loadOp = present ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; a[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    a[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; a[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a[0].initialLayout = present ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    a[0].finalLayout = present ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    a[1] = a[0];
    // with a depth picture: cleared, because one row and column of pixels beside the visible part stay undrawn
    VkAttachmentLoadOp op = depth ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    if (fresh & 1) a[0].loadOp = op;
    if (fresh & 2) a[1].loadOp = op;
    a[1].format = vk_depth_fmt;
    a[1].initialLayout = a[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkAttachmentReference cr = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }, dr = { 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkSubpassDescription s = { 0 };
    s.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; s.colorAttachmentCount = 1; s.pColorAttachments = &cr;
    if (depth) s.pDepthStencilAttachment = &dr;
    const VkPipelineStageFlags dst = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    const VkAccessFlags acc = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                              VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    VkSubpassDependency d = { VK_SUBPASS_EXTERNAL, 0, dst, dst, acc, acc, 0 };  // two passes into the same picture; the rest: vk_barrier
    VkRenderPassCreateInfo ci = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO };
    ci.attachmentCount = depth ? 2 : 1; ci.pAttachments = a; ci.subpassCount = 1; ci.pSubpasses = &s; ci.dependencyCount = 1; ci.pDependencies = &d;
    VPass *q = &vk_passes[vk_npasses++];
    q->fmt = fmt; q->samples = samples; q->depth = depth; q->present = present; q->fresh = fresh;
    vk_check(p_vkCreateRenderPass(vkd, &ci, NULL, &q->p), "create pass");
    return q->p;
}

typedef struct { VkImageView c, d; VkRenderPass p; VkFramebuffer fb; } VFb;
static VFb vk_fbs[128];
static int vk_nfbs;
static VkFramebuffer vk_get_fb(VkRenderPass p, VkImageView c, VkImageView d, int w, int h) {
    for (int i = 0; i < vk_nfbs; i++) if (vk_fbs[i].p == p && vk_fbs[i].c == c && vk_fbs[i].d == d) return vk_fbs[i].fb;
    if (vk_nfbs == 128) { vk_trash(NULL, vk_fbs[0].fb); memmove(vk_fbs, vk_fbs + 1, sizeof(VFb) * 127); vk_nfbs--; }
    VkImageView v[2] = { c, d };
    VkFramebufferCreateInfo ci = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
    ci.renderPass = p; ci.attachmentCount = d ? 2 : 1; ci.pAttachments = v; ci.width = (uint32_t)w; ci.height = (uint32_t)h; ci.layers = 1;
    VFb *f = &vk_fbs[vk_nfbs++];
    f->p = p; f->c = c; f->d = d;
    vk_check(p_vkCreateFramebuffer(vkd, &ci, NULL, &f->fb), "create framebuffer");
    return f->fb;
}
static VkFramebuffer vk_get_fb1(VkRenderPass p, VkImageView d, int n) {  // only a depth picture
    for (int i = 0; i < vk_nfbs; i++) if (vk_fbs[i].p == p && vk_fbs[i].c == d) return vk_fbs[i].fb;
    return vk_get_fb(p, d, 0, n, n);
}
static void vk_img_free(VImg *m) {
    if (!m->img) return;
    for (int i = 0; i < vk_nfbs;) {
        if (vk_fbs[i].c == m->view || vk_fbs[i].d == m->view) { vk_trash(NULL, vk_fbs[i].fb); vk_fbs[i] = vk_fbs[--vk_nfbs]; }
        else i++;
    }
    vk_trash(m, 0);
    memset(m, 0, sizeof(*m));
}
static int vk_in_pass(VkRenderPass p, VkFramebuffer fb, int w, int h) { return vk_pass == p && vk_pass_fb == fb && w <= vk_pass_w && h <= vk_pass_h; }
// p: the ordinary pass; use: the one to begin, it may leave out reading the old picture
static VkRect2D vk_part;  // only this part of the picture (its size 0: everything)
static void vk_begin_pass(VkRenderPass p, VkRenderPass use, VkFramebuffer fb, int w, int h, int clear) {
    if (vk_in_pass(p, fb, w, h)) return;
    vk_end_pass();
    VkClearValue z[2] = { { { { 0 } } }, { { { 0 } } } };
    z[0].color.float32[3] = 1.f;
    VkRenderPassBeginInfo bi = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO };
    bi.renderPass = use; bi.framebuffer = fb; bi.renderArea.extent.width = (uint32_t)w; bi.renderArea.extent.height = (uint32_t)h;
    if (vk_part.extent.width) bi.renderArea = vk_part;
#ifdef VKTEST  // what must not be seen is magenta
    z[0].color.float32[0] = z[0].color.float32[2] = clear == 1 ? 0.f : 1.f; z[1].depthStencil.depth = 0.5f;
    clear = 2;
#endif
    if (clear) { bi.clearValueCount = (uint32_t)clear; bi.pClearValues = z; }
    p_vkCmdBeginRenderPass(vk_f()->cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    vk_st.passes++;
    vk_pass = p;
    vk_pass_fb = fb;
    vk_pass_w = w; vk_pass_h = h;
}

enum { VS_MAIN, VS_DUAL, VS_QUAD, VS_DOWN, VS_UP, VS_FXAA, VS_UP2, VS_BRIGHT, VS_BLUR, VS_ENC, VS_COUNT };
static VkShaderModule vk_mod_vmain, vk_mod_vquad, vk_mod_f[VS_COUNT];
typedef struct { VkRenderPass pass; uint32_t blend; uint16_t samples; uint8_t shader, depth; } VPipeKey;  // blend: en 1, src 5, dst 5, op 3, mask 4; depth: test 1, func 3, write 1
typedef struct { VPipeKey k; VkPipeline p; } VPipe;
#define MAX_VPIPE 1024
static VPipe vk_pipes[MAX_VPIPE];
static int vk_npipes;

static VkPipeline vk_get_pipe(const VPipeKey *k) {
    static int last;
    if (last < vk_npipes && !memcmp(&vk_pipes[last].k, k, sizeof(*k))) return vk_pipes[last].p;
    for (int i = 0; i < vk_npipes; i++) if (!memcmp(&vk_pipes[i].k, k, sizeof(*k))) { last = i; return vk_pipes[i].p; }
    if (vk_npipes == MAX_VPIPE) fatal("Vulkan: too many pipelines");
    int quad = k->shader >= VS_QUAD;
    VkPipelineShaderStageCreateInfo st[2] = { { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO }, { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO } };
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT; st[0].module = quad ? vk_mod_vquad : vk_mod_vmain; st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[1].module = vk_mod_f[k->shader]; st[1].pName = "main";
    VkVertexInputBindingDescription vb = { 0, quad ? sizeof(QV) : sizeof(GV), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription va_m[4] = { { 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 16 },
                                                  { 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24 }, { 3, 0, VK_FORMAT_R32_SFLOAT, 40 } };
    VkVertexInputAttributeDescription va_q[2] = { { 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 }, { 1, 0, VK_FORMAT_R32G32_SFLOAT, 8 } };
    VkPipelineVertexInputStateCreateInfo vi = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    vi.vertexBindingDescriptionCount = 1; vi.pVertexBindingDescriptions = &vb;
    vi.vertexAttributeDescriptionCount = quad ? 2 : 4; vi.pVertexAttributeDescriptions = quad ? va_q : va_m;
    VkPipelineInputAssemblyStateCreateInfo ia = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = quad ? VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vs = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vs.viewportCount = vs.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = VK_CULL_MODE_NONE; rs.lineWidth = 1.f;
    VkPipelineMultisampleStateCreateInfo ms = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = (VkSampleCountFlagBits)k->samples;
    VkPipelineDepthStencilStateCreateInfo ds = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = k->depth & 1; ds.depthCompareOp = (VkCompareOp)(k->depth >> 1 & 7); ds.depthWriteEnable = k->depth >> 4 & 1;
    VkPipelineColorBlendAttachmentState ba = { 0 };
    ba.blendEnable = k->blend & 1;
    ba.srcColorBlendFactor = (VkBlendFactor)(k->blend >> 1 & 31); ba.dstColorBlendFactor = (VkBlendFactor)(k->blend >> 6 & 31);
    ba.colorBlendOp = (VkBlendOp)(k->blend >> 11 & 7);
    ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask = k->blend >> 14 & 15;
    VkPipelineColorBlendStateCreateInfo bs = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    bs.attachmentCount = 1; bs.pAttachments = &ba;
    VkDynamicState dy[3] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS };
    VkPipelineDynamicStateCreateInfo di = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    di.dynamicStateCount = 3; di.pDynamicStates = dy;
    VkGraphicsPipelineCreateInfo ci = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    ci.stageCount = 2; ci.pStages = st; ci.pVertexInputState = &vi; ci.pInputAssemblyState = &ia; ci.pViewportState = &vs;
    ci.pRasterizationState = &rs; ci.pMultisampleState = &ms; ci.pDepthStencilState = &ds; ci.pColorBlendState = &bs; ci.pDynamicState = &di;
    ci.layout = vk_pl; ci.renderPass = k->pass;
    VPipe *q = &vk_pipes[vk_npipes];
    q->k = *k;
    double t0 = vk_ms_now();
    vk_check(p_vkCreateGraphicsPipelines(vkd, vk_pcache, 1, &ci, NULL, &q->p), "create pipeline");
    vk_st.pipes++; vk_st.pipe_ms += vk_ms_now() - t0;
    last = vk_npipes++;
    return q->p;
}

static VImg vk_copy, vk_native, vk_upimg, vk_fx, vk_white;
static VkPipelineLayout vk_bind_pl;  // layout for vk_bind (0: the ordinary one)
static void vk_bind(VkImageView view, VkSampler smp, VkBuffer ub, uint32_t uoff) {
    VFrame *f = vk_f();
    uint32_t h = (uint32_t)(((uintptr_t)view >> 4) * 31 ^ ((uintptr_t)smp >> 4) * 17 ^ ((uintptr_t)ub >> 4)) & (SET_HASH - 1);
    VSet *s = NULL;
    VkImageView view2 = vk_glow_view ? vk_glow_view : vk_white.view;
    h = (h + ((uint32_t)((uintptr_t)view2 >> 4) * 7)) & (SET_HASH - 1);
    for (int i = 0; i < SET_HASH; i++) {
        s = &f->set[(h + (uint32_t)i) & (SET_HASH - 1)];
        if (!s->set) break;
        if (s->view == view && s->view2 == view2 && s->smp == smp && s->buf == ub) goto bind;
    }
    if (s->set) fatal("Vulkan: too many descriptor sets");
    if (f->curpool >= f->npool || f->poolused >= SETS_PER_POOL) {
        if (f->curpool < f->npool) f->curpool++;
        f->poolused = 0;
        if (f->curpool >= f->npool) {
            if (f->npool == MAX_POOLS) fatal("Vulkan: too many descriptor pools");
            VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, SETS_PER_POOL }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * SETS_PER_POOL } };
            VkDescriptorPoolCreateInfo ci = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
            ci.maxSets = SETS_PER_POOL; ci.poolSizeCount = 2; ci.pPoolSizes = ps;
            vk_check(p_vkCreateDescriptorPool(vkd, &ci, NULL, &f->pool[f->npool++]), "create descriptor pool");
        }
    }
    VkDescriptorSetAllocateInfo ai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = f->pool[f->curpool]; ai.descriptorSetCount = 1; ai.pSetLayouts = &vk_dsl;
    vk_check(p_vkAllocateDescriptorSets(vkd, &ai, &s->set), "allocate descriptor set");
    f->poolused++; f->nset++;
    vk_st.sets++;
    s->view = view; s->view2 = view2; s->smp = smp; s->buf = ub;
    VkDescriptorBufferInfo bi = { ub, 0, sizeof(MainCB) };
    VkDescriptorImageInfo ii = { smp, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo i2 = { vk_smp[7], view2, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w[3] = { { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }, { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET }, { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET } };
    w[0].dstSet = s->set; w[0].descriptorCount = 1; w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; w[0].pBufferInfo = &bi;
    w[1].dstSet = s->set; w[1].dstBinding = 1; w[1].descriptorCount = 1; w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w[1].pImageInfo = &ii;
    w[2] = w[1]; w[2].dstBinding = 2; w[2].pImageInfo = &i2;
    p_vkUpdateDescriptorSets(vkd, 3, w, 0, NULL);
bind:
    p_vkCmdBindDescriptorSets(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk_bind_pl ? vk_bind_pl : vk_pl, 0, 1, &s->set, 1, &uoff);
}

#define BL_OFF (15u << 14)                                                     // no blending, all channels
#define BL_OF(src, dst, op, mask) (1u | (uint32_t)(src) << 1 | (uint32_t)(dst) << 6 | (uint32_t)(op) << 11 | (uint32_t)(mask) << 14)

static uint32_t vk_quad_blend;
// a rectangle (Vulkan's y points down) into the current pass
static void vk_quad(VkRenderPass pass, int samples, int shader, VkImageView src, int linear, int vw, int vh,
                    float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const float *qb) {
    VFrame *f = vk_f();
    VkBuffer vb, ub;
    VkDeviceSize vo, uo;
    QV v[4] = { { x0, y0, u0, v0 }, { x1, y0, u1, v0 }, { x0, y1, u0, v1 }, { x1, y1, u1, v1 } };
    memcpy(vk_alloc(sizeof(v), 16, &vb, &vo), v, sizeof(v));
    uint8_t *u = vk_alloc(sizeof(MainCB), vk_lim.minUniformBufferOffsetAlignment, &ub, &uo);
    memset(u, 0, sizeof(MainCB));
    memcpy(u, qb, 64);
    VPipeKey k;
    memset(&k, 0, sizeof(k));
    k.pass = pass; k.samples = (uint16_t)samples; k.shader = (uint8_t)shader; k.blend = vk_quad_blend ? vk_quad_blend : BL_OFF;
    VkPipeline p = vk_get_pipe(&k);
    p_vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
    vk_bound = p;
    VkViewport vp = { 0, 0, (float)vw, (float)vh, 0, 1 };
    VkRect2D sc = { { 0, 0 }, { (uint32_t)vw, (uint32_t)vh } };
    p_vkCmdSetViewport(f->cmd, 0, 1, &vp);
    p_vkCmdSetScissor(f->cmd, 0, 1, &sc);
    float bf[4] = { 0, 0, 0, 0 };
    p_vkCmdSetBlendConstants(f->cmd, bf);
    p_vkCmdBindVertexBuffers(f->cmd, 0, 1, &vb, &vo);
    vk_vb_bound = 0;
    vk_bind(src, vk_smp[(linear ? 1 : 0) | 6], ub, (uint32_t)uo);
    p_vkCmdDraw(f->cmd, 4, 1, 0, 0);
}
// whole-image step into an image
static void vk_blit(VImg *dst, int samples, int shader, VImg *src, int linear, float y0, float y1, float v0, float v1, float p0, float p1) {
    vk_to(src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_to(dst, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkRenderPass p = vk_get_pass(dst->fmt, samples, 0, 0, 0);
    vk_begin_pass(p, y0 <= -1 && y1 >= 1 ? vk_get_pass(dst->fmt, samples, 0, 0, 1) : p, vk_get_fb(p, dst->view, 0, dst->w, dst->h), dst->w, dst->h, 0);
    float qb[16] = { p0, p1 };
    qb[13] = vk_enc_in;
    vk_quad(p, samples, shader, src->view, linear, dst->w, dst->h, -1, y0, 1, y1, 0, v0, 1, v1, qb);
}

// ---------------------------------------------------------------- render targets

typedef struct {
    uint32_t base, fbw;
    int fmt, rows, cols, used, force_sync, dirty, msw, msh;  // msw, msh: drawn part of ms not yet in tex
    uint64_t sync_id, last_used;
    int ms_valid, ss_valid, has_ms;
    VImg ms, tex;
} VRT;
typedef struct { uint32_t base; int used; uint64_t last_used; VImg tex; } VDT;
#define MAX_VRT 24
#define MAX_VDT 16
static VRT vk_rt[MAX_VRT];
static VDT vk_dt[MAX_VDT];
static uint64_t vk_rt_clock;
static int vk_ms = 1;
#define VK_RTF VK_FORMAT_R8G8B8A8_UNORM

// A place in the new look is full of thin planks, ropes and fringes: 8 samples cost twice as much there as 4 and look the
// same. Until g_flush_id gets here there are at most 4; the other places keep what is set.
static uint64_t vk_ms4_until;
static int vk_ms_wanted(void) {
    int s = 1 << g_cfg.msaa;
    if (s > 4 && g_flush_id < vk_ms4_until) s = 4;
    if (g_gpu_res_req >= 6 && s > 2) s = 2;
    VkSampleCountFlags ok = vk_lim.framebufferColorSampleCounts & vk_lim.framebufferDepthSampleCounts;
    while (s > 1 && !(ok & (VkSampleCountFlags)s)) s >>= 1;
    return s;
}
static void vk_rt_free(VRT *r) { vk_img_free(&r->ms); vk_img_free(&r->tex); r->used = 0; }
static void vk_reset_targets(void) {
    vk_begin();
    for (int i = 0; i < MAX_VRT; i++) vk_rt_free(&vk_rt[i]);
    for (int i = 0; i < MAX_VDT; i++) { vk_img_free(&vk_dt[i].tex); vk_dt[i].used = 0; }
    vk_img_free(&vk_copy);
    vk_img_free(&vk_fx);
    g_gpu_res = g_gpu_res_req;
    vk_ms = vk_ms_wanted();
    log_msg("gpu: internal resolution %dx (%dx%d), %d samples", g_gpu_res, 480 * g_gpu_res, 272 * g_gpu_res, vk_ms);
}
static VRT *vk_rt_get(uint32_t base, uint32_t fbw, int fmt) {
    int dim = 512 * g_gpu_res, lru = 0;
    for (int i = 0; i < MAX_VRT; i++) {
        VRT *r = &vk_rt[i];
        if (r->used && r->base == base) {
            if (r->fbw != fbw || r->fmt != fmt) { r->fbw = fbw; r->fmt = fmt; r->force_sync = 1; r->rows = r->cols = 0; }
            r->last_used = ++vk_rt_clock;
            return r;
        }
        if (!r->used) { lru = i; break; }
        if (r->last_used < vk_rt[lru].last_used) lru = i;
    }
    VRT *r = &vk_rt[lru];
    vk_rt_free(r);
    memset(r, 0, sizeof(*r));
    if (!vk_img_make(&r->tex, dim, dim, vk_rtf, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                     VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) fatal("Vulkan: not enough memory for the picture. Choose a lower resolution.");
    vk_clear(&r->tex);
    r->ss_valid = 1;
    if (vk_ms > 1) {
        if (!vk_img_make(&r->ms, dim, dim, vk_rtf, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, vk_ms))
            fatal("Vulkan: not enough memory for anti-aliasing. Turn it off in the launcher.");
        r->has_ms = 1;
    }
    r->used = 1; r->base = base; r->fbw = fbw; r->fmt = fmt; r->force_sync = 1; r->last_used = ++vk_rt_clock;
    return r;
}
static VDT *vk_dt_get(uint32_t base) {
    int dim = 512 * g_gpu_res, lru = 0;
    for (int i = 0; i < MAX_VDT; i++) {
        VDT *d = &vk_dt[i];
        if (d->used && d->base == base) { d->last_used = ++vk_rt_clock; return d; }
        if (!d->used) { lru = i; break; }
        if (d->last_used < vk_dt[lru].last_used) lru = i;
    }
    VDT *d = &vk_dt[lru];
    vk_img_free(&d->tex);
    if (!vk_img_make(&d->tex, dim, dim, vk_depth_fmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, vk_ms))
        fatal("Vulkan: cannot create a depth buffer");
    vk_clear(&d->tex);
    d->used = 1; d->base = base; d->last_used = ++vk_rt_clock;
    return d;
}
static VRT *vk_rt_containing(uint32_t a) {
    for (int i = 0; i < MAX_VRT; i++) {
        VRT *r = &vk_rt[i];
        if (r->used && r->rows > 0 && a >= r->base && a < r->base + (uint32_t)r->rows * r->fbw * (uint32_t)tbpp(r->fmt)) return r;
    }
    return NULL;
}
static void vk_rt_ss(VRT *r) {
    if (!r->has_ms || r->ss_valid) return;
    vk_to(&r->ms, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_to(&r->tex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageResolve c = { 0 };
    c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    c.srcSubresource.layerCount = c.dstSubresource.layerCount = 1;
    c.extent.width = (uint32_t)(r->msw * g_gpu_res); c.extent.height = (uint32_t)(r->msh * g_gpu_res); c.extent.depth = 1;
    p_vkCmdResolveImage(vk_f()->cmd, r->ms.img, r->ms.lay, r->tex.img, r->tex.lay, 1, &c);
    r->ss_valid = 1;
    r->msw = r->msh = 0;
}
static void vk_rt_ms(VRT *r) {
    if (!r->has_ms || r->ms_valid) return;
    vk_blit(&r->ms, vk_ms, VS_QUAD, &r->tex, 0, -1, 1, 0, 1, -1, 0);
    r->ms_valid = 1;
}
static void vk_sync_up(VRT *r, int min_rows) {
    int rows = r->rows > min_rows ? r->rows : min_rows;
    if (rows > 512) rows = 512;
    int bpp = tbpp(r->fmt), w = r->fbw > 512 ? 512 : (int)r->fbw, lo = 1 << 30, hi = -1;
    for (int y = 0; y < rows; y++) {
        uint32_t off = (r->base & (VRAM_SPAN - 1)) + (uint32_t)y * r->fbw * bpp, len = (uint32_t)w * bpp;
        if (off + len > VRAM_SPAN) break;
        const uint8_t *v = ADDR(r->base + (uint32_t)y * r->fbw * bpp);
        if (r->force_sync || memcmp(v, g_mirror + off, len)) {
            memcpy(g_mirror + off, v, len);
            if (y < lo) lo = y;
            hi = y;
        }
    }
    r->force_sync = 0;
    if (hi < 0) return;
    vk_rt_ss(r);
    r->ms_valid = 0;
    rows_decode(r->base, r->fbw, r->fmt, lo, hi);
    vk_upload(&vk_upimg, g_up_buf, 512, lo, hi - lo + 1, 0);
    vk_blit(&r->tex, 1, VS_QUAD, &vk_upimg, 0, lo * 2.f / 512.f - 1.f, (hi + 1) * 2.f / 512.f - 1.f, lo / 512.f, (hi + 1) / 512.f, -1, 0);
    if (rows > r->rows) r->rows = rows;
}
// render target -> VRAM (box filtered down to PSP resolution); waits for the graphics card
static void vk_download(VRT *r) {
    if (!r->dirty || r->rows <= 0) return;
    vk_begin();
    vk_rt_ss(r);
    VImg *src = &r->tex;
    if (g_gpu_res > 1 || r->tex.fmt != VK_RTF) { vk_blit(&vk_native, 1, VS_DOWN, &r->tex, 0, -1, 1, 0, 1, 1, (float)g_gpu_res); src = &vk_native; }
    vk_to(src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_rb_make();
    VkBuffer b = vk_rb_buf;
    const uint8_t *map = vk_rb_map;
    VkBufferImageCopy c = { 0 };
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageExtent.width = 512; c.imageExtent.height = (uint32_t)r->rows; c.imageExtent.depth = 1;
    p_vkCmdCopyImageToBuffer(vk_f()->cmd, src->img, src->lay, b, 1, &c);
    VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT };
    p_vkCmdPipelineBarrier(vk_f()->cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
    vk_submit(0, 0, 1);
    int bpp = tbpp(r->fmt), w = r->fbw > 512 ? 512 : (int)r->fbw;
    for (int y = 0; y < r->rows; y++) {
        uint32_t o = (r->base & (VRAM_SPAN - 1)) + (uint32_t)y * r->fbw * bpp;
        if (o + (uint32_t)w * bpp > VRAM_SPAN) break;
        const uint32_t *s = (const uint32_t *)(map + (size_t)y * 512 * 4);
        uint8_t *v = ADDR(r->base + (uint32_t)y * r->fbw * bpp);
        for (int x = 0; x < w; x++) px_encode(v + x * bpp, s[x], r->fmt);
        memcpy(g_mirror + o, v, (size_t)w * bpp);
    }
    r->dirty = 0;
    vk_begin();
}
static void vk_download_all(void) { for (int i = 0; i < MAX_VRT; i++) if (vk_rt[i].used) vk_download(&vk_rt[i]); }

// ---------------------------------------------------------------- textures

typedef struct VTex {
    uint64_t key, checked, used_frame, born, hash[32];  // hash: of 32 strips (vk_tex_strips)
    int w, h, used, changed, up, late;  // late: its checksums wait until it stops changing
    VImg tex, big, hd;  // hd: from a texture pack (texpack.inc)
    struct HdJob *job;
    size_t hd_size;
    int hd_tried, hd_id;  // hd_id: 1 + its place in hd_list
    int rm_known;         // material for the remastered look (remaster.inc)
    int ui, ui_known;     // picture of the writing over the match (remaster_ui.inc)
    const struct RmMat *rm_mat;
} VTex;
#define MAX_VTEX 1024
static VTex vk_tex[MAX_VTEX];
static VTex *vk_tex_last;
static size_t vk_big_bytes;
static void vk_big_free(VTex *e) {
    if (!e->up) return;
    vk_big_bytes -= (size_t)e->w * e->up * e->h * e->up * 4;
    vk_img_free(&e->big);
    e->up = 0;
}
// Textures are compared in strips: some are declared larger than they are, and what lies behind changes all the time.
// Returns the range of rows that changed (0: none).
static int vk_tex_strips(VTex *e, const uint8_t *p, size_t bytes, int h, int *lo, int *hi) {
    int rows = (h + 31) / 32;
    rows = (rows + 7) / 8 * 8;
    size_t line = bytes / (size_t)h;
    *lo = h; *hi = 0;
    for (int y = 0, i = 0; y < h; y += rows, i++) {
        size_t from = line * (size_t)y, to = y + rows < h ? line * (size_t)(y + rows) : bytes;
        uint64_t v = hash_mem(p + from, to - from);
        if (v == e->hash[i]) continue;
        e->hash[i] = v;
        if (y < *lo) *lo = y;
        *hi = y + rows < h ? y + rows : h;
    }
    return *hi;
}
static int vk_bc, vk_astc;  // compressed textures the graphics unit knows: BC7 (PC), ASTC (phones)
#include "texpack.inc"
// Many states share one colour table: it is hashed once. Until the pool is recycled a table in it does not change.
static uint64_t vk_clut_hash(const uint32_t *t) {
    static uint64_t hash[CLUT_POOL];
    static uint32_t of[CLUT_POOL];  // epoch + 1
    if (t < g_clut_pool[0] || t >= g_clut_pool[CLUT_POOL - 1] + 512) return hash_mem(t, 512 * 4);
    int i = (int)((t - g_clut_pool[0]) / 512);
    if (of[i] != g_clut_epoch + 1) { hash[i] = hash_mem(t, 512 * 4); of[i] = g_clut_epoch + 1; }
    return hash[i];
}
static VTex *vk_tex_lookup(const DS *st, float *texs) {
    static const int bits[16] = { 16, 16, 16, 32, 4, 8, 16, 32, 4, 8, 8, 16, 16, 16, 16, 16 };
    int w = st->tex.w > 1024 ? 1024 : st->tex.w, h = st->tex.h > 1024 ? 1024 : st->tex.h;
    struct { uint32_t addr, bufw; int w, h, fmt, swz; uint64_t clut; uint32_t cs, cm, cst; } k;
    memset(&k, 0, sizeof(k));
    k.addr = st->tex.addr & 0x1FFFFFFF; k.bufw = st->tex.bufw; k.w = w; k.h = h; k.fmt = st->tex.fmt; k.swz = st->tex.swz;
    if (st->tex.fmt >= 4 && st->tex.fmt <= 7 && st->clut32) {
        k.clut = vk_clut_hash(st->clut32);
        k.cs = st->clut_shift; k.cm = st->clut_mask; k.cst = st->clut_start;
    }
    uint64_t key = hash_mem(&k, sizeof(k));
    size_t bytes = (size_t)st->tex.bufw * (size_t)h * bits[st->tex.fmt] / 8;
    if (bytes > (8u << 20)) bytes = 8u << 20;
    int pitch = (int)(st->tex.bufw * bits[st->tex.fmt] / 8);
    texs[0] = 1.f / w; texs[1] = 1.f / h; texs[2] = 0; texs[3] = 0;
    VTex *e = NULL;
    int lru = -1;
    static uint16_t where[4096];  // where it was last time
    uint16_t *hint = &where[(key ^ key >> 32) & 4095];
    if (vk_tex[*hint].used && vk_tex[*hint].key == key) e = &vk_tex[*hint];
    for (int i = 0; !e && i < MAX_VTEX; i++) {
        if (vk_tex[i].used && vk_tex[i].key == key) { e = &vk_tex[i]; *hint = (uint16_t)i; break; }
        if (!vk_tex[i].used && lru < 0) lru = i;
    }
    if (e) {
        e->used_frame = g_gpu_frame;
        if (e->checked != g_gpu_frame) {  // contents are checked once per frame
            e->checked = g_gpu_frame;
            int lo, hi;
            if (vk_tex_strips(e, ADDR(k.addr), bytes, h, &lo, &hi)) {
                e->changed++;
                vk_st.changed++;
                if (g_debug) { static int cnt; if (cnt++ % 200 == 0) log_msg("gpu: texture %08X %dx%d bufw %d fmt %d swz %d changed, rows %d to %d", k.addr, w, h, k.bufw, k.fmt, k.swz, lo, hi); }
                vk_big_free(e);
                rm_dropped(e->tex.view);
                // A picture that changes all the time and is nothing known: what it is, is looked up again when it rests.
                int late = e->changed > 8 && e->rm_known && !e->rm_mat && !(e->ui_known && e->ui) && !e->hd.img && !e->job;
                e->late = late ? 1 : 0;
                if (!late) e->rm_known = e->ui_known = 0;
                tex_decode_rows(st, w, lo, hi);
                vk_upload(&e->tex, g_tex_buf, w, lo, hi - lo, 1);
                if (!late) hd_load(e, st, ADDR(k.addr), pitch);
            } else if (e->late && ++e->late > 4) { e->late = e->rm_known = e->ui_known = 0; hd_load(e, st, ADDR(k.addr), pitch); }
        }
        if (g_cfg.texpack && !e->hd_tried) hd_load(e, st, ADDR(k.addr), pitch);  // the switch was turned on
        if (e->job) hd_poll(e);
        return vk_tex_last = e;
    }
    vk_st.miss++;
    if (lru < 0) {
        lru = 0;
        for (int i = 1; i < MAX_VTEX; i++) if (vk_tex[i].used_frame < vk_tex[lru].used_frame) lru = i;
    }
    e = &vk_tex[lru];
    vk_big_free(e);
    hd_free(e);
    VImg old = e->tex;
    int same = old.img && old.w == w && old.h == h && e->used_frame + 2 < g_gpu_frame;
    if (!same) vk_img_free(&e->tex);
    memset(e, 0, sizeof(*e));
    if (same) { e->tex = old; rm_dropped(old.view); }
    else if (!vk_img_make(&e->tex, w, h, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) return NULL;
    tex_decode(st, w, h);
    vk_upload(&e->tex, g_tex_buf, w, 0, h, 1);
    e->used = 1; e->key = key; e->w = w; e->h = h;
    int lo, hi;
    vk_tex_strips(e, ADDR(k.addr), bytes, h, &lo, &hi);
    hd_load(e, st, ADDR(k.addr), pitch);
    e->checked = e->used_frame = e->born = g_gpu_frame;
    return vk_tex_last = e;
}
// the enlarged version of a texture that never changed, for 2D drawing
static int vk_big_texture(VTex *e) {
    static uint64_t made_frame;
    static int made;
    if (e->up) return 1;
    if (e->changed || g_gpu_frame < e->born + 2) return 0;
    if (made_frame != g_gpu_frame) { made_frame = g_gpu_frame; made = 0; }
    int f = g_gpu_res >= 3 && e->w <= 256 && e->h <= 256 ? 4 : 2;
    if (made >= 4 || e->w > 512 || e->h > 512 || vk_big_bytes > (128u << 20)) return 0;
    VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    VImg mid = { 0 };
    if (!vk_img_make(&e->big, e->w * f, e->h * f, VK_RTF, use, 1)) { e->changed = 1; return 0; }
    if (f == 4) {
        if (!vk_img_make(&mid, e->w * 2, e->h * 2, VK_RTF, use, 1)) { vk_img_free(&e->big); e->changed = 1; return 0; }
        vk_blit(&mid, 1, VS_UP2, &e->tex, 0, -1, 1, 0, 1, 1, 0);
    }
    vk_blit(&e->big, 1, VS_UP2, f == 4 ? &mid : &e->tex, 0, -1, 1, 0, 1, 1, 0);
    vk_to(&e->big, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_img_free(&mid);
    made++;
    e->up = f;
    vk_big_bytes += (size_t)e->w * f * e->h * f * 4;
    return 1;
}
static VImg *vk_copy_of(VImg *m) {
    if (!vk_copy.img && !vk_img_make(&vk_copy, m->w, m->h, m->fmt, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 1)) return NULL;
    vk_to(m, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_to(&vk_copy, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy c = { 0 };
    c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    c.srcSubresource.layerCount = c.dstSubresource.layerCount = 1;
    c.extent.width = (uint32_t)m->w; c.extent.height = (uint32_t)m->h; c.extent.depth = 1;
    p_vkCmdCopyImage(vk_f()->cmd, m->img, m->lay, vk_copy.img, vk_copy.lay, 1, &c);
    return &vk_copy;
}
static VImg *vk_resolve_texture(const DS *st, MainCB *cb, VRT *cur) {
    uint32_t ta = st->tex.addr & 0x1FFFFFFF;
    VRT *src = vk_rt_containing(ta);
    if (src) {
        if (st->tex.fmt <= 3) {
            if (src->sync_id != g_flush_id) { vk_sync_up(src, 0); src->sync_id = g_flush_id; }
            uint32_t rowb = src->fbw * (uint32_t)tbpp(src->fmt), off = ta - src->base;
            vk_rt_ss(src);
            cb->texs[0] = cb->texs[1] = 1.f / 512.f;
            cb->texs[2] = (float)((off % rowb) / (uint32_t)tbpp(src->fmt));
            cb->texs[3] = (float)(off / rowb);
            cb->texr[0] = (float)st->tex.w; cb->texr[1] = (float)st->tex.h;
            cb->texr[2] = st->wrap_u ? 0.f : 1.f; cb->texr[3] = st->wrap_v ? 0.f : 1.f;
            return src == cur ? vk_copy_of(&cur->tex) : &src->tex;
        }
        vk_download(src);
    }
    VTex *e = vk_tex_lookup(st, cb->texs);
    return e ? (e->hd.img && g_cfg.texpack ? &e->hd : &e->tex) : NULL;
}

static VkShaderModule vk_module(const uint32_t *code, size_t n);
static GV *vk_gv;
#include "remaster.inc"

// ---------------------------------------------------------------- drawing a queue

// PSP blend factors. What the source is multiplied with happens in the shader (*srcmul); factors of the
// destination that Vulkan does not have use the second shader colour (*src1) if the device has it.
static int vk_src_factor(int sel, uint32_t fix, int *srcmul) {
    static const int tab[6] = { VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR, VK_BLEND_FACTOR_SRC_ALPHA,
                                VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA };
    if (sel < 6) return tab[sel];
    if (sel == 6 || sel == 7) { *srcmul = sel - 5; return VK_BLEND_FACTOR_ONE; }
    if (sel == 8) return VK_BLEND_FACTOR_DST_ALPHA;
    if (sel == 9) return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    fix &= 0xFFFFFF;
    if (fix == 0xFFFFFF) return VK_BLEND_FACTOR_ONE;
    if (fix == 0) return VK_BLEND_FACTOR_ZERO;
    *srcmul = 3;
    return VK_BLEND_FACTOR_ONE;
}
static int vk_dst_factor(int sel, uint32_t fix, int *src1, int srcmul) {
    static const int tab[6] = { VK_BLEND_FACTOR_SRC_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_SRC_ALPHA,
                                VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA };
    (void)srcmul;
    if (sel < 6) return tab[sel];
    if (sel == 6 || sel == 7) {
        if (vk_dual) { *src1 = sel - 5; return VK_BLEND_FACTOR_SRC1_COLOR; }
        return sel == 6 ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    }
    if (sel == 8) return VK_BLEND_FACTOR_DST_ALPHA;
    if (sel == 9) return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    fix &= 0xFFFFFF;
    if (fix == 0xFFFFFF) return VK_BLEND_FACTOR_ONE;
    if (fix == 0) return VK_BLEND_FACTOR_ZERO;
    return VK_BLEND_FACTOR_CONSTANT_COLOR;
}

static VkBuffer vk_vb;
static VkDeviceSize vk_vb_off;
static GV *vk_gv;

// anisotropic samplers for the chosen strength (made once each, so that the menu takes effect at once)
static VkSampler vk_aniso_sampler(int si) {
    static VkSampler made[5][8];
    VkSampler *q = &made[g_cfg.aniso > 4 ? 4 : g_cfg.aniso][si];
    if (*q) return *q;
    VkSamplerCreateInfo s = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; s.maxLod = VK_LOD_CLAMP_NONE;
    s.addressModeU = si & 2 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    s.addressModeV = si & 4 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    s.anisotropyEnable = VK_TRUE;
    s.maxAnisotropy = (float)(1 << g_cfg.aniso);
    if (s.maxAnisotropy > vk_lim.maxSamplerAnisotropy) s.maxAnisotropy = vk_lim.maxSamplerAnisotropy;
    if (s.maxAnisotropy < 1.f) s.maxAnisotropy = 1.f;
    vk_check(p_vkCreateSampler(vkd, &s, NULL, q), "sampler");
    return *q;
}
// clears by the game are rectangles, often several side by side: do they cover the whole part w x h of the picture?
static int vk_covers(const GV *v, int count, int w, int h) {
    float x = 0;
    if (count % 6) return 0;
    for (int i = 0; i < count; i += 6) {
        const GV *a = &v[i], *b = &v[i + 4];  // two opposite corners (emit_cmd)
        if (g_draw_cmd[i / 6].kind != CMD_SPRITE) return 0;
        float x0 = a->x < b->x ? a->x : b->x, x1 = a->x < b->x ? b->x : a->x, y0 = a->y < b->y ? a->y : b->y, y1 = a->y < b->y ? b->y : a->y;
        if (x0 > x || y0 > 0 || y1 < h) return 0;
        if (x1 > x) x = x1;
    }
    return x >= w;
}
static const float pl_pc[8] = { 1, 0, 0.55f, 0.45f };  // push constants of the untextured things
static int rm_bound;  // the corners with their places in the world are bound
// material of a run in the new look
static int rm_sky(const DS *st) {  // the painted sky: a plain dome far away
    const RV *v = &g_cmdr[g_draw_cmd - g_cmds].v[0];
    float d = 0;
    for (int k = 0; k < 3; k++) d += (v->w[k] - rm_c.cam[k]) * (v->w[k] - rm_c.cam[k]);
    return !st->P.tex && v->n[3] == 0 && d > 150.f * 150.f;
}
static void rm_run(const DS *st, const RmTex *t, int si) {
    const RmMat *m = t->mat;
    float pc[8] = { m ? (float)m->kind : 0.f, m ? m->relief : 0.35f, m ? m->rough : 0.6f, m ? m->shine : 0.35f, m && m->shared < 2 ? m->through : 0.f };
    if (!t->map) pc[1] = 0;
    if (rm_cloth && (rm_plank(t) == 4 || rm_plank(t) == 5)) pc[5] = 0.85f;  // thin cloth: its folds would throw ragged shadows on themselves
    if (rm_wood && rm_plank(t) == 8) { pc[0] = 0; pc[1] = 0.55f; pc[4] = 0; pc[6] = 0.60f; }  // straw
    if (rm_wood && rm_plank(t) == 7) pc[6] = 0.22f;  // wood of the huts
    if (rm_seat && rm_plank(t) > 11 && rm_plank(t) < RM_GONE) { pc[1] *= 0.45f; pc[5] = 0.30f; }  // umbrellas
    if (rm_plank(t) == 9) pc[0] = 0.25f;  // posts reach down to the ground of the sea
    if (m && (m->id == 0x7faf00281b2b3fc6ull || m->id == 0x947b0959a890d686ull)) { pc[4] = 0.60f; pc[5] = 0.45f; }  // surfboards: light through them keeps their colour strong from behind
    pc[7] = !m ? (st->tex.w == 32 && st->tex.h == 64 ? 0.40f : 0.14f) : m->id == 0x23e3bdd9b3c1f886ull ? 0.75f : m->shared == 2 ? (m->through == 3 ? 0.45f : 0.14f) : 0.f;  // flat spectators, players, ball
    VkSampler s = st->linear && g_cfg.aniso && vk_aniso_ok ? vk_aniso_sampler(si | 1) : vk_smp[si | 1];
    rm_bind(t->map ? t->map : vk_white.view, s, rm_ao[0].view);
    rm_push(pc);
    vk_bind_pl = rm_pl;
}
#include "remaster_ui.inc"

static void vk_draw_run(const DS *st, int first, int count) {
    const Pipe *p = &st->P;
    const RmTex *rm = rm_active && g_cmdr[g_draw_cmd - g_cmds].kind == 2 && p->ztest && !p->clear ? &rm_st[g_draw_cmd->state] : NULL;
    if (rm_active && g_cmdr[g_draw_cmd - g_cmds].kind && rm_kind(&rm_st[g_draw_cmd->state]) == 6) return;  // painted shadows
    if (ui_now) rm = NULL;  // written words are not lit
    int plank = rm && rm_floor ? rm_plank(rm) : 0;  // the floor: all planks at once in place of the first part of the sheet
    if (plank && (rm_floor & 1 << plank || plank >= RM_GONE)) return;
    // 8: as the game draws it; so are its sky and a shine without a texture that is only added to what is there
    if (rm && (rm_kind(rm) == 8 || rm_sky(st) || (!st->P.tex && p->blend && !p->zwrite && (p->bdst & 15) == 10))) rm = NULL;
    int N = g_gpu_res;
    VRT *rt = vk_rt_get(p->fb & 0x1FFFFFFF, p->fbw ? p->fbw : 512, p->fbfmt);
    int rows = p->sy2 + 1;
    if (rows > 512) rows = 512;
    if (rows > rt->rows) {
        if (rt->rows > 0 && rt->sync_id == g_flush_id) rt->sync_id = 0;
        rt->rows = rows;
    }
    int cols = p->sx2 < 480 ? 480 : p->sx2 == 480 ? 481 : 512;
    if (cols > rt->cols) rt->cols = cols;
    MainCB cb;
    memset(&cb, 0, sizeof(cb));
    VImg *tex = NULL;
    int big = 0, mine = 0, textured = p->tex && !p->clear;
    if (textured) {
        vk_tex_last = NULL;
        tex = vk_resolve_texture(st, &cb, rt);
        if (!tex) textured = 0;
        if (textured && ui_now) tex = ui_now;
        VImg *own = textured && vk_tex_last && vk_tex_last->rm_known ? rk_img(vk_tex_last->rm_mat) : NULL;
        if (own) { tex = own; mine = 1; }
        const SV *v0 = &g_draw_cmd->v[0], *v1 = &g_draw_cmd->v[1];
        if (textured && !ui_now && g_cfg.up2d && N > 1 && cb.texr[0] == 0.f && v0->iw == 1.f && v1->iw == 1.f && vk_tex_last && &vk_tex_last->tex == tex &&
            !font_is_text_texture(st->tex.addr, st->tex.bufw, st->tex.w, st->tex.h) && vk_big_texture(vk_tex_last)) {
            tex = &vk_tex_last->big;
            big = 1;
            cb.texs[2] = cb.texs[3] = vk_tex_last->up == 4 ? -0.375f : -0.25f;
        }
    }
    if (rt->sync_id != g_flush_id) { vk_sync_up(rt, 0); rt->sync_id = g_flush_id; }
    VDT *dt = vk_dt_get(p->zb & 0x1FFFFFFF);
    vk_rt_ms(rt);

    if (g_cfg.remaster && !g_rm_on && textured && vk_tex_last) {
        if (!vk_tex_last->rm_known) { vk_tex_last->rm_known = 1; vk_tex_last->rm_mat = rm_mat_of(st); if (vk_tex_last->rm_mat && g_debug) log_msg("remaster: material %d seen", (int)(vk_tex_last->rm_mat - rm_mats)); }
        if (vk_tex_last->rm_mat && !vk_tex_last->rm_mat->shared) rm_seen = g_flush_id;
    }
    if (g_rm_texdump && textured && vk_tex_last) rm_texdump(st, first, count);
    int src1 = 0, srcmul = 0, mask = 0;
    uint32_t blend, depth = 0;
    if (p->clear) {
        if (p->clear_flags & 1) mask |= 7;
        if (p->clear_flags & 2) mask |= 8;
        blend = (uint32_t)mask << 14;
        if (p->clear_flags & 4) depth = 1u | VK_COMPARE_OP_ALWAYS << 1 | 1u << 4;
    } else {
        if ((p->mask_rgb & 0xFF) != 0xFF) mask |= 1;
        if (((p->mask_rgb >> 8) & 0xFF) != 0xFF) mask |= 2;
        if (((p->mask_rgb >> 16) & 0xFF) != 0xFF) mask |= 4;
        if (p->mask_a != 0xFF && p->fbfmt != 0) mask |= 8;
        blend = (uint32_t)mask << 14;
        if (p->blend) {
            static const int ops[6] = { VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_REVERSE_SUBTRACT, VK_BLEND_OP_MIN, VK_BLEND_OP_MAX, VK_BLEND_OP_SUBTRACT };
            int op = ops[p->beq > 5 ? 0 : p->beq];
            int sf = vk_src_factor(p->bsrc, p->fixa, &srcmul), df = vk_dst_factor(p->bdst, p->fixb, &src1, srcmul);
            if (op == VK_BLEND_OP_MIN || op == VK_BLEND_OP_MAX) srcmul = 0;
            blend = BL_OF(sf, df, op, mask);
        }
        static const int funcs[8] = { VK_COMPARE_OP_NEVER, VK_COMPARE_OP_ALWAYS, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_NOT_EQUAL,
                                      VK_COMPARE_OP_LESS, VK_COMPARE_OP_LESS_OR_EQUAL, VK_COMPARE_OP_GREATER, VK_COMPARE_OP_GREATER_OR_EQUAL };
        if (p->ztest) depth = 1u | (uint32_t)funcs[p->zfunc & 7] << 1 | (p->zwrite ? 1u << 4 : 0);
    }
    unpack_f(p->envc, cb.envc);
    unpack_f(p->fogcol, cb.fogc);
    unpack_f(p->fixa | 0xFF000000u, cb.fixa);
    cb.f0[0] = textured; cb.f0[1] = p->texfunc; cb.f0[2] = p->texalpha; cb.f0[3] = p->dbl;
    cb.f1[0] = p->fog && !p->clear; cb.f1[1] = p->atest && !p->clear; cb.f1[2] = p->afunc; cb.f1[3] = p->clear;
    cb.f2[0] = p->aref; cb.f2[1] = p->amask; cb.f2[2] = src1;
    int hd = textured && vk_tex_last && (&vk_tex_last->hd == tex || ui_now || mine);
    // "alpha > 0": the compressed picture has specks of alpha 1 to 3 beside its edges; they would not be seen but
    // write depth, and what the game draws behind them later would be missing there
    if (hd && p->atest && p->afunc == 6 && p->aref < 8) cb.f2[0] = 8;
    cb.f2[3] = textured && !hd && g_cfg.sharp && N > 1 && st->tex.fmt == 4 && cb.texr[0] == 0.f &&
               font_is_text_texture(st->tex.addr, st->tex.bufw, st->tex.w, st->tex.h);
    if (g_hdr_chain && !p->clear && !(g_draw_cmd->v[0].iw == 1.f && g_draw_cmd->v[1].iw == 1.f)) cb.f2[3] |= 2;
    cb.vp[2] = 0.35f * g_cfg.hdr_boost / 100.f;
    cb.vp[0] = cb.vp[1] = 2.f / 512.f;
    cb.vp[3] = (float)srcmul;

    VFrame *f = vk_f();
    if (textured) vk_to(tex, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    else vk_to(&vk_white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    VImg *col = rt->has_ms ? &rt->ms : &rt->tex;
    vk_to(col, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    vk_to(&dt->tex, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);
    VkRenderPass pass = vk_get_pass(vk_rtf, vk_ms, 1, 0, 0), use = pass;
    VkFramebuffer fb = vk_get_fb(pass, col->view, dt->tex.view, col->w, col->h);
    int pw = rt->cols * N, ph = rt->rows * N;
    // the game allows drawing up to x = 480 and y = 272, one pixel more than the screen has and than it clears
    int cw = rt->cols == 481 ? 480 : rt->cols, ch = rt->rows == 273 ? 272 : rt->rows;
    if (p->clear && !vk_in_pass(pass, fb, pw, ph) && p->sx1 <= 0 && p->sy1 <= 0 && p->sx2 + 1 >= cw && p->sy2 + 1 >= ch &&
        vk_covers(vk_gv + first, count, cw, ch))
        use = vk_get_pass(vk_rtf, vk_ms, 1, 0, ((p->clear_flags & 3) == 3 ? 1 : 0) | (p->clear_flags & 4 ? 2 : 0));
    vk_begin_pass(pass, use, fb, pw, ph, use != pass ? 2 : 0);
    VPipeKey k;
    memset(&k, 0, sizeof(k));
    k.pass = pass; k.samples = (uint16_t)vk_ms; k.shader = src1 ? VS_DUAL : VS_MAIN; k.blend = blend; k.depth = (uint8_t)depth;
    if (plank == 6) {  // the mesh: seen through, whatever the game sets
        blend = BL_OF(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, mask);
        static int told; if (!told++ && g_debug) log_msg("remaster: net blend %d src %d dst %d atest %d func %d ref %d zwrite %d zfunc %d", p->blend, p->bsrc, p->bdst, p->atest, p->afunc, p->aref, p->zwrite, p->zfunc);
        cb.f0[0] = cb.f1[1] = 0;
        depth &= ~(1u << 4);  // hides nothing that is drawn later
    }
    VkPipeline pipe = rm ? rm_pipe(pass, plank == 6 ? RMP_PLANT : plank == 4 || plank == 5 || plank == 8 || plank > 11 ? RMP_CLOTH : plank ? RMP_FLOOR : src1 ? RMP_DUAL : RMP_MAIN, vk_ms, blend, (int)depth) : vk_get_pipe(&k);
    if (pipe != vk_bound) { p_vkCmdBindPipeline(f->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe); vk_bound = pipe; }
    VkViewport vp = { 0, 0, (float)(512 * N), (float)(512 * N), 0, 1 };
    int x1 = p->sx1 < 0 ? 0 : p->sx1, y1 = p->sy1 < 0 ? 0 : p->sy1, x2 = p->sx2 > 511 ? 511 : p->sx2, y2 = p->sy2 > 511 ? 511 : p->sy2;
    if (x2 < x1 || y2 < y1) return;
    VkRect2D sc = { { x1 * N, y1 * N }, { (uint32_t)((x2 + 1 - x1) * N), (uint32_t)((y2 + 1 - y1) * N) } };
    p_vkCmdSetViewport(f->cmd, 0, 1, &vp);
    p_vkCmdSetScissor(f->cmd, 0, 1, &sc);
    float bf[4];
    unpack_f(p->fixb | 0xFF000000u, bf);
    if (plank) cb.texs[0] = cb.texs[1] = 1.f;
    if (plank > 11) { cb.f1[1] = 1; cb.f1[2] = 6; cb.f2[0] = 110; cb.f2[1] = 255; }  // between the threads of the fringe there is nothing
    p_vkCmdSetBlendConstants(f->cmd, bf);
    VkBuffer vb, ub;
    VkDeviceSize vo, uo;
    if (!rm) memcpy(vk_alloc(sizeof(GV) * (size_t)count, sizeof(GV), &vb, &vo), vk_gv + first, sizeof(GV) * (size_t)count);
    memcpy(vk_alloc(sizeof(cb), vk_lim.minUniformBufferOffsetAlignment, &ub, &uo), &cb, sizeof(cb));
    if (rm) {
        if (vk_vb_bound != rm_vb || !rm_bound) {
            VkBuffer b2[2] = { rm_vb, rm_vb };
            VkDeviceSize o2[2] = { rm_gvo, rm_rvo };
            p_vkCmdBindVertexBuffers(f->cmd, 0, 2, b2, o2);
            vk_vb_bound = rm_vb;
            rm_bound = 1;
        }
    } else if (vb != vk_vb_bound || rm_bound) {
        rm_bound = 0; VkDeviceSize zero = 0; p_vkCmdBindVertexBuffers(f->cmd, 0, 1, &vb, &zero); vk_vb_bound = vb; }
    int si = (st->linear || big || hd ? 1 : 0) | (st->wrap_u ? 0 : 2) | (st->wrap_v ? 0 : 4);
    if (rm) rm_run(st, rm, si);
    if (plank == 6) rm_push(pl_pc);
    vk_bind(textured ? tex->view : vk_white.view, textured && st->linear && g_cfg.aniso && vk_aniso_ok ? vk_aniso_sampler(si) : vk_smp[si], ub, (uint32_t)uo);
    vk_bind_pl = 0;
    if (plank) {
        rm_floor |= 1 << plank;
        if (plank < 4) fl_draw(plank - 1);
        else if (plank > 10) se_draw(plank == 11 ? 0 : plank * 2 - 23, plank == 11 ? 1 : plank * 2 - 21);
        else if (plank > 6) wd_draw(plank - 7, plank - 6);
        else { int part = plank == 6 ? 3 : plank - 4; cl_draw(part, part + 1); }
        rm_bound = 0;
        vk_mark(plank < 4 ? "m-floor" : plank > 10 ? "m-seats" : plank > 6 ? "m-huts" : "m-cloth");
    }
    else p_vkCmdDraw(f->cmd, (uint32_t)count, 1, rm ? (uint32_t)first : (uint32_t)(vo / sizeof(GV)), 0);
    vk_st.draws++;
    if (rm && rm_rock == 1 && rm->mat && rm->mat->id == RC_ID && p->zwrite) {  // with the first thing of the same stone
        rm_rock = 2;
        rm_pipe_bind(rm_pipe(pass, RMP_CLOTH, vk_ms, blend, (int)depth));
        rc_draw();
        rm_bound = 0;
    }
    if (rm && rm_plants == 1 && rm_solid(st, &g_cmdr[g_draw_cmd - g_cmds], rm)) {  // with the first solid thing: what is see-through comes later
        rm_plants = 2;
        rm_pipe_bind(rm_pipe(pass, RMP_PLANT, vk_ms, BL_OFF, 1 | VK_COMPARE_OP_GREATER_OR_EQUAL << 1 | 1 << 4));
        MainCB pb;
        memset(&pb, 0, sizeof(pb));
        pb.f2[3] = cb.f2[3] & 2; pb.vp[2] = cb.vp[2];
        rm_bind(vk_white.view, vk_smp[1], rm_ao[0].view);
        rm_push(pl_pc);
        rm_bind0(&pb, vk_white.view, vk_smp[1]);
        vk_mark("picture");
        pl_draw(0);
        vk_mark("m-plants");
        if (rm_floor) fl_draw(3);
        if (rm_cloth) cl_draw(2, 3);
        if (rm_wood) wd_draw(4, 5);
        vk_mark("m-wood");
        if (rm_palm) pa_draw();
        vk_mark("m-palms");
        rm_bound = 0;
    }
    if (rt->has_ms) {
        rt->ss_valid = 0;
        if (rt->cols > rt->msw) rt->msw = rt->cols;
        if (rt->rows > rt->msh) rt->msh = rt->rows;
    }
    rt->dirty = 1;
}

static void vk_flush(void) {
    static int msaa_seen = -1;
    if (msaa_seen < 0 && g_gpu_res_req == g_gpu_res) vk_ms = vk_ms_wanted();
    if (g_gpu_res_req != g_gpu_res || (msaa_seen >= 0 && (msaa_seen != g_cfg.msaa || vk_ms != vk_ms_wanted()))) vk_reset_targets();
    msaa_seen = g_cfg.msaa;
    vk_begin();
    g_flush_id++;
    int nv = 0;
    for (int i = 0; i < g_ncmds; i++) {
        g_cmd_first[i] = nv;
        nv += g_cmd_count[i] = g_cmds[i].kind == CMD_TRI ? 3 : 6;
    }
    if (g_ncmds > 1500) run_job(vk_job_emit);
    else for (int i = 0; i < g_ncmds; i++) emit_cmd(&g_cmds[i], vk_gv + g_cmd_first[i]);
    ui_begin(&nv);
    rm_prepare(nv);
    rm_bound = 0;
    for (int i = 0; i < g_ncmds;) {
        int st = g_cmds[i].state, j = i, cnt = 0;
        while (j < g_ncmds && g_cmds[j].state == st && (!rm_active || g_cmdr[j].kind == g_cmdr[i].kind)) cnt += g_cmd_count[j++];
        g_draw_cmd = &g_cmds[i];
        if (ui_discs) ui_discs_before(i, j);
        if (ui_run(i, j)) { i = j; continue; }
        if (cnt) vk_draw_run(&g_states[st], g_cmd_first[i], cnt);
        i = j;
    }
    if (rm_active) vk_mark("picture");
    rm_active = 0;
    rm_after();
}

static int vk_block_transfer(uint32_t src, uint32_t dst, uint32_t sw, uint32_t dw, uint32_t sx, uint32_t sy,
                             uint32_t dx, uint32_t dy, uint32_t w, uint32_t h, uint32_t bpp) {
    uint32_t sa = (src + (sy * sw + sx) * bpp) & 0x1FFFFFFF, da = (dst + (dy * dw + dx) * bpp) & 0x1FFFFFFF;
    VRT *s = vk_rt_containing(sa), *d = vk_rt_containing(da);
    if (s && d && (uint32_t)tbpp(s->fmt) == bpp && (uint32_t)tbpp(d->fmt) == bpp && sw == s->fbw && dw == d->fbw) {
        int N = g_gpu_res;
        vk_begin();
        if (s->sync_id != g_flush_id) { vk_sync_up(s, 0); s->sync_id = g_flush_id; }
        if (d->sync_id != g_flush_id) { vk_sync_up(d, 0); d->sync_id = g_flush_id; }
        vk_rt_ss(s);
        vk_rt_ss(d);
        d->ms_valid = 0;
        uint32_t so = sa - s->base, doff = da - d->base, srow = s->fbw * bpp, drow = d->fbw * bpp;
        uint32_t px = (so % srow) / bpp, py = so / srow, qx = (doff % drow) / bpp, qy = doff / drow;
        if (px + w > 512) w = 512 - px;
        if (qx + w > 512) w = 512 - qx;
        if (py + h > 512) h = 512 - py;
        if (qy + h > 512) h = 512 - qy;
        VImg *from = s == d ? vk_copy_of(&s->tex) : &s->tex;
        if (!from) return 0;
        vk_to(from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        vk_to(&d->tex, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy c = { 0 };
        c.srcSubresource.aspectMask = c.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        c.srcSubresource.layerCount = c.dstSubresource.layerCount = 1;
        c.srcOffset.x = (int)px * N; c.srcOffset.y = (int)py * N; c.dstOffset.x = (int)qx * N; c.dstOffset.y = (int)qy * N;
        c.extent.width = w * (uint32_t)N; c.extent.height = h * (uint32_t)N; c.extent.depth = 1;
        p_vkCmdCopyImage(vk_f()->cmd, from->img, from->lay, d->tex.img, d->tex.lay, 1, &c);
        if ((int)(qy + h) > d->rows) d->rows = (int)(qy + h);
        d->dirty = 1;
        return 1;
    }
    if (s) vk_download(s);
    if (d) vk_download(d);
    return 0;
}

// ---------------------------------------------------------------- screen

// Generated pictures come as often as the screen shows them, or a little more often (60 on 59.94 Hz). A line of waiting
// pictures that is always full would stop the graphics card before every picture, and with it the game. So the line is
// counted: one more for each picture, one less for each turn of the screen; a generated one is only shown when there is
// room. Reckoned with slightly longer turns, a line that is fuller than thought gets shorter again.
static double vk_line, vk_line_t;
static int vk_line_room(void) {
#ifdef __ANDROID__
    VFrame *f = vk_f();  // the oldest work still on the way: starting another picture would wait for it
    if (!vk_rec && f->pending && (vq_busy(f->given) || p_vkGetFenceStatus(vkd, f->fence) != VK_SUCCESS)) return 0;
#endif
#ifndef __ANDROID__
    double platform_refresh(void);  // ms per turn
    static double turn, asked;
    double now = vk_ms_now();
    if (!g_cfg.vsync) return 1;
    if (!turn || now - asked > 2000) { asked = now; turn = platform_refresh() * 1.002; }
    vk_line -= (now - vk_line_t) / turn; vk_line_t = now;
    if (vk_line < 0) vk_line = 0;
    return vk_line < 0.3;
#else
    return 1;
#endif
}
static void vk_sc_destroy(void) {
    vk_idle();
    VQ_SET(vq_shown, 0);
    for (uint32_t i = 0; i < vk_sc_n; i++) {
        p_vkDestroyFramebuffer(vkd, vk_sc_fb[i], NULL);
        p_vkDestroyImageView(vkd, vk_sc_view[i], NULL);
        p_vkDestroySemaphore(vkd, vk_sc_done[i], NULL);
    }
    vk_sc_n = 0;
    if (vk_sc) p_vkDestroySwapchainKHR(vkd, vk_sc, NULL);
    vk_sc = 0;
}
static void vk_surface_destroy(void) {
    if (!vkd) return;
    vk_sc_destroy();
    if (vk_surf) p_vkDestroySurfaceKHR(vki, vk_surf, NULL);
    vk_surf = 0;
}
static PFN_vkGetInstanceProcAddr p_gipa;
#ifdef __ANDROID__
#include "vk_driver.inc"
#else
static void *g_vk_hwnd;
#endif
static int vk_surface_create(void) {
#ifdef __ANDROID__
    ANativeWindow *platform_window(void);
    VkAndroidSurfaceCreateInfoKHR ci = { VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR };
    ci.window = platform_window();
    if (!ci.window) return 0;
    PFN_vkCreateAndroidSurfaceKHR mk = (PFN_vkCreateAndroidSurfaceKHR)p_gipa(vki, "vkCreateAndroidSurfaceKHR");
#else
    VkWin32SurfaceCreateInfoKHR ci = { VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR };
    ci.hwnd = (HWND)g_vk_hwnd;
    ci.hinstance = GetModuleHandleA(NULL);
    PFN_vkCreateWin32SurfaceKHR mk = (PFN_vkCreateWin32SurfaceKHR)p_gipa(vki, "vkCreateWin32SurfaceKHR");
#endif
    return mk && mk(vki, &ci, NULL, &vk_surf) == VK_SUCCESS;
}
static int vk_vsync_made;
static int vk_sc_create(void) {
    if (!vk_surf && !vk_surface_create()) return 0;
    vk_sc_destroy();
    VkBool32 sup = 0;
    p_vkGetPhysicalDeviceSurfaceSupportKHR(vkp, vkqf, vk_surf, &sup);
    VkSurfaceCapabilitiesKHR cap;
    if (!sup || p_vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vkp, vk_surf, &cap) != VK_SUCCESS) { vk_surface_destroy(); return 0; }
    VkSurfaceFormatKHR fm[64];
    uint32_t nf = 64;
    p_vkGetPhysicalDeviceSurfaceFormatsKHR(vkp, vk_surf, &nf, fm);
    VkSurfaceFormatKHR pick = fm[0];
    for (uint32_t i = 0; i < nf; i++)
        if ((fm[i].format == VK_FORMAT_R8G8B8A8_UNORM || fm[i].format == VK_FORMAT_B8G8R8A8_UNORM) && fm[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { pick = fm[i]; break; }
    vk_sc_hdr = 0;
    for (int k = 0; k < 2 && g_hdr_chain && !vk_sc_hdr; k++) {
#ifdef __ANDROID__
        if (!k) continue;  // what "linear" means there depends on the version
#endif
        for (uint32_t i = 0; i < nf && !vk_sc_hdr; i++)
            if (k ? fm[i].format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 && fm[i].colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT
                  : fm[i].format == VK_FORMAT_R16G16B16A16_SFLOAT && fm[i].colorSpace == VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT) { pick = fm[i]; vk_sc_hdr = k + 1; }
    }
    VkPresentModeKHR pm[16], mode = VK_PRESENT_MODE_FIFO_KHR;
    uint32_t np = 16;
    p_vkGetPhysicalDeviceSurfacePresentModesKHR(vkp, vk_surf, &np, pm);
    if (!g_cfg.vsync)
        for (uint32_t i = 0; i < np; i++) if (pm[i] == VK_PRESENT_MODE_MAILBOX_KHR || (pm[i] == VK_PRESENT_MODE_IMMEDIATE_KHR && mode != VK_PRESENT_MODE_MAILBOX_KHR)) mode = pm[i];
    vk_vsync_made = g_cfg.vsync;
    vk_ext = cap.currentExtent;
    if (vk_ext.width == 0 || vk_ext.height == 0) return 0;
#ifdef __ANDROID__
    if (vk_ext.width == 0xFFFFFFFFu) {
        ANativeWindow *platform_window(void);
        vk_ext.width = (uint32_t)ANativeWindow_getWidth(platform_window()); vk_ext.height = (uint32_t)ANativeWindow_getHeight(platform_window());
    }
#endif
    VkSwapchainCreateInfoKHR ci = { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    ci.surface = vk_surf; ci.imageFormat = pick.format; ci.imageColorSpace = pick.colorSpace; ci.imageExtent = vk_ext; ci.imageArrayLayers = 1;
    ci.minImageCount = cap.minImageCount < 3 && (!cap.maxImageCount || cap.maxImageCount >= 3) ? 3 : cap.minImageCount;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    vk_sc_src = g_debug && vk_sc_hdr == 1 && (cap.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    if (vk_sc_src) ci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ci.preTransform = cap.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR : cap.currentTransform;
    for (uint32_t b = 1; b <= 8; b <<= 1) if (cap.supportedCompositeAlpha & b) { ci.compositeAlpha = (VkCompositeAlphaFlagBitsKHR)b; break; }
    ci.presentMode = mode; ci.clipped = VK_TRUE;
    if (p_vkCreateSwapchainKHR(vkd, &ci, NULL, &vk_sc) != VK_SUCCESS) { vk_sc = 0; vk_surface_destroy(); return 0; }
    vk_sc_fmt = pick.format;
    vk_sc_n = 8;
    p_vkGetSwapchainImagesKHR(vkd, vk_sc, &vk_sc_n, vk_sc_img);
    VkRenderPass pass = vk_get_pass(vk_sc_fmt, 1, 0, 1, 0);
    for (uint32_t i = 0; i < vk_sc_n; i++) {
        VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = vk_sc_img[i]; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = vk_sc_fmt;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; vi.subresourceRange.levelCount = vi.subresourceRange.layerCount = 1;
        vk_check(p_vkCreateImageView(vkd, &vi, NULL, &vk_sc_view[i]), "create view");
        VkFramebufferCreateInfo fi = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO };
        fi.renderPass = pass; fi.attachmentCount = 1; fi.pAttachments = &vk_sc_view[i]; fi.width = vk_ext.width; fi.height = vk_ext.height; fi.layers = 1;
        vk_check(p_vkCreateFramebuffer(vkd, &fi, NULL, &vk_sc_fb[i]), "create framebuffer");
        VkSemaphoreCreateInfo si = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        p_vkCreateSemaphore(vkd, &si, NULL, &vk_sc_done[i]);
    }
    vk_sc_old = 0;
    log_msg("gpu: screen %ux%u, %u pictures, mode %d, %s", vk_ext.width, vk_ext.height, vk_sc_n, (int)mode, vk_sc_hdr == 2 ? "HDR10" : vk_sc_hdr ? "HDR (linear)" : "no HDR");
    return 1;
}

static VImg *vk_display_source(uint32_t fb, int stride, int fmt, int *n) {
    fb &= 0x1FFFFFFF;
    for (int i = 0; i < MAX_VRT; i++) {
        VRT *r = &vk_rt[i];
        if (!r->used || r->base != fb || r->fbw != (uint32_t)stride || r->fmt != fmt) continue;
        if (g_gpu_res_req != g_gpu_res) { vk_reset_targets(); break; }
        vk_sync_up(r, 272);
        vk_rt_ss(r);
        *n = g_gpu_res;
        return &r->tex;
    }
    rows_decode(fb, (uint32_t)stride, fmt, 0, 271);
    vk_upload(&vk_upimg, g_up_buf, 512, 0, 272, 0);
    *n = 1;
    return &vk_upimg;
}

// a picture that is not shown: the work so far still has to be handed over
static void vk_skip(void) { vk_submit(0, 0, 0); g_gpu_frame++; }

// pictures over the game's: frame rate, sign of the character select (Windows; Android has views for it)
typedef struct { VImg img; int x, y, on; float alpha; } VOvl;
static VOvl vk_ovl[2];
static VImg vk_still;   // the whole window from the CPU (menu)
static void vk_ovl_set(int i, const uint32_t *px, int w, int h, int x, int y, float alpha) {
    VOvl *o = &vk_ovl[i];
    o->on = 0;
    if (!px) return;
    vk_begin();
    if (o->img.img && (o->img.w != w || o->img.h != h)) vk_img_free(&o->img);
    if (!o->img.img && !vk_img_make(&o->img, w, h, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) return;
    vk_upload(&o->img, px, w, 0, h, 0);
    o->x = x; o->y = y; o->alpha = alpha; o->on = 1;
}
static int vk_read_display(uint32_t fb, int stride, int fmt, uint32_t *dst) {
    vk_begin();
    int n;
    VImg *src = vk_display_source(fb, stride, fmt, &n);
    VkBuffer b;
    VkDeviceSize off;
    int w = 480 * n, h = 272 * n;
    const uint32_t *map = vk_alloc((VkDeviceSize)w * 4 * h, 16, &b, &off);
    VImg conv = { 0 };
    if (src->fmt != VK_RTF && vk_img_make(&conv, 512 * n, 512 * n, VK_RTF, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 1)) {
        vk_blit(&conv, 1, VS_QUAD, src, 0, -1, 1, 0, 1, 1, 0);  // HDR: an ordinary copy for the menu and screenshots
        src = &conv;
    }
    vk_to(src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy c = { 0 };
    c.bufferOffset = off;
    c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
    c.imageExtent.width = (uint32_t)w; c.imageExtent.height = (uint32_t)h; c.imageExtent.depth = 1;
    p_vkCmdCopyImageToBuffer(vk_f()->cmd, src->img, src->lay, b, 1, &c);
    vk_img_free(&conv);
    vk_submit(0, 0, 1);
    for (int i = 0; i < w * h; i++) dst[i] = to_bgrx(map[i]);
    return n;
}

// the settings of the last step to the screen as the shaders want them (qb[4..15]); colours 0: menu and texts
static void vk_out(int colours, float *qb) {
    memset(qb + 4, 0, 48);
    qb[4] = qb[5] = qb[6] = qb[8] = 1.f;
    if (colours) { qb[4] = g_cfg.bright / 100.f; qb[5] = g_cfg.contrast / 100.f; qb[6] = g_cfg.satur / 100.f; }
    if (vk_sc_hdr) {
        qb[8] = vk_sc_hdr + 1.f;
        qb[9] = gpu_hdr_white() / 80.f;
        qb[10] = g_hdr_max / 80.f;
        qb[12] = g_cfg.hdr_gamut / 100.f;
    }
}
// --debug: the brightness of the picture that goes to the screen (linear HDR)
static float half_f(uint16_t h) {
    int e = (h >> 10) & 31, m = h & 1023;
    float v = e ? ldexpf(1.f + m / 1024.f, e - 15) : ldexpf(m / 1024.f, -14);
    return h & 0x8000 ? -v : v;
}
static void hdr_measure(const uint16_t *px, int w, int h) {
    float mx = 0;
    double sum = 0;
    size_t cnt = 0, over = 0;
    for (int y = 0; y < h; y += 4)
        for (int x = 0; x < w; x += 4) {
            const uint16_t *q = px + ((size_t)y * w + x) * 4;
            float l = 0.2126f * half_f(q[0]) + 0.7152f * half_f(q[1]) + 0.0722f * half_f(q[2]);
            if (l > mx) mx = l;
            sum += l;
            cnt++;
            if (l * 80 > gpu_hdr_white() * 1.02f) over++;
        }
    log_msg("hdr: screen in HDR mode %d (up to %.0f nits), white %.0f, picture: brightest %.0f nits, average %.0f, %.1f%% brighter than white",
            hdr_on(), g_hdr_max, gpu_hdr_white(), mx * 80, sum / cnt * 80, over * 100.0 / cnt);
}

static VImg vk_gl[2];
static VImg *vk_glow_pass(VImg *src, int n) {
    for (int i = 0; i < 2; i++)
        if (!vk_gl[i].img && !vk_img_make(&vk_gl[i], 256, 256, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 1)) return NULL;
    vk_blit(&vk_gl[0], 1, VS_BRIGHT, src, 1, -1, 1, 0, 1, 1, (float)n * 0.6f);
    for (int k = 0; k < 2; k++) {
        vk_blit(&vk_gl[1], 1, VS_BLUR, &vk_gl[0], 1, -1, 1, 0, 1, 1, 1);
        vk_blit(&vk_gl[0], 1, VS_BLUR, &vk_gl[1], 1, -1, 1, 0, 1, 1, -1);
    }
    vk_to(&vk_gl[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return &vk_gl[0];
}
static VImg *vk_fxaa_pass(VImg *src, int n) {
    int dim = 512 * n;
    if (vk_fx.img && vk_fx.w != dim) vk_img_free(&vk_fx);
    if (!vk_fx.img && !vk_img_make(&vk_fx, dim, dim, vk_rtf, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 1)) return src;
    vk_blit(&vk_fx, 1, VS_FXAA, src, 1, -1, 1, 0, 1, 1, 0);
    return &vk_fx;
}

int g_gpu_novsync;
static void vk_cache_save(void);
static int vk_cache_pipes;
static int vk_held;              // the next picture of the screen is already there (fg_room)
static uint32_t vk_held_idx;
#include "framegen.inc"

// x, y, w, h: place in the window; w = 0: the whole window
static void vk_present(uint32_t fb, int stride, int fmt, int x, int y, int w, int h, int filter, int cover, VImg *still) {
    int32_t was = VQ_GET(vq_shown);  // what the screen said to the pictures before
    if (was) {
        VQ_SET(vq_shown, 0);
        if (was == VK_ERROR_OUT_OF_DATE_KHR) vk_sc_old = 1;
        else if (was == VK_ERROR_SURFACE_LOST_KHR) { vk_begin(); vk_submit(vk_held ? vk_f()->acq : 0, 0, 1); vk_held = 0; vk_surface_destroy(); }
    }
    vk_begin();
    int n = 0, full = 0;
    static DWORD last;
    if (g_gpu_novsync && vk_vsync_made && !still && GetTickCount() - last < 20) { vk_skip(); return; }  // fast loading: do not wait for the screen
    last = GetTickCount();
    VImg *src = still;
    if (!still) full = vk_fg_step(fb, stride, fmt, &n, &src);
    if (full == 2) return;      // the next picture is not due yet
    static DWORD saved;
    if (g_gpu_novsync && vk_npipes > vk_cache_pipes && GetTickCount() - saved > 10000) { saved = GetTickCount(); vk_cache_save(); }  // while the game loads
    if (!src && !full) {
        src = vk_display_source(fb, stride, fmt, &n);
        if (g_cfg.fxaa) src = vk_fxaa_pass(src, n);
    }
    if (src) vk_to(src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    for (int i = 0; i < 2; i++) if (vk_ovl[i].on) vk_to(&vk_ovl[i].img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_end_pass();
    static int hdr_seen = -1;
    if (g_hdr_chain) {
        int on = hdr_on();
        if (hdr_seen >= 0 && on != hdr_seen) {  // HDR was switched, or the window is on another screen now
            vk_submit(vk_held ? vk_f()->acq : 0, 0, 1);
            vk_held = 0;
            vk_surface_destroy();
            vk_begin();
        }
        hdr_seen = on;
    }
    if (vk_vsync_made != g_cfg.vsync) vk_sc_old = 1;
    if (!vk_sc || vk_sc_old) {
        vk_submit(vk_held ? vk_f()->acq : 0, 0, 1);
        vk_held = 0;
        if (!vk_sc_create()) { g_gpu_frame++; return; }
        vk_begin();
    }
    VFrame *f = vk_f();
    uint32_t idx = vk_held_idx;
    double t0 = vk_ms_now();
    if (!vk_held) vq_wait();
    VkResult r = vk_held ? VK_SUCCESS : p_vkAcquireNextImageKHR(vkd, vk_sc, 1000000000ull, f->acq, VK_NULL_HANDLE, &idx);
    vk_held = 0;
    t0 = vk_ms_now() - t0;
    vk_st.acquire += t0; g_vk_wait_ms += t0;
    if (r == VK_ERROR_OUT_OF_DATE_KHR) { vk_sc_old = 1; vk_skip(); return; }
    if (r == VK_ERROR_SURFACE_LOST_KHR) { vk_submit(0, 0, 1); vk_surface_destroy(); g_gpu_frame++; return; }
    if (r == VK_TIMEOUT || r == VK_NOT_READY) { vk_skip(); return; }
    vk_check(r, "next picture");
    int W = (int)vk_ext.width, H = (int)vk_ext.height;
    if (w <= 0) { x = y = 0; w = W; h = H; }
    vk_enc_in = full && g_hdr_chain ? 1.f : 0.f;
    VImg *glow = g_cfg.bloom && !still && !cover ? vk_glow_pass(src, n) : NULL;
    vk_enc_in = 0;
    vk_to(src, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    VkRenderPass pass = vk_get_pass(vk_sc_fmt, 1, 0, 1, 0);
    vk_begin_pass(pass, pass, vk_sc_fb[idx], W, H, 1);
    float qb[16] = { 1 };
    if (still) {
        vk_out(0, qb);
        vk_quad(pass, 1, VS_QUAD, src->view, 0, W, H, -1, -1, 1, 1, 0, 0, 1, 1, qb);
    } else if (!cover) {
        int up = filter == 2 && (w > 480 * n || h > 272 * n), same = w == 480 * n && h == 272 * n;
        vk_out(1, qb);
        qb[1] = !up ? 0.f : full ? -0.6f : 0.6f;
        if (glow) { vk_glow_view = glow->view; qb[7] = g_cfg.bloom / 100.f; }
        if (full && g_hdr_chain) qb[13] = 1.f;
        vk_quad(pass, 1, up ? VS_UP : VS_QUAD, src->view, filter && !same, W, H, x * 2.f / W - 1.f, y * 2.f / H - 1.f,
                (x + w) * 2.f / W - 1.f, (y + h) * 2.f / H - 1.f, 0, 0, full ? 1.f : 480.f / 512.f, full ? 1.f : 272.f / 512.f, qb);
        vk_glow_view = 0;
    }
    for (int i = 0; i < 2 && !still; i++) {
        VOvl *o = &vk_ovl[i];
        if (!o->on) continue;
        vk_out(0, qb);
        qb[0] = o->alpha; qb[1] = 0;
        vk_quad_blend = BL_OF(VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, 15);
        int m = h / 40 > 4 ? h / 40 : 4, ox = x + (i ? o->x : m), oy = y + (i ? o->y : m);
        vk_quad(pass, 1, VS_QUAD, o->img.view, 0, W, H, ox * 2.f / W - 1.f, oy * 2.f / H - 1.f, (ox + o->img.w) * 2.f / W - 1.f, (oy + o->img.h) * 2.f / H - 1.f, 0, 0, 1, 1, qb);
        vk_quad_blend = 0;
    }
    VkSemaphore done = vk_sc_done[idx];
    const uint16_t *meas = NULL;
    static DWORD meas_t;
    if (vk_sc_src && GetTickCount() - meas_t > 5000) {
        meas_t = GetTickCount();
        VkBuffer b;
        VkDeviceSize off;
        meas = vk_alloc((VkDeviceSize)W * 8 * H, 16, &b, &off);
        vk_end_pass();
        vk_barrier(f->cmd, vk_sc_img[idx], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy c = { 0 };
        c.bufferOffset = off;
        c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1;
        c.imageExtent.width = (uint32_t)W; c.imageExtent.height = (uint32_t)H; c.imageExtent.depth = 1;
        p_vkCmdCopyImageToBuffer(f->cmd, vk_sc_img[idx], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b, 1, &c);
        vk_barrier(f->cmd, vk_sc_img[idx], VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    }
    vk_submit(f->acq, done, meas != NULL);
    if (meas) hdr_measure(meas, W, H);
    VqJob j = { 1 };
    j.done = done; j.sc = vk_sc; j.idx = idx;
    t0 = vk_ms_now();
    vq_give(&j);
    vk_st.present += vk_ms_now() - t0;
    if (vk_line < 3) vk_line++;
    g_gpu_frame++;
}

// ---------------------------------------------------------------- start-up

static VkShaderModule vk_module(const uint32_t *code, size_t size) {
    VkShaderModuleCreateInfo ci = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    ci.codeSize = size; ci.pCode = code;
    VkShaderModule m = 0;
    vk_check(p_vkCreateShaderModule(vkd, &ci, NULL, &m), "create shader");
    return m;
}

// compiled shaders are kept in a file: the ones of the frame generation take seconds. The driver refuses the file
// if it is from another driver or graphics card.
static size_t vk_cache_size;
static int vk_cache_pipes;
static void vk_cache_path(char *p, size_t n) { snprintf(p, n, "%s\\shaders.cache", io_root()); }
static void vk_cache_load(void) {
    char path[MAX_PATH];
    vk_cache_path(path, sizeof(path));
    VkPipelineCacheCreateInfo pci = { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    void *d = NULL;
    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        rewind(f);
        if (n > 32 && n < (64 << 20) && (d = malloc((size_t)n)) != NULL && fread(d, 1, (size_t)n, f) == (size_t)n) {
            VkPhysicalDeviceProperties pr;
            p_vkGetPhysicalDeviceProperties(vkp, &pr);
            const uint32_t *h = d;  // length, version, vendor, device, uuid
            if (h[1] == 1 && h[2] == pr.vendorID && h[3] == pr.deviceID && !memcmp(h + 4, pr.pipelineCacheUUID, VK_UUID_SIZE)) {
                pci.initialDataSize = vk_cache_size = (size_t)n;
                pci.pInitialData = d;
            }
        }
        fclose(f);
    }
    if (p_vkCreatePipelineCache(vkd, &pci, NULL, &vk_pcache) != VK_SUCCESS) {
        pci.initialDataSize = 0; pci.pInitialData = NULL;
        p_vkCreatePipelineCache(vkd, &pci, NULL, &vk_pcache);
    }
    free(d);
}
static void vk_cache_save(void) {
    vk_cache_pipes = vk_npipes;
    size_t n = 0;
    char path[MAX_PATH];
    if (p_vkGetPipelineCacheData(vkd, vk_pcache, &n, NULL) != VK_SUCCESS || n <= vk_cache_size) return;
    void *d = malloc(n);
    vk_cache_path(path, sizeof(path));
    FILE *f = d && p_vkGetPipelineCacheData(vkd, vk_pcache, &n, d) == VK_SUCCESS ? fopen(path, "wb") : NULL;
    if (f) { fwrite(d, 1, n, f); fclose(f); vk_cache_size = n; }
    free(d);
}

int vk_init(void) {
#ifdef __ANDROID__
    HMODULE lib = LoadLibraryA("vulkan-1.dll");  // libvulkan.so
    const char *surf_ext = "VK_KHR_android_surface";
#else
    HMODULE lib = LoadLibraryA("vulkan-1.dll");
    const char *surf_ext = "VK_KHR_win32_surface";
#endif
    p_gipa = lib ? (PFN_vkGetInstanceProcAddr)GetProcAddress(lib, "vkGetInstanceProcAddr") : NULL;
    int own = 0;  // a driver of the user
#ifdef __ANDROID__
    if (g_drv_path[0]) {
        p_gipa = drv_load();
        if (!p_gipa) return 0;
        own = 1;
    }
#endif
    if (!p_gipa) { log_msg("gpu: no Vulkan on this device"); return 0; }
    PFN_vkCreateInstance mk = p_gipa ? (PFN_vkCreateInstance)p_gipa(NULL, "vkCreateInstance") : NULL;
    if (!mk) return 0;
    const char *iext[8] = { "VK_KHR_surface", surf_ext };
    uint32_t niext = own ? 0 : 2;
    int has_cs = own;
    if (!own) {
        PFN_vkEnumerateInstanceExtensionProperties en = (PFN_vkEnumerateInstanceExtensionProperties)p_gipa(NULL, "vkEnumerateInstanceExtensionProperties");
        uint32_t ne = 0;
        VkExtensionProperties *ep = NULL;
        if (en && en(NULL, &ne, NULL) == VK_SUCCESS && ne && (ep = calloc(ne, sizeof(*ep))) != NULL) en(NULL, &ne, ep);
        for (uint32_t i = 0; ep && i < ne; i++) if (!strcmp(ep[i].extensionName, "VK_EXT_swapchain_colorspace")) has_cs = 1;
        free(ep);
        if (has_cs) iext[niext++] = "VK_EXT_swapchain_colorspace";
    }
    VkApplicationInfo ai = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    ai.pApplicationName = "TennisRecomp"; ai.apiVersion = VK_API_VERSION_1_0;
    PFN_vkEnumerateInstanceVersion iver = (PFN_vkEnumerateInstanceVersion)p_gipa(NULL, "vkEnumerateInstanceVersion");
    uint32_t inst_ver = VK_API_VERSION_1_0;
    if (iver && iver(&inst_ver) == VK_SUCCESS && inst_ver >= VK_API_VERSION_1_1) ai.apiVersion = VK_API_VERSION_1_1;  // to ask for 16 bit maths
    VkInstanceCreateInfo ici = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ici.pApplicationInfo = &ai; ici.enabledExtensionCount = niext; ici.ppEnabledExtensionNames = iext;
    if (mk(&ici, NULL, &vki) != VK_SUCCESS) { log_msg("gpu: Vulkan instance failed"); return 0; }
#define X(n) p_##n = (PFN_##n)p_gipa(vki, #n); if (!p_##n) { log_msg("gpu: %s missing", #n); return 0; }
    VK_FUNCS_I(X)
#undef X
    VkPhysicalDevice pd[8];
    uint32_t npd = 8;
    p_vkEnumeratePhysicalDevices(vki, &npd, pd);
    int best = -1;
    VkPhysicalDeviceProperties pr;
    for (uint32_t i = 0; i < npd; i++) {
        p_vkGetPhysicalDeviceProperties(pd[i], &pr);
        int score = pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
        if (score > best) { best = score; vkp = pd[i]; }
    }
    if (!vkp) { log_msg("gpu: no Vulkan device"); return 0; }
    p_vkGetPhysicalDeviceProperties(vkp, &pr);
    vk_lim = pr.limits;
    p_vkGetPhysicalDeviceMemoryProperties(vkp, &vk_memp);
    VkPhysicalDeviceFeatures ft, en = { 0 };
    p_vkGetPhysicalDeviceFeatures(vkp, &ft);
    vk_dual = en.dualSrcBlend = ft.dualSrcBlend;
    vk_aniso_ok = en.samplerAnisotropy = ft.samplerAnisotropy;
    vk_bc = en.textureCompressionBC = ft.textureCompressionBC;
    vk_astc = en.textureCompressionASTC_LDR = ft.textureCompressionASTC_LDR;
    vk_wwf = en.shaderStorageImageWriteWithoutFormat = ft.shaderStorageImageWriteWithoutFormat;
    VkQueueFamilyProperties qf[16];
    uint32_t nq = 16;
    p_vkGetPhysicalDeviceQueueFamilyProperties(vkp, &nq, qf);
    vkqf = ~0u;
    for (uint32_t i = 0; i < nq && vkqf == ~0u; i++) if ((qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (qf[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) vkqf = i;
    vk_compute = vkqf != ~0u;
    for (uint32_t i = 0; i < nq && vkqf == ~0u; i++) if (qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) vkqf = i;
    if (vkqf == ~0u) return 0;
    float prio = 1.f;
    VkDeviceQueueCreateInfo qi = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    qi.queueFamilyIndex = vkqf; qi.queueCount = 1; qi.pQueuePriorities = &prio;
    const char *dext[2] = { own ? "VK_ANDROID_native_buffer" : "VK_KHR_swapchain" };
    VkDeviceCreateInfo dci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qi; dci.enabledExtensionCount = 1; dci.ppEnabledExtensionNames = dext; dci.pEnabledFeatures = &en;
    // 16 bit maths in shaders: the generated pictures have shaders for it, which suit some drivers better (Turnip)
    VkPhysicalDeviceShaderFloat16Int8Features f16 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT16_INT8_FEATURES };
    PFN_vkGetPhysicalDeviceFeatures2 feat2 = (PFN_vkGetPhysicalDeviceFeatures2)p_gipa(vki, "vkGetPhysicalDeviceFeatures2");
    PFN_vkEnumerateDeviceExtensionProperties dexts = (PFN_vkEnumerateDeviceExtensionProperties)p_gipa(vki, "vkEnumerateDeviceExtensionProperties");
    // only with a driver of the user for now: the phone's own drivers run the 32 bit shaders well
    if (own && ai.apiVersion >= VK_API_VERSION_1_1 && pr.apiVersion >= VK_API_VERSION_1_1 && feat2 && dexts) {
        uint32_t ne = 0;
        VkExtensionProperties *ep = NULL;
        if (dexts(vkp, NULL, &ne, NULL) == VK_SUCCESS && ne && (ep = calloc(ne, sizeof(*ep))) != NULL) dexts(vkp, NULL, &ne, ep);
        int has = 0;
        for (uint32_t i = 0; ep && i < ne; i++) if (!strcmp(ep[i].extensionName, "VK_KHR_shader_float16_int8")) has = 1;
        free(ep);
        if (has) {
            VkPhysicalDeviceFeatures2 f2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
            f2.pNext = &f16;
            feat2(vkp, &f2);
            if (f16.shaderFloat16) {
                f16.shaderInt8 = VK_FALSE;
                f16.pNext = NULL;
                dci.pNext = &f16;
                dext[dci.enabledExtensionCount++] = "VK_KHR_shader_float16_int8";
                vk_f16 = 1;
            }
        }
    }
    if (p_vkCreateDevice(vkp, &dci, NULL, &vkd) != VK_SUCCESS) { log_msg("gpu: Vulkan device failed"); return 0; }
#ifdef __ANDROID__
    if (own && !drv_device()) { log_msg("driver: cannot show pictures"); return 0; }
#endif
#define X(n) p_##n = (PFN_##n)p_vkGetDeviceProcAddr(vkd, #n); if (!p_##n) { log_msg("gpu: %s missing", #n); return 0; }
    VK_FUNCS_D(X)
#undef X
    p_vkGetDeviceQueue(vkd, vkqf, 0, &vkq);
    static const VkFormat df[3] = { VK_FORMAT_D32_SFLOAT, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D16_UNORM };
    for (int i = 0; i < 3 && !vk_depth_fmt; i++) {
        VkFormatProperties fp;
        p_vkGetPhysicalDeviceFormatProperties(vkp, df[i], &fp);
        if (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) vk_depth_fmt = df[i];
    }
    log_msg("gpu: Vulkan %u.%u on %s (two colours %d, depth format %d)", VK_VERSION_MAJOR(pr.apiVersion), VK_VERSION_MINOR(pr.apiVersion),
            pr.deviceName, vk_dual, (int)vk_depth_fmt);
    VkCommandPoolCreateInfo cpi = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; cpi.queueFamilyIndex = vkqf;
    for (int i = 0; i < VK_FRAMES; i++) {
        VkCommandBufferAllocateInfo ca = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
        vk_check(p_vkCreateCommandPool(vkd, &cpi, NULL, &vk_cpool[i]), "command pool");
        ca.commandPool = vk_cpool[i]; ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ca.commandBufferCount = 1;
        p_vkAllocateCommandBuffers(vkd, &ca, &vk_fr[i].cmd);
        p_vkAllocateCommandBuffers(vkd, &ca, &vk_fr[i].up);
        VkFenceCreateInfo fi = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
        p_vkCreateFence(vkd, &fi, NULL, &vk_fr[i].fence);
        VkSemaphoreCreateInfo si = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        p_vkCreateSemaphore(vkd, &si, NULL, &vk_fr[i].acq);
    }
#ifdef __ANDROID__
    int timing = 1;
#else
    int timing = g_debug;
#endif
    if (timing && vk_lim.timestampComputeAndGraphics) {
        VkQueryPoolCreateInfo qc = { VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
        qc.queryType = VK_QUERY_TYPE_TIMESTAMP; qc.queryCount = VK_QUERIES * VK_FRAMES;
        if (p_vkCreateQueryPool(vkd, &qc, NULL, &vk_qp) != VK_SUCCESS) vk_qp = 0;
    }
    VkDescriptorSetLayoutBinding bd[3] = { { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
                                           { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
                                           { 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL } };
    VkDescriptorSetLayoutCreateInfo li = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    li.bindingCount = 3; li.pBindings = bd;
    vk_check(p_vkCreateDescriptorSetLayout(vkd, &li, NULL, &vk_dsl), "set layout");
    VkPipelineLayoutCreateInfo pli = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    pli.setLayoutCount = 1; pli.pSetLayouts = &vk_dsl;
    vk_check(p_vkCreatePipelineLayout(vkd, &pli, NULL, &vk_pl), "pipeline layout");
    vk_cache_load();
    for (int i = 0; i < 8; i++) {
        VkSamplerCreateInfo s = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        s.magFilter = s.minFilter = i & 1 ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
        s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; s.maxLod = VK_LOD_CLAMP_NONE;
        s.addressModeU = i & 2 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        s.addressModeV = i & 4 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        vk_check(p_vkCreateSampler(vkd, &s, NULL, &vk_smp[i]), "sampler");
    }
#define MOD(n) vk_module(spv_##n, sizeof(spv_##n))
    vk_mod_vmain = MOD(main_vert); vk_mod_vquad = MOD(quad_vert);
    vk_mod_f[VS_MAIN] = MOD(main_frag);
    vk_mod_f[VS_DUAL] = vk_dual ? MOD(main_frag_dual) : vk_mod_f[VS_MAIN];
    vk_mod_f[VS_QUAD] = MOD(quad_frag); vk_mod_f[VS_DOWN] = MOD(down_frag); vk_mod_f[VS_UP] = MOD(up_frag);
    vk_mod_f[VS_FXAA] = MOD(fxaa_frag); vk_mod_f[VS_UP2] = MOD(up2_frag);
    vk_mod_f[VS_BRIGHT] = MOD(bright_frag); vk_mod_f[VS_BLUR] = MOD(blur_frag); vk_mod_f[VS_ENC] = MOD(enc_frag);
#undef MOD
    g_cmd_first = malloc(sizeof(int) * MAX_CMDS);
    g_cmd_count = malloc(sizeof(int) * MAX_CMDS);
    vk_gv = malloc(sizeof(GV) * GV_MAX);
    (void)vk_vb; (void)vk_vb_off;
    vk_begin();
    if (!vk_img_make(&vk_upimg, 512, 512, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1) ||
        !vk_img_make(&vk_native, 512, 512, VK_RTF, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 1) ||
        !vk_img_make(&vk_white, 4, 4, VK_RTF, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) return 0;
    vk_clear(&vk_upimg);
    uint32_t white[16];
    memset(white, 255, sizeof(white));
    vk_upload(&vk_white, white, 4, 0, 4, 0);
    vk_to(&vk_white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    if (g_cfg.hdr && has_cs) {  // whether the screen shows it: vk_sc_create
        g_hdr_chain = 1;
        vk_rtf = VK_FORMAT_R16G16B16A16_SFLOAT;
    }
    g_gpu = 1;
    g_res = g_res_req = 1;
    if (g_cfg.framegen) fg_load();
    return 1;
}

void gpu_close(void) { if (vk_npipes > vk_cache_pipes) vk_cache_save(); }
int gpu_res(void) { return g_gpu_res; }
void gpu_skip_present(void) { vk_skip(); }
#ifdef __ANDROID__
static int hdr_on(void) { return g_hdr_chain; }
float gpu_hdr_white(void) { return g_cfg.hdr_white ? (float)g_cfg.hdr_white : 203.f; }
void gpu_hdr_max(float nits) { if (nits > 100) g_hdr_max = nits; }
int render_gpu_init(void *hwnd) {
    (void)hwnd;
    int ok = vk_init();
    if (g_drv_path[0]) {
        g_drv_state = ok ? 1 : -1;
        if (!ok) {
            log_msg("driver: does not work here, the phone's own is used");
            g_drv_path[0] = 0;
            vki = NULL; vkp = NULL; vkd = NULL;
            vk_depth_fmt = 0;
            ok = vk_init();
        }
    }
    return ok;
}
void gpu_resize(int cw, int ch) { (void)cw; (void)ch; if (g_gpu) { if (vk_rec) vk_submit(0, 0, 1); if (vk_npipes > vk_cache_pipes) vk_cache_save(); vk_surface_destroy(); } }
int platform_covered(void);
void gpu_present(uint32_t fb, int stride, int fmt, int x, int y, int w, int h, int filter) { vk_present(fb, stride, fmt, x, y, w, h, filter, platform_covered(), NULL); }
#else
#include "vk_win.inc"
#endif
