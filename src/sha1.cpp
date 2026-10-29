// SHA-1 of a file (FIPS 180-1), used to recognise the supported NFS2SEA.EXE.
#include "common.h"

struct Sha1 { u32 h[5]; u32 lo, hi; u8 buf[64]; u32 n; };

static u32 rol(u32 x, int s) { return (x << s) | (x >> (32 - s)); }

static void block(Sha1 *c, const u8 *p)
{
    u32 w[80], a, b, cc, d, e, t;
    int i;
    for (i = 0; i < 16; i++) w[i] = (u32)p[4 * i] << 24 | (u32)p[4 * i + 1] << 16 | (u32)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4];
    for (i = 0; i < 80; i++) {
        u32 f, k;
        if (i < 20)      { f = (b & cc) | (~b & d);           k = 0x5a827999; }
        else if (i < 40) { f = b ^ cc ^ d;                    k = 0x6ed9eba1; }
        else if (i < 60) { f = (b & cc) | (b & d) | (cc & d); k = 0x8f1bbcdc; }
        else             { f = b ^ cc ^ d;                    k = 0xca62c1d6; }
        t = rol(a, 5) + f + e + k + w[i];
        e = d; d = cc; cc = rol(b, 30); b = a; a = t;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}

static void init(Sha1 *c)
{
    c->h[0] = 0x67452301; c->h[1] = 0xefcdab89; c->h[2] = 0x98badcfe; c->h[3] = 0x10325476; c->h[4] = 0xc3d2e1f0;
    c->lo = c->hi = 0; c->n = 0;
}

static void update(Sha1 *c, const u8 *p, u32 len)
{
    while (len--) {
        c->buf[c->n++] = *p++;
        if ((c->lo += 8) < 8) c->hi++;
        if (c->n == 64) { block(c, c->buf); c->n = 0; }
    }
}

static void final(Sha1 *c, char hex[41])
{
    u32 lo = c->lo, hi = c->hi;
    u8 pad = 0x80, z = 0, len[8];
    int i;
    update(c, &pad, 1);
    while (c->n != 56) update(c, &z, 1);
    for (i = 0; i < 4; i++) { len[i] = (u8)(hi >> (24 - 8 * i)); len[4 + i] = (u8)(lo >> (24 - 8 * i)); }
    update(c, len, 8);
    static const char d[] = "0123456789abcdef";
    for (i = 0; i < 20; i++) {
        u8 v = (u8)(c->h[i / 4] >> (24 - 8 * (i % 4)));
        hex[2 * i] = d[v >> 4]; hex[2 * i + 1] = d[v & 15];
    }
    hex[40] = 0;
}

void ult_sha1_file(const char *path, char hex[41], u32 *size)
{
    static u8 buf[32768];
    Sha1 c;
    DWORD r;
    hex[0] = 0; *size = 0;
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    init(&c);
    while (ReadFile(h, buf, sizeof buf, &r, NULL) && r) { update(&c, buf, r); *size += r; }
    CloseHandle(h);
    final(&c, hex);
}
