#include "isp/blocks/black_level_correction.h"

#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp {

// Spec, block 1:
//   d   = in - black_level[phase]
//   out = round_shift(d * norm_gain[phase], norm_frac_bits)
// Worst-case product: 15872 * 33827 = 5.4e8, fits in int32.
// Negative results (noise below black) are kept, not clipped.
Image BlackLevelCorrection::process(const Image& in) const {
    if (in.channels() != 1) {
        throw std::invalid_argument("BlackLevelCorrection: expects a Bayer frame (1 channel)");
    }
    Image out(in.width(), in.height(), 1);
    for (int y = 0; y < in.height(); ++y) {
        for (int x = 0; x < in.width(); ++x) {
            const int phase = cfa_phase(x, y);
            const int32_t d = in.at(x, y) - regs_.black_level[phase];
            out.at(x, y) = round_shift(d * regs_.norm_gain[phase], regs_.norm_frac_bits);
        }
    }
    return out;
}

}  // namespace isp
