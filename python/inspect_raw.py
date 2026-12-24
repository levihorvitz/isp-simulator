"""Inspect a RAW file: print the sensor data layout and metadata."""
import sys

import rawpy


def main(path: str) -> None:
    with rawpy.imread(path) as raw:
        bayer = raw.raw_image_visible.copy()

        print("shape:       ", bayer.shape)
        print("dtype:       ", bayer.dtype)
        print("min / max:   ", bayer.min(), bayer.max())
        print("black level: ", raw.black_level_per_channel)
        print("white level: ", raw.white_level)
        print("color desc:  ", raw.color_desc)
        print("raw pattern:\n", raw.raw_pattern)
        print("camera WB:   ", raw.camera_whitebalance)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: python python/inspect_raw.py <file.CR3>")
    main(sys.argv[1])
