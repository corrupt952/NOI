// SPDX-License-Identifier: Apache-2.0 OR MIT

#define NOI_IMPLEMENTATION
#include "noi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ms(void) {
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static uint64_t g_rng = 0x9E3779B97F4A7C15ULL;
static uint32_t rng_u32(void) {
    uint64_t z = (g_rng += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return (uint32_t)(z ^ (z >> 31));
}

static const char *fmt_name(noi_format_t f) {
    switch (f) {
        case NOI_FMT_GRAY8:  return "Gray8";
        case NOI_FMT_GRAY16: return "Gray16";
        case NOI_FMT_RGB8:   return "RGB8";
        case NOI_FMT_RGBA8:  return "RGBA8";
        default:             return "Unknown";
    }
}

static void fill_pattern(void *buf, uint32_t w, uint32_t h, noi_format_t fmt, int pat) {
    uint32_t bpp = noi_bpp((uint8_t)fmt);
    uint8_t *p8 = (uint8_t *)buf;
    uint16_t *p16 = (uint16_t *)buf;
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            size_t idx = (size_t)y * (size_t)w + (size_t)x;
            if (fmt == NOI_FMT_GRAY8) {
                uint8_t v = 0;
                if (pat == 0) v = 137u;
                else if (pat == 1) v = (uint8_t)((x * 3u + y * 5u + ((x ^ y) & 15u)) & 0xFFu);
                else v = (uint8_t)(rng_u32() & 0xFFu);
                p8[idx] = v;
            } else if (fmt == NOI_FMT_GRAY16) {
                uint16_t v = 0;
                if (pat == 0) v = 42069u;
                else if (pat == 1) v = (uint16_t)((x * 131u + y * 257u + ((x * y) & 255u)) & 0xFFFFu);
                else v = (uint16_t)(rng_u32() & 0xFFFFu);
                p16[idx] = v;
            } else {
                uint8_t r = 0, g = 0, b = 0, a = 255u;
                if (pat == 0) { r = 42u; g = 180u; b = 211u; a = 255u; }
                else if (pat == 1) {
                    r = (uint8_t)((x * 3u + y * 2u) & 0xFFu);
                    g = (uint8_t)((x * 2u + y * 5u + 17u) & 0xFFu);
                    b = (uint8_t)((x + y * 3u + ((x ^ y) & 31u)) & 0xFFu);
                    a = 255u;
                } else if (pat == 2) {
                    uint32_t rnd = rng_u32();
                    r = (uint8_t)(rnd & 0xFFu);
                    g = (uint8_t)((rnd >> 8) & 0xFFu);
                    b = (uint8_t)((rnd >> 16) & 0xFFu);
                    a = (uint8_t)((rnd >> 24) & 0xFFu);
                } else if (pat == 3) {
                    r = 11u; g = 22u; b = 33u; a = 0u;
                } else if (pat == 4) {
                    r = 99u; g = 88u; b = 77u; a = 128u;
                } else {
                    r = (uint8_t)((x * 5u + y) & 0xFFu);
                    g = (uint8_t)((x + y * 7u) & 0xFFu);
                    b = (uint8_t)((x * 3u + y * 3u) & 0xFFu);
                    a = 173u;
                }
                p8[idx * bpp + 0] = r;
                p8[idx * bpp + 1] = g;
                p8[idx * bpp + 2] = b;
                if (fmt == NOI_FMT_RGBA8) p8[idx * bpp + 3] = a;
            }
        }
    }
}

static int verify_image(const void *src, uint32_t w, uint32_t h, noi_format_t fmt,
                        int n_crops, const char *label, size_t *out_comp_sz) {
    uint32_t bpp = noi_bpp((uint8_t)fmt);
    size_t raw_sz = (size_t)w * (size_t)h * (size_t)bpp;
    size_t max_sz = noi_max_compressed_size(w, h, fmt);
    uint8_t *comp = (uint8_t *)malloc(max_sz);
    uint8_t *dec  = (uint8_t *)malloc(raw_sz);
    if (!comp || !dec) { fprintf(stderr, "OOM in %s\n", label); free(comp); free(dec); return 1; }

    noi_desc_t desc = { w, h, (uint8_t)fmt, 0 };
    size_t comp_sz = noi_encode(src, &desc, comp, max_sz);
    if (comp_sz == 0 || comp_sz > max_sz) {
        fprintf(stderr, "FAIL encode [%s] %ux%u %s (comp_sz=%zu max=%zu)\n",
                label, w, h, fmt_name(fmt), comp_sz, max_sz);
        free(comp); free(dec); return 1;
    }
    uint8_t *exact = (uint8_t *)malloc(comp_sz);
    if (!exact) { free(comp); free(dec); return 1; }
    memcpy(exact, comp, comp_sz);
    free(comp);
    comp = exact;

    noi_desc_t out_desc;
    memset(dec, 0xAA, raw_sz);
    int rc = noi_decode(comp, comp_sz, dec, raw_sz, &out_desc);
    if (rc != 0 || out_desc.width != w || out_desc.height != h || out_desc.format != (uint8_t)fmt) {
        fprintf(stderr, "FAIL decode rc=%d [%s] %ux%u %s\n", rc, label, w, h, fmt_name(fmt));
        free(comp); free(dec); return 1;
    }
    if (memcmp(src, dec, raw_sz) != 0) {
        fprintf(stderr, "FAIL memcmp full-frame [%s] %ux%u %s\n", label, w, h, fmt_name(fmt));
        free(comp); free(dec); return 1;
    }

    uint8_t *crop_buf = (uint8_t *)malloc(raw_sz);
    uint8_t *ref_buf  = (uint8_t *)malloc(raw_sz);
    const uint8_t *s8 = (const uint8_t *)src;
    for (int k = 0; k < n_crops; k++) {
        uint32_t cx, cy, cw, ch;
        if (k == 0 && w >= 32u && h >= 32u) {
            cx = 0; cy = 0; cw = 32u; ch = 32u;
        } else if (k == 1) {
            cx = w - 1u; cy = h - 1u; cw = 1u; ch = 1u;
        } else {
            cx = rng_u32() % w;
            cy = rng_u32() % h;
            uint32_t max_w = w - cx, max_h = h - cy;
            cw = 1u + (rng_u32() % (max_w < 67u ? max_w : 67u));
            ch = 1u + (rng_u32() % (max_h < 67u ? max_h : 67u));
        }
        size_t csz = (size_t)cw * (size_t)ch * (size_t)bpp;
        memset(crop_buf, 0x55, csz);
        rc = noi_decode_crop(comp, comp_sz, cx, cy, cw, ch, crop_buf, csz);
        if (rc != 0) {
            fprintf(stderr, "FAIL crop rc=%d [%s] (%u,%u %ux%u)\n", rc, label, cx, cy, cw, ch);
            free(crop_buf); free(ref_buf); free(comp); free(dec); return 1;
        }
        for (uint32_t y = 0; y < ch; y++) {
            memcpy(ref_buf + (size_t)y * (size_t)cw * (size_t)bpp,
                   s8 + ((size_t)(cy + y) * (size_t)w + (size_t)cx) * (size_t)bpp,
                   (size_t)cw * (size_t)bpp);
        }
        if (memcmp(crop_buf, ref_buf, csz) != 0) {
            fprintf(stderr, "FAIL memcmp crop [%s] %ux%u %s rect=(%u,%u %ux%u)\n",
                    label, w, h, fmt_name(fmt), cx, cy, cw, ch);
            free(crop_buf); free(ref_buf); free(comp); free(dec); return 1;
        }
    }

    if (out_comp_sz) *out_comp_sz = comp_sz;
    free(crop_buf); free(ref_buf); free(comp); free(dec);
    return 0;
}

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __func__, __LINE__, #expr); \
        exit(1); \
    } \
} while (0)

static uint32_t rotr32(uint32_t v, unsigned bits) {
    return (v >> bits) | (v << (32u - bits));
}

