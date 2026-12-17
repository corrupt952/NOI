# NOI (`.noi`) Bitstream Specification v1.0

> **Status**: v1.0 Reference Specification (matches [`include/noi.h`](../include/noi.h))
> **License**: This documentation is dedicated to the public domain under [CC0 1.0 Universal](../LICENSE-CC0). The reference implementation (`include/noi.h`, `src/`, `tests/`) is dual-licensed under [Apache-2.0](../LICENSE-APACHE) OR [MIT](../LICENSE-MIT).

## 1. Overview

**NOI** (`.noi`, magic `"NOI1"`) is a minimal, zero-dependency lossless image format designed for specification simplicity, fast pure-C encoding/decoding without manual SIMD, and $O(1)$ arbitrary rectangular cropping.

- **Independent `32 × 32` Tiles**: Every image is tiled into `32 × 32` blocks with edge-replication padding for arbitrary dimensions (`1 × 1` to `65535 × 65535`).
- **Fixed Orthogonal Color Transform**: `RGB8` / `RGBA8` tiles use exact integer `YCoCg-3` ($\Delta = 0$): luma `Y` stays within unsigned 8-bit (`uint8_t`), while signed 9-bit chroma `Co`/`Cg` (`[-255, 255]`) are held in `int16_t`.
- **Causal Prediction + Centered Coset Split**: `MED` (Median Edge Detector) with $\mathrm{Mod}\text{-}2^B$ modular residual wrapping, followed by `8 × 8` block-adaptive Centered Coset Split and a static 512-byte L1 prefix ROM (no rANS, FSE, Huffman, Golomb-Rice, or LZ77).

### Supported Pixel Formats

| `format` | Enum | Layout | Bytes / Pixel |
| :---: | :--- | :--- | :---: |
| `1` | `NOI_FMT_GRAY8` | 1-channel 8-bit unsigned (`uint8_t`) | `1` |
| `2` | `NOI_FMT_GRAY16` | 1-channel 16-bit unsigned little-endian (`uint16_t`) | `2` |
| `3` | `NOI_FMT_RGB8` | Interleaved `R, G, B` (`uint8_t`) | `3` |
| `4` | `NOI_FMT_RGBA8` | Interleaved `R, G, B, A` (`uint8_t`) | `4` |

---

## 2. Container Layout

All multi-byte integers are **little-endian**. All bitstreams are **LSB-first** within each byte/word.

```text
+---------------------------------------------------------------+
| 1. File Header                                     16 bytes   |
+---------------------------------------------------------------+
| 2. Flat 32-bit Tile Directory            4 * tiles_x * tiles_y|
+---------------------------------------------------------------+
| 3. Tile Payloads                             variable bytes   |
+---------------------------------------------------------------+
| 4. Zero Guard Trailer                              16 bytes   |
+---------------------------------------------------------------+
```

> **Decoder Read-Ahead**: The bit reader loads 8 bytes at a time, so a stream may be read up to 8 bytes past its last byte; the 16-byte trailer covers this for valid files. The reference decoder never reads beyond `src_len`, even for damaged input: it returns `-8` when a directory offset points outside the payload, when an `RGBA8` mode tag is unknown (`> 0x03`), or when a tile's last stream would start beyond the format's maximum tile size. Each decoded symbol consumes at most 88 bits (`8` prefix + `65` Exp-Golomb + `15` coset), giving `705` bytes per `8 × 8` block and per-mode worst-case read windows of `6,924` B (`Gray8`), `8,972` B (`Gray16`), `19,480` B (`RGB8`), `21,528` B (`NOI_TILE_WINDOW`, `RGBA8` `OPAQUE`/`CONST_A`/`VAR_A`), `5` B (`RGBA8` `SOLID_A`), and `1` B (unknown `RGBA8` tag). Tiles with fewer remaining input bytes than their mode's read window are decoded from a zero-padded tail buffer (shared per frame across consecutive tail tiles), so callers can pass exact-sized buffers.

### 2.1 File Header (16 bytes)

