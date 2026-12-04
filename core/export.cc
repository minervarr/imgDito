#include "export.hh"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "compose.hh"
#include "image_io.hh"

namespace fs = std::filesystem;

namespace xport {

std::string uniqueOutputPath(const std::string& dir, const std::string& stem, const std::string& ext) {
    std::error_code ec;
    auto make = [&](int n) {
        return dir + "/" + stem + (n ? "_" + std::to_string(n) : "") + "." + ext;
    };
    for (int n = 0;; ++n) {
        std::string p = make(n);
        if (!fs::exists(fs::path(p), ec)) return p;
    }
}

bool exportImage(const std::string& srcPath, const wm::Spec& spec, const std::string& outDir,
                 std::string& outPath, std::string& err) {
    err.clear(); outPath.clear();
    std::vector<uint8_t> src = io::readFile(srcPath);
    if (src.empty()) { err = "cannot read: " + srcPath; return false; }
    const io::Format fmt = io::sniff(src);
    if (fmt == io::Format::Unknown) { err = "unsupported image: " + srcPath; return false; }

    io::Image img = io::decodeFull(src);
    if (img.w <= 0) { err = "cannot decode: " + srcPath; return false; }

    if (!wm::isEmpty(spec)) {
        io::Image layer = wm::renderLayer(spec, img.w, img.h);  // at most 2 full-size RGBA buffers alive
        compose::over(img, layer);
    }

    std::vector<uint8_t> enc;
    if (fmt == io::Format::Jpeg) {
        enc = io::encodeJpeg(img, 98);
        std::vector<uint8_t> app1 = io::extractExifApp1(src);
        if (!enc.empty() && !app1.empty()) enc = io::insertExifApp1(std::move(enc), std::move(app1));
    } else {
        enc = io::encodePng(img);
    }
    img = io::Image{};
    if (enc.empty()) { err = "encode failed"; return false; }

    std::error_code ec;
    fs::create_directories(fs::path(outDir), ec);
    if (ec) { err = "cannot create " + outDir + ": " + ec.message(); return false; }

    fs::path sp(srcPath);
    std::string ext = sp.extension().string();
    if (!ext.empty() && ext[0] == '.') ext.erase(0, 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (ext.empty()) ext = fmt == io::Format::Jpeg ? "jpg" : "png";

    std::string path = uniqueOutputPath(outDir, sp.stem().string() + "_wm", ext);
    if (!io::writeFile(path, enc)) { std::remove(path.c_str()); err = "cannot write " + path; return false; }
    outPath = path;
    return true;
}

}  // namespace xport
