#pragma once
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "canvas.hh"
#include "export_worker.hh"
#include "font.hh"
#include "frame_input_view.hh"  // app_shell: AppView adapter for immediate-mode UI
#include "host.hh"
#include "raster_font.hh"
#include "renderer.hh"
#include "session.hh"
#include "simple_picker.hh"
#include "state.hh"
#include "theme.hh"
#include "widgets_context.hh"

enum class Screen { Home, Picker, Editor, Export };

// The app's window: owns the Renderer, the fonts and the frame loop, and dispatches the
// per-frame drawing to the current screen (drawFrame).
class AppWindow : public FrameInputView {
public:
    ~AppWindow() override;

    bool create(std::unique_ptr<Host> host);
    void run();
    void shutdown() override;
    Host& host() { return *host_; }

    // AppView
    void onHostResized() override;
    void onHostExposed() override { markDirty(); }
    void onAppForegrounded() override;
    void onSurfaceLost() override { surfaceLost_ = true; }
    bool onSurfaceRecreated() override;
    void onAppEvent(int id, intptr_t p1, intptr_t p2) override;
    void onDragEnd(int dx, int dy) override;
    // A finger lifting reports Up and then Leave in one batch; the stock adapter moves the pointer to
    // (0,0) on Leave, so the frame sees "released outside the button" and the tap is lost. Touch
    // has no hover, so the last contact position is kept.
    void onMouseLeave() override { markDirty(); }

    void markDirty() { pendingFrames_ = 3; }

private:
    struct Tex { TextureHandle tex = kInvalidTexture; int w = 0, h = 0; };

    void drawFrame();
    void refreshGlyphs();
    void bakeGlyphMisses();
    void recheckStorage();
    double nowSeconds() const;

    // screens (home_view.cc / editor_view.cc / export_view.cc)
    void drawHome(ui::Context&, const Rect& area);
    void drawEditor(ui::Context&, const Rect& area);
    void drawExport(ui::Context&, const Rect& area);

    // helpers
    void pickImages();
    void pickLogo();
    void startExport(ExportJob::Kind);
    void syncSpecFromControls();
    void goHome() { screen_ = Screen::Home; markDirty(); }
    // Orientation-applied, aspect-fit texture of `path` inside a box; null until decoded (one new
    // decode per frame so a long list never stalls a frame).
    Tex* texFor(const std::string& path, int box, std::unordered_map<std::string, Tex>& cache);
    void clearTextures();
    std::string picturesOut() const;
    std::string documentsOut() const;

    std::unique_ptr<Host> host_;
    std::unique_ptr<Renderer> renderer_;
    RasterFont msdfFont_;
    Font uiFont_;
    std::vector<int> glyphSizes_;

    std::vector<float> frameCurves_, frameShapes_, msdfQuads_;
    std::vector<ImageDraw> frameImages_, frameImagesFg_;

    ui::StateStore store_;
    ui::Theme theme_ = ui::kDarkTheme;
    ui::TypeScale type_;

    Screen screen_ = Screen::Home;
    SimplePicker picker_;
    std::string storageRoot_;
    int pendingFrames_ = 3;
    bool surfaceLost_ = false;
    bool running_ = true;
    bool storageOk_ = true;
    bool decodedThisFrame_ = false;

    Session session_;
    std::unordered_map<std::string, Tex> thumbs_, previews_;
    Tex layerTex_;
    std::string layerKey_;
    bool specDirty_ = true;
    float homeScroll_ = 0.0f;

    // watermark controls (mirrored into session_.spec by syncSpecFromControls)
    std::string textBuf_;
    bool textWhite_ = true;
    float textSizePct_ = 5.0f;
    bool keyboardUp_ = false;
    int lastKbdInset_ = 0;

    ExportWorker worker_;
    ExportJob::Kind exportKind_ = ExportJob::Kind::Images;
    ExportResult exportResult_;
    bool exportFinished_ = false;
};
