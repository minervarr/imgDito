#include <algorithm>

#include "app_window.hh"
#include "arc/fs/paths.hh"

using namespace ui::literals;

void AppWindow::drawExport(ui::Context& c, const Rect& area) {
    const float pad = c.space(16), rowH = c.space(56), gap = c.space(10);
    const float x = area.x + pad, w = area.w - 2 * pad;
    float y = area.y + pad;
    ui::label(c, {x, y, w, rowH}, exportKind_ == ExportJob::Kind::Pdf ? "Making PDF" : "Exporting images",
              ui::TypeRole::Header);
    y += rowH + gap;

    const ExportProgress p = worker_.progress();
    const float frac = p.total > 0 ? float(p.done) / float(p.total) : 0.0f;
    Canvas& cv = c.canvas();
    cv.rect(x, y, w, c.space(14), theme_.colors.track, c.space(7));
    cv.rect(x, y, std::max(c.space(14), w * (exportFinished_ ? 1.0f : frac)), c.space(14),
            exportFinished_ && !exportResult_.ok ? theme_.colors.danger : theme_.colors.accent, c.space(7));
    y += c.space(14) + gap;
    ui::label(c, {x, y, w, rowH}, std::to_string(p.done) + " / " + std::to_string(p.total), ui::TypeRole::Secondary);
    y += rowH;

    if (!exportFinished_) return;

    ui::label(c, {x, y, w, rowH}, exportResult_.ok ? "Finished" : "Finished with errors", ui::TypeRole::Title);
    y += rowH;
    if (!exportResult_.error.empty()) {
        ui::label(c, {x, y, w, rowH}, exportResult_.error, ui::TypeRole::Secondary);
        y += rowH;
    }
    for (const auto& o : exportResult_.outputs) {
        if (y + 2 * rowH > area.y + area.h) break;
        ui::label(c, {x, y, w, rowH * 0.8f}, o, ui::TypeRole::Caption);
        y += rowH * 0.8f;
    }
    if (ui::button(c, "export.done"_id, {x, area.y + area.h - pad - rowH, w, rowH}, "Done")) goHome();
}
