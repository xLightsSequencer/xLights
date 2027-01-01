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
#include <mutex>
#include <string>
#include <thread>

// Runs folder backups on a worker thread, one at a time. Call WaitFor() before
// changing a file, so a backup still running holds what was there before.
class BackgroundBackup {
public:
    static BackgroundBackup& Instance();

    BackgroundBackup() = default;
    ~BackgroundBackup();
    BackgroundBackup(const BackgroundBackup&) = delete;
    BackgroundBackup& operator=(const BackgroundBackup&) = delete;

    // `folder` is the one being backed up, as UTF-8.
    void Run(const std::string& folder, std::function<void()> backup);

    // Returns once no backup of a folder holding this file is outstanding.
    // Hidden files are not backed up, so they are never waited for.
    void WaitFor(const std::string& path);

    // Returns once every backup is done.
    void Finish();

    bool IsBusy();

private:
    struct Task {
        std::string folder;
        std::function<void()> backup;
    };

    void Work();

    std::mutex _mutex;
    std::condition_variable _changed;
    std::list<Task> _tasks;
    std::thread _worker;
    bool _quit = false;
};
