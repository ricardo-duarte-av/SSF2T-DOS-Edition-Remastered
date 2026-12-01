/*
 * Linux build: the small part of the Win32 API that the loader and the game use, on top of POSIX.
 *
 * Two users:
 *  - the loader's own code (the same sources as the Windows build: files, ini, threads, timers, events)
 *  - SF2TURBO.EXE itself, whose 48 kernel32/user32 imports are resolved to these functions (stdcall on i386).
 *
 * Paths: the shared code builds paths with '\' and the game uses DOS names in any case. Every file function
 * turns '\' into '/' and resolves each path component case-insensitively, so "SFX\001.RAW" finds "sfx/001.raw".
 * Compiled into both Linux programs: the 32-bit game process (ssf2t-core) and the 64-bit window (ssf2t).
 */
#ifndef COMPAT_POSIX_H
#define COMPAT_POSIX_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <ctype.h>
#include <errno.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <fnmatch.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/time.h>
#if defined(__i386__)
#include <ucontext.h>
#include <asm/ldt.h>
#endif

/* ------------------------------------------------------------------ types */
typedef uint8_t BYTE;
typedef uint16_t WORD;
typedef uint32_t DWORD, UINT, ULONG;
typedef int32_t LONG, BOOL, INT;
typedef int16_t SHORT;
typedef char CHAR;
typedef uint16_t WCHAR;
typedef int64_t LONGLONG;
typedef uint64_t ULONGLONG;
typedef size_t SIZE_T;
typedef uintptr_t DWORD_PTR, UINT_PTR, ULONG_PTR;
typedef void *LPVOID, *HANDLE, *HMODULE, *HWND, *HINSTANCE;
typedef const void *LPCVOID;
typedef char *LPSTR;
typedef const char *LPCSTR;
typedef DWORD *LPDWORD;
typedef LONG *PLONG;
typedef void *LPSECURITY_ATTRIBUTES, *LPOVERLAPPED;
typedef void (*FARPROC)(void);
typedef union { struct { DWORD LowPart; LONG HighPart; } u; LONGLONG QuadPart; } LARGE_INTEGER, *PLARGE_INTEGER;

#if defined(__i386__)
#define WINAPI __attribute__((stdcall))
#define __cdecl __attribute__((cdecl))
#else
#define WINAPI
#define __cdecl
#endif
#define CALLBACK WINAPI
#define VOID void
#define TRUE 1
#define FALSE 0
#define MAX_PATH 1024             /* our own buffers; structures the game sees keep 260 */

typedef struct { DWORD dwLowDateTime, dwHighDateTime; } FILETIME, *LPFILETIME;
typedef struct { WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds; } SYSTEMTIME, *LPSYSTEMTIME;
typedef struct {
    DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    DWORD nFileSizeHigh, nFileSizeLow, dwReserved0, dwReserved1;
    CHAR cFileName[260]; CHAR cAlternateFileName[14];
} WIN32_FIND_DATAA, *LPWIN32_FIND_DATAA;
typedef struct {
    DWORD dwFileAttributes; FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime; DWORD nFileSizeHigh, nFileSizeLow;
} WIN32_FILE_ATTRIBUTE_DATA;
enum { GetFileExInfoStandard };

#pragma pack(push, 2)
typedef struct { WORD bfType; DWORD bfSize; WORD bfReserved1, bfReserved2; DWORD bfOffBits; } BITMAPFILEHEADER;
#pragma pack(pop)
typedef struct {
    DWORD biSize; LONG biWidth, biHeight; WORD biPlanes, biBitCount;
    DWORD biCompression, biSizeImage; LONG biXPelsPerMeter, biYPelsPerMeter; DWORD biClrUsed, biClrImportant;
} BITMAPINFOHEADER;
#define BI_RGB 0

/* PE32 headers (the loader maps SF2TURBO.EXE itself) */
typedef struct { WORD e_magic, e_cblp, e_cp, e_crlc, e_cparhdr, e_minalloc, e_maxalloc, e_ss, e_sp, e_csum, e_ip, e_cs, e_lfarlc, e_ovno, e_res[4], e_oemid, e_oeminfo, e_res2[10]; LONG e_lfanew; } IMAGE_DOS_HEADER;
typedef struct { WORD Machine, NumberOfSections; DWORD TimeDateStamp, PointerToSymbolTable, NumberOfSymbols; WORD SizeOfOptionalHeader, Characteristics; } IMAGE_FILE_HEADER;
typedef struct { DWORD VirtualAddress, Size; } IMAGE_DATA_DIRECTORY;
typedef struct {
    WORD Magic; BYTE MajorLinkerVersion, MinorLinkerVersion; DWORD SizeOfCode, SizeOfInitializedData, SizeOfUninitializedData,
    AddressOfEntryPoint, BaseOfCode, BaseOfData, ImageBase, SectionAlignment, FileAlignment; WORD MajorOperatingSystemVersion,
    MinorOperatingSystemVersion, MajorImageVersion, MinorImageVersion, MajorSubsystemVersion, MinorSubsystemVersion;
    DWORD Win32VersionValue, SizeOfImage, SizeOfHeaders, CheckSum; WORD Subsystem, DllCharacteristics;
    DWORD SizeOfStackReserve, SizeOfStackCommit, SizeOfHeapReserve, SizeOfHeapCommit, LoaderFlags, NumberOfRvaAndSizes;
    IMAGE_DATA_DIRECTORY DataDirectory[16];
} IMAGE_OPTIONAL_HEADER32;
typedef struct { DWORD Signature; IMAGE_FILE_HEADER FileHeader; IMAGE_OPTIONAL_HEADER32 OptionalHeader; } IMAGE_NT_HEADERS32;
typedef struct { BYTE Name[8]; union { DWORD PhysicalAddress, VirtualSize; } Misc; DWORD VirtualAddress, SizeOfRawData, PointerToRawData,
    PointerToRelocations, PointerToLinenumbers; WORD NumberOfRelocations, NumberOfLinenumbers; DWORD Characteristics; } IMAGE_SECTION_HEADER;
typedef struct { DWORD VirtualAddress, SizeOfBlock; } IMAGE_BASE_RELOCATION;
typedef struct { DWORD OriginalFirstThunk, TimeDateStamp, ForwarderChain, Name, FirstThunk; } IMAGE_IMPORT_DESCRIPTOR;
#define IMAGE_NT_SIGNATURE 0x00004550
#define IMAGE_DIRECTORY_ENTRY_IMPORT 1
#define IMAGE_DIRECTORY_ENTRY_BASERELOC 5
#define IMAGE_REL_BASED_HIGHLOW 3
#define IMAGE_FIRST_SECTION(nt) ((IMAGE_SECTION_HEADER *)((uint8_t *)&(nt)->OptionalHeader + (nt)->FileHeader.SizeOfOptionalHeader))

