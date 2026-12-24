#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 1: subtract the black level, then scale so that white maps to 1.0.
// Input: Bayer frame, raw sensor values. Output: Bayer frame, Q2.14.
class BlackLevelCorrection : public IBlock {
public:
    explicit BlackLevelCorrection(const BlackLevelRegs& regs) : regs_(regs) {}

    std::string name() const override { return "blc"; }
    Image process(const Image& in) const override;

private:
    BlackLevelRegs regs_;
};

}  // namespace isp
