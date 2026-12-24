#include "isp/blocks/chroma_subsampling.h"

#include <cstdint>
#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp {

// Spec, block 11 (NV12):
//   rows 0 .. H-1:        Y, unchanged
//   row H + i, column 2j:     Cb = round_shift(sum of Cb over the 2x2 block (2j, 2i), 2)
//   row H + i, column 2j + 1: Cr, the same way
Image ChromaSubsampling::process(const Image& in) const {
    if (in.channels() != 3) {
        throw std::invalid_argument("ChromaSubsampling: expects a YCbCr frame (3 channels)");
    }
    const int w = in.width();
    const int h = in.height();
    Image out(w, h + h / 2, 1);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            out.at(x, y) = in.at(x, y, 0);
        }
    }
    for (int i = 0; i < h / 2; ++i) {
        for (int j = 0; j < w / 2; ++j) {
            for (int c = 1; c <= 2; ++c) {
                const int32_t sum = in.at(2 * j, 2 * i, c) + in.at(2 * j + 1, 2 * i, c) +
                                    in.at(2 * j, 2 * i + 1, c) + in.at(2 * j + 1, 2 * i + 1, c);
                out.at(2 * j + (c - 1), h + i) = round_shift(sum, 2);
            }
        }
    }
    return out;
}

}  // namespace isp
