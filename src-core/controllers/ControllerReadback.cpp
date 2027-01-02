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

#include "ControllerCaps.h"
#include "ControllerConfigHash.h"
#include "../outputs/Controller.h"
#include "../outputs/ControllerEthernet.h"
#include "../utils/CurlManager.h"

#include <nlohmann/json.hpp>
#include <pugixml.hpp>
#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <cstdlib>
#include <set>
#include <utility>

#include <log.h>

namespace {

constexpr const char* RECORD_URL = "/api/configfile/xlights-upload.json";
constexpr int REQUEST_TIMEOUT_SECS = 5;
constexpr int MAX_FALCON_BATCHES = 200;

class Reader {
public:
    Reader(const ControllerReadbackTarget& target, const std::atomic<bool>* cancel) :
        _target(target), _cancel(cancel) {}

    // The HTTP response code, 0 for no answer
    int Request(const std::string& method, const std::string& url, const std::string& body, std::string& response) const {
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

    bool GetJSON(const std::string& url, nlohmann::json& json) const {
        std::string response;
        if (Request("GET", url, "", response) != 200) {
            return false;
        }
        json = nlohmann::json::parse(response, nullptr, false);
        return !json.is_discarded();
    }

private:
    const ControllerReadbackTarget& _target;
    const std::atomic<bool>* _cancel;
};

std::string Dump(const nlohmann::json& json) {
    return json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string GetString(const nlohmann::json& json, const char* key) {
    auto it = json.find(key);
    return it != json.end() && it->is_string() ? it->get<std::string>() : std::string();
}

nlohmann::json Pick(const nlohmann::json& json, std::initializer_list<const char*> keys) {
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

nlohmann::json Child(const nlohmann::json& json, std::initializer_list<const char*> path) {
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

void RemoveKeys(nlohmann::json& json, const std::set<std::string>& keys) {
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

// A controller may save a number as a string, or with other decimals, once it restarts
nlohmann::json NormaliseNumbers(const nlohmann::json& json) {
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

bool ReadFPP(const Reader& reader, const ControllerReadbackTarget& target, ControllerReadback& res) {
    // A file that was never saved is missing on some versions and empty on others
    auto describe = [&](const std::string& url, std::string& text) {
        std::string response;
        const int rc = reader.Request("GET", url, "", response);
        if (rc == 404) {
            return true;
        }
        if (rc != 200) {
            return false;
        }
        nlohmann::json json = nlohmann::json::parse(response, nullptr, false);
        if (json.is_discarded()) {
            return response.empty();
        }
        if (!target.ownsBrightness) {
            RemoveKeys(json, { "brightness", "gamma" });
        }
        if (json.is_structured() && !json.empty()) {
            text += url + "|" + Dump(json) + "\n";
        }
        return true;
    };

    std::string input;
    std::string output;
    if (!describe("/api/configfile/ci-universes.json", input)) {
        return false;
    }
    for (const std::string& url : { "/api/channel/output/" + target.stringOutputs, std::string("/api/channel/output/channelOutputsJSON"),
                                    std::string("/api/configfile/co-other.json"), std::string("/api/configfile/co-pwm.json") }) {
        if (!describe(url, output)) {
            return false;
        }
    }
    res.reported.input = HashConfigText(input);
    res.reported.output = HashConfigText(output);

    std::string response;
    const int rc = reader.Request("GET", RECORD_URL, "", response);
    if (rc != 200 && rc != 404) {
        return false;
    }
    if (rc == 200) {
        const nlohmann::json json = nlohmann::json::parse(response, nullptr, false);
        if (json.is_object()) {
            res.record.input = GetString(json, "input");
            res.record.output = GetString(json, "output");
            res.record.reported.input = GetString(json, "reportedInput");
            res.record.reported.output = GetString(json, "reportedOutput");
        }
    }
    return true;
}

bool ReadWLED(const Reader& reader, const ControllerReadbackTarget& target, ControllerReadback& res) {
    nlohmann::json cfg;
    if (!reader.GetJSON("/json/cfg", cfg)) {
        return false;
    }
    const nlohmann::json strings = Child(cfg, { "hw", "led", "ins" });
    if (!strings.is_array()) {
        return false; // the settings are locked with a PIN
    }
    nlohmann::json outputs = nlohmann::json::array();
    for (const auto& s : strings) {
        outputs.push_back(Pick(s, { "start", "len", "pin", "type", "order", "rev", "skip", "ref" }));
    }
    nlohmann::json all;
    all["outputs"] = outputs;
    const nlohmann::json live = Child(cfg, { "if", "live" });
    all["live"] = Pick(live, { "en" });
    if (target.ownsLiveInput) {
        all["live"] = Pick(live, { "en", "port", "mc" });
        all["dmx"] = Pick(Child(live, { "dmx" }), { "uni", "addr" });
    }
    if (target.ownsBrightness) {
        all["light"] = Pick(Child(cfg, { "light" }), { "scale-bri" });
    }
    res.reported.output = HashConfigText(Dump(all));
    return true;
}

// Falcon V4/V5 answer a query in batches
bool QueryFalcon(const Reader& reader, const std::string& what, const std::function<bool(const nlohmann::json&)>& onBatch) {
    for (int batch = 0; batch < MAX_FALCON_BATCHES; batch++) {
        std::string response;
        const std::string query = fmt::format("{{\"T\":\"Q\",\"M\":\"{}\",\"B\":{},\"E\":0,\"I\":0,\"P\":{{}}}}", what, batch);
        if (reader.Request("POST", "/api", query, response) != 200) {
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

bool ReadFalconV4(const Reader& reader, const ControllerReadbackTarget& target, ControllerReadback& res) {
    nlohmann::json status = nlohmann::json::object();
    if (!QueryFalcon(reader, "ST", [&](const nlohmann::json& p) {
            if (p.is_object()) status.update(p);
            return p.is_object();
        })) {
        return false;
    }
    auto readList = [&](const char* what, nlohmann::json& list) {
        list = nlohmann::json::array();
        return QueryFalcon(reader, what, [&](const nlohmann::json& p) {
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
    if (!target.ownsBrightness) {
        RemoveKeys(strings, { "b", "g" });
    }
    res.reported.input = HashConfigText(Dump(inputs));
    // board mode, then the serial port
    res.reported.output = HashConfigText(Dump(strings) + Dump(Pick(status, { "B", "sm", "su", "ssc", "sr" })));
    // operating mode, its start channel and the addressing
    res.reported.shared = HashConfigText(Dump(Pick(status, { "O", "ps", "A" })));
    return true;
}

void DescribeXML(const pugi::xml_node& node, const std::set<std::string>& ignore, std::string& text) {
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

bool ReadFalcon(const Reader& reader, const ControllerReadbackTarget& target, ControllerReadback& res) {
    std::string response;
    pugi::xml_document status;
    if (reader.Request("GET", "/status.xml", "", response) != 200 || !status.load_string(response.c_str())) {
        return false;
    }
    const pugi::xml_node root = status.document_element();
    if (std::strtol(root.child("p").text().as_string("0"), nullptr, 10) >= 128) {
        return ReadFalconV4(reader, target, res);
    }

    pugi::xml_document strings;
    if (reader.Request("GET", "/strings.xml", "", response) != 200 || !strings.load_string(response.c_str())) {
        return false;
    }
    std::string text;
    DescribeXML(strings.document_element(), target.ownsBrightness ? std::set<std::string>() : std::set<std::string>{ "b", "ga" }, text);
    res.reported.output = HashConfigText(text);
    res.reported.shared = HashConfigText(fmt::format("{}|{}", root.child("m").text().as_string(), root.child("a").text().as_string()));
    return true;
}

bool ReadGenius(const Reader& reader, ControllerReadback& res) {
    nlohmann::json cfg;
    if (!reader.GetJSON("/api/config", cfg) || !cfg.is_object() || !cfg.contains("outputs") || !cfg["outputs"].is_array()) {
        return false;
    }
    nlohmann::json all = Pick(cfg, { "inputs", "outputs", "long_range_ports" });
    RemoveKeys(all["outputs"], { "power_enabled" }); // may be switched off by a fuse
    all["system"] = Pick(Child(cfg, { "system" }), { "friendly_name", "auto_chain_all_outputs", "start_channel", "operating_mode" });
    res.reported.output = HashConfigText(Dump(NormaliseNumbers(all)));
    return true;
}

// The settings of each channel's chosen protocol. The others are kept in the file too.
bool PickESPixelStickChannels(const nlohmann::json& channels, nlohmann::json& res) {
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

// V4 firmware. Older ones have no such files.
bool ReadESPixelStick(const Reader& reader, const ControllerReadbackTarget& target, ControllerReadback& res) {
    nlohmann::json input;
    nlohmann::json output;
    if (!reader.GetJSON("/conf/input_config.json", input) || !reader.GetJSON("/conf/output_config.json", output)) {
        return false;
    }
    nlohmann::json inputs;
    nlohmann::json outputs;
    if (!PickESPixelStickChannels(Child(input, { "input_config", "channels" }), inputs) ||
        !PickESPixelStickChannels(Child(output, { "output_config", "channels" }), outputs) || !inputs.contains("0")) {
        return false;
    }
    // The second input channel isn't xLights'
    nlohmann::json first = inputs["0"];
    first["settings"] = Pick(Child(first, { "settings" }), { "type", "universe", "universe_limit" });
    if (!target.ownsBrightness) {
        RemoveKeys(outputs, { "brightness", "gamma" });
    }
    res.reported.input = HashConfigText(Dump(NormaliseNumbers(first)));
    res.reported.output = HashConfigText(Dump(NormaliseNumbers(outputs)));
    return true;
}

bool ReadILightThat(const Reader& reader, ControllerReadback& res) {
    nlohmann::json cfg;
    if (!reader.GetJSON("/settings", cfg) || !cfg.is_object() || !cfg.contains("ports") || !cfg["ports"].is_array()) {
        return false;
    }
    nlohmann::json all = Pick(cfg, { "start_address", "start_universe", "channels_per_universe", "ports" });
    for (auto& port : all["ports"]) {
        nlohmann::json picked = Pick(port, { "num_pixels", "port_type", "models" });
        if (picked.contains("models") && picked["models"].is_array()) {
            for (auto& model : picked["models"]) {
                model = Pick(model, { "name", "brightness", "gamma", "start_channel", "num_channels", "colour_order", "grouping", "start_null_channels", "end_null_channels", "zigzag" });
            }
        }
        port = picked;
    }
    res.reported.output = HashConfigText(Dump(NormaliseNumbers(all)));
    return true;
}

} // namespace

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

ControllerReadbackTarget MakeControllerReadbackTarget(const Controller* controller, const ControllerCaps* caps, const std::string& ip) {
    ControllerReadbackTarget res;
    const auto* eth = dynamic_cast<const ControllerEthernet*>(controller);
    if (eth == nullptr || caps == nullptr || !caps->SupportsUpload()) {
        return res;
    }
    const std::string address = ip.empty() ? eth->GetResolvedIP() : ip;
    if (address.empty() || address == "MULTICAST") {
        return res;
    }
    // BaseController::CreateBaseController() takes a controller with no driver for an FPP
    const std::string driver = caps->GetConfigDriver();
    if (driver == "FPP" || driver.empty()) {
        res.kind = ControllerReadbackTarget::Kind::FPP;
        res.stringOutputs = caps->GetCustomPropertyByPath("fppStringFileName");
        if (res.stringOutputs.empty()) {
            res.stringOutputs = "co-bbbStrings";
        }
    } else if (driver == "WLED") {
        res.kind = ControllerReadbackTarget::Kind::WLED;
        res.ownsLiveInput = eth->GetProtocol() != OUTPUT_DDP;
    } else if (driver == "Falcon") {
        res.kind = ControllerReadbackTarget::Kind::Falcon;
    } else if (driver == "Experience") {
        res.kind = ControllerReadbackTarget::Kind::Genius;
    } else if (driver == "ESPixelStick") {
        res.kind = ControllerReadbackTarget::Kind::ESPixelStick;
    } else if (driver == "ILightThat") {
        res.kind = ControllerReadbackTarget::Kind::ILightThat;
    } else {
        return res;
    }
    res.ownsBrightness = caps->SupportsFullxLightsControl() && eth->IsFullxLightsControl();
    const std::string proxy = eth->GetFPPProxy();
    res.host = proxy.empty() ? address : proxy;
    if (!proxy.empty()) {
        res.pathPrefix = "/proxy/" + address;
    }
    return res;
}

ControllerReadback ReadController(const ControllerReadbackTarget& target, const std::atomic<bool>* cancel) {
    ControllerReadback res;
    if (!target.IsValid()) {
        return res;
    }
    const Reader reader(target, cancel);
    switch (target.kind) {
    case ControllerReadbackTarget::Kind::FPP: res.ok = ReadFPP(reader, target, res); break;
    case ControllerReadbackTarget::Kind::WLED: res.ok = ReadWLED(reader, target, res); break;
    case ControllerReadbackTarget::Kind::Falcon: res.ok = ReadFalcon(reader, target, res); break;
    case ControllerReadbackTarget::Kind::Genius: res.ok = ReadGenius(reader, res); break;
    case ControllerReadbackTarget::Kind::ESPixelStick: res.ok = ReadESPixelStick(reader, target, res); break;
    case ControllerReadbackTarget::Kind::ILightThat: res.ok = ReadILightThat(reader, res); break;
    default: break;
    }
    return res.ok ? res : ControllerReadback();
}

bool StoreUploadRecord(const ControllerReadbackTarget& target, const ControllerUploadRecord& record) {
    if (!target.IsValid() || !target.KeepsRecord()) {
        return false;
    }
    nlohmann::json json;
    json["version"] = 1;
    json["input"] = record.input;
    json["output"] = record.output;
    json["reportedInput"] = record.reported.input;
    json["reportedOutput"] = record.reported.output;
    std::string response;
    const int rc = Reader(target, nullptr).Request("POST", RECORD_URL, Dump(json), response);
    return rc >= 200 && rc < 300;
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

void ControllerReadbackWorker::Check(const std::string& name, const ControllerReadbackTarget& target) {
    if (!target.IsValid()) {
        return;
    }
    std::lock_guard<std::mutex> l(_lock);
    if (_settling.count(name) != 0 || std::any_of(_jobs.begin(), _jobs.end(), [&](const Job& j) { return j.name == name; })) {
        return;
    }
    Job job;
    job.name = name;
    job.target = target;
    job.serial = _serials[name] = _nextSerial++;
    job.due = std::chrono::steady_clock::now();
    Queue(std::move(job));
}

void ControllerReadbackWorker::AfterUpload(const std::string& name, const ControllerReadbackTarget& target, const ControllerUploadRecord& record, bool inputs, bool outputs) {
    std::lock_guard<std::mutex> l(_lock);
    _jobs.remove_if([&](const Job& j) { return j.name == name; });
    const uint64_t serial = _serials[name] = _nextSerial++;
    if (!target.IsValid()) {
        _settling.erase(name);
        return;
    }
    // an upload of the inputs is often followed by one of the outputs before the first has settled
    Job& job = _settling[name];
    job.name = name;
    job.target = target;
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
    res.read = ReadController(job.target, &_stop);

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
            res.stored = StoreUploadRecord(job.target, res.read.record);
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
