"""Export a test vector for the fixed-point models (Python and C++) to out/.

bayer.bin   raw sensor values: uint16, little-endian, row-major,
            black level still included (what the ISP receives).
params.txt  register values as integers, one "key value..." per line.
            Per-pixel parameters are listed by CFA position: TL TR BL BR.

All float -> integer conversions happen here, as a camera driver or tuning
tool would do. The fixed-point models only ever see integers.
See docs/FIXED_POINT_SPEC.md for the meaning of every register.
"""
import sys

import numpy as np

from algorithm.isp_float import OUT_DIR, ccm_from_xyz_matrix, srgb_gamma
from algorithm.raw_loader import load_raw

DATA_FRAC_BITS = 14       # internal pixel format: 1.0 = 16384
NORM_FRAC_BITS = 15       # black level normalization gain
WB_FRAC_BITS = 10         # 1024 = 1.0, the same scale the camera uses
CCM_FRAC_BITS = 12        # 4096 = 1.0
GAMMA_STEP_BITS = 6       # gamma LUT point every 64 input codes -> 256 segments
GAMMA_OUT_FRAC_BITS = 8   # gamma LUT holds 8-bit output codes x 256


def to_fixed(values: np.ndarray, frac_bits: int) -> np.ndarray:
    """Round real values to integers with `frac_bits` fractional bits."""
    scaled = np.asarray(values, dtype=np.float64) * (1 << frac_bits)
    return np.round(scaled).astype(np.int64)


def quantize_ccm(ccm: np.ndarray, frac_bits: int) -> np.ndarray:
    """Quantize the CCM, then adjust each diagonal so every row sums to 1.0.

    Rounding each coefficient separately can leave a row summing to, say,
    4095 instead of 4096, which would tint white. Putting the rounding error
    into the diagonal keeps white exactly white.
    """
    q = to_fixed(ccm, frac_bits)
    one = 1 << frac_bits
    for i in range(3):
        q[i, i] += one - q[i].sum()
    return q


def normalization_gains(black: np.ndarray, white_level: int) -> np.ndarray:
    """Gain that maps (white_level - black) to 1.0 in the internal format."""
    one = 1 << DATA_FRAC_BITS
    return to_fixed(one / (white_level - black), NORM_FRAC_BITS)


def gamma_lut() -> np.ndarray:
    """sRGB gamma sampled at every 2**GAMMA_STEP_BITS input codes, endpoints included."""
    one = 1 << DATA_FRAC_BITS
    n_segments = one >> GAMMA_STEP_BITS
    x = np.arange(n_segments + 1) / n_segments
    return to_fixed(srgb_gamma(x) * 255.0, GAMMA_OUT_FRAC_BITS)


def join_ints(values: np.ndarray) -> str:
    return " ".join(str(int(v)) for v in np.ravel(values))


def main(path: str) -> None:
    data = load_raw(path)
    height, width = data.bayer.shape
    phase_idx = data.color_idx[:2, :2].flatten()  # color index at TL, TR, BL, BR
    cfa = "".join("RGBG"[i] for i in phase_idx)

    black = np.round(data.black_per_channel[phase_idx]).astype(np.int64)
    norm = normalization_gains(black, data.white_level)
    wb = to_fixed(data.wb_gains[phase_idx], WB_FRAC_BITS)
    ccm = quantize_ccm(ccm_from_xyz_matrix(data.xyz_to_cam), CCM_FRAC_BITS)
    lut = gamma_lut()

    OUT_DIR.mkdir(exist_ok=True)
    data.bayer.astype("<u2").tofile(OUT_DIR / "bayer.bin")

    lines = [
        "# ISP test vector parameters (integers only). See FIXED_POINT_SPEC.md.",
        f"width {width}",
        f"height {height}",
        f"cfa_pattern {cfa}",
        f"data_frac_bits {DATA_FRAC_BITS}",
        f"black_level {join_ints(black)}",
        f"norm_frac_bits {NORM_FRAC_BITS}",
        f"norm_gain {join_ints(norm)}",
        f"wb_frac_bits {WB_FRAC_BITS}",
        f"wb_gain {join_ints(wb)}",
        f"ccm_frac_bits {CCM_FRAC_BITS}",
        f"ccm {join_ints(ccm)}",
        f"gamma_step_bits {GAMMA_STEP_BITS}",
        f"gamma_out_frac_bits {GAMMA_OUT_FRAC_BITS}",
        f"gamma_lut {join_ints(lut)}",
    ]
    with open(OUT_DIR / "params.txt", "w", encoding="ascii") as f:
        f.write("\n".join(lines) + "\n")

    for line in lines:
        print(line if not line.startswith("gamma_lut ") else
              f"gamma_lut ({lut.size} entries) {join_ints(lut[:4])} ... {join_ints(lut[-2:])}")
    print(f"wrote bayer.bin ({data.bayer.nbytes:,} bytes) and params.txt to {OUT_DIR}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: python -m tools.export_test_vector <file.CR3>")
    main(sys.argv[1])
