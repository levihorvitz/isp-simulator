"""Fixed-point ISP model: integer-only numpy, following docs/FIXED_POINT_SPEC.md.

Reads the test vector written by tools/export_test_vector.py (out/bayer.bin
and out/params.txt), so it sees exactly the same input and registers as the
C++ model will.
All pixel arithmetic is int32, the same width a hardware datapath would use.
"""
import argparse
from pathlib import Path

import imageio.v3 as iio
import numpy as np

OUT_DIR = Path("out")  # relative to the current directory

CHANNEL_OF = {"R": 0, "G": 1, "B": 2}

# Bilinear demosaic kernels, integer weights. Every output is a sum whose
# weights add up to 4, so the result is divided by 4 (a 2-bit shift).
KERNEL_G = np.array([[0, 1, 0],
                     [1, 4, 1],
                     [0, 1, 0]], dtype=np.int32)
KERNEL_RB = np.array([[1, 2, 1],
                      [2, 4, 2],
                      [1, 2, 1]], dtype=np.int32)
DEMOSAIC_SHIFT = 2


# ---------------------------------------------------------------- helpers

def load_params(path: str) -> dict:
    """Parse "key v1 v2 ..." lines; '#' starts a comment."""
    params = {}
    with open(path, encoding="ascii") as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if line:
                key, *values = line.split()
                params[key] = values
    return params


def int_param(params: dict, key: str) -> int:
    return int(params[key][0])


def int_array_param(params: dict, key: str) -> np.ndarray:
    return np.array([int(v) for v in params[key]], dtype=np.int32)


def round_shift(x: np.ndarray, bits: int) -> np.ndarray:
    """Divide by 2**bits, rounding to nearest; halves round up (toward +inf).

    >> on signed integers is an arithmetic shift, so this also works for
    negative values: it adds half, then floors.
    """
    return (x + (1 << (bits - 1))) >> bits


def cfa_phase(height: int, width: int) -> np.ndarray:
    """Position of every pixel inside the 2x2 CFA tile: 0=TL 1=TR 2=BL 3=BR."""
    rows = (np.arange(height, dtype=np.uint8) & 1)[:, None]
    cols = (np.arange(width, dtype=np.uint8) & 1)[None, :]
    return (rows << 1) | cols


def filter3x3(img: np.ndarray, kernel: np.ndarray) -> np.ndarray:
    """Integer weighted sum of each 3x3 neighborhood (symmetric kernels only).

    'reflect' padding mirrors around the edge pixel, which keeps the
    Bayer pattern phase correct at the borders.
    """
    h, w = img.shape
    padded = np.pad(img, 1, mode="reflect")
    out = np.zeros_like(img)
    for dy in range(3):
        for dx in range(3):
            weight = int(kernel[dy, dx])
            if weight != 0:
                out += weight * padded[dy:dy + h, dx:dx + w]
    return out


# ---------------------------------------------------------------- blocks

def black_level_correction(bayer: np.ndarray, phase: np.ndarray, black: np.ndarray,
                           norm_gain: np.ndarray, norm_frac_bits: int) -> np.ndarray:
    """Subtract black, then scale so that white maps to 1.0 (Q2.14).

    Negative results (noise below black) are kept, not clipped.
    """
    d = bayer.astype(np.int32) - black[phase]
    return round_shift(d * norm_gain[phase], norm_frac_bits)


def white_balance(x: np.ndarray, phase: np.ndarray, wb_gain: np.ndarray,
                  wb_frac_bits: int) -> np.ndarray:
    """Multiply every pixel by the gain of its CFA position."""
    return round_shift(x * wb_gain[phase], wb_frac_bits)


def clip_highlights(x: np.ndarray, one: int) -> np.ndarray:
    """Cap at 1.0 so saturated areas stay neutral white, not magenta."""
    return np.minimum(x, one)


def demosaic_bilinear(x: np.ndarray, channel: np.ndarray) -> np.ndarray:
    """Bayer (H x W) -> RGB (H x W x 3), integer bilinear interpolation."""
    planes = []
    for c, kernel in ((0, KERNEL_RB), (1, KERNEL_G), (2, KERNEL_RB)):
        only_c = np.where(channel == c, x, 0).astype(np.int32)
        planes.append(round_shift(filter3x3(only_c, kernel), DEMOSAIC_SHIFT))
    return np.stack(planes, axis=-1)


