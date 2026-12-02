// Native patches called from the generated code (tools/recomp.py HOOKS).
#include "cpu.h"

// picture format: the camera's vertical frustum is scaled by (480/272) / target aspect, so a narrower
// format (3:2, 4:3) shows more at the top and bottom instead of cutting the sides ("Vert+"); the
// picture is then shown in that format (platform_win.c). 1.0 = the PSP's own 16:9.
float g_aspect_k = 1.0f;
void hook_aspect(Ctx *c) { c->f[1].f *= g_aspect_k; }
