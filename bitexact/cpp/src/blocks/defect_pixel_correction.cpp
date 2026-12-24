#include "isp/blocks/defect_pixel_correction.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>

#include "isp/bayer_neighborhood.h"
#include "isp/border.h"

namespace isp {

// Spec, block 2:
//   lo, hi = min and max of the 8 same-color neighbors (offsets -2, 0, 2)
//   out = hi   if in > hi + threshold      hot pixel
//   out = lo   if in < lo - threshold      dead pixel
//   out = in   otherwise
// Borders: mirror padding, which keeps the CFA color.
Image DefectPixelCorrection::process(const Image& in) const {
    if (in.channels() != 1) {
        throw std::invalid_argument("DefectPixelCorrection: expects a Bayer frame (1 channel)");
    }
    const int w = in.width();
    const int h = in.height();
    Image out(w, h, 1);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int32_t lo = std::numeric_limits<int32_t>::max();
            int32_t hi = std::numeric_limits<int32_t>::min();
            for (const Offset& o : kSameColorNeighbors) {
                const int32_t n = in.at(reflect(x + o.dx, w), reflect(y + o.dy, h));
                lo = std::min(lo, n);
                hi = std::max(hi, n);
            }
            const int32_t value = in.at(x, y);
            if (value > hi + regs_.threshold) {
                out.at(x, y) = hi;
            } else if (value < lo - regs_.threshold) {
                out.at(x, y) = lo;
            } else {
                out.at(x, y) = value;
            }
        }
    }
    return out;
}

}  // namespace isp
