#include <algorithm>

#include "app_window.hh"
#include "arc/fs/paths.hh"
#include "img_decode.hh"
#include "image_io.hh"
#if defined(__ANDROID__)
#include <android_native_app_glue.h>
#include "storage_permission.hh"
#endif

using namespace ui::literals;

void AppWindow::clearTextures() {
    if (!renderer_) return;
    for (auto& kv : thumbs_) if (kv.second.tex != kInvalidTexture) renderer_->destroy_texture(kv.second.tex);
    for (auto& kv : previews_) if (kv.second.tex != kInvalidTexture) renderer_->destroy_texture(kv.second.tex);
    if (layerTex_.tex != kInvalidTexture) renderer_->destroy_texture(layerTex_.tex);
    thumbs_.clear(); previews_.clear(); layerTex_ = {};
}

AppWindow::Tex* AppWindow::texFor(const std::string& path, int box, std::unordered_map<std::string, Tex>& cache) {
    auto it = cache.find(path);
    if (it != cache.end()) return it->second.tex != kInvalidTexture ? &it->second : nullptr;
    if (decodedThisFrame_) return nullptr;
    decodedThisFrame_ = true;
    Tex t;
    const std::vector<uint8_t> bytes = io::readFile(path);
    if (!bytes.empty()) {
        DecodedImage d = decodeImageScaled(bytes.data(), bytes.size(), box, box, ImageFit::kContain);
        if (d.w > 0) {
            io::Image im; im.rgba = std::move(d.rgba); im.w = d.w; im.h = d.h;
            if (io::sniff(bytes) == io::Format::Jpeg) io::applyOrientation(im, io::exifOrientation(bytes));
            t.tex = renderer_->create_texture(im.rgba.data(), uint32_t(im.w), uint32_t(im.h), /*mips=*/false);
            t.w = im.w; t.h = im.h;
        }
    }
    auto& slot = cache[path];  // failures are cached too (tex == kInvalidTexture): no retry loop
    slot = t;
    return slot.tex != kInvalidTexture ? &slot : nullptr;
}

void AppWindow::pickImages() {
    picker_.begin({{"jpg", "jpeg", "png"}, true}, [this](std::vector<std::string> paths) {
        for (auto& p : paths) session_.images.push_back(std::move(p));
        markDirty();
    });
}

void AppWindow::startExport(ExportJob::Kind kind) {
    if (session_.images.empty() || worker_.busy()) return;
    ExportJob job;
    job.kind = kind;
    job.inputs = session_.images;
    job.spec = session_.spec;
    job.picturesDir = picturesOut();
    job.documentsDir = documentsOut();
    exportKind_ = kind;
    exportFinished_ = false;
    exportResult_ = {};
    screen_ = Screen::Export;
    Host* host = host_.get();
    worker_.start(std::move(job), [host](int id, intptr_t a, intptr_t b) { host->postAppEvent(id, a, b); });
    markDirty();
}

