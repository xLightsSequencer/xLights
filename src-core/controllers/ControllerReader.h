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

#include "ControllerReadback.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <initializer_list>
#include <set>
#include <string>

struct ControllerReaderTarget {
    std::string host; // asked over HTTP, the proxy when there is one
    std::string pathPrefix;
    bool ownsBrightness = false; // otherwise brightness and gamma set on the controller are kept by an upload
};

// Requests to one controller, with a short timeout. They fail at once when cancelled.
class ControllerRequests {
public:
    explicit ControllerRequests(const ControllerReaderTarget& target, const std::atomic<bool>* cancel = nullptr) :
        _target(target), _cancel(cancel) {}

    // The HTTP response code, 0 for no answer
    int Request(const std::string& method, const std::string& url, const std::string& body, std::string& response) const;
    bool GetJSON(const std::string& url, nlohmann::json& json) const;

private:
    const ControllerReaderTarget& _target;
    const std::atomic<bool>* _cancel;
};

// Reads the settings an upload sends back from a controller. Each vendor's is in the file
// of its BaseController, which can't do this itself: creating one asks the controller, and
// this is used off the main thread. Holds no state, so it can be shared between threads.
class ControllerReader {
public:
    explicit ControllerReader(const ControllerReaderTarget& target) :
        _target(target) {}
    virtual ~ControllerReader() = default;

    [[nodiscard]] const ControllerReaderTarget& Target() const { return _target; }

    // These block on the network
    [[nodiscard]] ControllerReadback Read(const std::atomic<bool>* cancel = nullptr) const;
    virtual bool StoreRecord(const ControllerUploadRecord& record) const { return false; }

    // The upload record can be saved on the controller
    [[nodiscard]] virtual bool KeepsRecord() const { return false; }

protected:
    // False unless everything was read
    virtual bool ReadConfig(const ControllerRequests& requests, ControllerReadback& res) const = 0;

    static std::string Dump(const nlohmann::json& json);
    static nlohmann::json Pick(const nlohmann::json& json, std::initializer_list<const char*> keys);
    static nlohmann::json Child(const nlohmann::json& json, std::initializer_list<const char*> path);
    static void RemoveKeys(nlohmann::json& json, const std::set<std::string>& keys);
    // A controller may save a number as a string, or with other decimals, once it restarts
    static nlohmann::json NormaliseNumbers(const nlohmann::json& json);

private:
    const ControllerReaderTarget _target;
};
