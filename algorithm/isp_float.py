"""Floating-point algorithm model of the ISP (numpy). Each pipeline block is one function."""
import sys
from pathlib import Path

import imageio.v3 as iio
import numpy as np

from algorithm.raw_loader import load_raw

OUT_DIR = Path("out")  # relative to the current directory

# Bilinear demosaic kernels. Applied to a channel that is zero where that
# color was not sampled: existing samples pass through, holes get the
# average of their nearest same-color neighbors.
KERNEL_G = np.array([[0, 1, 0],
                     [1, 4, 1],
                     [0, 1, 0]], dtype=np.float32) / 4
KERNEL_RB = np.array([[1, 2, 1],
                      [2, 4, 2],
                      [1, 2, 1]], dtype=np.float32) / 4

# Linear sRGB (D65) -> CIE XYZ, as used by dcraw/LibRaw.
SRGB_TO_XYZ = np.array([[0.412453, 0.357580, 0.180423],
                        [0.212671, 0.715160, 0.072169],
                        [0.019334, 0.119193, 0.950227]])

# RGB -> YCbCr, ITU-R BT.601 full range (the JPEG / JFIF definition).
# Rows: Y, Cb, Cr. Input and output in 8-bit code units (0..255).
RGB_TO_YCBCR = np.array([[0.299, 0.587, 0.114],
                         [-0.168736, -0.331264, 0.5],
                         [0.5, -0.418688, -0.081312]])
YCBCR_OFFSET = np.array([0.0, 128.0, 128.0])

# Sharpening blur kernel (weights sum to 16).
KERNEL_BLUR = np.array([[1, 2, 1],
                        [2, 4, 2],
                        [1, 2, 1]], dtype=np.float32) / 16

# Tuning values. In a camera these come from per-sensor and per-lens
# calibration; here they are fixed, reasonable defaults.
DPC_THRESHOLD = 0.1         # how far a pixel may exceed its neighbors' range (1.0 = white)
DENOISE_THRESHOLD = 0.02    # neighbors closer than this to the center are averaged
DENOISE_STRENGTH = 0.75     # 0 = off, 1 = full average
LSC_CORNER_GAIN = 1.4       # lens shading gain at the image corners (radial model)
LSC_MAX_GAIN = 2047 / 1024  # largest gain the fixed-point register holds
LSC_MAX_CELLS = (16, 12)    # gain grid at most 16 x 12 cells (17 x 13 nodes)
SHARPEN_AMOUNT = 1.0        # how much of the detail layer is added back
SHARPEN_CORING = 2.0        # details at most this big (8-bit codes) are treated as noise


def black_level_correction(bayer: np.ndarray, black_map: np.ndarray,
                           white_level: float) -> np.ndarray:
    """Subtract the per-pixel black level and normalize so that white = 1.0.

    No clipping here: values slightly below 0 (noise around black) are kept.
    """
    return (bayer - black_map) / (white_level - black_map)


def white_balance(bayer: np.ndarray, color_idx: np.ndarray,
                  gains: np.ndarray) -> np.ndarray:
    """Multiply every pixel by the gain of its own color channel."""
    return bayer * gains[color_idx]


def clip_highlights(img: np.ndarray) -> np.ndarray:
    """Cap values at 1.0 so saturated areas stay neutral white, not magenta."""
    return np.minimum(img, 1.0)


def filter3x3(img: np.ndarray, kernel: np.ndarray) -> np.ndarray:
    """Weighted sum of each pixel's 3x3 neighborhood (symmetric kernels only).

    'reflect' padding mirrors around the edge pixel, which keeps the
    Bayer pattern phase correct at the borders.
    """
    h, w = img.shape
    padded = np.pad(img, 1, mode="reflect")
    out = np.zeros_like(img)
    for dy in range(3):
        for dx in range(3):
            weight = kernel[dy, dx]
            if weight != 0:
                out += weight * padded[dy:dy + h, dx:dx + w]
    return out


def same_color_neighbors(img: np.ndarray):
    """Yield the 8 same-color neighbors of every pixel, as shifted views.

    In a Bayer mosaic the nearest pixels of the same color are 2 away:
    offsets (dy, dx) in {-2, 0, 2}^2 except (0, 0). 'reflect' padding keeps
    the parity of the index, so at the border the mirrored pixel is still
    the same color.
    """
    h, w = img.shape
    padded = np.pad(img, 2, mode="reflect")
    for dy in (-2, 0, 2):
        for dx in (-2, 0, 2):
            if dy or dx:
                yield padded[2 + dy:2 + dy + h, 2 + dx:2 + dx + w]


