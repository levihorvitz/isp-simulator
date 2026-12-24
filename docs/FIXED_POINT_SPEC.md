# Fixed-point ISP specification

This file defines every arithmetic step of the fixed-point pipeline. Both
fixed-point models (`bitexact/python/isp_fixed.py` and the C++ model) implement exactly this,
so their outputs must be identical bit for bit. The float model
(`algorithm/isp_float.py`) implements the same algorithm without rounding, and is
expected to differ by at most a few output codes.

## Conventions

- Notation `Qm.n`: m integer bits (sign included), n fractional bits.
- Internal pixel format: **Q2.14 in int16 storage**, 1.0 = 16384.
  Range [-2.0, 2.0); in practice values stay in about [-0.01, 1.0].
- All arithmetic is done in **int32**. Worst-case products are listed per
  block and all fit in int32.
- `round_shift(x, n) = (x + 2^(n-1)) >> n` with an **arithmetic** right shift:
  round to nearest, halves toward +infinity, also for negative x.
  (C++: `>>` on a negative signed value is arithmetic by definition since
  C++20, and on all mainstream compilers before that.)
- Never use `/` for these divisions: integer `/` rounds toward zero, which
  differs from `>>` for negative values.
- CFA position of pixel (y, x): `phase = ((y & 1) << 1) | (x & 1)`
  (0 = TL, 1 = TR, 2 = BL, 3 = BR). Per-pixel registers are indexed by phase.

## Inputs (test vector)

`bayer.bin` and `params.txt` are written to `out/`.

| File / key | Meaning |
|---|---|
| `bayer.bin` | uint16 little-endian, row-major, height x width, black level included |
| `width`, `height` | image size (both even) |
| `cfa_pattern` | color at TL TR BL BR, e.g. `RGGB` |
| `data_frac_bits` | 14: internal format Q2.14 |
| `black_level[4]` | sensor black level per phase |
| `norm_gain[4]`, `norm_frac_bits` | unsigned gain with 15 fractional bits (UQ1.15), maps (white - black) to 1.0 |
| `wb_gain[4]`, `wb_frac_bits` | unsigned white balance gain per phase, 10 fractional bits (1024 = 1.0) |
| `ccm[9]`, `ccm_frac_bits` | signed color matrix, 12 fractional bits, row-major; every row sums to exactly 4096 |
| `gamma_lut[257]`, `gamma_step_bits`, `gamma_out_frac_bits` | gamma LUT, see block 5 |

## Block 1: black level correction and normalization

```
d   = in - black_level[phase]                       range about [-512, 15872]
out = round_shift(d * norm_gain[phase], 15)         Q2.14, about [-0.03, 1.0]
```
Worst-case product: 15872 x 33827 = 5.4e8 < 2^31. No clipping: small negative
values (noise around black) are kept so that dark-area averages stay correct.

## Block 2: white balance and highlight clipping

```
out = round_shift(in * wb_gain[phase], 10)
out = min(out, 16384)                               clip highlights to 1.0
```
Worst-case product: 16384 x 1869 = 3.1e7. The upper clip keeps saturated
areas neutral white instead of magenta. Negative values are kept.

## Block 3: bilinear demosaic

For each output color c, take a plane that holds the Bayer value where the
pixel's color is c and 0 elsewhere, and apply a 3x3 integer kernel:

```
G:    0 1 0        R, B:  1 2 1
      1 4 1               2 4 2
      0 1 0               1 2 1

out_c = round_shift(sum(weight * plane_c), 2)
```
Every output's weights sum to 4, so the shift by 2 divides by 4. Existing
samples pass through unchanged. Borders: mirror padding around the edge pixel
(numpy `reflect`: index -1 reads index 1), which keeps the CFA phase.

## Block 4: color correction matrix

```
acc_c = ccm[c][0]*R + ccm[c][1]*G + ccm[c][2]*B     full precision, one sum
out_c = clamp(round_shift(acc_c, 12), 0, 16384)
```
One rounding per output, after the sum (not one per product). |acc| is
bounded by 3 x 16384 x 6903 = 3.4e8 < 2^31. Clamping here also protects the
gamma LUT index.

## Block 5: gamma (sRGB) via interpolated LUT

The LUT has 257 entries: sRGB gamma sampled every 64 input codes
(step_bits = 6, 256 segments), stored as 8-bit output codes x 256 (Q.8).

```
i    = min(in >> 6, 255)                            in = 16384 uses the last segment
frac = in - (i << 6)                                0..64
y    = lut[i] + round_shift((lut[i+1] - lut[i]) * frac, 6)
out  = clamp(round_shift(y, 8), 0, 255)             uint8
```
Each color plane uses the same LUT.

## Stage dumps (`--dump`)

Written to `out/`.

| File | Content | Type |
|---|---|---|
| `fixed_01_blc.bin` | block 1 output, H x W | int16 |
| `fixed_02_wb.bin` | block 2 output, H x W | int16 |
| `fixed_03_demosaic.bin` | block 3 output, H x W x 3 | int16 |
| `fixed_04_ccm.bin` | block 4 output, H x W x 3 | int16 |
| `fixed_05_srgb.bin` | block 5 output, H x W x 3 | uint8 |

All little-endian, row-major, RGB interleaved. Compare with `tools/compare.py`.

## Expected difference from the float reference

Sources of difference, in order of size:
1. Rounding after every block (float rounds only once, at the 8-bit output).
2. Gamma LUT interpolation: at most 1 output code, only in deep shadows
   (76 of 16385 input codes, tested exhaustively).
3. Quantized coefficients (WB, normalization, CCM).

On a synthetic full-size test image: 96% of output values identical, the
rest differ by exactly 1 code, none by 2 or more.