| Offset | Type | Field | Description |
| :---: | :--- | :--- | :--- |
| `0..3` | `char[4]` | `magic` | ASCII `"NOI1"` (`4E 4F 49 31`) |
| `4..7` | `uint32_t` | `width` | Image width (`1..65535`) |
| `8..11` | `uint32_t` | `height` | Image height (`1..65535`) |
| `12` | `uint8_t` | `format` | `1=Gray8`, `2=Gray16`, `3=RGB8`, `4=RGBA8` |
| `13` | `uint8_t` | `flags` | Reserved (`0`) |
| `14..15` | `uint16_t` | `reserved` | Reserved (`0`) |

### 2.2 Tile Grid & Flat 32-bit Directory

```text
tiles_x = (width  + 31) / 32
tiles_y = (height + 31) / 32
tid     = ty * tiles_x + tx
```

Boundary tiles use edge-replication padding (right edge replicated horizontally, bottom edge replicated vertically). Each directory entry `dir[tid]` is a `uint32_t`:

- **Bit 31 (`0x80000000`) = `1`**: **Inline-Solid Tile** (zero payload bytes):
  - `Gray8`: value in bits `7..0`.
  - `Gray16`: value in bits `15..0`.
  - `RGB8`: `(R << 16) | (G << 8) | B` in bits `23..0`.
  - `RGBA8`: if bit 30 (`0x40000000`) is `1`, uniform transparent (`A = 0`) with RGB in bits `23..0`; otherwise uniform opaque (`A = 255`) with RGB in bits `23..0`.
- **Bit 31 (`0x80000000`) = `0`**: **Payload Tile**; bits `30..0` give the 31-bit byte offset relative to the start of the Tile Payloads section (`16 + 4 * n_tiles`). Total tile payloads are therefore bounded by `2 GiB` (`0x7FFFFFFF` bytes); `noi_encode` returns `0` if a tile offset would exceed this limit.

### 2.3 Tile Payload Structure

- **`Gray8`**: `uint8_t anchor` (`tile[0][0]`), followed by a 4-stream plane (`uint16_t len0, len1, len2` + 4 byte-aligned bitstreams of 4 `8 × 8` blocks each).
- **`Gray16`**: `uint16_t anchor` (`tile[0][0]`), followed by a 4-stream plane (`uint16_t len0, len1, len2` + 4 byte-aligned bitstreams of 4 `8 × 8` blocks each).
- **`RGB8`**: `YCoCg-3` transform followed by 5-byte anchors (`uint8_t Y`, `int16_t Co`, `int16_t Cg`), 4-byte stream lengths (`uint16_t len_Y`, `uint16_t len_Co`), and 3 sequential single-stream planes (`Y`, `Co`, `Cg`, 16 `8 × 8` blocks each).
- **`RGBA8`**: Starts with a 1-byte alpha mode tag (tags `> 0x03` are invalid and rejected with `-8`):
  - `0x00` (`NOI_RGBA_OPAQUE`): All `A == 255`; followed by `RGB8` tile body.
  - `0x01` (`NOI_RGBA_VAR_A`): Variable alpha; followed by 6-byte anchors (`uint8_t Y`, `int16_t Co`, `int16_t Cg`, `uint8_t A`), 6-byte stream lengths (`uint16_t len_Y, len_Co, len_Cg`), and 4 sequential single-stream planes in order `Y`, `Co`, `Cg`, then `A`.
  - `0x02` (`NOI_RGBA_CONST_A`): Constant alpha `A_const`; followed by 1 byte `A_const`, then `RGB8` tile body.
  - `0x03` (`NOI_RGBA_SOLID_A`): Uniform `(R, G, B, A)` tile with `A ∉ {0, 255}`; followed by 4 bytes `[R, G, B, A]`.

---

## 3. Plane Coding (`MED` + `8 × 8` Centered Coset Split)

