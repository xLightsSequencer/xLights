/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <set>

#include "ESPixelStick.h"
#include "../models/Model.h"
#include "../outputs/OutputManager.h"
#include "../outputs/Output.h"
#include "../outputs/DDPOutput.h"
#include "../models/ModelManager.h"
#include "UtilFunctions.h"
#include "../utils/AppCallbacks.h"
#include "../utils/string_utils.h"
#include "ControllerCaps.h"
#include "ControllerConfigHash.h"
#include "ControllerReader.h"
#include "../render/UICallbacks.h"
#include "../outputs/ControllerEthernet.h"

#include <chrono>
#include <thread>

#include <log.h>

#include <vector>

#pragma region Global Data
static std::map<std::string, std::string> EspsV4ColorOrders = {
    { "rgb",        "rgb"  },
    { "rbg",        "rbg"  },
    { "gbr",        "gbr"  },
    { "grb",        "grb"  },
    { "brg",        "brg"  },
    { "bgr",        "bgr"  },
    { "wrgb",       "wrgb" },
    { "wrbg",       "wrbg" },
    { "wgbr",       "wgbr" },
    { "wgrb",       "wgrb" },
    { "wbrg",       "wbrg" },
    { "wbgr",       "wbgr" },
    { "rgbw",       "rgbw" },
    { "rbgw",       "rbgw" },
    { "gbrw",       "gbrw" },
    { "grbw",       "grbw" },
    { "brgw",       "brgw" },
    { "bgrw",       "bgrw" },
    { "undefined",  "rgb"  },
    { "undefinedw", "rgbw" }
};

#pragma endregion

#pragma region Constructors and Destructors
// This is tested with a pixel stick running v3.0 of the firmware
ESPixelStick::ESPixelStick(const std::string& ip, const std::string &proxy) : BaseController(ip, proxy) {

    
    spdlog::debug("connecting to ESPixelStick controller on {}.", _ip);

    if (!CheckHTTPconnection()) 
    {
        if (!CheckWsConnection()) {
            _connected = false;
            spdlog::error("Error connecting to ESPixelStick controller on {}.", _ip);
        }
    }
}
#pragma endregion

#pragma region Private Functions

bool ESPixelStick::CheckWsConnection()
{
    _wsClient.Connect(_ip, "/ws");

    if (_wsClient.IsConnected()) {
        _model = "ESPixelStick";
        _connected = true;
        _wsClient.Send("G2");
        _version = GetFromJSON("", "version", GetWSResponse());
        if (!_wsClient.IsConnected()) {
            _connected = false;
            return false;
        }
        spdlog::debug("Connected to ESPixelStick WebSocket - Firmware Version {}", _version);
        return true;
    }

    return false;
}

bool ESPixelStick::CheckHTTPconnection()
{
    
    spdlog::debug("CheckHTTPconnection ", (const char*)_ip.c_str());

    // open HTTP connection to get admininfo
    nlohmann::json HttpResponse;
    if (GetAdminInformation(HttpResponse)) {
        if (!HttpResponse.is_object() || !HttpResponse.contains("version") || !HttpResponse["version"].is_string()) {
            return false;
        }
        _UsingHttpConfig = true;
        _model = "ESPixelStick";
        _connected = true;
        _version = HttpResponse["version"].get<std::string>();
        spdlog::debug("Connected to ESPixelStick HTTP - Firmware Version {}", _version);
        return true;
    }

    return false;
}

bool ESPixelStick::GetAdminInformation(nlohmann::json& Response)
{
    
    spdlog::debug("GetAdminInformation: Getting ESPSv4 HTTP admin info");
    return GetHttpConfig("admininfo", "admin", Response);
}

bool ESPixelStick::GetInputConfig(nlohmann::json& Response) {
    
    spdlog::debug("GetInputConfig: Getting ESPSv4 HTTP input config");
    return (_UsingHttpConfig) ? GetHttpConfig("input_config", "input_config", Response) : GetWsConfig("input", "input_config", Response);
}

bool ESPixelStick::SetInputConfig(nlohmann::json& Data) {
    
    spdlog::debug("SetInputConfig: Setting ESPSv4 HTTP input config");
    return (_UsingHttpConfig) ? SetHttpConfig("input_config", "input_config", Data) : SetWsConfig("input", "input_config", Data);
}

bool ESPixelStick::GetOutputConfig(nlohmann::json& Response) {
    
    spdlog::debug("GetOutputConfig: Getting ESPSv4 HTTP output config");
    return (_UsingHttpConfig) ? GetHttpConfig("output_config", "output_config", Response) : GetWsConfig("output", "output_config", Response);
}

bool ESPixelStick::SetOutputConfig(nlohmann::json& Data) {
    
    spdlog::debug("SetOutputConfig: Setting ESPSv4 HTTP output config");
    return ((_UsingHttpConfig) ? SetHttpConfig("output_config", "output_config", Data) : SetWsConfig("output", "output_config", Data));
}

