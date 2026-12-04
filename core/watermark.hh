#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "image_io.hh"

namespace wm {
enum class Anchor { TL, T, TR, L, C, R, BL, B, BR };
struct TextSpec { std::string utf8; uint32_t rgba = 0xFFFFFFFF; float sizePct = 5.0f; };  // 0xRRGGBBAA; % of short side
struct LogoSpec { io::Image image; float widthPct = 20.0f; };                            // % of short side
struct Spec {
    std::optional<TextSpec> text; std::optional<LogoSpec> logo;
    float opacity = 0.5f;      // 0..1, applied to whole stamp
    float rotationDeg = 0.0f;  // CCW
    Anchor anchor = Anchor::BR; float marginPct = 3.0f; bool tiled = false;
};
bool loadFont(const std::vector<uint8_t>& ttf);       // once per process
io::Image renderLayer(const Spec& s, int w, int h);  // RGBA straight alpha, w x h
bool isEmpty(const Spec& s);
}  // namespace wm
