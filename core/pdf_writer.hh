#pragma once
#include <functional>
#include <string>
#include <vector>

#include "watermark.hh"

namespace pdf {
constexpr float kDpi = 150.0f;
struct PageSource { std::string path; };                 // jpg/jpeg/png
using Progress = std::function<void(int done, int total)>;

// Writes the PDF to outPath (via outPath + ".tmp", renamed on success). The watermark layer is
// rendered per page at the page's oriented pixel size.
bool writeImagesPdf(const std::vector<PageSource>& pages, const wm::Spec& spec,
                    const std::string& outPath, std::string& err, Progress p = {});

// Content-stream matrix [a b c d e f] drawing an image stored upright in the unit square so it
// appears with EXIF `orientation` applied on a page of W x H points (oriented size).
void orientationMatrix(int orientation, float W, float H, float out[6]);
}  // namespace pdf
