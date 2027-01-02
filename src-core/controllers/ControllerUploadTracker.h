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

#include "ControllerConfigHash.h"
#include "ControllerReadback.h"

#include <functional>
#include <map>
#include <mutex>
#include <string>

class Controller;
class ModelManager;
class OutputManager;

// Remembers what was last uploaded to each controller and tells whether it needs
// uploading again. Shared by the desktop and the iPad, which differ in where
// settings are kept and how the status is shown.
class ControllerUploadTracker {
public:
    // Where this computer's records are kept. Used from any thread.
    struct Store {
        std::function<std::string(const std::string& key)> read;
        std::function<void(const std::string& key, const std::string& value)> write;
        std::function<void()> flush;
    };

    // changed: a status may differ from before. Called on any thread.
    ControllerUploadTracker(Store store, std::function<void()> changed, ControllerReadbackWorker::Timing timing = ControllerReadbackWorker::Timing());

    // Identifies the show the records belong to. What was read for another show is forgotten.
    void SetShow(const std::string& show);

    // hashes: HashControllerConfig() from just before the upload
    // ip: the address uploaded to, "" for the controller's own
    void RecordUpload(const Controller* controller, const ControllerConfigHashes& hashes, bool inputs, bool outputs, const std::string& ip = "");

    // Starts reading the controllers that have something to compare with, in the background.
    void ReadBack(OutputManager* outputManager);

    // Reads the live models, see HashControllerConfig()
    [[nodiscard]] ControllerUploadStatus GetStatus(Controller* controller, OutputManager* outputManager, ModelManager* models) const;
    // "" when there was none
    [[nodiscard]] std::string GetLastUploadTime(const std::string& controllerName, bool inputs) const;

    void Stop() { _worker.Stop(); }

private:
    [[nodiscard]] std::string Key(const std::string& what, const std::string& controllerName) const;
    [[nodiscard]] ControllerUploadRecord LoadRecord(const std::string& controllerName) const;
    void SaveReported(const std::string& controllerName, const ControllerReportedConfig& reported, bool inputs, bool outputs);
    void OnRead(const ControllerReadbackWorker::Result& result);

    Store _store;
    std::function<void()> _changed;
    mutable std::mutex _lock;
    std::string _show;
    std::map<std::string, ControllerReadback> _reads;
    ControllerReadbackWorker _worker; // last, so its thread ends before the rest goes
};
