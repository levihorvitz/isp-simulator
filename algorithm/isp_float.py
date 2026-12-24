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

    # Block 2: white balance, then highlight clipping
    balanced = clip_highlights(white_balance(linear, color_idx, wb_gains))
    print(f"after WB:  min {balanced.min():.4f}  max {balanced.max():.4f}  "
          f"mean {balanced.mean():.4f}")
    iio.imwrite(OUT_DIR / "float_02_wb.png", to_png8(balanced))
    save_center_zoom(balanced, OUT_DIR / "float_02_wb_zoom.png")

    # Block 3: demosaic
    rgb = demosaic_bilinear(balanced, color_idx)
    print(f"after demosaic: shape {rgb.shape}  mean RGB "
          f"{np.round(rgb.reshape(-1, 3).mean(axis=0), 4)}")
    iio.imwrite(OUT_DIR / "float_03_demosaic.png", to_png8(rgb))
    save_center_zoom(rgb, OUT_DIR / "float_03_demosaic_zoom.png")

    # Block 4: color correction matrix
    corrected = color_correction(rgb, ccm)
    print(f"after CCM: min {corrected.min():.4f}  max {corrected.max():.4f}")
    iio.imwrite(OUT_DIR / "float_04_ccm.png", to_png8(corrected))

    # Block 5: gamma -> final sRGB image
    srgb = srgb_gamma(corrected)
    iio.imwrite(OUT_DIR / "float_05_srgb.png", to_png8(srgb))
    print(f"done: {OUT_DIR / 'float_05_srgb.png'}")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: python -m algorithm.isp_float <file.CR3>")
    main(sys.argv[1])
