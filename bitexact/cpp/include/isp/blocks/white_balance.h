#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 2: multiply each pixel by the gain of its CFA position, then cap
// highlights at 1.0. Input and output: Bayer frame, Q2.14.
class WhiteBalance : public IBlock {
public:
    explicit WhiteBalance(const WhiteBalanceRegs& regs) : regs_(regs) {}

    std::string name() const override { return "wb"; }
    Image process(const Image& in) const override;

private:
    WhiteBalanceRegs regs_;
};

}  // namespace isp
