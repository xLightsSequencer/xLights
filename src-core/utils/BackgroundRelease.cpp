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
#include <iterator>
#include <list>
#include <memory>
#include <mutex>
#include <thread>

namespace {

// How long exit waits for queued teardown. Closing a Media Foundation reader
// takes tens of milliseconds, so this only runs out on a decoder that has
// stopped responding, and then exit should not hang on it.
constexpr std::chrono::seconds kExitWait{ 10 };

// How long exit waits for TryPostAlone tasks, counted from the same start.
// Shorter, because these are the releases expected never to return: one that is
// only slow finishes well within it, and a stuck one holds exit no longer.
constexpr std::chrono::seconds kAloneExitWait{ 2 };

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
    // TryPostAlone tasks that have not finished.
    int aloneRunning = 0;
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

// `done` is shared rather than owned by the Worker so that a thread abandoned
// at exit can still set it after the Worker is gone.
void RunAlone(std::shared_ptr<State> s, std::shared_ptr<bool> done, std::function<void()> task) {
    try {
        task();
    } catch (...) {
    }
    task = nullptr; // destroy the captures before reporting the task finished
    std::lock_guard<std::mutex> lk(s->lock);
    *done = true;
    --s->aloneRunning;
    s->idle.notify_all();
}

bool QueueIdle(const State& s) {
    return s.queue.empty() && !s.busy;
}

bool WaitIdle(State& s, std::unique_lock<std::mutex>& lk, std::chrono::milliseconds timeout) {
    return s.idle.wait_for(lk, timeout, [&] { return QueueIdle(s); });
}

// Trivially destructible, so it can still be read during static destruction.
// A fast path only: a caller that read it just before Shutdown set it is
// refused by `stop`, under the lock.
std::atomic<bool> sWorkerGone{ false };

// Never destroyed: a Post or TryPostAlone that read sWorkerGone just before exit
// set it may still reach the Worker after Shutdown has returned, and it must
// find the Worker intact.
class Worker {
public:
    // Run once, at exit.
    void Shutdown() {
        sWorkerGone.store(true, std::memory_order_release);
        bool queueFinished;
        std::list<AloneThread> finishedAlone;
        std::list<AloneThread> stuckAlone;
        {
            std::unique_lock<std::mutex> lk(state->lock);
            const auto exitStart = std::chrono::steady_clock::now();
            state->idle.wait_until(lk, exitStart + kAloneExitWait, [&] { return QueueIdle(*state) && state->aloneRunning == 0; });
            queueFinished = state->idle.wait_until(lk, exitStart + kExitWait, [&] { return QueueIdle(*state); });
            state->stop = true;
            state->wake.notify_all();
            // Both lists are taken under the lock: a PostAlone already past the
            // sWorkerGone check may still reap `alone` once the lock is free,
            // though it starts nothing now that `stop` is set.
            TakeFinishedAlone(finishedAlone);
            stuckAlone.splice(stuckAlone.end(), alone);
        }
        if (thread.joinable()) {
            if (queueFinished) {
                thread.join();
            } else {
                thread.detach();
            }
        }
        for (auto& a : finishedAlone) {
            a.thread.join();
        }
        for (auto& a : stuckAlone) {
            a.thread.detach();
        }
    }

    bool Post(std::function<void()>& task) {
        std::lock_guard<std::mutex> lk(state->lock);
        if (state->stop) {
            return false; // exit has taken the worker down; run it inline
        }
        if (!state->started) {
            try {
                thread = std::thread(Run, state);
            } catch (...) {
                return false;
            }
            state->started = true;
        }
        state->queue.push_back(std::move(task));
        // moving a std::function can copy it (libc++, small captures); the worker must have the last one
        task = nullptr;
        state->wake.notify_one();
        return true;
    }

    bool PostAlone(std::function<void()>& task) {
        std::list<AloneThread> finished;
        bool posted = false;
        {
            std::lock_guard<std::mutex> lk(state->lock);
            // So that the threads of finished tasks do not pile up until exit.
            TakeFinishedAlone(finished);
            if (!state->stop) {
                // The node first, so that a thread is never started without a
                // place to keep it.
                bool added = false;
                try {
                    alone.push_back(AloneThread{ std::thread(), std::make_shared<bool>(false) });
                    added = true;
                    alone.back().thread = std::thread(RunAlone, state, alone.back().done, std::move(task));
                    ++state->aloneRunning;
                    posted = true;
                } catch (...) {
                    if (added) {
                        alone.pop_back();
                    }
                }
            }
        }
        // Their tasks have returned, so these only wait for the threads to exit.
        for (auto& a : finished) {
            a.thread.join();
        }
        return posted;
    }

    bool Drain(std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(state->lock);
        return WaitIdle(*state, lk, timeout);
    }

private:
    struct AloneThread {
        std::thread thread;
        std::shared_ptr<bool> done; // guarded by State::lock
    };

    // Moves the threads whose tasks have returned into `out`, to be joined off
    // the lock. Called with State::lock held.
    void TakeFinishedAlone(std::list<AloneThread>& out) {
        for (auto it = alone.begin(); it != alone.end();) {
            auto next = std::next(it);
            if (*it->done) {
                out.splice(out.end(), alone, it);
            }
            it = next;
        }
    }

    std::shared_ptr<State> state = std::make_shared<State>();
    std::thread thread;
    std::list<AloneThread> alone; // guarded by State::lock
};

Worker& GetWorker() {
    static Worker* worker = new Worker();
    // Created on first use, with the worker, so its destructor runs before the
    // destructors of anything that existed earlier: see BackgroundRelease.h.
    static struct ExitHook {
        Worker* w;
        ~ExitHook() { w->Shutdown(); }
    } exitHook{ worker };
    return *worker;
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

bool BackgroundRelease::TryPostAlone(std::function<void()> task) {
    if (!task) {
        return true; // nothing to run
    }
    if (sWorkerGone.load(std::memory_order_acquire)) {
        return false;
    }
    return GetWorker().PostAlone(task);
}

bool BackgroundRelease::Drain(std::chrono::milliseconds timeout) {
    if (sWorkerGone.load(std::memory_order_acquire)) {
        return true;
    }
    return GetWorker().Drain(timeout);
}
