#pragma once
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "watermark.hh"

enum AppEvent { kEventExportProgress = 100, kEventExportDone = 101 };

struct ExportJob {
    enum class Kind { Images, Pdf } kind = Kind::Images;
    std::vector<std::string> inputs;
    wm::Spec spec;
    std::string picturesDir;   // image exports go here (created if missing)
    std::string documentsDir;  // PDFs go here (created if missing)
};

struct ExportProgress { int done = 0, total = 0; };

struct ExportResult {
    bool ok = false;
    std::vector<std::string> outputs;
    std::string error;
};

// One background job at a time. `post` is called from the worker thread (Host::postAppEvent is
// thread-safe): kEventExportProgress after each item, kEventExportDone once at the end.
class ExportWorker {
public:
    using Post = std::function<void(int id, intptr_t p1, intptr_t p2)>;

    ~ExportWorker();
    void start(ExportJob job, Post post);   // ignored while busy()
    bool busy() const { return busy_; }
    ExportProgress progress() const;
    ExportResult take();                    // result of the last finished job

private:
    void run(ExportJob job, Post post);

    std::thread thread_;
    std::atomic<bool> busy_{false};
    mutable std::mutex mu_;
    ExportProgress progress_;
    ExportResult result_;
};
