#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
cd build

run_writer() {
  local output=${!#}
  : > "$output"
  ./noi "$@" > /dev/null
}

check_info() {
  local file=$1 size=$2 dimensions=$3 format=$4
  ./noi info "$file" > cli-info
  printf 'File      : %s (%s)\nDimensions: %s\nFormat    : %s\n' \
    "$file" "$size" "$dimensions" "$format" | cmp - cli-info
}

pam_header() {
  printf 'P7\n# hi\nWIDTH %s\nHEIGHT 1\nDEPTH %s\nMAXVAL %s\nTUPLTYPE %s\nENDHDR\n' "$@"
}

canonical_image() {
  local format=$1 width=$2 raster=$3
  case "$format" in
    Gray8)  printf 'P5\n%s 1\n255\n' "$width" ;;
    Gray16) printf 'P5\n%s 1\n65535\n' "$width" ;;
    RGB8)   printf 'P6\n%s 1\n255\n' "$width" ;;
    RGBA8)  printf 'P7\nWIDTH %s\nHEIGHT 1\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n' "$width" ;;
  esac
  printf '%b' "$raster"
}

test_variant() {
  local magic=$1 format=$2 name="cli-$1-$2"
  local depth maxval=255 tuple raster middle bytes bits=8
  case "$format" in
    Gray8)
      depth=1 tuple=GRAYSCALE bytes=54
      raster='\x23\x0a\x20\xff'
      middle='\x0a\x20'
      ;;
    Gray16)
      depth=1 tuple=GRAYSCALE bytes=62 bits=16 maxval=65535
      raster='\x00\x00\x12\x34\x80\x00\xff\xff'
      middle='\x12\x34\x80\x00'
      ;;
    RGB8)
      depth=3 tuple=RGB bytes=56
      raster='\x00\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b'
      middle='\x03\x04\x05\x06\x07\x08'
      ;;
    RGBA8)
      depth=4 tuple=RGB_ALPHA bytes=64
      raster='\x0b\x16\x21\x00\x0b\x16\x21\x80\x0b\x16\x21\xff\x0b\x16\x21\x00'
      middle='\x0b\x16\x21\x80\x0b\x16\x21\xff'
      ;;
  esac
  {
    case "$magic" in
      P5) printf 'P5\n4 1\n%s\n' "$maxval" ;;
      P6) printf 'P6\n# hi\n 4# width\n1\n255\n' ;;
      P7) pam_header 4 "$depth" "$maxval" "$tuple" ;;
    esac
    printf '%b' "$raster"
  } > "$name.pnm"
  run_writer encode "$name.pnm" "$name.noi"
  check_info "$name.noi" "$bytes bytes, $((bytes * 2)).0000 bpp" '4x1 (1x1 tiles)' \
    "$format (${depth}ch $bits-bit)"
  run_writer decode "$name.noi" "$name.full"
  canonical_image "$format" 4 "$raster" | cmp - "$name.full"
  run_writer crop "$name.noi" 1 0 2 1 "$name.crop"
  canonical_image "$format" 2 "$middle" | cmp - "$name.crop"
}

test_gray16_order() {
  printf 'P5\n1 1\n65535\n\x12\x34' > cli-solid.pgm
  run_writer encode cli-solid.pgm cli-solid.noi
  local sample
  sample=$(od -An -j 16 -N 2 -tu2 cli-solid.noi)
  ((sample == 0x1234)) || { printf 'FAIL Gray16 sample: %s\n' "$sample" >&2; exit 1; }
}

rgb_image() {
  local x0=$1 y0=$2 w=$3 h=$4 x y rgb
  printf 'P6\n%s %s\n255\n' "$w" "$h"
  for ((y = y0; y < y0 + h; y++)); do
    for ((x = x0; x < x0 + w; x++)); do
      printf -v rgb '\\%03o\\%03o\\%03o' \
        "$(((x * 7 + y * 3) & 255))" "$(((x * 5 ^ y * 11) & 255))" "$(((x + y * 13) & 255))"
      printf '%b' "$rgb"
    done
  done
}

test_rgb8() {
  rgb_image 0 0 73 51 > cli-rgb.ppm
  run_writer encode cli-rgb.ppm cli-rgb.noi
  check_info cli-rgb.noi '7295 bytes, 15.6755 bpp' '73x51 (3x2 tiles)' 'RGB8 (3ch 8-bit)'
  run_writer decode cli-rgb.noi cli-full.ppm
  cmp cli-rgb.ppm cli-full.ppm
  run_writer crop cli-rgb.noi 13 17 41 29 cli-crop.ppm
  rgb_image 13 17 41 29 | cmp - cli-crop.ppm
}

