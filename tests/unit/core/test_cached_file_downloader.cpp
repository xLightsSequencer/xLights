/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "utils/CachedFileDownloader.h"

using namespace std::chrono_literals;

namespace {
struct FetcherGuard {
    CachedFileDownloader::URLFetcher previous = CachedFileDownloader::GetURLFetcher();
    ~FetcherGuard() { CachedFileDownloader::SetURLFetcher(previous); }
};

std::string UniqueURL(const std::string& name) {
    static std::atomic<int> n{ 0 };
    return "https://cache.invalid/" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
           "/" + std::to_string(n++) + "/" + name;
}

void WriteText(const std::string& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

std::string ReadText(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), {} };
}

// Lets a blocked fetch go when a failed REQUIRE leaves the test early.
struct Gate {
    std::promise<void> promise;
    std::shared_future<void> future = promise.get_future().share();
    bool open = false;
    void Open() {
        if (!open) {
            open = true;
            promise.set_value();
        }
    }
    ~Gate() { Open(); }
};
} // namespace

TEST_CASE("A stalled download does not block other cache users", "[cache]") {
    FetcherGuard guard;
    auto& cache = CachedFileDownloader::GetDefaultCache();
    const std::string cached = UniqueURL("cached.txt");
    const std::string slow = UniqueURL("slow.txt");
    const std::string other = UniqueURL("other.txt");
    std::promise<void> started;
    auto startedFuture = started.get_future();
    std::future<std::string> slowResult, others;
    Gate gate;
    CachedFileDownloader::SetURLFetcher([&, release = gate.future](const std::string& url, const std::string& file) {
        if (url == slow) {
            started.set_value();
            release.wait();
        }
        WriteText(file, url);
        return true;
    });

    const std::string cachedFile = cache.GetFile(cached, CACHETIME_SESSION);
    REQUIRE(ReadText(cachedFile) == cached);

    slowResult = std::async(std::launch::async, [&] { return cache.GetFile(slow, CACHETIME_SESSION); });
    REQUIRE(startedFuture.wait_for(10s) == std::future_status::ready);

    others = std::async(std::launch::async, [&] {
        return cache.GetFile(cached, CACHETIME_SESSION) + "|" + ReadText(cache.GetFile(other, CACHETIME_SESSION));
    });
    const bool finished = others.wait_for(10s) == std::future_status::ready;
    gate.Open();
    CHECK(finished);
    CHECK(others.get() == cachedFile + "|" + other);
    CHECK(ReadText(slowResult.get()) == slow);
}

TEST_CASE("Concurrent downloads of one URL share the first file to finish", "[cache]") {
    FetcherGuard guard;
    auto& cache = CachedFileDownloader::GetDefaultCache();
    const std::string url = UniqueURL("same.txt");
    std::atomic<int> calls{ 0 };
    std::promise<void> firstStarted;
    auto firstFuture = firstStarted.get_future();
    std::mutex filesLock;
    std::vector<std::string> files;
    std::future<std::string> first, second;
    Gate gate;
    CachedFileDownloader::SetURLFetcher([&, release = gate.future](const std::string&, const std::string& file) {
        {
            std::lock_guard<std::mutex> l(filesLock);
            files.push_back(file);
        }
        if (calls++ == 0) {
            firstStarted.set_value();
            release.wait();
        }
        WriteText(file, "data");
        return true;
    });

    first = std::async(std::launch::async, [&] { return cache.GetFile(url, CACHETIME_SESSION); });
    REQUIRE(firstFuture.wait_for(10s) == std::future_status::ready);
    second = std::async(std::launch::async, [&] { return cache.GetFile(url, CACHETIME_SESSION); });
    const bool finished = second.wait_for(10s) == std::future_status::ready;
    gate.Open();
    CHECK(finished);
    const std::string kept = second.get();
    CHECK(first.get() == kept);
    CHECK(ReadText(kept) == "data");
    REQUIRE(files.size() == 2);
    CHECK(files[0] != files[1]);
    CHECK_FALSE(std::filesystem::exists(files[0])); // the late duplicate is removed

    CHECK(cache.GetFile(url, CACHETIME_SESSION) == kept);
    CHECK(calls == 2);
}

TEST_CASE("A failed download is tried again", "[cache]") {
    FetcherGuard guard;
    auto& cache = CachedFileDownloader::GetDefaultCache();
    const std::string url = UniqueURL("retry.txt");
    bool online = false;
    CachedFileDownloader::SetURLFetcher([&](const std::string&, const std::string& file) {
        if (online) {
            WriteText(file, "data");
        }
        return online;
    });
    CHECK(cache.GetFile(url, CACHETIME_SESSION).empty());
    online = true;
    CHECK(ReadText(cache.GetFile(url, CACHETIME_SESSION)) == "data");
}
