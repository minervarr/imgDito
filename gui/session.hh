#pragma once
#include <optional>
#include <string>
#include <vector>

#include "watermark.hh"

// What the user has set up: the images, the watermark, and which image the editor shows.
struct Session {
    std::vector<std::string> images;
    wm::Spec spec;
    std::optional<std::string> logoPath;
    int current = 0;
};
