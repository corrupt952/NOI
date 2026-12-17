// SPDX-License-Identifier: Apache-2.0 OR MIT

#ifndef NOI_H
#define NOI_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    NOI_FMT_GRAY8  = 1,
    NOI_FMT_GRAY16 = 2,
    NOI_FMT_RGB8   = 3,
    NOI_FMT_RGBA8  = 4
} noi_format_t;

typedef struct {
    uint32_t width;
    uint32_t height;
    uint8_t  format;
    uint8_t  flags;
} noi_desc_t;

size_t noi_max_compressed_size(uint32_t width, uint32_t height, noi_format_t format);
int    noi_read_header(const void *src, size_t src_len, noi_desc_t *desc);
size_t noi_encode(const void *pixels, const noi_desc_t *desc, void *dst, size_t dst_cap);
int    noi_decode(const void *src, size_t src_len, void *dst, size_t dst_cap, noi_desc_t *out_desc);
int    noi_decode_crop(const void *src, size_t src_len,
                       uint32_t cx, uint32_t cy, uint32_t cw, uint32_t ch,
                       void *dst, size_t dst_cap);

#ifdef __cplusplus
}
#endif

#ifdef NOI_IMPLEMENTATION

#if defined(__ARM_BIG_ENDIAN) || defined(__AARCH64EB__) || defined(__ARMEB__) || \
    (defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#error "NOI requires a little-endian target (big-endian is unsupported)"
#endif

#include <string.h>

#define NOI_HEADER_SIZE   16u
#define NOI_TRAILER_PAD   16u
#define NOI_MAX_DIM       65535u
#define NOI_TAG_SOLID     0x80000000u
#define NOI_TAG_ALPHA0    0x40000000u
#define NOI_OFF_MASK      0x7FFFFFFFu

#define NOI_SYMBOL_MAX_BITS  88u
#define NOI_BLOCK_MAX_BYTES  ((8u + 64u * NOI_SYMBOL_MAX_BITS + 7u) / 8u)
#define NOI_STREAM_MAX_BYTES (16u * NOI_BLOCK_MAX_BYTES)
#define NOI_TILE_WINDOW      (10240u + NOI_STREAM_MAX_BYTES + 8u)

#if defined(_MSC_VER)
#define NOI_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define NOI_NOINLINE __attribute__((noinline))
#else
#define NOI_NOINLINE
#endif

#define NOI_RGBA_OPAQUE   0x00u
#define NOI_RGBA_VAR_A    0x01u
#define NOI_RGBA_CONST_A  0x02u
#define NOI_RGBA_SOLID_A  0x03u

#if defined(__GNUC__) || defined(__clang__)
#define NOI_LIKELY(x) __builtin_expect(!!(x), 1)
#define NOI_CLZ32(x)  __builtin_clz((x))
#define NOI_CTZ64(x)  __builtin_ctzll((x))
#else
#define NOI_LIKELY(x) (x)
static inline int noi_clz32_fb(uint32_t x) { int n = 0; while (!(x & 0x80000000u)) { n++; x <<= 1; } return n; }
static inline int noi_ctz64_fb(uint64_t x) { int n = 0; while (!(x & 1ULL)) { n++; x >>= 1; } return n; }
#define NOI_CLZ32(x)  noi_clz32_fb((x))
#define NOI_CTZ64(x)  noi_ctz64_fb((x))
#endif

static inline uint32_t noi_bpp(uint8_t fmt) {
    return (fmt >= 1u && fmt <= 4u) ? (uint32_t)fmt : 0u;
}
static inline size_t noi_max_tile_bytes(uint8_t fmt) {
    static const size_t tbl[5] = {0u, 4096u, 6144u, 8192u, 10240u};
    return (fmt <= 4u) ? tbl[fmt] : 0u;
}
static inline int noi_dir_bytes(uint32_t w, uint32_t h, size_t *out) {
    uint64_t tx = ((uint64_t)w + 31u) / 32u, ty = ((uint64_t)h + 31u) / 32u;
    if (ty != 0u && tx > (uint64_t)(SIZE_MAX - NOI_HEADER_SIZE - NOI_TRAILER_PAD) / 4u / ty) return -1;
    *out = (size_t)(tx * ty * 4u);
    return 0;
}
static inline int noi_raw_bytes(uint32_t w, uint32_t h, uint32_t bpp, size_t *out) {
    if (w == 0u || h == 0u || bpp == 0u || (size_t)h > SIZE_MAX / (size_t)bpp / (size_t)w) return -1;
    *out = (size_t)w * (size_t)h * (size_t)bpp;
    return 0;
}
static inline int noi_entry_ok(uint32_t entry, size_t payload_len) {
    return (entry & NOI_TAG_SOLID) || (size_t)(entry & NOI_OFF_MASK) < payload_len;
}
static inline void     noi_put_u16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static inline void     noi_put_u32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static inline uint16_t noi_get_u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static inline uint32_t noi_get_u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

static const uint8_t noi_enc_code[4][16] = {
    {  0,  3,  1, 15,  7, 47,111,239, 31,159, 95,223, 63,191,127,255},
    {  0,  3,  1, 15,  7, 47,111,239, 31,159, 95,223, 63,191,127,255},
    {  0,  3,  1, 15,  7, 47,111,239, 31,159, 95,223, 63,191,127,255},
    {  0,  2,  1,  7,  3, 47, 15,111, 31,159, 95,223, 63,191,127,255}
};
static const uint8_t noi_enc_len[4][16] = {
    {1,3,2,6,4,7,8,8,8,8,8,8,8,8,8,8},
    {1,3,2,6,4,7,8,8,8,8,8,8,8,8,8,8},
    {1,3,2,6,4,7,8,8,8,8,8,8,8,8,8,8},
    {2,2,2,4,3,7,6,7,8,8,8,8,8,8,8,8}
};
static const uint8_t noi_dec_lut_a[256] = {
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x36,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x88,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x57,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0xC8,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x36,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0xA8,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x68,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0xE8,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x36,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x98,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x57,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0xD8,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x36,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0xB8,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x78,
    0x01,0x22,0x01,0x13,0x01,0x22,0x01,0x44,0x01,0x22,0x01,0x13,0x01,0x22,0x01,0xF8
};
static const uint8_t noi_dec_lut_b[256] = {
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x66,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x88,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x57,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0xC8,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x66,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0xA8,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x77,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0xE8,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x66,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x98,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x57,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0xD8,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x66,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0xB8,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x77,
    0x02,0x22,0x12,0x43,0x02,0x22,0x12,0x34,0x02,0x22,0x12,0x43,0x02,0x22,0x12,0xF8
};
static const uint8_t * const noi_dec_lut[4] = {
    noi_dec_lut_a, noi_dec_lut_a, noi_dec_lut_a, noi_dec_lut_b
};

static inline uint32_t noi_zz_enc(int32_t e) {
    return (e >= 0) ? ((uint32_t)e << 1) : (((uint32_t)(-(e + 1)) << 1) | 1u);
}
static inline int32_t noi_zz_dec(uint32_t u) {
    return (u & 1u) ? (-(int32_t)(u >> 1) - 1) : (int32_t)(u >> 1);
}
static inline int32_t noi_med_pred(int32_t a, int32_t b, int32_t c) {
    int32_t mn = a < b ? a : b, mx = a > b ? a : b, p = a + (b - c);
    return p < mn ? mn : (p > mx ? mx : p);
}
static inline int32_t noi_floor_div3(int32_t x) {
    return (int32_t)((int64_t)((uint64_t)((int64_t)x + 2147483649LL) / 3ULL) - 715827883LL);
}
static inline int16_t noi_coset_rec(uint32_t u, uint32_t r, int s_B, int32_t half) {
    return (int16_t)(((uint32_t)noi_zz_dec(u) << s_B) + r - (uint32_t)half);
}

typedef struct { uint64_t buf; int bits; uint8_t *ptr, *start; } noi_bw_t;
typedef struct { const uint8_t *ptr; int bit_off; } noi_br_t;

static inline void noi_bw_init(noi_bw_t *bw, uint8_t *dst) { bw->buf = 0; bw->bits = 0; bw->ptr = bw->start = dst; }
static inline void noi_bw_flush(noi_bw_t *bw) {
    memcpy(bw->ptr, &bw->buf, 8);
    int bytes = bw->bits >> 3;
    bw->ptr += bytes; bw->buf >>= (bytes << 3); bw->bits &= 7;
}
static inline void noi_bw_put(noi_bw_t *bw, uint64_t val, int n) {
    bw->buf |= (val << bw->bits); bw->bits += n; noi_bw_flush(bw);
}
static inline void noi_bw_put_eg0(noi_bw_t *bw, uint32_t v) {
    uint32_t vp = v + 1u;
    int k = 31 - NOI_CLZ32(vp);
    noi_bw_put(bw, 1ULL << k, k + 1);
    if (k > 0) noi_bw_put(bw, vp & ((1u << k) - 1u), k);
}
static inline size_t noi_bw_finish(noi_bw_t *bw) {
    noi_bw_flush(bw);
    if (bw->bits > 0) { *bw->ptr++ = (uint8_t)(bw->buf & 0xFFu); bw->buf = 0; bw->bits = 0; }
    return (size_t)(bw->ptr - bw->start);
}

static inline void     noi_br_init(noi_br_t *br, const uint8_t *src) { br->ptr = src; br->bit_off = 0; }
static inline uint64_t noi_br_peek(const noi_br_t *br) { uint64_t w; memcpy(&w, br->ptr, 8); return w >> br->bit_off; }
static inline void     noi_br_advance(noi_br_t *br, int n) { int t = br->bit_off + n; br->ptr += (t >> 3); br->bit_off = t & 7; }
static inline uint32_t noi_br_get(noi_br_t *br, int n) {
    uint32_t v = (uint32_t)(noi_br_peek(br) & ((1ULL << n) - 1ULL));
    noi_br_advance(br, n);
    return v;
}
static inline uint32_t noi_br_get_eg0(noi_br_t *br) {
    int k = NOI_CTZ64(noi_br_peek(br) | (1ULL << 32));
    noi_br_advance(br, k + 1);
    return (uint32_t)(((1ULL << k) | (k > 0 ? noi_br_get(br, k) : 0u)) - 1ULL);
}

static inline void noi_bw_put_sym(noi_bw_t *bw, const uint8_t *ec, const uint8_t *el,
                                  uint32_t u, uint32_t r, int s_B) {
    if (u < 15u) {
        int l = el[u];
        noi_bw_put(bw, (uint64_t)ec[u] | ((uint64_t)r << l), l + s_B);
    } else {
        noi_bw_put(bw, ec[15], el[15]);
        noi_bw_put_eg0(bw, u - 15u);
        if (s_B > 0) noi_bw_put(bw, r, s_B);
    }
}

static inline void noi_encode_block8x8(noi_bw_t *bw, const int16_t blk[64]) {
    uint32_t sum_abs = 0;
    int nz_cnt = 0;
    for (int i = 0; i < 64; i++) {
        int32_t v = blk[i];
        sum_abs += (uint32_t)(v < 0 ? -v : v);
        nz_cnt += (v != 0);
    }
    if (nz_cnt == 0) {
        bw->bits += 1;
        if (bw->bits >= 32) noi_bw_flush(bw);
        return;
    }
    if (nz_cnt <= 8) {
        noi_bw_put(bw, 3ULL | ((uint64_t)(nz_cnt - 1) << 2), 5);
        for (int i = 0; i < 64; i++) {
            if (blk[i] != 0) {
                noi_bw_put(bw, (uint64_t)i, 6);
                noi_bw_put_eg0(bw, noi_zz_enc(blk[i]) - 1u);
            }
        }
        return;
    }

    int s_B = (sum_abs < 64u) ? 0 : (31 - NOI_CLZ32(sum_abs >> 5));
    if (s_B > 14) s_B = 14;
    uint32_t qm = sum_abs >> (2 + s_B);
    int ctx = (qm <= 5u) ? 0 : (qm <= 9u) ? 1 : (qm <= 13u) ? 2 : 3;
    noi_bw_put(bw, 1ULL | ((uint64_t)((ctx << 4) | s_B) << 2), 8);

    const uint8_t *ec = noi_enc_code[ctx], *el = noi_enc_len[ctx];
    if (s_B == 0) {
        for (int i = 0; i < 64; i += 4) {
            uint32_t u0 = noi_zz_enc(blk[i]), u1 = noi_zz_enc(blk[i+1]), u2 = noi_zz_enc(blk[i+2]), u3 = noi_zz_enc(blk[i+3]);
            if (NOI_LIKELY((u0 | u1 | u2 | u3) < 15u)) {
                int l0 = el[u0], l1 = el[u1], l2 = el[u2], l3 = el[u3];
                bw->buf |= ((uint64_t)ec[u0] | ((uint64_t)ec[u1] << l0) | ((uint64_t)ec[u2] << (l0+l1)) | ((uint64_t)ec[u3] << (l0+l1+l2))) << bw->bits;
                bw->bits += l0 + l1 + l2 + l3;
                noi_bw_flush(bw);
            } else {
                noi_bw_put_sym(bw, ec, el, u0, 0, 0); noi_bw_put_sym(bw, ec, el, u1, 0, 0);
                noi_bw_put_sym(bw, ec, el, u2, 0, 0); noi_bw_put_sym(bw, ec, el, u3, 0, 0);
            }
        }
    } else if (s_B <= 4) {
        int32_t half = 1 << (s_B - 1);
        uint32_t rm = (1u << s_B) - 1u;
        for (int i = 0; i < 64; i += 4) {
            int32_t h0 = (int32_t)blk[i+0] + half; uint32_t r0 = (uint32_t)h0 & rm, u0 = noi_zz_enc((h0 - (int32_t)r0) >> s_B);
            int32_t h1 = (int32_t)blk[i+1] + half; uint32_t r1 = (uint32_t)h1 & rm, u1 = noi_zz_enc((h1 - (int32_t)r1) >> s_B);
            int32_t h2 = (int32_t)blk[i+2] + half; uint32_t r2 = (uint32_t)h2 & rm, u2 = noi_zz_enc((h2 - (int32_t)r2) >> s_B);
            int32_t h3 = (int32_t)blk[i+3] + half; uint32_t r3 = (uint32_t)h3 & rm, u3 = noi_zz_enc((h3 - (int32_t)r3) >> s_B);
            if (NOI_LIKELY((u0 | u1 | u2 | u3) < 15u)) {
                int l0 = el[u0], l1 = el[u1], l2 = el[u2], l3 = el[u3];
                uint64_t p0 = (uint64_t)ec[u0] | ((uint64_t)r0 << l0); int b0 = l0 + s_B;
                uint64_t p1 = (uint64_t)ec[u1] | ((uint64_t)r1 << l1); int b1 = l1 + s_B;
                uint64_t p2 = (uint64_t)ec[u2] | ((uint64_t)r2 << l2); int b2 = l2 + s_B;
                uint64_t p3 = (uint64_t)ec[u3] | ((uint64_t)r3 << l3);
                bw->buf |= (p0 | (p1 << b0) | (p2 << (b0+b1)) | (p3 << (b0+b1+b2))) << bw->bits;
                bw->bits += b0 + b1 + b2 + l3 + s_B;
                noi_bw_flush(bw);
            } else {
                noi_bw_put_sym(bw, ec, el, u0, r0, s_B); noi_bw_put_sym(bw, ec, el, u1, r1, s_B);
                noi_bw_put_sym(bw, ec, el, u2, r2, s_B); noi_bw_put_sym(bw, ec, el, u3, r3, s_B);
            }
        }
    } else {
        int32_t half = 1 << (s_B - 1);
        uint32_t rm = (1u << s_B) - 1u;
        for (int i = 0; i < 64; i += 2) {
            int32_t h0 = (int32_t)blk[i+0] + half; uint32_t r0 = (uint32_t)h0 & rm, u0 = noi_zz_enc((h0 - (int32_t)r0) >> s_B);
            int32_t h1 = (int32_t)blk[i+1] + half; uint32_t r1 = (uint32_t)h1 & rm, u1 = noi_zz_enc((h1 - (int32_t)r1) >> s_B);
            if (NOI_LIKELY((u0 | u1) < 15u)) {
                int l0 = el[u0], l1 = el[u1];
                uint64_t p0 = (uint64_t)ec[u0] | ((uint64_t)r0 << l0); int b0 = l0 + s_B;
                uint64_t p1 = (uint64_t)ec[u1] | ((uint64_t)r1 << l1);
                bw->buf |= (p0 | (p1 << b0)) << bw->bits;
                bw->bits += b0 + l1 + s_B;
                noi_bw_flush(bw);
            } else {
                noi_bw_put_sym(bw, ec, el, u0, r0, s_B);
                noi_bw_put_sym(bw, ec, el, u1, r1, s_B);
            }
        }
    }
}

static inline void noi_decode_slow_k(noi_br_t *br, const uint8_t *lut, int s_B, int32_t half,
                                     int16_t *out, int count) {
    for (int k = 0; k < count; k++) {
        uint8_t ek = lut[noi_br_peek(br) & 0xFFu];
        uint32_t uk = ek >> 4;
        noi_br_advance(br, ek & 0x0F);
        if (uk == 15u) uk = 15u + noi_br_get_eg0(br);
        uint32_t rk = s_B ? noi_br_get(br, s_B) : 0u;
        out[k] = noi_coset_rec(uk, rk, s_B, half);
    }
}

#define NOI_DEC_SYM(lut, w, rm, s, u, r, a) \
    uint8_t _e_##u = (lut)[(w) & 0xFFu]; \
    uint32_t u = _e_##u >> 4; \
    int _l_##u = _e_##u & 0x0F; \
    uint32_t r = (uint32_t)((w) >> _l_##u) & (rm); \
    int a = _l_##u + (s)

static inline void noi_decode_block8x8_single(noi_br_t *br, int16_t blk[64]) {
    uint64_t b0 = noi_br_peek(br);
    if ((b0 & 1ULL) == 0ULL) { noi_br_advance(br, 1); memset(blk, 0, 64 * sizeof(int16_t)); return; }
    if ((b0 & 3ULL) == 3ULL) {
        int nz = (int)((b0 >> 2) & 7ULL) + 1;
        noi_br_advance(br, 5);
        memset(blk, 0, 64 * sizeof(int16_t));
        for (int k = 0; k < nz; k++) {
            uint32_t pos = noi_br_get(br, 6);
            blk[pos] = (int16_t)noi_zz_dec(noi_br_get_eg0(br) + 1u);
        }
        return;
    }
    uint32_t hdr = (uint32_t)((b0 >> 2) & 0x3Fu);
    noi_br_advance(br, 8);
    int s_B = (int)(hdr & 0x0Fu);
    const uint8_t *lut = noi_dec_lut[(hdr >> 4) & 3];
    int32_t half = s_B ? (1 << (s_B - 1)) : 0;
    uint32_t rm = (1u << s_B) - 1u;
    const uint8_t *p = br->ptr;
    int o = br->bit_off;

    if (s_B <= 4) {
        for (int i = 0; i < 64; i += 4) {
            uint64_t w; memcpy(&w, p, 8); w >>= o;
            NOI_DEC_SYM(lut, w, rm, s_B, u0, r0, a0); w >>= a0;
            NOI_DEC_SYM(lut, w, rm, s_B, u1, r1, a1); w >>= a1;
            NOI_DEC_SYM(lut, w, rm, s_B, u2, r2, a2); w >>= a2;
            NOI_DEC_SYM(lut, w, rm, s_B, u3, r3, a3);
            if (NOI_LIKELY((u0 != 15u) & (u1 != 15u) & (u2 != 15u) & (u3 != 15u))) {
                blk[i+0] = noi_coset_rec(u0, r0, s_B, half); blk[i+1] = noi_coset_rec(u1, r1, s_B, half);
                blk[i+2] = noi_coset_rec(u2, r2, s_B, half); blk[i+3] = noi_coset_rec(u3, r3, s_B, half);
                int t = o + a0 + a1 + a2 + a3; p += (t >> 3); o = t & 7;
            } else {
                noi_br_t tmp = {p, o};
                noi_decode_slow_k(&tmp, lut, s_B, half, blk + i, 4);
                p = tmp.ptr; o = tmp.bit_off;
            }
        }
    } else {
        for (int i = 0; i < 64; i += 2) {
            uint64_t w; memcpy(&w, p, 8); w >>= o;
            NOI_DEC_SYM(lut, w, rm, s_B, u0, r0, a0); w >>= a0;
            NOI_DEC_SYM(lut, w, rm, s_B, u1, r1, a1);
            if (NOI_LIKELY((u0 != 15u) & (u1 != 15u))) {
                blk[i+0] = noi_coset_rec(u0, r0, s_B, half); blk[i+1] = noi_coset_rec(u1, r1, s_B, half);
                int t = o + a0 + a1; p += (t >> 3); o = t & 7;
            } else {
                noi_br_t tmp = {p, o};
                noi_decode_slow_k(&tmp, lut, s_B, half, blk + i, 2);
                p = tmp.ptr; o = tmp.bit_off;
            }
        }
    }
    br->ptr = p; br->bit_off = o;
}

static inline void noi_decode_3blocks_lockstep(noi_br_t br[3], int16_t *b0, int16_t *b1, int16_t *b2) {
    uint64_t h0 = noi_br_peek(&br[0]), h1 = noi_br_peek(&br[1]), h2 = noi_br_peek(&br[2]);
    if (NOI_LIKELY(((h0 & 3ULL) == 1ULL) & ((h1 & 3ULL) == 1ULL) & ((h2 & 3ULL) == 1ULL))) {
        uint32_t hd0 = (uint32_t)((h0 >> 2) & 0x3Fu), hd1 = (uint32_t)((h1 >> 2) & 0x3Fu), hd2 = (uint32_t)((h2 >> 2) & 0x3Fu);
        int s0 = (int)(hd0 & 0x0Fu), s1 = (int)(hd1 & 0x0Fu), s2 = (int)(hd2 & 0x0Fu);
        if (NOI_LIKELY((s0 <= 4) & (s1 <= 4) & (s2 <= 4))) {
            noi_br_advance(&br[0], 8); noi_br_advance(&br[1], 8); noi_br_advance(&br[2], 8);
            const uint8_t *l0 = noi_dec_lut[(hd0 >> 4) & 3], *l1 = noi_dec_lut[(hd1 >> 4) & 3], *l2 = noi_dec_lut[(hd2 >> 4) & 3];
            int32_t f0 = s0 ? (1 << (s0 - 1)) : 0, f1 = s1 ? (1 << (s1 - 1)) : 0, f2 = s2 ? (1 << (s2 - 1)) : 0;
            uint32_t rm0 = (1u << s0) - 1u, rm1 = (1u << s1) - 1u, rm2 = (1u << s2) - 1u;
            const uint8_t *p0 = br[0].ptr, *p1 = br[1].ptr, *p2 = br[2].ptr;
            int o0 = br[0].bit_off, o1 = br[1].bit_off, o2 = br[2].bit_off;
            for (int i = 0; i < 64; i += 4) {
                uint64_t w0, w1, w2;
                memcpy(&w0, p0, 8); w0 >>= o0; memcpy(&w1, p1, 8); w1 >>= o1; memcpy(&w2, p2, 8); w2 >>= o2;
                NOI_DEC_SYM(l0, w0, rm0, s0, u0a, r0a, a0a); w0 >>= a0a;
                NOI_DEC_SYM(l1, w1, rm1, s1, u1a, r1a, a1a); w1 >>= a1a;
                NOI_DEC_SYM(l2, w2, rm2, s2, u2a, r2a, a2a); w2 >>= a2a;
                NOI_DEC_SYM(l0, w0, rm0, s0, u0b, r0b, a0b); w0 >>= a0b;
                NOI_DEC_SYM(l1, w1, rm1, s1, u1b, r1b, a1b); w1 >>= a1b;
                NOI_DEC_SYM(l2, w2, rm2, s2, u2b, r2b, a2b); w2 >>= a2b;
                NOI_DEC_SYM(l0, w0, rm0, s0, u0c, r0c, a0c); w0 >>= a0c;
                NOI_DEC_SYM(l1, w1, rm1, s1, u1c, r1c, a1c); w1 >>= a1c;
                NOI_DEC_SYM(l2, w2, rm2, s2, u2c, r2c, a2c); w2 >>= a2c;
                NOI_DEC_SYM(l0, w0, rm0, s0, u0d, r0d, a0d);
                NOI_DEC_SYM(l1, w1, rm1, s1, u1d, r1d, a1d);
                NOI_DEC_SYM(l2, w2, rm2, s2, u2d, r2d, a2d);
                if (NOI_LIKELY((u0a != 15u) & (u0b != 15u) & (u0c != 15u) & (u0d != 15u) &
                               (u1a != 15u) & (u1b != 15u) & (u1c != 15u) & (u1d != 15u) &
                               (u2a != 15u) & (u2b != 15u) & (u2c != 15u) & (u2d != 15u))) {
                    b0[i+0] = noi_coset_rec(u0a, r0a, s0, f0); b0[i+1] = noi_coset_rec(u0b, r0b, s0, f0);
                    b0[i+2] = noi_coset_rec(u0c, r0c, s0, f0); b0[i+3] = noi_coset_rec(u0d, r0d, s0, f0);
                    b1[i+0] = noi_coset_rec(u1a, r1a, s1, f1); b1[i+1] = noi_coset_rec(u1b, r1b, s1, f1);
                    b1[i+2] = noi_coset_rec(u1c, r1c, s1, f1); b1[i+3] = noi_coset_rec(u1d, r1d, s1, f1);
                    b2[i+0] = noi_coset_rec(u2a, r2a, s2, f2); b2[i+1] = noi_coset_rec(u2b, r2b, s2, f2);
                    b2[i+2] = noi_coset_rec(u2c, r2c, s2, f2); b2[i+3] = noi_coset_rec(u2d, r2d, s2, f2);
                    int t0 = o0 + a0a + a0b + a0c + a0d; p0 += (t0 >> 3); o0 = t0 & 7;
                    int t1 = o1 + a1a + a1b + a1c + a1d; p1 += (t1 >> 3); o1 = t1 & 7;
                    int t2 = o2 + a2a + a2b + a2c + a2d; p2 += (t2 >> 3); o2 = t2 & 7;
                } else {
                    noi_br_t t0 = {p0, o0}, t1 = {p1, o1}, t2 = {p2, o2};
                    noi_decode_slow_k(&t0, l0, s0, f0, b0 + i, 4);
                    noi_decode_slow_k(&t1, l1, s1, f1, b1 + i, 4);
                    noi_decode_slow_k(&t2, l2, s2, f2, b2 + i, 4);
                    p0 = t0.ptr; o0 = t0.bit_off; p1 = t1.ptr; o1 = t1.bit_off; p2 = t2.ptr; o2 = t2.bit_off;
                }
            }
            br[0].ptr = p0; br[0].bit_off = o0; br[1].ptr = p1; br[1].bit_off = o1; br[2].ptr = p2; br[2].bit_off = o2;
            return;
        }
    }
    noi_decode_block8x8_single(&br[0], b0);
    noi_decode_block8x8_single(&br[1], b1);
    noi_decode_block8x8_single(&br[2], b2);
}

static inline size_t noi_encode_plane_1stream(const int16_t blk[16][64], uint8_t *dst) {
    noi_bw_t bw;
    noi_bw_init(&bw, dst);
    for (int b = 0; b < 16; b++) noi_encode_block8x8(&bw, blk[b]);
    return noi_bw_finish(&bw);
}

static size_t noi_encode_plane_4stream(const int16_t blk[16][64], uint8_t *dst) {
    uint8_t *p = dst + 6;
    for (int s = 0; s < 4; s++) {
        noi_bw_t bw;
        noi_bw_init(&bw, p);
        for (int k = 0; k < 4; k++) noi_encode_block8x8(&bw, blk[s * 4 + k]);
        size_t sz = noi_bw_finish(&bw);
        if (s < 3) noi_put_u16(dst + s * 2, (uint16_t)sz);
        p += sz;
    }
    return (size_t)(p - dst);
}

static inline void noi_decode_4blocks_lockstep(noi_br_t br[4], int16_t *b0, int16_t *b1, int16_t *b2, int16_t *b3) {
    uint64_t h0 = noi_br_peek(&br[0]), h1 = noi_br_peek(&br[1]), h2 = noi_br_peek(&br[2]), h3 = noi_br_peek(&br[3]);
    if (NOI_LIKELY(((h0 & 3ULL) == 1ULL) & ((h1 & 3ULL) == 1ULL) & ((h2 & 3ULL) == 1ULL) & ((h3 & 3ULL) == 1ULL))) {
        uint32_t hd0 = (uint32_t)((h0 >> 2) & 0x3Fu), hd1 = (uint32_t)((h1 >> 2) & 0x3Fu);
        uint32_t hd2 = (uint32_t)((h2 >> 2) & 0x3Fu), hd3 = (uint32_t)((h3 >> 2) & 0x3Fu);
        noi_br_advance(&br[0], 8); noi_br_advance(&br[1], 8); noi_br_advance(&br[2], 8); noi_br_advance(&br[3], 8);
        int s0 = (int)(hd0 & 0x0Fu), s1 = (int)(hd1 & 0x0Fu), s2 = (int)(hd2 & 0x0Fu), s3 = (int)(hd3 & 0x0Fu);
        const uint8_t *l0 = noi_dec_lut[(hd0 >> 4) & 3], *l1 = noi_dec_lut[(hd1 >> 4) & 3];
        const uint8_t *l2 = noi_dec_lut[(hd2 >> 4) & 3], *l3 = noi_dec_lut[(hd3 >> 4) & 3];
        int32_t f0 = s0 ? (1 << (s0 - 1)) : 0, f1 = s1 ? (1 << (s1 - 1)) : 0;
        int32_t f2 = s2 ? (1 << (s2 - 1)) : 0, f3 = s3 ? (1 << (s3 - 1)) : 0;
        uint32_t rm0 = (1u << s0) - 1u, rm1 = (1u << s1) - 1u, rm2 = (1u << s2) - 1u, rm3 = (1u << s3) - 1u;
        const uint8_t *p0 = br[0].ptr, *p1 = br[1].ptr, *p2 = br[2].ptr, *p3 = br[3].ptr;
        int o0 = br[0].bit_off, o1 = br[1].bit_off, o2 = br[2].bit_off, o3 = br[3].bit_off;
        for (int i = 0; i < 64; i += 2) {
            uint64_t w0, w1, w2, w3;
            memcpy(&w0, p0, 8); w0 >>= o0; memcpy(&w1, p1, 8); w1 >>= o1;
            memcpy(&w2, p2, 8); w2 >>= o2; memcpy(&w3, p3, 8); w3 >>= o3;
            NOI_DEC_SYM(l0, w0, rm0, s0, u0a, r0a, a0a); w0 >>= a0a;
            NOI_DEC_SYM(l1, w1, rm1, s1, u1a, r1a, a1a); w1 >>= a1a;
            NOI_DEC_SYM(l2, w2, rm2, s2, u2a, r2a, a2a); w2 >>= a2a;
            NOI_DEC_SYM(l3, w3, rm3, s3, u3a, r3a, a3a); w3 >>= a3a;
            NOI_DEC_SYM(l0, w0, rm0, s0, u0b, r0b, a0b);
            NOI_DEC_SYM(l1, w1, rm1, s1, u1b, r1b, a1b);
            NOI_DEC_SYM(l2, w2, rm2, s2, u2b, r2b, a2b);
            NOI_DEC_SYM(l3, w3, rm3, s3, u3b, r3b, a3b);
            if (NOI_LIKELY((u0a != 15u) & (u0b != 15u) & (u1a != 15u) & (u1b != 15u) &
                           (u2a != 15u) & (u2b != 15u) & (u3a != 15u) & (u3b != 15u))) {
                b0[i+0] = noi_coset_rec(u0a, r0a, s0, f0); b0[i+1] = noi_coset_rec(u0b, r0b, s0, f0);
                b1[i+0] = noi_coset_rec(u1a, r1a, s1, f1); b1[i+1] = noi_coset_rec(u1b, r1b, s1, f1);
                b2[i+0] = noi_coset_rec(u2a, r2a, s2, f2); b2[i+1] = noi_coset_rec(u2b, r2b, s2, f2);
                b3[i+0] = noi_coset_rec(u3a, r3a, s3, f3); b3[i+1] = noi_coset_rec(u3b, r3b, s3, f3);
                int t0 = o0 + a0a + a0b; p0 += (t0 >> 3); o0 = t0 & 7;
                int t1 = o1 + a1a + a1b; p1 += (t1 >> 3); o1 = t1 & 7;
                int t2 = o2 + a2a + a2b; p2 += (t2 >> 3); o2 = t2 & 7;
                int t3 = o3 + a3a + a3b; p3 += (t3 >> 3); o3 = t3 & 7;
            } else {
                noi_br_t t0 = {p0, o0}, t1 = {p1, o1}, t2 = {p2, o2}, t3 = {p3, o3};
                noi_decode_slow_k(&t0, l0, s0, f0, b0 + i, 2);
                noi_decode_slow_k(&t1, l1, s1, f1, b1 + i, 2);
                noi_decode_slow_k(&t2, l2, s2, f2, b2 + i, 2);
                noi_decode_slow_k(&t3, l3, s3, f3, b3 + i, 2);
                p0 = t0.ptr; o0 = t0.bit_off; p1 = t1.ptr; o1 = t1.bit_off;
                p2 = t2.ptr; o2 = t2.bit_off; p3 = t3.ptr; o3 = t3.bit_off;
            }
        }
        br[0].ptr = p0; br[0].bit_off = o0; br[1].ptr = p1; br[1].bit_off = o1;
        br[2].ptr = p2; br[2].bit_off = o2; br[3].ptr = p3; br[3].bit_off = o3;
        return;
    }
    noi_decode_block8x8_single(&br[0], b0); noi_decode_block8x8_single(&br[1], b1);
    noi_decode_block8x8_single(&br[2], b2); noi_decode_block8x8_single(&br[3], b3);
}

#undef NOI_DEC_SYM

static inline void noi_decode_plane_4stream(const uint8_t *src, int16_t blk[16][64]) {
    uint16_t l0 = noi_get_u16(src + 0), l1 = noi_get_u16(src + 2), l2 = noi_get_u16(src + 4);
    const uint8_t *base = src + 6;
    noi_br_t br[4];
    noi_br_init(&br[0], base);           noi_br_init(&br[1], base + l0);
    noi_br_init(&br[2], base + l0 + l1); noi_br_init(&br[3], base + l0 + l1 + l2);
    for (int c = 0; c < 4; c++) noi_decode_4blocks_lockstep(br, blk[c], blk[4+c], blk[8+c], blk[12+c]);
}

static inline void noi_med_fwd_u8(const uint8_t tile[32][32], int16_t blk[16][64]) {
    blk[0][0] = 0;
    for (int x = 1; x < 32; x++) blk[x >> 3][x & 7] = (int16_t)(int8_t)(uint8_t)(tile[0][x] - tile[0][x - 1]);
    for (int y = 1; y < 32; y++) {
        const uint8_t *cur = tile[y], *prv = tile[y - 1];
        int by = (y >> 3) * 4, ry = (y & 7) * 8;
        blk[by][ry] = (int16_t)(int8_t)(uint8_t)(cur[0] - prv[0]);
        for (int x = 1; x < 32; x++) {
            blk[by + (x >> 3)][ry + (x & 7)] = (int16_t)(int8_t)(uint8_t)((int32_t)cur[x] - noi_med_pred(cur[x - 1], prv[x], prv[x - 1]));
        }
    }
}

static inline void noi_med_inv_u8(uint8_t anchor, const int16_t blk[16][64], uint8_t tile[32][32]) {
    tile[0][0] = anchor;
    for (int x = 1; x < 32; x++) tile[0][x] = (uint8_t)((int32_t)tile[0][x - 1] + (int32_t)blk[x >> 3][x & 7]);
    for (int y = 1; y < 32; y++) {
        uint8_t *cur = tile[y]; const uint8_t *prv = tile[y - 1];
        int by = (y >> 3) * 4, ry = (y & 7) * 8;
        int32_t a = (uint8_t)((int32_t)prv[0] + (int32_t)blk[by][ry]), c = prv[0];
        cur[0] = (uint8_t)a;
        for (int bx = 0; bx < 4; bx++) {
            const int16_t *rp = &blk[by + bx][ry];
            for (int dx = (bx == 0) ? 1 : 0; dx < 8; dx++) {
                int x = bx * 8 + dx, b = prv[x];
                a = (uint8_t)(noi_med_pred(a, b, c) + (int32_t)rp[dx]);
                cur[x] = (uint8_t)a; c = b;
            }
        }
    }
}

static inline void noi_med_fwd_i16(const int16_t tile[32][32], int16_t blk[16][64]) {
    blk[0][0] = 0;
    for (int x = 1; x < 32; x++) blk[x >> 3][x & 7] = (int16_t)(tile[0][x] - tile[0][x - 1]);
    for (int y = 1; y < 32; y++) {
        const int16_t *cur = tile[y], *prv = tile[y - 1];
        int by = (y >> 3) * 4, ry = (y & 7) * 8;
        blk[by][ry] = (int16_t)(cur[0] - prv[0]);
        for (int x = 1; x < 32; x++) {
            blk[by + (x >> 3)][ry + (x & 7)] = (int16_t)((int32_t)cur[x] - noi_med_pred(cur[x - 1], prv[x], prv[x - 1]));
        }
    }
}

static inline void noi_med_fwd_u16(const uint16_t tile[32][32], int16_t blk[16][64]) {
    blk[0][0] = 0;
    for (int x = 1; x < 32; x++) blk[x >> 3][x & 7] = (int16_t)(uint16_t)(tile[0][x] - tile[0][x - 1]);
    for (int y = 1; y < 32; y++) {
        const uint16_t *cur = tile[y], *prv = tile[y - 1];
        int by = (y >> 3) * 4, ry = (y & 7) * 8;
        blk[by][ry] = (int16_t)(uint16_t)(cur[0] - prv[0]);
        for (int x = 1; x < 32; x++) {
            blk[by + (x >> 3)][ry + (x & 7)] = (int16_t)(uint16_t)((int32_t)cur[x] - noi_med_pred(cur[x - 1], prv[x], prv[x - 1]));
        }
    }
}

static inline void noi_med_inv_u16(uint16_t anchor, const int16_t blk[16][64], uint16_t tile[32][32]) {
    tile[0][0] = anchor;
    for (int x = 1; x < 32; x++) tile[0][x] = (uint16_t)((int32_t)tile[0][x - 1] + (int32_t)blk[x >> 3][x & 7]);
    for (int y = 1; y < 32; y++) {
        uint16_t *cur = tile[y]; const uint16_t *prv = tile[y - 1];
        int by = (y >> 3) * 4, ry = (y & 7) * 8;
        int32_t a = (uint16_t)((int32_t)prv[0] + (int32_t)blk[by][ry]), c = prv[0];
        cur[0] = (uint16_t)a;
        for (int bx = 0; bx < 4; bx++) {
            const int16_t *rp = &blk[by + bx][ry];
            for (int dx = (bx == 0) ? 1 : 0; dx < 8; dx++) {
                int x = bx * 8 + dx, b = prv[x];
                a = (uint16_t)(noi_med_pred(a, b, c) + (int32_t)rp[dx]);
                cur[x] = (uint16_t)a; c = b;
            }
        }
    }
}

static inline void noi_ycocg3_inv_rgb(int32_t y, int32_t co, int32_t cg, uint8_t *out) {
    int32_t t = y - noi_floor_div3(cg), g = cg + t, b = t - (co >> 1);
    out[0] = (uint8_t)(b + co); out[1] = (uint8_t)g; out[2] = (uint8_t)b;
}

static inline void noi_fused_strip_color(
    int strip_y, int y_lim, int x_lim, int out_ch, uint8_t const_a, int has_var_a,
    uint8_t prv_y[32], int16_t prv_co[32], int16_t prv_cg[32], uint8_t prv_a[32],
    const int16_t sy[4][64], const int16_t sco[4][64], const int16_t scg[4][64], const int16_t sa[4][64],
    uint8_t *dst, uint32_t stride_px)
{
    int dy_start = 0;
    if (strip_y == 0) {
        int32_t ay = prv_y[0], aco = prv_co[0], acg = prv_cg[0];
        int32_t aa = has_var_a ? (int32_t)prv_a[0] : (int32_t)const_a;
        if (x_lim > 0) { noi_ycocg3_inv_rgb(ay, aco, acg, dst); if (out_ch == 4) dst[3] = (uint8_t)aa; }
        for (int x = 1; x < x_lim; x++) {
            int bx = x >> 3, rx = x & 7;
            ay = (uint8_t)(ay + (int32_t)sy[bx][rx]);
            aco = (int16_t)(uint16_t)(aco + (int32_t)sco[bx][rx]);
            acg = (int16_t)(uint16_t)(acg + (int32_t)scg[bx][rx]);
            prv_y[x] = (uint8_t)ay; prv_co[x] = (int16_t)aco; prv_cg[x] = (int16_t)acg;
            uint8_t *px = dst + (size_t)x * (size_t)out_ch;
            noi_ycocg3_inv_rgb(ay, aco, acg, px);
            if (out_ch == 4) {
                if (has_var_a) { aa = (uint8_t)(aa + (int32_t)sa[bx][rx]); prv_a[x] = (uint8_t)aa; }
                px[3] = (uint8_t)aa;
            }
        }
        dy_start = 1;
    }
    int y_end = (strip_y + 8 < y_lim) ? (strip_y + 8) : y_lim;
    if (NOI_LIKELY(x_lim == 32 && out_ch == 3)) {
        for (int y = strip_y + dy_start; y < y_end; y++) {
            uint8_t *out = dst + (size_t)y * (size_t)stride_px * 3u;
            int ry_off = (y & 7) * 8;
            int32_t cy = prv_y[0], cco = prv_co[0], ccg = prv_cg[0];
            int32_t ay = (uint8_t)(cy + (int32_t)sy[0][ry_off]);
            int32_t aco = (int16_t)(uint16_t)(cco + (int32_t)sco[0][ry_off]);
            int32_t acg = (int16_t)(uint16_t)(ccg + (int32_t)scg[0][ry_off]);
            prv_y[0] = (uint8_t)ay; prv_co[0] = (int16_t)aco; prv_cg[0] = (int16_t)acg;
            noi_ycocg3_inv_rgb(ay, aco, acg, out);
            for (int bx = 0; bx < 4; bx++) {
                const int16_t *ry = &sy[bx][ry_off], *rco = &sco[bx][ry_off], *rcg = &scg[bx][ry_off];
                for (int dx = (bx == 0) ? 1 : 0; dx < 8; dx++) {
                    int x = bx * 8 + dx;
                    int32_t by_v = prv_y[x], bco_v = prv_co[x], bcg_v = prv_cg[x];
                    ay = (uint8_t)(noi_med_pred(ay, by_v, cy) + (int32_t)ry[dx]);
                    aco = (int16_t)(uint16_t)(noi_med_pred(aco, bco_v, cco) + (int32_t)rco[dx]);
                    acg = (int16_t)(uint16_t)(noi_med_pred(acg, bcg_v, ccg) + (int32_t)rcg[dx]);
                    cy = by_v; cco = bco_v; ccg = bcg_v;
                    prv_y[x] = (uint8_t)ay; prv_co[x] = (int16_t)aco; prv_cg[x] = (int16_t)acg;
                    noi_ycocg3_inv_rgb(ay, aco, acg, out + 3 * x);
                }
            }
        }
    } else {
        for (int y = strip_y + dy_start; y < y_end; y++) {
            uint8_t *out = dst + (size_t)y * (size_t)stride_px * (size_t)out_ch;
            int ry_off = (y & 7) * 8;
            int32_t cy = prv_y[0], cco = prv_co[0], ccg = prv_cg[0];
            int32_t ca = has_var_a ? (int32_t)prv_a[0] : (int32_t)const_a;
            int32_t ay = (uint8_t)(cy + (int32_t)sy[0][ry_off]);
            int32_t aco = (int16_t)(uint16_t)(cco + (int32_t)sco[0][ry_off]);
            int32_t acg = (int16_t)(uint16_t)(ccg + (int32_t)scg[0][ry_off]);
            int32_t aa = has_var_a ? (uint8_t)(ca + (int32_t)sa[0][ry_off]) : (int32_t)const_a;
            prv_y[0] = (uint8_t)ay; prv_co[0] = (int16_t)aco; prv_cg[0] = (int16_t)acg;
            if (has_var_a) prv_a[0] = (uint8_t)aa;
            if (x_lim > 0) { noi_ycocg3_inv_rgb(ay, aco, acg, out); if (out_ch == 4) out[3] = (uint8_t)aa; }
            for (int x = 1; x < x_lim; x++) {
                int bx = x >> 3, rx = ry_off + (x & 7);
                int32_t by_v = prv_y[x], bco_v = prv_co[x], bcg_v = prv_cg[x];
                ay = (uint8_t)(noi_med_pred(ay, by_v, cy) + (int32_t)sy[bx][rx]);
                aco = (int16_t)(uint16_t)(noi_med_pred(aco, bco_v, cco) + (int32_t)sco[bx][rx]);
                acg = (int16_t)(uint16_t)(noi_med_pred(acg, bcg_v, ccg) + (int32_t)scg[bx][rx]);
                cy = by_v; cco = bco_v; ccg = bcg_v;
                prv_y[x] = (uint8_t)ay; prv_co[x] = (int16_t)aco; prv_cg[x] = (int16_t)acg;
                uint8_t *px = out + (size_t)x * (size_t)out_ch;
                noi_ycocg3_inv_rgb(ay, aco, acg, px);
                if (out_ch == 4) {
                    if (has_var_a) {
                        int32_t ba_v = prv_a[x];
                        aa = (uint8_t)(noi_med_pred(aa, ba_v, ca) + (int32_t)sa[bx][rx]);
                        ca = ba_v; prv_a[x] = (uint8_t)aa;
                    }
                    px[3] = (uint8_t)aa;
                }
            }
        }
    }
}

static size_t noi_encode_tile_gray8(const uint8_t *src, uint32_t w, uint32_t h,
                                    uint32_t x0, uint32_t y0, uint8_t *dst, uint32_t *out_entry) {
    uint8_t tile[32][32]; int16_t blks[16][64];
    uint8_t v0 = src[(size_t)y0 * (size_t)w + (size_t)x0];
    uint32_t diff = 0;
    if (NOI_LIKELY(y0 + 32u <= h && x0 + 32u <= w)) {
        for (uint32_t y = 0; y < 32u; y++) {
            const uint8_t *row = src + (size_t)(y0 + y) * (size_t)w + (size_t)x0;
            memcpy(tile[y], row, 32u);
            for (uint32_t x = 0; x < 32u; x++) diff |= (uint32_t)(row[x] ^ v0);
        }
    } else {
        for (uint32_t y = 0; y < 32u; y++) {
            const uint8_t *row = src + (size_t)((y0 + y < h) ? (y0 + y) : (h - 1u)) * (size_t)w;
            for (uint32_t x = 0; x < 32u; x++) {
                uint8_t v = row[(x0 + x < w) ? (x0 + x) : (w - 1u)];
                tile[y][x] = v; diff |= (uint32_t)(v ^ v0);
            }
        }
    }
    if (diff == 0u) { *out_entry = NOI_TAG_SOLID | (uint32_t)v0; return 0u; }
    dst[0] = tile[0][0];
    noi_med_fwd_u8(tile, blks);
    return 1u + noi_encode_plane_4stream(blks, dst + 1);
}

static size_t noi_encode_tile_gray16(const uint16_t *src, uint32_t w, uint32_t h,
                                     uint32_t x0, uint32_t y0, uint8_t *dst, uint32_t *out_entry) {
    uint16_t tile[32][32]; int16_t blks[16][64];
    uint16_t v0 = src[(size_t)y0 * (size_t)w + (size_t)x0];
    uint32_t diff = 0;
    if (NOI_LIKELY(y0 + 32u <= h && x0 + 32u <= w)) {
        for (uint32_t y = 0; y < 32u; y++) {
            const uint16_t *row = src + (size_t)(y0 + y) * (size_t)w + (size_t)x0;
            memcpy(tile[y], row, 32u * sizeof(uint16_t));
            for (uint32_t x = 0; x < 32u; x++) diff |= (uint32_t)(row[x] ^ v0);
        }
    } else {
        for (uint32_t y = 0; y < 32u; y++) {
            const uint16_t *row = src + (size_t)((y0 + y < h) ? (y0 + y) : (h - 1u)) * (size_t)w;
            for (uint32_t x = 0; x < 32u; x++) {
                uint16_t v = row[(x0 + x < w) ? (x0 + x) : (w - 1u)];
                tile[y][x] = v; diff |= (uint32_t)(v ^ v0);
            }
        }
    }
    if (diff == 0u) { *out_entry = NOI_TAG_SOLID | (uint32_t)v0; return 0u; }
    noi_put_u16(dst, tile[0][0]);
    noi_med_fwd_u16(tile, blks);
    return 2u + noi_encode_plane_4stream(blks, dst + 2);
}

static inline size_t noi_encode_ycocg3_planes(const uint8_t yp[32][32], const int16_t cop[32][32],
                                              const int16_t cgp[32][32], uint8_t *dst) {
    int16_t blks[16][64];
    dst[0] = yp[0][0];
    noi_put_u16(dst + 1, (uint16_t)cop[0][0]);
    noi_put_u16(dst + 3, (uint16_t)cgp[0][0]);
    uint8_t *p = dst + 9;
    noi_med_fwd_u8(yp, blks);   uint16_t ly  = (uint16_t)noi_encode_plane_1stream(blks, p); p += ly;
    noi_med_fwd_i16(cop, blks); uint16_t lco = (uint16_t)noi_encode_plane_1stream(blks, p); p += lco;
    noi_med_fwd_i16(cgp, blks); p += noi_encode_plane_1stream(blks, p);
    noi_put_u16(dst + 5, ly);
    noi_put_u16(dst + 7, lco);
    return (size_t)(p - dst);
}

static size_t noi_encode_tile_color(const uint8_t *src, uint32_t w, uint32_t h,
                                    uint32_t x0, uint32_t y0, int ch, uint8_t *dst, uint32_t *out_entry) {
    uint8_t yp[32][32], ap[32][32];
    int16_t cop[32][32], cgp[32][32];
    const uint8_t *p0 = src + ((size_t)y0 * (size_t)w + (size_t)x0) * (size_t)ch;
    uint8_t r0 = p0[0], g0 = p0[1], b0 = p0[2], a0 = (ch == 4) ? p0[3] : 255u;
    uint32_t diff_rgb = 0, diff_a = 0;

    if (NOI_LIKELY(y0 + 32u <= h && x0 + 32u <= w)) {
        for (uint32_t y = 0; y < 32u; y++) {
            const uint8_t *row = src + ((size_t)(y0 + y) * (size_t)w + (size_t)x0) * (size_t)ch;
            for (uint32_t x = 0; x < 32u; x++) {
                const uint8_t *px = row + (size_t)x * (size_t)ch;
                int32_t r = px[0], g = px[1], b = px[2];
                diff_rgb |= (uint32_t)((r ^ r0) | (g ^ g0) | (b ^ b0));
                int32_t co = r - b, t = b + (co >> 1), cg = g - t;
                yp[y][x] = (uint8_t)(t + noi_floor_div3(cg));
                cop[y][x] = (int16_t)co; cgp[y][x] = (int16_t)cg;
                if (ch == 4) { ap[y][x] = px[3]; diff_a |= (uint32_t)(px[3] ^ a0); }
            }
        }
    } else {
        for (uint32_t y = 0; y < 32u; y++) {
            const uint8_t *row = src + (size_t)((y0 + y < h) ? (y0 + y) : (h - 1u)) * (size_t)w * (size_t)ch;
            for (uint32_t x = 0; x < 32u; x++) {
                const uint8_t *px = row + (size_t)((x0 + x < w) ? (x0 + x) : (w - 1u)) * (size_t)ch;
                int32_t r = px[0], g = px[1], b = px[2];
                diff_rgb |= (uint32_t)((r ^ r0) | (g ^ g0) | (b ^ b0));
                int32_t co = r - b, t = b + (co >> 1), cg = g - t;
                yp[y][x] = (uint8_t)(t + noi_floor_div3(cg));
                cop[y][x] = (int16_t)co; cgp[y][x] = (int16_t)cg;
                if (ch == 4) { ap[y][x] = px[3]; diff_a |= (uint32_t)(px[3] ^ a0); }
            }
        }
    }

    uint32_t rgb = ((uint32_t)r0 << 16) | ((uint32_t)g0 << 8) | (uint32_t)b0;
    if (ch == 3) {
        if (diff_rgb == 0u) { *out_entry = NOI_TAG_SOLID | rgb; return 0u; }
        return noi_encode_ycocg3_planes(yp, cop, cgp, dst);
    }
    if (diff_rgb == 0u && diff_a == 0u) {
        if (a0 == 255u) { *out_entry = NOI_TAG_SOLID | rgb; return 0u; }
        if (a0 == 0u)   { *out_entry = NOI_TAG_SOLID | NOI_TAG_ALPHA0 | rgb; return 0u; }
        dst[0] = NOI_RGBA_SOLID_A; dst[1] = r0; dst[2] = g0; dst[3] = b0; dst[4] = a0;
        return 5u;
    }
    if (diff_a == 0u) {
        if (a0 == 255u) { dst[0] = NOI_RGBA_OPAQUE; return 1u + noi_encode_ycocg3_planes(yp, cop, cgp, dst + 1); }
        dst[0] = NOI_RGBA_CONST_A; dst[1] = a0; return 2u + noi_encode_ycocg3_planes(yp, cop, cgp, dst + 2);
    }
    int16_t blks[16][64];
    dst[0] = NOI_RGBA_VAR_A;
    uint8_t *tp = dst + 1, *p = tp + 12;
    tp[0] = yp[0][0]; noi_put_u16(tp + 1, (uint16_t)cop[0][0]); noi_put_u16(tp + 3, (uint16_t)cgp[0][0]); tp[5] = ap[0][0];
    noi_med_fwd_u8(yp, blks);   uint16_t ly  = (uint16_t)noi_encode_plane_1stream(blks, p); p += ly;
    noi_med_fwd_i16(cop, blks); uint16_t lco = (uint16_t)noi_encode_plane_1stream(blks, p); p += lco;
    noi_med_fwd_i16(cgp, blks); uint16_t lcg = (uint16_t)noi_encode_plane_1stream(blks, p); p += lcg;
    noi_med_fwd_u8(ap, blks);   p += noi_encode_plane_1stream(blks, p);
    noi_put_u16(tp + 6, ly); noi_put_u16(tp + 8, lco); noi_put_u16(tp + 10, lcg);
    return (size_t)(p - dst);
}

static inline void noi_fill_solid_color(uint8_t *dst, uint32_t stride_px, int ch,
                                        int x_lim, int y_lim, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    for (int y = 0; y < y_lim; y++) {
        uint8_t *row = dst + (size_t)y * (size_t)stride_px * (size_t)ch;
        for (int x = 0; x < x_lim; x++) {
            uint8_t *px = row + (size_t)x * (size_t)ch;
            px[0] = r; px[1] = g; px[2] = b; if (ch == 4) px[3] = a;
        }
    }
}

static inline void noi_decode_ycocg3(const uint8_t *tp, int ch, uint8_t const_a,
                                     uint8_t *dst, uint32_t stride_px, int x_lim, int y_lim) {
    uint16_t ly = noi_get_u16(tp + 5), lco = noi_get_u16(tp + 7);
    const uint8_t *base = tp + 9;
    noi_br_t br[3];
    noi_br_init(&br[0], base); noi_br_init(&br[1], base + ly); noi_br_init(&br[2], base + ly + lco);
    uint8_t prv_y[32], dummy_a[32];
    int16_t prv_co[32], prv_cg[32], sy[4][64], sco[4][64], scg[4][64], dummy_sa[4][64];
    prv_y[0] = tp[0]; prv_co[0] = (int16_t)noi_get_u16(tp + 1); prv_cg[0] = (int16_t)noi_get_u16(tp + 3);
    for (int strip = 0; strip < 4 && strip * 8 < y_lim; strip++) {
        for (int bx = 0; bx < 4; bx++) noi_decode_3blocks_lockstep(br, sy[bx], sco[bx], scg[bx]);
        noi_fused_strip_color(strip * 8, y_lim, x_lim, ch, const_a, 0,
                              prv_y, prv_co, prv_cg, dummy_a, sy, sco, scg, dummy_sa, dst, stride_px);
    }
}

static inline void noi_fill_solid_tile(uint8_t fmt, uint32_t entry, void *dst, uint32_t stride_px, int x_lim, int y_lim) {
    if (fmt == NOI_FMT_GRAY8) {
        uint8_t *out = (uint8_t *)dst;
        for (int y = 0; y < y_lim; y++) memset(out + (size_t)y * (size_t)stride_px, (uint8_t)(entry & 0xFFu), (size_t)x_lim);
    } else if (fmt == NOI_FMT_GRAY16) {
        uint8_t *out = (uint8_t *)dst;
        uint16_t v = (uint16_t)(entry & 0xFFFFu);
        for (int y = 0; y < y_lim; y++) {
            uint8_t *row = out + (size_t)y * (size_t)stride_px * 2u;
            for (int x = 0; x < x_lim; x++) noi_put_u16(row + (size_t)x * 2u, v);
        }
    } else if (fmt == NOI_FMT_RGB8) {
        noi_fill_solid_color((uint8_t *)dst, stride_px, 3, x_lim, y_lim,
                             (uint8_t)(entry >> 16), (uint8_t)(entry >> 8), (uint8_t)entry, 255u);
    } else {
        noi_fill_solid_color((uint8_t *)dst, stride_px, 4, x_lim, y_lim, (uint8_t)(entry >> 16),
                             (uint8_t)(entry >> 8), (uint8_t)entry, (entry & NOI_TAG_ALPHA0) ? 0u : 255u);
    }
}

static inline size_t noi_last_stream_start(uint8_t fmt, const uint8_t *t) {
    if (fmt == NOI_FMT_GRAY8)  return 7u + (size_t)noi_get_u16(t + 1) + noi_get_u16(t + 3) + noi_get_u16(t + 5);
    if (fmt == NOI_FMT_GRAY16) return 8u + (size_t)noi_get_u16(t + 2) + noi_get_u16(t + 4) + noi_get_u16(t + 6);
    if (fmt == NOI_FMT_RGB8)   return 9u + (size_t)noi_get_u16(t + 5) + noi_get_u16(t + 7);
    if (t[0] == NOI_RGBA_OPAQUE)  return 10u + (size_t)noi_get_u16(t + 6) + noi_get_u16(t + 8);
    if (t[0] == NOI_RGBA_CONST_A) return 11u + (size_t)noi_get_u16(t + 7) + noi_get_u16(t + 9);
    if (t[0] == NOI_RGBA_SOLID_A) return 5u;
    if (t[0] == NOI_RGBA_VAR_A)   return 13u + (size_t)noi_get_u16(t + 7) + noi_get_u16(t + 9) + noi_get_u16(t + 11);
    return SIZE_MAX;
}

static inline size_t noi_tile_window_needed(uint8_t fmt, const uint8_t *tsrc, size_t avail) {
    if (fmt == NOI_FMT_GRAY8)  return 4096u + 4u * NOI_BLOCK_MAX_BYTES + 8u;
    if (fmt == NOI_FMT_GRAY16) return 6144u + 4u * NOI_BLOCK_MAX_BYTES + 8u;
    if (fmt == NOI_FMT_RGB8)   return 8192u + NOI_STREAM_MAX_BYTES + 8u;
    if (avail == 0u) return NOI_TILE_WINDOW;
    uint8_t mode = tsrc[0];
    if (mode == NOI_RGBA_SOLID_A) return 5u;
    if (mode > NOI_RGBA_SOLID_A)  return 1u;
    return NOI_TILE_WINDOW;
}

static void noi_decode_tile_data(uint8_t fmt, const uint8_t *tsrc,
                                 void *dst, uint32_t stride_px, int x_lim, int y_lim) {
    if (fmt == NOI_FMT_GRAY8) {
        uint8_t *out = (uint8_t *)dst;
        uint8_t tile[32][32]; int16_t blks[16][64];
        noi_decode_plane_4stream(tsrc + 1, blks);
        noi_med_inv_u8(tsrc[0], blks, tile);
        for (int y = 0; y < y_lim; y++) memcpy(out + (size_t)y * (size_t)stride_px, tile[y], (size_t)x_lim);
        return;
    }
    if (fmt == NOI_FMT_GRAY16) {
        uint8_t *out = (uint8_t *)dst;
        uint16_t tile[32][32]; int16_t blks[16][64];
        noi_decode_plane_4stream(tsrc + 2, blks);
        noi_med_inv_u16(noi_get_u16(tsrc), blks, tile);
        for (int y = 0; y < y_lim; y++) memcpy(out + (size_t)y * (size_t)stride_px * 2u, tile[y], (size_t)x_lim * sizeof(uint16_t));
        return;
    }
    uint8_t *out = (uint8_t *)dst;
    if (fmt == NOI_FMT_RGB8) {
        noi_decode_ycocg3(tsrc, 3, 255u, out, stride_px, x_lim, y_lim);
        return;
    }
    uint8_t flags = tsrc[0];
    if (flags == NOI_RGBA_OPAQUE)  { noi_decode_ycocg3(tsrc + 1, 4, 255u, out, stride_px, x_lim, y_lim); return; }
    if (flags == NOI_RGBA_CONST_A) { noi_decode_ycocg3(tsrc + 2, 4, tsrc[1], out, stride_px, x_lim, y_lim); return; }
    if (flags == NOI_RGBA_SOLID_A) { noi_fill_solid_color(out, stride_px, 4, x_lim, y_lim, tsrc[1], tsrc[2], tsrc[3], tsrc[4]); return; }
    if (flags != NOI_RGBA_VAR_A)   return;

    const uint8_t *tp = tsrc + 1;
    uint16_t ly = noi_get_u16(tp + 6), lco = noi_get_u16(tp + 8), lcg = noi_get_u16(tp + 10);
    const uint8_t *base = tp + 12;
    noi_br_t br[3], br_a;
    noi_br_init(&br[0], base); noi_br_init(&br[1], base + ly);
    noi_br_init(&br[2], base + ly + lco); noi_br_init(&br_a, base + ly + lco + lcg);
    uint8_t prv_y[32], prv_a[32];
    int16_t prv_co[32], prv_cg[32], sy[4][64], sco[4][64], scg[4][64], sa[4][64];
    prv_y[0] = tp[0]; prv_co[0] = (int16_t)noi_get_u16(tp + 1); prv_cg[0] = (int16_t)noi_get_u16(tp + 3); prv_a[0] = tp[5];
    for (int strip = 0; strip < 4 && strip * 8 < y_lim; strip++) {
        for (int bx = 0; bx < 4; bx++) {
            noi_decode_3blocks_lockstep(br, sy[bx], sco[bx], scg[bx]);
            noi_decode_block8x8_single(&br_a, sa[bx]);
        }
        noi_fused_strip_color(strip * 8, y_lim, x_lim, 4, 255u, 1,
                              prv_y, prv_co, prv_cg, prv_a, sy, sco, scg, sa, out, stride_px);
    }
}

typedef struct {
    size_t  base;
    size_t  padded_len;
    int     ready;
    uint8_t buf[NOI_TILE_WINDOW * 2u + 16u];
} NoiTailCache;

static NOI_NOINLINE int noi_decode_tile_tail(uint8_t fmt, const uint8_t *tsrc, size_t avail, size_t need,
                                             void *dst, uint32_t stride_px, int x_lim, int y_lim) {
    uint8_t win[NOI_TILE_WINDOW];
    if (avail > 0u) memcpy(win, tsrc, avail);
    memset(win + avail, 0, need - avail);
    if (noi_last_stream_start(fmt, win) > noi_max_tile_bytes(fmt)) return -8;
    noi_decode_tile_data(fmt, win, dst, stride_px, x_lim, y_lim);
    return 0;
}

static NOI_NOINLINE int noi_decode_tile_tail_cached(uint8_t fmt, const uint8_t *payload,
                                                    size_t off, size_t avail, size_t need,
                                                    void *dst, uint32_t stride_px,
                                                    int x_lim, int y_lim, NoiTailCache *tc) {
    if (tc) {
        if (!tc->ready) {
            tc->base = off;
            if (avail > 0u) memcpy(tc->buf, payload + off, avail);
            memset(tc->buf + avail, 0, need);
            tc->padded_len = avail + need;
            tc->ready = 1;
            if (noi_last_stream_start(fmt, tc->buf) > noi_max_tile_bytes(fmt)) return -8;
            noi_decode_tile_data(fmt, tc->buf, dst, stride_px, x_lim, y_lim);
            return 0;
        }
        if (off >= tc->base) {
            size_t rel = off - tc->base;
            if (rel + need <= tc->padded_len) {
                const uint8_t *p = tc->buf + rel;
                if (noi_last_stream_start(fmt, p) > noi_max_tile_bytes(fmt)) return -8;
                noi_decode_tile_data(fmt, p, dst, stride_px, x_lim, y_lim);
                return 0;
            }
        }
    }
    return noi_decode_tile_tail(fmt, payload + off, avail, need, dst, stride_px, x_lim, y_lim);
}

static inline int noi_decode_tile_ex(uint8_t fmt, const uint8_t *payload, const uint8_t *end, uint32_t entry,
                                     void *dst, uint32_t stride_px, int x_lim, int y_lim, NoiTailCache *tc) {
    if (entry & NOI_TAG_SOLID) {
        noi_fill_solid_tile(fmt, entry, dst, stride_px, x_lim, y_lim);
        return 0;
    }
    size_t off = (size_t)(entry & NOI_OFF_MASK);
    const uint8_t *tsrc = payload + off;
    size_t avail = (size_t)(end - tsrc);
    size_t need = noi_tile_window_needed(fmt, tsrc, avail);
    if (need == 1u) return -8;
    if (avail < need) {
        return noi_decode_tile_tail_cached(fmt, payload, off, avail, need, dst, stride_px, x_lim, y_lim, tc);
    }
    if (noi_last_stream_start(fmt, tsrc) > noi_max_tile_bytes(fmt)) return -8;
    noi_decode_tile_data(fmt, tsrc, dst, stride_px, x_lim, y_lim);
    return 0;
}

static inline int noi_decode_tile(uint8_t fmt, const uint8_t *payload, const uint8_t *end, uint32_t entry,
                                  void *dst, uint32_t stride_px, int x_lim, int y_lim) {
    return noi_decode_tile_ex(fmt, payload, end, entry, dst, stride_px, x_lim, y_lim, NULL);
}

size_t noi_max_compressed_size(uint32_t width, uint32_t height, noi_format_t format) {
    if ((int)format < (int)NOI_FMT_GRAY8 || (int)format > (int)NOI_FMT_RGBA8) return 0u;
    size_t max_tile = noi_max_tile_bytes((uint8_t)format);
    if (width == 0u || height == 0u || width > NOI_MAX_DIM || height > NOI_MAX_DIM || max_tile == 0u) return 0u;
    size_t dir_bytes;
    if (noi_dir_bytes(width, height, &dir_bytes) != 0) return 0u;
    size_t n_tiles = dir_bytes / 4u;
    if (n_tiles > (SIZE_MAX - NOI_HEADER_SIZE - NOI_TRAILER_PAD) / (4u + max_tile)) return 0u;
    return (size_t)NOI_HEADER_SIZE + n_tiles * (4u + max_tile) + (size_t)NOI_TRAILER_PAD;
}

int noi_read_header(const void *src, size_t src_len, noi_desc_t *desc) {
    if (!src || !desc || src_len < NOI_HEADER_SIZE) return -1;
    const uint8_t *p = (const uint8_t *)src;
    if (memcmp(p, "NOI1", 4) != 0) return -2;
    uint32_t w = noi_get_u32(p + 4), h = noi_get_u32(p + 8);
    uint8_t fmt = p[12];
    if (w == 0u || h == 0u || w > NOI_MAX_DIM || h > NOI_MAX_DIM || noi_bpp(fmt) == 0u) return -3;
    desc->width = w; desc->height = h; desc->format = fmt; desc->flags = p[13];
    return 0;
}

size_t noi_encode(const void *pixels, const noi_desc_t *desc, void *dst, size_t dst_cap) {
    if (!pixels || !desc || !dst) return 0u;
    uint32_t w = desc->width, h = desc->height;
    uint8_t fmt = desc->format;
    size_t max_tile = noi_max_tile_bytes(fmt);
    if (w == 0u || h == 0u || w > NOI_MAX_DIM || h > NOI_MAX_DIM || max_tile == 0u) return 0u;

    uint32_t tx = (uint32_t)(((uint64_t)w + 31u) / 32u), ty = (uint32_t)(((uint64_t)h + 31u) / 32u);
    size_t dir_bytes;
    if (noi_dir_bytes(w, h, &dir_bytes) != 0) return 0u;
    size_t hdr_total = (size_t)NOI_HEADER_SIZE + dir_bytes;
    if (dst_cap < hdr_total + NOI_TRAILER_PAD) return 0u;

    uint8_t *out = (uint8_t *)dst, *dir_ptr = out + NOI_HEADER_SIZE, *payload = out + hdr_total;
    size_t payload_cap = dst_cap - hdr_total, cur = 0u;

    for (uint32_t tj = 0; tj < ty; tj++) {
        for (uint32_t ti = 0; ti < tx; ti++) {
            if (payload_cap - cur < max_tile + NOI_TRAILER_PAD) return 0u;
            uint32_t entry = 0u;
            size_t sz = 0u;
            if (fmt == NOI_FMT_GRAY8)       sz = noi_encode_tile_gray8((const uint8_t *)pixels, w, h, ti * 32u, tj * 32u, payload + cur, &entry);
            else if (fmt == NOI_FMT_GRAY16) sz = noi_encode_tile_gray16((const uint16_t *)pixels, w, h, ti * 32u, tj * 32u, payload + cur, &entry);
            else if (fmt == NOI_FMT_RGB8)   sz = noi_encode_tile_color((const uint8_t *)pixels, w, h, ti * 32u, tj * 32u, 3, payload + cur, &entry);
            else                            sz = noi_encode_tile_color((const uint8_t *)pixels, w, h, ti * 32u, tj * 32u, 4, payload + cur, &entry);
            if (!(entry & NOI_TAG_SOLID)) {
                if (cur > (size_t)NOI_OFF_MASK) return 0u;
                entry = (uint32_t)cur;
                cur += sz;
            }
            noi_put_u32(dir_ptr + ((size_t)tj * (size_t)tx + (size_t)ti) * 4u, entry);
        }
    }

    memset(payload + cur, 0, NOI_TRAILER_PAD);
    memcpy(out, "NOI1", 4);
    noi_put_u32(out + 4, w); noi_put_u32(out + 8, h);
    out[12] = fmt; out[13] = 0u; out[14] = 0u; out[15] = 0u;
    return hdr_total + cur + NOI_TRAILER_PAD;
}

int noi_decode(const void *src, size_t src_len, void *dst, size_t dst_cap, noi_desc_t *out_desc) {
    noi_desc_t desc;
    int rc = noi_read_header(src, src_len, &desc);
    if (rc < 0) return rc;
    if (!dst) return -4;
    uint32_t bpp = noi_bpp(desc.format);
    size_t raw_bytes;
    if (noi_raw_bytes(desc.width, desc.height, bpp, &raw_bytes) != 0 || dst_cap < raw_bytes) return -5;

    uint32_t tx = (uint32_t)(((uint64_t)desc.width + 31u) / 32u), ty = (uint32_t)(((uint64_t)desc.height + 31u) / 32u);
    size_t dir_bytes;
    if (noi_dir_bytes(desc.width, desc.height, &dir_bytes) != 0) return -6;
    if ((size_t)NOI_HEADER_SIZE + dir_bytes + NOI_TRAILER_PAD > src_len) return -6;

    const uint8_t *dir_ptr = (const uint8_t *)src + NOI_HEADER_SIZE, *payload = dir_ptr + dir_bytes;
    size_t payload_len = src_len - NOI_HEADER_SIZE - dir_bytes - NOI_TRAILER_PAD;
    for (size_t k = 0; k < dir_bytes / 4u; k++) {
        if (!noi_entry_ok(noi_get_u32(dir_ptr + k * 4u), payload_len)) return -8;
    }
    const uint8_t *end = (const uint8_t *)src + src_len;
    uint8_t *out = (uint8_t *)dst;
    NoiTailCache tc;
    tc.ready = 0;
    for (uint32_t tj = 0; tj < ty; tj++) {
        uint64_t y0 = (uint64_t)tj * 32u;
        int y_lim = (y0 + 32u <= desc.height) ? 32 : (int)(desc.height - y0);
        for (uint32_t ti = 0; ti < tx; ti++) {
            uint64_t x0 = (uint64_t)ti * 32u;
            int x_lim = (x0 + 32u <= desc.width) ? 32 : (int)(desc.width - x0);
            uint32_t entry = noi_get_u32(dir_ptr + ((size_t)tj * (size_t)tx + (size_t)ti) * 4u);
            if (noi_decode_tile_ex(desc.format, payload, end, entry,
                                   out + ((size_t)y0 * (size_t)desc.width + (size_t)x0) * (size_t)bpp,
                                   desc.width, x_lim, y_lim, &tc) != 0) return -8;
        }
    }
    if (out_desc) *out_desc = desc;
    return 0;
}

int noi_decode_crop(const void *src, size_t src_len,
                    uint32_t cx, uint32_t cy, uint32_t cw, uint32_t ch,
                    void *dst, size_t dst_cap) {
    noi_desc_t desc;
    int rc = noi_read_header(src, src_len, &desc);
    if (rc < 0) return rc;
    if (!dst || cw == 0u || ch == 0u) return -4;
    if (cx >= desc.width || cy >= desc.height || cw > desc.width - cx || ch > desc.height - cy) return -5;
    uint32_t bpp = noi_bpp(desc.format);
    size_t crop_bytes;
    if (noi_raw_bytes(cw, ch, bpp, &crop_bytes) != 0 || dst_cap < crop_bytes) return -6;

    uint32_t tx = (uint32_t)(((uint64_t)desc.width + 31u) / 32u);
    size_t dir_bytes;
    if (noi_dir_bytes(desc.width, desc.height, &dir_bytes) != 0) return -7;
    if ((size_t)NOI_HEADER_SIZE + dir_bytes + NOI_TRAILER_PAD > src_len) return -7;

    const uint8_t *dir_ptr = (const uint8_t *)src + NOI_HEADER_SIZE, *payload = dir_ptr + dir_bytes;
    size_t payload_len = src_len - NOI_HEADER_SIZE - dir_bytes - NOI_TRAILER_PAD;
    const uint8_t *end = (const uint8_t *)src + src_len;
    uint32_t ti0 = cx >> 5, ti1 = (cx + cw - 1u) >> 5;
    uint32_t tj0 = cy >> 5, tj1 = (cy + ch - 1u) >> 5;
    for (uint32_t tj = tj0; tj <= tj1; tj++) {
        for (uint32_t ti = ti0; ti <= ti1; ti++) {
            if (!noi_entry_ok(noi_get_u32(dir_ptr + ((size_t)tj * (size_t)tx + (size_t)ti) * 4u), payload_len)) return -8;
        }
    }
    if ((cx & 31u) == 0u && (cy & 31u) == 0u && cw == 32u && ch == 32u) {
        uint32_t entry = noi_get_u32(dir_ptr + ((size_t)(cy >> 5) * (size_t)tx + (size_t)(cx >> 5)) * 4u);
        return noi_decode_tile(desc.format, payload, end, entry, dst, 32u, 32, 32);
    }

    NoiTailCache tc;
    tc.ready = 0;
    for (uint32_t tj = tj0; tj <= tj1; tj++) {
        uint64_t ty0 = (uint64_t)tj * 32u;
        uint64_t iy0 = (cy > ty0) ? cy : ty0;
        uint64_t iy1 = ((uint64_t)cy + ch < ty0 + 32u) ? ((uint64_t)cy + ch) : (ty0 + 32u);
        int y_lim = (int)(iy1 - ty0);
        for (uint32_t ti = ti0; ti <= ti1; ti++) {
            uint64_t tx0 = (uint64_t)ti * 32u;
            uint64_t ix0 = (cx > tx0) ? cx : tx0;
            uint64_t ix1 = ((uint64_t)cx + cw < tx0 + 32u) ? ((uint64_t)cx + cw) : (tx0 + 32u);
            int x_lim = (tx0 + 32u <= desc.width) ? 32 : (int)(desc.width - tx0);
            uint32_t entry = noi_get_u32(dir_ptr + ((size_t)tj * (size_t)tx + (size_t)ti) * 4u);
            uint8_t tmp[32 * 32 * 4];
            if (noi_decode_tile_ex(desc.format, payload, end, entry, tmp, 32u, x_lim, y_lim, &tc) != 0) return -8;
            size_t row_bytes = (size_t)(ix1 - ix0) * (size_t)bpp;
            for (uint64_t y = iy0; y < iy1; y++) {
                memcpy((uint8_t *)dst + ((size_t)(y - cy) * (size_t)cw + (size_t)(ix0 - cx)) * (size_t)bpp,
                       tmp + ((size_t)(y - ty0) * 32u + (size_t)(ix0 - tx0)) * (size_t)bpp,
                       row_bytes);
            }
        }
    }
    return 0;
}

#endif
#endif
