#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

#include "utils/BackgroundRelease.h"

using namespace std::chrono_literals;

namespace {

// Blocks a posted task until the test lets it go.
struct Gate {
    std::mutex m;
    std::condition_variable cv;
    bool open = false;

    void Wait() {
        std::unique_lock<std::mutex> lk(m);
        cv.wait(lk, [&] { return open; });
    }
    void Open() {
        {
            std::lock_guard<std::mutex> lk(m);
            open = true;
        }
        cv.notify_all();
    }
};

} // namespace

TEST_CASE("BackgroundRelease runs tasks in order off the caller's thread", "[background_release]") {
    const auto caller = std::this_thread::get_id();
    std::mutex m;
    std::vector<int> order;
    std::atomic<int> onCaller{ 0 };

    for (int i = 0; i < 20; ++i) {
        BackgroundRelease::Post([&, i]() {
            if (std::this_thread::get_id() == caller) {
                ++onCaller;
            }
            std::lock_guard<std::mutex> lk(m);
            order.push_back(i);
        });
    }
    REQUIRE(BackgroundRelease::Drain(10s));

    CHECK(onCaller == 0);
    REQUIRE(order.size() == 20);
    for (int i = 0; i < 20; ++i) {
        CHECK(order[i] == i);
    }
}

TEST_CASE("BackgroundRelease Post does not wait for a slow task", "[background_release]") {
    Gate gate;
    std::atomic<bool> ran{ false };

    BackgroundRelease::Post([&]() {
        gate.Wait();
        ran = true;
    });
    // Post returned while the task is still blocked, and Drain says it is not done.
    CHECK_FALSE(ran);
    CHECK_FALSE(BackgroundRelease::Drain(50ms));

    gate.Open();
    REQUIRE(BackgroundRelease::Drain(10s));
    CHECK(ran);
}

TEST_CASE("BackgroundRelease Drain waits for tasks queued behind a running one", "[background_release]") {
    Gate gate;
    std::atomic<int> done{ 0 };

    BackgroundRelease::Post([&]() {
        gate.Wait();
        ++done;
    });
    BackgroundRelease::Post([&]() { ++done; });

    // Drain is already waiting when the work finishes, and must wake for it
    // rather than sit out its timeout.
    std::thread opener([&]() {
        std::this_thread::sleep_for(100ms);
        gate.Open();
    });
    const auto t0 = std::chrono::steady_clock::now();
    const bool drained = BackgroundRelease::Drain(10s);
    const auto waited = std::chrono::steady_clock::now() - t0;
    opener.join();

    REQUIRE(drained);
    CHECK(done == 2);
    CHECK(waited < 5s);
}

TEST_CASE("BackgroundRelease keeps going after a task throws", "[background_release]") {
    std::atomic<bool> after{ false };

    BackgroundRelease::Post([]() { throw std::runtime_error("teardown failed"); });
    BackgroundRelease::Post([&]() { after = true; });

    REQUIRE(BackgroundRelease::Drain(10s));
    CHECK(after);
}

TEST_CASE("BackgroundRelease destroys a task's captures on the worker", "[background_release]") {
    // The point of posting a delete is that the expensive destructor runs in the
    // background, so the captured object must not outlive the task on the caller.
    struct Probe {
        explicit Probe(std::atomic<std::thread::id>* w) : where(w) {}
        ~Probe() { where->store(std::this_thread::get_id()); }
        std::atomic<std::thread::id>* where;
    };
    std::atomic<std::thread::id> destroyedOn{};
    auto probe = std::make_unique<Probe>(&destroyedOn);
    // Moved in, so the task holds the only reference.
    BackgroundRelease::Post([p = std::shared_ptr<Probe>(std::move(probe))]() {});
    REQUIRE(BackgroundRelease::Drain(10s));
    CHECK(destroyedOn.load() != std::thread::id{});
    CHECK(destroyedOn.load() != std::this_thread::get_id());
}