1. **MED Prediction (`Mod-2^B`)**: Each `32 × 32` plane is predicted causally using Median Edge Detector (`W`, `N`, `NW`); `Gray8`/`Y`/`A` wrap modulo $2^8$ into `int8_t`, `Gray16` wraps modulo $2^{16}$ into `int16_t`, and `Co`/`Cg` store signed `int16_t` residuals.
2. **16 Sub-blocks (`8 × 8`)**: Each `8 × 8` block (`64` residuals) begins with an LSB-first mode tag:
   - `0` (1 bit): All-zero block (`64` zeros, no further bits).
   - `11` (`0x3`, 2 bits): Sparse block (`1..8` non-zero residuals); followed by 3-bit `(nz_cnt - 1)`, then `nz_cnt` pairs of 6-bit position and Exp-Golomb-0 coded `(zigzag(r) - 1)`.
   - `10` (`0x1`, 2 bits LSB-first): Dense coset block; followed by 6-bit header `(ctx << 4) | s_B` (`ctx ∈ [0, 3]`, `s_B ∈ [0, 14]`). Each residual `x` is split via `sh = x + half` (`half = 2^(s_B - 1)` for `s_B > 0`), unsigned stored coset `rem_u = sh & ((1 << s_B) - 1)` (`rem_u = rem + half ∈ [0, 2^s_B)`), and quotient `q = (sh - rem_u) >> s_B`, reconstructed as `(q << s_B) + rem_u - half`.
3. **Static L1 Prefix ROM**: All quotients (including `0`) are ZigZag-mapped to unsigned `u` and coded using a fixed 4-context prefix table (`u < 15`, 512-byte decode LUT) or escape code (`u == 15` + Exp-Golomb-0 of `u - 15`), followed by `s_B` raw bits of `rem_u`.

---

## 4. C11 Public API (`include/noi.h`)

- `size_t noi_max_compressed_size(uint32_t width, uint32_t height, noi_format_t format)`
- `int noi_read_header(const void *src, size_t src_len, noi_desc_t *desc)`
- `size_t noi_encode(const void *pixels, const noi_desc_t *desc, void *dst, size_t dst_cap)`
- `int noi_decode(const void *src, size_t src_len, void *dst, size_t dst_cap, noi_desc_t *out_desc)`
- `int noi_decode_crop(const void *src, size_t src_len, uint32_t cx, uint32_t cy, uint32_t cw, uint32_t ch, void *dst, size_t dst_cap)`

### 4.1 Decoder Return Codes

| Code | `noi_read_header` | `noi_decode` | `noi_decode_crop` |
| :---: | :--- | :--- | :--- |
| `0` | Success | Success | Success |
| `-1` | `NULL` argument or `src_len < 16` | From `noi_read_header` | From `noi_read_header` |
| `-2` | Invalid magic (not `"NOI1"`) | From `noi_read_header` | From `noi_read_header` |
| `-3` | Invalid `width`/`height` (`∉ 1..65535`) or `format` | From `noi_read_header` | From `noi_read_header` |
| `-4` | — | `dst == NULL` | `dst == NULL`, `cw == 0`, or `ch == 0` |
| `-5` | — | Output size overflow or `dst_cap` too small | Crop rectangle out of bounds |
| `-6` | — | Truncated directory/trailer (`src_len` too small) | Crop size overflow or `dst_cap` too small |
| `-7` | — | — | Truncated directory/trailer (`src_len` too small) |
| `-8` | — | Damaged directory offset, unknown `RGBA8` mode, or stream start `> max_tile` | Damaged directory offset, unknown `RGBA8` mode, or stream start `> max_tile` |

On any error return, `dst` contents are unspecified (tiles decoded before a `-8` failure may already have been written to `dst`), and `out_desc` in `noi_decode` is left unmodified.

---

## 5. Formal Verification (Lean 4)

Self-contained Lean 4 (`import Init` only — zero `sorry`, zero custom axioms) proofs for Centered Coset Split and $\mathrm{Mod}\text{-}2^B$ / orthogonal integer transforms are included in [`docs/lean/`](lean/README.md).
