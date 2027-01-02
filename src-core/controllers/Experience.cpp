/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <algorithm>
#include <filesystem>
#include <unordered_set>

#include "Experience.h"
#include "ControllerCaps.h"
#include "ControllerConfigHash.h"
#include "ControllerReader.h"
#include "UtilFunctions.h"
#include "../utils/AppCallbacks.h"
#include "../utils/FloatChecks.h"
#include "../utils/string_utils.h"
#include "../models/Model.h"
#include "../models/ModelManager.h"
#include "../outputs/ControllerEthernet.h"
#include "../outputs/Output.h"
#include "../outputs/OutputManager.h"
#include "../outputs/DDPOutput.h"

#include "../utils/CurlManager.h"

#include <regex>

#include "../render/UICallbacks.h"

#include <log.h>

#include <spdlog/fmt/fmt.h>

#pragma region Private Functions
namespace {
std::string JsonStr(nlohmann::json const& j, const char* key, std::string const& def = {}) {
    auto it = j.find(key);
    return (it != j.end() && it->is_string()) ? it->get<std::string>() : def;
}
int JsonInt(nlohmann::json const& j, const char* key, int def = 0) {
    auto it = j.find(key);
    return (it != j.end() && it->is_number()) ? it->get<int>() : def;
}
}
bool Experience::GetJSONData(std::string const& url, nlohmann::json& val) const {
    std::string const sval = GetURL(url);
    if (!sval.empty()) {
        try {
            val = nlohmann::json::parse(sval);
            return true;
        } catch (nlohmann::json::parse_error& e) {
            spdlog::warn("Experience Outputs Upload: Failed to parse JSON from {}: {}", url, e.what());
        }
    }
    return false;
}

std::string Experience::PostJSONToURL(std::string const& url, nlohmann::json const& val) const {
    return PutURL(url, val.dump(), "", "", "application/json");
}
#pragma endregion

bool Experience::UploadSequence(std::string const& seq, std::string const& file, std::function<bool(int, std::string)> progress) {
    std::string const baseIP = _fppProxy.empty() ? _ip : _fppProxy;
    std::string const url = "http://" + baseIP + _baseUrl + "/upload";
    spdlog::debug("Uploading to URL: {}", url);

    std::filesystem::path fn(file);
    return CurlManager::HTTPUploadFile(url, seq, fn.filename().string(), progress);
}
bool Experience::DecodeFirmwareInformation(std::string const& firmware) {
    static std::regex firmware_regex(R"((\d+)\.(\d+)\.(\d+)?(?:\-(\d+)))", std::regex::icase);
    std::smatch m;
    if (std::regex_search(firmware, m, firmware_regex)) {
        _firmwareMajor = (int)std::strtol(m[1].str().c_str(), nullptr, 10);
        _firmwareMinor = (int)std::strtol(m[2].str().c_str(), nullptr, 10);
        _firmwarePatch = (int)std::strtol(m[3].str().c_str(), nullptr, 10);
        _firmwareBuild = (int)std::strtol(m[4].str().c_str(), nullptr, 10);
        return true;
    }
    
    spdlog::debug("Experience Outputs Upload: Failed to Parse Firmware {}", firmware);
    return false;
}

bool Experience::DecodeModelInformation(std::string const& model) {
    if (model.find('_') != std::string::npos) {
        std::string const modelYear = model.substr(model.find('_') + 1);
        _controllerModel = model.substr(0, model.find('_'));
        _modelYear = (int)strtol(modelYear.c_str(), nullptr, 10);
        return true;
    } 
    if (!model.empty()) {
        _controllerModel = model;
    }
    spdlog::debug("Experience Outputs Upload: Failed to Parse model {}", model);
    return false;
}

bool Experience::IsVersionAtLeast(int maj, int min, int patch) const {
    if (_firmwareMajor > maj) {
        return true;
    }
    if (_firmwareMajor == maj && _firmwareMinor > min) {
        return true;
    }
    if (_firmwareMajor == maj && _firmwareMinor == min && _firmwarePatch >= patch) {
        return true;
    }
    return false;
}

#pragma region Encode and Decode
int Experience::EncodeBrightness(int brightness) const
{
    //above 30 round to 10s, below 30 round to 5s
    if (brightness < 30) {
        int i = brightness + 2;
        i -= i % 5;
        return i;
    }
    int64_t ii = (int64_t)brightness + 5;
    ii -= ii % 10;
    return (int)std::min<int64_t>(ii, INT32_MAX);
}

