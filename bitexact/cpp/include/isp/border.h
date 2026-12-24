#pragma once

namespace isp {

// Border handling of every neighborhood block: mirror around the edge pixel
// (numpy 'reflect'). Index -1 reads index 1, -2 reads 2, n reads n - 2.
// The mirrored index has the same parity, so in a Bayer mosaic the mirrored
// neighbor is still the same CFA color. Valid for offsets up to n - 1.
inline int reflect(int i, int n) {
    if (i < 0) {
        return -i;
    }
    if (i >= n) {
        return 2 * (n - 1) - i;
    }
    return i;
}

}  // namespace isp
