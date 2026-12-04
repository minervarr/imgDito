#include <sys/stat.h>
#include "check.hh"
#include "arc/fs/paths.hh"
#include "picker_model.hh"
#include "test_util.hh"

namespace {
void touch(const std::string& p) { io::writeFile(p, {1}); }
std::string names(const PickerModel& m) {
    std::string s;
    for (const auto& e : m.rows()) s += arc::fs::filename(e.path) + (e.isDir ? "/" : "") + ",";
    return s;
}
size_t fileRows(const PickerModel& m) {
    size_t n = 0;
    for (const auto& e : m.rows()) n += !e.isDir;
    return n;
}
}  // namespace

TEST(filter_by_extension) {
    std::string d = tu::makeTempDir();
    touch(d + "/a.JPG"); touch(d + "/b.png"); touch(d + "/c.txt");
    mkdir((d + "/sub").c_str(), 0755);
    PickerModel m; m.setRoot(d); m.setFilter({"jpg", "png"});
    CHECK(m.open(d));
    CHECK(fileRows(m) == 2);
    CHECK(names(m) == "sub/,a.JPG,b.png,");  // folders first, case-insensitive match
}

TEST(selection_order) {
    std::string d = tu::makeTempDir();
    touch(d + "/a.png"); touch(d + "/b.png"); touch(d + "/c.png");
    PickerModel m; m.setRoot(d); m.setFilter({"png"}); m.open(d);
    m.activate(1); m.activate(0); m.activate(1); m.activate(2);  // b, a, b(off), c
    CHECK((m.selection() == std::vector<std::string>{d + "/a.png", d + "/c.png"}));
    CHECK(m.selectionPosition(d + "/c.png") == 2 && m.selectionPosition(d + "/b.png") == 0);
}

TEST(selection_survives_navigation) {
    std::string d = tu::makeTempDir();
    mkdir((d + "/sub").c_str(), 0755);
    touch(d + "/a.png"); touch(d + "/sub/b.png");
    PickerModel m; m.setRoot(d); m.setFilter({"png"}); m.open(d);
    m.activate(1);              // a.png (row 0 is the folder)
    m.activate(0);              // enter sub
    CHECK(m.current() == d + "/sub");
    m.activate(0);              // b.png
    CHECK(m.selection().size() == 2);
}

TEST(up_stops_at_root) {
    std::string d = tu::makeTempDir();
    mkdir((d + "/a").c_str(), 0755); mkdir((d + "/a/b").c_str(), 0755);
    PickerModel m; m.setRoot(d); m.open(d + "/a/b");
    CHECK(m.hasParent());
    m.up(); CHECK(m.current() == d + "/a");
    m.up(); CHECK(m.current() == d);
    CHECK(!m.hasParent());
    m.up(); CHECK(m.current() == d);
}

TEST(open_failure_keeps_state) {
    std::string d = tu::makeTempDir();
    touch(d + "/a.png");
    PickerModel m; m.setRoot(d); m.open(d);
    CHECK(!m.open(d + "/missing"));
    CHECK(m.current() == d && m.rows().size() == 1);
}

TEST(shortcuts_are_the_four_folders) {
    PickerModel m; m.setRoot("/storage/emulated/0");
    auto s = m.shortcuts();
    CHECK(s.size() == 4 && s[0].first == "Pictures" && s[0].second == "/storage/emulated/0/Pictures");
    CHECK(s[1].second == "/storage/emulated/0/DCIM");
}
