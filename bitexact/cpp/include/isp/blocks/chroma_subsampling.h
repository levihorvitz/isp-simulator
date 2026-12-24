#pragma once

#include "isp/i_block.h"

namespace isp {

// Block 11: chroma subsampling, YCbCr 4:4:4 -> 4:2:0 in NV12 layout.
// Each Cb and Cr sample is the rounded average of a 2x2 block.
// Input: YCbCr, 3 channels. Output: 1 channel, width x (height * 3 / 2):
// the Y plane, then height / 2 rows of interleaved Cb, Cr.
class ChromaSubsampling : public IBlock {
public:
    std::string name() const override { return "chroma_subsample"; }
    Image process(const Image& in) const override;
    SampleType output_type() const override { return SampleType::kUint8; }
};

}  // namespace isp
