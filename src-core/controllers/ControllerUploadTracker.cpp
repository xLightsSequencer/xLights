/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ControllerUploadTracker.h"

#include "BaseController.h"
#include "ControllerCaps.h"
#include "ControllerReader.h"
#include "../outputs/Controller.h"
#include "../outputs/OutputManager.h"
#include "../utils/UtilFunctions.h"

#include <utility>

namespace {

// Two controllers at one address can't be told apart
bool IsAlone(const Controller* controller, OutputManager* outputManager) {
    return outputManager->GetControllerCount(controller->GetType(), controller->GetColumn2Label()) == 1;
}

} // namespace

ControllerUploadTracker::ControllerUploadTracker(Store store, std::function<void()> changed, ControllerReadbackWorker::Timing timing) :
    _store(std::move(store)), _changed(std::move(changed)), _worker([this](const ControllerReadbackWorker::Result& result) { OnRead(result); }, timing) {
}

void ControllerUploadTracker::SetShow(const std::string& show) {
    std::lock_guard<std::mutex> l(_lock);
    if (_show != show) {
        _show = show;
        _reads.clear();
        _worker.Forget();
    }
}

std::string ControllerUploadTracker::Key(const std::string& what, const std::string& controllerName) const {
    return MakeControllerTimestampKey(what, controllerName, _show);
}

ControllerUploadRecord ControllerUploadTracker::LoadRecord(const std::string& controllerName) const {
    auto read = [&](const char* what) { return _store.read(Key(what, controllerName)); };
    ControllerUploadRecord res;
    res.input = read("LastInputUploadHash");
    res.output = read("LastOutputUploadHash");
    res.reported.input = read("LastInputUploadReported");
    res.reported.output = read("LastOutputUploadReported");
    res.reported.shared = read("LastUploadReported");
    return res;
}

void ControllerUploadTracker::SaveReported(const std::string& controllerName, const ControllerReportedConfig& reported, bool inputs, bool outputs) {
    if (inputs) _store.write(Key("LastInputUploadReported", controllerName), reported.input);
    if (outputs) _store.write(Key("LastOutputUploadReported", controllerName), reported.output);
    _store.write(Key("LastUploadReported", controllerName), reported.shared);
}

void ControllerUploadTracker::RecordUpload(const Controller* controller, const ControllerConfigHashes& hashes, bool inputs, bool outputs, const std::string& ip) {
    if (controller == nullptr || (!inputs && !outputs)) {
        return;
    }
    const std::string name = controller->GetName();
    const std::shared_ptr<const ControllerReader> reader = BaseController::CreateReader(controller, ControllerCaps::GetControllerConfig(controller), ip);
    ControllerUploadRecord record;
    record.input = hashes.input;
    record.output = hashes.output;
    {
        std::lock_guard<std::mutex> l(_lock);
        const std::string now = FormatTimestamp();
        auto save = [&](const std::string& what, const std::string& hash) {
            _store.write(Key(what, name), now);
            _store.write(Key(what + "Hash", name), hash);
        };
        if (inputs) save("LastInputUpload", hashes.input);
        if (outputs) save("LastOutputUpload", hashes.output);
        SaveReported(name, {}, inputs, outputs);
        _store.write(Key("LastUploadNotStored", name), reader != nullptr && reader->KeepsRecord() ? "1" : "");
        _store.flush();
        _reads.erase(name);
        _worker.AfterUpload(name, reader, record, inputs, outputs);
    }
    _changed();
}

void ControllerUploadTracker::ReadBack(OutputManager* outputManager) {
    for (auto* controller : outputManager->GetControllers()) {
        const ControllerCaps* caps = ControllerCaps::GetControllerConfig(controller);
        if (!controller->IsActive() || controller->GetLastPingState() == Output::PINGSTATE::PING_ALLFAILED || controller->GetFirstOutput() == nullptr ||
            controller->GetProtocol() == OUTPUT_ZCPP || !IsAlone(controller, outputManager)) {
            continue;
        }
        const std::shared_ptr<const ControllerReader> reader = BaseController::CreateReader(controller, caps);
        std::lock_guard<std::mutex> l(_lock);
        if (reader != nullptr && (reader->KeepsRecord() || !LoadRecord(controller->GetName()).reported.IsEmpty())) {
            _worker.Check(controller->GetName(), reader);
        }
    }
}

void ControllerUploadTracker::OnRead(const ControllerReadbackWorker::Result& result) {
    {
        std::lock_guard<std::mutex> l(_lock);
        if (!_worker.IsCurrent(result) || !result.read.ok) {
            return;
        }
        if (result.afterUpload) {
            SaveReported(result.name, result.read.reported, result.inputs, result.outputs);
            if (result.stored) {
                _store.write(Key("LastUploadNotStored", result.name), "");
            }
            _store.flush();
        }
        _reads[result.name] = result.read;
    }
    _changed();
}

ControllerUploadStatus ControllerUploadTracker::GetStatus(Controller* controller, OutputManager* outputManager, ModelManager* models) const {
    const ControllerCaps* caps = controller != nullptr ? ControllerCaps::GetControllerConfig(controller) : nullptr;
    if (caps == nullptr || !caps->SupportsUpload() || controller->GetFirstOutput() == nullptr || !IsAlone(controller, outputManager)) {
        return {};
    }
    const ControllerConfigHashes current = HashControllerConfig(controller, outputManager, models);
    const std::string name = controller->GetName();
    std::lock_guard<std::mutex> l(_lock);
    auto it = _reads.find(name);
    const ControllerReadback* read = it == _reads.end() ? nullptr : &it->second;
    const bool notStored = !_store.read(Key("LastUploadNotStored", name)).empty();
    return GetControllerUploadStatus(controller, caps, current, ChooseUploadRecord(LoadRecord(name), notStored, read), read);
}

std::string ControllerUploadTracker::GetLastUploadTime(const std::string& controllerName, bool inputs) const {
    std::lock_guard<std::mutex> l(_lock);
    return _store.read(Key(inputs ? "LastInputUpload" : "LastOutputUpload", controllerName));
}