void AppWindow::drawHome(ui::Context& c, const Rect& area) {
    const float pad = c.space(16), rowH = c.space(56), gap = c.space(10);
    const float x = area.x + pad, w = area.w - 2 * pad;
    float y = area.y + pad;
    ui::label(c, {x, y, w, rowH}, "imgDito", ui::TypeRole::Header);
    y += rowH + gap;

    if (!storageOk_) {
        ui::label(c, {x, y, w, rowH}, "Storage access is needed to read and save images.", ui::TypeRole::Secondary);
        y += rowH;
#if defined(__ANDROID__)
        if (ui::button(c, "home.grant"_id, {x, y, w, rowH}, "Grant storage access"))
            if (auto* app = static_cast<android_app*>(host_->nativeApp())) request_all_files_access(app);
#endif
        return;
    }

    // Action bar pinned to the bottom (thumb reach); the list takes everything above it.
    const bool have = !session_.images.empty();
    const float half = (w - gap) / 2;
    const float btnH = c.space(64);
    const float barH = 2 * btnH + gap;
    const float by0 = area.y + area.h - pad - barH;
    if (ui::button(c, "home.add"_id, {x, by0, half, btnH}, "Add images")) pickImages();
    if (ui::button(c, "home.wm"_id, {x + half + gap, by0, half, btnH}, "Watermark...") && have) {
        session_.current = std::clamp(session_.current, 0, int(session_.images.size()) - 1);
        specDirty_ = true;
        screen_ = Screen::Editor;
    }
    if (ui::button(c, "home.export"_id, {x, by0 + btnH + gap, half, btnH}, "Export images") && have) startExport(ExportJob::Kind::Images);
    if (ui::button(c, "home.pdf"_id, {x + half + gap, by0 + btnH + gap, half, btnH}, "Make PDF") && have) startExport(ExportJob::Kind::Pdf);
    const float listBottom = by0 - gap;
    if (!have) {
        const float my = y + (listBottom - y) / 2 - rowH;
        ui::label(c, {x, my, w, rowH}, "No images yet", ui::TypeRole::Title, true);
        ui::label(c, {x, my + rowH, w, rowH}, "Tap Add images to start", ui::TypeRole::Secondary, true);
        return;
    }
    ui::label(c, {x, y - gap, w, c.space(28)}, std::to_string(session_.images.size()) + " image(s)", ui::TypeRole::Secondary);
    y += c.space(28);

    // Image list: thumbnail, name, move up / down / remove. Scrolls by dragging.
    Canvas& cv = c.canvas();
    const float listH = listBottom - y;
    const float itemH = c.space(96);
    const float contentH = itemH * float(session_.images.size());
    const Rect list{x, y, w, listH};
    if (list.contains(input().pointerX, input().pointerY) && input().wheelDelta != 0)
        homeScroll_ -= input().wheelDelta * itemH * 0.25f;
    homeScroll_ = std::clamp(homeScroll_, 0.0f, std::max(0.0f, contentH - listH));

    cv.setClip(list.x, list.y, list.w, list.h);
    const float bw = c.space(52);
    int removeAt = -1, moveUp = -1, moveDown = -1;
    for (int i = 0; i < int(session_.images.size()); ++i) {
        const float ry = y + float(i) * itemH - homeScroll_;
        if (ry + itemH < y || ry > y + listH) continue;
        cv.rect(x, ry, w, itemH - 4, theme_.colors.panel, theme_.radius);
        const float th = itemH - 12;
        if (Tex* t = texFor(session_.images[size_t(i)], int(th * 2), thumbs_)) {
            const float s = std::min(th / float(t->w), th / float(t->h));
            cv.imageFg(t->tex, x + 6 + (th - t->w * s) / 2, ry + 6 + (th - t->h * s) / 2, t->w * s, t->h * s);
        }
        const float nx = x + th + 16, nw = w - th - 16 - 3 * (bw + 6) - 6;
        ui::label(c, {nx, ry + 4, nw, itemH - 12}, arc::fs::filename(session_.images[size_t(i)]), ui::TypeRole::Body);
        float bx = x + w - 3 * (bw + 6);
        const float by = ry + (itemH - 4 - bw) / 2;
        // Buttons only react while inside the clipped list.
        const bool inList = by >= y - 1 && by + bw <= y + listH + 1;
        auto btn = [&](const char* id, const char* label) {
            const bool hit = ui::button(c, ui::idFrom("home.row." + std::to_string(i) + id), {bx, by, bw, bw}, label);
            bx += bw + 6;
            return hit && inList;
        };
        if (btn("up", "^") && i > 0) moveUp = i;
        if (btn("dn", "v") && i + 1 < int(session_.images.size())) moveDown = i;
        if (btn("rm", "x")) removeAt = i;
    }
    cv.clearClip();
    if (moveUp >= 0) std::swap(session_.images[size_t(moveUp)], session_.images[size_t(moveUp) - 1]);
    if (moveDown >= 0) std::swap(session_.images[size_t(moveDown)], session_.images[size_t(moveDown) + 1]);
    if (removeAt >= 0) session_.images.erase(session_.images.begin() + removeAt);
}
