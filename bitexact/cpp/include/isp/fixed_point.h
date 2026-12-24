#pragma once

#include <cstdint>

namespace isp {

// The spec relies on >> being an arithmetic shift for negative values.
// Guaranteed since C++20; true on GCC, Clang and MSVC before that.
static_assert((-3 >> 1) == -2, "arithmetic right shift is required");

// Divide by 2^bits, rounding to nearest, halves toward +infinity:
// (x + 2^(bits-1)) >> bits. Works for negative x. Requires bits >= 1.
// Never replace with x / (1 << bits): integer / rounds toward zero.
inline int32_t round_shift(int32_t x, int bits) {
    return (x + (int32_t{1} << (bits - 1))) >> bits;
}

// CFA position of pixel (x, y) inside the 2x2 tile: 0=TL 1=TR 2=BL 3=BR.
inline int cfa_phase(int x, int y) {
    return ((y & 1) << 1) | (x & 1);
}

}  // namespace isp
