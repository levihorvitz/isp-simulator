#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 3: Bayer-domain denoise (sigma filter). Averages each pixel with the
// same-color neighbors that differ from it by at most a threshold, so edges
// are kept, then blends toward that average. Input and output: Bayer, Q2.14.
class BayerDenoise : public IBlock {
public:
    explicit BayerDenoise(const DenoiseRegs& regs) : regs_(regs) {}

    std::string name() const override { return "denoise"; }
    Image process(const Image& in) const override;

private:
    DenoiseRegs regs_;
};

}  // namespace isp
