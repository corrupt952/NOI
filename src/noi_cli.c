// SPDX-License-Identifier: Apache-2.0 OR MIT

#define NOI_IMPLEMENTATION
#include "noi.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double cli_now_sec(void) {
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static uint8_t *read_entire_file(const char *path, size_t *out_len) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    long sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    if (fseek(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(fp); return NULL; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf); fclose(fp); return NULL;
    }
    fclose(fp);
    *out_len = (size_t)sz;
    return buf;
}

static int parse_u32(const char *s, uint32_t *out) {
    if (!s || !isdigit((unsigned char)s[0])) return -1;
    char *end = NULL;
    unsigned long long v = strtoull(s, &end, 10);
    if (*end != '\0' || v > 0xFFFFFFFFull) return -1;
    *out = (uint32_t)v;
    return 0;
}

static int write_entire_file(const char *path, const uint8_t *data, size_t len) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    if (len > 0 && fwrite(data, 1, len, fp) != len) { fclose(fp); return -1; }
    fclose(fp);
    return 0;
}

static int pnm_next_token(FILE *fp, char *buf, size_t cap) {
    int c;
    for (;;) {
        c = fgetc(fp);
        if (c == EOF) return -1;
        if (c == '#') {
            while ((c = fgetc(fp)) != EOF && c != '\n') {}
            continue;
        }
        if (!isspace(c)) break;
    }
    size_t n = 0;
    while (c != EOF && !isspace(c) && c != '#') {
        if (n + 1 < cap) buf[n++] = (char)c;
        c = fgetc(fp);
    }
    if (c == '#') {
        while ((c = fgetc(fp)) != EOF && c != '\n') {}
    }
    buf[n] = '\0';
    return (n > 0) ? 0 : -1;
}

static uint8_t *load_netpbm(const char *path, uint32_t *out_w, uint32_t *out_h, noi_format_t *out_fmt) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    char magic[16];
    if (pnm_next_token(fp, magic, sizeof(magic)) != 0) { fclose(fp); return NULL; }

    int w = 0, h = 0, ch = 0, maxval = 0;
    if (strcmp(magic, "P5") == 0 || strcmp(magic, "P6") == 0) {
        char tok[64];
        if (pnm_next_token(fp, tok, sizeof(tok)) != 0) { fclose(fp); return NULL; }
        w = atoi(tok);
        if (pnm_next_token(fp, tok, sizeof(tok)) != 0) { fclose(fp); return NULL; }
        h = atoi(tok);
        if (pnm_next_token(fp, tok, sizeof(tok)) != 0) { fclose(fp); return NULL; }
        maxval = atoi(tok);
        ch = (magic[1] == '5') ? 1 : 3;
    } else if (strcmp(magic, "P7") == 0) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            if (line[0] == '#') continue;
            if (strncmp(line, "ENDHDR", 6) == 0) break;
            if (strncmp(line, "WIDTH ", 6) == 0) w = atoi(line + 6);
            else if (strncmp(line, "HEIGHT ", 7) == 0) h = atoi(line + 7);
            else if (strncmp(line, "DEPTH ", 6) == 0) ch = atoi(line + 6);
            else if (strncmp(line, "MAXVAL ", 7) == 0) maxval = atoi(line + 7);
        }
    } else {
        fclose(fp);
        return NULL;
    }

    int bd = (maxval > 255) ? 16 : 8;
    noi_format_t fmt;
    if (ch == 1 && bd == 8) fmt = NOI_FMT_GRAY8;
    else if (ch == 1 && bd == 16) fmt = NOI_FMT_GRAY16;
    else if (ch == 3 && bd == 8) fmt = NOI_FMT_RGB8;
    else if (ch == 4 && bd == 8) fmt = NOI_FMT_RGBA8;
    else { fclose(fp); return NULL; }

    if (w <= 0 || h <= 0 || w > 65535 || h > 65535) { fclose(fp); return NULL; }
    size_t nbytes = (size_t)w * (size_t)h * (size_t)fmt;
    uint8_t *buf = (uint8_t *)malloc(nbytes);
    if (!buf) { fclose(fp); return NULL; }
    if (fread(buf, 1, nbytes, fp) != nbytes) { free(buf); fclose(fp); return NULL; }
    fclose(fp);

    if (fmt == NOI_FMT_GRAY16) {
        size_t n = (size_t)w * (size_t)h;
        uint16_t *u16 = (uint16_t *)buf;
        for (size_t i = 0; i < n; i++) {
            uint8_t hi = buf[i * 2], lo = buf[i * 2 + 1];
            u16[i] = (uint16_t)(((uint16_t)hi << 8) | (uint16_t)lo);
        }
    }

    *out_w = (uint32_t)w; *out_h = (uint32_t)h; *out_fmt = fmt;
    return buf;
}