def defect_pixel_correction(bayer: np.ndarray, threshold: float) -> np.ndarray:
    """Clamp pixels that stand out of their 8 same-color neighbors.

    A pixel brighter than the brightest neighbor by more than `threshold`
    (a hot pixel) is replaced by that neighbor value; a pixel darker than the
    darkest neighbor by more than `threshold` (a dead pixel) by the darkest.
    """
    lo = np.full_like(bayer, np.inf)
    hi = np.full_like(bayer, -np.inf)
    for n in same_color_neighbors(bayer):
        np.minimum(lo, n, out=lo)
        np.maximum(hi, n, out=hi)
    out = np.where(bayer > hi + threshold, hi, bayer)
    return np.where(bayer < lo - threshold, lo, out)


def bayer_denoise(bayer: np.ndarray, threshold: float, strength: float) -> np.ndarray:
    """Edge-preserving smoothing on the mosaic (a sigma filter).

    Averages the center with those same-color neighbors that differ from it
    by at most `threshold`, so edges (large differences) are not blurred,
    then moves the pixel `strength` of the way toward that average.
    """
    total = bayer.copy()
    count = np.ones_like(bayer)
    for n in same_color_neighbors(bayer):
        close = np.abs(n - bayer) <= threshold
        total += np.where(close, n, 0)
        count += close
    return bayer + (total / count - bayer) * strength


def lsc_gain_grid(height: int, width: int) -> tuple:
    """Lens shading gain grid from a radial model; returns (cell_bits, grid).

    Grid nodes are 2**cell_bits pixels apart and cover the whole image
    (one node past the last pixel). The gain grows with the squared distance
    from the image center and reaches LSC_CORNER_GAIN at the corners.
    """
    max_w, max_h = LSC_MAX_CELLS
    cell_bits = 1
    while cell_bits < 9 and (((width - 1) >> cell_bits) + 1 > max_w or
                             ((height - 1) >> cell_bits) + 1 > max_h):
        cell_bits += 1
    grid_w = ((width - 1) >> cell_bits) + 2
    grid_h = ((height - 1) >> cell_bits) + 2
    step = 1 << cell_bits
    xc, yc = (width - 1) / 2, (height - 1) / 2
    x = np.arange(grid_w) * step - xc
    y = np.arange(grid_h) * step - yc
    r2 = (x[None, :] ** 2 + y[:, None] ** 2) / (xc ** 2 + yc ** 2)
    grid = np.minimum(1.0 + (LSC_CORNER_GAIN - 1.0) * r2, LSC_MAX_GAIN)
    return cell_bits, grid


def lens_shading_correction(bayer: np.ndarray, grid: np.ndarray,
                            cell_bits: int) -> np.ndarray:
    """Multiply every pixel by its gain, bilinearly interpolated from the grid."""
    h, w = bayer.shape
    step = 1 << cell_bits
    xs, ys = np.arange(w), np.arange(h)
    cx, cy = xs >> cell_bits, ys >> cell_bits
    fx = ((xs & (step - 1)) / step).astype(np.float32)[None, :]
    fy = ((ys & (step - 1)) / step).astype(np.float32)[:, None]
    g = grid.astype(np.float32)
    top = g[cy][:, cx] * (1 - fx) + g[cy][:, cx + 1] * fx
    bottom = g[cy + 1][:, cx] * (1 - fx) + g[cy + 1][:, cx + 1] * fx
    return bayer * (top * (1 - fy) + bottom * fy)


def demosaic_bilinear(bayer: np.ndarray, color_idx: np.ndarray) -> np.ndarray:
    """Bayer (H x W) -> RGB (H x W x 3) by bilinear interpolation.

    Assumes color indices 0=R, 1=G, 2=B, 3=G2 (color_desc b'RGBG').
    """
    r_only = np.where(color_idx == 0, bayer, 0)
    g_only = np.where((color_idx == 1) | (color_idx == 3), bayer, 0)
    b_only = np.where(color_idx == 2, bayer, 0)
    r = filter3x3(r_only, KERNEL_RB)
    g = filter3x3(g_only, KERNEL_G)
    b = filter3x3(b_only, KERNEL_RB)
    return np.stack([r, g, b], axis=-1)


