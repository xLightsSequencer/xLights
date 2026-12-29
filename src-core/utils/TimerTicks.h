#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <utility>

// Timer ticks on their way from the thread that waits for them to the main thread, kept free of
// any UI so it can be tested. What travels is only the id of the timer and the number of its run,
// never a pointer, so a message can arrive after its timer was stopped, restarted or deleted.
class TimerTicks {
public:
    using Post = std::function<bool(uintptr_t id, uintptr_t run)>;

    uintptr_t Add(std::function<void()> handler) {
        std::lock_guard<std::mutex> lock(_mutex);
        const uintptr_t id = ++_lastId;
        _timers[id].handler = std::move(handler);
        return id;
    }

    void Remove(uintptr_t id) {
        std::lock_guard<std::mutex> lock(_mutex);
        _timers.erase(id);
    }

    // Any thread. Posts nothing while an earlier tick is waiting or being handled, which is what
    // lets the main thread catch up: a frame that overruns costs the interval it overran into.
    void Tick(uintptr_t id, const Post& post) {
        uintptr_t run = 0;
        {
            std::lock_guard<std::mutex> lock(_mutex);
            const auto it = _timers.find(id);
            if (it == _timers.end() || it->second.waiting || it->second.handling) {
                return;
            }
            it->second.waiting = true;
            run = it->second.run;
        }
        if (!post(id, run)) {
            std::lock_guard<std::mutex> lock(_mutex);
            const auto it = _timers.find(id);
            if (it != _timers.end() && it->second.run == run) {
                it->second.waiting = false;
            }
        }
    }

    // The timer stopped: a tick that is still waiting no longer counts.
    void Cancel(uintptr_t id) {
        std::lock_guard<std::mutex> lock(_mutex);
        const auto it = _timers.find(id);
        if (it != _timers.end()) {
            ++it->second.run;
            it->second.waiting = false;
        }
    }

    // Main thread. The handler may stop, restart or delete its timer.
    void Deliver(uintptr_t id, uintptr_t run) {
        std::function<void()> handler;
        {
            std::lock_guard<std::mutex> lock(_mutex);
            const auto it = _timers.find(id);
            if (it == _timers.end() || !it->second.waiting || it->second.run != run) {
                return;
            }
            it->second.waiting = false;
            it->second.handling = true;
            handler = it->second.handler;
        }
        // Also when the handler throws, or the timer would never tick again.
        struct HandledOnExit {
            TimerTicks& ticks;
            uintptr_t id;
            ~HandledOnExit() {
                std::lock_guard<std::mutex> lock(ticks._mutex);
                const auto it = ticks._timers.find(id);
                if (it != ticks._timers.end()) {
                    it->second.handling = false;
                }
            }
        } handledOnExit{ *this, id };
        handler();
    }

private:
    struct Timer {
        std::function<void()> handler;
        uintptr_t run = 0;
        bool waiting = false;
        bool handling = false;
    };

    std::mutex _mutex;
    std::map<uintptr_t, Timer> _timers;
    uintptr_t _lastId = 0;
};
