#include "picker_model.hh"

#include <algorithm>
#include <cctype>

#include "arc/fs/paths.hh"

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}
std::string extOf(const std::string& path) {
    const std::string name = arc::fs::filename(path);
    const size_t dot = name.rfind('.');
    return dot == std::string::npos ? std::string() : lower(name.substr(dot + 1));
}
}  // namespace

void PickerModel::setRoot(std::string root) { root_ = root.empty() ? root : arc::fs::normalize(root); }

void PickerModel::setFilter(std::vector<std::string> exts) {
    for (auto& e : exts) e = lower(e);
    exts_ = std::move(exts);
    if (!current_.empty()) open(current_);
}

bool PickerModel::passes(const arc::fs::Entry& e) const {
    const std::string name = arc::fs::filename(e.path);
    if (name.empty() || name[0] == '.') return false;  // hidden
    if (e.isDir) return true;
    return exts_.empty() || std::find(exts_.begin(), exts_.end(), extOf(e.path)) != exts_.end();
}

bool PickerModel::open(const std::string& dir) {
    auto r = arc::fs::listDir(dir);
    if (!r.ok()) return false;
    rows_.clear();
    for (const auto& e : r.value())
        if (passes(e)) rows_.push_back(e);
    std::sort(rows_.begin(), rows_.end(), [](const arc::fs::Entry& a, const arc::fs::Entry& b) {
        if (a.isDir != b.isDir) return a.isDir;  // folders first
        return lower(arc::fs::filename(a.path)) < lower(arc::fs::filename(b.path));
    });
    current_ = arc::fs::normalize(dir);
    return true;
}

bool PickerModel::hasParent() const {
    if (current_.empty()) return false;
    if (!root_.empty()) return current_ != root_ && arc::fs::isAncestor(root_, current_);
    return arc::fs::parent(current_) != current_;
}

void PickerModel::up() {
    if (hasParent()) open(arc::fs::parent(current_));
}

void PickerModel::activate(size_t row) {
    if (row >= rows_.size()) return;
    const arc::fs::Entry e = rows_[row];  // copy: open() replaces rows_
    if (e.isDir) { open(e.path); return; }
    auto it = std::find(selection_.begin(), selection_.end(), e.path);
    if (it != selection_.end()) selection_.erase(it);
    else selection_.push_back(e.path);
}

int PickerModel::selectionPosition(const std::string& path) const {
    auto it = std::find(selection_.begin(), selection_.end(), path);
    return it == selection_.end() ? 0 : int(it - selection_.begin()) + 1;
}

std::vector<std::pair<std::string, std::string>> PickerModel::shortcuts() const {
    const std::string base = root_.empty() ? std::string("/") : root_;
    std::vector<std::pair<std::string, std::string>> out;
    for (const char* n : {"Pictures", "DCIM", "Download", "Documents"})
        out.emplace_back(n, arc::fs::join(base, n));
    return out;
}
