#include "app_window.hh"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "watermark.hh"

namespace {
constexpr const char* kFontRel = "fonts/Inter-SemiBold.ttf";
constexpr float kMinReadablePx = 14.0f;
}  // namespace

AppWindow::~AppWindow() = default;

bool AppWindow::create(std::unique_ptr<Host> host) {
    host_ = std::move(host);
    if (!host_) return false;
    if (!host_->init(this)) return false;

    try {
        renderer_ = std::make_unique<Renderer>(host_->surfaceProvider(), host_->assetReader(),
                                               /*desiredSwapchainImages=*/3);
    } catch (const std::exception& e) {
        host_->showErrorMessage("Vulkan initialization failed", e.what());
        return false;
    }

    // Fonts come through the host's reader: on Android the bytes live in the APK.
    const std::string fontPath = host_->exeDir() + kFontRel;
    std::vector<uint8_t> ttf;
    if (host_->dataReader().read(fontPath.c_str(), ttf) && !ttf.empty()) {
        uiFont_.loadFromMemory(ttf.data(), ttf.size());
        wm::loadFont(ttf);  // the watermark renderer shares the UI face
    }
    if (!msdfFont_.open(host_->dataReader(), fontPath.c_str())) {
        host_->showErrorMessage("imgDito", "cannot open font " + fontPath);
        return false;
    }
    refreshGlyphs();
    host_->showWindow();
    return true;
}

void AppWindow::refreshGlyphs() {
    const float shortSide = float(std::min(renderer_->width(), renderer_->height()));
    type_ = ui::typeScale(shortSide, kMinReadablePx);
    const auto& t = type_.text;
    const std::vector<int> sizes = {int(t.caption + 0.5f), int(t.secondary + 0.5f), int(t.body + 0.5f),
                                    int(t.title + 0.5f), int(t.header + 0.5f)};
    if (sizes != glyphSizes_) {
        if (!glyphSizes_.empty()) msdfFont_.reset();  // cells are keyed by size
        glyphSizes_ = sizes;
    }
    std::vector<uint32_t> cps;
    for (uint32_t c = 0x20; c < 0x250; ++c) cps.push_back(c);  // Basic Latin .. Latin Extended-B
    for (uint32_t c : {0x2013u, 0x2014u, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2026u, 0x20ACu})
        cps.push_back(c);
    if (msdfFont_.ensureGlyphs(cps, sizes) > 0 || !renderer_->msdfReady()) renderer_->initMsdf(msdfFont_);
}

// Glyphs drawn at a size the type roles do not list are learned from the last frame's misses.
void AppWindow::bakeGlyphMisses() {
    if (renderer_ && msdfFont_.hasMisses() && msdfFont_.bakeMisses() > 0) renderer_->initMsdf(msdfFont_);
}

// Rotation / window-size change: the swapchain must be told, and the type scale (a function of
// the window's short side) recomputed, otherwise the next frame is stretched to the new shape.
void AppWindow::onHostResized() {
    if (renderer_) {
        renderer_->notifyResized();
        refreshGlyphs();
    }
    markDirty();
}

bool AppWindow::onSurfaceRecreated() {
    if (!renderer_) return true;
    surfaceLost_ = false;
    const bool ok = renderer_->recreate_surface();
    markDirty();
    return ok;
}

void AppWindow::run() {
    while (running_) {
        host_->pump(/*haveWork=*/pendingFrames_ > 0 && !surfaceLost_);
        if (host_->quitRequested()) break;
        if (inputArrived()) markDirty();
        if (surfaceLost_ || pendingFrames_ <= 0) continue;
        drawFrame();
        --pendingFrames_;
        if (msdfFont_.hasMisses()) markDirty();  // re-arm: the bake lands next frame
    }
}

void AppWindow::shutdown() {
    running_ = false;
    renderer_.reset();
}

void AppWindow::drawFrame() {
    bakeGlyphMisses();
    beginFrame();  // FrameInputView: clears per-frame input edges

    frameCurves_.clear(); frameShapes_.clear(); frameImages_.clear();
    frameImagesFg_.clear(); msdfQuads_.clear();
    Canvas canvas(frameCurves_, renderer_->width(), renderer_->height(), &uiFont_, 0.0f, 0.0f, 0.0f, 0.0f);
    canvas.useImages(&frameImages_);
    canvas.useImagesFg(&frameImagesFg_);
    canvas.useShapes(&frameShapes_);
    if (msdfFont_.valid()) canvas.useMsdf(&msdfFont_, &msdfQuads_);

    const float w = float(renderer_->width()), h = float(renderer_->height());
    canvas.rect(0, 0, w, h, theme_.colors.background);

    // Skeleton content (Task 6): later tasks dispatch on screen_ to Home/Picker/Editor/Export.
    const std::string title = "imgDito";
    const float size = type_.text.header;
    canvas.text(title, (w - canvas.textWidth(title, size)) * 0.5f, h * 0.5f, size, theme_.colors.primary);

    renderer_->draw(frameCurves_, /*overlay_rotation_deg=*/0, frameImages_, frameImagesFg_, msdfQuads_, frameShapes_);
}
