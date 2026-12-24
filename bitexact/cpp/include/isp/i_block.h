#pragma once

#include <string>

#include "isp/image.h"
#include "isp/sample_type.h"

namespace isp {

// Interface of one ISP pipeline block (stage).
// A block gets its registers in its constructor and is stateless afterwards:
// process() maps one input frame to one output frame and changes nothing else.
class IBlock {
public:
    virtual ~IBlock() = default;

    // Short stage name used in dump file names, e.g. "blc" -> cpp_01_blc.bin.
    virtual std::string name() const = 0;

    virtual Image process(const Image& in) const = 0;

    // Type of the output samples in the stage dump. Most stages output the
    // internal int16 range; a block with a narrower output overrides this.
    virtual SampleType output_type() const { return SampleType::kInt16; }
};

}  // namespace isp
