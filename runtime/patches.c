// Native patches called from the generated code (tools/recomp.py HOOKS).
#include "cpu.h"

// picture format: the camera's vertical frustum is scaled by (480/272) / target aspect, so a narrower
// format (3:2, 4:3) shows more at the top and bottom instead of cutting the sides ("Vert+"); the
// picture is then shown in that format (platform_win.c). 1.0 = the PSP's own 16:9.
float g_aspect_k = 1.0f;
void hook_aspect(Ctx *c) { c->f[1].f *= g_aspect_k; }
// wide formats (19.5:9): the horizontal frustum grows by target aspect / (480/272) instead ("Hor+")
float g_aspect_x = 1.0f;
void hook_aspect_x(Ctx *c) { c->f[1].f *= g_aspect_x; }
void aspect_set(float ratio) {  // width / height of the shown picture
    float k = ratio / (480.f / 272.f);
    g_aspect_k = k < 0.999f ? 1.f / k : 1.f;
    g_aspect_x = k > 1.001f ? k : 1.f;
}
