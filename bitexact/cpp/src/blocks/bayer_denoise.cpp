#include "isp/blocks/bayer_denoise.h"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>

#include "isp/bayer_neighborhood.h"
#include "isp/border.h"
#include "isp/fixed_point.h"

namespace isp {

namespace {

constexpr int kStrengthFracBits = 8;
constexpr int kReciprocalFracBits = 12;

// 1/count in Q.12 for count = 1..9 (index 0 unused): the average needs a
// multiply and a shift instead of a division, as in hardware.
constexpr std::array<int32_t, 10> kReciprocalQ12 = {0,   4096, 2048, 1365, 1024,
                                                    819, 683,  585,  512,  455};

}  // namespace

// Spec, block 3:
//   total, count = center, 1
//   for each same-color neighbor n: if |n - in| <= threshold: total += n, count += 1
//   avg = round_shift(total * reciprocal[count], 12)
//   out = in + round_shift((avg - in) * strength, 8)
// Worst case: |total * reciprocal| <= 9 * 32768 * 4096 = 1.2e9, fits in int32.
Image BayerDenoise::process(const Image& in) const {
    if (in.channels() != 1) {
        throw std::invalid_argument("BayerDenoise: expects a Bayer frame (1 channel)");
    }
    const int w = in.width();
    const int h = in.height();
    Image out(w, h, 1);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const int32_t center = in.at(x, y);
            int32_t total = center;
            int count = 1;
            for (const Offset& o : kSameColorNeighbors) {
                const int32_t n = in.at(reflect(x + o.dx, w), reflect(y + o.dy, h));
                if (std::abs(n - center) <= regs_.threshold) {
                    total += n;
                    ++count;
                }
            }
            const int32_t avg = round_shift(total * kReciprocalQ12[count], kReciprocalFracBits);
            out.at(x, y) = center + round_shift((avg - center) * regs_.strength, kStrengthFracBits);
        }
    }
    return out;
}

}  // namespace isp
