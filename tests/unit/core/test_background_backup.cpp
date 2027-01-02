#include <catch2/catch_test_macros.hpp>

#include "../support/TempDir.h"

#include "utils/BackgroundBackup.h"
#include "utils/ShowFileGuard.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <sstream>
#include <vector>

using namespace std::chrono_literals;

namespace {

void Write(const std::filesystem::path& p, const std::string& text) {
    std::ofstream(p, std::ios::binary) << text;
}

std::string Read(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

std::string Utf8(const std::filesystem::path& p) {
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

} // namespace

TEST_CASE("BackgroundBackup runs backups in order off the calling thread", "[backup]") {
    BackgroundBackup backup;
    std::vector<int> order;
    std::thread::id ran;
    backup.Run("/show", [&] {
        ran = std::this_thread::get_id();
        order.push_back(1);
    });
    backup.Run("/other", [&] { order.push_back(2); });
    backup.Finish();
    CHECK(order == std::vector<int>{ 1, 2 });
    CHECK(ran != std::this_thread::get_id());
    CHECK_FALSE(backup.IsBusy());
}

TEST_CASE("A save waits for the backup of its folder", "[backup]") {
    TempDir tmp;
    const auto file = tmp.path / "layout.xml";
    const auto copy = tmp.path / "layout.copy";
    Write(file, "original");

    std::promise<void> release;
    std::shared_future<void> released = release.get_future().share();
    BackgroundBackup::Instance().Run(Utf8(tmp.path), [=] {
        released.wait();
        std::filesystem::copy_file(file, copy);
    });
    auto save = std::async(std::launch::async, [&] {
        return ShowFileGuard::WriteFileAtomically(Utf8(file), std::string("edited"));
    });
    CHECK(save.wait_for(200ms) == std::future_status::timeout);
    release.set_value();
    CHECK(save.get());
    BackgroundBackup::Instance().Finish();
    CHECK(Read(file) == "edited");
    CHECK(Read(copy) == "original");
}

TEST_CASE("BackgroundBackup only holds up files it backs up", "[backup]") {
    std::promise<void> release;
    std::shared_future<void> released = release.get_future().share();
    BackgroundBackup backup;
    backup.Run("/shows/Caf\xc3\xa9/", [released] { released.wait(); });

    const auto waits = [&backup](const std::string& path) {
        return std::async(std::launch::async, [&backup, path] { backup.WaitFor(path); });
    };
    auto outside = waits("/shows/other/a.xsq");
    auto sibling = waits("/shows/Caf\xc3\xa9 2/a.xsq");
    auto hidden = waits("/shows/Caf\xc3\xa9/.xlights/presence/me.json");
    auto inside = waits("/Shows/Caf\xc3\xa9/Sequences/a.xsq");
    CHECK(outside.wait_for(5s) == std::future_status::ready);
    CHECK(sibling.wait_for(5s) == std::future_status::ready);
    CHECK(hidden.wait_for(5s) == std::future_status::ready);
    CHECK(inside.wait_for(200ms) == std::future_status::timeout);
    release.set_value();
    CHECK(inside.wait_for(5s) == std::future_status::ready);
    backup.Finish();
}

TEST_CASE("A backup can change its own folder without waiting on itself", "[backup]") {
    BackgroundBackup backup;
    bool done = false;
    backup.Run("/show", [&] {
        backup.WaitFor("/show/a.xml");
        done = true;
    });
    backup.Finish();
    CHECK(done);
}
