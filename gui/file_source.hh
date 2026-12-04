#pragma once
#include <functional>
#include <string>
#include <vector>

#include "context.hh"  // ui::Context, Rect

struct PickRequest {
    std::vector<std::string> extensions;  // lowercase, no dot; empty = any
    bool multi = true;
};
// Paths in the order the user picked them; empty = cancelled.
using PickResult = std::function<void(std::vector<std::string> pathsInOrder)>;

// The seam the future file-explorer project plugs into (TODO.md).
class IFileSource {
public:
    virtual ~IFileSource() = default;
    virtual void begin(const PickRequest&, PickResult) = 0;
    virtual bool active() const = 0;
    virtual void draw(ui::Context&, const Rect& area) = 0;
};
