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

#include <chrono>
#include <functional>

// Runs slow teardown (closing a hardware video decoder, say) on one background
// thread so the caller does not wait for it.
//
// Unlike a detached thread, the worker is drained during static destruction:
// it is created on first use, so it is destroyed before anything that existed
// earlier - the logger, Media Foundation's startup object and DLLs, the Apple
// decoder registry - and a teardown still running at exit finishes while those
// are alive. A task that is still running after the exit wait is abandoned with
// its thread.
namespace BackgroundRelease {

// Queue `task`. Runs it on the caller's thread if no worker can be used (the
// thread could not start, or static destruction has already taken it down).
// A task that throws is ignored.
void Post(std::function<void()> task);

// Wait until every task posted so far has finished. Returns false if that did
// not happen within `timeout`.
bool Drain(std::chrono::milliseconds timeout);

} // namespace BackgroundRelease
