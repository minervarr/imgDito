#include <chrono>
#include <algorithm>
#include "check.hh"
#include "compose.hh"
#include "watermark.hh"

namespace {
io::Image solid(int w, int h, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    io::Image im; im.w = w; im.h = h; im.rgba.resize(size_t(w) * h * 4);
    for (size_t i = 0; i < im.rgba.size(); i += 4) { im.rgba[i] = r; im.rgba[i + 1] = g; im.rgba[i + 2] = b; im.rgba[i + 3] = a; }
    return im;
}
uint8_t alphaAt(const io::Image& l, int x, int y) { return l.rgba[(size_t(y) * l.w + x) * 4 + 3]; }
struct Box { int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1; bool any() const { return x1 >= 0; } };
Box bbox(const io::Image& l) {
    Box b;
    for (int y = 0; y < l.h; ++y)
        for (int x = 0; x < l.w; ++x)
            if (alphaAt(l, x, y)) { b.x0 = std::min(b.x0, x); b.y0 = std::min(b.y0, y); b.x1 = std::max(b.x1, x); b.y1 = std::max(b.y1, y); }
    return b;
}
void ensureFont() {
    static bool done = false;
    if (done) return;
    auto ttf = io::readFile(std::string(IMGDITO_SOURCE_DIR) + "/assets/fonts/Inter-SemiBold.ttf");
    CHECK(!ttf.empty());
    CHECK(wm::loadFont(ttf));
    done = true;
}
wm::Spec logoSpec(float widthPct, float opacity = 0.5f) {
    wm::Spec s; s.logo = wm::LogoSpec{solid(10, 10, 255, 0, 0), widthPct};
    s.opacity = opacity; s.marginPct = 0; return s;
}
}  // namespace

TEST(empty_spec_is_transparent) {
    wm::Spec s;
    CHECK(wm::isEmpty(s));
    io::Image l = wm::renderLayer(s, 100, 50);
    CHECK(l.w == 100 && l.h == 50 && l.rgba.size() == size_t(100) * 50 * 4);
    for (size_t i = 3; i < l.rgba.size(); i += 4) CHECK(l.rgba[i] == 0);
    wm::Spec t; t.text = wm::TextSpec{};  // empty string, no logo
    CHECK(wm::isEmpty(t));
}

TEST(logo_only_br_position) {
    io::Image l = wm::renderLayer(logoSpec(10.0f, 0.5f), 200, 100);
    Box b = bbox(l);
    CHECK(b.any() && b.x0 >= 190 && b.y0 >= 90 && b.x1 == 199 && b.y1 == 99);
    int a = alphaAt(l, 195, 95);
    CHECK(a >= 126 && a <= 130);
    CHECK(l.rgba[(size_t(95) * 200 + 195) * 4] > 250);  // red
}

TEST(opacity_scales_alpha) {
    io::Image l = wm::renderLayer(logoSpec(10.0f, 0.25f), 200, 100);
    int mx = 0;
    for (size_t i = 3; i < l.rgba.size(); i += 4) mx = std::max<int>(mx, l.rgba[i]);
    CHECK(mx >= 62 && mx <= 66);
}

TEST(text_renders_pixels) {
    ensureFont();
    wm::Spec s; s.text = wm::TextSpec{"WM", 0xFFFFFFFF, 10.0f};
    CHECK(!wm::isEmpty(s));
    io::Image l = wm::renderLayer(s, 200, 100);
    Box b = bbox(l);
    CHECK(b.any());
    CHECK(b.x0 >= 100 && b.y0 >= 50);
}

TEST(text_utf8_renders) {
    ensureFont();
    wm::Spec s; s.text = wm::TextSpec{"\xC2\xA9 imgDito \xC3\xB1", 0xFFFFFFFF, 8.0f};
    CHECK(bbox(wm::renderLayer(s, 400, 200)).any());
}

TEST(scale_invariance) {
    ensureFont();
    wm::Spec s; s.text = wm::TextSpec{"WM", 0xFFFFFFFF, 10.0f};
    s.logo = wm::LogoSpec{solid(10, 10, 255, 0, 0), 10.0f};
    Box a = bbox(wm::renderLayer(s, 200, 100));
    Box b = bbox(wm::renderLayer(s, 400, 200));
    CHECK(a.any() && b.any());
    CHECK(std::abs(b.x0 - 2 * a.x0) <= 2 && std::abs(b.y0 - 2 * a.y0) <= 2);
    CHECK(std::abs(b.x1 - 2 * a.x1) <= 2 && std::abs(b.y1 - 2 * a.y1) <= 2);
}

TEST(tiled_covers_quadrants) {
    wm::Spec s = logoSpec(10.0f); s.tiled = true;
    io::Image l = wm::renderLayer(s, 200, 100);
    bool q[4] = {false, false, false, false};
    for (int y = 0; y < 100; ++y)
        for (int x = 0; x < 200; ++x)
            if (alphaAt(l, x, y)) q[(y >= 50) * 2 + (x >= 100)] = true;
    CHECK(q[0] && q[1] && q[2] && q[3]);
}

TEST(rotation_changes_footprint) {
    wm::Spec s = logoSpec(10.0f); s.rotationDeg = 45.0f; s.anchor = wm::Anchor::C;
    Box b = bbox(wm::renderLayer(s, 200, 100));
    // a 10x10 square rotated 45deg spans ~14 px, centered
    CHECK(b.x1 - b.x0 >= 12 && b.x1 - b.x0 <= 16);
    CHECK(b.x0 > 90 && b.x1 < 110);
}

TEST(compose_over_math) {
    io::Image dst = solid(1, 1, 0, 0, 0, 255);
    io::Image layer = solid(1, 1, 255, 255, 255, 128);
    compose::over(dst, layer);
    CHECK(std::abs(dst.rgba[0] - 128) <= 1 && std::abs(dst.rgba[1] - 128) <= 1 && std::abs(dst.rgba[2] - 128) <= 1);
    CHECK(dst.rgba[3] == 255);
}

TEST(compose_transparent_layer_leaves_dst) {
    io::Image dst = solid(2, 2, 10, 20, 30, 77);
    io::Image before = dst;
    compose::over(dst, solid(2, 2, 255, 255, 255, 0));
    CHECK(dst.rgba == before.rgba);
}

#ifdef NDEBUG
TEST(render_layer_large_image_fast) {
    auto t0 = std::chrono::steady_clock::now();
    io::Image l = wm::renderLayer(logoSpec(10.0f), 8000, 6000);
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    CHECK(l.w == 8000 && l.h == 6000);
    CHECK(s < 1.5);
}
#endif