static void sha256_block(uint32_t state[8], const uint8_t block[64]) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
        const uint8_t *p = block + 4 * i;
        w[i] = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
    }
    for (int i = 16; i < 64; i++) {
        uint32_t x = w[i - 15], y = w[i - 2];
        uint32_t s0 = rotr32(x, 7) ^ rotr32(x, 18) ^ (x >> 3);
        uint32_t s1 = rotr32(y, 17) ^ rotr32(y, 19) ^ (y >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t sum1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t sum0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t t1 = h + sum1 + ((e & f) ^ (~e & g)) + k[i] + w[i];
        uint32_t t2 = sum0 + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}

static void sha256_hex(const uint8_t *data, size_t len, char hex[65]) {
    uint32_t state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    uint64_t bits = (uint64_t)len * 8;
    while (len >= 64) {
        sha256_block(state, data);
        data += 64;
        len -= 64;
    }
    uint8_t tail[128] = {0};
    size_t padded = len < 56 ? 64 : 128;
    memcpy(tail, data, len);
    tail[len] = 0x80;
    for (int i = 0; i < 8; i++) tail[padded - 1 - i] = (uint8_t)(bits >> (8 * i));
    sha256_block(state, tail);
    if (padded == 128) sha256_block(state, tail + 64);
    for (int i = 0; i < 8; i++) snprintf(hex + 8 * i, 9, "%08x", (unsigned)state[i]);
}

static size_t max_size(noi_desc_t desc) {
    return noi_max_compressed_size(desc.width, desc.height, (noi_format_t)desc.format);
}

static uint8_t *encode_checked(const void *pixels, noi_desc_t desc, size_t cap, uint8_t fill, size_t expected) {
    uint8_t guard[16];
    memset(guard, 0xD3, sizeof(guard));
    CHECK(cap <= SIZE_MAX - sizeof(guard));
    uint8_t *out = (uint8_t *)malloc(cap + sizeof(guard));
    CHECK(out != NULL);
    memset(out, fill, cap);
    memcpy(out + cap, guard, sizeof(guard));
    size_t len = noi_encode(pixels, &desc, out, cap);
    CHECK(memcmp(out + cap, guard, sizeof(guard)) == 0);
    if (len != expected || len > cap || len > max_size(desc)) {
        fprintf(stderr, "FAIL %ux%u %s cap=%zu: expected %zu bytes, got %zu\n",
                desc.width, desc.height, fmt_name((noi_format_t)desc.format), cap, expected, len);
        exit(1);
    }
    return out;
}

static void check_decode(const uint8_t *encoded, size_t len, const void *pixels, size_t size) {
    uint8_t *out = (uint8_t *)malloc(size);
    CHECK(out != NULL);
    memset(out, 0xA5, size);
    CHECK(noi_decode(encoded, len, out, size, NULL) == 0);
    CHECK(memcmp(out, pixels, size) == 0);
    free(out);
}

static void check_crop(const uint8_t *encoded, size_t len, const void *pixels, noi_desc_t desc,
                       uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    size_t stride = (size_t)desc.width * desc.format, row = (size_t)w * desc.format;
    const uint8_t *src = (const uint8_t *)pixels + y * stride + x * desc.format;
    uint8_t *out = (uint8_t *)malloc(row * h);
    CHECK(out != NULL);
    memset(out, 0xA5, row * h);
    CHECK(noi_decode_crop(encoded, len, x, y, w, h, out, row * h) == 0);
    for (uint32_t i = 0; i < h; i++) CHECK(memcmp(out + i * row, src + i * stride, row) == 0);
    free(out);
}

static uint8_t *check_golden(const void *pixels, noi_desc_t desc, size_t len, const char *expected) {
    size_t cap = max_size(desc);
    uint8_t *a = encode_checked(pixels, desc, cap, 0x00, len);
    uint8_t *b = encode_checked(pixels, desc, cap, 0xA5, len);
    CHECK(memcmp(a, b, len) == 0);
    free(b);
    char hex[65];
    sha256_hex(a, len, hex);
    if (strcmp(hex, expected) != 0) {
        fprintf(stderr, "FAIL %ux%u SHA-256: expected %s, got %s\n", desc.width, desc.height, expected, hex);
        exit(1);
    }
    check_decode(a, len, pixels, (size_t)desc.width * desc.height * desc.format);
    return a;
}

static void check_tile_reservation(const void *pixels, noi_desc_t desc, const uint8_t *reference,
                                   size_t len, size_t minimum) {
    if (minimum < max_size(desc)) {
        size_t enough[] = {max_size(desc) - 1, minimum};
        for (size_t i = 0; i < sizeof(enough) / sizeof(enough[0]); i++) {
            uint8_t *out = encode_checked(pixels, desc, enough[i], 0xA5, len);
            CHECK(memcmp(out, reference, len) == 0);
            free(out);
        }
    }
    size_t short_caps[] = {minimum - 1, len, len - 1, 0};
    for (size_t i = 0; i < sizeof(short_caps) / sizeof(short_caps[0]); i++) {
        free(encode_checked(pixels, desc, short_caps[i], 0xA5, 0));
    }
}

static void test_encode_capacity(void) {
    static const size_t maxima[] = {0, 4132, 6180, 8228, 10276};
    uint16_t black[2] = {0};
    for (uint8_t fmt = NOI_FMT_GRAY8; fmt <= NOI_FMT_RGBA8; fmt++) {
        noi_desc_t desc = {1, 1, fmt, 0};
        size_t cap = maxima[fmt];
        CHECK(max_size(desc) == cap);
        uint8_t *encoded = encode_checked(black, desc, cap, 0xA5, 36);
        check_tile_reservation(black, desc, encoded, 36, cap);
        free(encoded);
    }

    noi_desc_t desc = {33, 1, NOI_FMT_GRAY8, 0};
    uint8_t ramp[33];
    for (uint8_t x = 0; x < 33; x++) ramp[x] = x;
    CHECK(max_size(desc) == 8232);
    uint8_t *encoded = encode_checked(ramp, desc, 8232, 0, 88);
    check_tile_reservation(ramp, desc, encoded, 88, 4184);
    free(encoded);
}

static void test_gray8_escape(void) {
    noi_desc_t desc = {32, 32, NOI_FMT_GRAY8, 0};
    uint8_t pixels[32][32];
    memset(pixels, 100, sizeof(pixels));
    for (int y = 1; y < 32; y += 8) {
        for (int x = 1; x <= 5; x += 2) pixels[y][x] = 101;
    }
    pixels[1][1] = 108;
    uint8_t *encoded = check_golden(pixels, desc, 93,
        "07efcd8b638719a921dfe201c6f9f95af3c190cbb7022aeba8aa61c08f8a1474");
    check_crop(encoded, 93, pixels, desc, 0, 0, 32, 31);
    free(encoded);
}

static void test_gray8_fallback(void) {
    noi_desc_t desc = {32, 32, NOI_FMT_GRAY8, 0};
    uint8_t pixels[32][32];
    memset(pixels, 100, sizeof(pixels));
    pixels[1][1] = pixels[1][3] = pixels[1][5] = 101;
    uint8_t *encoded = encode_checked(pixels, desc, max_size(desc), 0xA5, 58);
    check_decode(encoded, 58, pixels, sizeof(pixels));
    check_crop(encoded, 58, pixels, desc, 0, 0, 32, 31);
    free(encoded);
}

static void test_rgb8_golden(void) {
    noi_desc_t desc = {73, 51, NOI_FMT_RGB8, 0};
    uint8_t pixels[51][73][3];
    for (int y = 0; y < 51; y++) {
        for (int x = 0; x < 73; x++) {
            pixels[y][x][0] = (uint8_t)(x * 7 + y * 3);
            pixels[y][x][1] = (uint8_t)((x * 5) ^ (y * 11));
            pixels[y][x][2] = (uint8_t)(x + y * 13);
        }
    }
    free(check_golden(pixels, desc, 7295,
        "887c822f82c0b97eb245b06b3555835320b1ceb78ec3efadfba89bba0fe2cb06"));
}

static void test_gray16_checkerboard(void) {
    noi_desc_t desc = {33, 33, NOI_FMT_GRAY16, 0};
    uint16_t pixels[33][33];
    for (int y = 0; y < 33; y++) {
        for (int x = 0; x < 33; x++) pixels[y][x] = ((x + y) & 1) ? 65535 : 0;
    }
    uint8_t *encoded = check_golden(pixels, desc, 476,
        "0347d16d3363cc7ba43a1935b2bfa6c47e3ad479b90c0325f23d8c358db5d743");
    const uint16_t expected[] = {0, 65535, 65535, 0};
    uint16_t crop[4] = {1, 1, 1, 1};
    CHECK(noi_decode_crop(encoded, 476, 31, 31, 2, 2, crop, sizeof(crop)) == 0);
    CHECK(memcmp(crop, expected, sizeof(crop)) == 0);
    free(encoded);
}

static void test_gray16_solids(void) {
    noi_desc_t desc = {1, 1, NOI_FMT_GRAY16, 0};
    const uint16_t values[] = {0, 65535};
    const uint32_t entries[] = {0x80000000u, 0x8000FFFFu};
    for (int i = 0; i < 2; i++) {
        uint8_t *encoded = encode_checked(&values[i], desc, max_size(desc), 0xA5, 36);
        CHECK(noi_get_u32(encoded + 16) == entries[i]);
        check_decode(encoded, 36, &values[i], sizeof(values[i]));
        free(encoded);
    }
}

static void test_rgba8_mixed(void) {
    noi_desc_t desc = {161, 97, NOI_FMT_RGBA8, 0};
    uint8_t pixels[97][161][4];
    for (int y = 0; y < 97; y++) {
        for (int x = 0; x < 161; x++) {
            uint8_t *p = pixels[y][x];
            p[0] = 11; p[1] = 22; p[2] = 33; p[3] = 255;
            switch (x / 32) {
                case 1: p[3] = 0; break;
                case 2: p[3] = 128; break;
                case 3: p[0] = (uint8_t)x; break;
                case 4: p[0] = (uint8_t)x; p[3] = 0; break;
                case 5: p[3] = (uint8_t)(255 * (y & 1)); break;
            }
        }
    }
    CHECK(max_size(desc) == 245888);
    uint8_t *encoded = check_golden(pixels, desc, 982,
        "a75ff576aa15143d26352f85f8649d90be8e82912b6aab72b728658c5568e015");
    const uint8_t *dir = encoded + 16;
    CHECK(noi_get_u32(dir) == 0x800B1621u);
    CHECK(noi_get_u32(dir + 4) == 0xC00B1621u);
    const uint8_t modes[] = {0x03, 0x00, 0x02, 0x01};
    const size_t payload = 16 + 24 * 4;
    for (size_t i = 0; i < sizeof(modes); i++) {
        uint32_t entry = noi_get_u32(dir + 4 * (i + 2));
        CHECK(entry < 982 - payload - 16);
        CHECK(encoded[payload + entry] == modes[i]);
    }
    check_tile_reservation(pixels, desc, encoded, 982, 982 + 10240);
    check_crop(encoded, 982, pixels, desc, 31, 31, 130, 66);
    check_crop(encoded, 982, pixels, desc, 32, 32, 32, 32);
    free(encoded);
}

static void test_max_compressed_size(void) {
    CHECK(noi_max_compressed_size(1, 0, NOI_FMT_GRAY8) == 0);
    CHECK(noi_max_compressed_size(1, 1, (noi_format_t)0) == 0);
    CHECK(noi_max_compressed_size(1, 1, (noi_format_t)5) == 0);
    CHECK(noi_max_compressed_size(1, 1, (noi_format_t)257) == 0);
    CHECK(noi_max_compressed_size(32, 32, NOI_FMT_GRAY8) == 4132);
    CHECK(noi_max_compressed_size(33, 33, NOI_FMT_GRAY8) == 16432);
#if SIZE_MAX == UINT32_MAX
    CHECK(noi_max_compressed_size(UINT32_MAX, 1, NOI_FMT_RGBA8) == 0);
    CHECK(noi_max_compressed_size(32768, 32768, NOI_FMT_RGBA8) == 0);
#endif
}

static void check_header_error(const uint8_t *src, size_t len, int expected) {
    noi_desc_t desc;
    uint8_t dst[12];
    CHECK(noi_read_header(src, len, &desc) == expected);
    CHECK(noi_decode(src, len, dst, sizeof(dst), NULL) == expected);
    CHECK(noi_decode_crop(src, len, 1, 0, 1, 2, dst, 6) == expected);
}

static void check_black_descriptor(noi_desc_t desc) {
    CHECK(desc.width == 2 && desc.height == 2 && desc.format == NOI_FMT_RGB8 && desc.flags == 0);
}

static void test_api_results(void) {
    const uint8_t black[12] = {0};
    const noi_desc_t desc = {2, 2, NOI_FMT_RGB8, 0};
    uint8_t encoded[8228];
    CHECK(noi_encode(NULL, &desc, encoded, sizeof(encoded)) == 0);
    CHECK(noi_encode(black, NULL, encoded, sizeof(encoded)) == 0);
    CHECK(noi_encode(black, &desc, NULL, sizeof(encoded)) == 0);
    const noi_desc_t invalid[] = {
        {0, 2, NOI_FMT_RGB8, 0}, {2, 0, NOI_FMT_RGB8, 0}, {2, 2, 0, 0}, {2, 2, 5, 0}
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        CHECK(noi_encode(black, &invalid[i], encoded, sizeof(encoded)) == 0);
    }
    memset(encoded, 0xA5, sizeof(encoded));
    size_t len = noi_encode(black, &desc, encoded, sizeof(encoded));
    CHECK(len == 36);
    const uint8_t zero[16] = {0};
    CHECK(memcmp(encoded + 13, zero, 3) == 0);
    CHECK(memcmp(encoded + len - 16, zero, 16) == 0);

    noi_desc_t out;
    memset(&out, 0xA5, sizeof(out));
    CHECK(noi_read_header(encoded, 16, &out) == 0);
    check_black_descriptor(out);
    CHECK(noi_read_header(encoded, len, NULL) == -1);
    check_header_error(NULL, len, -1);
    check_header_error(encoded, 15, -1);
    static const struct { size_t offset; uint8_t value; int code; } errors[] = {
        {0, 'X', -2}, {4, 0, -3}, {8, 0, -3}, {12, 0, -3}, {12, 5, -3}
    };
    for (size_t i = 0; i < sizeof(errors) / sizeof(errors[0]); i++) {
        uint8_t src[36];
        memcpy(src, encoded, len);
        src[errors[i].offset] = errors[i].value;
        check_header_error(src, len, errors[i].code);
    }

    uint8_t dst[12];
    memset(dst, 0xA5, sizeof(dst));
    memset(&out, 0xA5, sizeof(out));
    CHECK(noi_decode(encoded, len, dst, sizeof(dst), &out) == 0);
    check_black_descriptor(out);
    CHECK(memcmp(dst, black, sizeof(dst)) == 0);
    check_decode(encoded, len, black, sizeof(dst));
    CHECK(noi_decode(encoded, len, NULL, sizeof(dst), NULL) == -4);
    CHECK(noi_decode(encoded, len, dst, 11, NULL) == -5);
    CHECK(noi_decode(encoded, 16, dst, sizeof(dst), NULL) == -6);

    uint8_t crop[6];
    memset(crop, 0xA5, sizeof(crop));
    CHECK(noi_decode_crop(encoded, len, 1, 0, 1, 2, crop, 6) == 0);
    CHECK(memcmp(crop, black, sizeof(crop)) == 0);
    CHECK(noi_decode_crop(encoded, len, 1, 0, 1, 2, NULL, 6) == -4);
    CHECK(noi_decode_crop(encoded, len, 1, 0, 0, 2, crop, 6) == -4);
    CHECK(noi_decode_crop(encoded, len, 1, 0, 1, 0, crop, 6) == -4);
    CHECK(noi_decode_crop(encoded, len, 2, 0, 1, 2, crop, 6) == -5);
    CHECK(noi_decode_crop(encoded, len, 1, 2, 1, 2, crop, 6) == -5);
    CHECK(noi_decode_crop(encoded, len, 1, 0, 2, 1, crop, 6) == -5);
    CHECK(noi_decode_crop(encoded, len, 0, 1, 1, 2, crop, 6) == -5);
    CHECK(noi_decode_crop(encoded, len, 1, 0, 1, 2, crop, 5) == -6);
    CHECK(noi_decode_crop(encoded, 16, 1, 0, 1, 2, crop, 6) == -7);
}

static int run_error_tests(void) {
    uint8_t dummy[64] = {0};
    noi_desc_t d = {0};
    if (noi_read_header(dummy, 4, &d) >= 0) return 1;
    if (noi_read_header(dummy, 64, &d) >= 0) return 1;
    if (noi_max_compressed_size(0, 10, NOI_FMT_RGB8) != 0) return 1;
    if (noi_max_compressed_size(10, 10, (noi_format_t)99) != 0) return 1;

    uint8_t px[4 * 3] = {1,2,3, 4,5,6, 7,8,9, 10,11,12};
    noi_desc_t ok = {2, 2, NOI_FMT_RGB8, 0};
    uint8_t comp[16384];
    size_t csz = noi_encode(px, &ok, comp, sizeof(comp));
    if (csz == 0) return 1;
    if (noi_decode(comp, csz, dummy, 4, NULL) >= 0) return 1;
    if (noi_decode_crop(comp, csz, 1, 1, 2, 1, dummy, sizeof(dummy)) >= 0) return 1;
    if (noi_decode_crop(comp, csz, 0, 0, 0, 1, dummy, sizeof(dummy)) >= 0) return 1;

    if (noi_max_compressed_size(0xFFFFFFFFu, 0xFFFFFFFFu, NOI_FMT_RGBA8) != 0) return 1;
    noi_desc_t huge = {0xFFFFFFFFu, 0xFFFFFFFFu, NOI_FMT_RGBA8, 0};
    if (noi_encode(px, &huge, comp, sizeof(comp)) != 0) return 1;

    uint8_t noisy[64 * 64 * 3];
    for (size_t k = 0; k < sizeof(noisy); k++) noisy[k] = (uint8_t)rng_u32();
    noi_desc_t nd = {64, 64, NOI_FMT_RGB8, 0};
    size_t ncap = noi_max_compressed_size(64, 64, NOI_FMT_RGB8);
    uint8_t *nc = (uint8_t *)malloc(ncap);
    if (!nc) return 1;
    size_t nsz = noi_encode(noisy, &nd, nc, ncap);
    uint8_t out[64 * 64 * 3];
    uint8_t *dir = nc + 16;
    uint32_t saved = 0, bad = 0x7FFFFFF0u;
    int fail = (nsz == 0);
    if (!fail) {
        memcpy(&saved, dir + 4, 4);
        memcpy(dir + 4, &bad, 4);
        fail |= noi_decode(nc, nsz, out, sizeof(out), NULL) != -8;
        fail |= noi_decode_crop(nc, nsz, 32, 0, 32, 32, out, sizeof(out)) != -8;
        fail |= noi_decode_crop(nc, nsz, 40, 3, 5, 5, out, sizeof(out)) != -8;
        fail |= noi_decode_crop(nc, nsz, 0, 0, 32, 32, out, sizeof(out)) != 0;
        memcpy(dir + 4, &saved, 4);
        fail |= noi_decode(nc, nsz, out, sizeof(out), NULL) != 0 || memcmp(out, noisy, sizeof(out)) != 0;
    }
    free(nc);
    return fail;
}

static void decode_damaged(const uint8_t *src, size_t len) {
    uint16_t out[64 * 32 * 2];
    noi_decode(src, len, out, sizeof(out), NULL);
    noi_decode_crop(src, len, 32, 0, 32, 32, out, sizeof(out));
    noi_decode_crop(src, len, 31, 3, 12, 7, out, sizeof(out));
}

static int test_last_tile(noi_format_t fmt, int pattern) {
    noi_desc_t desc = {64, 32, (uint8_t)fmt, 0};
    uint16_t pixels[64 * 32 * 2];
    fill_pattern(pixels, desc.width, desc.height, fmt, pattern);
    size_t cap = noi_max_compressed_size(desc.width, desc.height, fmt);
    uint8_t *encoded = (uint8_t *)malloc(cap);
    if (!encoded) return 1;
    size_t len = noi_encode(pixels, &desc, encoded, cap);
    if (!len) { free(encoded); return 1; }
    uint8_t *exact = (uint8_t *)malloc(len);
    if (!exact) { free(encoded); return 1; }
    memcpy(exact, encoded, len);
    free(encoded);

    uint32_t entry = noi_get_u32(exact + NOI_HEADER_SIZE + 4u);
    size_t start = NOI_HEADER_SIZE + 8u + entry;
    size_t end = len - NOI_TRAILER_PAD;
    if ((entry & NOI_TAG_SOLID) || start + 4u > end) { free(exact); return 1; }
    size_t size = end - start;
    size_t cuts[] = {start + (size > NOI_TRAILER_PAD + 1u ? NOI_TRAILER_PAD + 1u : 1u),
                     start + size / 2u, end - 1u};
    for (size_t i = 0; i < sizeof(cuts) / sizeof(cuts[0]); i++) {
        uint8_t *shortened = (uint8_t *)malloc(cuts[i]);
        if (!shortened) { free(exact); return 1; }
        memcpy(shortened, exact, cuts[i]);
        decode_damaged(shortened, cuts[i]);
        free(shortened);
    }
    memset(exact + start, 0, size);
    decode_damaged(exact, len);
    memset(exact + start, 0xFF, size);
    decode_damaged(exact, len);
    for (size_t i = start; i < end; i++) exact[i] = (uint8_t)rng_u32();
    decode_damaged(exact, len);
    free(exact);
    return 0;
}

static void test_dim_limits(void) {
    static const uint32_t bad_dims[] = {
        65536u, 65537u, 100000u, 0x7FFFFFFFu, 0x80000000u,
        0xFFFFFFE1u, 0xFFFFFFF0u, 0xFFFFFFFEu, 0xFFFFFFFFu
    };
    uint8_t px[16] = {0};
    uint8_t dst[64] = {0};
    uint8_t hdr[64];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr, "NOI1", 4);
    hdr[12] = NOI_FMT_RGB8;

    for (size_t i = 0; i < sizeof(bad_dims) / sizeof(bad_dims[0]); i++) {
        uint32_t d = bad_dims[i];
        CHECK(noi_max_compressed_size(d, 1u, NOI_FMT_GRAY8) == 0u);
        CHECK(noi_max_compressed_size(1u, d, NOI_FMT_GRAY16) == 0u);
        CHECK(noi_max_compressed_size(d, d, NOI_FMT_RGB8) == 0u);
        CHECK(noi_max_compressed_size(d, d, NOI_FMT_RGBA8) == 0u);

        noi_desc_t dw = {d, 1u, NOI_FMT_RGB8, 0};
        noi_desc_t dh = {1u, d, NOI_FMT_RGB8, 0};
        CHECK(noi_encode(px, &dw, dst, sizeof(dst)) == 0u);
        CHECK(noi_encode(px, &dh, dst, sizeof(dst)) == 0u);

        noi_put_u32(hdr + 4, d);
        noi_put_u32(hdr + 8, 1u);
        check_header_error(hdr, sizeof(hdr), -3);

        noi_put_u32(hdr + 4, 1u);
        noi_put_u32(hdr + 8, d);
        check_header_error(hdr, sizeof(hdr), -3);
    }

    CHECK(noi_max_compressed_size(65535u, 1u, NOI_FMT_GRAY8) > 0u);
    CHECK(noi_max_compressed_size(1u, 65535u, NOI_FMT_GRAY8) > 0u);
    noi_put_u32(hdr + 4, 65535u);
    noi_put_u32(hdr + 8, 65535u);
    noi_desc_t out;
    CHECK(noi_read_header(hdr, sizeof(hdr), &out) == 0);
    CHECK(out.width == 65535u && out.height == 65535u);
}

