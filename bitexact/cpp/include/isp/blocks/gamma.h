#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 5: sRGB gamma through an interpolated LUT. Encodes linear RGB as
// 8-bit sRGB codes. Input: RGB frame, Q2.14 in [0, 1.0].
// Output: RGB frame, 8-bit codes 0..255.
class Gamma : public IBlock {
public:
    explicit Gamma(const GammaRegs& regs) : regs_(regs) {}

    std::string name() const override { return "gamma"; }
    Image process(const Image& in) const override;
    SampleType output_type() const override { return SampleType::kUint8; }

private:
    GammaRegs regs_;
};

}  // namespace isp
