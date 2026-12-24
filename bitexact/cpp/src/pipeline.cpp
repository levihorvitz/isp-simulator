#include "isp/pipeline.h"

#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "isp/raw_io.h"

namespace isp {

void Pipeline::add(std::unique_ptr<IBlock> block) {
    if (!block) {
        throw std::invalid_argument("Pipeline::add: null block");
    }
    blocks_.push_back(std::move(block));
}

Image Pipeline::run(Image frame, const std::string& dump_dir) const {
    for (std::size_t i = 0; i < blocks_.size(); ++i) {
        frame = blocks_[i]->process(frame);

        if (!dump_dir.empty()) {
            // cpp_01_blc.bin, cpp_02_wb.bin, ... same numbering as the Python dumps.
            std::ostringstream file_name;
            file_name << "cpp_" << std::setw(2) << std::setfill('0') << (i + 1) << '_'
                      << blocks_[i]->name() << ".bin";
            // Plain "/" join: Windows accepts it too, and it avoids std::filesystem,
            // which older GCC (8.x, e.g. MinGW 8.1) only provides via -lstdc++fs.
            write_dump(frame, dump_dir + "/" + file_name.str(), blocks_[i]->output_type());
        }
    }
    return frame;
}

}  // namespace isp
