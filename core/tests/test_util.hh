#pragma once
// Shared fixtures for core tests (header-only).
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>
#include "image_io.hh"

namespace tu {

inline io::Image gradient(int w, int h) {
    io::Image im; im.w = w; im.h = h; im.rgba.resize(size_t(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &im.rgba[(size_t(y) * w + x) * 4];
            p[0] = uint8_t(x * 255 / (w - 1)); p[1] = uint8_t(y * 255 / (h - 1)); p[2] = 128; p[3] = 255;
        }
    return im;
}
// Minimal Exif APP1 (big-endian TIFF, IFD0 with the single entry 0x0112 = orientation).
inline std::vector<uint8_t> makeApp1(int orientation) {
    std::vector<uint8_t> a = {0xFF, 0xE1, 0x00, 0x22, 'E', 'x', 'i', 'f', 0, 0,
        'M', 'M', 0, 0x2A, 0, 0, 0, 8,
        0, 1,
        0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, uint8_t(orientation), 0, 0,
        0, 0, 0, 0};
    return a;
}
inline std::vector<uint8_t> withOrientation(std::vector<uint8_t> jpeg, int o) {
    auto a = makeApp1(o);
    jpeg.insert(jpeg.begin() + 2, a.begin(), a.end());  // right after SOI
    return jpeg;
}

inline std::string makeTempDir() {
    char tmpl[] = "/tmp/imgdito_test_XXXXXX";
    char* d = mkdtemp(tmpl);
    return d ? std::string(d) : std::string();
}
}  // namespace tu
