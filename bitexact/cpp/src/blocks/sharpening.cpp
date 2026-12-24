#include "isp/blocks/sharpening.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>

#include "isp/border.h"
#include "isp/fixed_point.h"

namespace isp {

namespace {

// Blur kernel; the weights sum to 16, so the sum is shifted by 4.
// clang-format off
constexpr int kKernelBlur[3][3] = {{1, 2, 1},
                                   {2, 4, 2},
                                   {1, 2, 1}};
// clang-format on
constexpr int kBlurShift = 4;
constexpr int kAmountFracBits = 8;
constexpr int32_t kCodeMax = 255;
constexpr int kLuma = 0;

}  // namespace

// Spec, block 10, on Y only (Cb and Cr pass through):
//   blur   = round_shift(sum(kernel * Y over the 3x3 window), 4)
//   detail = Y - blur;  detail = 0 if |detail| <= coring
//   out    = clamp(Y + round_shift(detail * amount, 8), 0, 255)
// Borders: mirror padding.
Image Sharpening::process(const Image& in) const {
    if (in.channels() != 3) {
        throw std::invalid_argument("Sharpening: expects a YCbCr frame (3 channels)");
    }
    const int w = in.width();
    const int h = in.height();
    Image out = in;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int32_t sum = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    sum += kKernelBlur[dy + 1][dx + 1] *
                           in.at(reflect(x + dx, w), reflect(y + dy, h), kLuma);
                }
            }
            const int32_t luma = in.at(x, y, kLuma);
            int32_t detail = luma - round_shift(sum, kBlurShift);
            if (std::abs(detail) <= regs_.coring) {
                detail = 0;
            }
            out.at(x, y, kLuma) =
                std::clamp(luma + round_shift(detail * regs_.amount, kAmountFracBits), 0, kCodeMax);
        }
    }
    return out;
}

}  // namespace isp