#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)
#define INVALID_SET_FILE_POINTER ((DWORD)-1)
#define FILE_ATTRIBUTE_READONLY 0x01
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_ARCHIVE 0x20
#define FILE_ATTRIBUTE_NORMAL 0x80
#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define FILE_SHARE_READ 1
#define FILE_SHARE_WRITE 2
#define CREATE_NEW 1
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define TRUNCATE_EXISTING 5
#define FILE_BEGIN 0
#define FILE_CURRENT 1
#define FILE_END 2
#define FILE_TYPE_DISK 1
#define FILE_TYPE_CHAR 2
#define STD_INPUT_HANDLE ((DWORD)-10)
#define STD_OUTPUT_HANDLE ((DWORD)-11)
#define STD_ERROR_HANDLE ((DWORD)-12)
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_ACCESS_DENIED 5
#define ERROR_INVALID_HANDLE 6
#define ERROR_NO_MORE_FILES 18
#define ERROR_WRITE_PROTECT 19
#define ERROR_FILE_EXISTS 80
#define ERROR_ALREADY_EXISTS 183
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define MEM_DECOMMIT 0x4000
#define MEM_RELEASE 0x8000
#define PAGE_NOACCESS 0x01
#define PAGE_READONLY 0x02
#define PAGE_READWRITE 0x04
#define PAGE_EXECUTE_READWRITE 0x40
#define PAGE_GUARD 0x100
#define WAIT_OBJECT_0 0
#define WAIT_TIMEOUT 258
#define INFINITE 0xffffffffu
#define MB_OK 0
#define MB_OKCANCEL 1
#define MB_YESNO 4
#define MB_ICONERROR 0x10
#define MB_ICONQUESTION 0x20
#define MB_ICONINFORMATION 0x40
#define IDOK 1
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7
/* virtual keys used by the F1 menu */
#define VK_TAB 0x09
#define VK_RETURN 0x0d
#define VK_ESCAPE 0x1b
#define VK_SPACE 0x20
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_F1 0x70
#define VK_F12 0x7b

#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define _fseeki64 fseeko
#define _ftelli64 ftello

/* ------------------------------------------------------------------ log hook, module path, message box hook */
static char g_compat_module[MAX_PATH] = "ssf2t";          /* GetModuleFileNameA: "<base folder>\ssf2t" */
static void (*g_compat_msgbox)(const char *caption, const char *text);
static void compat_set_base(const char *base) { snprintf(g_compat_module, sizeof g_compat_module, "%s\\ssf2t", base); }

static __thread DWORD g_last_error;
static VOID WINAPI SetLastError(DWORD e) { g_last_error = e; }
static DWORD WINAPI GetLastError(void) { return g_last_error; }
static DWORD err_from_errno(int e)
{
    switch (e) {
    case ENOENT: return ERROR_FILE_NOT_FOUND;
    case ENOTDIR: return ERROR_PATH_NOT_FOUND;
    case EEXIST: return ERROR_FILE_EXISTS;
    case EROFS: return ERROR_WRITE_PROTECT;
    default: return ERROR_ACCESS_DENIED;
    }
}

/* ------------------------------------------------------------------ paths */
/* finds a directory entry ignoring case; returns 1 and writes the real name */
static int ci_lookup(const char *dir, const char *name, char *real, size_t cap)
{
    DIR *d = opendir(dir[0] ? dir : ".");
    if (!d) return 0;
    struct dirent *e; int ok = 0;
    while ((e = readdir(d))) if (!strcasecmp(e->d_name, name)) { snprintf(real, cap, "%s", e->d_name); ok = 1; break; }
    closedir(d);
    return ok;
}
/* DOS / mixed path -> existing Linux path (each component matched ignoring case; missing ones kept as given) */
static const char *xpath(const char *in, char *out)
{
    char tmp[MAX_PATH * 2];
    snprintf(tmp, sizeof tmp, "%s", in ? in : "");
    for (char *c = tmp; *c; c++) if (*c == '\\') *c = '/';
    const char *s = tmp;
    if (isalpha((unsigned char)s[0]) && s[1] == ':') s += 2;   /* other drive letters: relative to the current folder */
    out[0] = 0;
    size_t n = 0;
    if (s[0] == '/') { out[0] = '/'; out[1] = 0; n = 1; while (*s == '/') s++; }
    while (*s) {
        const char *e = strchr(s, '/'); size_t l = e ? (size_t)(e - s) : strlen(s);
        char comp[MAX_PATH]; snprintf(comp, sizeof comp, "%.*s", (int)l, s);
        if (l && strcmp(comp, ".")) {
            char probe[MAX_PATH * 2]; snprintf(probe, sizeof probe, "%s%s", out, comp);
            struct stat st; char real[MAX_PATH];
            if (strcmp(comp, "..") && lstat(probe, &st) != 0 && ci_lookup(n ? out : "", comp, real, sizeof real)) strcpy(comp, real);
            n += snprintf(out + n, MAX_PATH * 2 - n, "%s%s", comp, e ? "/" : "");
        }
        if (!e) break;
        s = e + 1; while (*s == '/') s++;
    }
    if (!out[0]) strcpy(out, ".");
    return out;
}
static FILE *compat_fopen(const char *p, const char *mode) { char b[MAX_PATH * 2]; return (fopen)(xpath(p, b), mode); }
#define fopen(p, m) compat_fopen(p, m)

/* ------------------------------------------------------------------ handles */
enum { HT_FREE, HT_FILE, HT_FIND, HT_EVENT, HT_THREAD, HT_STD };
typedef struct {
    int type, fd;
    char dir[MAX_PATH * 2], pat[MAX_PATH]; DIR *d;                       /* find */
    pthread_mutex_t m; pthread_cond_t c; int signaled, manual;         /* event */
    pthread_t th; volatile int done; DWORD (WINAPI *fn)(LPVOID); LPVOID arg;  /* thread */
} HOBJ;
#define HMAX 512
static HOBJ *g_hobj[HMAX];
static pthread_mutex_t g_hlock = PTHREAD_MUTEX_INITIALIZER;
static HANDLE h_new(int type)
{
    pthread_mutex_lock(&g_hlock);
    for (int i = 1; i < HMAX; i++) if (!g_hobj[i]) {
        HOBJ *o = calloc(1, sizeof *o); o->type = type; o->fd = -1; g_hobj[i] = o;
        pthread_mutex_unlock(&g_hlock);
        return (HANDLE)(uintptr_t)(0x1000 + i * 4);
    }
    pthread_mutex_unlock(&g_hlock);
    return INVALID_HANDLE_VALUE;
}
static HOBJ *h_get(HANDLE h)
{
    uintptr_t v = (uintptr_t)h;
    if (v < 0x1004 || (v - 0x1000) % 4 || (v - 0x1000) / 4 >= HMAX) return NULL;
    return g_hobj[(v - 0x1000) / 4];
}