int Experience::EncodeGamma(double gamma) const
{
    // NaN fails every comparison below only without -ffast-math.
    if (xl::isnan(gamma)) {
        return 30;
    }
    if (1.5 > gamma ) {
        return 10;
    }
    if (2.15 > gamma) {
        return 20;
    }
    if (2.4 > gamma) {
        return 23;
    }
    if (2.65 > gamma) {
        return 25;
    }
    if (2.9 > gamma) {
        return 28;
    }
    return 30;
}

std::string Experience::EncodeColorOrder(std::string const& colorOrder) const {
    //no convertion needed yet
    return Lower(colorOrder);
}
#pragma endregion

#pragma region Constructors and Destructors
Experience::Experience(std::string const& ip, std::string const& proxy) :
    BaseController(ip, proxy) {

    nlohmann::json data;

    // Get Controller Info
    if (!GetJSONData(GetStateURL(), data)) {
        spdlog::error("Error connecting to Genius controller on {}.", _ip);
        return;
    }

    nlohmann::json config;

    if (!GetJSONData(GetConfigURL(), config)) {
        spdlog::error("Error connecting to Genius controller on {}.", _ip);
        return;
    }

    if (data.is_object() && data.contains("system") && data["system"].is_object()) {
        // decode controller type
        auto const& sys = data["system"];
        _model = JsonStr(sys, "controller_model_name");
        auto const controller_model = JsonStr(sys, "controller_model");
        _version = JsonStr(sys, "firmware_version");
        _controllerType = JsonStr(sys, "controller_line");
        _numberOfPixelOutputs = JsonInt(sys, "number_of_local_outputs");
        _numberOfRemoteOutputs = JsonInt(sys, "number_of_long_range_pixel_ports");
        _numberOfSerialOutputs = JsonInt(sys, "number_of_long_range_dmx_ports");
        if (sys.contains("has_efuses") && sys["has_efuses"].is_boolean()) {
            _has_efuses = sys["has_efuses"].get<bool>();
        }
        DecodeModelInformation(controller_model);
        DecodeFirmwareInformation(_version);
        _connected = true;
        spdlog::debug("Connected to Genius controller model {} v{}.", controller_model, GetVersionStr());
    } else {
        _connected = false;
        spdlog::error("Error connecting to Genius controller on {}.", _ip);
        DisplayError(fmt::format("Error connecting to Genius controller on {}.", _ip));
    }

    if (config.is_object() && config.contains("system") && config["system"].is_object()) {
        _opMode = JsonStr(config["system"], "operating_mode", _opMode);
    }
}

#pragma endregion

#pragma region Getters and Setters

int32_t Experience::SetInputUniverses(nlohmann::json& data, Controller* controller) {
    
    spdlog::debug("Experience Inputs Upload: Uploading to {}", _ip);
    int32_t startChannel{ -1 };
    auto eth = dynamic_cast<ControllerEthernet*>(controller);
    if (eth == nullptr) {
        return startChannel;
    }
    bool const allSameSize = eth->AllSameSize();

    // Get universes based on IP
    std::list<Output*> outputs = controller->GetOutputs();
    if (outputs.empty()) {
        return startChannel;
    }

    data["system"]["friendly_name"] = eth->GetName();
    data["system"]["auto_chain_all_outputs"] = false; //disable for xLights to handle

    auto out = outputs.front();
    startChannel = out->GetStartChannel();

    if (out->GetType() == OUTPUT_E131 || out->GetType() == OUTPUT_ARTNET) {
        nlohmann::json universes;
        if (allSameSize) {
            // all the same size, make one entry
            nlohmann::json universe;
            universe["start_universe"] = out->GetUniverse();
            universe["number_of_universes"] = eth->GetOutputCount();
            universe["channels_per_universe"] = out->GetChannels();
            universe["start_channel"] = 1;
            universes.push_back(universe);
        } else {
            //not the same size, loop through them all individually
            for (auto const& it : outputs) {
                nlohmann::json universe;
                universe["start_universe"] = it->GetUniverse();
                universe["number_of_universes"] = 1;
                universe["channels_per_universe"] = it->GetChannels();
                universe["start_channel"] = it->GetStartChannel() - out->GetStartChannel() + 1;
                universes.push_back(universe);
            }
        }
        data["inputs"] = universes;
    } else if (out->GetType() == OUTPUT_DDP) {
        DDPOutput* ddp = (DDPOutput*)out;
        if (ddp->IsKeepChannelNumbers()) {
            data["system"]["start_channel"] = startChannel;
            startChannel = 1;//offset for pixel page
        } else {
            data["system"]["start_channel"] = 1;
        }
    } else  {
        //should never hit this
        DisplayError(fmt::format(
                         "Invalid Input Type For Experience Controller {}.",
                         out->GetType()));
        return startChannel;
    }

    if (_opMode == "standalone" || _opMode == "remote") {
        data["system"]["operating_mode"] = _opMode;
    } else if (out->GetType() == OUTPUT_DDP) {
        data["system"]["operating_mode"] = "ddp";
    } else {
        data["system"]["operating_mode"] = out->GetType() == OUTPUT_E131 ? "e1.31" : "artnet";
    }

    return startChannel;
}

