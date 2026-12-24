#include "isp/blocks/demosaic.h"

#include <array>
#include <cstdint>
#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp {

namespace {

// Spec, block 3: 3x3 integer kernels. Each output's weights sum to 4,
// so the sum is divided by 4 with round_shift(sum, kShift).
// clang-format off
constexpr int kKernelG[3][3] = {{0, 1, 0},
                                {1, 4, 1},
                                {0, 1, 0}};
constexpr int kKernelRB[3][3] = {{1, 2, 1},
                                 {2, 4, 2},
                                 {1, 2, 1}};
// clang-format on
constexpr int kShift = 2;

// Output channel order: 0=R 1=G 2=B.
constexpr int kGreen = 1;

// Mirror padding around the edge pixel (numpy 'reflect'): index -1 reads
// index 1, index n reads index n - 2. The mirrored index has the same
// parity, so the neighbor is still the same CFA color.
int reflect(int i, int n) {
    if (i < 0) {
        return -i;
    }
    if (i >= n) {
        return 2 * (n - 1) - i;
    }
    return i;
}

// Weighted sum of the 3x3 neighborhood of (x, y) for output color c.
// A neighbor of another color counts as 0, so only same-color samples add up.
int32_t weighted_sum(const Image& in, int x, int y, int c,
                     const std::array<int, 4>& channel_at_phase) {
    const int(&kernel)[3][3] = (c == kGreen) ? kKernelG : kKernelRB;
    int32_t sum = 0;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = reflect(x + dx, in.width());
            const int ny = reflect(y + dy, in.height());
            if (channel_at_phase[cfa_phase(nx, ny)] == c) {
                sum += kernel[dy + 1][dx + 1] * in.at(nx, ny);
            }
        }
    }
    return sum;
}

}  // namespace

// Spec, block 3: for each output color c,
//   plane_c = the Bayer value where the pixel's color is c, 0 elsewhere
//   out_c   = round_shift(sum(kernel_c * plane_c over the 3x3 window), 2)
// kernel: G uses kKernelG, R and B use kKernelRB.
// Worst case: 16 * 16384 = 2.6e5, fits in int32.
// Existing samples pass through unchanged (the center weight 4 / 4 = 1).
Image Demosaic::process(const Image& in) const {
    if (in.channels() != 1) {
        throw std::invalid_argument("Demosaic: expects a Bayer frame (1 channel)");
    }
    Image out(in.width(), in.height(), 3);
    for (int y = 0; y < in.height(); ++y) {
        for (int x = 0; x < in.width(); ++x) {
            for (int c = 0; c < out.channels(); ++c) {
                const int32_t sum = weighted_sum(in, x, y, c, regs_.channel_at_phase);
                out.at(x, y, c) = round_shift(sum, kShift);
            }
        }
    }
    return out;
}

}  // namespace isp
