/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ControllerReadback.h"

#include "ControllerReader.h"

#include <algorithm>
#include <utility>

#include <log.h>

void ControllerUploadRecord::Update(const ControllerUploadRecord& newer, bool inputs, bool outputs) {
    if (inputs) {
        input = newer.input;
        reported.input = newer.reported.input;
    }
    if (outputs) {
        output = newer.output;
        reported.output = newer.reported.output;
    }
    if (inputs || outputs) {
        reported.shared = newer.reported.shared;
    }
}

ControllerReadbackWorker::ControllerReadbackWorker(std::function<void(const Result&)> onResult, Timing timing) :
    _onResult(std::move(onResult)), _timing(timing) {
}

ControllerReadbackWorker::~ControllerReadbackWorker() {
    Stop();
}

void ControllerReadbackWorker::Stop() {
    {
        std::lock_guard<std::mutex> l(_lock);
        _stop = true;
        _jobs.clear();
        _settling.clear();
    }
    _wake.notify_all();
    if (_thread.joinable()) {
        _thread.join();
    }
}

void ControllerReadbackWorker::Forget() {
    std::lock_guard<std::mutex> l(_lock);
    _jobs.clear();
    _settling.clear();
    _serials.clear();
}

bool ControllerReadbackWorker::IsCurrent(const Result& result) const {
    std::lock_guard<std::mutex> l(_lock);
    return IsCurrent(result.name, result.serial);
}

bool ControllerReadbackWorker::IsCurrent(const std::string& name, uint64_t serial) const {
    auto it = _serials.find(name);
    return it != _serials.end() && it->second == serial;
}

void ControllerReadbackWorker::Queue(Job&& job) {
    if (_stop) {
        return;
    }
    _jobs.push_back(std::move(job));
    if (!_thread.joinable()) {
        _thread = std::thread([this] { Loop(); });
    }
    _wake.notify_all();
}

void ControllerReadbackWorker::Check(const std::string& name, std::shared_ptr<const ControllerReader> reader) {
    if (reader == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> l(_lock);
    if (_settling.count(name) != 0 || std::any_of(_jobs.begin(), _jobs.end(), [&](const Job& j) { return j.name == name; })) {
        return;
    }
    Job job;
    job.name = name;
    job.reader = std::move(reader);
    job.serial = _serials[name] = _nextSerial++;
    job.due = std::chrono::steady_clock::now();
    Queue(std::move(job));
}

void ControllerReadbackWorker::AfterUpload(const std::string& name, std::shared_ptr<const ControllerReader> reader, const ControllerUploadRecord& record, bool inputs, bool outputs) {
    std::lock_guard<std::mutex> l(_lock);
    _jobs.remove_if([&](const Job& j) { return j.name == name; });
    const uint64_t serial = _serials[name] = _nextSerial++;
    if (reader == nullptr) {
        _settling.erase(name);
        return;
    }
    // an upload of the inputs is often followed by one of the outputs before the first has settled
    Job& job = _settling[name];
    job.name = name;
    job.reader = std::move(reader);
    job.serial = serial;
    job.afterUpload = true;
    job.record.Update(record, inputs, outputs);
    job.inputs |= inputs;
    job.outputs |= outputs;
    job.last = {};
    job.attempts = 0;
    job.due = std::chrono::steady_clock::now() + _timing.settle;
    Queue(Job(job));
}

void ControllerReadbackWorker::Loop() {
    std::unique_lock<std::mutex> l(_lock);
    while (!_stop) {
        if (_jobs.empty()) {
            _wake.wait(l);
            continue;
        }
        auto next = std::min_element(_jobs.begin(), _jobs.end(), [](const Job& a, const Job& b) { return a.due < b.due; });
        if (next->due > std::chrono::steady_clock::now()) {
            const auto due = next->due;
            _wake.wait_until(l, due);
            continue;
        }
        Job job = std::move(*next);
        _jobs.erase(next);
        l.unlock();
        Run(std::move(job));
        l.lock();
    }
}

void ControllerReadbackWorker::Run(Job job) {
    Result res;
    res.name = job.name;
    res.serial = job.serial;
    res.afterUpload = job.afterUpload;
    res.inputs = job.inputs;
    res.outputs = job.outputs;
    res.read = job.reader->Read(&_stop);

    if (job.afterUpload) {
        const bool settled = res.read.ok && res.read.reported == job.last;
        if (!settled && ++job.attempts < _timing.attempts) {
            job.last = res.read.reported;
            job.due = std::chrono::steady_clock::now() + _timing.retry;
            std::lock_guard<std::mutex> l(_lock);
            if (IsCurrent(job.name, job.serial)) {
                Queue(std::move(job));
            }
            return;
        }
        if (!settled) {
            spdlog::warn("{} could not be read back after the upload.", job.name);
            res.read = ControllerReadback();
        }
        {
            std::lock_guard<std::mutex> l(_lock);
            if (_stop || !IsCurrent(job.name, job.serial)) {
                return;
            }
        }
        if (settled) {
            job.record.reported = res.read.reported;
            res.read.record.Update(job.record, job.inputs, job.outputs);
            res.stored = job.reader->StoreRecord(res.read.record);
        }
        std::lock_guard<std::mutex> l(_lock);
        if (!IsCurrent(job.name, job.serial)) {
            return;
        }
        _settling.erase(job.name);
    }
    if (!_stop) {
        _onResult(res);
    }
}