bool Experience::SetOutputs(ModelManager* allmodels, OutputManager* outputManager, Controller* c, UICallbacks* ui) {
    ControllerEthernet* controller = dynamic_cast<ControllerEthernet*>(c);
    if (controller == nullptr) {
        ui->ShowMessage(fmt::format("{} is not a Experience controller.", c->GetName()), "Error");
        return false;
    }

    auto progressTk = ui->BeginProgress("Uploading ...", 100);
    spdlog::debug("Experience Outputs Upload: Uploading to {}", _ip);

    ui->UpdateProgress(progressTk, 0, "Scanning models");
    spdlog::info("Scanning models.");

    std::string check;
    UDController cud(controller, outputManager, allmodels, false);

    //first check rules
    auto rules = ControllerCaps::GetControllerConfig(controller);
    const bool success = cud.Check(rules, check);

    spdlog::debug(check);

    cud.Dump();
    if (!success) {
        ui->ShowMessage("Experience Upload Error:\n" + check, "Error");
        ui->UpdateProgress(progressTk, 100, "Aborting.");
        ui->EndProgress(progressTk);
        return false;
    }

    bool const fullControl = rules->SupportsFullxLightsControl() && controller->IsFullxLightsControl();
    int const defaultBrightness = EncodeBrightness(controller->GetDefaultBrightnessUnderFullControl());
    int const defaultGamma = EncodeGamma(controller->GetDefaultGammaUnderFullControl());

    bool const has_eFuses = _has_efuses || Lower(rules->GetCustomPropertyByPath("eFuses", "false")) == "true";
    spdlog::info("Initializing Pixel Output Information.");
    ui->UpdateProgress(progressTk,10, "Initializing Pixel Output Information.");

    nlohmann::json stringData;

    // get controller data from API
    if (!GetJSONData(GetConfigURL(), stringData)) {
        spdlog::error("Error connecting to Genius controller on {}.", _ip);
        return false;
    }

    spdlog::info("Initializing Universe Input Information.");
    ui->UpdateProgress(progressTk,20, "Initializing Universe Input Information.");
    int32_t const startChannel = SetInputUniverses(stringData, controller);

    if (-1 == startChannel) {
        spdlog::error("Error Calculating Universe Input Information.");
        return false;
    }

    bool unsupportedFeatures { false };
    std::string unsupportedMessage;

    spdlog::info("Figuring Out Pixel Output Information.");
    ui->UpdateProgress(progressTk,30, "Figuring Out Pixel Output Information.");
    //loop to setup string outputs
    for (int p = 1; p <= GetNumberOfPixelOutputs(); p++) {
        nlohmann::json port;
        port["long_range_port_index"] = nullptr;
        if (has_eFuses) {
            port["power_enabled"] = true;
        }
        if (cud.HasPixelPort(p)) {
            UDControllerPort* portData = cud.GetControllerPixelPort(p);
            portData->CreateVirtualStrings(false, true);
            for (const auto& pvs : portData->GetVirtualStrings()) {
                nlohmann::json vs;
                vs["n"] = pvs->_description;
                vs["sc"] = pvs->_startChannel - startChannel + 1;
                vs["ec"] = pvs->Channels() / pvs->_channelsPerPixel;
                if (pvs->_reverseSet && pvs->_reverse == "Reverse") {
                    vs["r"] = true;
                }
                if (pvs->_gammaSet) {
                    vs["g"] = EncodeGamma(pvs->_gamma);
                } else if (fullControl) {
                    vs["g"] = defaultGamma;
                }
                if (pvs->_brightnessSet) {
                    vs["b"] = EncodeBrightness(pvs->_brightness);
                } else if (fullControl) {
                    vs["b"] = defaultBrightness;
                }
                if (pvs->_startNullPixelsSet) {
                    vs["sn"] = pvs->_startNullPixels;
                }
                if (pvs->_endNullPixelsSet) {
                    vs["en"] = pvs->_endNullPixels;
                }
                if (pvs->_channelsPerPixel == 1) {
                    vs["st"] = "p2ac";
                }
                if (pvs->_colourOrderSet) {
                    vs["st"] = EncodeColorOrder(pvs->_colourOrder);
                }
                if (pvs->_groupCountSet) {
                    if (_modelYear == 2022 || !IsVersionAtLeast(1, 4, 1)) {
                        unsupportedFeatures = true;
                        unsupportedMessage = "Group Count is not supported on Firmware older then v1.4.1 or 2022 controllers.";
                    } else {
                        vs["gc"] = pvs->_groupCount;
                    }
                }
                port["virtual_strings"].push_back(vs);
            }
            port["disabled"] = false;
            stringData["outputs"][p - 1] = port;
        } else {
            if (has_eFuses) {
                port["power_enabled"] = true;
            }
            nlohmann::json vs;
            vs["sc"] = 0;
            vs["ec"] = 0;
            port["virtual_strings"].push_back(vs);
            stringData["outputs"][p - 1] = port;
        }
    }
    for (int lrIdx = 0; lrIdx < GetNumberOfRemoteOutputs(); ++lrIdx) {
        std::unordered_set<int> remoteIds;
        for (int subID = 0; subID < 4; ++subID) {
            nlohmann::json port;
            port["long_range_port_index"] = lrIdx;
            if (has_eFuses) {
                port["power_enabled"] = true;
            }
            int portID = GetNumberOfPixelOutputs() + (lrIdx * 4) + subID + 1;
            //one based
            if (cud.HasPixelPort(portID)) {
                UDControllerPort* portData = cud.GetControllerPixelPort(portID);
                portData->CreateVirtualStrings(false, true);
                int prevousSRID { 0 };
                for (const auto& pvs : portData->GetVirtualStrings()) {
                    nlohmann::json vs;

                    if (pvs->_isDummy) {
                        vs["sc"] = 0;
                        vs["ec"] = 0;
                    } else {
                        vs["n"] = pvs->_description;
                        vs["sc"] = pvs->_startChannel - startChannel + 1;
                        vs["ec"] = pvs->Channels() / pvs->_channelsPerPixel;

                        if (pvs->_reverseSet && pvs->_reverse == "Reverse") {
                            vs["r"] = true;
                        }
                        if (pvs->_gammaSet) {
                            vs["g"] = EncodeGamma(pvs->_gamma);
                        } else if (fullControl) {
                            vs["g"] = defaultGamma;
                        }
                        if (pvs->_brightnessSet) {
                            vs["b"] = EncodeBrightness(pvs->_brightness);
                        } else if (fullControl) {
                            vs["b"] = defaultBrightness;
                        }
                        if (pvs->_startNullPixelsSet) {
                            vs["sn"] = pvs->_startNullPixels;
                        }
                        if (pvs->_endNullPixelsSet) {
                            vs["en"] = pvs->_endNullPixels;
                        }
                        if (pvs->_colourOrderSet) {
                            vs["st"] = EncodeColorOrder(pvs->_colourOrder);
                        }
                        if (pvs->_groupCountSet) {
                            if (_modelYear == 2022 || !IsVersionAtLeast(1, 4, 1)) {
                                unsupportedFeatures = true;
                                unsupportedMessage = "Group Count is not supported on Firmware before v1.4.0 or 2022 controllers.";
                            } else {
                                vs["gc"] = pvs->_groupCount;
                            }
                        }
                    }
                    if (pvs->_smartRemote > 0) {
                        vs["ri"] = pvs->_smartRemote - 1;
                        if (prevousSRID + 1 != pvs->_smartRemote) {
                            for (int st_id = prevousSRID + 1; st_id < pvs->_smartRemote; ++st_id) {
                                nlohmann::json dum_vs;
                                dum_vs["sc"] = 0;
                                dum_vs["ec"] = 0;
                                dum_vs["ri"] = st_id - 1;
                                port["virtual_strings"].push_back(dum_vs);
                                remoteIds.insert(st_id);
                            }
                        }
                        remoteIds.insert(pvs->_smartRemote);
                    }     

                    prevousSRID = pvs->_smartRemote;
                    port["virtual_strings"].push_back(vs);
                }
                port["disabled"] = false;
                stringData["outputs"][portID - 1] = port;
            } else {
                if (has_eFuses) {
                    port["power_enabled"] = true;
                }
                nlohmann::json vs;
                vs["sc"] = 0;
                vs["ec"] = 0;
                vs["ri"] = 0;
                port["virtual_strings"].push_back(vs);
                stringData["outputs"][portID - 1] = port;
            }
        }
        //pad end with extra remotes to match other ports on receiver
        for (int subID = 0; subID < 4; ++subID) {
            int const portID = GetNumberOfPixelOutputs() + (lrIdx * 4) + subID + 1;
            while (stringData["outputs"][portID - 1]["virtual_strings"].size() < remoteIds.size()) {
                nlohmann::json vs;
                vs["sc"] = 0;
                vs["ec"] = 0;
                vs["ri"] = stringData["outputs"][portID - 1]["virtual_strings"].size();
                stringData["outputs"][portID - 1]["virtual_strings"].push_back(vs);
            }
        }

        if (remoteIds.size() != 0) {
            stringData["long_range_ports"][lrIdx]["number_of_receivers"] = remoteIds.size();
            stringData["long_range_ports"][lrIdx]["type"] = "pixel";
        } else {
            stringData["long_range_ports"][lrIdx]["number_of_receivers"] = 1;
            stringData["long_range_ports"][lrIdx]["type"] = "pixel";
        }
    }

    if (unsupportedFeatures) {
        ui->ShowMessage("Experience Upload Error:\n" + unsupportedMessage, "Error");
        ui->UpdateProgress(progressTk, 100, "Aborting.");
        ui->EndProgress(progressTk);
        return false;
    }

    spdlog::info("Figuring Out DMX Output Information.");
    ui->UpdateProgress(progressTk,50, "Figuring Out DMX Output Information.");

    for (int sp = 1; sp <= GetNumberOfSerial(); sp++) {
        nlohmann::json sport;
        sport["long_range_port_index"] = GetNumberOfRemoteOutputs() + sp - 1;
        int const portID = GetNumberOfPixelOutputs() + (GetNumberOfRemoteOutputs() * 4) + sp;
        int const lrIdx = GetNumberOfRemoteOutputs() + sp - 1;
        if (cud.HasSerialPort(sp)) {
            UDControllerPort* portData = cud.GetControllerSerialPort(sp);
            nlohmann::json vs;
            vs["sc"] = portData->GetStartChannel() - startChannel + 1;
            vs["ec"] = portData->Channels();
            sport["virtual_strings"].push_back(vs);
            sport["disabled"] = false;
            stringData["outputs"][portID - 1] = sport;
            stringData["long_range_ports"][lrIdx]["number_of_receivers"] = 1;
            stringData["long_range_ports"][lrIdx]["type"] = "dmx";
        } else {
            nlohmann::json vs;
            vs["sc"] = 0;
            vs["ec"] = 0;
            sport["virtual_strings"].push_back(vs);
            stringData["outputs"][portID - 1] = sport;
            stringData["long_range_ports"][lrIdx]["number_of_receivers"] = 1;
            stringData["long_range_ports"][lrIdx]["type"] = "dmx";
        }
    }

    spdlog::info("Uploading Output Information.");
    ui->UpdateProgress(progressTk,70, "Uploading String Output Information.");

    PostJSONToURL(GetConfigURL(), stringData);
    ui->UpdateProgress(progressTk, 100, "Done.");
    ui->EndProgress(progressTk);
    return true;
}
#pragma endregion

namespace {

class GeniusReader : public ControllerReader {
public:
    using ControllerReader::ControllerReader;

    bool ReadConfig(const ControllerRequests& requests, ControllerReadback& res) const override {
        nlohmann::json cfg;
        if (!requests.GetJSON("/api/config", cfg) || !cfg.is_object() || !cfg.contains("outputs") || !cfg["outputs"].is_array()) {
            return false;
        }
        nlohmann::json all = Pick(cfg, { "inputs", "outputs", "long_range_ports" });
        RemoveKeys(all["outputs"], { "power_enabled" }); // may be switched off by a fuse
        all["system"] = Pick(Child(cfg, { "system" }), { "friendly_name", "auto_chain_all_outputs", "start_channel", "operating_mode" });
        res.reported.output = HashConfigText(Dump(NormaliseNumbers(all)));
        return true;
    }
};

} // namespace

std::unique_ptr<ControllerReader> Experience::CreateReader(const ControllerReaderTarget& target) {
    return std::make_unique<GeniusReader>(target);
}