bool ESPixelStick::GetHttpConfig(std::string const& FileName, std::string const& key, nlohmann::json& Response) {
    
    spdlog::debug("GetHttpConfig: Getting ESPSv4 HTTP config file");

    std::string const url = "/conf/" + FileName + ".json";
    std::string const RawData = GetURL(url);
    // spdlog::debug(std::string("GetHttpConfig: RawData: ") + RawData);
    try
    {
        nlohmann::json ParsedData = nlohmann::json::parse(RawData);
        Response = ParsedData[key];
    }
    catch (const nlohmann::json::exception& ex)
    {
        Response.clear();
        spdlog::debug(std::string("GetHttpConfig: ERROR: Could not parse json: ") + RawData);
        spdlog::error(std::string("GetHttpConfig: ERROR: Could not parse json: ") + ex.what());
    }

    spdlog::debug(std::string("GetHttpConfig: Response: ") + std::to_string(Response.size()));
    return (0 != Response.size());
}

bool ESPixelStick::SetHttpConfig(std::string const& filename, std::string const& key, nlohmann::json const& Data) {
    
    spdlog::debug("SetHttpConfig: Setting ESPSv4 HTTP config file");

    std::string const baseIP = _fppProxy.empty() ? _ip : _fppProxy;
    std::string const url = "http://" + baseIP + _baseUrl + "/conf/" + filename + ".json";

    nlohmann::json newJson;
    newJson[key] = Data;
    std::string newData = newJson.dump();
    // spdlog::debug(std::string("SetHttpConfig: newData: '") + newData + "'");

    std::string const contentType = "application/json";
    int ReturnCode = -1;
    std::vector<unsigned char> value(newData.begin(), newData.end());
    CurlManager::INSTANCE.doPost(url, contentType, value, ReturnCode);

    // spdlog::debug(std::string("SetHttpConfig: ReturnCode: '") + std::to_string(ReturnCode) + "'");
    return (200 == ReturnCode);
}

bool ESPixelStick::GetWsConfig(std::string const& SectionName, std::string const& key, nlohmann::json& Response) {
    
    spdlog::debug("GetWsConfig: Getting ESPSv4 HTTP config file");

    nlohmann::json newJson;
    newJson["cmd"]["get"] = SectionName;
    // spdlog::debug(std::string("GetWsConfig: cmd: ") + newJson.dump());
    _wsClient.Send(newJson.dump());
    std::string const RawData = GetWSResponse();
    try {
        nlohmann::json ParsedData = nlohmann::json::parse(RawData);
        Response = ParsedData["get"][key];
    } catch (const nlohmann::json::exception& ex) {
        Response.clear();
        spdlog::debug(std::string("GetWsConfig: ERROR: Could not parse json: ") + RawData);
        spdlog::error(std::string("GetWsConfig: ERROR: Could not parse json: ") + ex.what());
    }

    // spdlog::debug(std::string("GetWsConfig: Response: ") + std::to_string(Response.Size()));
    return (0 != Response.size());
}

bool ESPixelStick::SetWsConfig(std::string const& SectionName, std::string const& key, nlohmann::json const & Data) {
    
    spdlog::debug("SetWsConfig: Setting ESPSv4 HTTP config file");

    nlohmann::json newJson;
    newJson["cmd"]["set"][SectionName] = Data;
    // spdlog::debug(std::string("SetWsConfig: cmd: ") + newJson.dump());
    _wsClient.Send(newJson.dump());

    std::string const RawData = GetWSResponse();
    // spdlog::debug(std::string("SetWsConfig: RawData: ") + RawData);
    nlohmann::json Response;
    try {
        nlohmann::json ParsedData = nlohmann::json::parse(RawData);
        Response = ParsedData["cmd"];
    } catch (const nlohmann::json::exception& ex) {
        spdlog::debug(std::string("SetWsConfig: ERROR: Could not parse json: ") + RawData);
        spdlog::error(std::string("SetWsConfig: ERROR: Could not parse json: ") + ex.what());
    }

    std::string const returnValue = Response.is_string() ? Response.get<std::string>() : "";
    // spdlog::debug(std::string("SetWsConfig: returnValue: '") + returnValue + "'");
    bool const result = returnValue == "OK";
    // spdlog::debug(std::string("SetWsConfig: result: ") + std::to_string(result));
    return result;
}

std::string ESPixelStick::GetWSResponse()
{
    const auto start = std::chrono::steady_clock::now();
    auto diff = std::chrono::milliseconds(0);
    std::string resp = "";
    while (diff < std::chrono::milliseconds(500) && resp.empty()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        resp = _wsClient.Receive();
        diff = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    }
    return resp;
}

