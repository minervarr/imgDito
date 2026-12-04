#include <cmath>
#include "check.hh"
#include "image_io.hh"

namespace {
io::Image gradient(int w, int h) {
    io::Image im; im.w = w; im.h = h; im.rgba.resize(size_t(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &im.rgba[(size_t(y) * w + x) * 4];
            p[0] = uint8_t(x * 255 / (w - 1)); p[1] = uint8_t(y * 255 / (h - 1)); p[2] = 128; p[3] = 255;
        }
    return im;
}
// Minimal Exif APP1 (big-endian TIFF, IFD0 with the single entry 0x0112 = orientation).
std::vector<uint8_t> makeApp1(int orientation) {
    std::vector<uint8_t> a = {0xFF, 0xE1, 0x00, 0x22, 'E', 'x', 'i', 'f', 0, 0,
        'M', 'M', 0, 0x2A, 0, 0, 0, 8,
        0, 1,
        0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, uint8_t(orientation), 0, 0,
        0, 0, 0, 0};
    return a;
}
std::vector<uint8_t> withOrientation(std::vector<uint8_t> jpeg, int o) {
    auto a = makeApp1(o);
    jpeg.insert(jpeg.begin() + 2, a.begin(), a.end());  // right after SOI
    return jpeg;
}
double psnr(const io::Image& a, const io::Image& b) {
    double se = 0; size_t n = 0;
    for (size_t i = 0; i < a.rgba.size(); ++i) {
        if (i % 4 == 3) continue;
        double d = double(a.rgba[i]) - b.rgba[i]; se += d * d; ++n;
    }
    if (se == 0) return 99;
    return 10 * std::log10(255.0 * 255.0 / (se / n));
}
}  // namespace

TEST(jpeg_roundtrip_psnr) {
    io::Image src = gradient(64, 32);
    auto jpg = io::encodeJpeg(src, 98);
    CHECK(!jpg.empty());
    io::Image out = io::decodeFull(jpg);
    CHECK(out.w == 64 && out.h == 32);
    CHECK(psnr(src, out) > 45.0);
}

TEST(png_roundtrip_exact) {
    io::Image src = gradient(16, 8);
    src.rgba[3] = 0; src.rgba[7] = 100;  // non-opaque alpha
    auto png = io::encodePng(src);
    io::Image out = io::decodeFull(png);
    CHECK(out.w == 16 && out.h == 8);
    CHECK(out.rgba == src.rgba);
}

TEST(sniff_formats) {
    CHECK(io::sniff(io::encodeJpeg(gradient(8, 8))) == io::Format::Jpeg);
    CHECK(io::sniff(io::encodePng(gradient(8, 8))) == io::Format::Png);
    CHECK(io::sniff({0, 1, 2}) == io::Format::Unknown);
}

TEST(exif_orientation_6_rotates) {
    io::Image src = gradient(64, 32);
    src.rgba[0] = 255; src.rgba[1] = 0; src.rgba[2] = 0;  // mark (0,0) red-ish
    auto jpg = withOrientation(io::encodeJpeg(src), 6);
    CHECK(io::exifOrientation(jpg) == 6);
    int w = 0, h = 0;
    CHECK(io::jpegSize(jpg, w, h) && w == 64 && h == 32);  // pre-orientation
    io::Image out = io::decodeFull(jpg);
    CHECK(out.w == 32 && out.h == 64);
    const uint8_t* p = &out.rgba[(size_t(0) * out.w + 31) * 4];  // (31,0)
    CHECK(p[0] > 200 && p[1] < 60);
}

TEST(exif_orientation_default_is_1) {
    CHECK(io::exifOrientation(io::encodeJpeg(gradient(8, 8))) == 1);
    CHECK(io::exifOrientation({0xFF, 0xD8, 0xFF, 0xE1, 0x00}) == 1);  // truncated
}

TEST(apply_orientation_all_8) {
    const int W = 6, H = 4;
    // expected destination of source (0,0) per EXIF spec, for a W x H source
    const int ex[9] = {0, 0, W - 1, W - 1, 0, 0, H - 1, H - 1, 0};
    const int ey[9] = {0, 0, 0, H - 1, H - 1, 0, 0, W - 1, W - 1};
    for (int o = 1; o <= 8; ++o) {
        io::Image im; im.w = W; im.h = H; im.rgba.assign(size_t(W) * H * 4, 0);
        im.rgba[0] = 255;  // marker at (0,0)
        io::applyOrientation(im, o);
        bool swap = o >= 5;
        CHECK(im.w == (swap ? H : W) && im.h == (swap ? W : H));
        CHECK(im.rgba[(size_t(ey[o]) * im.w + ex[o]) * 4] == 255);
        size_t marks = 0;
        for (size_t i = 0; i < im.rgba.size(); i += 4) marks += im.rgba[i] == 255;
        CHECK(marks == 1);
    }
}

TEST(exif_reinsert_resets_orientation) {
    auto src = withOrientation(io::encodeJpeg(gradient(64, 32)), 6);
    auto app1 = io::extractExifApp1(src);
    CHECK(!app1.empty());
    auto out = io::insertExifApp1(io::encodeJpeg(gradient(32, 64)), app1);
    CHECK(io::exifOrientation(out) == 1);
    CHECK(io::extractExifApp1(out).size() == app1.size());
}
