#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include "check.hh"
#include "export_worker.hh"
#include "test_util.hh"

using namespace tu;

namespace {
struct Recorder {
    std::mutex mu; std::condition_variable cv;
    int progress = 0; bool done = false;
    ExportWorker::Post post() {
        return [this](int id, intptr_t, intptr_t) {
            std::lock_guard<std::mutex> lk(mu);
            if (id == kEventExportProgress) ++progress;
            if (id == kEventExportDone) done = true;
            cv.notify_all();
        };
    }
    bool waitDone() {
        std::unique_lock<std::mutex> lk(mu);
        return cv.wait_for(lk, std::chrono::seconds(20), [&] { return done; });
    }
};
bool exists(const std::string& p) { FILE* f = std::fopen(p.c_str(), "rb"); if (f) std::fclose(f); return f != nullptr; }
}  // namespace

TEST(export_worker_runs_job) {
    std::string d = makeTempDir();
    io::writeFile(d + "/a.jpg", io::encodeJpeg(gradient(64, 32)));
    io::writeFile(d + "/b.png", io::encodePng(gradient(30, 30)));
    Recorder rec; ExportWorker w;
    ExportJob job; job.kind = ExportJob::Kind::Pdf; job.inputs = {d + "/a.jpg", d + "/b.png"};
    job.picturesDir = d + "/pics"; job.documentsDir = d + "/docs";
    w.start(job, rec.post());
    CHECK(rec.waitDone());
    ExportResult r = w.take();
    CHECK(r.ok && r.outputs.size() == 1 && exists(r.outputs[0]));
    CHECK(r.outputs[0].find(d + "/docs/imgDito_") == 0);
    CHECK(rec.progress == 2);
    CHECK(!w.busy());
}

TEST(export_worker_images_job_and_failure) {
    std::string d = makeTempDir();
    io::writeFile(d + "/a.png", io::encodePng(gradient(30, 30)));
    Recorder rec; ExportWorker w;
    ExportJob job; job.inputs = {d + "/a.png", d + "/missing.png"};
    job.picturesDir = d + "/pics"; job.documentsDir = d + "/docs";
    w.start(job, rec.post());
    CHECK(rec.waitDone());
    ExportResult r = w.take();
    CHECK(!r.ok && !r.error.empty());                 // one input failed...
    CHECK(r.outputs.size() == 1 && exists(r.outputs[0]));  // ...the other still exported
}