std::string ESPixelStick::GetFromJSON(std::string const& section, std::string const& key, std::string const & json) const {
    
    // skip over the "G2" header or whatever

    try {
        for (int x = 0; x < (int)json.size(); x++) {
            if (json[x] == '{' || json[x] == '[') {
                std::string const config = json.substr(x);
                nlohmann::json origJson = nlohmann::json::parse(config);
                nlohmann::json val = origJson;
                if (!section.empty()) {
                    val = origJson[section];
                }
                if (!val.contains(key)) {
                    return "";
                }

                val = val.at(key);
                if (val.is_string()) {
                    return val.get<std::string>();
                }
                if (val.is_number_integer()) {
                    if (val.is_number_unsigned()) {
                        return std::to_string(val.get<uint64_t>());
                    }
                    return std::to_string(val.get<int64_t>());
                }
                if (val.is_number_float()) {
                    return std::to_string(val.get<float>());
                }
            }
        }
    } catch (const nlohmann::json::exception& ex) {
        spdlog::error(std::string("GetFromJSON: ERROR: Could not parse json: ") + ex.what());
    }

    return "";
}

bool EspsPort::WriteConfigToJson(nlohmann::json& JsonConfig) {
    uint32_t NumItemsChanged = 0;
    nlohmann::json& CurrentPort = JsonConfig["channels"][PortId];

    if (!CurrentPort["type"].is_number_integer() || std::to_string(CurrentPort["type"].get<int>()) != CurrentProtocolId)
    {
        NumItemsChanged++;
        CurrentPort["type"] = (int)std::strtol(CurrentProtocolId.c_str(), nullptr, 10);
    }
    nlohmann::json& CurrentProtocol = CurrentPort[CurrentProtocolId];

    NumItemsChanged += ProtocolsByName[CurrentProtocolName].WriteConfigToJson(CurrentProtocol);

    return NumItemsChanged != 0;
} // WriteConfigToJson

int EspsV4Protocol::WriteConfigToJson(nlohmann::json& JsonConfig)
{
    

    for (auto const& [ElementName, ElementValue] : Settings)
    {
        if (ElementName == "type")
        {
            // never write the type field
            continue;
        }

        if (JsonConfig[ElementName].is_string())
        {
            JsonConfig[ElementName] = ElementValue;
        }
        else if (JsonConfig[ElementName].is_number_float())
        {
            double temp;
            temp = std::strtod(ElementValue.c_str(), nullptr);
            JsonConfig[ElementName] = temp;
            // spdlog::debug("float:ElementName: '" + ElementName + "' value: '" + std::to_string(JsonConfig[ElementName].get<float>()) + "'");
        }
        else if (JsonConfig[ElementName].is_number_integer())
        {
            JsonConfig[ElementName] = (int64_t)strtoll(ElementValue.c_str(), nullptr, 10);
        }
        else if (JsonConfig[ElementName].is_boolean())
        {
            JsonConfig[ElementName] = Lower(ElementValue) == "true";
        }
        else
        {
            spdlog::error("EspsV4Protocol:WriteConfigToJson: Encountered an unsupported field type in the esps protocol configuration for Element: " + ElementName);
            continue;
        }
    }

    return NumItemsChanged;
} // WriteConfigToJson

#pragma endregion

