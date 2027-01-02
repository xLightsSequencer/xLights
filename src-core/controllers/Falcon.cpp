/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "Falcon.h"
#include "../render/UICallbacks.h"
#include <climits>
#include <regex>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include "../outputs/Output.h"
#include "../outputs/OutputManager.h"

#ifndef DISCOVERONLY
#include "ControllerUploadData.h"
#include "../models/Model.h"
#include "../models/ModelManager.h"
#include "../utils/CurlManager.h"
#endif

#include "ControllerCaps.h"
#include "ControllerConfigHash.h"
#include "ControllerReader.h"
#include "UtilFunctions.h"
#include "../utils/string_utils.h"
#include "../outputs/ControllerEthernet.h"
#include "../outputs/DDPOutput.h"

#include <chrono>
#include <log.h>
#include <thread>
#include <algorithm>
#include <spdlog/fmt/fmt.h>

#pragma region V4

static int V4StatusA(const nlohmann::json& status) {
    auto it = status.find("A");
    return (it != status.end() && it->is_number_integer()) ? it->get<int>() : -1;
}

std::string Falcon::SendToFalconV4(std::string msg) {
    return PutURL("/api", msg, "", "", "application/json");
}

std::vector<std::string> Falcon::V4_GetMediaFiles() {
    // {"T":"Q","M":"WV","B":0,"E":0,"I":0,"P":{}}
    // {"R":200,"T":"Q","F":1,"B":0,"M":"IN","RB":0,"P":{"F":["xxx.wav"]},"W":" ","L":""}

    std::vector<std::string> res;

    bool done = false;
    int batch = 0;
    nlohmann::json p;
    while (!done) {
        bool finalCall;
        int outBatch;
        bool reboot;
        nlohmann::json outParams;
        if (CallFalconV4API("Q", "WV", batch, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
            auto fit = outParams.find("F");
            if (fit != outParams.end() && fit->is_array()) {
                for (const auto& item : *fit) {
                    if (item.is_string()) {
                        res.push_back(item.get<std::string>());
                    } else if (item.is_object()) {
                        auto nit = item.find("f");
                        if (nit != item.end() && nit->is_string()) {
                            res.push_back(nit->get<std::string>());
                        }
                    }
                }
            }

            batch++;
            if (finalCall)
                done = true;
        } else {
            done = true;
            res.clear();
        }
    }

    return res;
}

bool Falcon::V4_IsFileUploading() {
    int batch = 0;
    bool finalCall;
    int outBatch;
    bool reboot;
    nlohmann::json p;
    nlohmann::json outParams;

    bool uploading = true;
    if (CallFalconV4API("Q", "WD", batch, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
        auto dit = outParams.find("D");
        if (dit == outParams.end() || !dit->is_number_integer() || dit->get<int>() == 1) {
            uploading = false;
        }
    } else {
        uploading = false;
    }

    return uploading;
}

int Falcon::V4_GetConversionProgress() {
    int batch = 0;
    bool finalCall;
    int outBatch;
    bool reboot;
    nlohmann::json p;
    nlohmann::json outParams;
    if (CallFalconV4API("Q", "WD", batch, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
        auto dit = outParams.find("D");
        if (dit == outParams.end() || !dit->is_number_integer() || dit->get<int>() == 1) {
            return 100;
        }

        auto mit = outParams.find("MP3");
        if (mit == outParams.end() || !mit->is_number_integer()) {
            return 100;
        }
        int const mp3 = mit->get<int>();

        if (mp3 == 100) {
            return 99;
        }

        return mp3;
    } 
    return 100;
}

int Falcon::CallFalconV4API(const std::string& type, const std::string& method, int inbatch, int expected, int index, const nlohmann::json& params, bool& finalCall, int& outbatch, bool& reboot, nlohmann::json& result) {
    

    // {"T":"S","M":"IN","B":0,"E":1,"I":0,"P":{"A":[{"u":1,"c":512,"uc":16,"p":"e"}]}}
    // {"R":200,"T":"S","M":"IN","F":1,"B":0,"RB":0,"P":{},"W":"","L":""}

    std::string p;
    if (!params.is_null()) {
        try {
            p = params.dump(-1, (char)32, false, nlohmann::json::error_handler_t::replace);
        } catch (nlohmann::json::exception& e) {
            spdlog::warn("Falcon::CallFalconV4API - JSON parse error {}",e.what());
            p = "{}";
            
        } catch (std::exception& e) {
            spdlog::warn("Falcon::CallFalconV4API - JSON parse error {}",e.what());
            p = "{}";
        }
    } else {
        p = "{}";
    }

    std::string const send = fmt::format("{{\"T\":\"{}\",\"M\":\"{}\",\"B\":{},\"E\":{},\"I\":{},\"P\":{}}}", type, method, inbatch, expected, index, p);

    std::string res = SendToFalconV4(send);

    spdlog::debug(res);

    if (res.empty()) {
         return 506;
    }
    try {
        bool const validated = nlohmann::json::accept(res);
        if (!validated) {
            spdlog::warn("Falcon::CallFalconV4API - Invalid JSON response: {}", res.c_str());
            res.erase(std::remove_if(res.begin(), res.end(), [](char c) { return static_cast<unsigned char>(c) > 127; }), res.end());
        }
        nlohmann::json resJson = nlohmann::json::parse(res);
        int const resInt = resJson["R"].get<int>();
        finalCall = resJson["F"].get<int>() == 1;
        outbatch = resJson["B"].get<int>();
        reboot = resJson["RB"].get<int>() == 1;
        result = resJson["P"];
        return resInt;
    }
    catch(nlohmann::json::parse_error & e) {
        spdlog::warn("Falcon::CallFalconV4API - JSON parse error {}: {}", e.what() , res.c_str() );
    }
    catch (std::exception& e) {
       spdlog::warn("Falcon::CallFalconV4API - JSON parse error {}: {}", e.what(), res.c_str());
    }
    return 506;
}

bool Falcon::V4_GetInputs(std::vector<FALCON_V4_INPUTS>& res) {
    // {"T":"Q","M":"IN","B":0,"E":0,"I":0,"P":{}}
    // {"R":200,"T":"Q","F":1,"B":0,"M":"IN","RB":0,"P":{"A":[{"p":"e","u":1,"c":512,"uc":16}]},"W":" ","L":""}
    res.clear();
    bool success = true;
    bool done = false;
    int batch = 0;
    nlohmann::json p;
    while (!done) {
        bool finalCall;
        int outBatch;
        bool reboot;
        nlohmann::json outParams;
        if (CallFalconV4API("Q", "IN", batch, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
            bool valid = true;
            for (auto const& inpj : outParams["A"]) {
                if (!inpj.is_object() || !inpj.contains("u") || !inpj.contains("c") || !inpj.contains("uc") || !inpj.contains("p")) {
                    valid = false;
                    break;
                }
                res.emplace_back(inpj);
            }
            if (!valid) {
                done = true;
                res.clear();
                success = false;
                continue;
            }

            batch++;
            if (finalCall){
                done = true;
            }
        } else {
            done = true;
            res.clear();
            success = false;
        }
    }

    return success;
}

#define FALCON_V4_SEND_INPUT_BATCH_SIZE 10
bool Falcon::V4_SendInputs(std::vector<FALCON_V4_INPUTS>& res, bool& reboot) {
    // {"T":"S","M":"IN","B":0,"E":1,"I":0,"P":{"A":[{"u":1,"c":512,"uc":16,"p":"e"}]}}
    // {"R":200,"T":"S","M":"IN","F":1,"B":0,"RB":0,"P":{},"W":"","L":""}

    size_t batches = res.size() / FALCON_V4_SEND_INPUT_BATCH_SIZE + 1;
    if (res.size() % FALCON_V4_SEND_INPUT_BATCH_SIZE == 0 && res.size() != 0)
        --batches;

    size_t left = res.size();

    bool success = true;
    int batch = 0;
    while (success && left > 0) {

        nlohmann::json p;

        for (size_t i = (size_t)batch * FALCON_V4_SEND_INPUT_BATCH_SIZE; i < (size_t)(batch + 1) * FALCON_V4_SEND_INPUT_BATCH_SIZE && i < res.size(); ++i) {
            p["A"].push_back(res[i].asJson());
            --left;
        }

        bool finalCall;
        int outBatch;
        nlohmann::json outParams;
        if (CallFalconV4API("S", "IN", batch, res.size(), batch * FALCON_V4_SEND_INPUT_BATCH_SIZE, p, finalCall, outBatch, reboot, outParams) == 200) {
            ++batch;
        } else {
            success = false;
        }
    }

    return success;
}

// start channel is one based
bool Falcon::V4_SendBoardMode(int boardMode, int controllerMode, unsigned long startChannel, bool& reboot) {
    // {"T":"S","M":"BM","B":0,"E":0,"I":0,"P":{"B":0,"O":2,"ps":0}}
    // {"R":200,"T":"S","M":"BM","F":1,"B":0,"RB":1,"P":{},"W":" ","L":""}

    bool success{ true };
    nlohmann::json p;
    p["B"] = boardMode;
    p["O"] = controllerMode;
    p["ps"] = startChannel - 1;

    bool finalCall;
    int outBatch;
    nlohmann::json outParams;
    if (CallFalconV4API("S", "BM", 0, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
    } else {
        success = false;
    }

    return success;
}

bool Falcon::V4_GetStatus(nlohmann::json& res) {
    // {"T":"Q","M":"ST","B":0,"E":0,"I":0,"P":{}}
    // {"R":200,"T":"Q","RB":0,"F":0,"B":0,"M":"ST","P":{"SD":"D","I":"192.168.0.124","K":"255.255.255.0","G":"192.168.0.1","D":"198.153.192.50","U":284,"N":"Falcon_F16V4","O":0,"BR":16,"V":"F16V4 v1.00","WI":"10.124.0.1","WK":"255.255.255.0","WG":"0.0.0.0","WD":"0.0.0.0","WSD":"D","WS":"","WP":"","CP":""},"W":" ","L":""}
    // {"T":"Q","M":"ST","B":1,"E":0,"I":0,"P":{}}
    // {"R":200,"T":"Q","RB":0,"F":1,"B":1,"M":"ST","P":{"sm":0,"su":0,"ssc":0,"sr":250000,"T1":341,"T2":327,"V1":115,"V2":111,"PT":380,"FN":2550,"UC":16,"C":"02-fe-00-18-00-3b","P":16,"S":0,"A":0,"B":0,"UG":{"s":"00000001","v":"1.1","d":"v11.zip"},"FW":2,"TG":"255.255.255.255","DP":10000,"DM":3,"DL":4,"SY":"N","PR":"N","Z":65535,"BT":6,"ps":0,"NT":"time.nist.gov","TZ":0,"DST":"N","IN":"Y","FS":32,"BS":50,"DT":"2021-04-17","TM":"04:12:48","CC":16777215},"W":" ","L":""}

    bool success{ true };
    //for (const auto& n : res.GetMemberNames()) {
    //    res.Remove(n);
    //}
    res.clear();

    bool done = false;
    int batch = 0;
    nlohmann::json p;
    while (!done) {
        bool finalCall;
        int outBatch;
        bool reboot;
        nlohmann::json outParams;
        if (CallFalconV4API("Q", "ST", batch, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
            for (const auto& [key, val] : outParams.items()) {
                res[key] = (outParams[key]);
            }

            ++batch;
            if (finalCall){
                done = true;
            }
        } else {
            done = true;
            // for (const auto& n : res.GetMemberNames()) {
            //     res.Remove(n);
            // }
            res.clear();
            success = false;
        }
    }

    return success;
}

bool Falcon::V4_SetSerialConfig(int protocol, int universe, int startChannel, int rate) {
    // {"T":"S","M":"SE","B":0,"E":0,"I":0,"P":{"sm":0,"su":0,"ssc":0,"sr":250000}}
    // {"R":200,"T":"S","M":"SE","F":1,"B":0,"RB":0,"P":{},"W":" ","L":""}

    bool success = true;

    nlohmann::json p;
    p["sm"] = protocol;
    p["su"] = universe;
    p["ssc"] = startChannel;
    p["sr"] = rate;

    bool finalCall;
    int outBatch;
    bool reboot;
    nlohmann::json outParams;
    if (CallFalconV4API("S", "SE", 0, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
    } else {
        success = false;
    }

    return success;
}

void Falcon::V4_GetStartChannel(int modelUniverse, int modelUniverseStartChannel, unsigned long modelStartChannel, int& universe, unsigned long& startChannel, bool oneBased, uint32_t controllerFirstChannel) {
    if (V4StatusA(_v4status) == 0) {
        universe = 0;
        startChannel = modelStartChannel - 1;
        if (oneBased) {
            startChannel -= (controllerFirstChannel - 1);
        }
    } else {
        universe = modelUniverse;
        startChannel = modelUniverseStartChannel - 1;
    }
}

bool Falcon::V4_IsValidStartChannel(Controller* controller, int universe, long startChannel) {
    if (V4StatusA(_v4status) == 0) {
        if (universe != 0) {
            return false;
        }
        if (startChannel < 0 || startChannel >= controller->GetChannels()){
            return false;
    }
    } else {
        int const firstUniverse = controller->GetFirstOutput()->GetUniverse();
        int const lastUniverse = firstUniverse + controller->GetOutputCount() - 1;
        if (universe < firstUniverse || universe > lastUniverse) {
            return false;
        }
        if (startChannel < 0 || startChannel >= controller->GetFirstOutput()->GetChannels()){
            return false;
        }
    }
    return true;
}

bool Falcon::V4_GetStrings(std::vector<FALCON_V4_STRING>& res) {
    // {"T":"Q","M":"SP","B":4,"E":0,"I":0,"P":{}}
    // {"R":200,"T":"Q","F":0,"B":3,"M":"SP","RB":0,"P":{"A":[{"p":9,"s":0,"r":0,"v":0,"u":10,"sc":0,"n":100,"z":0,"ns":0,"ne":0,"g":10,"o":0,"b":40,"gp":1,"nm":"Port 10","bl":0,"l":13},{"p":10,"t":"P","s":0,"r":0,"v":0,"u":11,"sc":0,"n":100,"z":0,"ns":0,"ne":0,"g":10,"o":0,"b":40,"gp":1,"nm":"Port 11","bl":0,"l":13},{"p":11,"t":"P","s":0,"r":0,"v":0,"u":12,"sc":0,"n":100,"z":0,"ns":0,"ne":0,"g":10,"o":0,"b":40,"gp":1,"nm":"Port 12","bl":0,"l":13}]},"W":" ","L":""}
    res.clear();
    bool success = true;
    bool done = false;
    int batch = 0;
    nlohmann::json p;
    while (!done) {
        bool finalCall;
        int outBatch;
        bool reboot;
        nlohmann::json outParams;
        if (CallFalconV4API("Q", "SP", batch, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
            bool valid = true;
            for (auto const& inpj : outParams["A"]) {
                if (!inpj.is_object()) {
                    valid = false;
                    break;
                }
                try {
                    res.emplace_back(inpj);
                } catch (const nlohmann::json::exception& ex) {
                    spdlog::error("Falcon V4 string entry invalid: {}", ex.what());
                    valid = false;
                    break;
                }
            }
            if (!valid) {
                done = true;
                res.clear();
                success = false;
                continue;
            }
            ++batch;
            if (finalCall) {
                done = true;
            }
        } else {
            done = true;
            res.clear();
            success = false;
        }
    }

    return success;
}

void Falcon::V4_DumpStrings(const std::vector<FALCON_V4_STRING>& str) {
    int lastPort = -1;
    int lastRemote = -1;

    for (const auto& it : str) {
        if (it.port != lastPort) {
            spdlog::debug("  Port {} {}", it.port + 1, (it.port % 16 == 0 ? V4_DecodePixelProtocol(it.protocol).c_str() : ""));
            lastRemote = 0;
            lastPort = it.port;
        }
        if (it.smartRemote != lastRemote) {
            spdlog::debug("    Remote {}", char(it.smartRemote + 64));
        }
        spdlog::debug("      String {} '{}' Universe {} StartChannel {} Pixels {}", it.string + 1, it.name, it.universe, it.startChannel + 1, it.pixels);
    }
}

#define FALCON_V4_SEND_STRING_BATCH_SIZE 1
bool Falcon::V4_SendOutputs(std::vector<FALCON_V4_STRING>& res, int addressingMode, unsigned long startChannel, bool& reboot) {
    // {"T":"S","M":"SP","B":14,"E":16,"I":14,"P":{"AD":1,"B":0,"ps":0,"A":[{"t":"P","l":13,"p":14,"r":0,"s":0,"v":0,"u":15,"sc":0,"n":100,"z":0,"ns":0,"ne":0,"g":10,"o":0,"b":40,"gp":1,"nm":"Port 15","bl":0}]}}
    // {"R":200,"T":"S","M":"SP","F":0,"B":0,"RB":0,"P":{},"W":" ","L":""}

    // strings must be in port order. Within port they must be in smart remote order. Within smart remote they must be in string order.
    

    size_t batches = res.size() / FALCON_V4_SEND_STRING_BATCH_SIZE + 1;
    if (res.size() % FALCON_V4_SEND_STRING_BATCH_SIZE == 0 && res.size() != 0) {
        --batches;
    }

    size_t left = res.size();

    bool success = true;
    int batch = 0;
    while (success && left > 0) {
        // a board mode of 255 means dont change anything
        //std::string params = wxString::Format("{\"AD\":%d,\"B\":%d,\"ps\":-10,\"A\":[", addressingMode, 255, startChannel).ToStdString();
        nlohmann::json p;
        p["AD"] = addressingMode;
        p["B"] = 255;
        p["ps"] = -10;
        for (size_t i = (size_t)batch * FALCON_V4_SEND_STRING_BATCH_SIZE; i < (size_t)(batch + 1) * FALCON_V4_SEND_STRING_BATCH_SIZE && i < res.size(); i++) {
            try {
                p["A"].push_back(res[i].asJson());
                --left;
            } catch (nlohmann::json::exception& e) {
                spdlog::error("Falcon: Failed to serialize string config for port {}, string '{}': {}", 
                    res[i].port, res[i].name.c_str(), e.what());

                FALCON_V4_STRING sanitized = res[i];
                sanitized.name.erase(std::remove_if(sanitized.name.begin(), sanitized.name.end(),
                    [](unsigned char c) { return c > 127; }
                ), sanitized.name.end());
                p["A"].push_back(sanitized.asJson());
                --left;
            }
        }

        bool finalCall;
        int outBatch;
        nlohmann::json outParams;
        if (CallFalconV4API("S", "SP", batch, res.size(), batch * FALCON_V4_SEND_STRING_BATCH_SIZE, p, finalCall, outBatch, reboot, outParams) == 200) {
            ++batch;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        } else {
            success = false;
        }
    }

    return success;
}

#define V4_CONTROLLERMODE_E131_ARTNET 0
#define V4_CONTROLLERMODE_ZCPP 1
#define V4_CONTROLLERMODE_DDP 2
#define V4_CONTROLLERMODE_FPPREMOTE 3
#define V4_CONTROLLERMODE_FPPMASTER 4
#define V4_CONTROLLERMODE_FPPPLAYER 5

#define V4_PIXEL_PROTOCOL_APA102 0
#define V4_PIXEL_PROTOCOL_APA109 1
#define V4_PIXEL_PROTOCOL_DMX512P 2
#define V4_PIXEL_PROTOCOL_LPD6803 3
#define V4_PIXEL_PROTOCOL_LPD8806 4
#define V4_PIXEL_PROTOCOL_SM16716 5
#define V4_PIXEL_PROTOCOL_TLS3001 6
#define V4_PIXEL_PROTOCOL_TM1814 7
#define V4_PIXEL_PROTOCOL_TM1829 8
#define V4_PIXEL_PROTOCOL_UCS8903 9
#define V4_PIXEL_PROTOCOL_UCS8903_16 10
#define V4_PIXEL_PROTOCOL_UCS8904 11
#define V4_PIXEL_PROTOCOL_UCS8904_16 12
#define V4_PIXEL_PROTOCOL_WS2801 13
#define V4_PIXEL_PROTOCOL_WS2811 14
#define V4_PIXEL_PROTOCOL_WS2811_SLOW 15
#define V4_PIXEL_PROTOCOL_SJ1221 16
#define V4_PIXEL_PROTOCOL_DMX512P_4 17
#define V4_PIXEL_PROTOCOL_SM16825 18
#define V4_PIXEL_PROTOCOL_SM16825_16 19

std::string Falcon::V4_DecodeMode(int mode) const {
    switch (mode) {
    case V4_CONTROLLERMODE_E131_ARTNET:
        return "E1.31/ArtNET";
    case V4_CONTROLLERMODE_ZCPP:
        return "ZCPP";
    case V4_CONTROLLERMODE_DDP:
        return "DDP";
    case V4_CONTROLLERMODE_FPPREMOTE:
        return "Remote";
    case V4_CONTROLLERMODE_FPPMASTER:
        return "Master";
    case V4_CONTROLLERMODE_FPPPLAYER:
        return "Player";
    default:
        break;
    }
    return "Unknown";
}

std::string Falcon::V4_DecodePixelProtocol(int protocol) {
    switch (protocol) {
    case V4_PIXEL_PROTOCOL_APA102:
        return "apa102";
    case V4_PIXEL_PROTOCOL_APA109:
        return "apa109";
    case V4_PIXEL_PROTOCOL_DMX512P:
        return "dmx512p";
    case V4_PIXEL_PROTOCOL_DMX512P_4:
        return "dmx512p-4";
    case V4_PIXEL_PROTOCOL_LPD6803:
        return "lpd6803";
    case V4_PIXEL_PROTOCOL_LPD8806:
        return "lpd8806";
    case V4_PIXEL_PROTOCOL_SM16716:
        return "sm16716";
    case V4_PIXEL_PROTOCOL_TLS3001:
        return "tls3001";
    case V4_PIXEL_PROTOCOL_TM1814:
        return "tm1814";
    case V4_PIXEL_PROTOCOL_TM1829:
        return "tm1829";
    case V4_PIXEL_PROTOCOL_UCS8903:
        return "ucs8903";
    case V4_PIXEL_PROTOCOL_UCS8903_16:
        return "ucs8903 16 bit";
    case V4_PIXEL_PROTOCOL_UCS8904:
        return "ucs8904";
    case V4_PIXEL_PROTOCOL_UCS8904_16:
        return "ucs8904 16 bit";
    case V4_PIXEL_PROTOCOL_WS2801:
        return "ws2801";
    case V4_PIXEL_PROTOCOL_WS2811:
        return "ws2811";
    case V4_PIXEL_PROTOCOL_WS2811_SLOW:
        return "ws2811 slow";
    case V4_PIXEL_PROTOCOL_SJ1221:
        return "sj1221";
    case V4_PIXEL_PROTOCOL_SM16825:
        return "sm16825";
    case V4_PIXEL_PROTOCOL_SM16825_16:
        return "sm16825 16 bit";
    }
    return "";
}

int Falcon::V4_EncodePixelProtocol(const std::string& protocol) {
    if (protocol == "apa102")
        return V4_PIXEL_PROTOCOL_APA102;
    if (protocol == "apa109")
        return V4_PIXEL_PROTOCOL_APA109;
    if (protocol == "dmx512p")
        return V4_PIXEL_PROTOCOL_DMX512P;
    if (protocol == "dmx512p-4")
        return V4_PIXEL_PROTOCOL_DMX512P_4;
    if (protocol == "lpd6803")
        return V4_PIXEL_PROTOCOL_LPD6803;
    if (protocol == "lpd8806")
        return V4_PIXEL_PROTOCOL_LPD8806;
    if (protocol == "sm16716")
        return V4_PIXEL_PROTOCOL_SM16716;
    if (protocol == "tls3001")
        return V4_PIXEL_PROTOCOL_TLS3001;
    if (protocol == "tm1814")
        return V4_PIXEL_PROTOCOL_TM1814;
    if (protocol == "tm1829")
        return V4_PIXEL_PROTOCOL_TM1829;
    if (protocol == "ucs8903")
        return V4_PIXEL_PROTOCOL_UCS8903;
    if (protocol == "ucs8903 16 bit")
        return V4_PIXEL_PROTOCOL_UCS8903_16;
    if (protocol == "ucs8904")
        return V4_PIXEL_PROTOCOL_UCS8904;
    if (protocol == "ucs8904 16 bit")
        return V4_PIXEL_PROTOCOL_UCS8904_16;
    if (protocol == "ws2801")
        return V4_PIXEL_PROTOCOL_WS2801;
    if (protocol == "ws2811")
        return V4_PIXEL_PROTOCOL_WS2811;
    if (protocol == "ws2811 slow")
        return V4_PIXEL_PROTOCOL_WS2811_SLOW;

    if (protocol == "tm18xx")
        return V4_PIXEL_PROTOCOL_WS2811;
    if (protocol == "lx1203")
        return V4_PIXEL_PROTOCOL_WS2811;
    if (protocol == "sj1221")
        return V4_PIXEL_PROTOCOL_SJ1221;
    if (protocol == "sm16825")
        return V4_PIXEL_PROTOCOL_SM16825;
    if (protocol == "sm16825 16 bit")
        return V4_PIXEL_PROTOCOL_SM16825_16;
    return -1;
}

#define V4_BOARDCONFIG_16 0
#define V4_BOARDCONFIG_16_2SR 1
#define V4_BOARDCONFIG_16_16 2
#define V4_BOARDCONFIG_16_16_2SR 3
#define V4_BOARDCONFIG_16_4SR 4
#define V4_BOARDCONFIG_16_4SR_2SR 5
#define V4_BOARDCONFIG_16_16_16 6
#define V4_BOARDCONFIG_16_16_4SR 7
#define V4_BOARDCONFIG_16_4SR_16 8
#define V4_BOARDCONFIG_16_4SR_4SR 9
#define V4_BOARDCONFIG_4SR_4SR_4SR 10
#define V4_BOARDCONFIG_4SR_4SR 11

std::string Falcon::V4_DecodeBoardConfiguration(int config) const {
    switch (config) {
    case V4_BOARDCONFIG_16:
        return "16 Local Ports";
    case V4_BOARDCONFIG_16_2SR:
        return "16 Local Ports + 2 Smart Receiver Chains on Receiver Ports";
    case V4_BOARDCONFIG_16_16:
        return "16 + 16 Local Ports";
    case V4_BOARDCONFIG_16_16_2SR:
        return "16 + 16 Local Ports + 2 Smart Receiver Chains on Receiver Ports";
    case V4_BOARDCONFIG_16_4SR:
        return "16 Local Ports + 4 Smart Receiver Chains";
    case V4_BOARDCONFIG_16_4SR_2SR:
        return "16 Local Ports + 4 Smart Receiver Chains + 2 Smart Receiver Chains on Receiver Ports";
    case V4_BOARDCONFIG_16_16_16:
        return "16 + 16 + 16 Local Ports (Ports 33-40 mirrored on Receiver Ports)";
    case V4_BOARDCONFIG_16_16_4SR:
        return "16 + 16 Local Ports + 4 Smart Receiver Chains";
    case V4_BOARDCONFIG_16_4SR_16:
        return "16 Local Ports + 4 Smart Receiver Chains + 16 Local Ports (Ports 33-40 mirrored on Receiver Ports)";
    case V4_BOARDCONFIG_16_4SR_4SR:
        return "16 Local Ports + 4 Smart Receiver Chains + 4 Smart Receiver Chains";
    case V4_BOARDCONFIG_4SR_4SR_4SR:
        return "12 Smart Receiver Chains";
    case V4_BOARDCONFIG_4SR_4SR:
        return "8 Smart Receiver Chains";
    default:
        break;
    }
    return "Unknown";
}

bool Falcon::V4_IsPortSmartRemoteEnabled(int boardMode, int port) {
    switch (boardMode) {
    case V4_BOARDCONFIG_16:
        return false;
    case V4_BOARDCONFIG_16_2SR:
    case V4_BOARDCONFIG_16_16:
        return port >= 16 && port < 24;
    case V4_BOARDCONFIG_16_16_2SR:
    case V4_BOARDCONFIG_16_16_16:
        return port >= 32 && port < 40;
    case V4_BOARDCONFIG_16_4SR:
        return port >= 16 && port < 32;
    case V4_BOARDCONFIG_16_4SR_2SR:
    case V4_BOARDCONFIG_16_4SR_16:
        return port >= 16 && port < 40;
    case V4_BOARDCONFIG_16_16_4SR:
        return port >= 32 && port < 48;
    case V4_BOARDCONFIG_16_4SR_4SR:
        return port >= 16 && port < 48;
    case V4_BOARDCONFIG_4SR_4SR_4SR:
    case V4_BOARDCONFIG_4SR_4SR:
        return true;
    }
    return false;
}

int Falcon::V4_GetBoardPorts(int boardMode) {
    switch (boardMode) {
    case V4_BOARDCONFIG_16:
        return 16;
    case V4_BOARDCONFIG_16_2SR:
        return 24;
    case V4_BOARDCONFIG_16_16:
    case V4_BOARDCONFIG_16_4SR:
    case V4_BOARDCONFIG_4SR_4SR:
        return 32;
    case V4_BOARDCONFIG_16_16_2SR:
    case V4_BOARDCONFIG_16_4SR_2SR:
        return 40;
    case V4_BOARDCONFIG_4SR_4SR_4SR:
    case V4_BOARDCONFIG_16_16_16:
    case V4_BOARDCONFIG_16_16_4SR:
    case V4_BOARDCONFIG_16_4SR_16:
    case V4_BOARDCONFIG_16_4SR_4SR:
        return 48;
    }
    return 0;
}

int Falcon::V4_GetMaxPortPixels(int boardMode, int protocol) {
    if (V4_GetBoardPorts(boardMode) > 32) {
        switch (protocol) {
        case V4_PIXEL_PROTOCOL_APA102:
        case V4_PIXEL_PROTOCOL_TM1814:
            return 526;
        case V4_PIXEL_PROTOCOL_APA109:
            return 528;
        case V4_PIXEL_PROTOCOL_LPD8806:
        case V4_PIXEL_PROTOCOL_TM1829:
            return 703;
        case V4_PIXEL_PROTOCOL_SM16716:
            return 647;
        case V4_PIXEL_PROTOCOL_UCS8903:
        case V4_PIXEL_PROTOCOL_UCS8903_16:
        case V4_PIXEL_PROTOCOL_WS2811_SLOW:
            return 352;
        case V4_PIXEL_PROTOCOL_UCS8904:
        case V4_PIXEL_PROTOCOL_UCS8904_16:
            return 264;
        case V4_PIXEL_PROTOCOL_LPD6803:
        case V4_PIXEL_PROTOCOL_WS2801:
        case V4_PIXEL_PROTOCOL_WS2811:
            return 704;
        case V4_PIXEL_PROTOCOL_TLS3001:
            return 192;
        case V4_PIXEL_PROTOCOL_DMX512P:
            return 510;
        case V4_PIXEL_PROTOCOL_DMX512P_4:
            return 382;
        case V4_PIXEL_PROTOCOL_SJ1221:
            return 232;
        case V4_PIXEL_PROTOCOL_SM16825:
        case V4_PIXEL_PROTOCOL_SM16825_16:
            return 210;
        }
    } else {
        switch (protocol) {
        case V4_PIXEL_PROTOCOL_APA102:
        case V4_PIXEL_PROTOCOL_TM1814:
            return 766;
        case V4_PIXEL_PROTOCOL_APA109:
            return 768;
        case V4_PIXEL_PROTOCOL_LPD8806:
        case V4_PIXEL_PROTOCOL_TM1829:
            return 1023;
        case V4_PIXEL_PROTOCOL_SM16716:
            return 943;
        case V4_PIXEL_PROTOCOL_UCS8903:
        case V4_PIXEL_PROTOCOL_UCS8903_16:
        case V4_PIXEL_PROTOCOL_WS2811_SLOW:
            return 512;
        case V4_PIXEL_PROTOCOL_UCS8904:
        case V4_PIXEL_PROTOCOL_UCS8904_16:
            return 384;
        case V4_PIXEL_PROTOCOL_LPD6803:
        case V4_PIXEL_PROTOCOL_WS2801:
        case V4_PIXEL_PROTOCOL_WS2811:
            return 1024;
        case V4_PIXEL_PROTOCOL_TLS3001:
            return 288;
        case V4_PIXEL_PROTOCOL_DMX512P:
            return 743;
        case V4_PIXEL_PROTOCOL_DMX512P_4:
            return 557;
        case V4_PIXEL_PROTOCOL_SJ1221:
            return 339;
        case V4_PIXEL_PROTOCOL_SM16825:
        case V4_PIXEL_PROTOCOL_SM16825_16:
            return 306;
        }
    }

    return 0;
}

int Falcon::V4_EncodeInputProtocol(const std::string& protocol) {
    if (protocol == OUTPUT_ARTNET)
        return 1;
    if (protocol == OUTPUT_E131)
        return 0;

    return 0;
}

int Falcon::V4_GetRebootSecs() {
    if (_v4status.contains("I") && _v4status["I"].is_string() && _ip == _v4status["I"].get<std::string>()) {
        return 8;
    } else {
        return 20;
    }
}

void Falcon::V4_WaitForReboot(const std::string& name, UICallbacks* ui) {
    auto progressTk = ui->BeginProgress(fmt::format("Rebooting controller '{}' ...", name), 100);

    for (int i = 0; i < 100; i++) {
        ui->UpdateProgress(progressTk, i);
        std::this_thread::sleep_for(std::chrono::milliseconds(V4_GetRebootSecs() * 1000 / 100));
    }
    ui->EndProgress(progressTk);
}

bool Falcon::V4_SetInputMode(Controller* controller, UICallbacks* ui) {
    

    if (_v4status["O"].get<int>() == V4_CONTROLLERMODE_FPPMASTER ||
        _v4status["O"].get<int>() == V4_CONTROLLERMODE_FPPPLAYER ||
        _v4status["O"].get<int>() == V4_CONTROLLERMODE_FPPREMOTE) {
        auto sc = controller->GetStartChannel();
        if (_v4status["ps"].get<int>() + 1 != sc) {
            bool reboot = false;
            spdlog::debug("Controller in Player/Master/Remote mode. Setting controller start channel: {}", sc);
            if (Falcon::V4_SendBoardMode(_v4status["B"].get<int>(), _v4status["O"].get<int>(), sc, reboot)) {
                if (reboot) {
                    V4_WaitForReboot(controller->GetName(), ui);
                }
                return true;
            } else {
                spdlog::error("Failed to set board mode.");
                return false;
            }
        }
        return true;
    }

    // Get universes based on IP
    auto protocol = controller->GetProtocol();

    if (protocol == OUTPUT_DDP) {
        assert(controller->GetOutput(0) != nullptr);
        DDPOutput* ddp = dynamic_cast<DDPOutput*>(controller->GetOutput(0));

        size_t ddpStart = ddp->IsKeepChannelNumbers() ? ddp->GetStartChannel() : 1;
        if (_v4status["O"].get<int>() != V4_CONTROLLERMODE_DDP || (size_t)(_v4status["ps"].get<int>() + 1) != ddpStart) {
            spdlog::debug("Setting controller to DDP. Start channel: {}", ddpStart);
            bool reboot = false;
            if (Falcon::V4_SendBoardMode(_v4status["B"].get<int>(), V4_CONTROLLERMODE_DDP, ddpStart, reboot)) {
                if (reboot) {
                    V4_WaitForReboot(controller->GetName(), ui);
                }
                return true;
            }
            return false;
        }
    } else if (protocol == OUTPUT_E131 || protocol == OUTPUT_ARTNET) {
        auto sc = controller->GetStartChannel();
        if (_v4status["O"].get<int>() != V4_CONTROLLERMODE_E131_ARTNET || _v4status["ps"].get<int>() + 1 != sc) {
            spdlog::debug("Setting controller to E131/ArtNET. Start channel: {}", sc);
            bool reboot = false;
            if (Falcon::V4_SendBoardMode(_v4status["B"].get<int>(), V4_CONTROLLERMODE_E131_ARTNET, sc, reboot)) {
                if (reboot) {
                    V4_WaitForReboot(controller->GetName(), ui);
                }
                if (!V4_GetStatus(_v4status)) {
                    spdlog::error("Failed to retrieve status after setting board mode.");
                    return false;
                }
            } else {
                spdlog::error("Failed to set board mode.");
                return false;
            }
        }
    }

    return true;
}

bool Falcon::V4_SetInputUniverses(Controller* controller, UICallbacks* ui) {
    

    if (!V4_SetInputMode(controller, ui)) {
        return false;
    }

    auto protocol = controller->GetProtocol();
    if ((protocol == OUTPUT_E131 || protocol == OUTPUT_ARTNET) &&
        (_v4status["O"].get<int>() != V4_CONTROLLERMODE_FPPMASTER &&
         _v4status["O"].get<int>() != V4_CONTROLLERMODE_FPPPLAYER &&
         _v4status["O"].get<int>() != V4_CONTROLLERMODE_FPPREMOTE)) {
        auto outputs = controller->GetOutputs();

        if (outputs.size() > 192) {
            ui->ShowMessage(fmt::format("Attempt to upload {} universes to falcon v4 controller but only 192 are supported.", outputs.size()), "Error");
            return false;
        }

        if (outputs.size() > 0) {
            std::vector<FALCON_V4_INPUTS> inputs;

            FALCON_V4_INPUTS input;
            input.universe = outputs.front()->GetUniverse();
            input.channels = outputs.front()->GetChannels();
            input.protocol = V4_EncodeInputProtocol(outputs.front()->GetType());
            input.universeCount = outputs.size();
            inputs.push_back(input);

            bool reboot = false; // but this never will cause a reboot
            if (Falcon::V4_SendInputs(inputs, reboot)) {
                return true;
            }
            spdlog::error("Failed to set inputs.");
            return false;
        }
        return true;
    }

    // for zcpp we dont send anything
    return true;
}

// use a sr of -1 to return the first regardless of sr
int Falcon::V4_GetStringFirstIndex(const std::vector<FALCON_V4_STRING>& falconStrings, const int p, const int sr) {
    int index = 0;
    for (const auto& it : falconStrings) {
        if (it.port == p && (sr == -1 || it.smartRemote == sr))
            return index;
        ++index;
    }
    return -1;
}

int Falcon::V4_EncodeColourOrder(const std::string co) const {
    // 4 channel/white colour orders extend the 3 channel codes below: a leading
    // W (WRGB, WRBG, WGRB, WGBR, WBRG, WBGR) is the base 3 channel code + 6; a
    // trailing W (RGBW, RBGW, GRBW, GBRW, BRGW, BGRW) reuses the base 3 channel
    // code as-is - the F16v4 firmware appends W automatically for RGBW pixel
    // types (shown in its UI as e.g. "RGB[W]"). Confirmed against a controller
    // capture - see #7085.
    if (co.size() == 4 && (co[0] == 'W' || co[3] == 'W')) {
        bool whiteFirst = co[0] == 'W';
        int baseCode = V4_EncodeColourOrder(whiteFirst ? co.substr(1) : co.substr(0, 3));
        return whiteFirst ? baseCode + 6 : baseCode;
    }
    if (co == "RGB")
        return 0;
    if (co == "RBG")
        return 1;
    if (co == "GRB")
        return 2;
    if (co == "GBR")
        return 3;
    if (co == "BRG")
        return 4;
    if (co == "BGR")
        return 5;
    spdlog::info("Falcon V4_EncodeColourOrder: unrecognised colour order '{}' - falling back to RGB (0). See #7085.", co);
    return 0;
}

#ifndef DISCOVERYONLY

// force brightness value to a value the falcon supports
int Falcon::V4_ValidBrightness(int b) const {
    if (b > 95)
        return 100;
    if (b > 85)
        return 90;
    if (b > 75)
        return 80;
    if (b > 65)
        return 70;
    if (b > 55)
        return 60;
    if (b > 45)
        return 50;
    if (b > 35)
        return 40;
    if (b > 25)
        return 30;
    if (b > 18)
        return 20;
    if (b > 12)
        return 15;
    if (b > 7)
        return 10;
    return 5;
}

int Falcon::V4_ValidGamma(int g) const {
    if (g < 15)
        return 10;
    if (g < 22)
        return 20;
    if (g < 25)
        return 23;
    if (g < 27)
        return 25;
    if (g < 30)
        return 28;
    return 30;
}

void Falcon::V4_MakeStringsValid(Controller* controller, UDController& cud, std::vector<FALCON_V4_STRING>& str, int addressingMode) {
    for (auto& it : str) {
        if (!V4_IsValidStartChannel(controller, it.universe, it.startChannel)) {
            V4_GetStartChannel(cud.GetFirstOutput()->GetUniverse(), 1, cud.GetFirstOutput()->GetStartChannel(), it.universe, it.startChannel, false, 0);
        }
    }
}

int Falcon::V4_GetBrightness(int port, int sr, int defaultBrightness, const std::vector<FALCON_V4_STRING>& falconStrings) {
    for (const auto& it : falconStrings) {
        if (it.port == port && it.smartRemote == sr)
            return it.brightness;
    }
    return defaultBrightness;
}

int Falcon::V4_GetGamma(int port, int sr, float defaultGamma, const std::vector<FALCON_V4_STRING>& falconStrings) {
    for (const auto& it : falconStrings) {
        if (it.port == port && it.smartRemote == sr)
            return it.gamma;
    }
    return defaultGamma;
}

bool Falcon::V4_PopulateStrings(std::vector<FALCON_V4_STRING>& uploadStrings, const std::vector<FALCON_V4_STRING>& falconStrings, UDController& cud, ControllerCaps* caps, int defaultBrightness, std::string& error, bool oneBased, uint32_t controllerFirstChannel, bool fullcontrol, int defaultGamma) {
    bool success = true;

    // work out the number of smart remotes on each port
    std::vector<int> smartRemotes;
    smartRemotes.resize(caps->GetMaxPixelPort());

    for (int p = 0; p < caps->GetMaxPixelPort(); p++) {
        smartRemotes[p] = -1;
    }

    int banks = (caps->GetMaxPixelPort() + 15) / 16;
    std::vector<int> protocols;
    protocols.resize(banks);

    for (int b = 0; b < banks; b++) {
        protocols[b] = -1;
    }

    // lets start with what we downloaded
    for (const auto& it : falconStrings) {
        if (it.port < caps->GetMaxPixelPort()) {
            if (it.smartRemote > smartRemotes[it.port]) {
                if ((it.smartRemote > 0 && smartRemotes[it.port] <= 0) || (it.smartRemote == 0 && smartRemotes[it.port] > 0)) {
                    error = fmt::format("Port {} has an invalid smart remote configuration.", it.port + 1);
                    return false;
                } else {
                    smartRemotes[it.port] = it.smartRemote;
                }
            }

            int const b = it.port / 16;
            if (protocols[b] == -1 || protocols[b] == it.protocol) {
                protocols[b] = it.protocol;
            } else {
                error = fmt::format("Port {} has an invalid protocol configuration.", it.port + 1);
                return false;
            }
        }
    }

    if (!success) {
        return success;
    }

    // now lets check what we plan to upload
    for (int p = 0; success && p < cud.GetMaxPixelPort(); p++) {
        UDControllerPort* pp = cud.GetControllerPixelPort(p + 1);
        if (pp != nullptr) {
            if (pp->AtLeastOneModelIsUsingSmartRemote()) {
                for (const auto& it : pp->GetVirtualStrings()) {
                    if (it->_smartRemote > smartRemotes[p]) {
                        if ((it->_smartRemote > 0 && smartRemotes[p] == 0) || (it->_smartRemote == 0 && smartRemotes[p] > 0)) {
                            error = fmt::format("Port {} has an invalid smart remote configuration.", p + 1);
                            return false;
                        } else {
                            smartRemotes[p] = it->_smartRemote;
                        }
                    }
                }
            }

            int b = p / 16;
            int protocol = V4_EncodePixelProtocol(pp->GetProtocol());
            if (protocol != -1) {
                {
                    if (protocols[b] == -1 || protocols[b] == protocol) {
                        protocols[b] = protocol;
                    } else {
                        error = fmt::format("Port {} has an invalid protocol configuration.", p + 1);
                        return false;
                    }
                }
            }
        }
    }

    for (int b = 0; b < banks; b++) {
        if (protocols[b] == -1) {
            protocols[b] = V4_PIXEL_PROTOCOL_WS2811;
        }
    }

    if (!success) {
        return success;
    }

    // set the number of smart remotes to the same for each block of 4 ports
    for (int p = 0; p < caps->GetMaxPixelPort(); p += 4) {
        int srmax = 0;
        for (int pp = 0; pp < 4; pp++) {
            if (smartRemotes[p + pp] > srmax) {
                srmax = smartRemotes[p + pp];
            }
        }
        for (int pp = 0; pp < 4; pp++) {
            smartRemotes[p + pp] = srmax;
        }
    }

    for (int p = 0; p < caps->GetMaxPixelPort(); p++) {
        if (cud.HasPixelPort(p + 1) && cud.GetControllerPixelPort(p + 1)->GetModelCount() > 0) {
            // take data from cud
            auto pp = cud.GetControllerPixelPort(p + 1);

            int const bank = p / 16;
            int maxPixels = V4_GetMaxPortPixels(_v4status["B"].get<int>(), protocols[bank]);
            if (pp->Pixels() > maxPixels) {
                error = fmt::format("Port {} has too many pixels on it for the nominated board configuration/pixel type.", p + 1);
                return false;
            }

            pp->CreateVirtualStrings(true);
            for (int sr = smartRemotes[p] == 0 ? 0 : 1; sr < smartRemotes[p] + 1; sr++) {
                int colourOrder = 0;
                int direction = 0;
                int group = 1;
                int s = 0;
                bool done = false;
                for (const auto& it : pp->GetVirtualStrings()) {
                    if (it->_smartRemote == sr) {
                        done = true;
                        FALCON_V4_STRING str;
                        str.port = p;
                        str.string = s++;
                        str.smartRemote = sr;
                        if (sr != 0 && !V4_IsPortSmartRemoteEnabled(_v4status["B"].get<int>(), p)) {
                            error = fmt::format("Port {} does not support smart remotes.", p + 1);
                            return false;
                        }
                        str.name = SafeDescription(it->_description);
                        str.blank = false;
                        str.gamma = V4_ValidGamma(it->_gammaSet ? it->_gamma * 10 : (fullcontrol ? defaultGamma : V4_GetGamma(p, sr, defaultGamma, falconStrings)));
                        str.brightness = V4_ValidBrightness(it->_brightnessSet ? it->_brightness : (fullcontrol ? defaultBrightness : V4_GetBrightness(p, sr, defaultBrightness, falconStrings)));
                        str.zigcount = 0;
                        str.endNulls = it->_endNullPixelsSet ? it->_endNullPixels : 0;
                        str.startNulls = it->_startNullPixelsSet ? it->_startNullPixels : 0;
                        spdlog::debug("Falcon V4_PopulateStrings: Port {} String {} SmartRemote {} colourOrderSet {} colourOrder '{}'", p + 1, str.string, sr, it->_colourOrderSet, it->_colourOrder);
                        str.colourOrder = it->_colourOrderSet ? V4_EncodeColourOrder(it->_colourOrder) : colourOrder;
                        spdlog::debug("Falcon V4_PopulateStrings: Port {} String {} SmartRemote {} encoded colourOrder {}", p + 1, str.string, sr, str.colourOrder);
                        str.direction = it->_reverseSet ? (it->_reverse == "Forward" ? 0 : 1) : direction;
                        str.group = it->_groupCountSet ? it->_groupCount : group;
                        str.zigcount = it->_zigZagSet ? it->_zigZag : 0; // dont carry between props
                        str.pixels = INTROUNDUPDIV(it->Channels(), GetChannelsPerPixel(it->_protocol)) * str.group;
                        str.protocol = protocols[p / 16];
                        V4_GetStartChannel(it->_universe, it->_universeStartChannel, it->_startChannel, str.universe, str.startChannel, oneBased, controllerFirstChannel);

                        uploadStrings.push_back(str);

                        colourOrder = str.colourOrder;
                        direction = str.direction;
                        group = str.group;
                    }
                }
                if (!done) {
                    // create a default string
                    FALCON_V4_STRING str;
                    str.port = p;
                    str.string = 0;
                    str.smartRemote = sr;
                    str.name = fmt::format("Port {}", p + 1);
                    str.blank = false;
                    str.gamma = fullcontrol ? defaultGamma : V4_GetGamma(p, 0, defaultGamma, falconStrings);
                    str.brightness = fullcontrol ? defaultBrightness : V4_GetBrightness(p, 0, defaultBrightness, falconStrings);
                    str.zigcount = 0;
                    str.endNulls = 0;
                    str.startNulls = 0;
                    str.colourOrder = 0;
                    str.direction = 0;
                    str.group = 1;
                    str.pixels = 0;
                    str.protocol = protocols[p / 16];
                    V4_GetStartChannel(cud.GetFirstOutput()->GetUniverse(), 1, cud.GetFirstOutput()->GetStartChannel(), str.universe, str.startChannel, oneBased, controllerFirstChannel);
                    uploadStrings.push_back(str);
                }
            }
        } else if (V4_GetStringFirstIndex(falconStrings, p, -1) != -1) {
            // take it from strings
            for (int sr = smartRemotes[p] == 0 ? 0 : 1; sr < smartRemotes[p] + 1; sr++) {
                if (V4_GetStringFirstIndex(falconStrings, p, sr) != -1) {
                    int i = V4_GetStringFirstIndex(falconStrings, p, sr);
                    while (i < (int)falconStrings.size() && falconStrings[i].port == p && falconStrings[i].smartRemote == sr) {
                        uploadStrings.push_back(falconStrings[i]);
                        ++i;
                    }
                } else {
                    // create a default string
                    FALCON_V4_STRING str;
                    str.port = p;
                    str.string = 0;
                    str.smartRemote = sr;
                    str.name = fmt::format("Port {}", p + 1);
                    str.blank = false;
                    str.gamma = fullcontrol ? defaultGamma : V4_GetGamma(p, sr, defaultGamma, falconStrings);
                    str.brightness = fullcontrol ? defaultBrightness : V4_GetBrightness(p, sr, defaultBrightness, falconStrings);
                    str.zigcount = 0;
                    str.endNulls = 0;
                    str.startNulls = 0;
                    str.colourOrder = 0;
                    str.direction = 0;
                    str.group = 1;
                    str.pixels = 0;
                    str.protocol = protocols[p / 16];
                    V4_GetStartChannel(cud.GetFirstOutput()->GetUniverse(), 1, cud.GetFirstOutput()->GetStartChannel(), str.universe, str.startChannel, oneBased, controllerFirstChannel);
                    uploadStrings.push_back(str);
                }
            }
        } else {
            for (int sr = smartRemotes[p] == 0 ? 0 : 1; sr < smartRemotes[p] + 1; sr++) {
                // create a default string
                FALCON_V4_STRING str;
                str.port = p;
                str.string = 0;
                str.smartRemote = sr;
                str.name = fmt::format("Port {}", p + 1);
                str.blank = false;
                str.gamma = fullcontrol ? defaultGamma : V4_GetGamma(p, sr, defaultGamma, falconStrings);
                str.brightness = fullcontrol ? defaultBrightness : V4_GetBrightness(p, sr, defaultBrightness, falconStrings);
                str.zigcount = 0;
                str.endNulls = 0;
                str.startNulls = 0;
                str.colourOrder = 0;
                str.direction = 0;
                str.group = 1;
                str.pixels = 0;
                str.protocol = protocols[p / 16];
                V4_GetStartChannel(cud.GetFirstOutput()->GetUniverse(), 1, cud.GetFirstOutput()->GetStartChannel(), str.universe, str.startChannel, oneBased, controllerFirstChannel);
                uploadStrings.push_back(str);
            }
        }
    }

    return success;
}

bool Falcon::V4_SetOutputs(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui, bool doProgress) {
    
    spdlog::debug("Falcon Outputs Upload: Uploading to {}", (const char*)_ip.c_str());

    bool success = true;

    UICallbacks::ProgressToken progressTk = UICallbacks::INVALID_PROGRESS;
    if (doProgress) {
        progressTk = ui->BeginProgress("Uploading ...", 100);
    }

    int defaultBrightness = V4_ValidBrightness(controller->GetDefaultBrightnessUnderFullControl());
    int defaultGamma = V4_ValidGamma(controller->GetDefaultGammaUnderFullControl() * 10);

    if (doProgress) {
        ui->UpdateProgress(progressTk, 0, "Scanning models");
    }
    spdlog::info("Scanning models.");

    std::string check;
    UDController cud(controller, outputManager, allmodels, false);

    auto caps = ControllerCaps::GetControllerConfig(controller);

    if (caps == nullptr) {
        return false;
    }

    success = cud.Check(caps, check);

    spdlog::debug(check);

    cud.Dump();

    if (cud.GetMaxPixelPort() > 0 && caps->GetMaxPixelPort() > 0 && UDController::IsError(check)) {
        ui->ShowMessage("Not uploaded due to errors.\n" + check, "Error");
        check = "";
        if (doProgress) {
            ui->UpdateProgress(progressTk, 100, "Aborting.");
            ui->EndProgress(progressTk);
        }
        return false;
    }

    if (!V4_SetInputMode(controller, ui)) {
        if (doProgress) {
            ui->UpdateProgress(progressTk, 100, "Aborting.");
            ui->EndProgress(progressTk);
        }
        return false;
    }

    bool fullcontrol = caps->SupportsFullxLightsControl() && controller->IsFullxLightsControl();

    std::vector<FALCON_V4_STRING> falconStrings;
    if (!fullcontrol) {
        if (_v4status["B"].get<int>() != (int)std::strtol(caps->GetCustomPropertyByPath("v4BoardMode", "99").c_str(), nullptr, 10)) {
            spdlog::debug("Current board mode: {}. desired board mode: {}", _v4status["B"].get<int>(), (int)std::strtol(caps->GetCustomPropertyByPath("v4BoardMode", "0").c_str(), nullptr, 10));
            ui->ShowMessage("Falcon Outputs Upload: Board is currently set to the wrong mode. Please correct it.", "Error");
            if (doProgress) {
                ui->UpdateProgress(progressTk, 100, "Aborting.");
                ui->EndProgress(progressTk);
            }
            return false;
        }

        if (doProgress) {
            ui->UpdateProgress(progressTk, 40, "Retrieving strings.");
        }

        if (!V4_GetStrings(falconStrings)) {
            ui->ShowMessage("Falcon Outputs Upload: Failed to retrieve current string configuration.", "Error");
            if (doProgress) {
                ui->UpdateProgress(progressTk, 100, "Aborting.");
                ui->EndProgress(progressTk);
            }
            return false;
        }

        // we need to make sure all the returned strings are valid against the input channels
        V4_MakeStringsValid(controller, cud, falconStrings, V4StatusA(_v4status));

        spdlog::info("Retrieved falcon string configuration.");
        V4_DumpStrings(falconStrings);
    } else {
        if (_v4status["O"].get<int>() == V4_CONTROLLERMODE_FPPMASTER ||
            _v4status["O"].get<int>() == V4_CONTROLLERMODE_FPPPLAYER ||
            _v4status["O"].get<int>() == V4_CONTROLLERMODE_FPPREMOTE) {
            // we dont validate inputs
        } else {
            // validate the inputs look correct
            std::vector<FALCON_V4_INPUTS> inputs;
            if (V4_GetInputs(inputs)) {
                if (controller->GetProtocol() == OUTPUT_ARTNET || controller->GetProtocol() == OUTPUT_E131) {
                    if (inputs.size() != 1) {
                        spdlog::debug("Board has {} inputs where it should just have 1.", inputs.size());
                        ui->ShowMessage("Falcon inputs not as expected. Upload inputs to correct.", "Error");
                        if (doProgress) {
                            ui->UpdateProgress(progressTk, 100, "Aborting.");
                            ui->EndProgress(progressTk);
                        }
                        return false;
                    }

                    if (inputs.front().universe != controller->GetOutput(0)->GetUniverse() ||
                        inputs.front().universeCount != controller->GetOutputCount() ||
                        inputs.front().channels != controller->GetOutput(0)->GetChannels() ||
                        (inputs.front().protocol == 1 && controller->GetProtocol() != OUTPUT_ARTNET) ||
                        (inputs.front().protocol == 0 && controller->GetProtocol() != OUTPUT_E131)) {
                        spdlog::debug("Board has inputs {}:{}:{}:{} while xlights has {}:{}:{}:{}. These need to match.",
                                          inputs[0].universe, inputs[0].universeCount, inputs[0].channels, inputs[0].protocol == 1 ? OUTPUT_ARTNET : OUTPUT_E131,
                                          controller->GetOutput(0)->GetUniverse(), controller->GetOutputCount(), controller->GetOutput(0)->GetChannels(), (const char*)controller->GetProtocol().c_str());
                        ui->ShowMessage("Falcon inputs not as expected. Upload inputs to correct.", "Error");
                        if (doProgress) {
                            ui->UpdateProgress(progressTk, 100, "Aborting.");
                            ui->EndProgress(progressTk);
                        }
                        return false;
                    }
                }
            }
        }

        if (doProgress) {
            ui->UpdateProgress(progressTk, 40, "Ensuring board configuration is correct.");
        }

        if (_v4status["B"].get<int>() != (int)std::strtol(caps->GetCustomPropertyByPath("v4BoardMode", "0").c_str(), nullptr, 10)) {
            // we need to change the board mode - controller mode and start channel should be already set
            bool reboot = false;
            if (!V4_SendBoardMode((int)std::strtol(caps->GetCustomPropertyByPath("v4BoardMode", "0").c_str(), nullptr, 10), _v4status["O"].get<int>(), _v4status["ps"].get<int>() + 1, reboot)) {
                ui->ShowMessage("Falcon Outputs Upload: Failed to set board mode.", "Error");
                if (doProgress) {
                    ui->UpdateProgress(progressTk, 100, "Aborting.");
                    ui->EndProgress(progressTk);
                }
                return false;
            }
            if (reboot) {
                V4_WaitForReboot(controller->GetName(), ui);
            }

            // just give the falcon a second to gather its thoughts
            std::this_thread::sleep_for(std::chrono::seconds(1));

            // this just makes sure our status is up to date
            if (!V4_GetStatus(_v4status)) {
                ui->ShowMessage("Falcon Outputs Upload: Failed to retrieve current configuration.", "Error");
                if (doProgress) {
                    ui->UpdateProgress(progressTk, 100, "Aborting.");
                    ui->EndProgress(progressTk);
                }
                return false;
            }
        }
    }

    if (doProgress) {
        ui->UpdateProgress(progressTk, 50, "Reworking pixel ports.");
    }

    bool oneBased = false;
    if (controller->GetProtocol() == OUTPUT_DDP) {
        assert(controller->GetOutput(0) != nullptr);
        DDPOutput* ddp = dynamic_cast<DDPOutput*>(controller->GetOutput(0));
        oneBased = !ddp->IsKeepChannelNumbers();
    }

    std::vector<FALCON_V4_STRING> uploadStrings;
    std::string error;
    if (!V4_PopulateStrings(uploadStrings, falconStrings, cud, caps, defaultBrightness, error, oneBased, controller->GetStartChannel(), fullcontrol, defaultGamma)) {
        ui->ShowMessage("Falcon Outputs Upload: Problem constructing strings for upload:\n" + error, "Error");
        if (doProgress) {
            ui->UpdateProgress(progressTk, 100, "Aborting.");
            ui->EndProgress(progressTk);
        }
        return false;
    }

    spdlog::info("Proposed falcon string configuration.");
    V4_DumpStrings(uploadStrings);

    if (doProgress) {
        ui->UpdateProgress(progressTk, 70, "Uploading pixel ports.");
    }

    bool reboot = false;
    if (!V4_SendOutputs(uploadStrings, V4StatusA(_v4status), cud.GetFirstOutput()->GetStartChannel(), reboot)) {
        ui->ShowMessage("Falcon Outputs Upload: Problem uploading string configuration.", "Error");
        if (doProgress) {
            ui->UpdateProgress(progressTk, 100, "Aborting.");
            ui->EndProgress(progressTk);
        }
        return false;
    }

    if (cud.HasSerialPort(1)) {
        if (doProgress) {
            ui->UpdateProgress(progressTk, 80, "Uploading serial ports.");
        }

        // just give the falcon a second to gather its thoughts
        std::this_thread::sleep_for(std::chrono::seconds(1));

        auto sp = cud.GetControllerSerialPort(1);

        int rate = 250000;

        if (sp->GetFirstModel() != nullptr) {
            rate = sp->GetFirstModel()->GetModel()->GetControllerProtocolSpeed();
        }
        if (Lower(sp->GetProtocol()) != "dmx") {
            if (rate == 250000) {
                rate = _v4status["sr"].get<int>();
            }

            // for renard make sure rate is valid
            if (rate != 19200 && rate != 38400 && rate != 57600 && rate != 115200) {
                rate = 57600;
            }
        }

        int universe = 0;
        unsigned long startChannel = 0;
        V4_GetStartChannel(sp->GetUniverse(), sp->GetUniverseStartChannel(), sp->GetStartChannel(), universe, startChannel, oneBased, controller->GetStartChannel());

        if (!V4_SetSerialConfig(Lower(sp->GetProtocol()) == "dmx" ? 0 : 1, universe, startChannel, rate)) {
            ui->ShowMessage("Falcon Outputs Upload: Problem uploading serial port configuration.", "Error");
            if (doProgress) {
                ui->UpdateProgress(progressTk, 100, "Aborting.");
                ui->EndProgress(progressTk);
            }
            return false;
        }
    }

    if (check != "") {
        ui->ShowMessage("Upload warnings:\n" + check, "Warning");
    }

    if (doProgress){
        ui->UpdateProgress(progressTk, 100, "Done.");
        ui->EndProgress(progressTk);
    }
    spdlog::info("Falcon upload done.");

    return success;
}
#endif
#pragma endregion

#pragma region FalconString Handling
class FalconString {
public:
    int virtualStringIndex = -1;
    int protocol = -1;
    int universe = -1;
    int startChannel = -1;
    int pixels = -1;
    std::string description;
    int index = -1;
    int port = -1;
    float gamma = 1.0;
    int groupCount = 1;
    int zig = 0;
    int smartRemote = 0;
    int nullPixels = 0;
    std::string colourOrder;
    std::string direction;
    int brightness = 100;

    FalconString(int defaultBrightness, float defaultGamma) :
        gamma(defaultGamma), brightness(defaultBrightness) {
    }

    void Dump() const {
        spdlog::debug("    Index {:02} Port {:02} SmartRemote {} VirtualString {} Prot {} Desc '{}' Uni {} StartChan {} Pixels {} Group {} Direction {} ColorOrder {} Nulls {} Brightness {} Gamma {:.1f} ZigZag {}",
                          index,
                          port + 1,
                          smartRemote,
                          virtualStringIndex,
                          protocol,
                          description,
                          universe,
                          startChannel,
                          pixels,
                          groupCount,
                          direction,
                          colourOrder,
                          nullPixels,
                          brightness,
                          gamma, zig);
    }
    const bool operator>(const FalconString& other) const {
        if (port / 4 == other.port / 4) {
            if (smartRemote > other.smartRemote)
                return false;
            if (smartRemote < other.smartRemote)
                return true;
        }

        if (port > other.port)
            return false;
        if (port < other.port)
            return true;

        if (virtualStringIndex > other.virtualStringIndex)
            return false;
        if (virtualStringIndex < other.virtualStringIndex)
            return true;

        return false;
    }
};

#define MINIMUMPIXELS 1
void Falcon::InitialiseStrings(std::vector<FalconString*>& stringsData, int max, int minuniverse, int defaultBrightness, int32_t firstchannel, float defaultGamma) const {
    
    spdlog::debug("Filling in missing strings.");

    std::vector<FalconString*> newStringsData;

    int index = 0;
    for (int i = 0; i < max; i++) {
        bool added = false;
        for (const auto& sd : stringsData) {
            if (sd->port == i) {
                sd->index = index++;
                newStringsData.push_back(sd);
                added = true;
            }
        }
        if (!added) {
            FalconString* string = new FalconString(defaultBrightness, defaultGamma);
            if (_usingAbsolute) {
                string->universe = 0;
                string->startChannel = firstchannel;
            } else {
                string->universe = minuniverse;
                string->startChannel = 1;
            }
            string->virtualStringIndex = 0;
            string->pixels = MINIMUMPIXELS;
            string->protocol = 0;
            string->description = "";
            string->port = i;
            string->index = index++;
            // string->brightness = 100;//set in initializer list
            string->nullPixels = 0;
            // string->gamma = 1.0; //set in initializer list
            string->colourOrder = "RGB";
            string->direction = "Forward";
            string->groupCount = 1;
            string->zig = 0;
            string->smartRemote = 0x00;
            newStringsData.push_back(string);
            spdlog::debug("    Added default string to port {}.", i + 1);
        }
    }
    stringsData = newStringsData;
}

std::string Falcon::BuildStringPort(FalconString* string) const {
    return fmt::format("&p{}={}&x{}={}&t{}={}&u{}={}&s{}={}&c{}={}&y{}={}&b{}={}&n{}={}&G{}={}&o{}={}&d{}={}&g{}={}&w{}={}&z{}={}",
                       string->index, string->port,
                       string->index, string->virtualStringIndex,
                       string->index, string->protocol,
                       string->index, string->universe,
                       string->index, string->startChannel,
                       string->index, string->pixels,
                       string->index, string->description,
                       string->index, EncodeBrightness(string->brightness),
                       string->index, string->nullPixels,
                       string->index, EncodeGamma(string->gamma),
                       string->index, EncodeColourOrder(string->colourOrder),
                       string->index, EncodeDirection(string->direction),
                       string->index, string->groupCount,
                       string->index, string->smartRemote,
                       string->index, string->zig);
}

FalconString* Falcon::FindPort(const std::vector<FalconString*>& stringData, int port) const {
    for (const auto& it : stringData) {
        if (it->port == port) {
            return it;
        }
    }
    assert(false);
    return nullptr;
}

int Falcon::GetPixelCount(const std::vector<FalconString*>& stringData, int port) const {
    int count = 0;
    bool smrA = false;
    bool smrB = false;
    bool smrC = false;
    for (const auto& sd : stringData) {
        if (sd->port == port) {
            // have to include any null pixels in the count
            count += sd->pixels + sd->nullPixels;
            if (sd->smartRemote == 1 && sd->pixels > 0)
                smrA = true;
            if (sd->smartRemote == 2 && sd->pixels > 0)
                smrB = true;
            if (sd->smartRemote == 3 && sd->pixels > 0)
                smrC = true;
        }
    }

    if (smrC) {
        if (!smrB)
            count++;
        if (!smrA)
            count++;
    } else if (smrB) {
        if (!smrA)
            count++;
    }

    return count;
}

int Falcon::GetMaxPixelPort(const std::vector<FalconString*>& stringData) const {
    int max = 0;
    for (const auto& sd : stringData) {
        if (sd->port + 1 > max) {
            max = sd->port + 1;
        }
    }
    return max;
}

void Falcon::RemoveNonSmartRemote(std::vector<FalconString*>& stringData, int port) {
    
    auto it = begin(stringData);
    while (it != end(stringData)) {
        if ((*it)->port == port && (*it)->smartRemote == 0) {
            spdlog::debug("Removing non smart remote port {}", port + 1);
            it = stringData.erase(it);
        } else {
            ++it;
        }
    }
}

void Falcon::EnsureSmartStringExists(std::vector<FalconString*>& stringData, int port, int smartRemote, int minuniverse, int defaultBrightness, int32_t firstchannel, float defaultGamma) {
    

    bool found = false;
    for (const auto& it : stringData) {
        if (it->port == port && it->smartRemote == smartRemote) {
            found = true;
            break;
        }
    }

    if (!found) {
        spdlog::debug("Adding in dummy string for a smart remote Port: {} Smart Remote {}", port + 1, smartRemote + 1);
        FalconString* string = new FalconString(defaultBrightness, defaultGamma);
        string->startChannel = firstchannel;
        string->virtualStringIndex = 0;
        string->pixels = MINIMUMPIXELS;
        string->protocol = 0;
        string->universe = minuniverse;
        string->description = "";
        string->port = port;
        string->index = stringData.size();
        string->brightness = defaultBrightness;
        string->nullPixels = 0;
        string->gamma = defaultGamma;
        string->colourOrder = "RGB";
        string->direction = "Forward";
        string->groupCount = 1;
        string->zig = 0;
        string->smartRemote = smartRemote;
        stringData.push_back(string);
    }
}

void Falcon::DumpStringData(std::vector<FalconString*> stringData) const {
    for (const auto& sd : stringData) {
        sd->Dump();
    }
}
#pragma endregion

#pragma region strings.xml Handling
int Falcon::CountStrings(const pugi::xml_document& stringsDoc) const {
    pugi::xml_node root = stringsDoc.document_element();
    if (!root)
        return 0;

    int count = 0;
    int last = -1;
    for (pugi::xml_node e = root.first_child(); e; e = e.next_sibling()) {
        int port = e.attribute("p").as_int(0);
        if (port > last) {
            count++;
        }
        last = port;
    }
    return count;
}
int Falcon::NumConfiguredStrings() {
    if (IsV4()) {
        int batch = 0;
        nlohmann::json p;
        bool finalCall;
        int outBatch;
        bool reboot;
        nlohmann::json outParams;
        if (CallFalconV4API("Q", "SP", batch, 0, 0, p, finalCall, outBatch, reboot, outParams) == 200) {
            return outParams["A"].size();
        }
        return -1;
    }
    // get the current config before I start
    std::string strings = GetURL("/strings.xml");
    if (strings == "") {
        return 0;
    }
    pugi::xml_document stringsDoc;
    pugi::xml_parse_result r = stringsDoc.load_string(strings.c_str());

    if (!r) {
        return 0;
    }
    return CountStrings(stringsDoc);
}

void Falcon::ReadStringData(const pugi::xml_document& stringsDoc, std::vector<FalconString*>& stringData, int defaultBrightness, float defaultGamma) const {
    

    pugi::xml_node root = stringsDoc.document_element();
    if (!root) {
        return;
    }

    int count = 0;
    for (pugi::xml_node n = root.first_child(); n; n = n.next_sibling()) {
        count++;
    }

    spdlog::debug("Strings.xml had {} entries.", count);
    if (count == 0) {
        return;
    }

    int const oldCount = stringData.size();
    stringData.resize(count);
    for (int i = oldCount; i < count; ++i) {
        stringData[i] = nullptr;
    }

    int i = 0;
    for (pugi::xml_node e = root.first_child(); e; e = e.next_sibling()) {
        //<vs y="" p="7" u="2000" us="0" s="0" c="50" g="1" t="0" d="0" o="0" n="0" z="0" b="13" bl="0" ga="0"/>
        FalconString* string = new FalconString(defaultBrightness, defaultGamma);
        string->startChannel = e.attribute("us").as_int(0) + 1;
        if (!_usingAbsolute) {
            if (string->startChannel < 1 || string->startChannel > 512) {
                string->startChannel = 1;
            }
        }
        string->pixels = e.attribute("c").as_int(0);
        if (string->pixels < 0 || string->pixels > GetMaxPixels()) {
            string->pixels = 0;
        }
        string->protocol = e.attribute("t").as_int(0);
        string->universe = e.attribute("u").as_int(0);
        if (string->universe <= 1 || string->universe > 64000) {
            string->universe = 1;
        }
        string->description = e.attribute("y").as_string("");
        string->port = e.attribute("p").as_int(0);
        string->brightness = DecodeBrightness(e.attribute("b").as_int(0));
        string->nullPixels = e.attribute("n").as_int(0);
        string->gamma = DecodeGamma(e.attribute("ga").as_int(0));
        string->colourOrder = DecodeColourOrder(e.attribute("o").as_int(0));
        string->direction = DecodeDirection(e.attribute("d").as_int(0));
        string->groupCount = std::max(1, e.attribute("g").as_int(1));
        string->zig = e.attribute("z").as_int(0);
        int sr = e.attribute("sr").as_int(-1);
        if (sr == -1) {
            string->smartRemote = e.attribute("x").as_int(0);
        } else {
            string->smartRemote = sr;
        }
        string->virtualStringIndex = e.attribute("si").as_int(0);
        string->index = i;
        stringData[i] = string;

        i++;
    }
}

int Falcon::MaxPixels(const pugi::xml_document& stringsDoc, int board) const {
    pugi::xml_node root = stringsDoc.document_element();
    if (!root){
        return 0;
    }

    switch (board) {
    case 0:
        return root.attribute("k0").as_int(0);
    case 1:
        return root.attribute("k1").as_int(0);
    case 2:
        return root.attribute("k2").as_int(0);
    default:
        return 0;
    }
}
#pragma endregion

#pragma region Port Handling
#ifndef DISCOVERYONLY
void Falcon::ResetStringOutputs() {
    PutURL("/StringPorts.htm", "S=4&p0=0&p1=1&p2=2&p3=3");
}

void Falcon::UploadStringPort(const std::string& request, bool final) {
    std::string r = request;
    if (final) {
        r = "r=1&" + r;
    } else {
        r = "r=0&" + r;
    }

    PutURL("/StringPorts.htm", r);
}

void Falcon::UploadStringPorts(std::vector<FalconString*>& stringData, int maxMain, int maxDaughter1, int maxDaughter2, int minuniverse, int defaultBrightness, int32_t firstchannel, float defaultGamma) {
    int maxPort = 0;
    for (const auto& sd : stringData) {
        maxPort = std::max(maxPort, sd->port);
    }

    int S = stringData.size();
    int m = 0;

    if (maxPort + 1 > GetDaughter2Threshold()) {
        m = 2;
    } else if (maxPort + 1 > GetDaughter1Threshold()) {
        m = 1;
    }

    std::string base = fmt::format("m={}&S={}", m, S);

    if (SupportsVariableExpansions()) {
        base += fmt::format("&k0={}&k1={}&k2={}", maxMain, maxDaughter1, maxDaughter2);
    }

#define PACKETSIZE 40
    int packets = (stringData.size() + PACKETSIZE - 1) / PACKETSIZE;
    for (int p = 0; p < packets; p++) {
        std::string message = base + "&q=" + std::to_string(p);

        for (int i = p * PACKETSIZE; i < (int)stringData.size() && i < (p + 1) * PACKETSIZE; ++i) {
            message += BuildStringPort(stringData[i]);
        }

        UploadStringPort(message, p == packets - 1);
    }
}

std::string Falcon::GetSerialOutputURI(ControllerCaps* caps, int output, OutputManager* outputManager, int protocol, int portstart, UICallbacks* ui) {
    if (output > caps->GetMaxSerialPort()) {
        ui->ShowMessage(fmt::format("Falcon {} only supports {} outputs. Attempt to upload to output {}.", GetModel(), caps->GetMaxSerialPort(), output), "Error");
        return "";
    }

    if (_usingAbsolute) {
        return fmt::format("t{}={}&s{}={}",
                           output - 1, protocol,
                           output - 1, portstart);
    } else {
        int32_t sc;
        auto o = outputManager->GetOutput(portstart, sc);
        if (o != nullptr) {
            return fmt::format("t{}={}&u{}={}&s{}={}",
                               output - 1, protocol,
                               output - 1, o->GetUniverse(),
                               output - 1, (int)sc);
        } else {
            ui->ShowMessage(fmt::format("Error uploading serial output to falcon. {} does not map to a universe.", portstart), "Error");
        }
    }

    return "";
}
#endif
#pragma endregion

#pragma region Encode and Decode
int Falcon::DecodeSerialOutputProtocol(std::string protocol) const {
    const std::string p = Lower(protocol);

    if (p == "dmx")
        return 0;
    if (p == "pixelnet")
        return 1;
    if (p == "renard")
        return 2;
    return 0;
}

int Falcon::DecodeStringPortProtocol(std::string protocol) const {
    const std::string p = Lower(protocol);
    if (p == "ws2811")
        return 0;
    if (p == "tm18xx")
        return 1;
    if (p == "lx1203")
        return 2;
    if (p == "ws2801")
        return 3;
    if (p == "tls3001")
        return 4;
    if (p == "lpd6803")
        return 5;
    if (p == "gece")
        return 6;
    if (p == "lpd8806")
        return 7;
    if (p == "apa102")
        return 8;
    if (p == "ucs1903")
        return 9;
    if (p == "dm412")
        return 10;
    if (p == "p9813")
        return 11;
    if (p == "ucs2903")
        return 12;
    if (p == "tm1814")
        return 14;

    return 0;
}

int Falcon::DecodeBrightness(int brightnessCode) const {
    switch (brightnessCode) {
    case 0:
        return 100;
    case 1:
        return 95;
    case 2:
        return 90;
    case 3:
        return 85;
    case 4:
        return 80;
    case 5:
        return 75;
    case 6:
        return 70;
    case 7:
        return 65;
    case 8:
        return 60;
    case 9:
        return 50;
    case 10:
        return 40;
    case 11:
        return 30;
    case 12:
        return 20;
    case 13:
        return 10;
    default:
        break;
    }
    return 100;
}

int Falcon::EncodeBrightness(int brightness) const {
    if (brightness < 15)
        return 13;
    if (brightness < 25)
        return 12;
    if (brightness < 35)
        return 11;
    if (brightness < 45)
        return 10;
    if (brightness < 55)
        return 9;
    if (brightness < 62.5)
        return 8;
    if (brightness < 67.5)
        return 7;
    if (brightness < 72.5)
        return 6;
    if (brightness < 77.5)
        return 5;
    if (brightness < 82.5)
        return 4;
    if (brightness < 87.5)
        return 3;
    if (brightness < 92.5)
        return 2;
    if (brightness < 97.5)
        return 1;
    return 0;
}

float Falcon::DecodeGamma(int gammaCode) const {
    switch (gammaCode) {
    case 0:
        return 1.0f;
    case 1:
        return 2.0f;
    case 2:
        return 2.3f;
    case 3:
        return 2.5f;
    case 4:
        return 2.8f;
    case 5:
        return 3.0f;
    default:
        break;
    }
    return 1.0f;
}

int Falcon::EncodeGamma(float gamma) const {
    if (gamma < 1.5)
        return 0;
    if (gamma < 2.15)
        return 1;
    if (gamma < 2.4)
        return 2;
    if (gamma < 2.65)
        return 3;
    if (gamma < 2.9)
        return 4;
    return 5;
}

std::string Falcon::DecodeColourOrder(int colourOrderCode) const {
    switch (colourOrderCode) {
    case 0:
        return "RGB";
    case 1:
        return "RBG";
    case 2:
        return "GRB";
    case 3:
        return "GBR";
    case 4:
        return "BRG";
    case 5:
        return "BGR";
    default:
        break;
    }
    return "RGB";
}

int Falcon::EncodeColourOrder(const std::string& colourOrder) const {
    if (colourOrder == "RGB")
        return 0;
    if (colourOrder == "RBG")
        return 1;
    if (colourOrder == "GRB")
        return 2;
    if (colourOrder == "GBR")
        return 3;
    if (colourOrder == "BRG")
        return 4;
    if (colourOrder == "BGR")
        return 5;
    spdlog::info("Falcon EncodeColourOrder: unrecognised colour order '{}' (likely a 4 channel/white order) - falling back to RGB (0). See #7085.", colourOrder);
    return 0;
}

std::string Falcon::DecodeDirection(int directionCode) const {
    switch (directionCode) {
    case 0:
        return "Forward";
    case 1:
        return "Reverse";
    default:
        break;
    }
    return "Forward";
}

int Falcon::EncodeDirection(const std::string& direction) const {
    if (direction == "Forward")
        return 0;
    if (direction == "Reverse")
        return 1;
    return 0;
}
#pragma endregion

#pragma region Private Functions
std::string Falcon::SafeDescription(const std::string description) const {
    std::string desc = description;
    while (desc.find("  ") != std::string::npos) {
        Replace(desc, "  ", " ");
    }
    if (desc.size() > 25) {
        desc.resize(25);
    }
    return desc;
}

bool Falcon::IsEnhancedV2Firmware() const {
    if (_firmwareVersion == "")
        return false;

    auto fwv = Split(_firmwareVersion, '.');
    int majorfw = 0;
    int minorfw = 0;

    if (fwv.size() > 0) {
        majorfw = (int)std::min<long>(std::strtol(fwv[0].c_str(), nullptr, 10), INT_MAX);
        if (fwv.size() > 1) {
            minorfw = (int)std::min<long>(std::strtol(fwv[1].c_str(), nullptr, 10), INT_MAX);
        }
    }

    if (majorfw < 2 || (majorfw == 2 && minorfw < 1)) {
        return false;
    }

    return true;
}

int Falcon::GetMaxPixels() const {
    if (IsV2() && !IsEnhancedV2Firmware()) {
        return 680;
    } else {
        return 1024;
    }
}
#pragma endregion

#pragma region Constructors and Destructors
Falcon::Falcon(const std::string& ip, const std::string& proxy) :
    BaseController(ip, proxy) {
    

    //_v4status = wxJSONValue(wxJSONTYPE_OBJECT);
    _firmwareVersion = "";
    _model = "";
    _versionnum = 0;
    _modelnum = 0;
    _majorFirmwareVersion = 0;
    _minorFirmwareVersion = 0;
    _usingAbsolute = false;

    spdlog::debug("Connecting to Falcon on {}.", (const char*)_ip.c_str());

    _connected = true;
    int p = 0;
    std::string const versionxml = GetURL("/status.xml");
    if (versionxml == "") {
        spdlog::error("    Error retrieving status.xml from falcon controller.");
        _connected = false;
        return;
    }
    spdlog::debug("status.xml:\n{}", (const char*)versionxml.c_str());

    pugi::xml_document xml;
    pugi::xml_parse_result xmlResult = xml.load_string(versionxml.c_str());
    if (!xmlResult || !xml.document_element()) {
        spdlog::error("     Status XML parses as invalid.");
        _firmwareVersion = "UNKNOWN";
        _usingAbsolute = false;
        _name = "UNKNOWN";
        _model = "UNKNOWN";
        _connected = false;
    } else {
        for (pugi::xml_node node = xml.document_element().first_child(); node; node = node.next_sibling()) {
            std::string nodeName = node.name();
            std::string nodeContent = node.text().as_string("");
            if (nodeName == "v" || nodeName == "fv") {
                _firmwareVersion = nodeContent;
            } else if (nodeName == "a") {
                _usingAbsolute = nodeContent == "0";
            } else if (nodeName == "n") {
                _name = Trim(nodeContent);
            } else if (nodeName == "p") {
                p = (int)std::strtol(nodeContent.c_str(), nullptr, 10);
                DecodeModelVersion(p, _modelnum, _versionnum);
                _model = fmt::format("F{}v{}", _modelnum, _versionnum);
                if (_model == "F48v3"){ _model = "F48";}
            }
            _status[nodeName] = nodeContent;
        }

        if (_versionnum == 4 || _versionnum == 5) {
            // this is going to need special handling
            if (V4_GetStatus(_v4status) && _v4status.contains("BR") && _v4status["BR"].is_number_integer()) {
                _modelnum = _v4status["BR"].get<int>();
                _model = fmt::format("F{}v{}", _modelnum, _versionnum);
            } else {
                // everything V4 reads its mode/board settings from _v4status
                spdlog::error("    Error retrieving V4 status from falcon controller.");
                _v4status = nlohmann::json();
                _connected = false;
            }
        } else {
            if (_versionnum == 0 || _modelnum == 0 || _firmwareVersion == "") {
                std::string version = GetURL("/index.htm");
                if (version == "") {
                    spdlog::error("    Error retrieving index.htm from falcon controller.");
                    _connected = false;
                    return;
                }

                if (_firmwareVersion == "") {
                    //<title>F4V2            - v1.10</title>
                    static std::regex firmwareversionregex("(title.*?v)([0-9]+\\.[0-9]+)\\<\\/title\\>");
                    std::smatch fwm;
                    if (std::regex_search(version, fwm, firmwareversionregex)) {
                        _firmwareVersion = fwm[2].str();
                    }
                }
            }

            if (_firmwareVersion != "") {
                static std::regex majminregex("(\\d+)\\.(\\d+)(.*)");
                std::smatch mm;
                if (std::regex_search(_firmwareVersion, mm, majminregex)) {
                    _majorFirmwareVersion = (int)std::strtol(mm[1].str().c_str(), nullptr, 10);
                    _minorFirmwareVersion = (int)std::strtol(mm[2].str().c_str(), nullptr, 10);
                    spdlog::debug("    Parsed firmware version {}.{}.", _majorFirmwareVersion, _minorFirmwareVersion);
                }
            }
        }

        spdlog::debug("Connected to falcon - p={} Model: '{}' Firmware Version '{}'. F{}:V{}", p, (const char*)GetModel().c_str(), (const char*)_firmwareVersion.c_str(), _modelnum, _versionnum);
    }

    if (_versionnum == 0 || _modelnum == 0) {
        _connected = false;
        spdlog::error("Error connecting to falcon controller on {}. Unable to determine model/version.", (const char*)_ip.c_str());
    }
}
#pragma endregion

#pragma region Static Functions
void Falcon::DecodeModelVersion(int p, int& model, int& version) {
    switch (p) {
    case 1:
    case 2:
    case 3:
        model = 16;
        version = 2;
        break;
    case 4:
        model = 4;
        version = 2;
        break;
    case 5:
        model = 16;
        version = 3;
        break;
    case 6:
        model = 4;
        version = 3;
        break;
    case 7:
        model = 48;
        version = 3;
        break;
    case 128:
        model = 16;
        version = 4;
        break;
    case 129:
        model = 48;
        version = 4;
        break;
    case 130:
        model = 16;
        version = 5;
        break;
    case 131:
        model = 48;
        version = 5;
        break;
    case 132:
        model = 32;
        version = 5;
        break;
    default:
        model = 16;
        version = 3;
        break;
    }
}
std::string Falcon::DecodeMode(int mode) {
    switch (mode) {
    case 0:
        return "E131/ArtNET";
    case 2:
        return "Player";
    case 4:
        return "Remote";
    case 8:
        return "Master";
    case 16:
        return "ZCPP";
    case 64:
        return "DDP";
    }
    return std::string();
}

// The F16V3 web UI rejects a serial start channel at or above MaxDDPChannels when the
// controller is in DDP mode. In E1.31/ArtNet mode the start channel is sent as a
// universe + offset, so the limit does not apply.
std::string Falcon::CheckSerialStartChannel(int maxDDPChannels, bool ddpInput, int port, int startChannel) {
    if (!ddpInput || maxDDPChannels <= 0 || startChannel < maxDDPChannels) {
        return std::string();
    }
    return fmt::format("ERROR: Serial port {} start channel {} is too high. In DDP mode this controller needs a serial start channel below {}. Change the start channel or uncheck Keep Channel Numbers.\n",
                       port, startChannel, maxDDPChannels);
}
#pragma endregion

#pragma region Getters and Setters
std::string Falcon::GetMode() {
    if (_versionnum == 4 || _versionnum == 5) {
        if (!_v4status.contains("O") || !_v4status["O"].is_number_integer()) {
            return std::string();
        }
        return V4_DecodeMode(_v4status["O"].get<int>());
    }
    auto mit = _status.find("m");
    if (mit == _status.end() || !mit->is_string()) {
        return std::string();
    }
    return DecodeMode((int)std::strtol(mit->get<std::string>().c_str(), nullptr, 10));
}

#ifndef DISCOVERYONLY
bool Falcon::UploadForImmediateOutput(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui) {
    const bool inputsUploaded = SetInputUniverses(controller, ui);
    return SetOutputs(allmodels, outputManager, controller, ui, false) && inputsUploaded;
}

bool Falcon::V4_ValidateWAV(const std::string& media) {
    

    std::ifstream f(media, std::ios::binary);
    if (f.is_open()) {
        uint8_t buffer[36];
        if (f.read(reinterpret_cast<char*>(buffer), sizeof(buffer)) && f.gcount() == sizeof(buffer)) {
            // is it a WAV file
            if (buffer[0] != 82 || buffer[1] != 73 || buffer[2] != 70 || buffer[3] != 70) {
                spdlog::error("WAV file token missing.");
                return false;
            }

            // is it PCM
            if (buffer[20] != 1 || buffer[21] != 0) {
                spdlog::error("Not a PCM audio format.");
                return false;
            }

            // is sample rate 44100
            if (!(
                    (buffer[24] == 0x44 && buffer[25] == 0xac) || // 44100
                    (buffer[24] == 0x80 && buffer[25] == 0xbb) || // 48000
                    (buffer[24] == 0x00 && buffer[25] == 0x7d) || // 32000
                    (buffer[24] == 0x22 && buffer[25] == 0x56) || // 22050
                    (buffer[24] == 0x80 && buffer[25] == 0x3e) || // 16000
                    (buffer[24] == 0x11 && buffer[25] == 0x2b) || // 11025
                    (buffer[24] == 0x40 && buffer[25] == 0x1f)    // 8000
                    )) {
                int br = (((int)buffer[25]) << 8) + (int)buffer[24];
                spdlog::error("Not valid bit rate: {}", br);
                return false;
            }

            // 2 channels
            if (buffer[22] != 2 || buffer[23] != 0) {
                spdlog::error("Not a stereo file.");
                return false;
            }

            // is it block align 4
            if (buffer[32] != 4 || buffer[33] != 0) {
                spdlog::error("WAV file block alignment is not 4.");
                return false;
            }

            // is it 16 bit
            if (buffer[34] != 16 || buffer[35] != 0) {
                spdlog::error("Not 16 bits per sample.");
                return false;
            }
            return true;
        }
    }
    return false;
}

bool Falcon::UploadSequence(const std::string& seq, const std::string& file, const std::string& media, std::function<bool(int, std::string)> progress) {
    
    bool res = true;

    try {
        std::string const baseIP = _fppProxy.empty() ? _ip : _fppProxy;
        std::string url = "http://" + baseIP + _baseUrl + "/upload.cgi";
        spdlog::debug("Uploading to URL: {}", (const char*)url.c_str());

        if (media != "") {
            std::filesystem::path fn(media);
            std::string origfile = fn.filename().string();
            bool ismp3 = Lower(fn.extension().string()) == ".mp3";
            std::string wavfile = (fn.stem().string() + ".wav");
            auto lwavfile = Lower(wavfile);

            // check to see if controller has the media file
            auto wavs = V4_GetMediaFiles();
            bool found = false;

            for (const auto& it : wavs) {
                if (Lower(it) == lwavfile) {
                    found = true;
                    break;
                }
            }

            // if not then upload it
            if (!found) {
                bool skip = false;

                if (!ismp3) {
                    if (!V4_ValidateWAV(media)) {
                        skip = true;
                        spdlog::warn("WAV file not valid: {} : Skipping.", media);
                    }
                }

                if (!skip && res) {
                    res = res && CurlManager::HTTPUploadFile(url, media, origfile, progress);

                    if (res) {
                        if (ismp3) {
                            if (progress != nullptr)
                                progress(0, "Converting to WAV file.");
                            std::this_thread::sleep_for(std::chrono::seconds(1));
                            int p = 0;
                            while (p != 100) {
                                p = V4_GetConversionProgress();
                                if (progress != nullptr)
                                    progress(p * 10, "Converting to WAV file.");
                                if (p != 100)
                                    std::this_thread::sleep_for(std::chrono::seconds(5));
                            }
                        } else {
                            while (V4_IsFileUploading()) {
                                std::this_thread::sleep_for(std::chrono::seconds(1));
                            }
                        }
                    }
                }
            }
        }

        // upload the fseq
        {
            std::filesystem::path fn(file);
            res = res && CurlManager::HTTPUploadFile(url, seq, fn.filename().string(), progress);

            if (res) {
                while (V4_IsFileUploading()) {
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                }
            }
        }
    } catch (const nlohmann::json::exception& e) {
        spdlog::error("Falcon::UploadSequence - unexpected JSON response from controller: {}", e.what());
        res = false;
    }
    return res;
}

bool Falcon::SetInputUniverses(Controller* controller, UICallbacks* ui) {
    if (!ValidateBoard(controller)) {
        ui->ShowMessage("Falcon Inputs Upload: Board version does not match your controller settings.", "Error");
        return false;
    }

    if (_versionnum == 4 || _versionnum == 5) {
        if (!_v4status.is_object()) {
            ui->ShowMessage("Falcon Inputs Upload: Failed to retrieve current configuration.", "Error");
            return false;
        }
        return V4_SetInputUniverses(controller, ui);
    }

    std::string request;
    int output = 0;

    // Get universes based on IP
    std::list<Output*> outputs = controller->GetOutputs();

    int cm = -1;
    std::string strings = GetURL("/strings.xml");
    pugi::xml_document xml;
    pugi::xml_parse_result xmlr = xml.load_string(strings.c_str());
    if (!xmlr || !xml.document_element()) {
    } else {
        pugi::xml_node node = xml.document_element();
        if (node) {
            cm = node.attribute("m").as_int(-1);
        }

        // the m parameter in strings.xml is not reliable ... so get the home page and search for "<input type="hidden" name="m" id="m"  value="64" />"
        std::string status = GetURL("/");
        if (status != "") {
            static std::regex mregex("(id=\"m\" +value=\")([0-9]+)\"");
            std::smatch mrm;
            if (std::regex_search(status, mrm, mregex)) {
                cm = (int)std::strtol(mrm[2].str().c_str(), nullptr, 10);
            }
        }
    }

    if (outputs.size() > 0 && outputs.front()->GetType() == OUTPUT_DDP) {
        if (!IsFirmwareEqualOrGreaterThan(2, 58)) {
            ui->ShowMessage("Attempt to set controller to DDP mode but firmware installed does not support DDP. Install 2.58 or higher.", "Error");
            return false;
        }

        DDPOutput* ddp = (DDPOutput*)outputs.front();

        _usingAbsolute = true;

        request = fmt::format("c=64&d={}", ddp->IsKeepChannelNumbers() ? ddp->GetStartChannel() : 1);
        std::string response = PutURL("/index.htm", request);

        if ((cm & 0xFE) != 64) {
            auto progressTk = ui->BeginProgress(fmt::format("Rebooting controller '{}' ...", controller->GetName()), 100);

            for (int i = 0; i < 100; i++) {
                ui->UpdateProgress(progressTk, i);
                std::this_thread::sleep_for(std::chrono::milliseconds(20000 / 100));
            }
            ui->EndProgress(progressTk);
        }

        return (response != "");
    } else {
        if (outputs.size() > 96) {
            ui->ShowMessage(fmt::format("Attempt to upload {} universes to falcon controller but only 96 are supported.", outputs.size()), "Error");
            return false;
        }

        if (IsFirmwareEqualOrGreaterThan(2, 58) && (cm & 0xFE) != 0) {
            // need to switch to e131 mode
            request = "c=0";
            std::string response = PutURL("/index.htm", request);

            auto progressTk = ui->BeginProgress(fmt::format("Rebooting controller '{}' ...", controller->GetName()), 100);

            for (int i = 0; i < 100; i++) {
                ui->UpdateProgress(progressTk, i);
                std::this_thread::sleep_for(std::chrono::milliseconds(20000 / 100));
            }
            ui->EndProgress(progressTk);
        }

        for (const auto& it : outputs) {
            int t = -1;
            if (it->GetType() == OUTPUT_E131) {
                t = 0;
            } else if (it->GetType() == OUTPUT_ARTNET) {
                t = 1;
            }
            request += fmt::format("&u{}={}&s{}={}&c{}={}&t{}={}",
                                   output, it->GetUniverse(),
                                   output, (int)it->GetChannels(),
                                   output, (int)it->GetStartChannel(),
                                   output, t);
            output++;
        }

        request = fmt::format("z={}&a={}", output, (_usingAbsolute ? 0 : 1)) + request;
        std::string response = PutURL("/E131.htm", request);
        return (response != "");
    }
}

bool Falcon::SetOutputs(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui) {
    return SetOutputs(allmodels, outputManager, controller, ui, true);
}

bool Falcon::ValidateBoard(Controller* controller) {
    

    bool valid = true;
    if ((controller->GetModel() == "F16V4" || controller->GetModel() == "F48V4") && _versionnum != 4) {
        // we say it is a V4 but it isnt
        spdlog::error("Controller model is {} but response from controller says it is a V{}", (const char*)controller->GetModel().c_str(), _versionnum);
        valid = false;
    } else if ((controller->GetModel() == "F16V5" || controller->GetModel() == "F48V5" || controller->GetModel() == "F32V5") && _versionnum != 5) {
        // we say it is a V4 but it isnt
        spdlog::error("Controller model is {} but response from controller says it is a V{}", (const char*)controller->GetModel().c_str(), _versionnum);
        valid = false;
    } else if ((controller->GetModel() == "F16V2" || controller->GetModel() == "F16V2R" || controller->GetModel() == "F4V2") && _versionnum != 2) {
        // we say it is a V4 but it isnt
        spdlog::error("Controller model is {} but response from controller says it is a V{}", (const char*)controller->GetModel().c_str(), _versionnum);
        valid = false;
    } else if ((controller->GetModel() == "F16V3" || controller->GetModel() == "F48" || controller->GetModel() == "F4V3") && _versionnum != 3) {
        // we say it is a V4 but it isnt
        spdlog::error("Controller model is {} but response from controller says it is a V{}", (const char*)controller->GetModel().c_str(), _versionnum);
        valid = false;
    }

    return valid;
}

bool Falcon::SetOutputs(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui, bool doProgress) {
    
    // ResetStringOutputs(); // this shouldnt be used normally

    if (!ValidateBoard(controller)) {
        ui->ShowMessage("Falcon Outputs Upload: Board version does not match your controller settings.", "Error");
        return false;
    }

    if (_versionnum == 4 || _versionnum == 5) {
        if (!_v4status.is_object()) {
            ui->ShowMessage("Falcon Outputs Upload: Failed to retrieve current configuration.", "Error");
            return false;
        }
        return V4_SetOutputs(allmodels, outputManager, controller, ui, doProgress);
    }

    UICallbacks::ProgressToken progressTk = UICallbacks::INVALID_PROGRESS;
    if (doProgress) {
        progressTk = ui->BeginProgress("Uploading ...", 100);
    }

    int const defaultBrightness = controller->GetDefaultBrightnessUnderFullControl();
    float const defaultGamma = controller->GetDefaultGammaUnderFullControl();

    spdlog::debug("Falcon Outputs Upload: Uploading to {} Brightness={} Gamma={:.1f}", (const char*)_ip.c_str(), defaultBrightness, defaultGamma);

    if (doProgress) {
        ui->UpdateProgress(progressTk, 0, "Scanning models");
    }
    spdlog::info("Scanning models.");

    std::string check;
    UDController cud(controller, outputManager, allmodels, false);

    auto caps = ControllerCaps::GetControllerConfig(controller);
    bool success = true;

    success = cud.Check(caps, check);

    spdlog::debug(check);

    cud.Dump();

    bool fullcontrol = false;
    int currentStrings = 0;
    int mainPixels = 680;
    int daughter1Pixels = 0;
    int daughter2Pixels = 0;
    int const minuniverse = controller->GetFirstOutput()->GetUniverse();
    bool const absoluteonebased = (controller->GetFirstOutput()->GetType() == OUTPUT_DDP && !dynamic_cast<DDPOutput*>(controller->GetFirstOutput())->IsKeepChannelNumbers());
    int32_t firstchannel = 1;
    if (absoluteonebased) {
        firstchannel = controller->GetFirstOutput()->GetStartChannel();
    }
    int32_t firstchanneloncontroller = firstchannel;
    // this if statement does nothing....
    if (controller->GetFirstOutput()->GetType() == OUTPUT_DDP && dynamic_cast<DDPOutput*>(controller->GetFirstOutput())->IsKeepChannelNumbers()) {
        firstchanneloncontroller = controller->GetFirstOutput()->GetStartChannel();
    } else {
        firstchanneloncontroller = controller->GetFirstOutput()->GetStartChannel();
    }

    if (caps != nullptr) {
        fullcontrol = caps->SupportsFullxLightsControl() && controller->IsFullxLightsControl();
        mainPixels = caps->GetMaxPixelPortChannels() / 3;
    }

    std::vector<FalconString*> stringData;

    if (!fullcontrol) {
        if (doProgress) {
            ui->UpdateProgress(progressTk, 10, "Retrieving string configuration from Falcon.");
        }
        spdlog::info("Retrieving string configuration from Falcon.");

        // get the current config before I start
        std::string const strings = GetURL("/strings.xml");
        if (strings == "") {
            ui->ShowMessage("Error occured trying to upload to Falcon. strings.xml could not be retrieved.", "Error");
            if (doProgress) {
                ui->UpdateProgress(progressTk, 100, "Aborting.");
                ui->EndProgress(progressTk);
            }
            return false;
        }

        pugi::xml_document stringsDoc;
        pugi::xml_parse_result stringsResult = stringsDoc.load_string(strings.c_str());

        if (!stringsResult) {
            ui->ShowMessage("Falcon Outputs Upload: Could not parse Falcon strings.xml.", "Error");
            if (doProgress) {
                ui->UpdateProgress(progressTk, 100, "Aborting.");
                ui->EndProgress(progressTk);
            }
            return false;
        }

        if (doProgress){
            ui->UpdateProgress(progressTk, 40, "Processing current configuration data.");
        }
        spdlog::info("Processing current configuration data.");

        currentStrings = CountStrings(stringsDoc);
        mainPixels = GetMaxPixels();
        daughter1Pixels = 0;
        daughter2Pixels = 0;
        if (SupportsVariableExpansions()) {
            mainPixels = MaxPixels(stringsDoc, 0);
            daughter1Pixels = MaxPixels(stringsDoc, 1);
            daughter2Pixels = MaxPixels(stringsDoc, 2);
        } else {
            if (currentStrings > GetBank1Threshold()) {
                mainPixels = mainPixels / 2;
                daughter1Pixels = mainPixels;
            }
        }

        spdlog::info("Current Falcon configuration split: Main = {}, Expansion1 = {}, Expansion2 = {}, Strings = {}", mainPixels, daughter1Pixels, daughter2Pixels, currentStrings);
        spdlog::info("Maximum string port configured in xLights: {}", cud.GetMaxPixelPort());

        ReadStringData(stringsDoc, stringData, defaultBrightness, defaultGamma);

        spdlog::debug("Downloaded string data.");
        DumpStringData(stringData);
    }

    int const maxPixels = GetMaxPixels();
    int totalPixelPorts = GetDaughter1Threshold();
    if (IsF48() || cud.GetMaxPixelPort() > GetDaughter2Threshold() ||
        currentStrings > GetDaughter2Threshold()) {
        spdlog::info("String port count needs to be {}.", caps->GetMaxPixelPort());
        totalPixelPorts = caps->GetMaxPixelPort();
    } else if (cud.GetMaxPixelPort() > GetDaughter1Threshold() ||
               currentStrings > GetDaughter1Threshold()) {
        spdlog::info("String port count needs to be {}.", GetDaughter2Threshold());
        totalPixelPorts = GetDaughter2Threshold();
    } else {
        spdlog::info("String port count needs to be {}.", GetDaughter1Threshold());
    }
    InitialiseStrings(stringData, totalPixelPorts, minuniverse, defaultBrightness, firstchanneloncontroller, defaultGamma);

    // spdlog::debug("Missing strings added.");
    // DumpStringData(stringData);

    spdlog::info("Falcon pixel split: Main = {}, Expansion1 = {}, Expansion2 = {}", mainPixels, daughter1Pixels, daughter2Pixels);

    if (doProgress) {
        ui->UpdateProgress(progressTk, 50, "Configuring string ports.");
    }
    spdlog::info("Configuring string ports.");

    bool portdone[100];
    memset(&portdone, 0x00, sizeof(portdone)); // all false

    // break it up into virtual strings
    std::vector<FalconString*> newStringData;
    std::vector<FalconString*> toDelete;
    int index = 0;
    for (int pp = 1; pp <= totalPixelPorts; pp++) {
        if (cud.HasPixelPort(pp)) {
            UDControllerPort* port = cud.GetControllerPixelPort(pp);
            spdlog::info("Pixel Port {} Protocol {}.", pp, (const char*)port->GetProtocol().c_str());

            port->CreateVirtualStrings(true);

            FalconString* firstString = nullptr;
            for (const auto& sd : stringData) {
                if (sd->port == pp - 1) {
                    if (firstString == nullptr) {
                        firstString = sd;
                    } else {
                        toDelete.push_back(sd);
                    }
                }
            }
            assert(firstString != nullptr);

            // need to add virtual strings
            bool first = true;
            for (const auto& vs : port->GetVirtualStrings()) {
                FalconString* fs;
                if (first) {
                    fs = firstString;
                    first = false;
                } else {
                    fs = new FalconString(defaultBrightness, defaultGamma);
                }

                // if we have switched smart remotes all settings should reset
                if (firstString->smartRemote != vs->_smartRemote) {
                    firstString = fs;
                }

                // ignore index ... we will fix them up when done
                fs->port = pp - 1;
                fs->index = index++;
                fs->virtualStringIndex = vs->_index;
                fs->protocol = DecodeStringPortProtocol(vs->_protocol);
                fs->universe = vs->_universe;
                if (_usingAbsolute) {
                    fs->startChannel = vs->_startChannel;
                } else {
                    fs->startChannel = vs->_universeStartChannel;
                }
                fs->pixels = INTROUNDUPDIV(vs->Channels(), GetChannelsPerPixel(vs->_protocol));
                fs->description = SafeDescription(vs->_description);
                fs->smartRemote = vs->_smartRemote;
                if (vs->_brightnessSet) {
                    fs->brightness = vs->_brightness;
                } else {
                    fs->brightness = firstString->brightness;
                }
                if (vs->_startNullPixelsSet) {
                    fs->nullPixels = vs->_startNullPixels;
                } else {
                    fs->nullPixels = 0;
                }
                if (vs->_gammaSet) {
                    fs->gamma = vs->_gamma;
                } else {
                    fs->gamma = firstString->gamma;
                }
                if (vs->_colourOrderSet) {
                    fs->colourOrder = vs->_colourOrder;
                } else {
                    fs->colourOrder = firstString->colourOrder;
                }
                if (vs->_reverseSet) {
                    fs->direction = vs->_reverse;
                } else {
                    fs->direction = firstString->direction;
                }
                if (vs->_groupCountSet) {
                    fs->groupCount = std::max(1, vs->_groupCount);
                    fs->pixels *= std::max(1, vs->_groupCount);
                } else {
                    fs->groupCount = 1;
                }
                if (vs->_zigZagSet) {
                    fs->zig = std::max(0, vs->_zigZag);
                } else {
                    fs->zig = 0;
                }
                newStringData.push_back(fs);
            }
        } else {
            int priorSmartRemote = 0;
            for (const auto& sd : stringData) {
                if (sd->port == pp - 1) {
                    sd->index = index++;
                    if (sd->port % 4 != 0 && priorSmartRemote != 0 && sd->smartRemote == 0) {
                        sd->smartRemote = 1;
                    }
                    newStringData.push_back(sd);
                }
                priorSmartRemote = sd->smartRemote;
            }
        }
    }
    stringData = newStringData;

    // delete any read strings we didnt keep
    for (const auto& d : toDelete) {
        delete d;
    }

    // fill in missing smart ports
    {
        int mp = 0;
        for (const auto& sd : stringData) {
            mp = std::max(mp, sd->port);
        }

        int const quads = (mp + 3) / 4;
        for (int i = 0; i < quads; i++) {
            int maxRemote = 0;
            for (int j = 0; j < 4; j++) {
                for (const auto& it : stringData) {
                    if (it->port == i * 4 + j) {
                        if (it->smartRemote != 0) {
                            maxRemote = std::max(maxRemote, it->smartRemote);
                        }
                    }
                }
            }

            if (maxRemote > 0) {
                for (int k = 0; k < 4; k++) {
                    RemoveNonSmartRemote(stringData, i * 4 + k);
                    for (int j = 0; j < maxRemote; j++) {
                        EnsureSmartStringExists(stringData, i * 4 + k, j + 1, minuniverse, defaultBrightness, firstchanneloncontroller, defaultGamma);
                    }
                }
            }
        }

        // Sort strings in the right order
        std::sort(begin(stringData), end(stringData), [](FalconString* a, FalconString* b) {
            return *a > *b;
        });

        // reindex the string data
        int i = 0;
        for (auto& it : stringData) {
            it->index = i++;
        }
    }

    spdlog::debug("Virtual strings created.");
    DumpStringData(stringData);

    spdlog::info("Working out required pixel splits.");
    int maxMain = 0;
    int maxDaughter1 = 0;
    int maxDaughter2 = 0;
    int largestMainPort = -1;
    int largestDaughter1Port = -1;
    int largestDaughter2Port = -1;

    for (auto pp = 0; pp < totalPixelPorts; ++pp) {
        int const pixels = GetPixelCount(stringData, pp);
        if (pp < GetBank1Threshold()) {
            if (pixels > maxMain) {
                maxMain = pixels;
                largestMainPort = pp + 1;
            }
        } else if (pp < GetDaughter2Threshold()) {
            if (pixels > maxDaughter1) {
                maxDaughter1 = pixels;
                largestDaughter1Port = pp + 1;
            }
        } else {
            if (pixels > maxDaughter2) {
                maxDaughter2 = pixels;
                largestDaughter2Port = pp + 1;
            }
        }
    }

    int const maxPort = GetMaxPixelPort(stringData);

    if (!SupportsVariableExpansions()) {
        // minimum of main is 1
        if (maxMain == 0) {
            maxMain = 1;
        }

        if (maxDaughter1 > 0) {
            if (maxMain > maxPixels / 2 || maxDaughter1 > maxPixels / 2) {
                ui->ShowMessage(fmt::format("Falcon Outputs Upload: {} V2 Controller only supports 340/340 pixel split with expansion board. ({}/{})",
                                       _ip, maxMain, maxDaughter1), "Error");
                success = false;
            }

            maxMain = maxPixels / 2;
            maxDaughter1 = maxPixels / 2;

            if (maxDaughter2 > 0) {
                ui->ShowMessage(fmt::format("Falcon Outputs Upload: {} V2 Controller only supports one expansion board.",
                                       _ip), "Error");
                success = false;
                maxDaughter2 = 0;
            }
        }

        spdlog::info("Falcon pixel fixed split: Main = {}, Expansion1 = {}", maxMain, maxDaughter1);
    } else {
        if (maxMain == 0) {
            maxMain = 1;
        }

        if (maxPort > GetDaughter2Threshold() && maxDaughter2 == 0) {
            maxDaughter2 = 1;
        }

        if (maxPort > GetBank1Threshold() && maxDaughter1 == 0) {
            maxDaughter1 = 1;
        }

        if (IsF4() && IsV3()) {
            // v3 supports 1024 on all outputs
            maxMain = maxPixels;
            maxDaughter1 = 0;
            maxDaughter2 = 0;
        }

        spdlog::info("Falcon pixel required split: Main = {}, Expansion1 = {}, Expansion2 = {}", maxMain, maxDaughter1, maxDaughter2);

        if (maxMain + maxDaughter1 + maxDaughter2 > maxPixels) {
            success = false;
            check += "ERROR: Total pixels exceeded maximum allowed on a pixel port: " + std::to_string(maxPixels) + "\n";
            if (largestDaughter2Port >= 0) {
                check += fmt::format("       Bank 1 Port {}={}, Bank 2 Port {}={}, Bank 3 Port {}={}\n", largestMainPort, maxMain, largestDaughter1Port, maxDaughter1, largestDaughter2Port, maxDaughter2);
            } else if (largestDaughter1Port >= 0) {
                check += fmt::format("       Bank 1 Port {}={}, Bank 2 Port {}={}\n", largestMainPort, maxMain, largestDaughter1Port, maxDaughter1);
            } else {
                check += fmt::format("       Bank 1 Port {}={}\n", largestMainPort, maxMain);
            }

            spdlog::warn("ERROR: Total pixels exceeded maximum allowed on a pixel port: {}", maxPixels);

            if (_modelnum == 48) {
                check += "Trying to disable unused banks on the F48.\n";
                spdlog::debug("Trying to disable unused banks on the F48.");
                // if it looks like we arent using the last 16 ports and everything is still set to the default
                if (cud.GetMaxPixelPort() <= 16 && maxDaughter1 == 50 && maxDaughter2 == 50) {
                    int const left = maxPixels - maxMain;
                    maxDaughter1 = left / 2;
                    maxDaughter1 = std::max(1, maxDaughter1);
                    maxDaughter2 = left - maxDaughter1;
                    maxDaughter2 = std::max(1, maxDaughter2);
                    success = true;
                    if (maxMain + maxDaughter1 + maxDaughter2 > maxPixels) {
                        success = false;
                        check += "ERROR: It looked like you were only using the first 16 outputs but even accounting for that there are too many pixels on this port.\n";
                        spdlog::error("It looked like you were only using the first 16 outputs but even accounting for that there are too many pixels on this port.");
                    }
                } else if (cud.GetMaxPixelPort() <= 32 && maxDaughter2 == 50) {
                    maxDaughter2 = maxPixels - maxMain - maxDaughter1;
                    maxDaughter2 = std::max(1, maxDaughter2);
                    success = true;
                    if (maxMain + maxDaughter1 + maxDaughter2 > maxPixels) {
                        success = false;
                        check += "ERROR: It looked like you were only using the first 32 outputs but even accounting for that there are too many pixels on this port.\n";
                        spdlog::error("It looked like you were only using the first 32 outputs but even accounting for that there are too many pixels on this port.");
                    }
                } else {
                    check += "ERROR: Unable to adjust banks. Resetting your controller to its defaults may help.\n";
                    spdlog::error("    Unable to adjust banks. Resetting your controller to its defaults may help.");
                }
            }
        }

        if (maxMain + maxDaughter1 + maxDaughter2 < maxPixels) {
            if (maxDaughter2 != 0) {
                maxDaughter2 = maxPixels - maxMain - maxDaughter1;
            } else if (maxDaughter1 != 0) {
                maxDaughter1 = maxPixels - maxMain;
            } else {
                maxMain = maxPixels;
            }
            spdlog::info("Falcon pixel split adjusted to add up to {}: Main = {}, Expansion1 = {}, Expansion2 = {}", maxPixels, maxMain, maxDaughter1, maxDaughter2);
        }
    }

    if (success && cud.GetMaxPixelPort() > 0) {
        for (int i = 1; i <= cud.GetMaxPixelPort(); i += 4) {
            bool smartRemoteFound = false;
            bool nonSmartRemoteFound = false;
            for (int j = 0; j < 4; j++) {
                if (cud.GetControllerPixelPort(i + j)->AtLeastOneModelIsUsingSmartRemote()) {
                    smartRemoteFound = true;
                }
                if (cud.GetControllerPixelPort(i + j)->AtLeastOneModelIsNotUsingSmartRemote()) {
                    nonSmartRemoteFound = true;
                }
            }

            if (smartRemoteFound && nonSmartRemoteFound) {
                success = false;
                check += fmt::format("ERROR: Ports {}-{} have a mix of models using smart and non-smart remotes. This is not supported.\n", i, i + 3);
                spdlog::error("Ports {}-{} have a mix of models using smart and non-smart remotes. This is not supported.", i, i + 3);
            }
        }
    }

    if (success && stringData.size() > 0) {
        if (doProgress) {
            ui->UpdateProgress(progressTk, 60, "Uploading string ports.");
        }

        if (check != "") {
            ui->ShowMessage("Upload warnings:\n" + check, "Warning");
            check = ""; // to suppress double display
        }

        if (absoluteonebased) {
            spdlog::info("Applying one based adjustment, Subtracting = {}", firstchannel - 1);
            for (auto& it : stringData) {
                if (it->startChannel >= firstchannel - 1) {
                    it->startChannel -= (firstchannel - 1);
                }
            }
        }

        spdlog::info("Uploading string ports.");
        UploadStringPorts(stringData, maxMain, maxDaughter1, maxDaughter2, minuniverse, defaultBrightness, firstchanneloncontroller, defaultGamma);
    } else {
        if (stringData.size() > 0 && caps->GetMaxPixelPort() > 0 && UDController::IsError(check)) {
            ui->ShowMessage("Not uploaded due to errors.\n" + check, "Error");
            check = "";
        }
    }

    // delete all our string data
    while (stringData.size() > 0) {
        delete stringData.back();
        stringData.pop_back();
    }

    if (success && cud.GetMaxSerialPort() > 0) {
        if (doProgress) {
            ui->UpdateProgress(progressTk, 90, "Uploading serial ports.");
        }

        if (check != "") {
            ui->ShowMessage("Upload warnings:\n" + check, "Warning");
        }

        bool sendSerial = false;

        std::string uri = "a=";
        if (_usingAbsolute) {
            uri += "0";
        } else {
            uri += "1";
        }
        uri += "&btnSave=Save";

        for (int sp = 1; sp <= cud.GetMaxSerialPort(); sp++) {
            if (cud.HasSerialPort(sp)) {
                sendSerial = true;
                UDControllerPort* port = cud.GetControllerSerialPort(sp);
                int sc = port->GetStartChannel();

                if (absoluteonebased) {
                    spdlog::info("Applying one based adjustment, Subtracting = {}", firstchannel - 1);
                    sc = port->GetStartChannel() - (firstchannel - 1);
                }

                spdlog::info("Serial Port {} Protocol {} Start Channel {}.", sp, (const char*)port->GetProtocol().c_str(), sc);

                const std::string scError = CheckSerialStartChannel(caps ? caps->GetMaxDDPChannels() : 0,
                                                                    controller->GetFirstOutput()->GetType() == OUTPUT_DDP, sp, sc);
                if (!scError.empty()) {
                    check += scError;
                    success = false;
                }

                uri += "&";
                uri += GetSerialOutputURI(caps, port->GetPort(), outputManager, DecodeSerialOutputProtocol(port->GetProtocol()), sc, ui);
            }
        }

        if (sendSerial && success) {
            PutURL("/SerialOutputs.htm", uri);
        }
    } else {
        if (caps->GetMaxSerialPort() > 0 && UDController::IsError(check)) {
            ui->ShowMessage("Not uploaded due to errors.\n" + check, "Error");
            check = "";
        }
    }

    if (!success && check != "") {
        ui->ShowMessage("Not uploaded due to errors.\n" + check, "Error");
        check = "";
    }

    if (doProgress) {
        ui->UpdateProgress(progressTk, 100, "Done.");
        ui->EndProgress(progressTk);
    }
    spdlog::info("Falcon upload done.");

    return success;
}
#endif
#pragma endregion

namespace {

class FalconReader : public ControllerReader {
public:
    using ControllerReader::ControllerReader;

    bool ReadConfig(const ControllerRequests& requests, ControllerReadback& res) const override {
        std::string response;
        pugi::xml_document status;
        if (requests.Request("GET", "/status.xml", "", response) != 200 || !status.load_string(response.c_str())) {
            return false;
        }
        const pugi::xml_node root = status.document_element();
        if (std::strtol(root.child("p").text().as_string("0"), nullptr, 10) >= 128) {
            return ReadV4(requests, res);
        }

        pugi::xml_document strings;
        if (requests.Request("GET", "/strings.xml", "", response) != 200 || !strings.load_string(response.c_str())) {
            return false;
        }
        std::string text;
        DescribeXML(strings.document_element(), Target().ownsBrightness ? std::set<std::string>() : std::set<std::string>{ "b", "ga" }, text);
        res.reported.output = HashConfigText(text);
        res.reported.shared = HashConfigText(fmt::format("{}|{}", root.child("m").text().as_string(), root.child("a").text().as_string()));
        return true;
    }

private:
    static constexpr int MAX_BATCHES = 200;

    // V4 and V5 answer a query in batches
    static bool Query(const ControllerRequests& requests, const std::string& what, const std::function<bool(const nlohmann::json&)>& onBatch) {
        for (int batch = 0; batch < MAX_BATCHES; batch++) {
            std::string response;
            const std::string query = fmt::format("{{\"T\":\"Q\",\"M\":\"{}\",\"B\":{},\"E\":0,\"I\":0,\"P\":{{}}}}", what, batch);
            if (requests.Request("POST", "/api", query, response) != 200) {
                return false;
            }
            nlohmann::json json = nlohmann::json::parse(response, nullptr, false);
            if (json.is_discarded()) {
                // names may hold characters that are not UTF-8
                std::replace_if(response.begin(), response.end(), [](char c) { return static_cast<unsigned char>(c) > 127; }, '?');
                json = nlohmann::json::parse(response, nullptr, false);
            }
            if (!json.is_object() || json.value("R", nlohmann::json()) != 200 || !json.contains("P") || !onBatch(json["P"])) {
                return false;
            }
            if (json.value("F", nlohmann::json()) == 1) {
                return true;
            }
        }
        return false;
    }

    bool ReadV4(const ControllerRequests& requests, ControllerReadback& res) const {
        nlohmann::json status = nlohmann::json::object();
        if (!Query(requests, "ST", [&](const nlohmann::json& p) {
                if (p.is_object()) status.update(p);
                return p.is_object();
            })) {
            return false;
        }
        auto readList = [&](const char* what, nlohmann::json& list) {
            list = nlohmann::json::array();
            return Query(requests, what, [&](const nlohmann::json& p) {
                if (!p.is_object() || !p.contains("A") || !p["A"].is_array()) {
                    return false;
                }
                list.insert(list.end(), p["A"].begin(), p["A"].end());
                return true;
            });
        };
        nlohmann::json inputs;
        nlohmann::json strings;
        if (!readList("IN", inputs) || !readList("SP", strings)) {
            return false;
        }
        for (auto& s : strings) {
            s = Pick(s, { "p", "s", "r", "u", "nm", "bl", "g", "b", "z", "ne", "ns", "o", "v", "gp", "n", "l", "sc" });
        }
        if (!Target().ownsBrightness) {
            RemoveKeys(strings, { "b", "g" });
        }
        res.reported.input = HashConfigText(Dump(inputs));
        // board mode, then the serial port
        res.reported.output = HashConfigText(Dump(strings) + Dump(Pick(status, { "B", "sm", "su", "ssc", "sr" })));
        // operating mode, its start channel and the addressing
        res.reported.shared = HashConfigText(Dump(Pick(status, { "O", "ps", "A" })));
        return true;
    }

    static void DescribeXML(const pugi::xml_node& node, const std::set<std::string>& ignore, std::string& text) {
        text += node.name();
        for (const auto& a : node.attributes()) {
            if (ignore.find(a.name()) == ignore.end()) {
                text += fmt::format("|{}={}", a.name(), a.value());
            }
        }
        text += '\n';
        for (const auto& child : node.children()) {
            if (child.type() == pugi::node_element) {
                DescribeXML(child, ignore, text);
            }
        }
    }
};

} // namespace

std::unique_ptr<ControllerReader> Falcon::CreateReader(const ControllerReaderTarget& target) {
    return std::make_unique<FalconReader>(target);
}