static int save_netpbm(const char *path, const uint8_t *raw, uint32_t w, uint32_t h, noi_format_t fmt) {
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    if (fmt == NOI_FMT_GRAY8) {
        fprintf(fp, "P5\n%u %u\n255\n", w, h);
    } else if (fmt == NOI_FMT_GRAY16) {
        fprintf(fp, "P5\n%u %u\n65535\n", w, h);
    } else if (fmt == NOI_FMT_RGB8) {
        fprintf(fp, "P6\n%u %u\n255\n", w, h);
    } else if (fmt == NOI_FMT_RGBA8) {
        fprintf(fp, "P7\nWIDTH %u\nHEIGHT %u\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", w, h);
    } else {
        fclose(fp); return -1;
    }

    if (fmt == NOI_FMT_GRAY16) {
        size_t n = (size_t)w * (size_t)h;
        const uint16_t *u16 = (const uint16_t *)raw;
        uint8_t *be = (uint8_t *)malloc(n * 2u);
        if (!be) { fclose(fp); return -1; }
        for (size_t i = 0; i < n; i++) {
            be[i * 2]     = (uint8_t)(u16[i] >> 8);
            be[i * 2 + 1] = (uint8_t)(u16[i] & 0xFFu);
        }
        int rc = (fwrite(be, 1, n * 2u, fp) == n * 2u) ? 0 : -1;
        free(be); fclose(fp); return rc;
    }

    size_t nbytes = (size_t)w * (size_t)h * (size_t)fmt;
    int rc = (fwrite(raw, 1, nbytes, fp) == nbytes) ? 0 : -1;
    fclose(fp);
    return rc;
}

static const char *fmt_str(uint8_t fmt) {
    switch (fmt) {
        case NOI_FMT_GRAY8:  return "Gray8 (1ch 8-bit)";
        case NOI_FMT_GRAY16: return "Gray16 (1ch 16-bit)";
        case NOI_FMT_RGB8:   return "RGB8 (3ch 8-bit)";
        case NOI_FMT_RGBA8:  return "RGBA8 (4ch 8-bit)";
        default:             return "Unknown";
    }
}

static void print_usage(void) {
    fprintf(stderr,
        "NOI (.noi) Lossless Image Codec CLI\n"
        "Usage:\n"
        "  noi encode <in.pgm|ppm|pam> <out.noi>\n"
        "  noi decode <in.noi> <out.pgm|ppm|pam>\n"
        "  noi crop   <in.noi> <cx> <cy> <cw> <ch> <out.pgm|ppm|pam>\n"
        "  noi info   <in.noi>\n");
}

