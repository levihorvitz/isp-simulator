#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 4: lens shading correction. Multiplies each pixel by a gain that is
// bilinearly interpolated from a coarse grid, one grid per CFA position.
// Input and output: Bayer frame, Q2.14.
class LensShadingCorrection : public IBlock {
public:
    explicit LensShadingCorrection(const LensShadingRegs& regs) : regs_(regs) {}

    std::string name() const override { return "lsc"; }
    Image process(const Image& in) const override;

private:
    LensShadingRegs regs_;
};

}  // namespace isp
