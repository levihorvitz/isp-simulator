# Fixed-point ISP specification

This file defines every arithmetic step of the fixed-point pipeline. Both
fixed-point models (`bitexact/python/isp_fixed.py` and the C++ model in
`bitexact/cpp/`) implement exactly this, so their outputs must be identical
bit for bit. The float model (`algorithm/isp_float.py`) implements the same
algorithm without rounding, and is expected to differ by a few output codes.

## Conventions

- Notation `Qm.n`: m integer bits (sign included), n fractional bits.
  `Q.n`: an unsigned value with n fractional bits.
- Internal pixel format (blocks 1-7): **Q2.14 in int16 storage**, 1.0 = 16384.
  Range [-2.0, 2.0); in practice values stay in about [-0.03, 1.4].
- From block 8 on, pixels are **8-bit codes** (0..255).
- All arithmetic is done in **int32**. Worst-case products are listed per
  block and all fit in int32.
- `round_shift(x, n) = (x + 2^(n-1)) >> n` with an **arithmetic** right shift:
  round to nearest, halves toward +infinity, also for negative x.
  (C++: `>>` on a negative signed value is arithmetic by definition since
  C++20, and on all mainstream compilers before that.)
- Never use `/` for these divisions: integer `/` rounds toward zero, which
  differs from `>>` for negative values. Where a block needs a division by a
  variable, it multiplies by a reciprocal from a table instead, as hardware does.
- CFA position of pixel (y, x): `phase = ((y & 1) << 1) | (x & 1)`
  (0 = TL, 1 = TR, 2 = BL, 3 = BR). Per-pixel registers are indexed by phase.
- Borders: every neighborhood block uses mirror padding around the edge pixel
  (numpy `reflect`: index -1 reads index 1, -2 reads 2, n reads n - 2). The
  mirrored index has the same parity, so in the Bayer domain the mirrored
  neighbor is still the same color.
- Same-color neighbors (Bayer domain): the 8 pixels at offsets
  (dx, dy) in {-2, 0, 2}^2 except (0, 0).

## Pipeline

| Stage | Block | Domain | Output |
|---|---|---|---|
| 1 | black level correction + normalization | Bayer | Q2.14 |
| 2 | defect pixel correction | Bayer | Q2.14 |
| 3 | Bayer denoise | Bayer | Q2.14 |
| 4 | lens shading correction | Bayer | Q2.14 |
| 5 | white balance + highlight clipping | Bayer | Q2.14 |
| 6 | demosaic (bilinear) | RGB | Q2.14 |
| 7 | color correction matrix | RGB | Q2.14, [0, 1.0] |
| 8 | gamma (sRGB) | RGB | 8-bit |
| 9 | color space conversion | YCbCr 4:4:4 | 8-bit |
| 10 | sharpening (Y only) | YCbCr 4:4:4 | 8-bit |
| 11 | chroma subsampling | YCbCr 4:2:0, NV12 | 8-bit |

## Inputs (test vector)

`bayer.bin` and `params.txt` are written to `out/` by
`tools/export_test_vector.py`.

| File / key | Meaning |
|---|---|
| `bayer.bin` | uint16 little-endian, row-major, height x width, black level included |
| `width`, `height` | image size (both even) |
| `cfa_pattern` | color at TL TR BL BR, e.g. `RGGB` |
| `data_frac_bits` | 14: internal format Q2.14 |
| `black_level[4]` | sensor black level per phase |
| `norm_gain[4]`, `norm_frac_bits` | unsigned gain with 15 fractional bits (UQ1.15), maps (white - black) to 1.0 |
| `dpc_threshold` | Q2.14, block 2 |
| `denoise_threshold` | Q2.14, block 3 |
| `denoise_strength` | Q.8 (256 = 1.0), 0..256, block 3 |
| `lsc_cell_bits` | grid nodes are 2^cell_bits pixels apart, 1..9, block 4 |
| `lsc_grid_width`, `lsc_grid_height` | grid nodes: `((width - 1) >> cell_bits) + 2` by `((height - 1) >> cell_bits) + 2` |
| `lsc_gain[4 x grid_height x grid_width]` | Q.10 gains, 0..2047 (below 2.0); one grid per phase, each row-major |
| `wb_gain[4]`, `wb_frac_bits` | unsigned white balance gain per phase, 10 fractional bits (1024 = 1.0) |
| `ccm[9]`, `ccm_frac_bits` | signed color matrix, 12 fractional bits, row-major; every row sums to exactly 4096 |
| `gamma_lut[257]`, `gamma_step_bits`, `gamma_out_frac_bits` | gamma LUT, see block 8 |
| `csc_coeff[9]` | signed RGB -> YCbCr matrix, Q.12, rows Y Cb Cr; the Y row sums to 4096, the Cb and Cr rows to 0 |
| `csc_offset[3]` | added after the matrix, 8-bit codes: 0 128 128 |
| `sharpen_amount` | Q.8 (256 = 1.0), block 10 |
| `sharpen_coring` | 8-bit codes, block 10 |

