#pragma once

#include <string>

#include "isp/image.h"
#include "isp/sample_type.h"

namespace isp {

// Reads bayer.bin: uint16 little-endian, row-major, width x height.
// Throws std::runtime_error if the file is missing or has the wrong size.
Image read_bayer(const std::string& path, int width, int height);

// Writes all samples as raw binary of the given type (int16 little-endian or
// uint8), the stage dump format of the Python model. Throws if a sample does
// not fit in the type, rather than silently truncating it.
void write_dump(const Image& image, const std::string& path, SampleType type);

}  // namespace isp