static void test_ub_extremes(void) {
    /* Exhaustive check of noi_floor_div3 over all int16_t values */
    for (int32_t x = -32768; x <= 32767; x++) {
        int64_t q = (int64_t)x / 3;
        int64_t r = (int64_t)x % 3;
        int32_t expected = (int32_t)(q - (r < 0 ? 1 : 0));
        CHECK(noi_floor_div3(x) == expected);
    }
    static const int32_t extreme_i32[] = {
        INT32_MIN, INT32_MIN + 1, INT32_MIN + 2, -1000000000, -258, -257, -256,
        -4, -3, -2, -1, 0, 1, 2, 3, 4, 255, 256, 1000000000, INT32_MAX - 2, INT32_MAX - 1, INT32_MAX
    };
    for (size_t i = 0; i < sizeof(extreme_i32) / sizeof(extreme_i32[0]); i++) {
        int32_t x = extreme_i32[i];
        int64_t q = (int64_t)x / 3;
        int64_t r = (int64_t)x % 3;
        int32_t expected = (int32_t)(q - (r < 0 ? 1 : 0));
        CHECK(noi_floor_div3(x) == expected);
    }

    /* Worst-case inputs to noi_coset_rec (no signed overflow UB) */
    static const uint32_t extreme_u[] = {
        0u, 1u, 2u, 15u, 65535u, 0x7FFFFFFEu, 0x7FFFFFFFu, 0xFFFFFFFEu, 0xFFFFFFFFu
    };
    for (int s_B = 0; s_B <= 15; s_B++) {
        int32_t half = s_B ? (1 << (s_B - 1)) : 0;
        uint32_t rmax = (1u << s_B) - 1u;
        for (size_t i = 0; i < sizeof(extreme_u) / sizeof(extreme_u[0]); i++) {
            uint32_t u = extreme_u[i];
            int16_t a = noi_coset_rec(u, 0u, s_B, half);
            int16_t b = noi_coset_rec(u, rmax, s_B, half);
            CHECK((uint16_t)(b - a) == (uint16_t)rmax);
        }
    }

    /* Craft an RGB8 tile with s_B=15 dense blocks in Co/Cg that produce extreme int16_t residuals */
    size_t tile_sz = 9u + 3u * 400u;
    size_t file_sz = NOI_HEADER_SIZE + 4u + tile_sz + NOI_TRAILER_PAD;
    uint8_t *buf = (uint8_t *)calloc(1, file_sz);
    CHECK(buf != NULL);
    memcpy(buf, "NOI1", 4);
    noi_put_u32(buf + 4, 32u);
    noi_put_u32(buf + 8, 32u);
    buf[12] = NOI_FMT_RGB8;
    noi_put_u32(buf + NOI_HEADER_SIZE, 0u);

    uint8_t *tp = buf + NOI_HEADER_SIZE + 4u;
    tp[0] = 128u;
    noi_put_u16(tp + 1, 0x7FFFu); /* co anchor = +32767 */
    noi_put_u16(tp + 3, 0x8000u); /* cg anchor = -32768 */
    noi_put_u16(tp + 5, 400u);
    noi_put_u16(tp + 7, 400u);
    /* Fill Y/Co/Cg streams with dense headers (low 2 bits = 01, ctx=3, s_B=15 => 0xFD) + 0xFF payload */
    uint8_t *base = tp + 9u;
    memset(base, 0xFF, 3u * 400u);
    base[0] = 0xFDu;
    base[400] = 0xFDu;
    base[800] = 0xFDu;

    uint8_t out[32 * 32 * 3];
    CHECK(noi_decode(buf, file_sz, out, sizeof(out), NULL) == 0);
    CHECK(noi_decode_crop(buf, file_sz, 0, 0, 32, 32, out, sizeof(out)) == 0);
    CHECK(noi_decode_crop(buf, file_sz, 1, 1, 17, 9, out, 17u * 9u * 3u) == 0);
    free(buf);
}

