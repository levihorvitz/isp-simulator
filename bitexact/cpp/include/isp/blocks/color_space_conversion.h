#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 9: color space conversion, 8-bit RGB -> 8-bit YCbCr (BT.601 full
// range with the registers exported by tools/export_test_vector.py).
// Input and output: 3 channels, 8-bit codes.
class ColorSpaceConversion : public IBlock {
public:
    explicit ColorSpaceConversion(const CscRegs& regs) : regs_(regs) {}

    std::string name() const override { return "csc"; }
    Image process(const Image& in) const override;
    SampleType output_type() const override { return SampleType::kUint8; }

private:
    CscRegs regs_;
};

}  // namespace isp
