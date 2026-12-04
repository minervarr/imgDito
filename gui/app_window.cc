#include "app_window.hh"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include "arc/fs/paths.hh"
#include "media_scan.hh"
#include "watermark.hh"
#if defined(__ANDROID__)
#include <android_native_app_glue.h>
#include "storage_permission.hh"
#endif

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

    // Picker: browse from the storage root, start in Pictures.
    storageRoot_ = arc::fs::platformDirs().externalRoot;
#if defined(__ANDROID__)
    if (storageRoot_.empty()) storageRoot_ = "/storage/emulated/0";
#else
    if (storageRoot_.empty()) storageRoot_ = "/";
#endif
    picker_.setRoots(storageRoot_, arc::fs::join(storageRoot_, "Pictures"));
    recheckStorage();
    host_->showWindow();
    return true;
}

std::string AppWindow::picturesOut() const { return arc::fs::join(arc::fs::join(storageRoot_, "Pictures"), "imgDito"); }
std::string AppWindow::documentsOut() const { return arc::fs::join(arc::fs::join(storageRoot_, "Documents"), "imgDito"); }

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

void AppWindow::onAppEvent(int id, intptr_t, intptr_t) {
    if (id == kEventExportDone) {
        exportResult_ = worker_.take();
        exportFinished_ = true;
        if (exportKind_ == ExportJob::Kind::Images || exportResult_.ok)
            scanMedia(host_->nativeApp(), exportResult_.outputs);
    }
    markDirty();
}

// A horizontal swipe in the editor moves to the neighbouring image.
void AppWindow::onDragEnd(int dx, int dy) {
    if (screen_ != Screen::Editor || session_.images.empty()) return;
    if (std::abs(dx) < 150 || std::abs(dx) < 2 * std::abs(dy)) return;
    const int n = int(session_.images.size());
    session_.current = std::clamp(session_.current + (dx < 0 ? 1 : -1), 0, n - 1);
    specDirty_ = true;
    markDirty();
}

void AppWindow::run() {
    while (running_) {
        beginFrame();  // clear last frame's input edges BEFORE the platform queues new ones
        host_->pump(/*haveWork=*/pendingFrames_ > 0 && !surfaceLost_);
        if (host_->quitRequested()) break;
        if (inputArrived()) markDirty();
        if (host_->keyboardInset() != lastKbdInset_) { lastKbdInset_ = host_->keyboardInset(); markDirty(); }
        if (worker_.busy()) markDirty();  // keep the progress bar moving
        if (surfaceLost_ || pendingFrames_ <= 0) continue;
        drawFrame();
        --pendingFrames_;
        if (msdfFont_.hasMisses() || decodedThisFrame_) markDirty();  // re-arm: next bake/decode lands next frame
    }
}

void AppWindow::shutdown() {
    running_ = false;
    clearTextures();
    renderer_.reset();
}

double AppWindow::nowSeconds() const {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

void AppWindow::drawFrame() {
    bakeGlyphMisses();
    decodedThisFrame_ = false;

    frameCurves_.clear(); frameShapes_.clear(); frameImages_.clear();
    frameImagesFg_.clear(); msdfQuads_.clear();
    Canvas canvas(frameCurves_, renderer_->width(), renderer_->height(), &uiFont_, 0.0f, 0.0f, 0.0f, 0.0f);
    canvas.useImages(&frameImages_);
    canvas.useImagesFg(&frameImagesFg_);
    canvas.useShapes(&frameShapes_);
    if (msdfFont_.valid()) canvas.useMsdf(&msdfFont_, &msdfQuads_);

    const float w = float(renderer_->width()), h = float(renderer_->height());
    canvas.rect(0, 0, w, h, theme_.colors.background);

    const SafeInsets in = host_->safeInsets();
    const Rect safe{float(in.left), float(in.top), w - float(in.left + in.right),
                    h - float(in.top + in.bottom + host_->keyboardInset())};
    ui::Context ctx(canvas, input(), store_, theme_, type_, nowSeconds());
    if (picker_.active()) {
        picker_.draw(ctx, safe);
    } else {
        switch (screen_) {
            case Screen::Editor: drawEditor(ctx, safe); break;
            case Screen::Export: drawExport(ctx, safe); break;
            default: drawHome(ctx, safe); break;
        }
    }

    renderer_->draw(frameCurves_, /*overlay_rotation_deg=*/0, frameImages_, frameImagesFg_, msdfQuads_, frameShapes_);
}