static void test_unknown_rgba_mode(void) {
    static const uint8_t bad_modes[] = {4u, 5u, 127u, 255u};
    uint8_t dst[32 * 32 * 4];
    for (size_t i = 0; i < sizeof(bad_modes); i++) {
        /* Test both tail-sized and large (>= NOI_TILE_WINDOW) buffers */
        size_t pay_sizes[] = {1u, 32u, NOI_TILE_WINDOW + 32u};
        for (size_t j = 0; j < sizeof(pay_sizes) / sizeof(pay_sizes[0]); j++) {
            size_t len = NOI_HEADER_SIZE + 4u + pay_sizes[j] + NOI_TRAILER_PAD;
            uint8_t *buf = (uint8_t *)calloc(1, len);
            CHECK(buf != NULL);
            memcpy(buf, "NOI1", 4);
            noi_put_u32(buf + 4, 32u);
            noi_put_u32(buf + 8, 32u);
            buf[12] = NOI_FMT_RGBA8;
            noi_put_u32(buf + NOI_HEADER_SIZE, 0u);
            buf[NOI_HEADER_SIZE + 4u] = bad_modes[i];

            CHECK(noi_tile_window_needed(NOI_FMT_RGBA8, buf + NOI_HEADER_SIZE + 4u, 1u) == 1u);
            CHECK(noi_decode(buf, len, dst, sizeof(dst), NULL) == -8);
            CHECK(noi_decode_crop(buf, len, 0, 0, 32, 32, dst, sizeof(dst)) == -8);
            CHECK(noi_decode_crop(buf, len, 1, 1, 10, 10, dst, 10u * 10u * 4u) == -8);
            free(buf);
        }
        /* Direct exact-1-byte allocation test */
        uint8_t *one = (uint8_t *)malloc(1u);
        CHECK(one != NULL);
        one[0] = bad_modes[i];
        CHECK(noi_decode_tile_ex(NOI_FMT_RGBA8, one, one + 1u, 0u, dst, 32u, 32, 32, NULL) == -8);
        free(one);
    }
}

