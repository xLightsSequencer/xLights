/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BackgroundRelease.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace {

// How long exit waits for queued teardown. Closing a Media Foundation reader
// takes tens of milliseconds, so this only runs out on a decoder that has
// stopped responding, and then exit should not hang on it.
constexpr std::chrono::seconds kExitWait{ 10 };

// Shared with the worker thread, so that a worker abandoned at exit still has
// it after the Worker object is gone.
struct State {
    std::mutex lock;
    std::condition_variable wake;
    std::condition_variable idle;
    std::deque<std::function<void()>> queue;
    bool busy = false;
    bool stop = false;
    bool started = false;
};

void Run(std::shared_ptr<State> s) {
    std::unique_lock<std::mutex> lk(s->lock);
    for (;;) {
        s->wake.wait(lk, [&] { return s->stop || !s->queue.empty(); });
        if (s->queue.empty()) {
            break; // stop, and nothing left to do
        }
        std::function<void()> task = std::move(s->queue.front());
        s->queue.pop_front();
        s->busy = true;
        lk.unlock();
        try {
            task();
        } catch (...) {
        }
        task = nullptr; // destroy the captures off the lock too
        lk.lock();
        s->busy = false;
        if (s->queue.empty()) {
            s->idle.notify_all();
        }
    }
}

bool WaitIdle(State& s, std::unique_lock<std::mutex>& lk, std::chrono::milliseconds timeout) {
    return s.idle.wait_for(lk, timeout, [&] { return s.queue.empty() && !s.busy; });
}

// Trivially destructible, so it can still be read after the Worker is gone.
std::atomic<bool> sWorkerGone{ false };

class Worker {
public:
    ~Worker() {
        sWorkerGone.store(true, std::memory_order_release);
        bool finished;
        {
            std::unique_lock<std::mutex> lk(state->lock);
            finished = !state->started || WaitIdle(*state, lk, kExitWait);
            state->stop = true;
            state->wake.notify_all();
        }
        if (thread.joinable()) {
            if (finished) {
                thread.join();
            } else {
                thread.detach();
            }
        }
    }

    bool Post(std::function<void()>& task) {
        std::lock_guard<std::mutex> lk(state->lock);
        if (!state->started) {
            try {
                thread = std::thread(Run, state);
            } catch (...) {
                return false;
            }
            state->started = true;
        }
        state->queue.push_back(std::move(task));
        state->wake.notify_one();
        return true;
    }

    bool Drain(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(state->lock);
        return WaitIdle(*state, lk, timeout);
    }

private:
    std::shared_ptr<State> state = std::make_shared<State>();
    std::thread thread;
};

Worker& GetWorker() {
    static Worker worker;
    return worker;
}

} // namespace

void BackgroundRelease::Post(std::function<void()> task) {
    if (!task) {
        return;
    }
    if (!sWorkerGone.load(std::memory_order_acquire) && GetWorker().Post(task)) {
        return;
    }
    try {
        task();
    } catch (...) {
    }
}

bool BackgroundRelease::Drain(std::chrono::milliseconds timeout) {
    if (sWorkerGone.load(std::memory_order_acquire)) {
        return true;
    }
    return GetWorker().Drain(timeout);
}
