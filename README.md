# NOI (`.noi`)

**NOI** (*No-entropy-coder / Noise-split Image*) is a minimal, zero-dependency, single-header C11 lossless image codec (`include/noi.h`, ~1,100 lines) with **zero manual SIMD**, **zero classical entropy coders** (no rANS, FSE, Huffman, Golomb-Rice, or LZ77), and **$O(1)$ arbitrary rectangular cropping**.

NOI is the ultra-lightweight sibling format to **Quincet (`.qnc`)**: intentionally kept to ~1,000 lines of pure portable C11 so the entire specification and reference implementation can be read, audited, or ported to other languages in an afternoon.

## Key Properties

- **Single-header pure C11 (`#define NOI_IMPLEMENTATION`)**: ~1,100 lines, zero external dependencies, zero manual SIMD intrinsics, thread-safe API.
- **No classical entropy coder**: Fixed orthogonal `YCoCg-3` ($\Delta = 0$) + `MED` (Median Edge Detector) with $\mathrm{Mod}\text{-}2^B$ wrap + `8 × 8` Centered Coset Split + static L1 prefix ROM (512-byte LUT).
- **$O(1)$ Random-Access Tiling**: Independent `32 × 32` tiles with a flat 32-bit directory and Inline-Solid zero-payload tiles (`noi_decode_crop` decodes arbitrary rectangles without touching unrelated tiles).
- **4 Pixel Formats & Arbitrary Dimensions**: `Gray8`, `Gray16`, `RGB8`, and `RGBA8`, supporting any dimensions from `1 × 1` to `65535 × 65535`.

## Real-Image Benchmarks (Apple Silicon M5 Max, 1 Thread)

![Lossless Image Codecs: Throughput vs. File Size (Kodak 24, 1T)](docs/assets/lossless_scatter.svg)

### Kodak PhotoCD (24 images aggregate, RGB8, 1T)

| Codec | bpp | Ratio vs PNG | 1T Enc (MB/s) | 1T Dec (MB/s) | 32×32 Crop |
| :--- | ---: | ---: | ---: | ---: | ---: |
| **NOI (Pure C11, 0 SIMD)** | **10.85** | **0.81×** | **595** | **614** | **4.75 µs** |
| Quincet *(sibling, ARM64 NEON)* | 10.67 | 0.80× | 291 | 574 | 5.06 µs |
| QOI | 13.98 | 1.04× | 659 | 896 | — |
| PNG (level 6) | 13.44 | 1.00× | 77 | 325 | — |
| WebP Lossless | 9.60 | 0.71× | 8.8 | 254 | — |
| JPEG 2000 (Reversible) | 9.57 | 0.71× | 27 | 27 | — |
| JPEG XL (`-e 1`) | 10.92 | 0.81× | 1,296 | 161 | — |
| JPEG XL (`-e 7`) | 8.58 | 0.63× | 4.1 | 25 | — |

## Quick Start

### Build & Test

```sh
make
make test
make test-san   # AddressSanitizer + UndefinedBehaviorSanitizer
```

Or with CMake:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

### CLI Usage

Supports Netpbm `PGM` (P5, 8-bit/16-bit), `PPM` (P6, RGB8), and `PAM` (P7, Gray8/Gray16/RGB8/RGBA8):

```sh
./build/noi encode input.ppm output.noi
./build/noi info   output.noi
./build/noi decode output.noi decoded.ppm
./build/noi crop   output.noi 128 64 256 256 crop.ppm
```

### C API

```c
#define NOI_IMPLEMENTATION
#include "noi.h"

noi_desc_t desc = { width, height, NOI_FMT_RGB8, 0 };
size_t cap = noi_max_compressed_size(width, height, NOI_FMT_RGB8);
uint8_t *buf = malloc(cap);
size_t len = noi_encode(pixels, &desc, buf, cap);

/* Full decode */
noi_decode(buf, len, decoded_pixels, raw_bytes, NULL);

/* O(1) arbitrary rectangular crop decode */
noi_decode_crop(buf, len, cx, cy, cw, ch, crop_pixels, crop_bytes);
```

## Documentation

- [Bitstream & Algorithm Specification (`docs/SPEC.md`)](docs/SPEC.md)
- [Real-Image Benchmarks (`docs/BENCHMARKS.md`)](docs/BENCHMARKS.md)
- [Formal Verification Proofs in Lean 4 (`docs/lean/`)](docs/lean/README.md)

## License

- Code: licensed under either of [Apache License 2.0](LICENSE-APACHE) or [MIT License](LICENSE-MIT), at your option (`SPDX-License-Identifier: Apache-2.0 OR MIT`).
- Documentation (README, specifications and other docs): dedicated to the public domain under [CC0 1.0 Universal](LICENSE-CC0).
