#include "image_io.hh"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include <turbojpeg.h>
#include "stb_image.h"
#include "stb_image_write.h"  // implementation lives in image_io_stbw.cc

namespace io {

std::vector<uint8_t> readFile(const std::string& path) {
    std::vector<uint8_t> out;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return out;
    if (std::fseek(f, 0, SEEK_END) == 0) {
        long n = std::ftell(f);
        if (n > 0 && std::fseek(f, 0, SEEK_SET) == 0) {
            out.resize(size_t(n));
            if (std::fread(out.data(), 1, out.size(), f) != out.size()) out.clear();
        }
    }
    std::fclose(f);
    return out;
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& bytes) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    ok = (std::fclose(f) == 0) && ok;
    return ok;
}

Format sniff(const std::vector<uint8_t>& b) {
    if (b.size() >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return Format::Jpeg;
    static const uint8_t png[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    if (b.size() >= 8 && std::memcmp(b.data(), png, 8) == 0) return Format::Png;
    return Format::Unknown;
}

// ---- EXIF ----------------------------------------------------------------

namespace {
struct Seg { size_t start; size_t end; };  // [start,end): marker bytes through payload

// Finds the Exif APP1 segment. All reads bounds-checked.
bool findExifSeg(const std::vector<uint8_t>& j, Seg& seg) {
    if (j.size() < 4 || j[0] != 0xFF || j[1] != 0xD8) return false;
    size_t p = 2;
    while (p + 4 <= j.size()) {
        if (j[p] != 0xFF) return false;
        uint8_t m = j[p + 1];
        if (m == 0xFF) { ++p; continue; }
        if (m == 0xD9 || m == 0xDA) return false;  // EOI / SOS: no more headers
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { p += 2; continue; }
        size_t len = (size_t(j[p + 2]) << 8) | j[p + 3];
        if (len < 2 || p + 2 + len > j.size()) return false;
        if (m == 0xE1 && len >= 8 && std::memcmp(&j[p + 4], "Exif\0\0", 6) == 0) {
            seg = {p, p + 2 + len};
            return true;
        }
        p += 2 + len;
    }
    return false;
}

// Locates the orientation value inside the segment. pos = file offset of the 16-bit value.
bool findOrientation(const std::vector<uint8_t>& j, const Seg& s, size_t& pos, bool& be) {
    size_t t = s.start + 10;  // TIFF header
    if (t + 8 > s.end) return false;
    if (j[t] == 'M' && j[t + 1] == 'M') be = true;
    else if (j[t] == 'I' && j[t + 1] == 'I') be = false;
    else return false;
    auto r16 = [&](size_t o, uint32_t& v) {
        if (o + 2 > s.end) return false;
        v = be ? (j[o] << 8 | j[o + 1]) : (j[o + 1] << 8 | j[o]);
        return true;
    };
    auto r32 = [&](size_t o, uint32_t& v) {
        if (o + 4 > s.end) return false;
        v = be ? (uint32_t(j[o]) << 24 | j[o + 1] << 16 | j[o + 2] << 8 | j[o + 3])
               : (uint32_t(j[o + 3]) << 24 | j[o + 2] << 16 | j[o + 1] << 8 | j[o]);
        return true;
    };
    uint32_t magic, ifd, n;
    if (!r16(t + 2, magic) || magic != 42 || !r32(t + 4, ifd)) return false;
    size_t e = t + ifd;
    if (e < t || !r16(e, n)) return false;
    e += 2;
    for (uint32_t i = 0; i < n; ++i, e += 12) {
        uint32_t tag, type, cnt;
        if (!r16(e, tag) || !r16(e + 2, type) || !r32(e + 4, cnt)) return false;
        if (tag == 0x0112) {
            if (type != 3 || cnt != 1 || e + 10 > s.end) return false;
            pos = e + 8;
            return true;
        }
    }
    return false;
}
}  // namespace

int exifOrientation(const std::vector<uint8_t>& jpeg) {
    Seg s; size_t pos; bool be;
    if (!findExifSeg(jpeg, s) || !findOrientation(jpeg, s, pos, be)) return 1;
    int v = be ? (jpeg[pos] << 8 | jpeg[pos + 1]) : (jpeg[pos + 1] << 8 | jpeg[pos]);
    return (v >= 1 && v <= 8) ? v : 1;
}

std::vector<uint8_t> extractExifApp1(const std::vector<uint8_t>& jpeg) {
    Seg s;
    if (!findExifSeg(jpeg, s)) return {};
    return std::vector<uint8_t>(jpeg.begin() + s.start, jpeg.begin() + s.end);
}

std::vector<uint8_t> insertExifApp1(std::vector<uint8_t> jpeg, std::vector<uint8_t> app1) {
    if (jpeg.size() < 2 || app1.empty()) return jpeg;
    // rewrite orientation to 1 in our copy
    Seg own{0, app1.size()};
    size_t pos; bool be;
    // findOrientation works on a vector whose segment starts at s.start; wrap app1 as such.
    if (findOrientation(app1, own, pos, be)) {
        if (be) { app1[pos] = 0; app1[pos + 1] = 1; } else { app1[pos] = 1; app1[pos + 1] = 0; }
    }
    Seg old;
    if (findExifSeg(jpeg, old)) jpeg.erase(jpeg.begin() + old.start, jpeg.begin() + old.end);
    size_t at = 2;  // after SOI, but behind a JFIF APP0 if present
    if (jpeg.size() >= 6 && jpeg[2] == 0xFF && jpeg[3] == 0xE0) {
        size_t len = (size_t(jpeg[4]) << 8) | jpeg[5];
        if (2 + 2 + len <= jpeg.size()) at = 2 + 2 + len;
    }
    jpeg.insert(jpeg.begin() + at, app1.begin(), app1.end());
    return jpeg;
}

bool jpegSize(const std::vector<uint8_t>& jpeg, int& w, int& h) {
    tjhandle t = tjInitDecompress();
    if (!t) return false;
    int ss, cs;
    bool ok = tjDecompressHeader3(t, jpeg.data(), (unsigned long)jpeg.size(), &w, &h, &ss, &cs) == 0;
    tjDestroy(t);
    return ok;
}

// ---- orientation -----------------------------------------------------------

void applyOrientation(Image& im, int o) {
    if (o <= 1 || o > 8 || im.w <= 0 || im.h <= 0) return;
    const int w = im.w, h = im.h;
    const bool swap = o >= 5;
    const int nw = swap ? h : w, nh = swap ? w : h;
    std::vector<uint8_t> out(im.rgba.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int dx, dy;
            switch (o) {
                case 2: dx = w - 1 - x; dy = y; break;
                case 3: dx = w - 1 - x; dy = h - 1 - y; break;
                case 4: dx = x; dy = h - 1 - y; break;
                case 5: dx = y; dy = x; break;
                case 6: dx = h - 1 - y; dy = x; break;
                case 7: dx = h - 1 - y; dy = w - 1 - x; break;
                default: dx = y; dy = w - 1 - x; break;  // 8
            }
            std::memcpy(&out[(size_t(dy) * nw + dx) * 4], &im.rgba[(size_t(y) * w + x) * 4], 4);
        }
    im.rgba.swap(out);
    im.w = nw; im.h = nh;
}

// ---- decode / encode ---------------------------------------------------------

Image decodeFull(const std::vector<uint8_t>& bytes) {
    Image im;
    Format f = sniff(bytes);
    if (f == Format::Jpeg) {
        tjhandle t = tjInitDecompress();
        if (!t) return im;
        int w, h, ss, cs;
        if (tjDecompressHeader3(t, bytes.data(), (unsigned long)bytes.size(), &w, &h, &ss, &cs) == 0 && w > 0 && h > 0) {
            im.rgba.resize(size_t(w) * h * 4);
            if (tjDecompress2(t, bytes.data(), (unsigned long)bytes.size(), im.rgba.data(), w, 0, h,
                              TJPF_RGBA, TJFLAG_ACCURATEDCT) == 0) {
                im.w = w; im.h = h;
            } else {
                im.rgba.clear();
            }
        }
        tjDestroy(t);
        if (im.w) applyOrientation(im, exifOrientation(bytes));
    } else if (f == Format::Png) {
        int w, h, n;
        stbi_uc* p = stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &n, 4);
        if (p) {
            im.rgba.assign(p, p + size_t(w) * h * 4);
            im.w = w; im.h = h;
            stbi_image_free(p);
        }
    }
    return im;
}

std::vector<uint8_t> encodeJpeg(const Image& img, int quality) {
    std::vector<uint8_t> out;
    if (img.w <= 0 || img.h <= 0 || img.rgba.size() < size_t(img.w) * img.h * 4) return out;
    tjhandle t = tjInitCompress();
    if (!t) return out;
    unsigned char* buf = nullptr;
    unsigned long sz = 0;
    if (tjCompress2(t, img.rgba.data(), img.w, 0, img.h, TJPF_RGBA, &buf, &sz, TJSAMP_444, quality,
                    TJFLAG_ACCURATEDCT) == 0)
        out.assign(buf, buf + sz);
    if (buf) tjFree(buf);
    tjDestroy(t);
    return out;
}

std::vector<uint8_t> encodePng(const Image& img) {
    std::vector<uint8_t> out;
    if (img.w <= 0 || img.h <= 0) return out;
    stbi_write_png_to_func(
        [](void* ctx, void* data, int size) {
            auto* v = static_cast<std::vector<uint8_t>*>(ctx);
            auto* p = static_cast<uint8_t*>(data);
            v->insert(v->end(), p, p + size);
        },
        &out, img.w, img.h, 4, img.rgba.data(), img.w * 4);
    return out;
}

}  // namespace io
