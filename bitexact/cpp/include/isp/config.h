#pragma once

#include <string>

#include "isp/registers.h"

namespace isp {

// Everything params.txt describes: frame geometry and all block registers.
struct IspConfig {
    int width = 0;
    int height = 0;
    std::string cfa_pattern;  // color at TL TR BL BR, e.g. "RGGB"
    int data_frac_bits = 0;   // internal format: 1.0 = 1 << data_frac_bits

    BlackLevelRegs blc;
    DefectPixelRegs dpc;
    DenoiseRegs denoise;
    LensShadingRegs lsc;
    WhiteBalanceRegs wb;
    DemosaicRegs demosaic;
    CcmRegs ccm;
    GammaRegs gamma;
    CscRegs csc;
    SharpeningRegs sharpen;
};

// Parses params.txt ("key v1 v2 ..." per line, '#' starts a comment).
// Throws std::runtime_error on a missing file, missing key or wrong value count.
IspConfig load_config(const std::string& path);

}  // namespace isp