int main(int argc, char **argv) {
    if (argc < 3) { print_usage(); return 1; }
    const char *cmd = argv[1];

    if (strcmp(cmd, "encode") == 0) {
        if (argc != 4) { print_usage(); return 1; }
        uint32_t w = 0, h = 0; noi_format_t fmt = NOI_FMT_RGB8;
        uint8_t *raw = load_netpbm(argv[2], &w, &h, &fmt);
        if (!raw) { fprintf(stderr, "error: failed to load '%s'\n", argv[2]); return 1; }
        size_t raw_bytes = (size_t)w * (size_t)h * (size_t)fmt;
        size_t cap = noi_max_compressed_size(w, h, fmt);
        uint8_t *out = (uint8_t *)malloc(cap);
        if (!out) { free(raw); return 1; }

        noi_desc_t desc = { w, h, (uint8_t)fmt, 0u };
        double t0 = cli_now_sec();
        size_t len = noi_encode(raw, &desc, out, cap);
        double dt = cli_now_sec() - t0;
        if (len == 0) { fprintf(stderr, "error: noi_encode failed\n"); free(raw); free(out); return 1; }
        if (write_entire_file(argv[3], out, len) != 0) {
            fprintf(stderr, "error: failed to write '%s'\n", argv[3]); free(raw); free(out); return 1;
        }
        double bpp = (double)len * 8.0 / ((double)w * (double)h);
        double mbps = (dt > 0.0) ? ((double)raw_bytes / (1024.0 * 1024.0)) / dt : 0.0;
        printf("Encoded %s -> %s (%ux%u %s): %zu -> %zu bytes (%.4f bpp, %.1f MB/s)\n",
               argv[2], argv[3], w, h, fmt_str((uint8_t)fmt), raw_bytes, len, bpp, mbps);
        free(raw); free(out);
        return 0;
    }

    if (strcmp(cmd, "decode") == 0) {
        if (argc != 4) { print_usage(); return 1; }
        size_t in_len = 0;
        uint8_t *in = read_entire_file(argv[2], &in_len);
        if (!in) { fprintf(stderr, "error: failed to read '%s'\n", argv[2]); return 1; }
        noi_desc_t desc;
        if (noi_read_header(in, in_len, &desc) != 0) {
            fprintf(stderr, "error: invalid .noi file '%s'\n", argv[2]); free(in); return 1;
        }
        size_t raw_bytes = (size_t)desc.width * (size_t)desc.height * (size_t)desc.format;
        uint8_t *raw = (uint8_t *)malloc(raw_bytes);
        if (!raw) { free(in); return 1; }

        double t0 = cli_now_sec();
        int rc = noi_decode(in, in_len, raw, raw_bytes, NULL);
        double dt = cli_now_sec() - t0;
        if (rc != 0) { fprintf(stderr, "error: noi_decode failed\n"); free(in); free(raw); return 1; }
        if (save_netpbm(argv[3], raw, desc.width, desc.height, (noi_format_t)desc.format) != 0) {
            fprintf(stderr, "error: failed to write '%s'\n", argv[3]); free(in); free(raw); return 1;
        }
        double mbps = (dt > 0.0) ? ((double)raw_bytes / (1024.0 * 1024.0)) / dt : 0.0;
        printf("Decoded %s -> %s (%ux%u %s, %.1f MB/s)\n",
               argv[2], argv[3], desc.width, desc.height, fmt_str(desc.format), mbps);
        free(in); free(raw);
        return 0;
    }

    if (strcmp(cmd, "crop") == 0) {
        if (argc != 8) { print_usage(); return 1; }
        uint32_t cx, cy, cw, ch_h;
        if (parse_u32(argv[3], &cx) || parse_u32(argv[4], &cy) || parse_u32(argv[5], &cw) || parse_u32(argv[6], &ch_h)) {
            fprintf(stderr, "error: crop arguments must be non-negative integers\n"); return 1;
        }
        size_t in_len = 0;
        uint8_t *in = read_entire_file(argv[2], &in_len);
        if (!in) { fprintf(stderr, "error: failed to read '%s'\n", argv[2]); return 1; }
        noi_desc_t desc;
        if (noi_read_header(in, in_len, &desc) != 0) {
            fprintf(stderr, "error: invalid .noi file '%s'\n", argv[2]); free(in); return 1;
        }
        if (cw == 0u || ch_h == 0u ||
            (uint64_t)cx + cw > desc.width || (uint64_t)cy + ch_h > desc.height) {
            fprintf(stderr, "error: crop out of bounds\n"); free(in); return 1;
        }
        size_t crop_bytes = (size_t)cw * (size_t)ch_h * (size_t)desc.format;
        uint8_t *crop = (uint8_t *)malloc(crop_bytes);
        if (!crop) { free(in); return 1; }

        double t0 = cli_now_sec();
        int rc = noi_decode_crop(in, in_len, cx, cy, cw, ch_h, crop, crop_bytes);
        double dt = cli_now_sec() - t0;
        if (rc != 0) { fprintf(stderr, "error: noi_decode_crop failed\n"); free(in); free(crop); return 1; }
        if (save_netpbm(argv[7], crop, cw, ch_h, (noi_format_t)desc.format) != 0) {
            fprintf(stderr, "error: failed to write '%s'\n", argv[7]); free(in); free(crop); return 1;
        }
        printf("Cropped %s (%u,%u %ux%u) -> %s (%.2f us)\n",
               argv[2], cx, cy, cw, ch_h, argv[7], dt * 1e6);
        free(in); free(crop);
        return 0;
    }

    if (strcmp(cmd, "info") == 0) {
        if (argc != 3) { print_usage(); return 1; }
        size_t in_len = 0;
        uint8_t *in = read_entire_file(argv[2], &in_len);
        if (!in) { fprintf(stderr, "error: failed to read '%s'\n", argv[2]); return 1; }
        noi_desc_t desc;
        if (noi_read_header(in, in_len, &desc) != 0) {
            fprintf(stderr, "error: invalid .noi file '%s'\n", argv[2]); free(in); return 1;
        }
        uint32_t tx = (desc.width + 31u) / 32u, ty = (desc.height + 31u) / 32u;
        double bpp = (double)in_len * 8.0 / ((double)desc.width * (double)desc.height);
        printf("File      : %s (%zu bytes, %.4f bpp)\n"
               "Dimensions: %ux%u (%ux%u tiles)\n"
               "Format    : %s\n",
               argv[2], in_len, bpp,
               desc.width, desc.height, tx, ty, fmt_str(desc.format));
        free(in);
        return 0;
    }

    print_usage();
    return 1;
}
