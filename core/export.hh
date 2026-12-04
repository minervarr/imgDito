#pragma once
#include <string>

#include "watermark.hh"

namespace xport {
// dir/stem.ext, else dir/stem_1.ext, dir/stem_2.ext, ... (never an existing file).
std::string uniqueOutputPath(const std::string& dir, const std::string& stem, const std::string& ext);

// Decode full-res, apply EXIF orientation, composite renderLayer, re-encode in the same format
// (JPEG q98 4:4:4 with the source EXIF and orientation reset to 1; PNG lossless).
// Output: outDir/<source stem>_wm.<ext>, made unique. outDir is created if missing.
bool exportImage(const std::string& srcPath, const wm::Spec& spec, const std::string& outDir,
                 std::string& outPath, std::string& err);
}  // namespace xport