## Block 1: black level correction and normalization

```
d   = in - black_level[phase]                       range about [-512, 15872]
out = round_shift(d * norm_gain[phase], 15)         Q2.14, about [-0.03, 1.0]
```
Worst-case product: 15872 x 33827 = 5.4e8 < 2^31. No clipping: small negative
values (noise around black) are kept so that dark-area averages stay correct.

## Block 2: defect pixel correction

```
lo, hi = min and max of the 8 same-color neighbors
out = hi    if in > hi + dpc_threshold              hot pixel
out = lo    if in < lo - dpc_threshold              dead pixel
out = in    otherwise
```
A defect is a pixel that stands out of the range of all its same-color
neighbors. Clamping it to that range, rather than replacing it by an average,
leaves fine detail (where the pixel is inside the range) untouched.

## Block 3: Bayer denoise (sigma filter)

```
total, count = in, 1
for each same-color neighbor n:
    if |n - in| <= denoise_threshold:  total += n,  count += 1
avg = round_shift(total * reciprocal[count], 12)
out = in + round_shift((avg - in) * denoise_strength, 8)
```
`reciprocal[1..9] = 4096 2048 1365 1024 819 683 585 512 455` (round(4096 / count)).
Only neighbors close to the center are averaged, so edges, where neighbors
differ a lot, are not blurred. Worst case: 9 x 32768 x 4096 = 1.2e9 < 2^31.

## Block 4: lens shading correction

With S = 2^cell_bits and g = the gain grid of the pixel's phase:
```
cx, fx = x >> cell_bits, x & (S - 1)               node column, position in the cell
cy, fy = y >> cell_bits, y & (S - 1)
top    = g[cy][cx] * (S - fx) + g[cy][cx+1] * fx
bottom = g[cy+1][cx] * (S - fx) + g[cy+1][cx+1] * fx
gain   = round_shift(top * (S - fy) + bottom * fy, 2 * cell_bits)      Q.10
out    = round_shift(in * gain, 10)
```
Power-of-two cells make the interpolation weights shifts, not divisions. The
grid has one node past the last pixel, so `cx + 1` and `cy + 1` always exist.
Worst case: 2047 x 512 x 512 = 5.4e8 and 16384 x 2047 = 3.4e7 < 2^31; with
gains below 2.0 the output stays below 32767 (int16).

The exported grid comes from a radial model (gain 1.0 at the center, 1.4 at
the corners), the same for every phase. A camera gets one grid per color from
per-module calibration; the block and register format are the same.

## Block 5: white balance and highlight clipping

```
out = round_shift(in * wb_gain[phase], 10)
out = min(out, 16384)                               clip highlights to 1.0
```
Worst-case product: 32767 x 1869 = 6.1e7. The upper clip keeps saturated
areas neutral white instead of magenta. Negative values are kept.

## Block 6: bilinear demosaic

For each output color c, take a plane that holds the Bayer value where the
pixel's color is c and 0 elsewhere, and apply a 3x3 integer kernel:

```
G:    0 1 0        R, B:  1 2 1
      1 4 1               2 4 2
      0 1 0               1 2 1

out_c = round_shift(sum(weight * plane_c), 2)
```
Every output's weights sum to 4, so the shift by 2 divides by 4. Existing
samples pass through unchanged.

## Block 7: color correction matrix

```
acc_c = ccm[c][0]*R + ccm[c][1]*G + ccm[c][2]*B     full precision, one sum
out_c = clamp(round_shift(acc_c, 12), 0, 16384)
```
One rounding per output, after the sum (not one per product). |acc| is
bounded by 3 x 16384 x 6903 = 3.4e8 < 2^31. Clamping here also protects the
gamma LUT index.