def color_correction(rgb: np.ndarray, ccm: np.ndarray, ccm_frac_bits: int,
                     one: int) -> np.ndarray:
    """out_c = sum_k ccm[c][k] * in_k, one rounding at the end, clamp to [0, 1.0].

    The three products are summed at full precision before the shift, so
    there is a single rounding per output instead of three.
    """
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    planes = []
    for row in ccm.reshape(3, 3):
        acc = int(row[0]) * r + int(row[1]) * g + int(row[2]) * b
        planes.append(np.clip(round_shift(acc, ccm_frac_bits), 0, one))
    return np.stack(planes, axis=-1)


def gamma_lut(x: np.ndarray, lut: np.ndarray, step_bits: int,
              out_frac_bits: int) -> np.ndarray:
    """Piecewise-linear gamma LUT, then round to 8-bit output codes.

    index = top bits of x, frac = the low `step_bits` bits.
    out = lut[i] + (lut[i+1] - lut[i]) * frac / 2**step_bits
    """
    n_segments = lut.size - 1
    idx = np.minimum(x >> step_bits, n_segments - 1)  # x == 1.0 uses the last segment
    frac = x - (idx << step_bits)
    lo = lut[idx]
    hi = lut[idx + 1]
    y = lo + round_shift((hi - lo) * frac, step_bits)
    return np.clip(round_shift(y, out_frac_bits), 0, 255).astype(np.uint8)


# ---------------------------------------------------------------- pipeline

def dump(arr: np.ndarray, filename: Path, dtype: str) -> None:
    """Write a stage output as raw little-endian binary, for bit-exact diffs."""
    arr.astype(dtype).tofile(filename)
    print(f"  dumped {filename}  min {arr.min()}  max {arr.max()}")


def main() -> None:
    parser = argparse.ArgumentParser(prog="python -m bitexact.python.isp_fixed",
                                     description=__doc__)
    parser.add_argument("--bayer", default=OUT_DIR / "bayer.bin")
    parser.add_argument("--params", default=OUT_DIR / "params.txt")
    parser.add_argument("--dump", action="store_true",
                        help="write every stage output as out/fixed_*.bin")
    args = parser.parse_args()
    OUT_DIR.mkdir(exist_ok=True)

    p = load_params(args.params)
    width, height = int_param(p, "width"), int_param(p, "height")
    one = 1 << int_param(p, "data_frac_bits")

    bayer = np.fromfile(args.bayer, dtype="<u2")
    if bayer.size != width * height:
        raise SystemExit(f"{args.bayer}: expected {width * height} pixels, got {bayer.size}")
    bayer = bayer.reshape(height, width)

    phase = cfa_phase(height, width)
    channel_of_phase = np.array([CHANNEL_OF[c] for c in p["cfa_pattern"][0]], dtype=np.uint8)
    channel = channel_of_phase[phase]

    x = black_level_correction(bayer, phase, int_array_param(p, "black_level"),
                               int_array_param(p, "norm_gain"),
                               int_param(p, "norm_frac_bits"))
    if args.dump:
        dump(x, OUT_DIR / "fixed_01_blc.bin", "<i2")

    x = clip_highlights(white_balance(x, phase, int_array_param(p, "wb_gain"),
                                      int_param(p, "wb_frac_bits")), one)
    if args.dump:
        dump(x, OUT_DIR / "fixed_02_wb.bin", "<i2")

    rgb = demosaic_bilinear(x, channel)
    if args.dump:
        dump(rgb, OUT_DIR / "fixed_03_demosaic.bin", "<i2")

    rgb = color_correction(rgb, int_array_param(p, "ccm"),
                           int_param(p, "ccm_frac_bits"), one)
    if args.dump:
        dump(rgb, OUT_DIR / "fixed_04_ccm.bin", "<i2")

    # One color plane at a time keeps the LUT's temporary arrays small.
    lut = int_array_param(p, "gamma_lut")
    step_bits, out_frac_bits = int_param(p, "gamma_step_bits"), int_param(p, "gamma_out_frac_bits")
    out = np.stack([gamma_lut(rgb[..., c], lut, step_bits, out_frac_bits) for c in range(3)],
                   axis=-1)
    if args.dump:
        dump(out, OUT_DIR / "fixed_05_gamma.bin", "u1")

    iio.imwrite(OUT_DIR / "fixed_05_srgb.png", out)
    print(f"done: {OUT_DIR / 'fixed_05_srgb.png'}")


if __name__ == "__main__":
    main()
