// FixFile inside a FileUtils::BulkLookupScope must resolve exactly as it does
// outside one.

#include <catch2/catch_test_macros.hpp>

#include "../support/TempDir.h"
#include "utils/FileUtils.h"

#include <filesystem>
#include <fstream>
#include <list>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {
struct TempShow {
    TempDir tmp;
    fs::path show = tmp.path / "Show";
    fs::path media = tmp.path / "Media";
    fs::path gone = tmp.path / "Old" / "Gone"; // configured, but does not exist
    TempShow() {
        fs::create_directories(show);
        fs::create_directories(media);
        Use();
    }
    ~TempShow() {
        FileUtils::SetFixFileDirectories({});
        FileUtils::SetFixFileShowDir("");
    }
    void Use() const {
        FileUtils::SetFixFileShowDir(show.string());
        FileUtils::SetFixFileDirectories({ media.string(), gone.string() });
        FileUtils::ClearNonExistentFiles();
    }
    static void Touch(const fs::path& p) {
        fs::create_directories(p.parent_path());
        std::ofstream(p) << "x";
    }
    // Drops every cached answer, so both passes start from the disk.
    void Reset() const {
        FileUtils::SetFixFileShowDir("");
        Use();
    }
};
}

TEST_CASE("FixFile resolves the same inside a bulk lookup scope", "[fixfile]") {
    TempShow t;
    const std::vector<std::string> dirs = { "", "Faces", "faces2/Deep", "Backup", "Christmas 2023/Faces", "Images/a/b" };
    const std::vector<std::string> names = { "one.png", "Two.PNG", "caf\xC3\xA9.png", "sp ace.png", "noext", "gone.png" };
    std::mt19937 rng(7);
    for (const auto& base : { t.show, t.media, t.gone.parent_path() }) {
        for (const auto& d : dirs) {
            for (const auto& n : names) {
                if (n != "gone.png" && rng() % 3 == 0) TempShow::Touch(base / d / n);
            }
        }
    }
    std::vector<std::string> queries;
    for (const auto& prefix : { "", "/Users/someone/Documents/", "/Users/someone/Show/", "C:\\Users\\someone\\Show\\", "../", "./" }) {
        for (const auto& d : dirs) {
            for (const auto& n : names) {
                queries.push_back(std::string(prefix) + (d.empty() ? "" : d + "/") + n);
                queries.push_back(std::string(prefix) + (d.empty() ? "" : d + "/") + "TWO.png");
            }
        }
    }
    for (const std::string& showDir : { std::string(), t.show.string() }) {
        std::vector<std::string> expected;
        t.Reset();
        for (const auto& q : queries) expected.push_back(FileUtils::FixFile(showDir, q));
        t.Reset();
        FileUtils::BulkLookupScope scope;
        for (size_t i = 0; i < queries.size(); ++i) {
            INFO(queries[i]);
            CHECK(FileUtils::FixFile(showDir, queries[i]) == expected[i]);
        }
    }
}

TEST_CASE("A bulk lookup scope answers from one listing per directory", "[fixfile]") {
    TempShow t;
    TempShow::Touch(t.show / "Faces" / "first.png");
    FileUtils::BulkLookupScope scope;
    CHECK(fs::path(FileUtils::FixFile("", "/elsewhere/first.png")) == t.show / "Faces" / "first.png");
    // Found only by asking the disk again, which is what the scope avoids
    TempShow::Touch(t.show / "Faces" / "second.png");
    CHECK(FileUtils::FixFile("", "/elsewhere/second.png") == "/elsewhere/second.png");
}

// On Windows "C:" without its separator is the current directory of the drive.
TEST_CASE("A bulk lookup scope resolves below a media directory that is a root", "[fixfile]") {
    TempShow t;
    const fs::path file = t.tmp.path / "Pictures" / "here.png";
    TempShow::Touch(file);
    FileUtils::SetFixFileDirectories({ t.tmp.path.root_path().string() });
    FileUtils::BulkLookupScope scope;
    CHECK(fs::path(FileUtils::FixFile("", "/elsewhere/" + file.relative_path().generic_string())) == file);
}

TEST_CASE("A file added after a bulk lookup scope is found", "[fixfile]") {
    TempShow t;
    {
        FileUtils::BulkLookupScope scope;
        CHECK(FileUtils::FixFile("", "/elsewhere/first.png") == "/elsewhere/first.png");
    }
    TempShow::Touch(t.show / "Faces" / "second.png");
    CHECK(fs::path(FileUtils::FixFile("", "/elsewhere/second.png")) == t.show / "Faces" / "second.png");
}

TEST_CASE("ClearNonExistentFiles refreshes an open bulk lookup scope", "[fixfile]") {
    TempShow t;
    FileUtils::BulkLookupScope scope;
    CHECK(FileUtils::FixFile("", "/elsewhere/late.png") == "/elsewhere/late.png");
    TempShow::Touch(t.show / "New" / "late.png");
    FileUtils::ClearNonExistentFiles();
    CHECK(fs::path(FileUtils::FixFile("", "/elsewhere/late.png")) == t.show / "New" / "late.png");
}

TEST_CASE("Bulk lookup scopes overlap across threads", "[fixfile]") {
    TempShow t;
    TempShow::Touch(t.show / "Faces" / "here.png");
    std::vector<int> bad(8, 0);
    std::vector<std::thread> threads;
    for (int n = 0; n < 8; ++n) {
        threads.emplace_back([n, &bad, &t] {
            for (int i = 0; i < 50; ++i) {
                FileUtils::BulkLookupScope scope;
                const std::string missing = "/old/Faces/missing" + std::to_string(n) + "_" + std::to_string(i) + ".png";
                if (FileUtils::FixFile("", missing) != missing) ++bad[n];
                const std::string moved = "/old" + std::to_string(n) + "_" + std::to_string(i) + "/here.png";
                if (fs::path(FileUtils::FixFile("", moved)) != t.show / "Faces" / "here.png") ++bad[n];
                if (i % 10 == 0) FileUtils::ClearNonExistentFiles();
            }
        });
    }
    for (auto& th : threads) th.join();
    for (int b : bad) CHECK(b == 0);
}

// The listings are shared with threads the scope's owner starts, as a parallel
// model load's workers are.
TEST_CASE("A bulk lookup scope's listings are used on other threads", "[fixfile]") {
    TempShow t;
    TempShow::Touch(t.show / "Faces" / "first.png");
    FileUtils::BulkLookupScope scope;
    CHECK(fs::path(FileUtils::FixFile("", "/elsewhere/first.png")) == t.show / "Faces" / "first.png");
    TempShow::Touch(t.show / "Faces" / "second.png");
    std::string result;
    std::thread([&result] { result = FileUtils::FixFile("", "/elsewhere/second.png"); }).join();
    CHECK(result == "/elsewhere/second.png");
}

// A directory past FileUtils.cpp's kMaxListingEntries (4096) is probed rather
// than listed, so a file added to it during the scope is still found.
TEST_CASE("A bulk lookup scope probes a directory too big to list", "[fixfile]") {
    TempShow t;
    const fs::path big = t.show / "Faces";
    fs::create_directories(big);
    for (int i = 0; i < 4200; ++i) {
        std::ofstream(big / ("f" + std::to_string(i) + ".png"));
    }
    FileUtils::BulkLookupScope scope;
    CHECK(fs::path(FileUtils::FixFile("", "/elsewhere/f7.png")) == big / "f7.png");
    TempShow::Touch(big / "second.png");
    CHECK(fs::path(FileUtils::FixFile("", "/elsewhere/second.png")) == big / "second.png");
}