## Block 8: gamma (sRGB) via interpolated LUT

The LUT has 257 entries: sRGB gamma sampled every 64 input codes
(step_bits = 6, 256 segments), stored as 8-bit output codes x 256 (Q.8).

```
i    = min(in >> 6, 255)                            in = 16384 uses the last segment
frac = in - (i << 6)                                0..64
y    = lut[i] + round_shift((lut[i+1] - lut[i]) * frac, 6)
out  = clamp(round_shift(y, 8), 0, 255)             8-bit
```
Each color plane uses the same LUT.

## Block 9: color space conversion (RGB -> YCbCr)

```
acc_c = csc_coeff[c][0]*R + csc_coeff[c][1]*G + csc_coeff[c][2]*B
out_c = clamp(round_shift(acc_c, 12) + csc_offset[c], 0, 255)
```
The exported matrix is ITU-R BT.601 full range (the JPEG / JFIF definition).
Its rows are quantized so that gray stays gray: the Y row sums to exactly
4096 and the Cb, Cr rows to exactly 0 (the rounding error goes into each
row's largest coefficient).

## Block 10: sharpening (unsharp mask on Y)

```
blur   = round_shift(sum(kernel * Y over the 3x3 window), 4)     kernel 1 2 1 / 2 4 2 / 1 2 1
detail = Y - blur
detail = 0  if |detail| <= sharpen_coring           noise is not amplified
out_Y  = clamp(Y + round_shift(detail * sharpen_amount, 8), 0, 255)
```
Cb and Cr pass through unchanged: sharpening chroma would add color fringes.

## Block 11: chroma subsampling (4:2:0, NV12)

```
rows 0 .. H-1:                Y, unchanged
row H + i, column 2j:         Cb = round_shift(Cb sum over the 2x2 block at (2j, 2i), 2)
row H + i, column 2j + 1:     Cr = the same for Cr
```
The output is one 8-bit plane of W x (H * 3 / 2): NV12, the semi-planar
format camera ISPs commonly write to memory. Each chroma sample is the
average of its 2x2 block (centered siting).

## Stage dumps (`--dump`)

Written to `out/` as `fixed_<NN>_<stage>.bin` by the Python model and
`cpp_<NN>_<stage>.bin` by the C++ model.

| Stage | Name | Content | Type |
|---|---|---|---|
| 01 | `blc` | H x W | int16 |
| 02 | `dpc` | H x W | int16 |
| 03 | `denoise` | H x W | int16 |
| 04 | `lsc` | H x W | int16 |
| 05 | `wb` | H x W | int16 |
| 06 | `demosaic` | H x W x 3 | int16 |
| 07 | `ccm` | H x W x 3 | int16 |
| 08 | `gamma` | H x W x 3 | uint8 |
| 09 | `csc` | H x W x 3 | uint8 |
| 10 | `sharpen` | H x W x 3 | uint8 |
| 11 | `chroma_subsample` | NV12: (H * 3 / 2) x W | uint8 |

All little-endian, row-major, channels interleaved. Compare with
`tools/compare.py` (`--dtype u1` for the uint8 stages).

## Expected difference from the float model

Sources of difference, in order of size:
1. Threshold decisions (blocks 2, 3, 10). A neighbor whose difference from
   the center is within rounding of a threshold can be counted by one model
   and not by the other. Each such pixel can differ by several codes; they
   are rare.
2. Rounding after every block (float rounds only once, at the 8-bit output),
   and the 8-bit input of blocks 9-11 (the float model works on the
   unrounded gamma output). Sharpening amplifies these 1-code differences.
3. Gamma LUT interpolation: at most 1 output code, only in deep shadows
   (76 of 16385 input codes, tested exhaustively).
4. Quantized coefficients (normalization, LSC, WB, CCM, CSC).

On a synthetic full-size test frame (6022 x 4024, with noise, vignetting and
defect pixels):

| Output | Identical | Differ by 1 | Differ by 2 or more | Max |
|---|---|---|---|---|
| stage 8, sRGB | 96.4 % | 3.5 % | 0.05 % | 23 |
| stage 11, NV12 | 81.5 % | 17.8 % | 0.7 % | 11 |

With the denoise strength set to 0, the stage 8 maximum drops to 2 codes,
which confirms that the larger differences come from the threshold decisions.
