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

// Runs slow teardown (closing a hardware video decoder, say) on background
// threads so the caller does not wait for it.
//
// Unlike a detached thread, the worker is drained during static destruction:
// it is created on first use, so it is shut down before anything that existed
// earlier - the logger, Media Foundation's startup object and DLLs, the Apple
// decoder registry - and a teardown still running at exit finishes while those
// are alive. A task that is still running after the exit wait is abandoned with
// its thread.
namespace BackgroundRelease {

// Queue `task`. Tasks run one at a time, in order, on one thread. Runs it on
// the caller's thread if no worker can be used (the thread could not start, or
// static destruction has already taken it down). A task that throws is ignored.
void Post(std::function<void()> task);

// Run `task` on a thread of its own, for teardown that may never return
// (releasing a decoder that has stopped responding): it holds up neither Post's
// queue nor another task given its own thread. Exit waits for these threads
// for a shorter time than for the queue (2 s rather than 10 s), then abandons
// any still running. Never runs `task` on the caller's thread:
// returns false if no thread can be started or static destruction has begun,
// and `task` is then destroyed without being run: the caller must leave alone
// whatever it was to release. A task that throws is ignored.
bool TryPostAlone(std::function<void()> task);

// Wait until every task posted to the queue so far has finished. Returns false
// if that did not happen within `timeout`. Tasks given their own thread by
// TryPostAlone are not waited for.
bool Drain(std::chrono::milliseconds timeout);

} // namespace BackgroundRelease
