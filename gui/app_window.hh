#pragma once
#include <memory>
#include <string>
#include <vector>

#include "canvas.hh"
#include "font.hh"
#include "frame_input_view.hh"  // app_shell: AppView adapter for immediate-mode UI
#include "host.hh"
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
    void onAppForegrounded() override { markDirty(); }
    void onSurfaceLost() override { surfaceLost_ = true; }
    bool onSurfaceRecreated() override;
    void onAppEvent(int, intptr_t, intptr_t) override { markDirty(); }

    void markDirty() { pendingFrames_ = 3; }

private:
    void drawFrame();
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
    int pendingFrames_ = 3;
    bool surfaceLost_ = false;
    bool running_ = true;
};
