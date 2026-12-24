#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 3: bilinear demosaic. Fills the two missing colors of every pixel
// from its 3x3 neighborhood. Input: Bayer frame (1 channel), Q2.14.
// Output: RGB frame (3 channels, interleaved), Q2.14.
class Demosaic : public IBlock {
public:
    explicit Demosaic(const DemosaicRegs& regs) : regs_(regs) {}

    std::string name() const override { return "demosaic"; }
    Image process(const Image& in) const override;

private:
    DemosaicRegs regs_;
};

}  // namespace isp
