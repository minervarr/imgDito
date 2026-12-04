#include <cstdio>
#include "check.hh"
#include "export.hh"
#include "test_util.hh"

using namespace tu;

namespace {
wm::Spec logoBR() {
    io::Image logo; logo.w = logo.h = 8; logo.rgba.assign(8 * 8 * 4, 255);
    wm::Spec s; s.logo = wm::LogoSpec{logo, 20.0f}; s.marginPct = 0; return s;
}
}  // namespace

TEST(unique_output_path) {
    std::string d = makeTempDir();
    CHECK(xport::uniqueOutputPath(d, "a_wm", "jpg") == d + "/a_wm.jpg");
    io::writeFile(d + "/a_wm.jpg", {1});
    CHECK(xport::uniqueOutputPath(d, "a_wm", "jpg") == d + "/a_wm_1.jpg");
    io::writeFile(d + "/a_wm_1.jpg", {1});
    CHECK(xport::uniqueOutputPath(d, "a_wm", "jpg") == d + "/a_wm_2.jpg");
    const std::string u = "foto \xC3\xB1_wm";
    io::writeFile(d + "/" + u + ".png", {1});
    CHECK(xport::uniqueOutputPath(d, u, "png") == d + "/" + u + "_1.png");
}

TEST(export_jpeg_same_size_and_format) {
    std::string d = makeTempDir();
    io::writeFile(d + "/pic.jpg", withOrientation(io::encodeJpeg(gradient(64, 32)), 6));
    std::string out, err;
    CHECK(xport::exportImage(d + "/pic.jpg", logoBR(), d + "/out", out, err));
    CHECK(out == d + "/out/pic_wm.jpg");
    auto bytes = io::readFile(out);
    CHECK(io::sniff(bytes) == io::Format::Jpeg);
    CHECK(io::exifOrientation(bytes) == 1);
    CHECK(!io::extractExifApp1(bytes).empty());
    io::Image im = io::decodeFull(bytes);
    CHECK(im.w == 32 && im.h == 64);
}

TEST(export_never_overwrites) {
    std::string d = makeTempDir();
    io::writeFile(d + "/pic.png", io::encodePng(gradient(20, 20)));
    std::string a, b, err;
    CHECK(xport::exportImage(d + "/pic.png", wm::Spec{}, d, a, err));
    CHECK(xport::exportImage(d + "/pic.png", wm::Spec{}, d, b, err));
    CHECK(a == d + "/pic_wm.png" && b == d + "/pic_wm_1.png");
}

TEST(export_png_keeps_alpha) {
    std::string d = makeTempDir();
    io::Image im = gradient(40, 40);
    im.rgba[3] = 0;  // pixel (0,0) transparent, far from the bottom-right stamp
    io::writeFile(d + "/pic.png", io::encodePng(im));
    std::string out, err;
    CHECK(xport::exportImage(d + "/pic.png", logoBR(), d, out, err));
    auto bytes = io::readFile(out);
    CHECK(io::sniff(bytes) == io::Format::Png);
    io::Image o = io::decodeFull(bytes);
    CHECK(o.w == 40 && o.h == 40 && o.rgba[3] == 0);
}

TEST(export_missing_source_errors) {
    std::string d = makeTempDir(), out, err;
    CHECK(!xport::exportImage(d + "/nope.jpg", wm::Spec{}, d, out, err));
    CHECK(!err.empty());
}