def ccm_from_xyz_matrix(xyz_to_cam: np.ndarray) -> np.ndarray:
    """Build the camera RGB -> linear sRGB matrix from the XYZ -> camera matrix.

    Rows of sRGB -> camera are normalized to sum to 1 before inverting, so
    the result maps white (1, 1, 1) to white: each CCM row sums to 1.
    """
    srgb_to_cam = xyz_to_cam @ SRGB_TO_XYZ
    srgb_to_cam /= srgb_to_cam.sum(axis=1, keepdims=True)
    return np.linalg.inv(srgb_to_cam)


def color_correction(rgb: np.ndarray, ccm: np.ndarray) -> np.ndarray:
    """Apply a 3x3 color matrix to every pixel: out = CCM x [R, G, B]."""
    return rgb @ ccm.T.astype(np.float32)


def srgb_gamma(linear: np.ndarray) -> np.ndarray:
    """sRGB transfer curve: linear segment near black, power 1/2.4 above.

    Input is clipped to [0, 1] first: the CCM can push values slightly
    outside the range, and a power of a negative number is undefined.
    """
    x = np.clip(linear, 0.0, 1.0)
    return np.where(x <= 0.0031308,
                    12.92 * x,
                    1.055 * np.power(x, 1 / 2.4) - 0.055)


def rgb_to_ycbcr(srgb: np.ndarray) -> np.ndarray:
    """Gamma-encoded RGB in [0, 1] -> YCbCr in 8-bit code units (BT.601 full range)."""
    return (srgb * 255.0) @ RGB_TO_YCBCR.T.astype(np.float32) + YCBCR_OFFSET.astype(np.float32)


def sharpen_luma(ycbcr: np.ndarray, amount: float, coring: float) -> np.ndarray:
    """Unsharp mask on Y only: Y + amount * (Y - blur(Y)).

    Details no larger than `coring` are dropped, so noise is not amplified.
    Cb and Cr pass through.
    """
    y = ycbcr[..., 0]
    detail = y - filter3x3(y, KERNEL_BLUR)
    detail = np.where(np.abs(detail) <= coring, 0, detail)
    out = ycbcr.copy()
    out[..., 0] = np.clip(y + amount * detail, 0.0, 255.0)
    return out


