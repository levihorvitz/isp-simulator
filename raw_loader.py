"""Read a camera RAW file into plain numpy arrays and parameters."""
import os
from dataclasses import dataclass

import numpy as np
import rawpy


@dataclass
class RawData:
    bayer: np.ndarray              # H x W uint16, black level included
    color_idx: np.ndarray          # H x W, 0=R 1=G 2=B 3=G2
    black_per_channel: np.ndarray  # 4 values, indexed like color_idx
    white_level: int
    wb_gains: np.ndarray           # 4 values, normalized so green = 1.0
    xyz_to_cam: np.ndarray         # 3 x 3, CIE XYZ -> camera RGB


def load_raw(path: str) -> RawData:
    """Open a RAW file and copy out everything the pipeline needs."""
    # LibRaw reports a missing file only as a generic "Input/output error".
    if not os.path.isfile(path):
        raise FileNotFoundError(f"RAW file not found: {path}")
    with rawpy.imread(path) as raw:
        if raw.color_desc != b"RGBG":
            raise ValueError(f"unsupported color description: {raw.color_desc}")
        bayer = raw.raw_image_visible.copy()
        color_idx = raw.raw_colors_visible.copy()
        black = np.asarray(raw.black_level_per_channel, dtype=np.float64)
        white_level = int(raw.white_level)
        cam_wb = np.asarray(raw.camera_whitebalance, dtype=np.float64)
        xyz_to_cam = np.asarray(raw.rgb_xyz_matrix, dtype=np.float64)[:3]

    if cam_wb[3] == 0:  # some cameras leave the second green empty
        cam_wb[3] = cam_wb[1]
    if not xyz_to_cam.any():
        raise ValueError("no color matrix for this camera in LibRaw")
    return RawData(bayer, color_idx, black, white_level,
                   cam_wb / cam_wb[1], xyz_to_cam)
