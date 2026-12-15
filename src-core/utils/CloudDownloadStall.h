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
#include <vector>

enum class CloudFileState { Local, Downloading, Error, Waiting };

// Decides when waiting on a set of online-only files from one cloud provider
// should give up as stalled. Providers drop a downloaded file in place all at
// once, so a healthy download shows no byte progress; activity is a file that
// is downloading or has just become local. The start timeout runs from the
// last activity across all the files, not per file, because a provider may
// download one file at a time and leave the rest queued, not downloading.
class CloudDownloadStallCheck {
public:
    using ms = std::chrono::milliseconds;

    CloudDownloadStallCheck(ms startTimeout, ms maxWait, ms errorGrace = ms(1000)) :
        _startTimeout(startTimeout), _maxWait(maxWait), _errorGrace(errorGrace) {}

    // `states` holds each file still being waited on, as polled `elapsed` after
    // the wait began; a file that has just become local is passed as Local once.
    bool Stalled(const std::vector<CloudFileState>& states, ms elapsed) {
        bool active = false;
        bool waiting = false;
        bool error = false;
        for (CloudFileState s : states) {
            switch (s) {
            case CloudFileState::Local:
            case CloudFileState::Downloading:
                active = true;
                break;
            case CloudFileState::Error:
                error = true;
                break;
            case CloudFileState::Waiting:
                waiting = true;
                break;
            }
        }
        if (active) {
            _lastActivity = elapsed;
        }
        if (elapsed >= _maxWait) {
            return true;
        }
        if (error && elapsed >= _errorGrace) {
            return true;
        }
        return waiting && !active && elapsed - _lastActivity >= _startTimeout;
    }

private:
    ms _startTimeout;
    ms _maxWait;
    ms _errorGrace;
    ms _lastActivity{ 0 };
};