#pragma region Getters and Setters
bool ESPixelStick::SetInputUniverses(Controller* controller, UICallbacks* ui) {
    
    if (_version.empty()) {
        spdlog::error("ESPixelStick Inputs Upload: no firmware version from {}.", _ip);
        ui->ShowMessage("ESPixelStick: could not read the firmware version from " + _ip + ".", "Error");
        return false;
    }

    if (_version[0] == '4') {
        //only needed on V4.   V3 will upload inputs with outputs

        bool changed = false;
        nlohmann::json inputConfig; // get the input_config element
        
        // An unreachable or older controller returns an empty or differently shaped
        // config; indexing that with operator[] yields nulls and get<> throws.
        if (!GetInputConfig(inputConfig) || !inputConfig.is_object() || !inputConfig.contains("channels") ||
            !inputConfig["channels"].contains("0") || !inputConfig["channels"]["0"].contains("type") ||
            !inputConfig["channels"]["0"]["type"].is_number_integer()) {
            spdlog::warn("ESPixelStick Inputs Upload: could not read the input configuration from {}.", _ip);
            ui->ShowMessage("ESPixelStick: could not read the input configuration from " + _ip + ".", "Error");
            return false;
        }
        nlohmann::json& channel0 = inputConfig["channels"]["0"];
        auto typeOf = [&channel0](const std::string& idx) -> std::string {
            if (!channel0.contains(idx) || !channel0[idx].is_object() || !channel0[idx].contains("type") || !channel0[idx]["type"].is_string()) {
                return "";
            }
            return channel0[idx]["type"].get<std::string>();
        };
        // Firmware versions differ on whether these are numbers or strings.
        auto asString = [](const nlohmann::json& j) -> std::string {
            return j.is_string() ? j.get<std::string>() : j.dump();
        };

        std::list<Output*> outputs = controller->GetOutputs();
        if (outputs.empty()) {
            return false;
        }

        std::string type = "DDP";
        int startUniverse = 0;
        int chanPerUniverse = 512;
        if (outputs.front()->GetType() == OUTPUT_E131) {
            type = "E1.31";
            startUniverse = outputs.front()->GetUniverse();
            chanPerUniverse = outputs.front()->GetChannels();
        } else if (outputs.front()->GetType() == OUTPUT_ARTNET) {
            type = "Artnet";
            startUniverse = outputs.front()->GetUniverse();
            chanPerUniverse = outputs.front()->GetChannels();
        }
        std::string s_origTypeIdx = std::to_string(channel0["type"].get<int>());
        std::string const s_origType = typeOf(s_origTypeIdx);
        if (s_origType != type) {
            changed = true;
            for (int x = 0; x < 10; x++) {
                std::string idx = std::to_string(x);
                if (typeOf(idx) == type) {
                    //found the new element, flip over to using that protocol
                    channel0["type"] = x;
                    s_origTypeIdx = idx;
                    break;
                }
            }
        }
        if (type == "E1.31" || type == "Artnet" ) {
            std::string const univString = std::to_string(startUniverse);
            std::string const sizeString = std::to_string(chanPerUniverse);

            //{"type":"E1.31","universe":1,"universe_limit":512,"channel_start":1}
            if (typeOf(s_origTypeIdx) != type) {
                ui->ShowMessage("ESPixelStick at " + _ip + " does not support " + type + " input.", "Error");
                return false;
            }
            if (asString(channel0[s_origTypeIdx]["universe"]) != univString) {
                channel0[s_origTypeIdx]["universe"] = startUniverse;
                changed = true;
            }
            if (asString(channel0[s_origTypeIdx]["universe_limit"]) != sizeString) {
                channel0[s_origTypeIdx]["universe_limit"] = chanPerUniverse;
                changed = true;
            }
            //inputConfig["channels"]["0"][s_origTypeIdx]["channel_start"] = channel_start;
        } else if (type == "DDP") {
            //nothing to do for DDP
            if (outputs.front()->GetType() == OUTPUT_DDP)
            {
                DDPOutput* ddp = dynamic_cast<DDPOutput*>(outputs.front());
                if (ddp) {
                    if (ddp->IsKeepChannelNumbers()) {
                        ui->ShowMessage("The DDP 'Keep Channel Numbers' option is not supported with ESPixelStick. Please disable.", "Error");
                        return false;
                    }
                }
            }
        }

        if (changed) {
            if (SetInputConfig(inputConfig)) {
                spdlog::debug("ESPixelStick Inputs Upload: Success!!!");
            } else {
                spdlog::error("ESPixelStick Inputs Upload: Failure!!!");
                ui->ShowMessage("ESPixelStick: could not upload the input configuration to " + _ip + ".", "Error");
                return false;
            }
        }
    }
    return true;
}

bool ESPixelStick::UploadForImmediateOutput(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui) {
    const bool inputsUploaded = SetInputUniverses(controller, ui);
    return SetOutputs(allmodels, outputManager, controller, ui) && inputsUploaded;
}

bool ESPixelStick::SetOutputs(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui) {
    if (!_version.empty() && _version[0] == '4') {
        return SetOutputsV4(allmodels, outputManager, controller, ui);
    }
    return SetOutputsV3(allmodels, outputManager, controller, ui);
}

bool EspsV4Protocol::GetSetting(std::string const& Name, std::string& value) {
    // 
    // spdlog::debug("EspsV4Protocol:GetSetting: Start");
    bool Response { true };

    if (Settings.contains(Name))
    {
        value = Settings[Name];
    }
    else
    {
        DisplayError(std::string("EspsV4Protocol::PutSetting: Could not get '") + Name + "' No such setting in target data set.");
        Response = false;
    }

    // spdlog::debug("EspsV4Protocol:GetSetting: Done");
    return Response;
} // GetSetting

bool EspsV4Protocol::PutSetting(std::string const& Name, std::string value, std::string const& DefaultValue) {
    // 
    // spdlog::debug("EspsV4Protocol:PutSetting: Start");
    bool Response{ false };

    do // once
    {
        if (!Settings.contains(Name))
        {
            DisplayError(std::string("EspsV4Protocol::PutSetting: Could not update '") + Name + "' No such setting in target data set.");
            break;
        }

        if (value.empty())
        {
            // no value to set
            if (!IsFullxLightsControl)
            {
                // we do not have full control. Leave the existing value in place
                break;
            }

            // use the default value when we are in full control mode
            value = DefaultValue;
        }

        // value is accepted
        Response = true;

        if (value == Settings[Name])
        {
            // no need to resave an existing value
            break;
        }

        // spdlog::debug("EspsV4Protocol:PutSetting: Name: '" + Name + "' value: '" + value + "' json: '" + Settings[Name] + "'");
        Settings[Name] = value;
        NumItemsChanged++;

    } while (false);

    // spdlog::debug("EspsV4Protocol:GetSetting: Done");
    return Response;
} // PutSetting

