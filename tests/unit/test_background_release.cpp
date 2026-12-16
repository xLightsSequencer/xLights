#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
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
    // False if the gate was still shut after `timeout`, so a test that goes
    // wrong fails instead of hanging.
    bool WaitFor(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(m);
        return cv.wait_for(lk, timeout, [&] { return open; });
    }
    void Open() {
        {
            std::lock_guard<std::mutex> lk(m);
            open = true;
        }
        cv.notify_all();
    }
};

// Constructed before main, so destroyed after the worker is shut down: that
// happens at exit too, set up on first use during the tests. Nothing can report a failure that late except the
// exit status.
struct ExitProbe {
    // TryPostAlone must refuse once the worker is gone, and must not run the
    // task on the exiting thread instead.
    std::atomic<bool> checkRefusal{ false };

    // Exit must wait for a TryPostAlone task that finishes, so it is done
    // before anything destroyed after the worker, but must give up on a stuck
    // one well before the queue's 10 s.
    std::atomic<bool> checkExitWait{ false };
    std::atomic<bool> slowAloneDone{ false };
    // Opened when exit begins, so the slow task is still running then however
    // long the tests after its case take.
    std::shared_ptr<Gate> exitBegun = std::make_shared<Gate>();
    std::chrono::steady_clock::time_point exitStarted{};
    std::shared_ptr<Gate> stuckAlone = std::make_shared<Gate>();
    std::shared_ptr<Gate> stuckAloneEnded = std::make_shared<Gate>();

    ~ExitProbe() {
        if (checkExitWait) {
            const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - exitStarted);
            if (!slowAloneDone) {
                std::fprintf(stderr, "BackgroundRelease exit did not wait for a TryPostAlone task that finishes\n");
                std::_Exit(EXIT_FAILURE);
            }
            if (waited >= 8s) {
                std::fprintf(stderr, "BackgroundRelease exit waited %lldms for a stuck TryPostAlone task\n", (long long)waited.count());
                std::_Exit(EXIT_FAILURE);
            }
            // Let the abandoned thread end, so that no thread is left blocked
            // when the process exits.
            stuckAlone->Open();
            stuckAloneEnded->WaitFor(5s);
        }
        if (checkRefusal) {
            std::atomic<bool> ran{ false };
            const bool posted = BackgroundRelease::TryPostAlone([&ran]() { ran = true; });
            if (posted || ran) {
                std::fprintf(stderr, "BackgroundRelease::TryPostAlone %s after the worker was shut down\n",
                             ran ? "ran the task on the exiting thread" : "accepted a task");
                std::_Exit(EXIT_FAILURE);
            }
            // Post has no thread left to queue on, so it runs the task inline.
            std::atomic<bool> postRan{ false };
            BackgroundRelease::Post([&postRan]() { postRan = true; });
            if (!postRan) {
                std::fprintf(stderr, "BackgroundRelease::Post did not run the task inline after the worker was shut down\n");
                std::_Exit(EXIT_FAILURE);
            }
        }
    }
} sExitProbe;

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

// Nothing waits for a TryPostAlone task, so the state its tasks touch is shared
// with them rather than left on the test's stack.

TEST_CASE("BackgroundRelease TryPostAlone runs the task on a thread of its own", "[background_release]") {
    const auto caller = std::this_thread::get_id();
    auto gate = std::make_shared<Gate>();
    auto finished = std::make_shared<Gate>();
    auto onCaller = std::make_shared<std::atomic<bool>>(false);

    // If the task ran on the caller, TryPostAlone would not return until the
    // gate below opened; the timed wait turns that into a failure, not a hang.
    REQUIRE(BackgroundRelease::TryPostAlone([=]() {
        *onCaller = std::this_thread::get_id() == caller;
        gate->WaitFor(5s);
        finished->Open();
    }));
    gate->Open();
    REQUIRE(finished->WaitFor(10s));
    CHECK_FALSE(*onCaller);
}

TEST_CASE("BackgroundRelease TryPostAlone is not held up by a stuck task", "[background_release]") {
    // A release that does not return, on the queue and on a thread of its own.
    // Shared, so a failed REQUIRE leaves the blocked tasks nothing dangling.
    auto stuckQueue = std::make_shared<Gate>();
    auto stuckAlone = std::make_shared<Gate>();
    auto queuedBehind = std::make_shared<std::atomic<bool>>(false);
    BackgroundRelease::Post([stuckQueue]() { stuckQueue->WaitFor(30s); });
    BackgroundRelease::Post([queuedBehind]() { *queuedBehind = true; });
    REQUIRE(BackgroundRelease::TryPostAlone([stuckAlone]() { stuckAlone->WaitFor(30s); }));

    auto ran = std::make_shared<Gate>();
    REQUIRE(BackgroundRelease::TryPostAlone([ran]() { ran->Open(); }));
    CHECK(ran->WaitFor(10s));
    CHECK_FALSE(*queuedBehind);

    stuckQueue->Open();
    stuckAlone->Open();
    REQUIRE(BackgroundRelease::Drain(10s));
    CHECK(*queuedBehind);
}

TEST_CASE("BackgroundRelease TryPostAlone refuses once exit has taken the worker down", "[background_release]") {
    // Make sure the worker exists, so it is shut down before sExitProbe.
    auto ran = std::make_shared<Gate>();
    REQUIRE(BackgroundRelease::TryPostAlone([ran]() { ran->Open(); }));
    REQUIRE(ran->WaitFor(10s));
    sExitProbe.checkRefusal = true;
}

TEST_CASE("BackgroundRelease exit gives TryPostAlone tasks a short wait", "[background_release]") {
    // Both still running when the tests end. sExitProbe checks the outcome.
    // No timeout on either gate: the rest of the suite can run for minutes
    // before exit, and a task whose gate never opens is detached by the exit
    // wait, so neither can hang the run.
    REQUIRE(BackgroundRelease::TryPostAlone([exitBegun = sExitProbe.exitBegun]() {
        exitBegun->Wait();
        std::this_thread::sleep_for(200ms);
        sExitProbe.slowAloneDone = true;
    }));
    REQUIRE(BackgroundRelease::TryPostAlone([stuck = sExitProbe.stuckAlone, ended = sExitProbe.stuckAloneEnded]() {
        stuck->Wait();
        ended->Open();
    }));

    // Constructed after the worker, so destroyed at or before the start of the
    // exit wait. Statics made in between may delay the wait; the slow task's
    // 200 ms still ends well inside the 2 s the wait allows, even on a slow runner.
    struct ExitClock {
        ~ExitClock() {
            sExitProbe.exitStarted = std::chrono::steady_clock::now();
            sExitProbe.exitBegun->Open();
        }
    };
    static ExitClock exitClock;
    sExitProbe.checkExitWait = true;
}