static void test_tail_cache_paths(void) {
    /* 1. NoiTailCache hit in noi_decode & noi_decode_crop (4 tiles in 128x32 Gray8 & RGB8) */
    static const noi_format_t fmts[] = {NOI_FMT_GRAY8, NOI_FMT_RGB8, NOI_FMT_RGBA8};
    for (size_t fi = 0; fi < sizeof(fmts) / sizeof(fmts[0]); fi++) {
        noi_format_t fmt = fmts[fi];
        uint32_t w = 128u, h = 32u, bpp = noi_bpp((uint8_t)fmt);
        size_t raw_sz = (size_t)w * (size_t)h * (size_t)bpp;
        uint8_t *px = (uint8_t *)malloc(raw_sz);
        uint8_t *out = (uint8_t *)malloc(raw_sz);
        CHECK(px != NULL && out != NULL);
        fill_pattern(px, w, h, fmt, 1);

        noi_desc_t desc = {w, h, (uint8_t)fmt, 0};
        size_t cap = noi_max_compressed_size(w, h, fmt);
        uint8_t *comp = (uint8_t *)malloc(cap);
        CHECK(comp != NULL);
        size_t len = noi_encode(px, &desc, comp, cap);
        CHECK(len > 0u);
        uint8_t *exact = (uint8_t *)malloc(len);
        CHECK(exact != NULL);
        memcpy(exact, comp, len);
        free(comp);

        /* All 4 tiles have avail < need, so tile 0 populates tc and tiles 1..3 hit tc */
        CHECK(noi_decode(exact, len, out, raw_sz, NULL) == 0);
        CHECK(memcmp(out, px, raw_sz) == 0);
        check_crop(exact, len, px, desc, 1u, 1u, 126u, 30u);

        /* 2. off < tc->base fallback: reverse the 4 tile directory entries */
        uint32_t d0 = noi_get_u32(exact + 16u);
        uint32_t d1 = noi_get_u32(exact + 20u);
        uint32_t d2 = noi_get_u32(exact + 24u);
        uint32_t d3 = noi_get_u32(exact + 28u);
        CHECK(!(d0 & NOI_TAG_SOLID) && !(d3 & NOI_TAG_SOLID) && d0 < d3);
        noi_put_u32(exact + 16u, d3);
        noi_put_u32(exact + 20u, d2);
        noi_put_u32(exact + 24u, d1);
        noi_put_u32(exact + 28u, d0);

        /* Build expected horizontally-reversed-tile reference image */
        uint8_t *rev_px = (uint8_t *)malloc(raw_sz);
        CHECK(rev_px != NULL);
        for (uint32_t y = 0; y < h; y++) {
            for (uint32_t t = 0; t < 4u; t++) {
                memcpy(rev_px + ((size_t)y * w + t * 32u) * bpp,
                       px + ((size_t)y * w + (3u - t) * 32u) * bpp,
                       32u * bpp);
            }
        }
        memset(out, 0xCC, raw_sz);
        CHECK(noi_decode(exact, len, out, raw_sz, NULL) == 0);
        CHECK(memcmp(out, rev_px, raw_sz) == 0);
        check_crop(exact, len, rev_px, desc, 1u, 1u, 126u, 30u);

        free(rev_px);
        free(exact);
        free(px);
        free(out);
    }

    /* 3. rel + need > tc->padded_len fallback via NoiTailCache directly:
       Tile 0 is NOI_RGBA_SOLID_A with avail=4 (< need=5) => tc.padded_len = 9.
       Tile 1 is NOI_RGBA_OPAQUE at off=1 (rel=1, need=NOI_TILE_WINDOW > 9) => triggers fallback! */
    uint8_t tile_px[32 * 32 * 4];
    fill_pattern(tile_px, 32u, 32u, NOI_FMT_RGBA8, 1); /* opaque gradient */
    noi_desc_t d1 = {32u, 32u, NOI_FMT_RGBA8, 0};
    size_t cap1 = noi_max_compressed_size(32u, 32u, NOI_FMT_RGBA8);
    uint8_t *enc1 = (uint8_t *)malloc(cap1);
    CHECK(enc1 != NULL);
    size_t len1 = noi_encode(tile_px, &d1, enc1, cap1);
    CHECK(len1 > NOI_HEADER_SIZE + 4u + NOI_TRAILER_PAD);
    size_t pay1_len = len1 - NOI_HEADER_SIZE - 4u - NOI_TRAILER_PAD;
    CHECK(enc1[NOI_HEADER_SIZE + 4u] == NOI_RGBA_OPAQUE);

    /* Create buffer: [SOLID_A (4 bytes)] + [OPAQUE tile (pay1_len bytes)] */
    size_t combo_len = 4u + pay1_len;
    uint8_t *combo = (uint8_t *)malloc(combo_len);
    CHECK(combo != NULL);
    combo[0] = NOI_RGBA_SOLID_A; combo[1] = 10u; combo[2] = 20u; combo[3] = 30u;
    memcpy(combo + 4u, enc1 + NOI_HEADER_SIZE + 4u, pay1_len);

    NoiTailCache tc;
    tc.ready = 0;
    uint8_t dst[32 * 32 * 4];
    /* First decode at off=0 with end=combo+4 (avail=4 < need=5) -> tc.base=0, tc.padded_len=9 */
    CHECK(noi_decode_tile_ex(NOI_FMT_RGBA8, combo, combo + 4u, 0u, dst, 32u, 32, 32, &tc) == 0);
    CHECK(tc.ready == 1 && tc.base == 0u && tc.padded_len == 9u);
    CHECK(dst[0] == 10u && dst[1] == 20u && dst[2] == 30u && dst[3] == 0u);
    /* Second decode at off=4 with end=combo+combo_len -> rel=4, rel+NOI_TILE_WINDOW > 9 -> fallback */
    memset(dst, 0xAA, sizeof(dst));
    CHECK(noi_decode_tile_ex(NOI_FMT_RGBA8, combo, combo + combo_len, 4u, dst, 32u, 32, 32, &tc) == 0);
    CHECK(memcmp(dst, tile_px, sizeof(dst)) == 0);

    free(combo);
    free(enc1);
}

