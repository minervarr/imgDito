#include "pdf_writer.hh"

#include <cstdio>
#include <cstring>

#include <zlib.h>

#include "compose.hh"
#include "image_io.hh"

namespace pdf {
namespace {

std::string num(double v) {
    char b[48];
    std::snprintf(b, sizeof b, "%.4f", v);
    std::string s = b;
    if (s.find('.') != std::string::npos) {
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    return s == "-0" ? "0" : s;
}

// Streaming Flate: fill(y, rowBuf) produces each row; nothing else is buffered.
template <class Fill>
bool deflateRows(int h, size_t rowBytes, Fill fill, std::vector<uint8_t>& out) {
    z_stream z{};
    if (deflateInit(&z, 6) != Z_OK) return false;
    std::vector<uint8_t> row(rowBytes), chunk(1 << 16);
    auto drain = [&](int flush) {
        int rc;
        do {
            z.next_out = chunk.data(); z.avail_out = uInt(chunk.size());
            rc = deflate(&z, flush);
            out.insert(out.end(), chunk.data(), chunk.data() + (chunk.size() - z.avail_out));
        } while (z.avail_out == 0);
        return rc;
    };
    for (int y = 0; y < h; ++y) {
        fill(y, row.data());
        z.next_in = row.data(); z.avail_in = uInt(rowBytes);
        drain(Z_NO_FLUSH);
    }
    z.next_in = nullptr; z.avail_in = 0;
    bool ok = drain(Z_FINISH) == Z_STREAM_END;
    deflateEnd(&z);
    return ok;
}

class Out {
public:
    explicit Out(FILE* f) : f_(f) {}
    void write(const void* p, size_t n) { if (n && std::fwrite(p, 1, n, f_) != n) bad_ = true; pos_ += n; }
    void write(const std::string& s) { write(s.data(), s.size()); }
    size_t pos() const { return pos_; }
    bool bad() const { return bad_; }
private:
    FILE* f_; size_t pos_ = 0; bool bad_ = false;
};

struct Doc {
    Out out;
    std::vector<size_t> offsets = std::vector<size_t>(3, 0);  // index = object number; 1,2 reserved
    int next = 3;
    explicit Doc(FILE* f) : out(f) {}
    int alloc() { offsets.resize(size_t(next) + 1); return next++; }
    void begin(int id) { offsets[size_t(id)] = out.pos(); out.write(std::to_string(id) + " 0 obj\n"); }
    void end() { out.write("endobj\n"); }
    void stream(int id, const std::string& dict, const void* data, size_t n) {
        begin(id);
        out.write("<< " + dict + " /Length " + std::to_string(n) + " >>\nstream\n");
        out.write(data, n);
        out.write("\nendstream\n");
        end();
    }
};

struct JpegInfo { int comps = 0; bool adobe = false; };
bool scanJpeg(const std::vector<uint8_t>& j, JpegInfo& info) {
    size_t p = 2;
    while (p + 4 <= j.size()) {
        if (j[p] != 0xFF) return false;
        uint8_t m = j[p + 1];
        if (m == 0xFF) { ++p; continue; }
        if (m == 0xD9 || m == 0xDA) break;
        if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { p += 2; continue; }
        size_t len = (size_t(j[p + 2]) << 8) | j[p + 3];
        if (len < 2 || p + 2 + len > j.size()) return false;
        if (m == 0xEE && len >= 7 && std::memcmp(&j[p + 4], "Adobe", 5) == 0) info.adobe = true;
        if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC && len >= 8) info.comps = j[p + 9];
        p += 2 + len;
    }
    return info.comps == 1 || info.comps == 3 || info.comps == 4;
}

}  // namespace

void orientationMatrix(int o, float W, float H, float m[6]) {
    static const float t[9][6] = {
        {1, 0, 0, 1, 0, 0}, {1, 0, 0, 1, 0, 0},  // unused row 0; o=1
        {-1, 0, 0, 1, 1, 0},   // 2: [-W 0 0 H W 0]
        {-1, 0, 0, -1, 1, 1},  // 3: [-W 0 0 -H W H]
        {1, 0, 0, -1, 0, 1},   // 4: [W 0 0 -H 0 H]
        {0, -1, -1, 0, 1, 1},  // 5: [0 -H -W 0 W H]
        {0, -1, 1, 0, 0, 1},   // 6: [0 -H W 0 0 H]
        {0, 1, 1, 0, 0, 0},    // 7: [0 H W 0 0 0]
        {0, 1, -1, 0, 1, 0},   // 8: [0 H -W 0 W 0]
    };
    if (o < 1 || o > 8) o = 1;
    // a,c scale by W; b,d by H; e by W; f by H. Entry layout: a b c d e f -> (W,H,W,H,W,H)
    const float s[6] = {W, H, W, H, W, H};
    for (int i = 0; i < 6; ++i) m[i] = t[o][i] * s[i];
}

bool writeImagesPdf(const std::vector<PageSource>& pages, const wm::Spec& spec,
                    const std::string& outPath, std::string& err, Progress progress) {
    err.clear();
    if (pages.empty()) { err = "no pages"; return false; }
    const std::string tmp = outPath + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) { err = "cannot create " + tmp; return false; }
    Doc doc(f);
    doc.out.write("%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");
    std::vector<int> pageIds;
    const bool withWm = !wm::isEmpty(spec);
    const double k = 72.0 / kDpi;

