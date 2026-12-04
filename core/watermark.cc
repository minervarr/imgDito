#include "watermark.hh"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

#include <ft2build.h>
#include FT_FREETYPE_H

#include "img_decode.hh"

namespace wm {
namespace {

struct Font {
    std::mutex mu;  // FT_Face is not thread-safe
    FT_Library lib = nullptr;
    FT_Face face = nullptr;
    std::vector<uint8_t> data;  // FT_New_Memory_Face keeps pointing into this
};
Font& font() { static Font f; return f; }

// Premultiplied float-free RGBA stamp buffer.
struct Pix { std::vector<uint8_t> rgba; int w = 0, h = 0; };

Pix makePix(int w, int h) { Pix p; p.w = w; p.h = h; p.rgba.assign(size_t(w) * h * 4, 0); return p; }

std::vector<uint32_t> decodeUtf8(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = uint8_t(s[i]);
        int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (n < 0) { ++i; continue; }
        uint32_t cp = n == 0 ? c : c & (0x3F >> n);
        bool ok = true;
        for (int k = 1; k <= n; ++k) {
            if (i + k >= s.size() || (uint8_t(s[i + k]) & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (uint8_t(s[i + k]) & 0x3F);
        }
        i += ok ? n + 1 : 1;
        if (ok) out.push_back(cp);
    }
    return out;
}

// Rasterizes text into a straight-alpha RGBA buffer tightly sized to the ink + pen box.
bool renderText(const TextSpec& t, int px, Pix& out) {
    Font& f = font();
    std::lock_guard<std::mutex> lk(f.mu);
    if (!f.face) return false;
    FT_Set_Pixel_Sizes(f.face, 0, unsigned(std::max(1, px)));
    struct G { int x, y, w, h; std::vector<uint8_t> cov; };
    std::vector<G> glyphs;
    long pen = 0;  // 26.6
    FT_UInt prev = 0;
    int minX = 1 << 30, maxX = -(1 << 30), minY = 1 << 30, maxY = -(1 << 30);
    for (uint32_t cp : decodeUtf8(t.utf8)) {
        FT_UInt gi = FT_Get_Char_Index(f.face, cp);
        if (prev && gi) {
            FT_Vector k;
            if (FT_Get_Kerning(f.face, prev, gi, FT_KERNING_DEFAULT, &k) == 0) pen += k.x;
        }
        if (FT_Load_Glyph(f.face, gi, FT_LOAD_RENDER | FT_LOAD_NO_HINTING) != 0) continue;
        FT_GlyphSlot sl = f.face->glyph;
        G g{int((pen >> 6) + sl->bitmap_left), -sl->bitmap_top,
            int(sl->bitmap.width), int(sl->bitmap.rows), {}};
        g.cov.resize(size_t(g.w) * g.h);
        for (int y = 0; y < g.h; ++y)
            std::memcpy(&g.cov[size_t(y) * g.w], sl->bitmap.buffer + long(y) * sl->bitmap.pitch, size_t(g.w));
        if (g.w > 0 && g.h > 0) {
            minX = std::min(minX, g.x); maxX = std::max(maxX, g.x + g.w);
            minY = std::min(minY, g.y); maxY = std::max(maxY, g.y + g.h);
        }
        glyphs.push_back(std::move(g));
        pen += sl->advance.x;
        prev = gi;
    }
    if (maxX <= minX || maxY <= minY) return false;
    out = makePix(maxX - minX, maxY - minY);
    const uint32_t c = t.rgba;
    const unsigned cr = c >> 24, cg = (c >> 16) & 255, cb = (c >> 8) & 255, ca = c & 255;
    for (const G& g : glyphs)
        for (int y = 0; y < g.h; ++y)
            for (int x = 0; x < g.w; ++x) {
                unsigned cov = g.cov[size_t(y) * g.w + x];
                if (!cov) continue;
                uint8_t* p = &out.rgba[(size_t(g.y - minY + y) * out.w + (g.x - minX + x)) * 4];
                unsigned a = std::min(255u, p[3] + (cov * ca + 127) / 255);  // overlapping glyph edges accumulate
                p[0] = uint8_t(cr); p[1] = uint8_t(cg); p[2] = uint8_t(cb); p[3] = uint8_t(a);
            }
    return true;
}

// Scales a straight-alpha image via premultiplied resampling (no dark fringes).
Pix scaleLogo(const io::Image& src, int dw, int dh) {
    std::vector<uint8_t> pm(src.rgba);
    for (size_t i = 0; i < pm.size(); i += 4)
        for (int c = 0; c < 3; ++c) pm[i + c] = uint8_t((pm[i + c] * pm[i + 3] + 127) / 255);
    Pix out = makePix(dw, dh);
    resampleRGBA(pm.data(), src.w, src.h, out.rgba.data(), dw, dh);
    for (size_t i = 0; i < out.rgba.size(); i += 4) {
        unsigned a = out.rgba[i + 3];
        if (!a) { out.rgba[i] = out.rgba[i + 1] = out.rgba[i + 2] = 0; continue; }
        for (int c = 0; c < 3; ++c) out.rgba[i + c] = uint8_t(std::min(255u, (out.rgba[i + c] * 255u + a / 2) / a));
    }
    return out;
}

// Rotates (CCW, about center) with bilinear sampling in premultiplied space.
Pix rotate(const Pix& s, float deg) {
    const double th = deg * M_PI / 180.0, cs = std::cos(th), sn = std::sin(th);
    const int nw = int(std::ceil(std::abs(s.w * cs) + std::abs(s.h * sn) - 1e-6));
    const int nh = int(std::ceil(std::abs(s.w * sn) + std::abs(s.h * cs) - 1e-6));
    Pix o = makePix(std::max(1, nw), std::max(1, nh));
    const double scx = s.w / 2.0, scy = s.h / 2.0, dcx = o.w / 2.0, dcy = o.h / 2.0;
    auto fetch = [&](int x, int y, double out[4]) {
        if (x < 0 || y < 0 || x >= s.w || y >= s.h) { out[0] = out[1] = out[2] = out[3] = 0; return; }
        const uint8_t* p = &s.rgba[(size_t(y) * s.w + x) * 4];
        double a = p[3];
        out[0] = p[0] * a; out[1] = p[1] * a; out[2] = p[2] * a; out[3] = a;  // premultiply
    };
    for (int y = 0; y < o.h; ++y)
        for (int x = 0; x < o.w; ++x) {
            const double dx = x + 0.5 - dcx, dy = y + 0.5 - dcy;
            const double sx = scx + dx * cs - dy * sn - 0.5, sy = scy + dx * sn + dy * cs - 0.5;
            const int x0 = int(std::floor(sx)), y0 = int(std::floor(sy));
            const double fx = sx - x0, fy = sy - y0;
            double acc[4] = {0, 0, 0, 0}, v[4];
            for (int j = 0; j < 2; ++j)
                for (int i = 0; i < 2; ++i) {
                    fetch(x0 + i, y0 + j, v);
                    double w = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
                    for (int k = 0; k < 4; ++k) acc[k] += v[k] * w;
                }
            if (acc[3] < 0.5) continue;
            uint8_t* p = &o.rgba[(size_t(y) * o.w + x) * 4];
            p[0] = uint8_t(std::clamp(acc[0] / acc[3] + 0.5, 0.0, 255.0));
            p[1] = uint8_t(std::clamp(acc[1] / acc[3] + 0.5, 0.0, 255.0));
            p[2] = uint8_t(std::clamp(acc[2] / acc[3] + 0.5, 0.0, 255.0));
            p[3] = uint8_t(std::clamp(acc[3] + 0.5, 0.0, 255.0));
        }
    return o;
}

// "over" blit of a straight-alpha stamp into the straight-alpha layer, clipped.
void blit(io::Image& layer, const Pix& s, int ox, int oy) {
    for (int y = 0; y < s.h; ++y) {
        const int ly = oy + y;
        if (ly < 0 || ly >= layer.h) continue;
        for (int x = 0; x < s.w; ++x) {
            const int lx = ox + x;
            if (lx < 0 || lx >= layer.w) continue;
            const uint8_t* sp = &s.rgba[(size_t(y) * s.w + x) * 4];
            if (!sp[3]) continue;
            uint8_t* d = &layer.rgba[(size_t(ly) * layer.w + lx) * 4];
            if (!d[3] || sp[3] == 255) { std::memcpy(d, sp, 4); continue; }
            const unsigned sa = sp[3], dw = d[3] * (255 - sa), oa = sa * 255 + dw;
            for (int c = 0; c < 3; ++c) d[c] = uint8_t((sp[c] * sa * 255u + d[c] * dw + oa / 2) / oa);
            d[3] = uint8_t((oa + 127) / 255);
        }
    }
}

}  // namespace

bool loadFont(const std::vector<uint8_t>& ttf) {
    Font& f = font();
    std::lock_guard<std::mutex> lk(f.mu);
    if (ttf.empty()) return false;
    if (!f.lib && FT_Init_FreeType(&f.lib) != 0) { f.lib = nullptr; return false; }
    if (f.face) { FT_Done_Face(f.face); f.face = nullptr; }
    f.data = ttf;
    if (FT_New_Memory_Face(f.lib, f.data.data(), FT_Long(f.data.size()), 0, &f.face) != 0) { f.face = nullptr; return false; }
    return true;
}

bool isEmpty(const Spec& s) {
    const bool text = s.text && !s.text->utf8.empty();
    const bool logo = s.logo && s.logo->image.w > 0 && s.logo->image.h > 0;
    return !text && !logo;
}

io::Image renderLayer(const Spec& s, int w, int h) {
    io::Image layer;
    layer.w = std::max(0, w); layer.h = std::max(0, h);
    layer.rgba.assign(size_t(layer.w) * layer.h * 4, 0);
    if (isEmpty(s) || layer.w == 0 || layer.h == 0) return layer;

    const int shortSide = std::min(layer.w, layer.h);
    auto px = [&](float pct) { return int(std::lround(pct / 100.0f * shortSide)); };

    Pix text, logo;
    bool haveText = false, haveLogo = false;
    int textPx = 0;
    if (s.text && !s.text->utf8.empty()) {
        textPx = std::max(1, px(s.text->sizePct));
        haveText = renderText(*s.text, textPx, text);
    }
    if (s.logo && s.logo->image.w > 0 && s.logo->image.h > 0) {
        const int lw = std::max(1, px(s.logo->widthPct));
        const int lh = std::max(1, int(std::lround(double(lw) * s.logo->image.h / s.logo->image.w)));
        logo = scaleLogo(s.logo->image, lw, lh);
        haveLogo = true;
    }
    if (!haveText && !haveLogo) return layer;

    // Stamp: logo on top, text below, centered; gap = 0.25 * text size.
    const int gap = (haveText && haveLogo) ? int(std::lround(0.25 * textPx)) : 0;
    Pix stamp = makePix(std::max(haveLogo ? logo.w : 0, haveText ? text.w : 0),
                        (haveLogo ? logo.h : 0) + gap + (haveText ? text.h : 0));
    auto place = [&](const Pix& p, int y) {
        const int x0 = (stamp.w - p.w) / 2;
        for (int r = 0; r < p.h; ++r)
            std::memcpy(&stamp.rgba[(size_t(y + r) * stamp.w + x0) * 4], &p.rgba[size_t(r) * p.w * 4], size_t(p.w) * 4);
    };
    int y = 0;
    if (haveLogo) { place(logo, y); y += logo.h + gap; }
    if (haveText) place(text, y);

    const float op = std::clamp(s.opacity, 0.0f, 1.0f);
    for (size_t i = 3; i < stamp.rgba.size(); i += 4) stamp.rgba[i] = uint8_t(std::lround(stamp.rgba[i] * op));

    if (std::abs(std::fmod(s.rotationDeg, 360.0f)) > 0.01f) stamp = rotate(stamp, s.rotationDeg);

    if (s.tiled) {
        const double pw = stamp.w * 1.6, ph = stamp.h * 1.6;
        const double cx0 = (layer.w - stamp.w) / 2.0, cy0 = (layer.h - stamp.h) / 2.0;
        const int rows = int(std::ceil(cy0 / ph)) + 1;
        for (int r = -rows; r <= rows + 1 + int(layer.h / ph); ++r) {
            const double oy = cy0 + r * ph;
            if (oy >= layer.h || oy + stamp.h <= 0) continue;
            const double shift = (r & 1) ? pw / 2 : 0;
            const int cols = int(std::ceil((cx0 + pw) / pw)) + 1;
            for (int c = -cols - 1; c <= cols + 1 + int(layer.w / pw); ++c) {
                const double ox = cx0 + c * pw + shift;
                if (ox >= layer.w || ox + stamp.w <= 0) continue;
                blit(layer, stamp, int(std::lround(ox)), int(std::lround(oy)));
            }
        }
        return layer;
    }

    const int m = px(s.marginPct);
    int ox, oy;
    switch (s.anchor) {
        case Anchor::TL: case Anchor::L: case Anchor::BL: ox = m; break;
        case Anchor::T: case Anchor::C: case Anchor::B: ox = (layer.w - stamp.w) / 2; break;
        default: ox = layer.w - m - stamp.w; break;
    }
    switch (s.anchor) {
        case Anchor::TL: case Anchor::T: case Anchor::TR: oy = m; break;
        case Anchor::L: case Anchor::C: case Anchor::R: oy = (layer.h - stamp.h) / 2; break;
        default: oy = layer.h - m - stamp.h; break;
    }
    blit(layer, stamp, ox, oy);
    return layer;
}

}  // namespace wm