static void test_window_boundaries(void) {
    static const struct {
        noi_format_t fmt;
        int pat;
        size_t expected_need;
    } cases[] = {
        {NOI_FMT_GRAY8,  1, 4096u + 4u * NOI_BLOCK_MAX_BYTES + 8u},
        {NOI_FMT_GRAY16, 1, 6144u + 4u * NOI_BLOCK_MAX_BYTES + 8u},
        {NOI_FMT_RGB8,   1, 8192u + NOI_STREAM_MAX_BYTES + 8u},
        {NOI_FMT_RGBA8,  1, NOI_TILE_WINDOW}, /* OPAQUE */
        {NOI_FMT_RGBA8,  2, NOI_TILE_WINDOW}, /* VAR_A  */
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        noi_format_t fmt = cases[i].fmt;
        size_t need = cases[i].expected_need;
        uint32_t bpp = noi_bpp((uint8_t)fmt);
        size_t raw_sz = 32u * 32u * (size_t)bpp;
        uint8_t *px = (uint8_t *)malloc(raw_sz);
        uint8_t *out = (uint8_t *)malloc(raw_sz);
        CHECK(px != NULL && out != NULL);
        fill_pattern(px, 32u, 32u, fmt, cases[i].pat);

        noi_desc_t desc = {32u, 32u, (uint8_t)fmt, 0};
        size_t cap = noi_max_compressed_size(32u, 32u, fmt);
        uint8_t *enc = (uint8_t *)malloc(cap);
        CHECK(enc != NULL);
        size_t len = noi_encode(px, &desc, enc, cap);
        CHECK(len > 0u);
        size_t pay_off = NOI_HEADER_SIZE + 4u;
        size_t pay_len = len - pay_off - NOI_TRAILER_PAD;
        CHECK(noi_tile_window_needed((uint8_t)fmt, enc + pay_off, pay_len) == need);

        /* Test exact malloc buffers at avail == need and avail == need - 1 */
        size_t avails[2] = {need, need - 1u};
        for (int a = 0; a < 2; a++) {
            size_t av = avails[a];
            size_t total_len = pay_off + av;
            uint8_t *buf = (uint8_t *)calloc(1, total_len);
            CHECK(buf != NULL);
            memcpy(buf, enc, pay_off + (pay_len < av ? pay_len : av));
            memset(out, 0xAA, raw_sz);
            CHECK(noi_decode(buf, total_len, out, raw_sz, NULL) == 0);
            CHECK(memcmp(out, px, raw_sz) == 0);
            free(buf);
        }

        /* Also test exact malloc(av) directly on noi_decode_tile_ex with worst-case stream start */
        for (int a = 0; a < 2; a++) {
            size_t av = avails[a];
            uint8_t *tbuf = (uint8_t *)calloc(1, av);
            CHECK(tbuf != NULL);
            memcpy(tbuf, enc + pay_off, pay_len < av ? pay_len : av);
            memset(out, 0x55, raw_sz);
            CHECK(noi_decode_tile_ex((uint8_t)fmt, tbuf, tbuf + av, 0u, out, 32u, 32, 32, NULL) == 0);
            CHECK(memcmp(out, px, raw_sz) == 0);
            free(tbuf);
        }

        free(enc);
        free(px);
        free(out);
    }

    /* RGBA_SOLID_A exact boundary tests at avail = 5, 4, 1, 0 */
    static const uint8_t solid_a[5] = {NOI_RGBA_SOLID_A, 12u, 34u, 56u, 78u};
    static const size_t sa_avails[] = {5u, 4u, 1u, 0u};
    uint8_t dst[32 * 32 * 4];
    for (size_t i = 0; i < sizeof(sa_avails) / sizeof(sa_avails[0]); i++) {
        size_t av = sa_avails[i];
        uint8_t *tbuf = (uint8_t *)malloc(av > 0u ? av : 1u);
        CHECK(tbuf != NULL);
        if (av > 0u) memcpy(tbuf, solid_a, av);
        memset(dst, 0xAA, sizeof(dst));
        CHECK(noi_decode_tile_ex(NOI_FMT_RGBA8, tbuf, tbuf + av, 0u, dst, 32u, 32, 32, NULL) == 0);
        if (av == 5u) {
            for (int p = 0; p < 1024; p++) {
                CHECK(dst[4*p+0] == 12u && dst[4*p+1] == 34u && dst[4*p+2] == 56u && dst[4*p+3] == 78u);
            }
        } else if (av == 4u) {
            CHECK(dst[0] == 12u && dst[1] == 34u && dst[2] == 56u && dst[3] == 0u);
        } else if (av == 1u) {
            CHECK(dst[0] == 0u && dst[1] == 0u && dst[2] == 0u && dst[3] == 0u);
        }
        free(tbuf);
    }
}

