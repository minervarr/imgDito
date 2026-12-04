#include <algorithm>
#include <cstdio>

#include "app_window.hh"
#include "arc/fs/paths.hh"
#include "image_io.hh"

using namespace ui::literals;

void AppWindow::syncSpecFromControls() {
    wm::Spec& s = session_.spec;
    if (textBuf_.empty()) s.text.reset();
    else s.text = wm::TextSpec{textBuf_, textWhite_ ? 0xFFFFFFFFu : 0x000000FFu, textSizePct_};
    specDirty_ = true;
}

void AppWindow::pickLogo() {
    picker_.begin({{"png"}, false}, [this](std::vector<std::string> paths) {
        if (paths.empty()) { markDirty(); return; }
        io::Image img = io::decodeFull(io::readFile(paths[0]));  // full resolution, decoded once
        if (img.w > 0) {
            session_.spec.logo = wm::LogoSpec{std::move(img), session_.spec.logo ? session_.spec.logo->widthPct : 20.0f};
            session_.logoPath = paths[0];
            specDirty_ = true;
        }
        markDirty();
    });
}

namespace {
// 0..1 slider <-> [lo,hi]
float toUnit(float v, float lo, float hi) { return (v - lo) / (hi - lo); }
float fromUnit(float u, float lo, float hi) { return lo + u * (hi - lo); }
std::string fmt(const char* f, float v) { char b[32]; std::snprintf(b, sizeof b, f, v); return b; }
}  // namespace

