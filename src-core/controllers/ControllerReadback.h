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

#include <atomic>
#include <condition_variable>
#include <chrono>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

class ControllerReader;

// Hashes of the settings a controller itself reports. A part is empty when this
// kind of controller doesn't report it.
struct ControllerReportedConfig {
    std::string input;
    std::string output;
    std::string shared; // set by input and output uploads alike, such as the input mode

    bool operator==(const ControllerReportedConfig&) const = default;
    [[nodiscard]] bool IsEmpty() const { return input.empty() && output.empty() && shared.empty(); }
};

// What is known of the last successful uploads to a controller
struct ControllerUploadRecord {
    std::string input; // ControllerConfigHashes of what was uploaded
    std::string output;
    ControllerReportedConfig reported; // what the controller reported once it had taken them

    // Takes what an upload of the inputs and/or the outputs changes from newer
    void Update(const ControllerUploadRecord& newer, bool inputs, bool outputs);
};

struct ControllerReadback {
    bool ok = false; // everything was read
    ControllerReportedConfig reported;
    ControllerUploadRecord record; // kept on the controller, FPP only
};

// Reads controllers on its own thread, one at a time.
class ControllerReadbackWorker {
public:
    struct Result {
        std::string name;
        uint64_t serial = 0;
        bool afterUpload = false;
        bool stored = false; // the record was saved on the controller
        bool inputs = false; // what the upload covered
        bool outputs = false;
        ControllerReadback read;
    };
    struct Timing {
        // A controller restarts after an upload, so it is read until it answers the same twice
        std::chrono::milliseconds settle{ 5000 };
        std::chrono::milliseconds retry{ 3000 };
        int attempts = 40;
    };

    // onResult is called on the worker's thread. Check IsCurrent() again once on the main thread.
    explicit ControllerReadbackWorker(std::function<void(const Result&)> onResult) :
        ControllerReadbackWorker(std::move(onResult), Timing()) {}
    ControllerReadbackWorker(std::function<void(const Result&)> onResult, Timing timing);
    ~ControllerReadbackWorker();
    ControllerReadbackWorker(const ControllerReadbackWorker&) = delete;
    ControllerReadbackWorker& operator=(const ControllerReadbackWorker&) = delete;

    // A null reader is for a controller that can't be read back
    void Check(const std::string& name, std::shared_ptr<const ControllerReader> reader);
    // Waits for the controller to settle, reads it and saves the record on it where it can be.
    void AfterUpload(const std::string& name, std::shared_ptr<const ControllerReader> reader, const ControllerUploadRecord& record, bool inputs, bool outputs);
    // Not superseded by a later upload or Forget()
    [[nodiscard]] bool IsCurrent(const Result& result) const;
    void Forget();
    void Stop();

private:
    struct Job {
        std::string name;
        std::shared_ptr<const ControllerReader> reader;
        uint64_t serial = 0;
        bool afterUpload = false;
        bool inputs = false;
        bool outputs = false;
        ControllerUploadRecord record;
        ControllerReportedConfig last;
        int attempts = 0;
        std::chrono::steady_clock::time_point due;
    };

    void Queue(Job&& job);
    void Loop();
    void Run(Job job);
    [[nodiscard]] bool IsCurrent(const std::string& name, uint64_t serial) const;

    std::function<void(const Result&)> _onResult;
    Timing _timing;
    mutable std::mutex _lock;
    std::condition_variable _wake;
    std::list<Job> _jobs;
    std::map<std::string, Job> _settling; // uploads not read back yet
    std::map<std::string, uint64_t> _serials;
    uint64_t _nextSerial = 1;
    std::atomic<bool> _stop{ false };
    std::thread _thread;
};
