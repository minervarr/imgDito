#pragma once
#include "file_source.hh"
#include "picker_model.hh"

// v1 picker: a folder list with shortcut chips, ordered multi-select and Done/Cancel.
class SimplePicker : public IFileSource {
public:
    // `root` bounds navigation; `start` is the first folder shown (falls back to root).
    void setRoots(std::string root, std::string start);

    void begin(const PickRequest&, PickResult) override;
    bool active() const override { return active_; }
    void draw(ui::Context&, const Rect& area) override;

private:
    void finish(bool accepted);

    PickerModel model_;
    PickResult done_;
    std::string root_, start_;
    bool multi_ = true;
    bool active_ = false;
    int selectedRow_ = -1;
};
