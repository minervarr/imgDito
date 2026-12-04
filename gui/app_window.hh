#pragma once
#include <memory>
#include <string>
#include <vector>

#include "canvas.hh"
#include "font.hh"
#include "frame_input_view.hh"  // app_shell: AppView adapter for immediate-mode UI
#include "host.hh"
#include "simple_picker.hh"
#include "raster_font.hh"
#include "renderer.hh"
#include "state.hh"
#include "theme.hh"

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
    void onAppEvent(int, intptr_t, intptr_t) override { markDirty(); }

    // A finger lifting reports Up and then Leave in one batch; the stock adapter moves the pointer to
    // (0,0) on Leave, so the frame sees "released outside the button" and the tap is lost. Touch
    // has no hover, so the last contact position is kept.
    void onMouseLeave() override { markDirty(); }

    void markDirty() { pendingFrames_ = 3; }

private:
    void drawFrame();
    void drawHome(ui::Context&, const Rect& area);
    void recheckStorage();
    double nowSeconds() const;
    void refreshGlyphs();
    void bakeGlyphMisses();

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
    std::vector<std::string> picked_;   // Task 8 replaces this with Session
    bool storageOk_ = true;
    int pendingFrames_ = 3;
    bool surfaceLost_ = false;
    bool running_ = true;
};
