#include "isp/blocks/white_balance.h"

#include <algorithm>
#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp
{

    // Spec, block 2:
    //   out = round_shift(in * gain[phase], frac_bits)
    //   out = min(out, clip_max)          cap highlights at 1.0
    // Worst-case product: 16384 * 1869 = 3.1e7, fits in int32.
    // Negative values are kept; only the top is clipped.
    Image WhiteBalance::process(const Image &in) const
    {
        if (in.channels() != 1)
        {
            throw std::invalid_argument("WhiteBalance: expects a Bayer frame (1 channel)");
        }
        Image out(in.width(), in.height(), 1);
        for (int y = 0; y < in.height(); y++)
        {
            for (int x = 0; x < in.width(); x++)
            {
                const int phase = cfa_phase(x, y);
                const int32_t m = in.at(x, y) * regs_.gain[phase];
                out.at(x, y) = std::min(round_shift(m, regs_.frac_bits), regs_.clip_max);
            }
        }

        return out;
    }

} // namespace isp
