#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 7: color correction matrix (CCM). Maps sensor RGB to linear sRGB
// with a 3x3 matrix per pixel. Input and output: RGB frame, Q2.14.
class ColorCorrection : public IBlock {
public:
    explicit ColorCorrection(const CcmRegs& regs) : regs_(regs) {}

    std::string name() const override { return "ccm"; }
    Image process(const Image& in) const override;

private:
    CcmRegs regs_;
};

}  // namespace isp