bool EspsV4Protocol::PutSetting(std::string const& Name, int value, int DefaultValue) {
    // 
    // spdlog::debug("EspsV4Protocol:PutSetting: Start");
    bool Response{ false };

    do // once
    {
        if (!Settings.contains(Name))
        {
            DisplayError(std::string("EspsV4Protocol::PutSetting: Could not update '") + Name + "' No such setting in target data set.");
            break;
        }

        if (-1 == value)
        {
            // no value to set
            if (!IsFullxLightsControl)
            {
                // we do not have full control. Leave the existing value in place
                break;
            }

            // use the default value when we are in full control mode
            value = DefaultValue;
        }

        // value is accepted
        Response = true;

        auto const sValue = std::to_string(value);
        if (sValue == Settings[Name])
        {
            // no need to resave an existing value
            break;
        }

        // spdlog::debug("EspsV4Protocol:PutSetting: Name: '" + Name + "' value: '" + sValue + "' json: '" + Settings[Name] + "'");
        Settings[Name] = sValue;
        NumItemsChanged++;

    } while (false);

    // spdlog::debug("EspsV4Protocol:GetSetting: Done");
    return Response;
} // PutSetting

bool EspsV4Protocol::PutSetting(std::string const& Name, float value, float DefaultValue) {
    // 
    // spdlog::debug("EspsV4Protocol:PutSetting: Start");
    bool Response = false;

    do // once
    {
        if (!Settings.contains(Name))
        {
            DisplayError(std::string("EspsV4Protocol::PutSetting: Could not update '") + Name + "' No such setting in target data set.");
            break;
        }

        if (-1.0f == value)
        {
            // no value to set
            if (!IsFullxLightsControl)
            {
                // we do not have full control. Leave the existing value in place
                break;
            }

            // use the default value when we are in full control mode
            value = DefaultValue;
        }

        // value is accepted
        Response = true;

        auto const sValue = std::to_string(value);
        if (sValue == Settings[Name])
        {
            // no need to resave an existing value
            break;
        }

        // spdlog::debug("EspsV4Protocol:PutSetting: Name: '" + Name + "' value: '" + sValue + "' json: '" + Settings[Name] + "'");
        Settings[Name] = sValue;
        NumItemsChanged++;

    } while (false);

    // spdlog::debug("EspsV4Protocol:GetSetting: Done");
    return Response;
} // PutSetting

void EspsV4Protocol::ParseV4Settings(std::string const& Id, const nlohmann::json& JsonConfig) {
    
    // spdlog::debug("EspsV4Protocol:ParseV4Config: Start");
    _Id = Id;

    // process the element in the protocol
    for (auto const& [ElementId, Elementval] : JsonConfig.items()) {

        std::string FinalValue;

        if (Elementval.is_string())
        {
            FinalValue = Elementval.get<std::string>();

        } else if (Elementval.is_number_float())
        {
            FinalValue = std::to_string(Elementval.get<float>());
        }
        else if (Elementval.is_number_integer())
        {
            FinalValue = std::to_string(Elementval.get<int64_t>());
        }
        else if (Elementval.is_boolean())
        {
            FinalValue = std::to_string(Elementval.get<bool>());
        }
        else
        {
            spdlog::error("EspsV4Protocol:ParseV4Config: Encountered an unsupported field type in the esps protocol configuration for Element: " + ElementId);
            continue;
        }

        spdlog::debug("EspsPort:ParseV4Config: Id: " + ElementId + ", value: " + FinalValue);
        Settings[ElementId] = FinalValue;
    }

    _Name = Settings["type"];
    _Name = Lower(_Name);
    // spdlog::debug("EspsV4Protocol:ParseV4Config: Done");

} // ParseV4Settings

bool EspsPort::ParseV4Settings(const nlohmann::json& JsonConfig)
{
    // spdlog::debug("EspsPort:ParseV4Config: Start");

    bool Response { true };

    do // once
    {
        // process the port members
        for (auto const& [ElementId, Elementval] : JsonConfig.items()) {
            spdlog::debug("EspsPort:ParseV4Config: ProtocolId: " + ElementId);

            // protocol IDs are a one or two character value
            if (3 > ElementId.length()) {
                // this is a protocol ID
                EspsV4Protocol Protocol;
                Protocol.ParseV4Settings(ElementId, Elementval);

                // add protocol to the list of protocols valid for this port
                auto const ProtocolName = Lower(Protocol.Name());

                spdlog::debug("Adding protocol '" + ProtocolName + "' to port " + PortId);
                ProtocolsByName[ProtocolName] = Protocol;
                ProtocolIdToProtocolName[Protocol.Id()] = ProtocolName;
            } else if (ElementId == "type") {
                if (!Elementval.is_number_integer()) {
                    spdlog::error("EspsPort:ParseV4Config: Port type is not an integer");
                    Response = false;
                    break;
                }
                CurrentProtocolId = std::to_string(Elementval.get<int>());
            } else {
                // error getting port information
                spdlog::error("EspsPort:ParseV4Config: Could not parse data for port: " + ElementId);
                Response = false;
                break;
            }
        }

        if (Response)
        {
            // set up quick access to the disabled mode
            DisabledId = ProtocolsByName["disabled"].Id();
            DisabledName = "disabled";

            CurrentProtocolName = ProtocolIdToProtocolName[CurrentProtocolId];
        }
        else
        {
            CurrentProtocolId = DisabledId;
            CurrentProtocolName = DisabledName;
        }

    } while (false);

    // spdlog::debug("EspsPort:ParseV4Config: Done");
    return Response;

} // ParseV4Settings

