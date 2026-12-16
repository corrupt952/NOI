# NOI (`.noi`) Benchmarks

> **License**: This documentation is dedicated to the public domain under [CC0 1.0 Universal](../LICENSE-CC0). The codec implementation is dual-licensed under [Apache-2.0](../LICENSE-APACHE) OR [MIT](../LICENSE-MIT).

All measurements below are **single-threaded (1T)** in-memory benchmarks on **Apple Silicon (Apple M5 Max, macOS ARM64)**, verifying bit-exact lossless round-trip recovery (`memcmp == 0`) on every image. Throughput is reported in uncompressed MB/s ($1024^2$ bytes/s).

![Lossless Image Codecs: Throughput vs. File Size (Kodak 24, 1T)](assets/lossless_scatter.svg)

---

## 1. Kodak PhotoCD (24-Image Aggregate, RGB8, 1T)

| Codec | bpp | Ratio vs PNG-L6 | 1T Enc (MB/s) | 1T Dec (MB/s) | 32×32 Crop |
| :--- | ---: | ---: | ---: | ---: | ---: |
| **NOI (Pure C11, 0 SIMD)** | **10.85** | **0.81×** | **595** | **614** | **4.75 µs** |
| Quincet *(sibling, ARM64 NEON)* | 10.67 | 0.80× | 291 | 574 | 5.06 µs |
| QOI | 13.98 | 1.04× | 659 | 896 | — |
| PNG (level 6) | 13.44 | 1.00× | 77 | 325 | — |
| WebP Lossless | 9.60 | 0.71× | 8.8 | 254 | — |
| JPEG 2000 (Reversible) | 9.57 | 0.71× | 27 | 27 | — |
| JPEG XL (`-e 1`) | 10.92 | 0.81× | 1,296 | 161 | — |
| JPEG XL (`-e 7`) | 8.58 | 0.63× | 4.1 | 25 | — |

### Design Trade-Off Overview

- **NOI (`.noi`)**: Targets minimal single-header pure-C simplicity (~1,100 lines, zero manual SIMD) while offering balanced compression (`10.85 bpp` on Kodak 24), high single-threaded encode/decode throughput (`595 / 614 MB/s`), and $O(1)$ `32 × 32` cropping (`4.75 µs`).
- **Quincet (`.qnc`)**: Adds SIMD paths (NEON/AVX2), multi-level quincunx lifting, and palette/Row-XOR UI modes for higher compression on both photos and pixel-art/UI.
- **QOI**: Optimizes for the smallest possible specification and high raw throughput (`659 / 896 MB/s`).
- **JPEG XL / WebP Lossless / JPEG 2000 / PNG**: Cover maximum compression ratio (`8.58–9.60 bpp`), very fast encoding (`JXL -e 1`), and universal ecosystem compatibility (`PNG`).

---

## 2. Diverse Real Images (Full Original Dimensions, Apple M5 Max, 1T)

| Image (Dimensions, Format) | NOI bpp | Ratio vs PNG-L6 | 1T Enc / Dec (MB/s) | 32×32 Crop |
| :--- | ---: | ---: | ---: | ---: |
| `DIV2K_0801` (`2040×1356`, RGB8) | 10.87 | 0.80× | 600 / 649 | 4.55 µs |
| `Web_apple` (`1313×4755`, RGB8) | 2.06 | 0.90× | 1,373 / 1,755 | 1.74 µs |
| `Icon_address_book` (`512×512`, RGBA8) | 3.22 | 1.45× | 1,131 / 1,268 | 3.06 µs |

> Note: On flat/indexed pixel-art (such as `Game_Xjump`), NOI does not include a palette or Row-XOR mode by design (`12.33 bpp`); for UI/pixel-art-heavy workloads, consider **Quincet (`.qnc`)** or **PNG**.

---

## 3. Reproducing Locally

```sh
make && make test
make test-san
```
