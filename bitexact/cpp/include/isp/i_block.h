#pragma once

#include <string>

#include "isp/image.h"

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
};

}  // namespace isp