static FILETIME ft_from_time(time_t t)
{
    uint64_t v = ((uint64_t)t + 11644473600ull) * 10000000ull; FILETIME f = { (DWORD)v, (DWORD)(v >> 32) }; return f;
}
static DWORD attrs_of(const struct stat *st)
{
    DWORD a = S_ISDIR(st->st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE;
    if (!(st->st_mode & S_IWUSR)) a |= FILE_ATTRIBUTE_READONLY;
    return a;
}

static HANDLE WINAPI CreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    (void)share; (void)sa; (void)flags; (void)tmpl;
    char p[MAX_PATH * 2]; xpath(name, p);
    int o = (access & GENERIC_WRITE) ? ((access & GENERIC_READ) ? O_RDWR : O_WRONLY) : O_RDONLY;
    switch (disp) {
    case CREATE_NEW: o |= O_CREAT | O_EXCL; break;
    case CREATE_ALWAYS: o |= O_CREAT | O_TRUNC; break;
    case OPEN_ALWAYS: o |= O_CREAT; break;
    case TRUNCATE_EXISTING: o |= O_TRUNC; break;
    }
    struct stat st;
    if (stat(p, &st) == 0 && S_ISDIR(st.st_mode)) { SetLastError(ERROR_ACCESS_DENIED); return INVALID_HANDLE_VALUE; }
    int fd = open(p, o | O_CLOEXEC, 0644);
    if (fd < 0) { SetLastError(err_from_errno(errno)); return INVALID_HANDLE_VALUE; }
    HANDLE h = h_new(HT_FILE);
    if (h == INVALID_HANDLE_VALUE) { close(fd); return h; }
    h_get(h)->fd = fd;
    SetLastError(0);
    return h;
}
static HANDLE WINAPI GetStdHandle(DWORD which)
{
    static HANDLE std[3];
    int i = which == STD_INPUT_HANDLE ? 0 : which == STD_OUTPUT_HANDLE ? 1 : which == STD_ERROR_HANDLE ? 2 : -1;
    if (i < 0) return INVALID_HANDLE_VALUE;
    if (!std[i]) { std[i] = h_new(HT_STD); h_get(std[i])->fd = i; }
    return std[i];
}
static BOOL WINAPI ReadFile(HANDLE h, LPVOID buf, DWORD n, LPDWORD got, LPOVERLAPPED ov)
{
    (void)ov; HOBJ *o = h_get(h); DWORD done = 0;
    if (!o || (o->type != HT_FILE && o->type != HT_STD)) { if (got) *got = 0; SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (o->type == HT_STD && o->fd == 0) { if (got) *got = 0; return TRUE; }   /* no console input */
    while (done < n) {
        ssize_t r = read(o->fd, (char *)buf + done, n - done);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        done += (DWORD)r;
    }
    if (got) *got = done;
    return TRUE;
}
static BOOL WINAPI WriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD put, LPOVERLAPPED ov)
{
    (void)ov; HOBJ *o = h_get(h); DWORD done = 0;
    if (!o || (o->type != HT_FILE && o->type != HT_STD)) { if (put) *put = 0; SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    while (done < n) {
        ssize_t r = write(o->fd, (const char *)buf + done, n - done);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) break;
        done += (DWORD)r;
    }
    if (put) *put = done;
    return done == n;
}
static DWORD WINAPI SetFilePointer(HANDLE h, LONG lo, PLONG hi, DWORD method)
{
    HOBJ *o = h_get(h);
    if (!o || o->type != HT_FILE) { SetLastError(ERROR_INVALID_HANDLE); return INVALID_SET_FILE_POINTER; }
    int64_t off = hi ? (int64_t)(((uint64_t)(uint32_t)*hi << 32) | (uint32_t)lo) : (int64_t)lo;
    off_t r = lseek(o->fd, (off_t)off, method == FILE_BEGIN ? SEEK_SET : method == FILE_CURRENT ? SEEK_CUR : SEEK_END);
    if (r == (off_t)-1) { SetLastError(err_from_errno(errno)); return INVALID_SET_FILE_POINTER; }
    if (hi) *hi = (LONG)((uint64_t)r >> 32);
    SetLastError(0);
    return (DWORD)r;
}
static BOOL WINAPI SetFilePointerEx(HANDLE h, LARGE_INTEGER d, PLARGE_INTEGER np, DWORD method)
{
    HOBJ *o = h_get(h);
    if (!o || o->type != HT_FILE) return FALSE;
    off_t r = lseek(o->fd, (off_t)d.QuadPart, method == FILE_BEGIN ? SEEK_SET : method == FILE_CURRENT ? SEEK_CUR : SEEK_END);
    if (r == (off_t)-1) return FALSE;
    if (np) np->QuadPart = r;
    return TRUE;
}
static DWORD WINAPI GetFileType(HANDLE h) { HOBJ *o = h_get(h); return !o ? 0 : o->type == HT_STD ? FILE_TYPE_CHAR : FILE_TYPE_DISK; }
static BOOL WINAPI CloseHandle(HANDLE h)
{
    HOBJ *o = h_get(h);
    if (!o) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (o->type == HT_STD) return TRUE;
    if (o->type == HT_FILE && o->fd >= 0) close(o->fd);
    if (o->type == HT_FIND && o->d) closedir(o->d);
    if (o->type == HT_THREAD && !o->done) return TRUE;   /* a running thread keeps its object */
    pthread_mutex_lock(&g_hlock);
    g_hobj[((uintptr_t)h - 0x1000) / 4] = NULL;
    pthread_mutex_unlock(&g_hlock);
    free(o);
    return TRUE;
}

static DWORD WINAPI GetFileAttributesA(LPCSTR name)
{
    char p[MAX_PATH * 2]; struct stat st;
    if (stat(xpath(name, p), &st) != 0) { SetLastError(err_from_errno(errno)); return INVALID_FILE_ATTRIBUTES; }
    return attrs_of(&st);
}
static BOOL WINAPI GetFileAttributesExA(LPCSTR name, int level, void *info)
{
    (void)level; char p[MAX_PATH * 2]; struct stat st;
    if (stat(xpath(name, p), &st) != 0) { SetLastError(err_from_errno(errno)); return FALSE; }
    WIN32_FILE_ATTRIBUTE_DATA *a = info; memset(a, 0, sizeof *a);
    a->dwFileAttributes = attrs_of(&st);
    a->ftCreationTime = a->ftLastAccessTime = a->ftLastWriteTime = ft_from_time(st.st_mtime);
    a->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32); a->nFileSizeLow = (DWORD)st.st_size;
    return TRUE;
}
static BOOL WINAPI DeleteFileA(LPCSTR name)
{
    char p[MAX_PATH * 2];
    if (unlink(xpath(name, p)) != 0) { SetLastError(err_from_errno(errno)); return FALSE; }
    return TRUE;
}
static BOOL WINAPI CreateDirectoryA(LPCSTR name, LPSECURITY_ATTRIBUTES sa)
{
    (void)sa; char p[MAX_PATH * 2];
    if (mkdir(xpath(name, p), 0755) != 0) { SetLastError(errno == EEXIST ? ERROR_ALREADY_EXISTS : err_from_errno(errno)); return FALSE; }
    return TRUE;
}
static BOOL WINAPI SetCurrentDirectoryA(LPCSTR name) { char p[MAX_PATH * 2]; return chdir(xpath(name, p)) == 0; }
static BOOL WINAPI CopyFileA(LPCSTR src, LPCSTR dst, BOOL fail_if_exists)
{
    char a[MAX_PATH * 2], b[MAX_PATH * 2]; xpath(src, a); xpath(dst, b);
    if (fail_if_exists && access(b, F_OK) == 0) { SetLastError(ERROR_FILE_EXISTS); return FALSE; }
    FILE *i = (fopen)(a, "rb"); if (!i) return FALSE;
    FILE *o = (fopen)(b, "wb"); if (!o) { fclose(i); return FALSE; }
    char buf[65536]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, i)) > 0) fwrite(buf, 1, n, o);
    fclose(i); fclose(o);
    return TRUE;
}

