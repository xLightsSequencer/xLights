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

#include "ControllerCaps.h"
#include "ControllerReadback.h"
#include "ControllerUploadData.h"
#include "../models/MatrixModel.h"
#include "../models/Model.h"
#include "../models/ModelManager.h"
#include "../models/Pixels.h"
#include "../outputs/Controller.h"
#include "../outputs/ControllerEthernet.h"
#include "../outputs/DDPOutput.h"
#include "../outputs/Output.h"
#include "../outputs/OutputManager.h"

#include <spdlog/fmt/fmt.h>

#include <cstdint>
#include <iterator>

namespace {

// Raise this when what is hashed changes: recorded hashes of another version
// then read as unknown instead of as a changed configuration.
constexpr const char* HASH_VERSION = "1:";

constexpr int UNSET = -9999;

bool IsCurrentVersion(const std::string& hash) {
    return hash.rfind(HASH_VERSION, 0) == 0;
}

template<typename... T>
void Add(std::string& text, const char* key, const T&... values) {
    text += key;
    ((text += fmt::format("|{}", values)), ...);
    text += '\n';
}

std::string DescribeInput(const Controller* controller) {
    std::string text;
    Add(text, "controller", controller->GetName(), controller->GetVendor(), controller->GetModel(), controller->GetVariant());
    Add(text, "input", controller->GetProtocol(), controller->GetStartChannel(), controller->GetChannels(),
        controller->IsSuppressDuplicateFrames(), controller->IsMonitoring());
    if (const auto* eth = dynamic_cast<const ControllerEthernet*>(controller); eth != nullptr) {
        Add(text, "ethernet", eth->GetIP(), eth->IsUniversePerString(), eth->GetPriority());
    }
    for (const auto* o : controller->GetOutputs()) {
        const auto* ddp = dynamic_cast<const DDPOutput*>(o);
        Add(text, "universe", o->GetType(), o->GetUniverse(), o->GetStartChannel(), o->GetChannels(), ddp != nullptr && ddp->IsKeepChannelNumbers());
    }
    return text;
}

void DescribePort(std::string& text, const UDControllerPort* port) {
    if (port->GetModelCount() == 0) {
        return;
    }
    Add(text, "port", port->GetType(), port->GetPort(), port->GetProtocol());
    for (auto* m : port->GetModels()) {
        const Model* model = m->GetModel();
        Add(text, "model", m->GetName(), m->GetProtocol(), m->GetStartChannel(), m->GetEndChannel(), m->GetUniverse(), m->GetUniverseStartChannel(),
            m->GetChannelsPerPixel(), m->GetDMXChannelOffset(), m->GetSmartRemote(), m->GetSmartRemoteType());
        Add(text, "settings", m->GetBrightness(UNSET), fmt::format("{:.2f}", m->GetGamma(UNSET)), m->GetStartNullPixels(UNSET), m->GetEndNullPixels(UNSET),
            m->GetColourOrder("unset"), m->GetDirection("unset"), m->GetGroupCount(UNSET), m->GetZigZag(UNSET), m->GetSmartTs(UNSET));
        if (port->GetType() == "Serial") {
            Add(text, "serial", model->GetControllerProtocolSpeed());
            if (IsLOREnhancedProtocol(port->GetProtocol())) {
                for (const auto& run : model->GetLOREnhancedRuns(m->GetStartChannel() - port->GetStartChannel() + 1)) {
                    Add(text, "unit", run.unit, run.startPixel, run.pixels, run.modelPixel);
                }
            }
        } else if (port->GetType() == "PWM") {
            const auto& pwm = m->GetPWMProperties();
            Add(text, "pwm", pwm.type, pwm.label, pwm.minValue, pwm.maxValue, pwm.reverse, pwm.zeroBehavior, pwm.dateType);
        } else if (const auto* matrix = dynamic_cast<const MatrixModel*>(model); matrix != nullptr && port->GetType() == "Virtual Matrix") {
            Add(text, "matrix", matrix->isVerticalMatrix(), matrix->GetNumStrings(), matrix->NodesPerString());
        }
    }
}

} // namespace

std::string HashConfigText(const std::string& text) {
    uint64_t hash = 14695981039346656037ull;
    for (char c : text) {
        hash ^= static_cast<uint8_t>(c);
        hash *= 1099511628211ull;
    }
    return fmt::format("{}{:016x}", HASH_VERSION, hash);
}

std::string ControllerUploadStatus::Label() const {
    switch (state) {
    case ControllerUploadState::Unknown: return "Unknown";
    case ControllerUploadState::UpToDate: return "Up to Date";
    case ControllerUploadState::ChangedOnController: return "Changed on Controller";
    case ControllerUploadState::NeedsUpload:
        if (inputChanged && outputChanged) return "Needs Upload";
        return inputChanged ? "Needs Input Upload" : "Needs Output Upload";
    default: return "";
    }
}

