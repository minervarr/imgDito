#include "simple_picker.hh"

#include <algorithm>

#include "arc/fs/paths.hh"
#include "widgets_context.hh"

using namespace ui::literals;

void SimplePicker::setRoots(std::string root, std::string start) {
    root_ = std::move(root);
    start_ = std::move(start);
}

void SimplePicker::begin(const PickRequest& req, PickResult done) {
    done_ = std::move(done);
    multi_ = req.multi;
    model_.setRoot(root_);
    model_.setFilter(req.extensions);
    model_.clearSelection();
    if (start_.empty() || !model_.open(start_)) model_.open(root_.empty() ? std::string("/") : root_);
    active_ = true;
}

void SimplePicker::finish(bool accepted) {
    active_ = false;
    PickResult cb = std::move(done_);
    done_ = nullptr;
    if (cb) cb(accepted ? model_.selection() : std::vector<std::string>{});
}

void SimplePicker::draw(ui::Context& c, const Rect& area) {
    if (!active_) return;
    const float pad = c.space(12), rowH = c.space(52), gap = c.space(8);
    float y = area.y + pad;
    const float x = area.x + pad, w = area.w - 2 * pad;

    // Current folder.
    ui::label(c, {x, y, w, rowH}, model_.current(), ui::TypeRole::Secondary);
    y += rowH;

    // Shortcut chips.
    const auto shortcuts = model_.shortcuts();
    const float chipW = (w - gap * float(shortcuts.size() - 1)) / float(shortcuts.size());
    for (size_t i = 0; i < shortcuts.size(); ++i) {
        const Rect r{x + float(i) * (chipW + gap), y, chipW, rowH};
        if (ui::button(c, ui::idFrom("picker.shortcut." + shortcuts[i].first), r, shortcuts[i].first))
            model_.open(shortcuts[i].second);
    }
    y += rowH + gap;

    // Footer geometry first so the list takes the rest.
    const float footerH = rowH + pad;
    const Rect list{x, y, w, area.y + area.h - footerH - y - gap};

    // Rows: optional parent row, then the model's rows.
    std::vector<std::string> items;
    const bool parent = model_.hasParent();
    if (parent) items.push_back("..");
    for (const auto& e : model_.rows()) {
        const std::string name = arc::fs::filename(e.path);
        if (e.isDir) { items.push_back(name + "/"); continue; }
        const int pos = model_.selectionPosition(e.path);
        items.push_back(pos ? "[" + std::to_string(pos) + "]  " + name : name);
    }
    selectedRow_ = -1;  // selection is shown as a badge, not a highlight
    const int clicked = ui::scrollList(c, "picker.list"_id, list, items, selectedRow_, rowH);
    if (clicked >= 0) {
        if (parent && clicked == 0) {
            model_.up();
        } else {
            const size_t row = size_t(clicked - (parent ? 1 : 0));
            const bool isFile = row < model_.rows().size() && !model_.rows()[row].isDir;
            if (isFile && !multi_) model_.clearSelection();
            model_.activate(row);
            if (isFile && !multi_) { finish(true); return; }
        }
    }

    // Footer: Cancel | Done (n).
    const float fy = area.y + area.h - footerH;
    const float bw = (w - gap) / 2;
    if (ui::button(c, "picker.cancel"_id, {x, fy, bw, rowH}, "Cancel")) { finish(false); return; }
    const std::string done = "Done (" + std::to_string(model_.selection().size()) + ")";
    if (ui::button(c, "picker.done"_id, {x + bw + gap, fy, bw, rowH}, done)) finish(true);
}