/* FindFirstFile: DOS wildcards, "*.*" matches every name */
static int find_fill(HOBJ *o, LPWIN32_FIND_DATAA fd)
{
    struct dirent *e;
    while ((e = readdir(o->d))) {
        const char *pat = o->pat;
        if (strcmp(pat, "*.*") && strcmp(pat, "*") && fnmatch(pat, e->d_name, FNM_CASEFOLD)) continue;
        char full[MAX_PATH * 3]; snprintf(full, sizeof full, "%s/%s", o->dir, e->d_name);
        struct stat st; if (stat(full, &st) != 0) continue;
        memset(fd, 0, sizeof *fd);
        fd->dwFileAttributes = attrs_of(&st);
        fd->ftCreationTime = fd->ftLastAccessTime = fd->ftLastWriteTime = ft_from_time(st.st_mtime);
        fd->nFileSizeHigh = (DWORD)((uint64_t)st.st_size >> 32); fd->nFileSizeLow = (DWORD)st.st_size;
        snprintf(fd->cFileName, sizeof fd->cFileName, "%s", e->d_name);
        return 1;
    }
    return 0;
}
static HANDLE WINAPI FindFirstFileA(LPCSTR spec, LPWIN32_FIND_DATAA fd)
{
    char tmp[MAX_PATH * 2]; snprintf(tmp, sizeof tmp, "%s", spec);
    for (char *c = tmp; *c; c++) if (*c == '\\') *c = '/';
    char *sl = strrchr(tmp, '/'), dir[MAX_PATH * 2];
    const char *pat = sl ? sl + 1 : tmp;
    if (sl) { *sl = 0; xpath(tmp[0] ? tmp : "/", dir); } else strcpy(dir, ".");
    if (isalpha((unsigned char)tmp[0]) && tmp[1] == ':' && !sl) pat = tmp + 2;
    DIR *d = opendir(dir);
    if (!d) { SetLastError(ERROR_PATH_NOT_FOUND); return INVALID_HANDLE_VALUE; }
    HANDLE h = h_new(HT_FIND); HOBJ *o = h_get(h);
    if (!o) { closedir(d); return INVALID_HANDLE_VALUE; }
    o->d = d; snprintf(o->dir, sizeof o->dir, "%s", dir); snprintf(o->pat, sizeof o->pat, "%s", pat);
    if (!find_fill(o, fd)) { CloseHandle(h); SetLastError(ERROR_FILE_NOT_FOUND); return INVALID_HANDLE_VALUE; }
    return h;
}
static BOOL WINAPI FindNextFileA(HANDLE h, LPWIN32_FIND_DATAA fd)
{
    HOBJ *o = h_get(h);
    if (!o || o->type != HT_FIND) { SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
    if (!find_fill(o, fd)) { SetLastError(ERROR_NO_MORE_FILES); return FALSE; }
    return TRUE;
}
static BOOL WINAPI FindClose(HANDLE h) { return CloseHandle(h); }

/* ------------------------------------------------------------------ time */
static BOOL WINAPI QueryPerformanceFrequency(LARGE_INTEGER *f) { f->QuadPart = 1000000000LL; return TRUE; }
static BOOL WINAPI QueryPerformanceCounter(LARGE_INTEGER *c)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); c->QuadPart = (LONGLONG)t.tv_sec * 1000000000LL + t.tv_nsec; return TRUE;
}
static DWORD WINAPI GetTickCount(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (DWORD)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }
static VOID WINAPI Sleep(DWORD ms)
{
    if (!ms) { sched_yield(); return; }
    struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };
    while (nanosleep(&t, &t) && errno == EINTR) ;
}
static BOOL WINAPI SwitchToThread(void) { sched_yield(); return TRUE; }
static UINT WINAPI timeBeginPeriod(UINT p) { (void)p; return 0; }
static VOID WINAPI GetLocalTime(LPSYSTEMTIME st)
{
    struct timeval tv; gettimeofday(&tv, NULL); struct tm t; time_t s = tv.tv_sec; localtime_r(&s, &t);
    st->wYear = t.tm_year + 1900; st->wMonth = t.tm_mon + 1; st->wDayOfWeek = t.tm_wday; st->wDay = t.tm_mday;
    st->wHour = t.tm_hour; st->wMinute = t.tm_min; st->wSecond = t.tm_sec; st->wMilliseconds = tv.tv_usec / 1000;
}
static BOOL WINAPI FileTimeToLocalFileTime(const FILETIME *in, LPFILETIME out)
{
    uint64_t v = ((uint64_t)in->dwHighDateTime << 32) | in->dwLowDateTime;
    time_t s = (time_t)(v / 10000000ull - 11644473600ull); struct tm t; localtime_r(&s, &t);
    v += (int64_t)t.tm_gmtoff * 10000000LL;
    out->dwLowDateTime = (DWORD)v; out->dwHighDateTime = (DWORD)(v >> 32);
    return TRUE;
}
static BOOL WINAPI FileTimeToDosDateTime(const FILETIME *ft, WORD *date, WORD *tm)
{
    uint64_t v = ((uint64_t)ft->dwHighDateTime << 32) | ft->dwLowDateTime;
    time_t s = (time_t)(v / 10000000ull - 11644473600ull); struct tm t; gmtime_r(&s, &t);
    if (t.tm_year < 80) { *date = (1 << 5) | 1; *tm = 0; return TRUE; }
    *date = (WORD)(((t.tm_year - 80) << 9) | ((t.tm_mon + 1) << 5) | t.tm_mday);
    *tm = (WORD)((t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec / 2));
    return TRUE;
}

/* ------------------------------------------------------------------ atomics, locks, events, threads */
static LONG InterlockedIncrement(volatile LONG *p) { return __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST); }
static LONG InterlockedDecrement(volatile LONG *p) { return __atomic_sub_fetch(p, 1, __ATOMIC_SEQ_CST); }
static LONG InterlockedExchange(volatile LONG *p, LONG v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }

typedef pthread_mutex_t CRITICAL_SECTION;
static void InitializeCriticalSection(CRITICAL_SECTION *c)
{
    pthread_mutexattr_t a; pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(c, &a); pthread_mutexattr_destroy(&a);
}
static void EnterCriticalSection(CRITICAL_SECTION *c) { pthread_mutex_lock(c); }
static void LeaveCriticalSection(CRITICAL_SECTION *c) { pthread_mutex_unlock(c); }

