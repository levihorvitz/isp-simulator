#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 10: sharpening (unsharp mask) on Y: Y + amount * (Y - blur(Y)).
// Details within the coring threshold are dropped. Cb and Cr pass through.
// Input and output: YCbCr, 3 channels, 8-bit codes.
class Sharpening : public IBlock {
public:
    explicit Sharpening(const SharpeningRegs& regs) : regs_(regs) {}

    std::string name() const override { return "sharpen"; }
    Image process(const Image& in) const override;
    SampleType output_type() const override { return SampleType::kUint8; }

private:
    SharpeningRegs regs_;
};

}  // namespace isp
