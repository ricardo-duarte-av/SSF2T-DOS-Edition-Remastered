/* Reads .7z archives in memory (LZMA SDK by Igor Pavlov, public domain), so that the official patches can be
   left as they are distributed. Separate translation unit: the SDK headers stay out of loader.c. */
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#endif
#include "../third_party/lzma/7z.h"
#include "../third_party/lzma/7zAlloc.h"
#include "../third_party/lzma/7zCrc.h"

typedef struct { ISeekInStream vt; const unsigned char *p; size_t n, pos; } MemIn;
static SRes mem_read(ISeekInStreamPtr pp, void *buf, size_t *size)
{
    MemIn *m = (MemIn *)(void *)pp; size_t k = m->n - m->pos; if (*size < k) k = *size;
    memcpy(buf, m->p + m->pos, k); m->pos += k; *size = k; return SZ_OK;
}
static SRes mem_seek(ISeekInStreamPtr pp, Int64 *pos, ESzSeek origin)
{
    MemIn *m = (MemIn *)(void *)pp; Int64 b = origin == SZ_SEEK_SET ? 0 : origin == SZ_SEEK_CUR ? (Int64)m->pos : (Int64)m->n;
    Int64 np = b + *pos; if (np < 0 || np > (Int64)m->n) return SZ_ERROR_PARAM;
    m->pos = (size_t)np; *pos = np; return SZ_OK;
}
static void *a_alloc(ISzAllocPtr p, size_t size) { (void)p; return size ? malloc(size) : NULL; }
static void a_free(ISzAllocPtr p, void *addr) { (void)p; free(addr); }
static const ISzAlloc g_alloc = { a_alloc, a_free };

/* calls cb(ctx, name, data, size) for every file whose name ends with one of exts (data is malloc'd, cb owns it);
   returns the number of files, -1 if the archive cannot be read */
int unpack7z(const unsigned char *buf, size_t n, const char *const *exts, void (*cb)(void *, const char *, unsigned char *, size_t), void *ctx)
{
    static int crc_ready; if (!crc_ready) { CrcGenerateTable(); crc_ready = 1; }
    MemIn in; in.vt.Read = mem_read; in.vt.Seek = mem_seek; in.p = buf; in.n = n; in.pos = 0;
    CLookToRead2 look; LookToRead2_CreateVTable(&look, False);
    look.buf = (Byte *)malloc(1 << 16); look.bufSize = 1 << 16; look.realStream = &in.vt; LookToRead2_INIT(&look)
    CSzArEx db; SzArEx_Init(&db);
    int count = -1;
    if (look.buf && SzArEx_Open(&db, &look.vt, &g_alloc, &g_alloc) == SZ_OK) {
        count = 0;
        UInt32 block = 0xffffffff; Byte *ob = NULL; size_t obs = 0;
        for (UInt32 i = 0; i < db.NumFiles; i++) {
            if (SzArEx_IsDir(&db, i)) continue;
            UInt16 wn[512]; size_t L = SzArEx_GetFileNameUtf16(&db, i, NULL);
            if (L > 512) continue;
            SzArEx_GetFileNameUtf16(&db, i, wn);
            char name[512]; size_t k = 0;
            for (; k + 1 < L && k < 511; k++) name[k] = wn[k] < 128 ? (char)wn[k] : '_';
            name[k] = 0;
            int want = 0; size_t nl = strlen(name);
            for (int e = 0; exts[e]; e++) { size_t el = strlen(exts[e]); if (nl >= el && !_stricmp(name + nl - el, exts[e])) want = 1; }
            if (!want) continue;
            size_t off = 0, got = 0;
            if (SzArEx_Extract(&db, &look.vt, i, &block, &ob, &obs, &off, &got, &g_alloc, &g_alloc) != SZ_OK) continue;
            unsigned char *copy = malloc(got ? got : 1); memcpy(copy, ob + off, got);
            cb(ctx, name, copy, got); count++;
        }
        free(ob);
    }
    SzArEx_Free(&db, &g_alloc);
    free(look.buf);
    return count;
}