static void test_crop_top_strips(void) {
    static const struct { noi_format_t fmt; int pat; } cases[] = {
        {NOI_FMT_GRAY8,  1},
        {NOI_FMT_GRAY16, 1},
        {NOI_FMT_RGB8,   1},
        {NOI_FMT_RGBA8,  1}, /* OPAQUE  */
        {NOI_FMT_RGBA8,  2}, /* VAR_A   */
        {NOI_FMT_RGBA8,  4}, /* SOLID_A */
        {NOI_FMT_RGBA8,  5}, /* CONST_A */
    };
    static const uint32_t strip_heights[] = {1u, 7u, 8u, 9u, 15u, 16u, 17u, 24u, 25u, 31u, 32u};

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        noi_format_t fmt = cases[i].fmt;
        uint32_t w = 73u, h = 73u, bpp = noi_bpp((uint8_t)fmt);
        size_t raw_sz = (size_t)w * (size_t)h * (size_t)bpp;
        uint8_t *px = (uint8_t *)malloc(raw_sz);
        CHECK(px != NULL);
        fill_pattern(px, w, h, fmt, cases[i].pat);

        noi_desc_t desc = {w, h, (uint8_t)fmt, 0};
        size_t cap = noi_max_compressed_size(w, h, fmt);
        uint8_t *enc = (uint8_t *)malloc(cap);
        CHECK(enc != NULL);
        size_t len = noi_encode(px, &desc, enc, cap);
        CHECK(len > 0u);

        for (size_t hi = 0; hi < sizeof(strip_heights) / sizeof(strip_heights[0]); hi++) {
            uint32_t ch = strip_heights[hi];
            check_crop(enc, len, px, desc, 0u, 0u, 73u, ch);
            check_crop(enc, len, px, desc, 5u, 0u, 60u, ch);
            check_crop(enc, len, px, desc, 0u, 32u, 73u, ch);
        }
        /* Cross-tile boundary where bottom tile only needs top 3 rows (y_lim = 3) */
        check_crop(enc, len, px, desc, 10u, 30u, 50u, 5u);
        check_crop(enc, len, px, desc, 0u, 60u, 73u, 13u);

        free(enc);
        free(px);
    }
}

static void test_damaged_sweep(void) {
    /* Stream-length > noi_max_tile_bytes(fmt) returns -8 on both fast and tail paths */
    static const struct {
        noi_format_t fmt;
        uint8_t mode;
        size_t len_off;
    } stream_cases[] = {
        {NOI_FMT_GRAY8,  0u,               1u},
        {NOI_FMT_GRAY16, 0u,               2u},
        {NOI_FMT_RGB8,   0u,               5u},
        {NOI_FMT_RGBA8,  NOI_RGBA_OPAQUE,  6u},
        {NOI_FMT_RGBA8,  NOI_RGBA_CONST_A, 7u},
        {NOI_FMT_RGBA8,  NOI_RGBA_VAR_A,   7u},
    };
    uint8_t dst[32 * 32 * 4];
    for (size_t i = 0; i < sizeof(stream_cases) / sizeof(stream_cases[0]); i++) {
        size_t pay_sizes[2] = {32u, NOI_TILE_WINDOW + 32u};
        for (int s = 0; s < 2; s++) {
            size_t len = NOI_HEADER_SIZE + 4u + pay_sizes[s] + NOI_TRAILER_PAD;
            uint8_t *buf = (uint8_t *)calloc(1, len);
            CHECK(buf != NULL);
            memcpy(buf, "NOI1", 4);
            noi_put_u32(buf + 4, 32u);
            noi_put_u32(buf + 8, 32u);
            buf[12] = (uint8_t)stream_cases[i].fmt;
            noi_put_u32(buf + NOI_HEADER_SIZE, 0u);
            uint8_t *t = buf + NOI_HEADER_SIZE + 4u;
            if (stream_cases[i].fmt == NOI_FMT_RGBA8) t[0] = stream_cases[i].mode;
            noi_put_u16(t + stream_cases[i].len_off, 0xFFFFu);

            CHECK(noi_decode(buf, len, dst, sizeof(dst), NULL) == -8);
            CHECK(noi_decode_crop(buf, len, 0, 0, 32, 32, dst, sizeof(dst)) == -8);
            CHECK(noi_decode_crop(buf, len, 1, 1, 8, 8, dst, sizeof(dst)) == -8);
            free(buf);
        }
    }

    /* Directory offset == payload_len and 0x7FFFFFFF return -8 */
    size_t len = NOI_HEADER_SIZE + 4u + 16u + NOI_TRAILER_PAD;
    uint8_t *buf = (uint8_t *)calloc(1, len);
    CHECK(buf != NULL);
    memcpy(buf, "NOI1", 4);
    noi_put_u32(buf + 4, 32u);
    noi_put_u32(buf + 8, 32u);
    buf[12] = NOI_FMT_GRAY8;
    noi_put_u32(buf + NOI_HEADER_SIZE, 16u); /* == payload_len */
    CHECK(noi_decode(buf, len, dst, sizeof(dst), NULL) == -8);
    CHECK(noi_decode_crop(buf, len, 0, 0, 32, 32, dst, sizeof(dst)) == -8);
    noi_put_u32(buf + NOI_HEADER_SIZE, 0x7FFFFFFFu);
    CHECK(noi_decode(buf, len, dst, sizeof(dst), NULL) == -8);
    CHECK(noi_decode_crop(buf, len, 0, 0, 32, 32, dst, sizeof(dst)) == -8);
    free(buf);
}

static uint8_t *load_ppm(const char *path, uint32_t *out_w, uint32_t *out_h) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    char magic[3] = {0};
    if (fscanf(f, "%2s", magic) != 1 || strcmp(magic, "P6") != 0) { fclose(f); return NULL; }
    int c = fgetc(f);
    while (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '#') {
        if (c == '#') { while (c != '\n' && c != EOF) c = fgetc(f); }
        c = fgetc(f);
    }
    ungetc(c, f);
    unsigned w = 0, h = 0, maxv = 0;
    if (fscanf(f, "%u %u %u", &w, &h, &maxv) != 3 || maxv != 255u) { fclose(f); return NULL; }
    fgetc(f);
    size_t sz = (size_t)w * (size_t)h * 3u;
    uint8_t *buf = (uint8_t *)malloc(sz);
    if (!buf || fread(buf, 1, sz, f) != sz) { free(buf); fclose(f); return NULL; }
    fclose(f);
    *out_w = w; *out_h = h;
    return buf;
}