bool ESPixelStick::ParseV4Config(nlohmann::json& outputConfig) {
    // 
    // spdlog::debug("ParseV4Config: Start");

    bool Response { true };

    EspsConfig.clear();

    do // once
    {
        if (!outputConfig.contains("channels"))
        {
            // config is not valid
            Response = false;
            break;
        }

        // dereference the port configuration
        nlohmann::json& Ports = outputConfig["channels"];

        // process each port
        for (auto const& [Portkey, Portval] : Ports.items())
        {
            EspsPort NewEspsPort;
            // spdlog::debug("ParseV4Config: Portkey: " + Portkey);
            NewEspsPort.PortId = Portkey;

            NewEspsPort.ParseV4Settings(Ports[Portkey]);

            // add to the list of ports
            EspsConfig[NewEspsPort.PortId] = NewEspsPort;
        }

    } while (false);

    // spdlog::debug("ParseV4Config: End");
    return Response;

} // ParseV4Config

bool ESPixelStick::SetOutputsV4(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui)
{
    spdlog::debug("ESPixelStick Outputs Upload: Uploading to {}", _ip);

    std::string check;
    UDController cud(controller, outputManager, allmodels, false);
    ControllerCaps * rules = ControllerCaps::GetControllerConfig(controller);
    bool success = cud.Check(rules, check);
    cud.Dump();
    spdlog::debug(check);

    do // once
    {
        if (!success) {
            // could not set up the data
            break;
        }

        bool changed { false };
        nlohmann::json outputConfig;

        GetOutputConfig(outputConfig);

        if (!ParseV4Config(outputConfig))
        {
            // no valid config present
            std::string const msg = "ESPixelStick Outputs Upload: Could not parse config from ESPixelstick";
            ui->ShowMessage(msg, "Error");
            success = false;
            break;
        }

        bool const fullControl = controller->IsFullxLightsControl();

        // Pixel and serial ports can map onto the same ESPS output channel
        // (e.g. pixel port 1 and serial port 1 are both channel "0"). Track
        // the channels bound by the pixel pass so the serial pass does not
        // disable them again when no serial model is assigned.
        std::set<std::string> boundPorts;

        int const maxPixelPorts = fullControl ? rules->GetMaxPixelPort() : cud.GetMaxPixelPort();

        for (int currentPortId = 0; currentPortId < maxPixelPorts; currentPortId++)
        {
            auto const s_currentPortId = std::to_string(currentPortId);

            if (!cud.HasPixelPort(currentPortId + 1))
            {
                // no model assigned to this port — disable it when in full control
                if (fullControl && EspsConfig.contains(s_currentPortId))
                {
                    EspsPort& CurrentEspsPort = EspsConfig[s_currentPortId];
                    CurrentEspsPort.Disable();
                    changed |= (CurrentEspsPort.WriteConfigToJson(outputConfig) != 0);
                }
                continue;
            }

            if (!EspsConfig.contains(s_currentPortId))
            {
                // not a valid ESPS port
                continue;
            }

            EspsPort& CurrentEspsPort = EspsConfig[s_currentPortId];
            UDControllerPort* port = cud.GetControllerPixelPort(currentPortId + 1);

            auto const targetProtocolName = Lower(port->GetProtocol());
            auto const type = port->GetType();

            if (!CurrentEspsPort.ProtocolsByName.contains(targetProtocolName))
            {
                // not a supported protocol. Use disabled
                CurrentEspsPort.Disable();
                ui->ShowMessage("ESPixelStick Outputs Upload: Protocol '" + targetProtocolName + "' not supported by ESPS V4", "Error");
                continue;
            }

            EspsV4Protocol & Protocol = CurrentEspsPort.ProtocolsByName[targetProtocolName];
            if (!Protocol.IsPixel())
            {
                // not a pixel protocol
                CurrentEspsPort.Disable();
                continue;
            }
            Protocol.SetIsFullxLightsControl(fullControl);

            // bind protocol to the port
            CurrentEspsPort.CurrentProtocolId = Protocol.Id();
            CurrentEspsPort.CurrentProtocolName = Protocol.Name();
            boundPorts.insert(s_currentPortId);

            int const numberOfChannels = port->Channels();

            UDControllerPortModel* model = port->GetModels().front();
            if (model)
            {
                int const channelsPerPixel = model->GetChannelsPerPixel();
                Protocol.PutSetting("pixel_count", INTROUNDUPDIV(numberOfChannels, channelsPerPixel), 0);

                auto colorOrder = Lower(model->GetColourOrder(channelsPerPixel > 3 ? "undefinedw" : "undefined"));
                if (!EspsV4ColorOrders.contains(colorOrder))
                {
                    // unsupported color order
                    CurrentEspsPort.Disable();
                    std::string const msg = "ESPixelStick Outputs Upload: Color Order '" + colorOrder + "' not supported by ESPS V4";
                    ui->ShowMessage(msg, "Error");
                    return false;
                }

                Protocol.PutSetting("color_order", EspsV4ColorOrders[colorOrder], "rgb");
                Protocol.PutSetting("brightness", model->GetBrightness(-1), controller->GetDefaultBrightnessUnderFullControl());
                Protocol.PutSetting("gamma", model->GetGamma(-1.0F), controller->GetDefaultGammaUnderFullControl());
                Protocol.PutSetting("group_size", model->GetGroupCount(-1), 1);
                Protocol.PutSetting("prependnullcount", model->GetStartNullPixels(-1), 0);
                Protocol.PutSetting("appendnullcount", model->GetEndNullPixels(-1), 0);
                Protocol.PutSetting("zig_size", model->GetZigZag(-1), 1);

            } // end have a model

            changed |= (CurrentEspsPort.WriteConfigToJson(outputConfig) != 0);
        } // end for each xLights pixel port on this controller

        int const maxSerialPorts = fullControl ? rules->GetMaxSerialPort() : cud.GetMaxSerialPort();

        for (int currentPortId = 0; currentPortId < maxSerialPorts; currentPortId++)
        {
            auto const s_currentPortId = std::to_string(currentPortId);

            if (!cud.HasSerialPort(currentPortId + 1))
            {
                // no model assigned to this port — disable it when in full control,
                // unless the pixel pass already bound this channel to a pixel protocol
                if (fullControl && EspsConfig.contains(s_currentPortId) && !boundPorts.contains(s_currentPortId))
                {
                    EspsPort& CurrentEspsPort = EspsConfig[s_currentPortId];
                    CurrentEspsPort.Disable();
                    changed |= (CurrentEspsPort.WriteConfigToJson(outputConfig) != 0);
                }
                continue;
            }

            if (!EspsConfig.contains(s_currentPortId))
            {
                // not a valid ESPS port
                continue;
            }

            EspsPort& CurrentEspsPort = EspsConfig[s_currentPortId];

            UDControllerPort* port = cud.GetControllerSerialPort(currentPortId + 1);
            UDControllerPortModel* model = port->GetModels().front();

            if (!model) {
                // no model then ignore the port
                CurrentEspsPort.Disable();
                continue;
            }
            auto targetProtocolName = Lower(port->GetProtocol());
            if (targetProtocolName == "genericserial")
            {
                targetProtocolName = "serial";
            }

            if (!CurrentEspsPort.ProtocolsByName.contains(targetProtocolName))
            {
                // not a supported protocol. Use disabled
                CurrentEspsPort.Disable();
                ui->ShowMessage("ESPixelStick Outputs Upload: Protocol '" + targetProtocolName + "' not supported by ESPS V4", "Error");
                continue;
            }

            EspsV4Protocol & Protocol = CurrentEspsPort.ProtocolsByName[targetProtocolName];
            if (Protocol.IsPixel())
            {
                // not a serial protocol
                CurrentEspsPort.Disable();
                continue;
            }

            // bind protocol to the port
            CurrentEspsPort.CurrentProtocolId = Protocol.Id();
            CurrentEspsPort.CurrentProtocolName = Protocol.Name();

            Protocol.PutSetting("num_chan", port->Channels(), 0);
            Protocol.PutSetting("baudrate", model->GetModel()->GetControllerProtocolSpeed(), 57600);

            changed |= (CurrentEspsPort.WriteConfigToJson(outputConfig) != 0);

        } // end for each serial port on this controller

        if (changed)
        {
            if (SetOutputConfig(outputConfig))
            {
                success = true;
                spdlog::debug("ESPixelStick Outputs Upload: Success!!!");
            }
            else
            {
                success = false;
                spdlog::error("ESPixelStick Outputs Upload: Failure!!!");
            }
        }
        else
        {
            spdlog::debug("ESPixelStick Outputs Upload: No Changes to upload");
            success = true;
        }
    } while (false);

    return success;
}

