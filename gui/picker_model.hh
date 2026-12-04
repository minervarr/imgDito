#pragma once
#include <string>
#include <utility>
#include <vector>

#include "arc/fs/walk.hh"

// UI-free model behind the simple file picker: current folder, filtered rows, ordered selection.
class PickerModel {
public:
    // Upper bound of navigation (up() never leaves it). Empty = the filesystem root.
    void setRoot(std::string root);
    // Extensions are lowercase, no dot. Empty = every file. Directories always show.
    void setFilter(std::vector<std::string> exts);

    // Lists `dir`. On failure the current folder and rows stay as they were.
    bool open(const std::string& dir);
    const std::string& current() const { return current_; }
    const std::vector<arc::fs::Entry>& rows() const { return rows_; }

    bool hasParent() const;
    void up();
    void activate(size_t row);   // dir -> enter, file -> toggle selection

    const std::vector<std::string>& selection() const { return selection_; }  // in tap order
    int selectionPosition(const std::string& path) const;                     // 1-based, 0 = not selected
    void clearSelection() { selection_.clear(); }

    // {label, path}: Pictures, DCIM, Download, Documents under the root.
    std::vector<std::pair<std::string, std::string>> shortcuts() const;

private:
    bool passes(const arc::fs::Entry& e) const;

    std::string root_, current_;
    std::vector<std::string> exts_;
    std::vector<arc::fs::Entry> rows_;
    std::vector<std::string> selection_;
};
