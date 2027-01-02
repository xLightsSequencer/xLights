/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ControllerReader.h"

#include "../utils/CurlManager.h"

#include <spdlog/fmt/fmt.h>

#include <cstdlib>
#include <utility>

namespace {
constexpr int REQUEST_TIMEOUT_SECS = 5;
}

int ControllerRequests::Request(const std::string& method, const std::string& url, const std::string& body, std::string& response) const {
    response.clear();
    if (_cancel != nullptr && *_cancel) {
        return 0;
    }
    int rc = 0;
    CurlManager::SyncRequestOptions options;
    options.method = method;
    options.body = body;
    if (!body.empty()) {
        options.contentType = "application/json";
    }
    options.timeoutSeconds = REQUEST_TIMEOUT_SECS;
    options.responseCode = &rc;
    options.quiet = true;
    std::string error;
    options.error = &error;
    response = CurlManager::INSTANCE.doRequest("http://" + _target.host + _target.pathPrefix + url, options);
    return error.empty() ? rc : 0;
}

bool ControllerRequests::GetJSON(const std::string& url, nlohmann::json& json) const {
    std::string response;
    if (Request("GET", url, "", response) != 200) {
        return false;
    }
    json = nlohmann::json::parse(response, nullptr, false);
    return !json.is_discarded();
}

ControllerReadback ControllerReader::Read(const std::atomic<bool>* cancel) const {
    ControllerReadback res;
    res.ok = ReadConfig(ControllerRequests(_target, cancel), res);
    return res.ok ? res : ControllerReadback();
}

std::string ControllerReader::Dump(const nlohmann::json& json) {
    return json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

nlohmann::json ControllerReader::Pick(const nlohmann::json& json, std::initializer_list<const char*> keys) {
    nlohmann::json res = nlohmann::json::object();
    if (json.is_object()) {
        for (const char* key : keys) {
            if (auto it = json.find(key); it != json.end()) {
                res[key] = *it;
            }
        }
    }
    return res;
}

nlohmann::json ControllerReader::Child(const nlohmann::json& json, std::initializer_list<const char*> path) {
    nlohmann::json res = json;
    for (const char* key : path) {
        if (!res.is_object() || !res.contains(key)) {
            return nlohmann::json();
        }
        nlohmann::json next = res[key];
        res = std::move(next);
    }
    return res;
}

void ControllerReader::RemoveKeys(nlohmann::json& json, const std::set<std::string>& keys) {
    if (json.is_object()) {
        for (const auto& key : keys) {
            json.erase(key);
        }
    }
    if (json.is_structured()) {
        for (auto& child : json) {
            RemoveKeys(child, keys);
        }
    }
}

nlohmann::json ControllerReader::NormaliseNumbers(const nlohmann::json& json) {
    if (json.is_structured()) {
        nlohmann::json res = json;
        for (auto& child : res) {
            child = NormaliseNumbers(nlohmann::json(child));
        }
        return res;
    }
    if (json.is_number()) {
        return fmt::format("{:.2f}", json.get<double>());
    }
    if (json.is_string()) {
        const std::string text = json.get<std::string>();
        char* end = nullptr;
        const double value = std::strtod(text.c_str(), &end);
        if (!text.empty() && end == text.c_str() + text.size()) {
            return fmt::format("{:.2f}", value);
        }
    }
    return json;
}