bool ESPixelStick::SetOutputsV3(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui) {
    
    spdlog::debug("ESPixelStick Outputs Upload: Uploading to {}", _ip);

    std::string check;
    UDController cud(controller, outputManager, allmodels, false);

    ControllerCaps * rules = ControllerCaps::GetControllerConfig(controller);
    bool success = cud.Check(rules, check);

    cud.Dump();

    spdlog::debug(check);

    try {
        if (success && cud.GetMaxPixelPort() > 0) {
            if (!check.empty()) {
                ui->ShowMessage("Upload warnings:\n" + check, "Warning");
            }

            UDControllerPort* port = cud.GetControllerPixelPort(1);

            _wsClient.Send("G1");
            std::string config = GetWSResponse();
            if (config.size() < 2) {
                ui->ShowMessage("Failed to get Data from ESPixelStick", "Error");
                return false;
            }
            config = config.substr(2);

            nlohmann::json origJson = nlohmann::json::parse(config);

            nlohmann::json newJson;
            // copy stuff over to act as defaults
            newJson["device"] = origJson["device"];
            newJson["mqtt"] = origJson["mqtt"];
            newJson["e131"] = origJson["e131"];
            newJson["pixel"] = origJson["pixel"];

            newJson["e131"]["universe"] = port->GetUniverse();
            newJson["e131"]["universe_limit"] = cud.GetFirstOutput()->GetChannels();
            newJson["e131"]["channel_start"] = port->GetUniverseStartChannel();
            newJson["e131"]["channel_count"] = port->Channels();
            newJson["e131"]["multicast"] = ((cud.GetFirstOutput()->GetIP() == "MULTICAST") ? true : false);

            UDControllerPortModel* s = port->GetModels().front();
            if (s) {
                int const brightness = s->GetBrightness(-9999);
                std::string const colourOrder = s->GetColourOrder("unknown");
                float const gamma = s->GetGamma(-9999);
                int const groupCount = s->GetGroupCount(-9999);

                if (gamma > 0) {
                    newJson["pixel"]["gammaVal"] = gamma;
                }
                if (groupCount > 0) {
                    newJson["pixel"]["groupSize"] = groupCount;
                }
                if (colourOrder != "unknown") {
                    if (colourOrder == "GRB") {
                        newJson["pixel"]["colourOrder"] = 1;
                    } else if (colourOrder == "BRG") {
                        newJson["pixel"]["colourOrder"] = 2;
                    } else if (colourOrder == "RBG") {
                        newJson["pixel"]["colourOrder"] = 3;
                    } else if (colourOrder == "GBR") {
                        newJson["pixel"]["colourOrder"] = 4;
                    } else if (colourOrder == "BGR") {
                        newJson["pixel"]["colourOrder"] = 5;
                    } else {
                        newJson["pixel"]["colourOrder"] = 0;
                    }
                }
                if (brightness > 0) {
                    float bval = (float)brightness;
                    bval /= 100.0F;
                    newJson["pixel"]["briteVal"] = bval;
                }
            }

            std::string message = newJson.dump(3, ' ', false, nlohmann::json::error_handler_t::replace);
            message = "S2" + message;

            success = _wsClient.Send(message);
            if (success) {
                spdlog::debug("ESPixelStick Outputs Upload: Success!!!");
                GetWSResponse();
            } else {
                spdlog::error("ESPixelStick Outputs Upload: Failure!!!");
                ui->ShowMessage("ESPixelStick: could not upload the output configuration to " + _ip + ".", "Error");
            }
        } else {
            success = false;
            ui->ShowMessage("Not uploaded due to errors.\n" + check, "Error");
        }
    } catch (const nlohmann::json::exception& ex) {
        success = false;
        spdlog::error(std::string("SetOutputsV3: ERROR: Could not parse json: ") + ex.what());
        ui->ShowMessage("ESPixelStick: could not read the configuration from " + _ip + ".", "Error");
    }

    return success;
}
#pragma endregion

