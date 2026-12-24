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

struct DefectPixelRegs {
    int32_t threshold = 0;  // Q2.14: how far a pixel may exceed its neighbors' range
};

struct DenoiseRegs {
    int32_t threshold = 0;  // Q2.14: neighbors closer than this to the center are averaged
    int32_t strength = 0;   // Q.8: 0 = off, 256 = full average
};

struct LensShadingRegs {
    int cell_bits = 0;          // grid nodes are 2^cell_bits pixels apart
    int grid_width = 0;         // nodes per row
    int grid_height = 0;        // nodes per column
    std::vector<int32_t> gain;  // Q.10, [phase][row][column]: 4 x grid_height x grid_width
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

struct CscRegs {
    std::array<int32_t, 9> coeff{};   // Q.12, row-major, rows Y Cb Cr
    std::array<int32_t, 3> offset{};  // added after the matrix, in 8-bit codes
};

struct SharpeningRegs {
    int32_t amount = 0;  // Q.8: weight of the detail layer, 256 = 1.0
    int32_t coring = 0;  // details with |detail| <= coring (8-bit codes) are dropped
};

}  // namespace isp
