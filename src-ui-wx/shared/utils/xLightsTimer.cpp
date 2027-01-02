/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "xLightsTimer.h"

#ifndef __WXOSX__

// macOS drives the timer from CADisplayLink in xLightsTimer.mm.
//
// On GTK wxTimer is g_timeout_add(), a GLib main loop timeout with millisecond
// resolution, which is accurate enough to use directly.
//
// On Windows wxTimer is SetTimer()/WM_TIMER, whose period is rounded up to the
// system timer tick - 15.6ms, so a 25ms frame interval is really delivered every
// 31.2ms. timeBeginPeriod() does not help: it raises the scheduler/waitable timer
// resolution but WM_TIMER is still serviced off the USER tick. A waitable timer
// created with CREATE_WAITABLE_TIMER_HIGH_RESOLUTION does hit the requested
// interval, so Windows waits on one of those and hands the tick to the main
// thread. The wait runs on a thread pool thread rather than one of ours.
//
// The tick travels as a window message and not with CallAfter(). Menus, message
// boxes, file pickers and moving or resizing a window run a message loop of
// Windows' own, which delivers messages but only gets to CallAfter() when some
// other message happens to arrive, such as a mouse move.

#ifdef __WXMSW__

#include <windows.h>

#include <wx/thread.h>

#include <log.h>

#include <mutex>

#include "utils/TimerTicks.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace {
// QPC ticks elapsed since a reference, in 100ns units. Split the divide so the
// intermediate cannot overflow on a long running timer.
long long ElapsedIn100ns(long long ticks, long long freq) {
    return (ticks / freq) * 10000000LL + ((ticks % freq) * 10000000LL) / freq;
}
long long QpcFrequency() {
    static const long long freq = [] {
        LARGE_INTEGER f;
        ::QueryPerformanceFrequency(&f);
        return (long long)f.QuadPart;
    }();
    return freq;
}
long long QpcNow() {
    LARGE_INTEGER c;
    ::QueryPerformanceCounter(&c);
    return (long long)c.QuadPart;
}

constexpr UINT WM_TIMER_TICK = WM_APP + 1;

// Never destroyed, so that a static timer can still be deleted at exit.
TimerTicks& Ticks() {
    static TimerTicks& ticks = *new TimerTicks();
    return ticks;
}

LRESULT CALLBACK TickWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_TIMER_TICK) {
        Ticks().Deliver((uintptr_t)wParam, (uintptr_t)lParam);
        return 0;
    }
    return ::DefWindowProcW(hwnd, message, wParam, lParam);
}

// Belongs to the thread that first asks for it, which must be the main thread.
HWND TickWindow() {
    static const HWND window = [] {
        // The exe or DLL this code is in. None does today, but a DLL with its own copy
        // of this file must not end up with the window procedure of the program.
        HMODULE module = nullptr;
        ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCWSTR>(&TickWindowProc), &module);
        WNDCLASSW wc{};
        wc.lpfnWndProc = &TickWindowProc;
        wc.hInstance = module;
        wc.lpszClassName = L"xLightsTimerTicks";
        ::RegisterClassW(&wc);
        return ::CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    }();
    return window;
}
}

class xLightsTimerDataImpl
{
public:
    explicit xLightsTimerDataImpl(xLightsTimer* timer) :
        _timer(timer),
        _ticksId(Ticks().Add([timer] { timer->DoSendTimer(); })) {
    }

    ~xLightsTimerDataImpl() {
        Stop();
        Ticks().Remove(_ticksId);
        if (_handle != nullptr) {
            ::CloseHandle(_handle);
            _handle = nullptr;
        }
    }

    // The timer must be stopped, and this must be the main thread: see TickWindow().
    bool Start(int interval) {
        wxASSERT(wxThread::IsMain());

        if (interval <= 0) {
            return false;
        }
        _interval = interval;

        _window = TickWindow();
        if (_window == nullptr) {
            spdlog::error("Could not create the window for timer ticks: {}", (unsigned long)::GetLastError());
            return false;
        }

        if (_handle == nullptr) {
            _handle = ::CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
            if (_handle == nullptr) {
                // Pre-1803 does not know the flag. The coarser timer is still far
                // better than WM_TIMER.
                spdlog::debug("High resolution waitable timer unavailable ({}); falling back.", (unsigned long)::GetLastError());
                _handle = ::CreateWaitableTimerW(nullptr, FALSE, nullptr);
            }
            if (_handle == nullptr) {
                spdlog::error("Could not create a waitable timer: {}", (unsigned long)::GetLastError());
                return false;
            }
        }

        if (_wait == nullptr) {
            _wait = ::CreateThreadpoolWait(&xLightsTimerDataImpl::WaitCallback, this, nullptr);
            if (_wait == nullptr) {
                spdlog::error("Could not create a thread pool wait: {}", (unsigned long)::GetLastError());
                return false;
            }
        }

        _epoch = QpcNow();
        _ticks = 0;
        {
            std::lock_guard<std::mutex> lock(_armLock);
            _stopping = false;
            Arm();
            ::SetThreadpoolWait(_wait, _handle, nullptr);
        }
        return true;
    }

