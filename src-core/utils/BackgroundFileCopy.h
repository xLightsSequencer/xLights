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

#include <condition_variable>
#include <functional>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Copies files on a worker thread, such as the sequences of the startup backup.
// Call EnsureCopied() before overwriting a file, so the copy holds what was
// there before.
class BackgroundFileCopy {
public:
    struct Job {
        std::string source;
        std::string destination;
    };
    // Called once per Add(), on whichever thread copied the last file.
    using Done = std::function<void(const std::vector<std::string>& errors)>;

    static BackgroundFileCopy& Instance();

    BackgroundFileCopy() = default;
    ~BackgroundFileCopy();
    BackgroundFileCopy(const BackgroundFileCopy&) = delete;
    BackgroundFileCopy& operator=(const BackgroundFileCopy&) = delete;

    void Add(const std::vector<Job>& jobs, Done done = {});

    // Returns once no copy of this file is outstanding, copying it on the
    // calling thread if the worker has not reached it yet.
    void EnsureCopied(const std::string& path);

    // Returns once everything queued has been copied.
    void Finish();

    bool IsBusy();

private:
    struct Batch {
        size_t remaining = 0;
        std::vector<std::string> errors;
        Done done;
    };
    struct Entry {
        Job job;
        std::shared_ptr<Batch> batch;
        bool copying = false;
    };

    void Run();
    void Copy(std::list<Entry>::iterator entry, std::unique_lock<std::mutex>& lock);

    std::mutex _mutex;
    std::condition_variable _changed;
    std::list<Entry> _entries;
    std::thread _worker;
    bool _quit = false;
};
