#pragma once

namespace isp {

// Storage type of a stage's output samples in a dump file, matching the
// Python model's dumps (docs/FIXED_POINT_SPEC.md, "Stage dumps").
enum class SampleType {
    kInt16,  // int16 little-endian: internal Q2.14 stages
    kUint8,  // uint8: 8-bit output codes (gamma)
};

}  // namespace isp
