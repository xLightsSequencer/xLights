#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>

#include "utils/TimerTicks.h"

namespace {
    // Stands in for the message queue of the main thread.
    class Queue {
    public:
        TimerTicks::Post Post() {
            return [this](uintptr_t id, uintptr_t run) {
                std::lock_guard<std::mutex> lock(_mutex);
                _messages.emplace_back(id, run);
                return true;
            };
        }

        size_t Size() {
            std::lock_guard<std::mutex> lock(_mutex);
            return _messages.size();
        }

        bool DeliverNext(TimerTicks& ticks) {
            std::optional<std::pair<uintptr_t, uintptr_t>> message;
            {
                std::lock_guard<std::mutex> lock(_mutex);
                if (_messages.empty()) {
                    return false;
                }
                message = _messages.front();
                _messages.pop_front();
            }
            ticks.Deliver(message->first, message->second);
            return true;
        }

        void DeliverAll(TimerTicks& ticks) {
            while (DeliverNext(ticks)) {
            }
        }

    private:
        std::mutex _mutex;
        std::deque<std::pair<uintptr_t, uintptr_t>> _messages;
    };
}

TEST_CASE("Ticks do not pile up while the main thread is busy", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int handled = 0;
    const uintptr_t id = ticks.Add([&] { ++handled; });

    for (int i = 0; i < 100; ++i) {
        ticks.Tick(id, queue.Post());
    }
    CHECK(queue.Size() == 1);
    queue.DeliverAll(ticks);
    CHECK(handled == 1);

    ticks.Tick(id, queue.Post());
    queue.DeliverAll(ticks);
    CHECK(handled == 2);
}

TEST_CASE("A tick during the handler is dropped, also when the handler opens a menu", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int handled = 0;
    uintptr_t id = 0;
    id = ticks.Add([&] {
        ++handled;
        ticks.Tick(id, queue.Post());
        queue.DeliverAll(ticks);
    });

    ticks.Tick(id, queue.Post());
    queue.DeliverAll(ticks);
    CHECK(handled == 1);

    ticks.Tick(id, queue.Post());
    queue.DeliverAll(ticks);
    CHECK(handled == 2);
}

TEST_CASE("A tick that waits is dropped when its timer stops", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int handled = 0;
    const uintptr_t id = ticks.Add([&] { ++handled; });

    ticks.Tick(id, queue.Post());
    ticks.Cancel(id);

    SECTION("and stays stopped") {
        queue.DeliverAll(ticks);
        CHECK(handled == 0);
    }
    SECTION("and starts again before the old tick arrives") {
        ticks.Tick(id, queue.Post());
        CHECK(queue.Size() == 2);
        queue.DeliverNext(ticks);
        CHECK(handled == 0);
        queue.DeliverNext(ticks);
        CHECK(handled == 1);
    }
}

TEST_CASE("A tick that waits is dropped when its timer is deleted", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int handled = 0;
    int other = 0;
    const uintptr_t id = ticks.Add([&] { ++handled; });

    ticks.Tick(id, queue.Post());
    ticks.Remove(id);
    const uintptr_t next = ticks.Add([&] { ++other; });
    CHECK(next != id);
    ticks.Tick(id, queue.Post());
    CHECK(queue.Size() == 1);
    queue.DeliverAll(ticks);
    CHECK(handled == 0);
    CHECK(other == 0);
}

TEST_CASE("A handler can stop, restart or delete its own timer", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int handled = 0;
    bool remove = false;
    uintptr_t id = 0;
    id = ticks.Add([&] {
        if (remove) {
            ticks.Remove(id);
        } else {
            ticks.Cancel(id);
        }
        // Reached after the timer is gone, so the handler itself must still exist.
        ++handled;
    });

    ticks.Tick(id, queue.Post());
    queue.DeliverAll(ticks);
    CHECK(handled == 1);

    remove = true;
    ticks.Tick(id, queue.Post());
    queue.DeliverAll(ticks);
    CHECK(handled == 2);

    ticks.Tick(id, queue.Post());
    CHECK(queue.Size() == 0);
}

TEST_CASE("Timers do not hold each other up", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int second = 0;
    int first = 0;
    const uintptr_t secondId = ticks.Add([&] { ++second; });
    const uintptr_t firstId = ticks.Add([&] {
        ++first;
        // A message box in one handler still lets the other timer through.
        ticks.Tick(secondId, queue.Post());
        queue.DeliverAll(ticks);
    });

    ticks.Tick(firstId, queue.Post());
    ticks.Tick(secondId, queue.Post());
    CHECK(queue.Size() == 2);
    ticks.Cancel(secondId);
    queue.DeliverAll(ticks);
    CHECK(first == 1);
    CHECK(second == 1);
}

TEST_CASE("A timer goes on after a message that could not be posted", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int handled = 0;
    const uintptr_t id = ticks.Add([&] { ++handled; });

    ticks.Tick(id, [](uintptr_t, uintptr_t) { return false; });
    ticks.Tick(id, queue.Post());
    queue.DeliverAll(ticks);
    CHECK(handled == 1);
}

TEST_CASE("A timer goes on after its handler threw", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int handled = 0;
    const uintptr_t id = ticks.Add([&] {
        if (++handled == 1) {
            throw std::runtime_error("frame failed");
        }
    });

    ticks.Tick(id, queue.Post());
    CHECK_THROWS_AS(queue.DeliverAll(ticks), std::runtime_error);
    ticks.Tick(id, queue.Post());
    queue.DeliverAll(ticks);
    CHECK(handled == 2);
}

TEST_CASE("Every tick posted from another thread is handled once", "[timer_ticks]") {
    TimerTicks ticks;
    Queue queue;
    int posted = 0;
    int handled = 0;
    const uintptr_t id = ticks.Add([&] { ++handled; });

    std::thread waiter([&] {
        const TimerTicks::Post post = queue.Post();
        for (int i = 0; i < 20000; ++i) {
            ticks.Tick(id, [&](uintptr_t timer, uintptr_t run) {
                ++posted;
                return post(timer, run);
            });
        }
    });
    size_t most = 0;
    for (int i = 0; i < 20000; ++i) {
        most = std::max(most, queue.Size());
        queue.DeliverNext(ticks);
    }
    waiter.join();
    queue.DeliverAll(ticks);
    CHECK(posted >= 1);
    CHECK(handled == posted);
    CHECK(most <= 1);
}
