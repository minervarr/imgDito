#pragma once
#include "image_io.hh"

namespace compose {
// Porter-Duff "over" of a straight-alpha layer onto dst. Same size required (no-op otherwise).
// An opaque dst stays opaque.
void over(io::Image& dst, const io::Image& layer);
}  // namespace compose
