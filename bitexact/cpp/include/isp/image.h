#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace isp {

// A frame in the internal pixel format: int32 samples, row-major,
// channels interleaved (R, G, B, R, G, B, ... for a 3-channel image).
// A Bayer frame has 1 channel; after demosaic a frame has 3.
class Image {
public:
    Image(int width, int height, int channels)
        : width_(width), height_(height), channels_(channels),
          data_(checked_size(width, height, channels)) {}

    int width() const { return width_; }
    int height() const { return height_; }
    int channels() const { return channels_; }

    int32_t& at(int x, int y, int c = 0) { return data_[index(x, y, c)]; }
    int32_t at(int x, int y, int c = 0) const { return data_[index(x, y, c)]; }

    const std::vector<int32_t>& samples() const { return data_; }

private:
    static std::size_t checked_size(int width, int height, int channels) {
        if (width <= 0 || height <= 0 || (channels != 1 && channels != 3)) {
            throw std::invalid_argument("Image: invalid size or channel count");
        }
        return static_cast<std::size_t>(width) * height * channels;
    }

    std::size_t index(int x, int y, int c) const {
        return (static_cast<std::size_t>(y) * width_ + x) * channels_ + c;
    }

    int width_;
    int height_;
    int channels_;
    std::vector<int32_t> data_;
};

}  // namespace isp
