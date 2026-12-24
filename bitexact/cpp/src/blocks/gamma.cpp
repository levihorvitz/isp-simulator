#include "isp/blocks/gamma.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp {

namespace {

constexpr int32_t kOutputMax = 255;  // 8-bit output codes

}  // namespace

// Spec, block 5: the LUT samples the sRGB curve every 2^step_bits input
// codes, stored as 8-bit output codes in Q.out_frac_bits. For each sample:
//   i    = min(in >> step_bits, segments - 1)     in = 1.0 uses the last segment
//   frac = in - (i << step_bits)                  position inside the segment
//   y    = lut[i] + round_shift((lut[i+1] - lut[i]) * frac, step_bits)
//   out  = clamp(round_shift(y, out_frac_bits), 0, 255)
// The input is in [0, 1.0] (CCM clamps it), so i is never negative.
// Worst case: (lut[i+1] - lut[i]) * frac <= 65280 * 64 = 4.2e6, fits in int32.
Image Gamma::process(const Image& in) const {
    if (in.channels() != 3) {
        throw std::invalid_argument("Gamma: expects an RGB frame (3 channels)");
    }
    const int segments = static_cast<int>(regs_.lut.size()) - 1;
    Image out(in.width(), in.height(), 3);
    for (int y = 0; y < in.height(); ++y) {
        for (int x = 0; x < in.width(); ++x) {
            for (int c = 0; c < 3; ++c) {
                const int32_t value = in.at(x, y, c);
                const int i = std::min(value >> regs_.step_bits, segments - 1);
                const int32_t frac = value - (i << regs_.step_bits);
                const int32_t lo = regs_.lut[i];
                const int32_t hi = regs_.lut[i + 1];
                const int32_t interpolated = lo + round_shift((hi - lo) * frac, regs_.step_bits);
                out.at(x, y, c) =
                    std::clamp(round_shift(interpolated, regs_.out_frac_bits), 0, kOutputMax);
            }
        }
    }
    return out;
}

}  // namespace isp