std::string ControllerUploadStatus::Token() const {
    switch (state) {
    case ControllerUploadState::Unknown: return "unknown";
    case ControllerUploadState::UpToDate: return "upToDate";
    case ControllerUploadState::ChangedOnController: return "changedOnController";
    case ControllerUploadState::NeedsUpload: return "needsUpload";
    default: return "";
    }
}

ControllerConfigHashes HashControllerConfig(Controller* controller, OutputManager* outputManager, ModelManager* models) {
    ControllerConfigHashes res;
    const std::string input = DescribeInput(controller);
    res.input = HashConfigText(input);

    // Many uploaders set the inputs along with the outputs, and the universes decide the ports' addresses
    std::string text = input;
    Add(text, "description", controller->GetDescription());
    Add(text, "fullcontrol", controller->IsFullxLightsControl());
    if (controller->IsFullxLightsControl()) {
        Add(text, "defaults", controller->GetDefaultBrightnessUnderFullControl(), fmt::format("{:.2f}", controller->GetDefaultGammaUnderFullControl()));
    }
    if (const auto* caps = controller->GetControllerCaps(); caps != nullptr) {
        for (const auto& p : caps->GetExtraPropertyDefs()) {
            Add(text, "extra", p.name, controller->GetExtraProperty(p.name, p.defaultValue));
        }
    }

    UDController cud(controller, outputManager, models, false);
    for (int p = 1; p <= cud.GetMaxPixelPort(); p++) {
        if (cud.HasPixelPort(p)) DescribePort(text, cud.GetControllerPixelPort(p));
    }
    for (int p = 1; p <= cud.GetMaxSerialPort(); p++) {
        if (cud.HasSerialPort(p)) DescribePort(text, cud.GetControllerSerialPort(p));
    }
    for (int p = 1; p <= cud.GetMaxPWMPort(); p++) {
        if (cud.HasPWMPort(p)) {
            res.hasPWM = true;
            DescribePort(text, cud.GetControllerPWMPort(p));
        }
    }
    for (int p = 1; p <= cud.GetMaxVirtualMatrixPort(); p++) {
        if (cud.HasVirtualMatrixPort(p)) DescribePort(text, cud.GetControllerVirtualMatrixPort(p));
    }
    for (int p = 1; p <= cud.GetMaxLEDPanelMatrixPort(); p++) {
        if (cud.HasLEDPanelMatrixPort(p)) DescribePort(text, cud.GetControllerLEDPanelMatrixPort(p));
    }
    res.output = HashConfigText(text);
    return res;
}

bool HasSeparateInputUpload(const Controller* controller, const ControllerCaps* caps) {
    if (caps == nullptr || !caps->SupportsInputOnlyUpload()) {
        return false;
    }
    const std::string protocol = controller->GetProtocol();
    return protocol != OUTPUT_ZCPP && (protocol != OUTPUT_DDP || caps->NeedsDDPInputUpload());
}

ControllerUploadRecord ChooseUploadRecord(const ControllerUploadRecord& local, bool notStored, const ControllerReadback* read) {
    ControllerUploadRecord res = local;
    if (read != nullptr && read->ok && !notStored) {
        res.Update(read->record, !read->record.input.empty(), !read->record.output.empty());
    }
    return res;
}

ControllerUploadStatus GetControllerUploadStatus(const Controller* controller, const ControllerCaps* caps, const ControllerConfigHashes& current,
                                                 const ControllerUploadRecord& uploaded, const ControllerReadback* read) {
    ControllerUploadStatus res;
    if (controller == nullptr || caps == nullptr || !caps->SupportsUpload() || controller->GetFirstOutput() == nullptr || controller->GetProtocol() == OUTPUT_ZCPP) {
        return res;
    }
    const bool separateInput = HasSeparateInputUpload(controller, caps);
    const bool knowInput = !separateInput || IsCurrentVersion(uploaded.input);
    const bool knowOutput = IsCurrentVersion(uploaded.output);
    res.inputChanged = separateInput && knowInput && uploaded.input != current.input;
    res.outputChanged = knowOutput && uploaded.output != current.output;
    if (res.inputChanged || res.outputChanged) {
        res.state = ControllerUploadState::NeedsUpload;
    } else if (knowInput && knowOutput) {
        auto differs = [](const std::string& then, const std::string& now) {
            return IsCurrentVersion(then) && IsCurrentVersion(now) && then != now;
        };
        const bool changed = read != nullptr && read->ok &&
                             (differs(uploaded.reported.input, read->reported.input) || differs(uploaded.reported.output, read->reported.output) ||
                              differs(uploaded.reported.shared, read->reported.shared));
        res.state = changed ? ControllerUploadState::ChangedOnController : ControllerUploadState::UpToDate;
    } else {
        res.state = ControllerUploadState::Unknown;
    }
    return res;
}
