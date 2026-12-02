#pragma once
#include <stdarg.h>
void log_msg(const char *fmt, ...);
void fatal(const char *fmt, ...);
extern int g_log_hle;
extern int g_debug;  // --debug: verbose diagnostics (thread dumps, file opens, thread lifecycle)
