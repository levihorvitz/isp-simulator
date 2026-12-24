#include "isp/blocks/white_balance.h"

#include <algorithm>
#include <stdexcept>

#include "isp/fixed_point.h"

namespace isp {

// Spec, block 2:
//   out = round_shift(in * gain[phase], frac_bits)
//   out = min(out, clip_max)          cap highlights at 1.0
// Worst-case product: 16384 * 1869 = 3.1e7, fits in int32.
// Negative values are kept; only the top is clipped.
Image WhiteBalance::process(const Image& in) const {
    // TODO(levi): implement this block. Steps:
    //   1. Check that `in` is a Bayer frame (1 channel), as BlackLevelCorrection does.
    //   2. Create the output frame, same size, 1 channel.
    //   3. For every pixel: phase = cfa_phase(x, y),
    //      out = round_shift(in * regs_.gain[phase], regs_.frac_bits),
    //      then out = std::min(out, regs_.clip_max).
    //   4. Return the output frame.
    // Then rebuild, rerun, and compare out/cpp_02_wb.bin with out/fixed_02_wb.bin.
    (void)in;
    throw std::logic_error("WhiteBalance::process is not implemented yet");
}

}  // namespace isp