    auto fail = [&](const std::string& m) {
        err = m;
        std::fclose(f);
        std::remove(tmp.c_str());
        return false;
    };

    for (size_t i = 0; i < pages.size(); ++i) {
        const std::string& path = pages[i].path;
        std::vector<uint8_t> bytes = io::readFile(path);
        if (bytes.empty()) return fail("cannot read: " + path);
        const io::Format fmt = io::sniff(bytes);

        int pw = 0, ph = 0;          // oriented pixel size
        int imgId = doc.alloc();
        float m[6];
        if (fmt == io::Format::Jpeg) {
            int w, h;
            JpegInfo info;
            if (!io::jpegSize(bytes, w, h) || !scanJpeg(bytes, info)) return fail("unsupported JPEG: " + path);
            const int o = io::exifOrientation(bytes);
            pw = o >= 5 ? h : w; ph = o >= 5 ? w : h;
            orientationMatrix(o, float(pw * k), float(ph * k), m);
            const char* cs = info.comps == 1 ? "/DeviceGray" : info.comps == 3 ? "/DeviceRGB" : "/DeviceCMYK";
            std::string d = "/Type /XObject /Subtype /Image /Width " + std::to_string(w) + " /Height " + std::to_string(h) +
                            " /ColorSpace " + cs + " /BitsPerComponent 8 /Filter /DCTDecode";
            if (info.comps == 4 && info.adobe) d += " /Decode [1 0 1 0 1 0 1 0]";
            doc.stream(imgId, d, bytes.data(), bytes.size());
        } else if (fmt == io::Format::Png) {
            io::Image im = io::decodeFull(bytes);
            bytes = {}; bytes.shrink_to_fit();
            if (im.w <= 0) return fail("cannot decode: " + path);
            pw = im.w; ph = im.h;
            orientationMatrix(1, float(pw * k), float(ph * k), m);
            std::vector<uint8_t> z;
            const uint8_t* src = im.rgba.data();
            if (!deflateRows(im.h, size_t(im.w) * 3, [&](int y, uint8_t* row) {
                    const uint8_t* p = src + size_t(y) * im.w * 4;
                    for (int x = 0; x < im.w; ++x, p += 4) {  // flatten onto white
                        const unsigned a = p[3];
                        for (int c = 0; c < 3; ++c) row[x * 3 + c] = uint8_t((p[c] * a + 255 * (255 - a) + 127) / 255);
                    }
                }, z))
                return fail("deflate failed");
            doc.stream(imgId, "/Type /XObject /Subtype /Image /Width " + std::to_string(im.w) + " /Height " + std::to_string(im.h) +
                              " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode", z.data(), z.size());
        } else {
            return fail("unsupported image: " + path);
        }

        const std::string W = num(pw * k), H = num(ph * k);
        std::string content = "q";
        for (int j = 0; j < 6; ++j) content += " " + num(m[j]);
        content += " cm /Im0 Do Q\n";
        std::string xobjs = "/Im0 " + std::to_string(imgId) + " 0 R";

        if (withWm) {
            io::Image layer = wm::renderLayer(spec, pw, ph);
            std::vector<uint8_t> zc, za;
            const uint8_t* L = layer.rgba.data();
            bool ok = deflateRows(ph, size_t(pw) * 3, [&](int y, uint8_t* row) {
                          const uint8_t* p = L + size_t(y) * pw * 4;
                          for (int x = 0; x < pw; ++x, p += 4) { row[x * 3] = p[0]; row[x * 3 + 1] = p[1]; row[x * 3 + 2] = p[2]; }
                      }, zc) &&
                      deflateRows(ph, size_t(pw), [&](int y, uint8_t* row) {
                          const uint8_t* p = L + size_t(y) * pw * 4 + 3;
                          for (int x = 0; x < pw; ++x, p += 4) row[x] = *p;
                      }, za);
            layer = io::Image{};
            if (!ok) return fail("deflate failed");
            const int wmId = doc.alloc(), smId = doc.alloc();
            const std::string dims = " /Width " + std::to_string(pw) + " /Height " + std::to_string(ph);
            doc.stream(smId, "/Type /XObject /Subtype /Image" + dims + " /ColorSpace /DeviceGray /BitsPerComponent 8 /Filter /FlateDecode",
                       za.data(), za.size());
            doc.stream(wmId, "/Type /XObject /Subtype /Image" + dims + " /ColorSpace /DeviceRGB /BitsPerComponent 8 /Filter /FlateDecode /SMask " +
                             std::to_string(smId) + " 0 R", zc.data(), zc.size());
            content += "q " + W + " 0 0 " + H + " 0 0 cm /Wm0 Do Q\n";
            xobjs += " /Wm0 " + std::to_string(wmId) + " 0 R";
        }

        const int contId = doc.alloc(), pageId = doc.alloc();
        doc.stream(contId, "", content.data(), content.size());
        doc.begin(pageId);
        doc.out.write("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + W + " " + H + "] /Resources << /XObject << " + xobjs +
                      " >> >> /Contents " + std::to_string(contId) + " 0 R >>\n");
        doc.end();
        pageIds.push_back(pageId);
        if (progress) progress(int(i) + 1, int(pages.size()));
        if (doc.out.bad()) return fail("write error");
    }

    doc.offsets[1] = doc.out.pos();
    doc.out.write("1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    doc.offsets[2] = doc.out.pos();
    std::string kids;
    for (int id : pageIds) kids += std::to_string(id) + " 0 R ";
    doc.out.write("2 0 obj\n<< /Type /Pages /Kids [" + kids + "] /Count " + std::to_string(pageIds.size()) + " >>\nendobj\n");

    const size_t xref = doc.out.pos();
    const int n = doc.next;
    doc.out.write("xref\n0 " + std::to_string(n) + "\n0000000000 65535 f \n");
    for (int i = 1; i < n; ++i) {
        char line[32];
        std::snprintf(line, sizeof line, "%010zu 00000 n \n", doc.offsets[size_t(i)]);
        doc.out.write(line, 20);
    }
    doc.out.write("trailer\n<< /Size " + std::to_string(n) + " /Root 1 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n");

    const bool bad = doc.out.bad();
    if (std::fclose(f) != 0 || bad) { std::remove(tmp.c_str()); err = "write error"; return false; }
    if (std::rename(tmp.c_str(), outPath.c_str()) != 0) { std::remove(tmp.c_str()); err = "cannot rename to " + outPath; return false; }
    return true;
}

}  // namespace pdf