void AppWindow::drawEditor(ui::Context& c, const Rect& area) {
    Canvas& cv = c.canvas();
    wm::Spec& spec = session_.spec;
    const float pad = c.space(12);
    const float x = area.x + pad, w = area.w - 2 * pad;
    const bool kbd = host_->keyboardInset() > 0;
    // Controls share the height left under the preview: row height grows to fill it (capped), so a
    // tall phone is evenly used instead of leaving a dead strip at the bottom.
    const float units = 11.4f + (spec.logo ? 1.0f : 0.0f);   // rows, anchors count 0.8 each
    const float previewFrac = kbd ? 0.0f : 0.40f;
    const float ctrlH = area.h * (1.0f - previewFrac) - pad;
    float rowH = std::clamp(ctrlH / (units * 1.14f), c.space(40), c.space(76));
    const float gap = rowH * 0.14f;

    // ---- preview: photo with the watermark layer over it, aspect-fit ----
    const std::string& path = session_.images[size_t(session_.current)];
    const float previewH = kbd ? 0.0f : std::max(area.h * previewFrac, area.h - pad - units * (rowH + gap) - gap);
    const Rect box{x, area.y + pad, w, previewH - pad};
    if (!kbd) {
        Tex* photo = texFor(path, 1280, previews_);
        if (photo) {
            const float s = std::min(box.w / float(photo->w), box.h / float(photo->h));
            const float pw = photo->w * s, ph = photo->h * s;
            const float px = box.x + (box.w - pw) / 2, py = box.y + (box.h - ph) / 2;
            cv.imageFg(photo->tex, px, py, pw, ph);
            // The layer is rendered by the same wm::renderLayer as the export, at the preview's size.
            const std::string key = path + "|" + std::to_string(photo->w) + "x" + std::to_string(photo->h);
            if (specDirty_ || key != layerKey_) {
                if (layerTex_.tex != kInvalidTexture) { renderer_->destroy_texture(layerTex_.tex); layerTex_ = {}; }
                if (!wm::isEmpty(spec)) {
                    io::Image layer = wm::renderLayer(spec, photo->w, photo->h);
                    layerTex_.tex = renderer_->create_texture(layer.rgba.data(), uint32_t(layer.w), uint32_t(layer.h), false);
                    layerTex_.w = layer.w; layerTex_.h = layer.h;
                }
                layerKey_ = key;
                specDirty_ = false;
            }
            if (layerTex_.tex != kInvalidTexture) cv.imageFg(layerTex_.tex, px, py, pw, ph);
        }
    }
    float y = area.y + previewH + gap;

    // ---- navigation ----
    const int n = int(session_.images.size());
    const float third = (w - 2 * gap) / 3;
    if (ui::button(c, "ed.prev"_id, {x, y, third, rowH}, "<") && session_.current > 0) { --session_.current; specDirty_ = true; }
    ui::label(c, {x + third + gap, y, third, rowH},
              std::to_string(session_.current + 1) + " / " + std::to_string(n), ui::TypeRole::Body, true);
    if (ui::button(c, "ed.next"_id, {x + 2 * (third + gap), y, third, rowH}, ">") && session_.current + 1 < n) { ++session_.current; specDirty_ = true; }
    y += rowH + gap;

    // ---- text ----
    if (ui::textField(c, "ed.text"_id, {x, y, w, rowH}, textBuf_, "Watermark text")) syncSpecFromControls();
    {
        const bool focused = c.focused("ed.text"_id);
        if (focused && !keyboardUp_) { host_->showKeyboard(textBuf_, textBuf_.size()); keyboardUp_ = true; }
        if (!focused && keyboardUp_) { host_->hideKeyboard(); keyboardUp_ = false; }
    }
    y += rowH + gap;

    float u = toUnit(textSizePct_, 1.0f, 20.0f);
    if (ui::slider(c, "ed.size"_id, {x, y, w, rowH}, "Text size", u, fmt("%.0f%%", textSizePct_))) {
        textSizePct_ = fromUnit(u, 1.0f, 20.0f); syncSpecFromControls();
    }
    y += rowH + gap;

    // Text color: manual two-way segmented control.
    {
        const Rect row{x, y, w, rowH};
        widgets::drawSegmented(cv, row, {"White text", "Black text"}, textWhite_ ? 0 : 1);
        if (input().pointerWentUp) for (int i = 0; i < 2; ++i)
            if (widgets::segmentRectAt(row, 2, i).contains(input().pointerX, input().pointerY) && (i == 0) != textWhite_) {
                textWhite_ = (i == 0); syncSpecFromControls();
            }
    }
    y += rowH + gap;

    u = spec.opacity;
    if (ui::slider(c, "ed.opacity"_id, {x, y, w, rowH}, "Opacity", u, fmt("%.0f%%", spec.opacity * 100))) { spec.opacity = u; specDirty_ = true; }
    y += rowH + gap;
    u = toUnit(spec.rotationDeg, -90.0f, 90.0f);
    if (ui::slider(c, "ed.rot"_id, {x, y, w, rowH}, "Rotation", u, fmt("%.0f deg", spec.rotationDeg))) { spec.rotationDeg = fromUnit(u, -90.0f, 90.0f); specDirty_ = true; }
    y += rowH + gap;

    // ---- logo ----
    if (spec.logo) {
        u = toUnit(spec.logo->widthPct, 2.0f, 60.0f);
        if (ui::slider(c, "ed.logow"_id, {x, y, w, rowH}, "Logo width", u, fmt("%.0f%%", spec.logo->widthPct))) { spec.logo->widthPct = fromUnit(u, 2.0f, 60.0f); specDirty_ = true; }
        y += rowH + gap;
    }
    const float half = (w - gap) / 2;
    if (ui::button(c, "ed.logo"_id, {x, y, half, rowH}, spec.logo ? "Change logo" : "Pick logo")) pickLogo();
    if (spec.logo && ui::button(c, "ed.nologo"_id, {x + half + gap, y, half, rowH}, "Remove logo")) {
        spec.logo.reset(); session_.logoPath.reset(); specDirty_ = true;
    }
    y += rowH + gap;

    // ---- position: 3x3 anchors as three segmented rows, plus tiled ----
    static const char* const names[3][3] = {{"TL", "T", "TR"}, {"L", "C", "R"}, {"BL", "B", "BR"}};
    for (int r = 0; r < 3; ++r) {
        const Rect row{x, y, w, rowH * 0.8f};
        const int sel = (!spec.tiled && int(spec.anchor) / 3 == r) ? int(spec.anchor) % 3 : -1;
        widgets::drawSegmented(cv, row, {names[r][0], names[r][1], names[r][2]}, sel);
        if (input().pointerWentUp) for (int i = 0; i < 3; ++i)
            if (widgets::segmentRectAt(row, 3, i).contains(input().pointerX, input().pointerY)) {
                spec.anchor = wm::Anchor(r * 3 + i); spec.tiled = false; specDirty_ = true;
            }
        y += rowH * 0.8f + gap / 2;
    }
    bool tiled = spec.tiled;
    if (ui::toggle(c, "ed.tiled"_id, {x, y, w, rowH}, "Tiled", tiled)) { spec.tiled = tiled; specDirty_ = true; }
    y += rowH + gap;

    if (ui::button(c, "ed.back"_id, {x, std::min(y, area.y + area.h - rowH - pad), w, rowH}, "Back")) {
        if (keyboardUp_) { host_->hideKeyboard(); keyboardUp_ = false; }
        goHome();
    }
}
