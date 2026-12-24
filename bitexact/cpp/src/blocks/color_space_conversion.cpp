#include "isp/blocks/color_space_conversion.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp {

namespace {

constexpr int kCoeffFracBits = 12;
constexpr int32_t kCodeMax = 255;

}  // namespace

// Spec, block 9: for each output c (0=Y 1=Cb 2=Cr),
//   acc_c = coeff[c][0] * R + coeff[c][1] * G + coeff[c][2] * B
//   out_c = clamp(round_shift(acc_c, 12) + offset[c], 0, 255)
// The Y row sums to 4096 and the Cb, Cr rows to 0, so gray stays gray.
Image ColorSpaceConversion::process(const Image& in) const {
    if (in.channels() != 3) {
        throw std::invalid_argument("ColorSpaceConversion: expects an RGB frame (3 channels)");
    }
    Image out(in.width(), in.height(), 3);
    for (int y = 0; y < in.height(); ++y) {
        for (int x = 0; x < in.width(); ++x) {
            for (int c = 0; c < 3; ++c) {
                int32_t acc = 0;
                for (int k = 0; k < 3; ++k) {
                    acc += regs_.coeff[3 * c + k] * in.at(x, y, k);
                }
                out.at(x, y, c) =
                    std::clamp(round_shift(acc, kCoeffFracBits) + regs_.offset[c], 0, kCodeMax);
            }
        }
    }
    return out;
}

}  // namespace isp