namespace {

class ESPixelStickReader : public ControllerReader {
public:
    using ControllerReader::ControllerReader;

    // V4 firmware. Older ones have no such files.
    bool ReadConfig(const ControllerRequests& requests, ControllerReadback& res) const override {
        nlohmann::json input;
        nlohmann::json output;
        if (!requests.GetJSON("/conf/input_config.json", input) || !requests.GetJSON("/conf/output_config.json", output)) {
            return false;
        }
        nlohmann::json inputs;
        nlohmann::json outputs;
        if (!PickChannels(Child(input, { "input_config", "channels" }), inputs) ||
            !PickChannels(Child(output, { "output_config", "channels" }), outputs) || !inputs.contains("0")) {
            return false;
        }
        // The second input channel isn't xLights'
        nlohmann::json first = inputs["0"];
        first["settings"] = Pick(Child(first, { "settings" }), { "type", "universe", "universe_limit" });
        if (!Target().ownsBrightness) {
            RemoveKeys(outputs, { "brightness", "gamma" });
        }
        res.reported.input = HashConfigText(Dump(NormaliseNumbers(first)));
        res.reported.output = HashConfigText(Dump(NormaliseNumbers(outputs)));
        return true;
    }

private:
    // The settings of each channel's chosen protocol. The others are kept in the file too.
    static bool PickChannels(const nlohmann::json& channels, nlohmann::json& res) {
        if (!channels.is_object() || channels.empty()) {
            return false;
        }
        for (const auto& [id, channel] : channels.items()) {
            if (!channel.is_object() || !channel.contains("type") || !channel["type"].is_number_integer()) {
                return false;
            }
            const std::string type = std::to_string(channel["type"].get<int>());
            res[id]["type"] = type;
            if (channel.contains(type)) {
                res[id]["settings"] = channel[type];
            }
        }
        return true;
    }
};

} // namespace

std::unique_ptr<ControllerReader> ESPixelStick::CreateReader(const ControllerReaderTarget& target) {
    return std::make_unique<ESPixelStickReader>(target);
}
