#pragma once

#include "isp/i_block.h"
#include "isp/registers.h"

namespace isp {

// Block 2: defect pixel correction. A pixel outside the value range of its
// 8 same-color neighbors by more than a threshold (a hot or dead pixel) is
// clamped to that range. Input and output: Bayer frame, Q2.14.
class DefectPixelCorrection : public IBlock {
public:
    explicit DefectPixelCorrection(const DefectPixelRegs& regs) : regs_(regs) {}

    std::string name() const override { return "dpc"; }
    Image process(const Image& in) const override;

private:
    DefectPixelRegs regs_;
};

}  // namespace isp
