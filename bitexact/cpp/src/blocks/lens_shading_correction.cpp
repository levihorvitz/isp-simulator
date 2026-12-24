#include "isp/blocks/lens_shading_correction.h"

#include <cstddef>
#include <cstdint>
#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp {

namespace {

constexpr int kGainFracBits = 10;

}  // namespace

// Spec, block 4, with S = 2^cell_bits and the grid of the pixel's CFA position:
//   cx, fx = x >> cell_bits, x & (S - 1)          node column, position in the cell
//   cy, fy = y >> cell_bits, y & (S - 1)
//   top    = g[cy][cx] * (S - fx) + g[cy][cx+1] * fx
//   bottom = g[cy+1][cx] * (S - fx) + g[cy+1][cx+1] * fx
//   gain   = round_shift(top * (S - fy) + bottom * fy, 2 * cell_bits)    Q.10
//   out    = round_shift(in * gain, 10)
// Worst case: 2047 * 512 * 512 = 5.4e8 and 16384 * 2047 = 3.4e7, fit in int32.
Image LensShadingCorrection::process(const Image& in) const {
    if (in.channels() != 1) {
        throw std::invalid_argument("LensShadingCorrection: expects a Bayer frame (1 channel)");
    }
    const int bits = regs_.cell_bits;
    const int32_t step = int32_t{1} << bits;
    const int gw = regs_.grid_width;
    const int gh = regs_.grid_height;
    Image out(in.width(), in.height(), 1);
    for (int y = 0; y < in.height(); ++y) {
        const int cy = y >> bits;
        const int32_t fy = y & (step - 1);
        for (int x = 0; x < in.width(); ++x) {
            const int cx = x >> bits;
            const int32_t fx = x & (step - 1);
            const int32_t* grid = &regs_.gain[static_cast<std::size_t>(cfa_phase(x, y)) * gh * gw];
            const int32_t* row0 = grid + cy * gw;
            const int32_t* row1 = row0 + gw;
            const int32_t top = row0[cx] * (step - fx) + row0[cx + 1] * fx;
            const int32_t bottom = row1[cx] * (step - fx) + row1[cx + 1] * fx;
            const int32_t gain = round_shift(top * (step - fy) + bottom * fy, 2 * bits);
            out.at(x, y) = round_shift(in.at(x, y) * gain, kGainFracBits);
        }
    }
    return out;
}

}  // namespace isp
