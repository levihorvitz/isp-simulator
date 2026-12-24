// Fixed-point ISP model in C++. Reads the test vector written by
// tools/export_test_vector.py and runs the pipeline defined by
// docs/FIXED_POINT_SPEC.md. Run from the repository root.
//
//   isp_sim [--params out/params.txt] [--bayer out/bayer.bin] [--dump-dir out]

#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "isp/blocks/bayer_denoise.h"
#include "isp/blocks/black_level_correction.h"
#include "isp/blocks/chroma_subsampling.h"
#include "isp/blocks/color_correction.h"
#include "isp/blocks/color_space_conversion.h"
#include "isp/blocks/defect_pixel_correction.h"
#include "isp/blocks/demosaic.h"
#include "isp/blocks/gamma.h"
#include "isp/blocks/lens_shading_correction.h"
#include "isp/blocks/sharpening.h"
#include "isp/blocks/white_balance.h"
#include "isp/config.h"
#include "isp/pipeline.h"
#include "isp/raw_io.h"

namespace {

struct Options {
    std::string params = "out/params.txt";
    std::string bayer = "out/bayer.bin";
    std::string dump_dir = "out";
};

Options parse_args(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (i + 1 >= argc) {
            throw std::runtime_error("missing value for " + arg);
        }
        if (arg == "--params") {
            opt.params = argv[++i];
        } else if (arg == "--bayer") {
            opt.bayer = argv[++i];
        } else if (arg == "--dump-dir") {
            opt.dump_dir = argv[++i];
        } else {
            throw std::runtime_error("unknown option: " + arg);
        }
    }
    return opt;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        const Options opt = parse_args(argc, argv);
        const isp::IspConfig cfg = isp::load_config(opt.params);
        isp::Image frame = isp::read_bayer(opt.bayer, cfg.width, cfg.height);
        std::cout << "input: " << cfg.width << " x " << cfg.height << ", CFA " << cfg.cfa_pattern
                  << "\n";

        isp::Pipeline pipeline;
        // Stage order of docs/FIXED_POINT_SPEC.md; stage N writes cpp_<NN>_<name>.bin.
        pipeline.add(std::make_unique<isp::BlackLevelCorrection>(cfg.blc));
        pipeline.add(std::make_unique<isp::DefectPixelCorrection>(cfg.dpc));
        pipeline.add(std::make_unique<isp::BayerDenoise>(cfg.denoise));
        pipeline.add(std::make_unique<isp::LensShadingCorrection>(cfg.lsc));
        pipeline.add(std::make_unique<isp::WhiteBalance>(cfg.wb));
        pipeline.add(std::make_unique<isp::Demosaic>(cfg.demosaic));
        pipeline.add(std::make_unique<isp::ColorCorrection>(cfg.ccm));
        pipeline.add(std::make_unique<isp::Gamma>(cfg.gamma));
        pipeline.add(std::make_unique<isp::ColorSpaceConversion>(cfg.csc));
        pipeline.add(std::make_unique<isp::Sharpening>(cfg.sharpen));
        pipeline.add(std::make_unique<isp::ChromaSubsampling>());

        pipeline.run(std::move(frame), opt.dump_dir);
        std::cout << "done: stage dumps in " << opt.dump_dir << "/cpp_*.bin\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
}
