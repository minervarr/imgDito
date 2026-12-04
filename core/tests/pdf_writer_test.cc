#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include "check.hh"
#include "pdf_writer.hh"
#include "test_util.hh"

using namespace tu;

namespace {
std::string slurp(const std::string& path) {
    auto b = io::readFile(path);
    return std::string(b.begin(), b.end());
}
bool fileExists(const std::string& p) { FILE* f = std::fopen(p.c_str(), "rb"); if (f) std::fclose(f); return f != nullptr; }
int sh(const std::string& cmd) { return std::system((cmd + " >/dev/null 2>&1").c_str()); }
std::string shOut(const std::string& cmd, const std::string& tmp) {
    std::string f = tmp + "/sh.out";
    std::system((cmd + " >" + f + " 2>&1").c_str());
    return slurp(f);
}
wm::Spec logoSpec() {
    io::Image logo; logo.w = logo.h = 8; logo.rgba.assign(8 * 8 * 4, 255);
    wm::Spec s; s.logo = wm::LogoSpec{logo, 10.0f}; return s;
}
}  // namespace

TEST(pdf_two_pages_valid) {
    std::string d = makeTempDir();
    auto jpg = io::encodeJpeg(gradient(64, 32));
    io::writeFile(d + "/a.jpg", jpg);
    io::writeFile(d + "/b.png", io::encodePng(gradient(40, 40)));
    std::string err; int last = 0;
    CHECK(pdf::writeImagesPdf({{d + "/a.jpg"}, {d + "/b.png"}}, wm::Spec{}, d + "/out.pdf", err,
                              [&](int done, int total) { CHECK(total == 2); last = done; }));
    CHECK(last == 2);
    CHECK(sh("qpdf --check " + d + "/out.pdf") == 0);
    CHECK(shOut("qpdf --show-npages " + d + "/out.pdf", d).find("2") == 0);
}

TEST(pdf_jpeg_bytes_identical) {
    std::string d = makeTempDir();
    auto jpg = io::encodeJpeg(gradient(64, 32));
    io::writeFile(d + "/a.jpg", jpg);
    std::string err;
    CHECK(pdf::writeImagesPdf({{d + "/a.jpg"}}, wm::Spec{}, d + "/out.pdf", err));
    CHECK(sh("pdfimages -j " + d + "/out.pdf " + d + "/prefix") == 0);
    CHECK(io::readFile(d + "/prefix-000.jpg") == jpg);
}

TEST(pdf_page_size_150dpi) {
    std::string d = makeTempDir();
    io::writeFile(d + "/a.jpg", io::encodeJpeg(gradient(300, 150)));
    std::string err;
    CHECK(pdf::writeImagesPdf({{d + "/a.jpg"}}, wm::Spec{}, d + "/out.pdf", err));
    CHECK(slurp(d + "/out.pdf").find("/MediaBox [0 0 144 72]") != std::string::npos);
}

TEST(pdf_orientation_6_uses_cm) {
    std::string d = makeTempDir();
    io::writeFile(d + "/a.jpg", withOrientation(io::encodeJpeg(gradient(64, 32)), 6));
    std::string err;
    CHECK(pdf::writeImagesPdf({{d + "/a.jpg"}}, wm::Spec{}, d + "/out.pdf", err));
    CHECK(slurp(d + "/out.pdf").find("/MediaBox [0 0 15.36 30.72]") != std::string::npos);
    CHECK(sh("qpdf --check " + d + "/out.pdf") == 0);
}

TEST(pdf_orientation_matrices_map_corners) {
    const float W = 30, H = 20;
    // where the stored image's top-left (0,1) and top-right (1,1) must land, per EXIF orientation
    const float tl[9][2] = {{}, {0, H}, {W, H}, {W, 0}, {0, 0}, {0, H}, {W, H}, {W, 0}, {0, 0}};
    const float tr[9][2] = {{}, {W, H}, {0, H}, {0, 0}, {W, 0}, {0, 0}, {W, 0}, {W, H}, {0, H}};
    for (int o = 1; o <= 8; ++o) {
        float m[6];
        pdf::orientationMatrix(o, W, H, m);
        auto map = [&](float x, float y, float& ox, float& oy) { ox = m[0] * x + m[2] * y + m[4]; oy = m[1] * x + m[3] * y + m[5]; };
        float x, y;
        map(0, 1, x, y); CHECK(std::abs(x - tl[o][0]) < 1e-3 && std::abs(y - tl[o][1]) < 1e-3);
        map(1, 1, x, y); CHECK(std::abs(x - tr[o][0]) < 1e-3 && std::abs(y - tr[o][1]) < 1e-3);
    }
}

TEST(pdf_png_with_alpha) {
    std::string d = makeTempDir();
    io::Image im = gradient(20, 20);
    for (size_t i = 3; i < im.rgba.size(); i += 8) im.rgba[i] = 0;
    io::writeFile(d + "/a.png", io::encodePng(im));
    std::string err;
    CHECK(pdf::writeImagesPdf({{d + "/a.png"}}, wm::Spec{}, d + "/out.pdf", err));
    CHECK(sh("qpdf --check " + d + "/out.pdf") == 0);
}

TEST(pdf_watermark_adds_smask) {
    std::string d = makeTempDir();
    io::writeFile(d + "/a.jpg", io::encodeJpeg(gradient(200, 100)));
    std::string err;
    CHECK(pdf::writeImagesPdf({{d + "/a.jpg"}}, logoSpec(), d + "/wm.pdf", err));
    CHECK(slurp(d + "/wm.pdf").find("/SMask") != std::string::npos);
    CHECK(sh("qpdf --check " + d + "/wm.pdf") == 0);
    CHECK(pdf::writeImagesPdf({{d + "/a.jpg"}}, wm::Spec{}, d + "/plain.pdf", err));
    CHECK(slurp(d + "/plain.pdf").find("/SMask") == std::string::npos);
}

TEST(pdf_missing_file_errors) {
    std::string d = makeTempDir();
    std::string err;
    CHECK(!pdf::writeImagesPdf({{d + "/nope.jpg"}}, wm::Spec{}, d + "/out.pdf", err));
    CHECK(!err.empty());
    CHECK(!fileExists(d + "/out.pdf"));
    CHECK(!fileExists(d + "/out.pdf.tmp"));
}
