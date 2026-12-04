#include "app_window.hh"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "arc/fs/paths.hh"
#include "watermark.hh"
#include "widgets_context.hh"
#if defined(__ANDROID__)
#include <android_native_app_glue.h>
#include "storage_permission.hh"
#endif

using namespace ui::literals;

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

    // Picker: browse from the storage root, start in Pictures when it exists.
    std::string root = arc::fs::platformDirs().externalRoot;
#if defined(__ANDROID__)
    if (root.empty()) root = "/storage/emulated/0";
#else
    if (root.empty()) root = "/";
#endif
    picker_.setRoots(root, arc::fs::join(root, "Pictures"));
    recheckStorage();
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

// All-files access is granted in system settings, outside the app. Re-check on every return to
// the foreground (and only then: polling it per frame is the loop pitfall).
void AppWindow::recheckStorage() {
#if defined(__ANDROID__)
    auto* app = static_cast<android_app*>(host_->nativeApp());
    storageOk_ = app ? has_all_files_access(app) : true;
#endif
}

void AppWindow::onAppForegrounded() {
    recheckStorage();
    markDirty();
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
        beginFrame();  // clear last frame's input edges BEFORE the platform queues new ones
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

    frameCurves_.clear(); frameShapes_.clear(); frameImages_.clear();
    frameImagesFg_.clear(); msdfQuads_.clear();
    Canvas canvas(frameCurves_, renderer_->width(), renderer_->height(), &uiFont_, 0.0f, 0.0f, 0.0f, 0.0f);
    canvas.useImages(&frameImages_);
    canvas.useImagesFg(&frameImagesFg_);
    canvas.useShapes(&frameShapes_);
    if (msdfFont_.valid()) canvas.useMsdf(&msdfFont_, &msdfQuads_);

    const float w = float(renderer_->width()), h = float(renderer_->height());
    canvas.rect(0, 0, w, h, theme_.colors.background);

    const Rect screen{0, 0, w, h};
    const SafeInsets in = host_->safeInsets();
    const Rect safe{float(in.left), float(in.top), w - float(in.left + in.right),
                    h - float(in.top + in.bottom + host_->keyboardInset())};
    ui::Context ctx(canvas, input(), store_, theme_, type_, nowSeconds());
    if (picker_.active()) picker_.draw(ctx, safe);
    else drawHome(ctx, safe);
    (void)screen;

    renderer_->draw(frameCurves_, /*overlay_rotation_deg=*/0, frameImages_, frameImagesFg_, msdfQuads_, frameShapes_);
}

double AppWindow::nowSeconds() const {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void AppWindow::drawHome(ui::Context& c, const Rect& area) {
    const float pad = c.space(16), rowH = c.space(56), gap = c.space(10);
    float y = area.y + pad;
    const float x = area.x + pad, w = area.w - 2 * pad;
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

    if (ui::button(c, "home.add"_id, {x, y, w, rowH}, "Add images")) {
        picker_.begin({{"jpg", "jpeg", "png"}, true}, [this](std::vector<std::string> paths) {
            for (auto& p : paths) picked_.push_back(std::move(p));
            markDirty();
        });
    }
    y += rowH + gap;
    for (const auto& p : picked_) {
        ui::label(c, {x, y, w, rowH}, arc::fs::filename(p), ui::TypeRole::Body);
        y += rowH;
        if (y > area.y + area.h) break;
    }
}