static void bench_image(const char *name, const void *src, uint32_t w, uint32_t h,
                        noi_format_t fmt, int iters) {
    uint32_t bpp = noi_bpp((uint8_t)fmt);
    size_t raw_sz = (size_t)w * (size_t)h * (size_t)bpp;
    size_t max_sz = noi_max_compressed_size(w, h, fmt);
    uint8_t *comp = (uint8_t *)malloc(max_sz);
    uint8_t *dec  = (uint8_t *)malloc(raw_sz);
    noi_desc_t desc = { w, h, (uint8_t)fmt, 0 };

    size_t comp_sz = noi_encode(src, &desc, comp, max_sz);
    noi_decode(comp, comp_sz, dec, raw_sz, NULL);
    if (memcmp(src, dec, raw_sz) != 0) {
        fprintf(stderr, "BENCH VERIFY FAILED for %s\n", name);
        free(comp); free(dec); exit(1);
    }

    double best_enc = 1e9, best_dec = 1e9;
    for (int it = 0; it < iters; it++) {
        double t0 = now_ms();
        comp_sz = noi_encode(src, &desc, comp, max_sz);
        double t1 = now_ms();
        noi_decode(comp, comp_sz, dec, raw_sz, NULL);
        double t2 = now_ms();
        if (t1 - t0 < best_enc) best_enc = t1 - t0;
        if (t2 - t1 < best_dec) best_dec = t2 - t1;
    }

    uint8_t crop32[32 * 32 * 4];
    double crop_us = 0.0;
    if (w >= 32u && h >= 32u) {
        int n_c = 10000;
        uint32_t cx = ((w / 2u) & ~31u), cy = ((h / 2u) & ~31u);
        double t0 = now_ms();
        for (int k = 0; k < n_c; k++) {
            noi_decode_crop(comp, comp_sz, cx, cy, 32u, 32u, crop32, sizeof(crop32));
        }
        double t1 = now_ms();
        crop_us = (t1 - t0) * 1000.0 / (double)n_c;
    }

    double mb = (double)raw_sz / (1024.0 * 1024.0);
    double enc_mbs = mb / (best_enc / 1000.0);
    double dec_mbs = mb / (best_dec / 1000.0);
    double bpp_out = (double)comp_sz * 8.0 / ((double)w * (double)h);
    double ratio   = (double)raw_sz / (double)comp_sz;
    printf("  %-22s %4ux%-4u %-6s | %7zu B (%5.2f bpp, %4.2fx) | Enc %6.1f MB/s | Dec %6.1f MB/s | Crop32 %5.2f us\n",
           name, w, h, fmt_name(fmt), comp_sz, bpp_out, ratio, enc_mbs, dec_mbs, crop_us);

    free(comp); free(dec);
}

int main(int argc, char **argv) {
    printf("=== NOI1 Unit & Round-Trip Verification ===\n");
    test_encode_capacity();
    test_gray8_escape();
    test_gray8_fallback();
    test_rgb8_golden();
    test_gray16_checkerboard();
    test_gray16_solids();
    test_rgba8_mixed();
    test_max_compressed_size();
    test_api_results();
    test_dim_limits();
    test_ub_extremes();
    test_unknown_rgba_mode();
    test_tail_cache_paths();
    test_window_boundaries();
    test_crop_top_strips();
    test_damaged_sweep();
    if (run_error_tests() != 0) {
        fprintf(stderr, "FAIL: error handling tests\n");
        return 1;
    }

    static const uint32_t sizes[][2] = {
        {1, 1}, {1, 33}, {33, 1}, {31, 31}, {32, 32}, {33, 33}, {137, 91}, {257, 193}
    };
    static const noi_format_t fmts[] = {
        NOI_FMT_GRAY8, NOI_FMT_GRAY16, NOI_FMT_RGB8, NOI_FMT_RGBA8
    };

    int total_cases = 0;
    for (size_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); si++) {
        uint32_t w = sizes[si][0], h = sizes[si][1];
        for (size_t fi = 0; fi < 4; fi++) {
            noi_format_t fmt = fmts[fi];
            int n_pats = (fmt == NOI_FMT_RGBA8) ? 6 : 3;
            size_t raw_sz = (size_t)w * (size_t)h * (size_t)noi_bpp((uint8_t)fmt);
            void *buf = malloc(raw_sz);
            for (int pat = 0; pat < n_pats; pat++) {
                fill_pattern(buf, w, h, fmt, pat);
                char lbl[64];
                snprintf(lbl, sizeof(lbl), "pat%d", pat);
                if (verify_image(buf, w, h, fmt, 20, lbl, NULL) != 0) {
                    free(buf);
                    return 1;
                }
                total_cases++;
            }
            free(buf);
        }
    }
    printf("PASS: %d synthetic test cases (all formats, edge/non-32x sizes, 20 crops each, memcmp == 0)\n", total_cases);

    if (test_last_tile(NOI_FMT_GRAY8, 1) || test_last_tile(NOI_FMT_GRAY16, 1) ||
        test_last_tile(NOI_FMT_RGB8, 1) || test_last_tile(NOI_FMT_RGBA8, 1) ||
        test_last_tile(NOI_FMT_RGBA8, 2) || test_last_tile(NOI_FMT_RGBA8, 4) ||
        test_last_tile(NOI_FMT_RGBA8, 5)) {
        fprintf(stderr, "FAIL: last tile tests\n");
        return 1;
    }

    printf("\n=== NOI1 Benchmarks ===\n");

    for (int i = 1; i < argc; i++) {
        uint32_t w = 0, h = 0;
        uint8_t *rgb = load_ppm(argv[i], &w, &h);
        if (!rgb) { fprintf(stderr, "Failed to load PPM: %s\n", argv[i]); return 1; }
        if (verify_image(rgb, w, h, NOI_FMT_RGB8, 100, argv[i], NULL) != 0) { free(rgb); return 1; }
        bench_image(argv[i], rgb, w, h, NOI_FMT_RGB8, 30);

        uint8_t *rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4u);
        uint8_t *gray = (uint8_t *)malloc((size_t)w * (size_t)h);
        for (size_t k = 0; k < (size_t)w * (size_t)h; k++) {
            rgba[4*k+0] = rgb[3*k+0]; rgba[4*k+1] = rgb[3*k+1]; rgba[4*k+2] = rgb[3*k+2]; rgba[4*k+3] = 255u;
            gray[k] = (uint8_t)((rgb[3*k+0] + 2u * rgb[3*k+1] + rgb[3*k+2]) >> 2);
        }
        if (verify_image(rgba, w, h, NOI_FMT_RGBA8, 50, "real-rgba-opaque", NULL) != 0) return 1;
        bench_image("real-rgba-opaque", rgba, w, h, NOI_FMT_RGBA8, 20);
        for (size_t k = 0; k < (size_t)w * (size_t)h; k++) rgba[4*k+3] = gray[k];
        if (verify_image(rgba, w, h, NOI_FMT_RGBA8, 50, "real-rgba-varA", NULL) != 0) return 1;
        bench_image("real-rgba-varA", rgba, w, h, NOI_FMT_RGBA8, 20);
        if (verify_image(gray, w, h, NOI_FMT_GRAY8, 50, "real-gray8", NULL) != 0) return 1;
        bench_image("real-gray8", gray, w, h, NOI_FMT_GRAY8, 20);
        free(rgba); free(gray); free(rgb);
    }

    uint32_t bw = 1024u, bh = 1024u;
    void *s_rgb  = malloc((size_t)bw * bh * 3u); fill_pattern(s_rgb,  bw, bh, NOI_FMT_RGB8,   1);
    void *s_g8   = malloc((size_t)bw * bh * 1u); fill_pattern(s_g8,   bw, bh, NOI_FMT_GRAY8,  1);
    void *s_g16  = malloc((size_t)bw * bh * 2u); fill_pattern(s_g16,  bw, bh, NOI_FMT_GRAY16, 1);
    bench_image("synth-grad-rgb8",   s_rgb, bw, bh, NOI_FMT_RGB8,   20);
    bench_image("synth-grad-gray8",  s_g8,  bw, bh, NOI_FMT_GRAY8,  20);
    bench_image("synth-grad-gray16", s_g16, bw, bh, NOI_FMT_GRAY16, 20);
    free(s_rgb); free(s_g8); free(s_g16);

    printf("\nALL TESTS PASSED (100%% bit-exact)\n");
    return 0;
}
