#include "isp/blocks/color_correction.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp {

// Spec, block 4: for each output color c (0=R 1=G 2=B),
//   acc_c = coeff[c][0] * R + coeff[c][1] * G + coeff[c][2] * B
//   out_c = clamp(round_shift(acc_c, frac_bits), 0, clip_max)
// coeff is row-major: row c starts at coeff[3 * c].
// One rounding per output, after the full sum (not one per product).
// Worst case: |acc| <= 3 * 16384 * 6903 = 3.4e8, fits in int32.
Image ColorCorrection::process(const Image& in) const {
    // TODO(levi): implement this block. Steps:
    //   1. Check that `in` is an RGB frame (3 channels).
    //   2. Create the output frame: same size, 3 channels.
    //   3. For every pixel (x, y) and every output color c (0=R 1=G 2=B):
    //      a. acc = 0. For every input color k (0=R 1=G 2=B):
    //           acc += regs_.coeff[3 * c + k] * in.at(x, y, k)
    //      b. out.at(x, y, c) = std::clamp(round_shift(acc, regs_.frac_bits), 0, regs_.clip_max)
    //   4. Return the output frame.
    if (in.channels() != 3) {
        throw std::invalid_argument("ColorCorrection: expects a Bayer frame (3 channel)");
    }
    Image out(in.width(), in.height(), 3);
    for (int y = 0; y < in.height(); ++y) {
        for (int x = 0; x < in.width(); ++x) {
            for (int c = 0; c < out.channels(); ++c) {
                int32_t acc = 0;
                for (int k = 0; k < 3; ++k) {
                    acc += regs_.coeff[3 * c + k] * in.at(x, y, k);
                }
                out.at(x, y, c) = std::clamp(round_shift(acc, regs_.frac_bits), 0, regs_.clip_max);
            }
        }
    }
    return out;
}

}  // namespace isp