static HANDLE WINAPI CreateEventA(LPSECURITY_ATTRIBUTES sa, BOOL manual, BOOL initial, LPCSTR name)
{
    (void)sa; (void)name;
    HANDLE h = h_new(HT_EVENT); HOBJ *o = h_get(h);
    pthread_mutex_init(&o->m, NULL); pthread_cond_init(&o->c, NULL); o->manual = manual; o->signaled = initial;
    return h;
}
static BOOL WINAPI SetEvent(HANDLE h)
{
    HOBJ *o = h_get(h); if (!o || o->type != HT_EVENT) return FALSE;
    pthread_mutex_lock(&o->m); o->signaled = 1; pthread_cond_broadcast(&o->c); pthread_mutex_unlock(&o->m);
    return TRUE;
}
static DWORD WINAPI WaitForSingleObject(HANDLE h, DWORD ms)
{
    HOBJ *o = h_get(h); if (!o) return WAIT_OBJECT_0;
    if (o->type == HT_THREAD) {
        DWORD t0 = GetTickCount();
        while (!o->done) { if (ms != INFINITE && GetTickCount() - t0 >= ms) return WAIT_TIMEOUT; Sleep(1); }
        return WAIT_OBJECT_0;
    }
    if (o->type != HT_EVENT) return WAIT_OBJECT_0;
    pthread_mutex_lock(&o->m);
    if (!o->signaled && ms) {
        struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
        if (ms != INFINITE) { ts.tv_sec += ms / 1000; ts.tv_nsec += (long)(ms % 1000) * 1000000L; if (ts.tv_nsec >= 1000000000L) { ts.tv_sec++; ts.tv_nsec -= 1000000000L; } }
        while (!o->signaled) {
            int r = ms == INFINITE ? pthread_cond_wait(&o->c, &o->m) : pthread_cond_timedwait(&o->c, &o->m, &ts);
            if (r == ETIMEDOUT) break;
        }
    }
    int ok = o->signaled; if (ok && !o->manual) o->signaled = 0;
    pthread_mutex_unlock(&o->m);
    return ok ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}
static void *thread_tramp(void *p) { HOBJ *o = p; o->fn(o->arg); o->done = 1; return NULL; }
static HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES sa, SIZE_T stack, DWORD (WINAPI *fn)(LPVOID), LPVOID arg, DWORD flags, LPDWORD id)
{
    (void)sa; (void)flags;
    HANDLE h = h_new(HT_THREAD); HOBJ *o = h_get(h); o->fn = fn; o->arg = arg;
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, stack > (1u << 20) ? stack : (1u << 20));
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_create(&o->th, &a, thread_tramp, o); pthread_attr_destroy(&a);
    if (id) *id = 0;
    return h;
}
static DWORD WINAPI GetCurrentThreadId(void) { return (DWORD)syscall(SYS_gettid); }

/* ------------------------------------------------------------------ ini files (GetPrivateProfile*) */
static int ini_find(const char *file, const char *sec, const char *key, char *val, size_t cap)
{
    FILE *f = fopen(file, "r"); if (!f) return 0;
    char line[1024]; int in = 0, found = 0;
    while (fgets(line, sizeof line, f)) {
        char *s = line; while (isspace((unsigned char)*s)) s++;
        char *e = s + strlen(s); while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
        if (*s == '[') { char *r = strchr(s, ']'); if (r) *r = 0; in = !strcasecmp(s + 1, sec); continue; }
        if (!in) continue;
        char *eq = strchr(s, '='); if (!eq) continue;
        char *k = eq; while (k > s && isspace((unsigned char)k[-1])) k--;
        if ((size_t)(k - s) == strlen(key) && !strncasecmp(s, key, k - s)) {
            char *v = eq + 1; while (isspace((unsigned char)*v)) v++;
            snprintf(val, cap, "%s", v); found = 1; break;
        }
    }
    fclose(f);
    return found;
}
static UINT WINAPI GetPrivateProfileIntA(LPCSTR sec, LPCSTR key, INT def, LPCSTR file)
{
    char v[64]; return ini_find(file, sec, key, v, sizeof v) ? (UINT)strtol(v, NULL, 0) : (UINT)def;
}
static DWORD WINAPI GetPrivateProfileStringA(LPCSTR sec, LPCSTR key, LPCSTR def, LPSTR out, DWORD cap, LPCSTR file)
{
    if (!ini_find(file, sec, key, out, cap)) snprintf(out, cap, "%s", def ? def : "");
    return (DWORD)strlen(out);
}
static BOOL WINAPI WritePrivateProfileStringA(LPCSTR sec, LPCSTR key, LPCSTR val, LPCSTR file)
{
    /* rewrites the file keeping the other lines; the key is replaced in place or added at the end of its section */
    char *txt = NULL; size_t n = 0;
    FILE *f = fopen(file, "r");
    if (f) { fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET); txt = malloc(l + 1); n = fread(txt, 1, l, f); txt[n] = 0; fclose(f); }
    FILE *o = fopen(file, "w"); if (!o) { free(txt); return FALSE; }
    int in = 0, seen_sec = 0, done = 0;
    char *p = txt;
    while (p && *p) {
        char *nl = strchr(p, '\n'); size_t l = nl ? (size_t)(nl - p) : strlen(p);
        char line[1024]; snprintf(line, sizeof line, "%.*s", (int)(l < 1023 ? l : 1023), p);
        if (l && line[strlen(line) - 1] == '\r') line[strlen(line) - 1] = 0;
        char *s = line; while (isspace((unsigned char)*s)) s++;
        if (*s == '[') {
            if (in && !done) { fprintf(o, "%s=%s\n", key, val); done = 1; }
            char nm[256]; snprintf(nm, sizeof nm, "%s", s + 1); char *r = strchr(nm, ']'); if (r) *r = 0;
            in = !strcasecmp(nm, sec); if (in) seen_sec = 1;
            fprintf(o, "%s\n", line);
        } else if (in && !done) {
            char *eq = strchr(s, '=');
            char *k = eq; while (k && k > s && isspace((unsigned char)k[-1])) k--;
            if (eq && (size_t)(k - s) == strlen(key) && !strncasecmp(s, key, k - s)) { fprintf(o, "%s=%s\n", key, val); done = 1; }
            else fprintf(o, "%s\n", line);
        } else fprintf(o, "%s\n", line);
        p = nl ? nl + 1 : NULL;
    }
    if (!done) { if (!seen_sec) fprintf(o, "[%s]\n", sec); fprintf(o, "%s=%s\n", key, val); }
    fclose(o); free(txt);
    return TRUE;
}

