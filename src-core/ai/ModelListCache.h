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

#include <mutex>
#include <string>
#include <utility>
#include <vector>

// The model list a service got from its server. The list is fetched on a worker
// thread while the UI edits the endpoint it is fetched from, so the endpoint may
// only be written through ChangeEndpoint() and read by the fetch through
// BeginFetch(). A list that arrives after the endpoint changed is dropped.
class ModelListCache {
    mutable std::mutex _lock;
    std::vector<std::string> _models;
    bool _fetched = false; // also set by a failed fetch, so it isn't repeated
    unsigned _generation = 0;

public:
    [[nodiscard]] std::vector<std::string> Models() const {
        std::lock_guard<std::mutex> l(_lock);
        return _models;
    }

    // `change` writes the endpoint and returns true if it is different.
    template <typename Fn>
    void ChangeEndpoint(Fn&& change) {
        std::lock_guard<std::mutex> l(_lock);
        if (change()) {
            _models.clear();
            _fetched = false;
            ++_generation;
        }
    }

    // Returns false if there is nothing to fetch. `copyEndpoint` copies what the
    // request needs; `generation` goes back to EndFetch().
    template <typename Fn>
    [[nodiscard]] bool BeginFetch(bool force, unsigned& generation, Fn&& copyEndpoint) {
        std::lock_guard<std::mutex> l(_lock);
        if (_fetched && !force) {
            return false;
        }
        _fetched = true;
        generation = _generation;
        copyEndpoint();
        return true;
    }

    void EndFetch(unsigned generation, std::vector<std::string> models) {
        std::lock_guard<std::mutex> l(_lock);
        if (generation == _generation) {
            _models = std::move(models);
        }
    }
};
