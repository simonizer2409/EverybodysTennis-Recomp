// The few Windows functions the runtime uses, for Android (compat.c). Only what is needed.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <math.h>

typedef uint32_t DWORD, ULONG, UINT, NTSTATUS32;
typedef int32_t LONG, BOOL;
typedef int64_t LONG64, LONGLONG;
typedef uint16_t WORD, WCHAR;
typedef uint8_t BYTE;
typedef void *HANDLE, *LPVOID, *HMODULE, *HDC, *HFONT, *HGDIOBJ, *FARPROC;
typedef char *LPSTR;
typedef uintptr_t DWORD_PTR;
#define VOID void
#define WINAPI
#define CALLBACK
#define TRUE 1
#define FALSE 0
#define INFINITE 0xFFFFFFFFu
#define MAX_PATH 520
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)

typedef union { struct { uint32_t LowPart; int32_t HighPart; }; int64_t QuadPart; } LARGE_INTEGER;
typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME;
typedef struct { LONG Bias; } TIME_ZONE_INFORMATION;
typedef struct { DWORD dwNumberOfProcessors; } SYSTEM_INFO;

// time
void QueryPerformanceFrequency(LARGE_INTEGER *f);
void QueryPerformanceCounter(LARGE_INTEGER *c);
DWORD GetTickCount(void);
void Sleep(DWORD ms);
void GetSystemTimeAsFileTime(FILETIME *ft);
int FileTimeToLocalFileTime(const FILETIME *a, FILETIME *b);
int FileTimeToSystemTime(const FILETIME *ft, SYSTEMTIME *s);
int SystemTimeToFileTime(const SYSTEMTIME *s, FILETIME *ft);
void GetLocalTime(SYSTEMTIME *s);
DWORD GetTimeZoneInformation(TIME_ZONE_INFORMATION *tz);
#define timeBeginPeriod(x) ((void)0)

// threads
typedef DWORD (*LPTHREAD_START_ROUTINE)(LPVOID);
HANDLE CreateThread(void *sa, size_t stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, DWORD *id);
HANDLE CreateEventA(void *sa, int manual, int initial, const char *name);
int SetEvent(HANDLE h);
DWORD WaitForSingleObject(HANDLE h, DWORD ms);
DWORD WaitForMultipleObjects(DWORD n, const HANDLE *h, int all, DWORD ms);
#define SetThreadPriority(h, p) ((void)(h))
#define GetCurrentThread() ((HANDLE)0)
#define THREAD_PRIORITY_TIME_CRITICAL 15
#define THREAD_PRIORITY_ABOVE_NORMAL 1
#define THREAD_PRIORITY_BELOW_NORMAL -1
#define CloseHandle(h) ((void)(h))
void GetSystemInfo(SYSTEM_INFO *si);
typedef struct { void *m; } CRITICAL_SECTION;
void InitializeCriticalSection(CRITICAL_SECTION *c);
void EnterCriticalSection(CRITICAL_SECTION *c);
void LeaveCriticalSection(CRITICAL_SECTION *c);
#define InterlockedIncrement(p) __atomic_add_fetch((p), 1, __ATOMIC_SEQ_CST)
#define InterlockedExchange(p, v) __atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST)
#define InterlockedExchange64(p, v) __atomic_exchange_n((p), (v), __ATOMIC_SEQ_CST)
void ExitProcess(int code);

// fibers
#define FIBER_FLAG_FLOAT_SWITCH 1
LPVOID ConvertThreadToFiberEx(LPVOID p, DWORD flags);
LPVOID CreateFiberEx(size_t commit, size_t reserve, DWORD flags, void (*fn)(LPVOID), LPVOID arg);
void SwitchToFiber(LPVOID f);
void DeleteFiber(LPVOID f);

// files: paths of the runtime use '\'
FILE *compat_fopen(const char *path, const char *mode);
int compat_remove(const char *path);
int compat_rename(const char *a, const char *b);
int _mkdir(const char *path);
int _rmdir(const char *path);
#define fopen compat_fopen
#define remove compat_remove
#define rename compat_rename
#define _fseeki64 fseeko
#define _ftelli64 ftello
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu
#define FILE_ATTRIBUTE_DIRECTORY 0x10u
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; } WIN32_FILE_ATTRIBUTE_DATA;
typedef struct { DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow; char cFileName[260]; } WIN32_FIND_DATAA;
enum { GetFileExInfoStandard };
DWORD GetFileAttributesA(const char *p);
int GetFileAttributesExA(const char *p, int level, WIN32_FILE_ATTRIBUTE_DATA *d);
HANDLE FindFirstFileA(const char *pattern, WIN32_FIND_DATAA *d);
int FindNextFileA(HANDLE h, WIN32_FIND_DATAA *d);
int FindClose(HANDLE h);
#define MOVEFILE_REPLACE_EXISTING 1
int MoveFileExA(const char *a, const char *b, DWORD f);
int CreateDirectoryA(const char *p, void *sa);
int RemoveDirectoryA(const char *p);
int DeleteFileA(const char *p);
DWORD GetPrivateProfileStringA(const char *sec, const char *key, const char *def, char *out, DWORD n, const char *ini);
UINT GetPrivateProfileIntA(const char *sec, const char *key, int def, const char *ini);

// libraries
HMODULE LoadLibraryA(const char *name);
FARPROC GetProcAddress(HMODULE m, const char *name);

// glyphs of the system font (fallback of font.c), drawn by Java
typedef struct { short fract, value; } FIXEDX;
typedef struct { int x[4]; } MAT2X;
typedef struct { struct { short f, v; } a, b, c, d; } MAT2;
typedef struct { UINT gmBlackBoxX, gmBlackBoxY; struct { int x, y; } gmptGlyphOrigin; short gmCellIncX, gmCellIncY; } GLYPHMETRICS;
typedef struct { int tmAscent, tmDescent, tmHeight, tmMaxCharWidth; } TEXTMETRICW;
#define GDI_ERROR 0xFFFFFFFFu
#define GGO_GRAY8_BITMAP 6
HFONT compat_font(int px);
#define CreateFontW(h, ...) compat_font(-(h))
#define CreateCompatibleDC(x) ((HDC)1)
HGDIOBJ SelectObject(HDC dc, HGDIOBJ o);
int DeleteObject(HGDIOBJ o);
DWORD GetGlyphOutlineW(HDC dc, UINT code, UINT fmt, GLYPHMETRICS *gm, DWORD n, void *buf, const MAT2 *m);
int GetTextMetricsW(HDC dc, TEXTMETRICW *tm);