expect_error() {
  local message=$1 status=0
  shift
  ./noi "$@" > cli-stdout 2> cli-stderr || status=$?
  if [[ $status != 1 || -s cli-stdout || -e cli-unexpected ]] ||
      ! printf '%s\n' "$message" | cmp -s - cli-stderr; then
    printf 'FAIL noi %s (exit %s)\nexpected: %s\nstderr: %s\nstdout: %s\n' \
      "$*" "$status" "$message" "$(<cli-stderr)" "$(<cli-stdout)" >&2
    exit 1
  fi
}

test_usage() {
  local usage='NOI (.noi) Lossless Image Codec CLI
Usage:
  noi encode <in.pgm|ppm|pam> <out.noi>
  noi decode <in.noi> <out.pgm|ppm|pam>
  noi crop   <in.noi> <cx> <cy> <cw> <ch> <out.pgm|ppm|pam>
  noi info   <in.noi>'
  expect_error "$usage"
  expect_error "$usage" unknown a
  expect_error "$usage" encode a
  expect_error "$usage" decode a
  expect_error "$usage" crop a
  expect_error "$usage" info a extra
}

test_file_errors() {
  local input message
  : > cli-empty
  for input in cli-missing cli-empty; do
    expect_error "error: failed to load '$input'" encode "$input" cli-unexpected
    if [[ $input == cli-missing ]]; then
      message="error: failed to read '$input'"
    else
      message="error: invalid .noi file '$input'"
    fi
    expect_error "$message" info "$input"
    expect_error "$message" decode "$input" cli-unexpected
    expect_error "$message" crop "$input" 0 0 1 1 cli-unexpected
  done
  message="error: failed to write 'cli-missing/out'"
  expect_error "$message" encode cli-rgb.ppm cli-missing/out
  expect_error "$message" decode cli-rgb.noi cli-missing/out
  expect_error "$message" crop cli-rgb.noi 0 0 1 1 cli-missing/out
}

reject_input() {
  printf '%b' "$2" > "cli-$1.pnm"
  expect_error "error: failed to load 'cli-$1.pnm'" encode "cli-$1.pnm" cli-unexpected
}

test_rejected_formats() {
  reject_input ascii 'P2\n1 1\n255\n42\n'
  reject_input rgb16 'P6\n1 1\n65535\n\x00\x01\x02\x03\x04\x05'
  reject_input depth2 "$(pam_header 1 2 255 GRAYSCALE_ALPHA)\n\x00\x01"
  reject_input pam-rgb16 "$(pam_header 1 3 65535 RGB)\n\x00\x01\x02\x03\x04\x05"
  reject_input pam-rgba16 "$(pam_header 1 4 65535 RGB_ALPHA)\n\x00\x01\x02\x03\x04\x05\x06\x07"
  reject_input zero-width 'P5\n0 1\n255\n'
  reject_input zero-height 'P5\n1 0\n255\n'
  local samples
  printf -v samples '%65536s' ''
  reject_input wide "P5\n65536 1\n255\n$samples"
  reject_input tall "P5\n1 65536\n255\n$samples"
  reject_input no-width 'P5\n'
  reject_input no-height 'P5\n1\n'
  reject_input no-maxval 'P5\n1 1\n'
  reject_input no-pixel 'P5\n1 1\n255\n'
}

test_crop_errors() {
  local invalid='error: crop arguments must be non-negative integers'
  local bounds='error: crop out of bounds'
  expect_error "$invalid" crop cli-rgb.noi x 0 1 1 cli-unexpected
  expect_error "$invalid" crop cli-rgb.noi 0 0 1garbage 1 cli-unexpected
  expect_error "$invalid" crop cli-rgb.noi -1 0 1 1 cli-unexpected
  expect_error "$invalid" crop cli-rgb.noi 0 -1 1 1 cli-unexpected
  expect_error "$invalid" crop cli-rgb.noi 0 0 1 4294967296 cli-unexpected
  expect_error "$bounds" crop cli-rgb.noi 0 0 0 1 cli-unexpected
  expect_error "$bounds" crop cli-rgb.noi 0 0 1 0 cli-unexpected
  expect_error "$bounds" crop cli-rgb.noi 72 0 2 1 cli-unexpected
  expect_error "$bounds" crop cli-rgb.noi 0 50 1 2 cli-unexpected
  expect_error "$bounds" crop cli-rgb.noi 2147483647 0 1 1 cli-unexpected
  expect_error "$bounds" crop cli-rgb.noi 0 2147483647 1 1 cli-unexpected
  expect_error "$bounds" crop cli-rgb.noi 4294967295 0 1 1 cli-unexpected
  expect_error "$bounds" crop cli-rgb.noi 0 4294967295 1 1 cli-unexpected
}

test_variant P5 Gray8
test_variant P5 Gray16
test_variant P6 RGB8
test_variant P7 Gray8
test_variant P7 Gray16
test_variant P7 RGB8
test_variant P7 RGBA8
test_gray16_order
test_rgb8
test_usage
test_file_errors
test_rejected_formats
test_crop_errors
printf 'PASS: CLI tests\n'
