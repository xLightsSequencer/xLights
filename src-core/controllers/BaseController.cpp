
/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BaseController.h"
#include "ControllerCaps.h"
#include "ControllerReader.h"
#include "../outputs/OutputManager.h"
#include "../models/ModelManager.h"
#include "../outputs/ControllerEthernet.h"

#include <curl/curl.h>

#ifdef _WIN32
#include "../utils/CurlManager.h"
#endif

#include <log.h>

#include "BaseController.h"
#include "Falcon.h"
#include "FPP.h"
#include "AlphaPix.h"
#include "HinksPix.h"
#include "J1Sys.h"
#include "Pixlite16.h"
#include "ESPixelStick.h"
#include "SanDevices.h"
#include "Minleon.h"
#include "WLED.h"
#include "ILightThat.h"
#include "Experience.h"
#include "PowerDMX.h"
#include "utils/CurlManager.h"

#pragma region Constructors and Destructors
BaseController::BaseController(const std::string& ip, const std::string &proxy) : _fppProxy(proxy), _ip(ip), _baseUrl("") {
    if (!_fppProxy.empty()) {
        _baseUrl = "/proxy/" + _ip;
    }
}

#ifndef DISCOVERYONLY
BaseController *BaseController::CreateBaseController(Controller *controller, const std::string &ipOrig) {
    
    std::string ip = ipOrig;
    ControllerCaps *caps = controller->GetControllerCaps();
    if (!caps) {
        spdlog::error("Unable to get controller capabilities.");
        return nullptr;
    }
    std::string vendor = controller->GetVendor();
    BaseController* bc = nullptr;

    if (ipOrig == "") {
        ip = controller->GetResolvedIP();
        if (ip == "MULTICAST") {
            spdlog::error("Unable to upload to a multicast controller.");
            return nullptr;
        }
    }
    auto proxy = controller->GetFPPProxy();
    std::string flip = "";
    auto* ethController = dynamic_cast<ControllerEthernet*>(controller);
    if (ethController != nullptr && ethController->GetOutputCount() > 0) {
        flip = ethController->GetFirstOutput()->GetForceLocalIPToUse();
    }
    
    std::string driver = caps->GetConfigDriver();
    if (driver == "Falcon") {
        bc = new Falcon(ip, proxy);
    } else if (driver == "PixLite16") {
        bc = new Pixlite16(ip);
    } else if (driver == "ESPixelStick") {
        bc = new ESPixelStick(ip, proxy);
    } else if (driver == "J1Sys") {
        bc = new J1Sys(ip, proxy);
    } else if (driver == "SanDevices") {
        bc = new SanDevices(ip, proxy);
    } else if (driver == "HinksPix") {
        bc = new HinksPix(ip, proxy);
    } else if (driver == "AlphaPix") {
        bc = new AlphaPix(ip, proxy);
    } else if (driver == "FPP") {
        bc = new FPP(ip, proxy, caps->GetModel());
    } else if (driver == "Minleon") {
        bc = new Minleon(ip, proxy, flip);
    } else if (driver == "Experience") {
        bc = new Experience(ip, proxy);
    } else if (driver == "WLED") {
        bc = new WLED(ip, proxy);
    } else if (driver == "ILightThat") {
        bc = new ILightThat(ip, proxy);
    } else if (driver == "PowerDMX") {
        bc = new PowerDMX(ip, proxy);
    } else {
        spdlog::warn("Vendor not recognized ... assuming it is a FPP based vendor : {}.", (const char*)vendor.c_str());
        bc = new FPP(ip, proxy, caps->GetModel());
    }
    return bc;
}

std::unique_ptr<ControllerReader> BaseController::CreateReader(const Controller* controller, const ControllerCaps* caps, const std::string& ip) {
    const auto* eth = dynamic_cast<const ControllerEthernet*>(controller);
    if (eth == nullptr || caps == nullptr || !caps->SupportsUpload()) {
        return nullptr;
    }
    const std::string address = ip.empty() ? eth->GetResolvedIP() : ip;
    if (address.empty() || address == "MULTICAST") {
        return nullptr;
    }
    ControllerReaderTarget target;
    target.ownsBrightness = caps->SupportsFullxLightsControl() && eth->IsFullxLightsControl();
    const std::string proxy = eth->GetFPPProxy();
    target.host = proxy.empty() ? address : proxy;
    if (!proxy.empty()) {
        target.pathPrefix = "/proxy/" + address;
    }

    const std::string driver = caps->GetConfigDriver();
    if (driver == "Falcon") {
        return Falcon::CreateReader(target);
    } else if (driver == "ESPixelStick") {
        return ESPixelStick::CreateReader(target);
    } else if (driver == "Experience") {
        return Experience::CreateReader(target);
    } else if (driver == "WLED") {
        // an upload leaves the universe and port alone for DDP
        return WLED::CreateReader(target, eth->GetProtocol() != OUTPUT_DDP);
    } else if (driver == "ILightThat") {
        return ILightThat::CreateReader(target);
    } else if (driver == "FPP" || driver.empty()) { // as in CreateBaseController()
        const std::string stringOutputs = caps->GetCustomPropertyByPath("fppStringFileName");
        return FPP::CreateReader(target, stringOutputs.empty() ? "co-bbbStrings" : stringOutputs);
    }
    return nullptr;
}
#endif

#pragma endregion

#pragma region Protected Functions
std::string BaseController::GetURL(const std::string& url, const std::string& username, const std::string& password) const{
  
    std::string const baseIP = _fppProxy.empty() ? _ip : _fppProxy;
    auto furl = std::string("http://" + baseIP + _baseUrl + url);
    if (!username.empty()) {
        CurlManager::INSTANCE.setHostUsernamePassword(baseIP, username, password);
    }
    if (needsHTTP_0_9() && _fppProxy.empty()) {
        CurlManager::INSTANCE.setHostAllowHTTP_0_9(baseIP, true);
    }
    int rc = 0;
    std::string res = CurlManager::INSTANCE.doGet(furl, rc);
    if (rc == 0 && !needsHTTP_0_9()) {
        spdlog::error("Failure to access {}: {}.", (const char*)furl.c_str(), res.c_str());
        return "";
    }
    return res;
}

std::string BaseController::PutURL(const std::string& url, const std::string& request, const std::string& username, const std::string& password, const std::string& contentType) const
{
    std::string const baseIP = _fppProxy.empty() ? _ip : _fppProxy;
    try {
        spdlog::debug("Making request to Controller '{}'.", (const char*)url.c_str());
        spdlog::debug("    With data '{}'.", (const char*)request.c_str());
    } catch (...) {
        spdlog::debug("Making request to Controller (logging failed - invalid encoding)");
    }
    
    auto furl = std::string("http://" + baseIP + _baseUrl + url);
    if (!username.empty()) {
        CurlManager::INSTANCE.setHostUsernamePassword(baseIP, username, password);
    }
    if (needsHTTP_0_9() && _fppProxy.empty()) {
        CurlManager::INSTANCE.setHostAllowHTTP_0_9(baseIP, true);
    }
    int rc = 0;
    std::string res = CurlManager::INSTANCE.doPost(furl, contentType, request, rc);
    if (rc == 0 && !needsHTTP_0_9()) {
        spdlog::error("Failure to post to {}: {}.", (const char*)furl.c_str(), res.c_str());
        try {
            spdlog::error("    Content-Type '{}'.", contentType.c_str());
            spdlog::error("    With data '{}'.", (const char*)request.c_str());
        } catch (...) {
            spdlog::error("    Failed to log request data - invalid encoding.");
        }
        return "";
    }
    return res;
}
#pragma endregion
