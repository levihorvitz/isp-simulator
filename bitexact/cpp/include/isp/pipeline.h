#pragma once

#include <memory>
#include <string>
#include <vector>

#include "isp/i_block.h"
#include "isp/image.h"

namespace isp {

// Runs blocks in the order they were added, passing each output to the next.
// If a dump directory is given, the output of every block is written there
// right after the block runs, as cpp_<NN>_<name>.bin.
class Pipeline {
public:
    void add(std::unique_ptr<IBlock> block);

    Image run(Image frame, const std::string& dump_dir = "") const;

private:
    std::vector<std::unique_ptr<IBlock>> blocks_;
};

}  // namespace isp
