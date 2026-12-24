#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace isp {

// Register groups, one per block. Values are integers exactly as in
// params.txt; see docs/FIXED_POINT_SPEC.md for their formats.
// Per-pixel registers are indexed by CFA position: TL, TR, BL, BR.

struct BlackLevelRegs {
    std::array<int32_t, 4> black_level{};
    std::array<int32_t, 4> norm_gain{};
    int norm_frac_bits = 0;
};

struct WhiteBalanceRegs {
    std::array<int32_t, 4> gain{};
    int frac_bits = 0;
    int32_t clip_max = 0;  // 1.0 in the internal format: highlights are capped here
};

struct DemosaicRegs {
    std::array<int, 4> channel_at_phase{};  // color at each CFA position: 0=R 1=G 2=B
};

struct CcmRegs {
    std::array<int32_t, 9> coeff{};  // row-major; each row sums to 1 << frac_bits
    int frac_bits = 0;
    int32_t clip_max = 0;  // 1.0 in the internal format: outputs are clamped to [0, clip_max]
};

struct GammaRegs {
    std::vector<int32_t> lut;  // 2^(data_frac_bits - step_bits) + 1 entries
    int step_bits = 0;
    int out_frac_bits = 0;
};

}  // namespace isp
