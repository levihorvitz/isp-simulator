"""Compare two images or stage dumps and summarize the differences.

    python -m tools.compare out/float_08_gamma.png out/fixed_08_gamma.png
    python -m tools.compare out/fixed_07_ccm.bin out/cpp_07_ccm.bin --dtype <i2
    python -m tools.compare out/fixed_08_gamma.bin out/cpp_08_gamma.bin --dtype u1

PNG files are read as images; any other file is read as raw binary of --dtype.
Exit code is 0 when the two are identical, 1 otherwise, so the script can be
used in an automated bit-exact check.
"""
import argparse
import sys

import imageio.v3 as iio
import numpy as np


def read(path: str, dtype: str) -> np.ndarray:
    if path.lower().endswith(".png"):
        return iio.imread(path)
    return np.fromfile(path, dtype=dtype)


def main() -> None:
    parser = argparse.ArgumentParser(prog="python -m tools.compare", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("a")
    parser.add_argument("b")
    parser.add_argument("--dtype", default="<i2",
                        help="element type for .bin files (default <i2 = int16)")
    args = parser.parse_args()

    a, b = read(args.a, args.dtype), read(args.b, args.dtype)
    if a.shape != b.shape:
        sys.exit(f"shape mismatch: {a.shape} vs {b.shape}")

    diff = np.abs(a.astype(np.int64) - b.astype(np.int64)).ravel()
    n = diff.size
    print(f"elements:        {n:,}")
    print(f"identical:       {np.count_nonzero(diff == 0) / n:8.4%}")
    print(f"max |diff|:      {diff.max()}")
    print(f"mean |diff|:     {diff.mean():.4f}")
    for k in (1, 2, 3):
        print(f"|diff| == {k}:     {np.count_nonzero(diff == k) / n:8.4%}")
    print(f"|diff| >= 4:     {np.count_nonzero(diff >= 4) / n:8.4%}")

    if diff.max() == 0:
        print("BIT-EXACT")
        sys.exit(0)
    sys.exit(1)


if __name__ == "__main__":
    main()
