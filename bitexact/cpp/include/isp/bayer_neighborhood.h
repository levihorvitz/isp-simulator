#pragma once

#include <array>

namespace isp {

// In a Bayer mosaic the nearest pixels of the same color are 2 away.
// Offsets {dx, dy} of the 8 same-color neighbors of a pixel.
struct Offset {
    int dx;
    int dy;
};

// clang-format off
constexpr std::array<Offset, 8> kSameColorNeighbors = {{
    {-2, -2}, {0, -2}, {2, -2},
    {-2, 0},           {2, 0},
    {-2, 2},  {0, 2},  {2, 2},
}};
// clang-format on

}  // namespace isp
