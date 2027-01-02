/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BackgroundBackup.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include <spdlog/spdlog.h>

namespace {

std::filesystem::path FromUtf8(const std::string& s) {
    return std::filesystem::path(std::u8string(s.begin(), s.end())).lexically_normal();
}

bool EqualsNoCase(const std::filesystem::path& a, const std::filesystem::path& b) {
    const std::u8string x = a.u8string();
    const std::u8string y = b.u8string();
    return std::equal(x.begin(), x.end(), y.begin(), y.end(), [](char8_t c, char8_t d) {
        return std::tolower((unsigned char)c) == std::tolower((unsigned char)d);
    });
}

// True if path is a file that a backup of folder would hold.
bool IsBackedUp(const std::string& path, const std::string& folder) {
    const std::filesystem::path file = FromUtf8(path);
    auto part = file.begin();
    for (const auto& folderPart : FromUtf8(folder)) {
        if (folderPart.empty()) {
            continue; // trailing separator
        }
        if (part == file.end() || !EqualsNoCase(*part, folderPart)) {
            return false;
        }
        ++part;
    }
    if (part == file.end()) {
        return false;
    }
    return std::none_of(part, file.end(), [](const std::filesystem::path& p) {
        return p.u8string().starts_with(u8'.');
    });
}

} // namespace

BackgroundBackup& BackgroundBackup::Instance() {
    static BackgroundBackup instance;
    return instance;
}

BackgroundBackup::~BackgroundBackup() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _quit = true;
    }
    _changed.notify_all();
    if (_worker.joinable()) {
        _worker.join();
    }
}

void BackgroundBackup::Run(const std::string& folder, std::function<void()> backup) {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _tasks.push_back({ folder, std::move(backup) });
        if (!_worker.joinable()) {
            _worker = std::thread(&BackgroundBackup::Work, this);
        }
    }
    _changed.notify_all();
}

void BackgroundBackup::WaitFor(const std::string& path) {
    std::unique_lock<std::mutex> lock(_mutex);
    if (std::this_thread::get_id() == _worker.get_id()) {
        return;
    }
    const auto outstanding = [this, &path] {
        return std::any_of(_tasks.begin(), _tasks.end(), [&path](const Task& t) { return IsBackedUp(path, t.folder); });
    };
    if (outstanding()) {
        spdlog::info("Waiting for the show folder backup before changing '{}'.", path);
        _changed.wait(lock, [&outstanding] { return !outstanding(); });
    }
}

void BackgroundBackup::Finish() {
    std::unique_lock<std::mutex> lock(_mutex);
    _changed.wait(lock, [this] { return _tasks.empty(); });
}

bool BackgroundBackup::IsBusy() {
    std::lock_guard<std::mutex> lock(_mutex);
    return !_tasks.empty();
}

void BackgroundBackup::Work() {
    std::unique_lock<std::mutex> lock(_mutex);
    for (;;) {
        _changed.wait(lock, [this] { return _quit || !_tasks.empty(); });
        if (_tasks.empty()) {
            return;
        }
        // Left in the list while it runs, so waiters still see it.
        const std::function<void()> backup = _tasks.front().backup;
        lock.unlock();
        try {
            backup();
        } catch (const std::exception& e) {
            spdlog::error("Background backup failed: {}", e.what());
        }
        lock.lock();
        _tasks.pop_front();
        _changed.notify_all();
    }
}
