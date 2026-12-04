#include "export_worker.hh"

#include <chrono>
#include <ctime>
#include <filesystem>

#include "export.hh"
#include "pdf_writer.hh"

namespace {
std::string timestamp() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y%m%d_%H%M%S", &tm);
    return buf;
}
}  // namespace

ExportWorker::~ExportWorker() {
    if (thread_.joinable()) thread_.join();
}

ExportProgress ExportWorker::progress() const {
    std::lock_guard<std::mutex> lk(mu_);
    return progress_;
}

ExportResult ExportWorker::take() {
    std::lock_guard<std::mutex> lk(mu_);
    return result_;
}

void ExportWorker::start(ExportJob job, Post post) {
    if (busy_.exchange(true)) return;
    if (thread_.joinable()) thread_.join();  // previous job already finished (busy_ was false)
    {
        std::lock_guard<std::mutex> lk(mu_);
        progress_ = {0, int(job.inputs.size())};
        result_ = {};
    }
    thread_ = std::thread([this, job = std::move(job), post = std::move(post)]() mutable { run(std::move(job), std::move(post)); });
}

void ExportWorker::run(ExportJob job, Post post) {
    ExportResult res;
    const int total = int(job.inputs.size());
    auto report = [&](int done) {
        { std::lock_guard<std::mutex> lk(mu_); progress_ = {done, total}; }
        if (post) post(kEventExportProgress, done, total);
    };

    if (job.kind == ExportJob::Kind::Pdf) {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(job.documentsDir), ec);
        std::vector<pdf::PageSource> pages;
        for (auto& p : job.inputs) pages.push_back({p});
        const std::string out = xport::uniqueOutputPath(job.documentsDir, "imgDito_" + timestamp(), "pdf");
        std::string err;
        if (pdf::writeImagesPdf(pages, job.spec, out, err, [&](int done, int) { report(done); })) {
            res.ok = true;
            res.outputs.push_back(out);
        } else {
            res.error = err;
        }
    } else {
        res.ok = true;
        int done = 0;
        for (auto& p : job.inputs) {
            std::string out, err;
            if (xport::exportImage(p, job.spec, job.picturesDir, out, err)) {
                res.outputs.push_back(out);
            } else {
                res.ok = false;
                res.error += (res.error.empty() ? "" : "; ") + err;
            }
            report(++done);
        }
    }

    {
        std::lock_guard<std::mutex> lk(mu_);
        result_ = std::move(res);
    }
    busy_ = false;
    if (post) post(kEventExportDone, 0, 0);
}