    void Stop() {
        if (_wait != nullptr) {
            {
                // The callback re-arms the wait under this lock, so taking it here
                // means no re-arm can slip in after the cancel below and leave a
                // wait outstanding when the object is closed.
                std::lock_guard<std::mutex> lock(_armLock);
                _stopping = true;
                ::SetThreadpoolWait(_wait, nullptr, nullptr);
            }
            // Must not be held under the lock - a callback already running wants it.
            ::WaitForThreadpoolWaitCallbacks(_wait, TRUE);
            ::CloseThreadpoolWait(_wait);
            _wait = nullptr;
        }
        if (_handle != nullptr) {
            ::CancelWaitableTimer(_handle);
        }
        Ticks().Cancel(_ticksId);
    }

    // Called on a thread pool thread.
    void PostTick() {
        Ticks().Tick(_ticksId, [this](uintptr_t id, uintptr_t run) {
            return ::PostMessageW(_window, WM_TIMER_TICK, (WPARAM)id, (LPARAM)run) != FALSE;
        });
    }

    int GetInterval() const {
        return _interval;
    }

private:
    // Schedules the next tick against an absolute schedule rather than "interval
    // from now", so a late tick does not push every later one out with it. If we
    // are already past a tick - a frame took longer than the interval - that tick
    // is skipped rather than fired immediately.
    void Arm() {
        const long long freq = QpcFrequency();
        long long elapsed = ElapsedIn100ns(QpcNow() - _epoch, freq);
        const long long period = (long long)_interval * 10000LL;

        ++_ticks;
        long long due = _ticks * period;
        if (due <= elapsed) {
            _ticks = elapsed / period + 1;
            due = _ticks * period;
        }

        LARGE_INTEGER relative;
        relative.QuadPart = -(due - elapsed); // negative == relative, in 100ns units
        ::SetWaitableTimer(_handle, &relative, 0, nullptr, nullptr, FALSE);
    }

    static void CALLBACK WaitCallback(PTP_CALLBACK_INSTANCE, PVOID context, PTP_WAIT, TP_WAIT_RESULT) {
        auto* self = static_cast<xLightsTimerDataImpl*>(context);
        {
            std::lock_guard<std::mutex> lock(self->_armLock);
            if (self->_stopping) {
                return;
            }
            self->Arm();
            ::SetThreadpoolWait(self->_wait, self->_handle, nullptr);
        }
        self->_timer->Notify();
    }

    xLightsTimer* _timer;
    const uintptr_t _ticksId;
    HWND _window = nullptr;
    HANDLE _handle = nullptr;
    PTP_WAIT _wait = nullptr;
    int _interval = 0;
    long long _epoch = 0;
    long long _ticks = 0;
    std::mutex _armLock;
    bool _stopping = false;
};

xLightsTimer::xLightsTimer() {
    data = new xLightsTimerDataImpl(this);
}

xLightsTimer::~xLightsTimer() {
    delete data;
    data = nullptr;
}

void xLightsTimer::Stop() {
    _running = false;
    data->Stop();
    wxTimer::Stop();
}

bool xLightsTimer::Start(int time, bool oneShot, const std::string& name) {
    if (name != "") {
        _name = name;
    }
    if (time < 0) {
        time = data->GetInterval();
    }

    data->Stop();
    wxTimer::Stop();

    // One shot timers are rare here and do not need the accuracy, so let wx have them.
    if (oneShot == wxTIMER_ONE_SHOT || !data->Start(time)) {
        bool started = wxTimer::Start(time, oneShot);
        _running = started;
        return started;
    }

    _running = true;
    return true;
}

int xLightsTimer::GetInterval() const {
    int interval = data->GetInterval();
    return interval > 0 ? interval : wxTimer::GetInterval();
}

void xLightsTimer::Notify() {
    if (!wxThread::IsMain()) {
        data->PostTick();
        return;
    }
    wxTimer::Notify();
}

void xLightsTimer::DoSendTimer() {
    // The handler may delete the timer, so nothing may follow this.
    wxTimer::Notify();
}

#else // !__WXMSW__

xLightsTimer::xLightsTimer() {}
xLightsTimer::~xLightsTimer() {}

void xLightsTimer::Stop() {
    _running = false;
    wxTimer::Stop();
}

bool xLightsTimer::Start(int time, bool oneShot, const std::string& name) {
    if (name != "") {
        _name = name;
    }
    bool started = wxTimer::Start(time, oneShot);
    _running = started;
    return started;
}

int xLightsTimer::GetInterval() const {
    return wxTimer::GetInterval();
}

void xLightsTimer::Notify() {
    wxTimer::Notify();
}

void xLightsTimer::DoSendTimer() {}

#endif // __WXMSW__

void xLightsTimer::SetName(const std::string& name) {
    _name = name;
}

#endif // !__WXOSX__