/* ------------------------------------------------------------------ text (UTF-16 names in disc images) */
#define CP_ACP 0
#define CP_UTF8 65001
static int WideCharToMultiByte(UINT cp, DWORD fl, const WCHAR *w, int wn, char *out, int cap, const char *def, BOOL *used)
{
    (void)cp; (void)fl; (void)def; (void)used;
    int n = 0;
    for (int i = 0; (wn < 0 || i < wn) && w[i]; i++) {
        uint32_t c = w[i];
        if (c >= 0xd800 && c < 0xdc00 && w[i + 1] >= 0xdc00 && w[i + 1] < 0xe000) { c = 0x10000 + ((c - 0xd800) << 10) + (w[i + 1] - 0xdc00); i++; }
        char b[4]; int k = c < 0x80 ? (b[0] = (char)c, 1) : c < 0x800 ? (b[0] = (char)(0xc0 | c >> 6), b[1] = (char)(0x80 | (c & 63)), 2)
                 : c < 0x10000 ? (b[0] = (char)(0xe0 | c >> 12), b[1] = (char)(0x80 | ((c >> 6) & 63)), b[2] = (char)(0x80 | (c & 63)), 3)
                 : (b[0] = (char)(0xf0 | c >> 18), b[1] = (char)(0x80 | ((c >> 12) & 63)), b[2] = (char)(0x80 | ((c >> 6) & 63)), b[3] = (char)(0x80 | (c & 63)), 4);
        if (n + k >= cap) break;
        memcpy(out + n, b, k); n += k;
    }
    if (cap > 0) out[n < cap ? n : cap - 1] = 0;
    return n + 1;
}

/* ------------------------------------------------------------------ process, modules, misc */
static DWORD WINAPI GetModuleFileNameA(HMODULE m, LPSTR out, DWORD cap) { (void)m; snprintf(out, cap, "%s", g_compat_module); return (DWORD)strlen(out); }
#define FAKE_HMODULE ((HMODULE)(uintptr_t)0x7ffe0000u)
static HMODULE WINAPI GetModuleHandleA(LPCSTR n) { (void)n; return FAKE_HMODULE; }
static HMODULE WINAPI LoadLibraryA(LPCSTR n) { (void)n; return FAKE_HMODULE; }
static VOID WINAPI ExitProcess(UINT code) { fflush(NULL); _exit((int)code); }
static int WINAPI MessageBoxA(HWND w, LPCSTR text, LPCSTR cap, UINT flags)
{
    (void)w; (void)flags;
    fprintf(stderr, "%s: %s\n", cap ? cap : "", text ? text : "");
    if (g_compat_msgbox) g_compat_msgbox(cap ? cap : "", text ? text : "");
    return IDOK;
}

#if defined(__i386__)
/* ================================================================== 32-bit game process only */

/* ---- memory. Windows gives 32-bit programs addresses below 2 GB; Linux maps from the top of 4 GB.
 *      Game memory is placed low on purpose, in case the game compares pointers as signed numbers. */
