/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BackgroundFileCopy.h"

#include "ExternalHooks.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <system_error>

#include <spdlog/spdlog.h>

namespace {

bool EqualsNoCase(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
        return std::tolower(x) == std::tolower(y);
    });
}

bool SameFile(const std::string& a, const std::string& b) {
    const std::filesystem::path pa = std::filesystem::path(a).lexically_normal();
    const std::filesystem::path pb = std::filesystem::path(b).lexically_normal();
    if (pa == pb) {
        return true;
    }
    // Catches a path spelled through a linked folder or in another case. Asking
    // the file system about every queued file is slow on a network share.
    if (!EqualsNoCase(pa.filename().string(), pb.filename().string())) {
        return false;
    }
    std::error_code ec;
    return std::filesystem::equivalent(pa, pb, ec);
}

} // namespace

BackgroundFileCopy& BackgroundFileCopy::Instance() {
    static BackgroundFileCopy instance;
    return instance;
}

BackgroundFileCopy::~BackgroundFileCopy() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _quit = true;
    }
    _changed.notify_all();
    if (_worker.joinable()) {
        _worker.join();
    }
}

void BackgroundFileCopy::Add(const std::vector<Job>& jobs, Done done) {
    if (jobs.empty()) {
        if (done) {
            done({});
        }
        return;
    }
    auto batch = std::make_shared<Batch>();
    batch->remaining = jobs.size();
    batch->done = std::move(done);
    {
        std::lock_guard<std::mutex> lock(_mutex);
        for (const auto& job : jobs) {
            _entries.push_back({ job, batch, false });
        }
        if (!_worker.joinable()) {
            _worker = std::thread(&BackgroundFileCopy::Run, this);
        }
    }
    _changed.notify_all();
}

void BackgroundFileCopy::EnsureCopied(const std::string& path) {
    std::unique_lock<std::mutex> lock(_mutex);
    for (;;) {
        auto it = _entries.begin();
        while (it != _entries.end() && !SameFile(it->job.source, path)) {
            ++it;
        }
        if (it == _entries.end()) {
            return;
        }
        if (it->copying) {
            _changed.wait(lock);
        } else {
            Copy(it, lock);
        }
    }
}

void BackgroundFileCopy::Finish() {
    std::unique_lock<std::mutex> lock(_mutex);
    _changed.wait(lock, [this] { return _entries.empty(); });
}

bool BackgroundFileCopy::IsBusy() {
    std::lock_guard<std::mutex> lock(_mutex);
    return !_entries.empty();
}

void BackgroundFileCopy::Run() {
    std::unique_lock<std::mutex> lock(_mutex);
    for (;;) {
        auto it = _entries.begin();
        while (it != _entries.end() && it->copying) {
            ++it;
        }
        if (it != _entries.end()) {
            Copy(it, lock);
        } else if (_quit && _entries.empty()) {
            return;
        } else {
            _changed.wait(lock);
        }
    }
}

// Entered and left with the lock held; the copy itself runs without it.
void BackgroundFileCopy::Copy(std::list<Entry>::iterator entry, std::unique_lock<std::mutex>& lock) {
    entry->copying = true;
    const Job job = entry->job;
    lock.unlock();

    std::string error;
    // FileExists also downloads a file that has been evicted to the cloud.
    FileExists(job.source);
    std::error_code ec;
    std::filesystem::copy_file(job.source, job.destination, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) {
        error = "Unable to copy file \"" + job.source + "\": " + ec.message();
        spdlog::error("Background copy failed: '{}' -> '{}': {}", job.source, job.destination, ec.message());
    }

    lock.lock();
    const std::shared_ptr<Batch> batch = entry->batch;
    if (!error.empty()) {
        batch->errors.push_back(error);
    }
    const bool finished = --batch->remaining == 0;
    if (finished && batch->done) {
        // Still listed while this runs, so Finish() waits for it.
        lock.unlock();
        batch->done(batch->errors);
        lock.lock();
    }
    _entries.erase(entry);
    _changed.notify_all();
}
