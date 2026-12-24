#include "isp/raw_io.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <vector>

namespace isp {

Image read_bayer(const std::string& path, int width, int height) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot open Bayer file: " + path);
    }
    const std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)),
                                           std::istreambuf_iterator<char>());
    const std::size_t expected = static_cast<std::size_t>(width) * height * 2;
    if (bytes.size() != expected) {
        throw std::runtime_error(path + ": expected " + std::to_string(expected) + " bytes, got " +
                                 std::to_string(bytes.size()));
    }

    Image image(width, height, 1);
    std::size_t i = 0;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x, i += 2) {
            // Little-endian byte order, independent of the host CPU.
            image.at(x, y) = static_cast<int32_t>(bytes[i] | (bytes[i + 1] << 8));
        }
    }
    return image;
}

void write_dump(const Image& image, const std::string& path, SampleType type) {
    const auto& samples = image.samples();
    std::vector<unsigned char> bytes;
    bytes.reserve(samples.size() * (type == SampleType::kInt16 ? 2 : 1));
    for (const int32_t s : samples) {
        if (type == SampleType::kInt16) {
            if (s < std::numeric_limits<int16_t>::min() ||
                s > std::numeric_limits<int16_t>::max()) {
                throw std::runtime_error(path + ": sample " + std::to_string(s) +
                                         " does not fit in int16");
            }
            const auto u = static_cast<uint16_t>(static_cast<int16_t>(s));
            bytes.push_back(static_cast<unsigned char>(u & 0xFF));
            bytes.push_back(static_cast<unsigned char>(u >> 8));
        } else {
            if (s < 0 || s > std::numeric_limits<uint8_t>::max()) {
                throw std::runtime_error(path + ": sample " + std::to_string(s) +
                                         " does not fit in uint8");
            }
            bytes.push_back(static_cast<unsigned char>(s));
        }
    }

    std::ofstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("cannot create dump file: " + path);
    }
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    if (!file) {
        throw std::runtime_error("failed writing dump file: " + path);
    }
}

}  // namespace isp