typedef struct { uint8_t *p; size_t n; } VREGION;
static VREGION g_vreg[256]; static int g_nvreg;
static uintptr_t g_vnext = 0x10000000u;
static pthread_mutex_t g_vlock = PTHREAD_MUTEX_INITIALIZER;
static void *low_map(void *want, size_t n)
{
    n = (n + 0xfff) & ~(size_t)0xfff;
    if (want) {
        void *r = mmap(want, n, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (r == MAP_FAILED) return NULL;
        if (r != want) { munmap(r, n); return NULL; }
        return r;
    }
    for (int tries = 0; tries < 4096; tries++) {
        uintptr_t a = g_vnext; if (a + n > 0x7fff0000u) break;
        void *r = mmap((void *)a, n, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (r != MAP_FAILED && r == (void *)a) { g_vnext = a + n + 0x10000; return r; }
        if (r != MAP_FAILED) munmap(r, n);
        g_vnext += 0x100000;
    }
    void *r = mmap(NULL, n, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return r == MAP_FAILED ? NULL : r;
}
static LPVOID WINAPI VirtualAlloc(LPVOID a, SIZE_T n, DWORD type, DWORD prot)
{
    (void)prot;
    pthread_mutex_lock(&g_vlock);
    void *r = NULL;
    if (a) for (int i = 0; i < g_nvreg; i++)    /* commit inside a region we already gave out: everything is committed */
        if ((uint8_t *)a >= g_vreg[i].p && (uint8_t *)a + n <= g_vreg[i].p + g_vreg[i].n) { r = a; break; }
    if (!r && (!a || (type & MEM_RESERVE))) {
        r = low_map(a, n);
        if (r && g_nvreg < 256) { g_vreg[g_nvreg].p = r; g_vreg[g_nvreg].n = (n + 0xfff) & ~(size_t)0xfff; g_nvreg++; }
    }
    pthread_mutex_unlock(&g_vlock);
    return r;
}
static BOOL WINAPI VirtualFree(LPVOID a, SIZE_T n, DWORD type)
{
    (void)n;
    if (!(type & MEM_RELEASE)) return TRUE;
    pthread_mutex_lock(&g_vlock);
    for (int i = 0; i < g_nvreg; i++) if (g_vreg[i].p == a) {
        munmap(g_vreg[i].p, g_vreg[i].n); g_vreg[i] = g_vreg[--g_nvreg];
        pthread_mutex_unlock(&g_vlock); return TRUE;
    }
    pthread_mutex_unlock(&g_vlock);
    return FALSE;
}
/* PAGE_GUARD: the page becomes inaccessible; the first access raises STATUS_GUARD_PAGE_VIOLATION (one shot) */
static volatile uintptr_t g_guard_lo, g_guard_hi;
static BOOL WINAPI VirtualProtect(LPVOID a, SIZE_T n, DWORD prot, DWORD *old)
{
    if (old) *old = PAGE_EXECUTE_READWRITE;
    uintptr_t lo = (uintptr_t)a & ~(uintptr_t)0xfff, hi = ((uintptr_t)a + n + 0xfff) & ~(uintptr_t)0xfff;
    if (prot & PAGE_GUARD) { g_guard_lo = lo; g_guard_hi = hi; return mprotect((void *)lo, hi - lo, PROT_NONE) == 0; }
    int p = prot == PAGE_NOACCESS ? PROT_NONE : prot == PAGE_READONLY ? PROT_READ : PROT_READ | PROT_WRITE | PROT_EXEC;
    return mprotect((void *)lo, hi - lo, p) == 0;
}

/* ---- structured exceptions: the loader's vectored handler runs from SIGSEGV / SIGILL */
typedef struct {
    DWORD ContextFlags, Dr0, Dr1, Dr2, Dr3, Dr6, Dr7;
    BYTE FloatSave[112];
    DWORD SegGs, SegFs, SegEs, SegDs, Edi, Esi, Ebx, Edx, Ecx, Eax, Ebp, Eip, SegCs, EFlags, Esp, SegSs;
    BYTE ExtendedRegisters[512];
} CONTEXT;
typedef struct _EXCEPTION_RECORD {
    DWORD ExceptionCode, ExceptionFlags; struct _EXCEPTION_RECORD *ExceptionRecord; void *ExceptionAddress;
    DWORD NumberParameters; ULONG_PTR ExceptionInformation[15];
} EXCEPTION_RECORD;
typedef struct { EXCEPTION_RECORD *ExceptionRecord; CONTEXT *ContextRecord; } EXCEPTION_POINTERS;
#define EXCEPTION_CONTINUE_EXECUTION (-1)
#define EXCEPTION_CONTINUE_SEARCH 0
#define STATUS_GUARD_PAGE_VIOLATION 0x80000001u
#define EXCEPTION_ACCESS_VIOLATION 0xC0000005u
#define EXCEPTION_ILLEGAL_INSTRUCTION 0xC000001Du
#define EXCEPTION_PRIV_INSTRUCTION 0xC0000096u
#define EXCEPTION_INT_DIVIDE_BY_ZERO 0xC0000094u
typedef LONG (CALLBACK *PVECTORED_EXCEPTION_HANDLER)(EXCEPTION_POINTERS *);
static PVECTORED_EXCEPTION_HANDLER g_veh;

static void sig_handler(int sig, siginfo_t *si, void *uc_)
{
    ucontext_t *uc = uc_; greg_t *g = uc->uc_mcontext.gregs;
    int saved_errno = errno;
    EXCEPTION_RECORD er; memset(&er, 0, sizeof er);
    CONTEXT c; memset(&c, 0, sizeof c);
    uintptr_t addr = (uintptr_t)si->si_addr;
    if (sig == SIGSEGV && g_guard_hi && addr >= g_guard_lo && addr < g_guard_hi && si->si_code == SEGV_ACCERR) {
        uintptr_t lo = g_guard_lo, hi = g_guard_hi; g_guard_lo = g_guard_hi = 0;
        mprotect((void *)lo, hi - lo, PROT_READ | PROT_WRITE | PROT_EXEC);
        er.ExceptionCode = STATUS_GUARD_PAGE_VIOLATION;
    } else if (sig == SIGSEGV || sig == SIGBUS) er.ExceptionCode = si->si_code == SI_KERNEL ? EXCEPTION_PRIV_INSTRUCTION : EXCEPTION_ACCESS_VIOLATION;
    else if (sig == SIGILL) er.ExceptionCode = EXCEPTION_ILLEGAL_INSTRUCTION;
    else er.ExceptionCode = EXCEPTION_INT_DIVIDE_BY_ZERO;
    er.NumberParameters = 2; er.ExceptionInformation[0] = 0; er.ExceptionInformation[1] = addr;
    er.ExceptionAddress = (void *)g[REG_EIP];
    c.Eax = g[REG_EAX]; c.Ebx = g[REG_EBX]; c.Ecx = g[REG_ECX]; c.Edx = g[REG_EDX];
    c.Esi = g[REG_ESI]; c.Edi = g[REG_EDI]; c.Ebp = g[REG_EBP]; c.Esp = g[REG_ESP];
    c.Eip = g[REG_EIP]; c.EFlags = g[REG_EFL];
    c.SegCs = g[REG_CS] & 0xffff; c.SegDs = g[REG_DS] & 0xffff; c.SegEs = g[REG_ES] & 0xffff;
    c.SegFs = g[REG_FS] & 0xffff; c.SegGs = g[REG_GS] & 0xffff; c.SegSs = g[REG_SS] & 0xffff;
    EXCEPTION_POINTERS ep = { &er, &c };
    if (g_veh && g_veh(&ep) == EXCEPTION_CONTINUE_EXECUTION) {
        g[REG_EAX] = c.Eax; g[REG_EBX] = c.Ebx; g[REG_ECX] = c.Ecx; g[REG_EDX] = c.Edx;
        g[REG_ESI] = c.Esi; g[REG_EDI] = c.Edi; g[REG_EBP] = c.Ebp; g[REG_ESP] = c.Esp;
        g[REG_EIP] = c.Eip; g[REG_EFL] = c.EFlags;
        errno = saved_errno;
        return;
    }
    signal(sig, SIG_DFL);   /* not ours: crash normally on return */
}
static LPVOID WINAPI AddVectoredExceptionHandler(ULONG first, PVECTORED_EXCEPTION_HANDLER fn)
{
    (void)first; g_veh = fn;
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = sig_handler; sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL); sigaction(SIGILL, &sa, NULL); sigaction(SIGBUS, &sa, NULL);
    return (LPVOID)fn;
}
/* the handler needs its own stack: it edits the game's stack (IRQ frames) right below ESP */
static void compat_thread_sigstack(void)
{
    stack_t ss; ss.ss_size = 256 * 1024; ss.ss_sp = mmap(NULL, ss.ss_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); ss.ss_flags = 0;
    sigaltstack(&ss, NULL);
}

/* ---- the Win32 thread block at FS: (Borland's runtime keeps its exception chain at fs:[0] and reads the
 *      stack base at fs:[4]). Set up for the calling thread with a GDT TLS slot. */
static uint32_t *g_tib;
static int compat_setup_tib(void *stack_lo, void *stack_hi)
{
    g_tib = low_map(NULL, 0x2000);
    if (!g_tib) return 0;
    g_tib[0] = 0xffffffffu;                 /* exception chain: empty */
    g_tib[1] = (uint32_t)stack_hi;          /* stack base (top) */
    g_tib[2] = (uint32_t)stack_lo;          /* stack limit */
    g_tib[6] = (uint32_t)g_tib;             /* self */
    g_tib[9] = (uint32_t)syscall(SYS_gettid);
    g_tib[12] = (uint32_t)(g_tib + 0x400);  /* PEB (empty) */
    struct user_desc d; memset(&d, 0, sizeof d);
    d.entry_number = (unsigned)-1; d.base_addr = (unsigned)g_tib; d.limit = 0xfff; d.seg_32bit = 1; d.useable = 1;
    if (syscall(SYS_set_thread_area, &d) != 0) return 0;
    uint16_t sel = (uint16_t)((d.entry_number << 3) | 3);
    __asm__ volatile("movw %0, %%fs" : : "r"(sel));
    return 1;
}

/* ---- SEH for the game: RaiseException walks the fs:[0] chain, RtlUnwind removes frames down to a target */
typedef struct EXREG { struct EXREG *prev; int (__cdecl *handler)(EXCEPTION_RECORD *, void *, CONTEXT *, void *); } EXREG;
static EXREG *seh_head(void) { EXREG *r; __asm__ volatile("movl %%fs:0, %0" : "=r"(r)); return r; }
static void seh_set_head(EXREG *r) { __asm__ volatile("movl %0, %%fs:0" : : "r"(r) : "memory"); }
static LONG WINAPI UnhandledExceptionFilter(EXCEPTION_POINTERS *ep)
{
    fprintf(stderr, "unhandled game exception 0x%08x\n", ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0);
    return 1;
}
static VOID WINAPI RaiseException(DWORD code, DWORD flags, DWORD nargs, const ULONG_PTR *args)
{
    EXCEPTION_RECORD er; memset(&er, 0, sizeof er); CONTEXT c; memset(&c, 0, sizeof c);
    er.ExceptionCode = code; er.ExceptionFlags = flags; er.NumberParameters = nargs > 15 ? 15 : nargs;
    for (DWORD i = 0; i < er.NumberParameters; i++) er.ExceptionInformation[i] = args[i];
    er.ExceptionAddress = __builtin_return_address(0);
    fprintf(stderr, "game RaiseException 0x%08x\n", code);
    for (EXREG *r = seh_head(); r && r != (EXREG *)0xffffffffu; r = r->prev) {
        void *disp = NULL;
        int res = r->handler(&er, r, &c, &disp);
        if (res == 0) return;                 /* ExceptionContinueExecution */
    }
    EXCEPTION_POINTERS ep = { &er, &c };
    UnhandledExceptionFilter(&ep);
    ExitProcess(3);
}
static VOID WINAPI RtlUnwind(void *target, void *ip, EXCEPTION_RECORD *rec, void *retval)
{
    (void)ip; (void)retval;
    EXCEPTION_RECORD local; CONTEXT c; memset(&c, 0, sizeof c);
    if (!rec) { memset(&local, 0, sizeof local); local.ExceptionCode = 0xC0000027u; rec = &local; }
    rec->ExceptionFlags |= target ? 2 : 6;      /* EXCEPTION_UNWINDING (| EXIT_UNWIND) */
    EXREG *r = seh_head();
    while (r && r != (EXREG *)0xffffffffu && r != (EXREG *)target) {
        void *disp = NULL;
        r->handler(rec, r, &c, &disp);
        r = r->prev;
        seh_set_head(r);
    }
}

/* ---- the remaining game imports: console (the game has none), startup information, version */
typedef struct { DWORD cb; LPSTR r, desk, title; DWORD x, y, xs, ys, xc, yc, fill, flags; WORD show, r2; BYTE *r3; HANDLE in, out, err; } STARTUPINFOA;
static VOID WINAPI GetStartupInfoA(STARTUPINFOA *s) { memset(s, 0, sizeof *s); s->cb = sizeof *s; }
static LPSTR WINAPI GetEnvironmentStrings(void) { static char env[] = "PATH=C:\\\0COMSPEC=C:\\COMMAND.COM\0"; return env; }
static DWORD WINAPI GetVersion(void) { return 0x23F00206u; }       /* what Windows 10 answers: 6.2 build 9200 */
static UINT WINAPI SetHandleCount(UINT n) { return n; }
static BOOL WINAPI SetConsoleCtrlHandler(void *h, BOOL add) { (void)h; (void)add; return TRUE; }
static BOOL WINAPI EnumThreadWindows_(DWORD id, void *fn, intptr_t l) { (void)id; (void)fn; (void)l; return TRUE; }
static BOOL WINAPI GetConsoleMode(HANDLE h, LPDWORD m) { (void)h; if (m) *m = 0; SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
static BOOL WINAPI SetConsoleMode(HANDLE h, DWORD m) { (void)h; (void)m; SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
static BOOL WINAPI GetConsoleScreenBufferInfo(HANDLE h, void *i) { (void)h; (void)i; SetLastError(ERROR_INVALID_HANDLE); return FALSE; }
static DWORD WINAPI GetLargestConsoleWindowSize(HANDLE h) { (void)h; return (25u << 16) | 80u; }
static BOOL WINAPI GetNumberOfConsoleInputEvents(HANDLE h, LPDWORD n) { (void)h; if (n) *n = 0; return TRUE; }
static BOOL WINAPI PeekConsoleInputA(HANDLE h, void *b, DWORD l, LPDWORD n) { (void)h; (void)b; (void)l; if (n) *n = 0; return TRUE; }
static BOOL WINAPI ReadConsoleInputA(HANDLE h, void *b, DWORD l, LPDWORD n) { (void)h; (void)b; (void)l; Sleep(10); if (n) *n = 0; return TRUE; }
static BOOL WINAPI FillConsoleOutputAttribute(HANDLE h, WORD a, DWORD l, DWORD xy, LPDWORD n) { (void)h; (void)a; (void)xy; if (n) *n = l; return TRUE; }
static BOOL WINAPI FillConsoleOutputCharacterA(HANDLE h, CHAR c, DWORD l, DWORD xy, LPDWORD n) { (void)h; (void)c; (void)xy; if (n) *n = l; return TRUE; }
static BOOL WINAPI SetConsoleCursorPosition(HANDLE h, DWORD xy) { (void)h; (void)xy; return TRUE; }
static BOOL WINAPI SetConsoleScreenBufferSize(HANDLE h, DWORD xy) { (void)h; (void)xy; return TRUE; }
static BOOL WINAPI SetConsoleWindowInfo(HANDLE h, BOOL abs, const void *r) { (void)h; (void)abs; (void)r; return TRUE; }
static LPSTR WINAPI GetCommandLineA(void) { static char c[] = "SF2TURBO.EXE"; return c; }
static FARPROC WINAPI GetProcAddress(HMODULE m, LPCSTR name);

#define EXPORT(f) { #f, (void *)f }
static const struct { const char *name; void *fn; } g_exports[] = {
    EXPORT(CloseHandle), EXPORT(CreateFileA), EXPORT(DeleteFileA), { "EnumThreadWindows", (void *)EnumThreadWindows_ },
    EXPORT(ExitProcess), EXPORT(FileTimeToDosDateTime), EXPORT(FileTimeToLocalFileTime), EXPORT(FillConsoleOutputAttribute),
    EXPORT(FillConsoleOutputCharacterA), EXPORT(FindClose), EXPORT(FindFirstFileA), EXPORT(FindNextFileA), EXPORT(GetCommandLineA),
    EXPORT(GetConsoleMode), EXPORT(GetConsoleScreenBufferInfo), EXPORT(GetCurrentThreadId), EXPORT(GetEnvironmentStrings),
    EXPORT(GetFileAttributesA), EXPORT(GetFileType), EXPORT(GetLargestConsoleWindowSize), EXPORT(GetLastError), EXPORT(GetLocalTime),
    EXPORT(GetModuleFileNameA), EXPORT(GetModuleHandleA), EXPORT(GetNumberOfConsoleInputEvents), EXPORT(GetProcAddress),
    EXPORT(GetStartupInfoA), EXPORT(GetStdHandle), EXPORT(GetVersion), EXPORT(MessageBoxA), EXPORT(PeekConsoleInputA),
    EXPORT(RaiseException), EXPORT(ReadConsoleInputA), EXPORT(ReadFile), EXPORT(RtlUnwind), EXPORT(SetConsoleCtrlHandler),
    EXPORT(SetConsoleCursorPosition), EXPORT(SetConsoleMode), EXPORT(SetConsoleScreenBufferSize), EXPORT(SetConsoleWindowInfo),
    EXPORT(SetFilePointer), EXPORT(SetHandleCount), EXPORT(UnhandledExceptionFilter), EXPORT(VirtualAlloc), EXPORT(VirtualFree),
    EXPORT(WriteFile), EXPORT(SetLastError), EXPORT(GetTickCount), EXPORT(Sleep), EXPORT(LoadLibraryA), EXPORT(GetFileAttributesExA),
    EXPORT(CreateDirectoryA), EXPORT(SetCurrentDirectoryA),
};
static FARPROC WINAPI GetProcAddress(HMODULE m, LPCSTR name)
{
    (void)m;
    if ((uintptr_t)name <= 0xffff) return NULL;
    for (size_t i = 0; i < sizeof g_exports / sizeof g_exports[0]; i++) if (!strcmp(g_exports[i].name, name)) return (FARPROC)g_exports[i].fn;
    return NULL;
}
#endif /* __i386__ */

#endif