def chroma_subsample_nv12(ycbcr: np.ndarray) -> np.ndarray:
    """YCbCr 4:4:4 -> NV12 (4:2:0), rounded to 8-bit codes.

    NV12 layout: the full-size Y plane, then H/2 rows of interleaved Cb, Cr
    pairs. Each chroma sample is the average of a 2x2 block.
    """
    h, w = ycbcr.shape[:2]
    chroma = ycbcr[..., 1:].reshape(h // 2, 2, w // 2, 2, 2).mean(axis=(1, 3))
    y = to_code8(ycbcr[..., 0])
    uv = to_code8(chroma).reshape(h // 2, w)
    return np.concatenate([y, uv], axis=0)


def nv12_to_rgb(nv12: np.ndarray, width: int, height: int) -> np.ndarray:
    """NV12 -> 8-bit RGB for viewing only (chroma repeated over each 2x2 block)."""
    y = nv12[:height].astype(np.float32)
    uv = nv12[height:].reshape(height // 2, width // 2, 2).astype(np.float32)
    uv = np.repeat(np.repeat(uv, 2, axis=0), 2, axis=1) - 128.0
    ycc = np.dstack([y, uv[..., 0], uv[..., 1]])
    del y, uv
    rgb = ycc @ np.linalg.inv(RGB_TO_YCBCR).T.astype(np.float32)
    return to_code8(rgb)


def to_code8(x: np.ndarray) -> np.ndarray:
    """Round values in 8-bit code units to uint8, clipping to [0, 255]."""
    return np.clip(np.floor(x + 0.5), 0, 255).astype(np.uint8)


def to_png8(img: np.ndarray) -> np.ndarray:
    """Clip to [0, 1] and round to 8 bits, for saving only."""
    return (np.clip(img, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)


def save_center_zoom(img: np.ndarray, filename: Path,
                     size: int = 64, scale: int = 8) -> None:
    """Save an enlarged center crop, so single pixels are visible."""
    h, w = img.shape[:2]
    y0, x0 = (h // 2) & ~1, (w // 2) & ~1  # even start keeps the RGGB phase
    crop = img[y0:y0 + size, x0:x0 + size]
    zoom = np.repeat(np.repeat(crop, scale, axis=0), scale, axis=1)
    iio.imwrite(filename, to_png8(zoom))


def main(path: str) -> None:
    data = load_raw(path)
    OUT_DIR.mkdir(exist_ok=True)
    bayer = data.bayer.astype(np.float32)
    color_idx = data.color_idx
    wb_gains = data.wb_gains.astype(np.float32)
    print("WB gains (R, G, B, G2):", np.round(wb_gains, 3))

    ccm = ccm_from_xyz_matrix(data.xyz_to_cam)
    print("CCM:\n", np.round(ccm, 3))
    print("CCM row sums:", np.round(ccm.sum(axis=1), 6))

    # Block 1: black level correction
    black_map = data.black_per_channel.astype(np.float32)[color_idx]
    linear = black_level_correction(bayer, black_map, float(data.white_level))
    print(f"after BLC: min {linear.min():.4f}  max {linear.max():.4f}  "
          f"mean {linear.mean():.4f}")
    iio.imwrite(OUT_DIR / "float_01_blc.png", to_png8(linear))
    save_center_zoom(linear, OUT_DIR / "float_01_blc_zoom.png")

    # Block 2: defect pixel correction
    repaired = defect_pixel_correction(linear, DPC_THRESHOLD)
    print(f"after DPC: {np.count_nonzero(repaired != linear):,} pixels corrected")
    del linear  # each stage's input is freed once it is no longer needed
    iio.imwrite(OUT_DIR / "float_02_dpc.png", to_png8(repaired))

    # Block 3: Bayer denoise
    denoised = bayer_denoise(repaired, DENOISE_THRESHOLD, DENOISE_STRENGTH)
    del repaired
    iio.imwrite(OUT_DIR / "float_03_denoise.png", to_png8(denoised))
    save_center_zoom(denoised, OUT_DIR / "float_03_denoise_zoom.png")

    # Block 4: lens shading correction
    cell_bits, grid = lsc_gain_grid(*denoised.shape)
    shaded = lens_shading_correction(denoised, grid, cell_bits)
    del denoised
    print(f"LSC grid {grid.shape[1]} x {grid.shape[0]} nodes, "
          f"{1 << cell_bits} px apart, gain {grid.min():.3f}..{grid.max():.3f}")
    iio.imwrite(OUT_DIR / "float_04_lsc.png", to_png8(shaded))

    # Block 5: white balance, then highlight clipping
    balanced = clip_highlights(white_balance(shaded, color_idx, wb_gains))
    del shaded
    print(f"after WB:  min {balanced.min():.4f}  max {balanced.max():.4f}  "
          f"mean {balanced.mean():.4f}")
    iio.imwrite(OUT_DIR / "float_05_wb.png", to_png8(balanced))
    save_center_zoom(balanced, OUT_DIR / "float_05_wb_zoom.png")

    # Block 6: demosaic
    rgb = demosaic_bilinear(balanced, color_idx)
    del balanced
    print(f"after demosaic: shape {rgb.shape}  mean RGB "
          f"{np.round(rgb.reshape(-1, 3).mean(axis=0), 4)}")
    iio.imwrite(OUT_DIR / "float_06_demosaic.png", to_png8(rgb))
    save_center_zoom(rgb, OUT_DIR / "float_06_demosaic_zoom.png")

    # Block 7: color correction matrix
    corrected = color_correction(rgb, ccm)
    del rgb
    print(f"after CCM: min {corrected.min():.4f}  max {corrected.max():.4f}")
    iio.imwrite(OUT_DIR / "float_07_ccm.png", to_png8(corrected))

    # Block 8: gamma -> sRGB image
    srgb = srgb_gamma(corrected)
    del corrected
    iio.imwrite(OUT_DIR / "float_08_gamma.png", to_png8(srgb))

    # Blocks 9-11: YCbCr, sharpening on Y, 4:2:0 output (NV12)
    ycbcr = sharpen_luma(rgb_to_ycbcr(srgb), SHARPEN_AMOUNT, SHARPEN_CORING)
    del srgb
    nv12 = chroma_subsample_nv12(ycbcr)
    nv12.tofile(OUT_DIR / "float_11_chroma_subsample.bin")
    height, width = bayer.shape
    iio.imwrite(OUT_DIR / "float_11_chroma_subsample.png", nv12_to_rgb(nv12, width, height))
    print(f"done: {OUT_DIR / 'float_08_gamma.png'} (sRGB), "
          f"{OUT_DIR / 'float_11_chroma_subsample.bin'} (NV12)")

if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: python -m algorithm.isp_float <file.CR3>")
    main(sys.argv[1])
