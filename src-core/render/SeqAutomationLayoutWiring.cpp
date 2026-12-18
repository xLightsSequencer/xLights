/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Layout commands for what isn't a model's shape: how models are wired to
// controllers (controller, protocol, port, smart remote, chain, start
// channel), model sets, and the layout's own settings (background image per
// preview, canvas size, 2D/3D). All go through RunLayoutEdit like the other
// layout commands.

#include "SeqAutomationInternal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <unordered_map>

#include <nlohmann/json.hpp>

#include "collab/CollabLayout.h"
#include "controllers/ControllerCaps.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/ModelSetManager.h"
#include "models/Pixels.h"
#include "outputs/Controller.h"
#include "outputs/ControllerSerial.h"
#include "outputs/OutputManager.h"
#include "utils/ExternalHooks.h"
#include "utils/LayoutRecords.h"
#include "xLightsShowContext.h"

namespace SeqAuto {

namespace {

using json = nlohmann::json;

constexpr int kMostPortsWeExpect = 128; // the property grid's limit when the controller doesn't say
constexpr int kSmartRemotesWithoutCaps = 15;

std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

bool IsPositive(const std::string& s) {
    if (s.empty() || s.size() > 10) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    return std::strtol(s.c_str(), nullptr, 10) > 0;
}

std::string Trimmed(const std::string& s) {
    size_t b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return {};
    size_t e = s.find_last_not_of(" \t");
    return s.substr(b, e - b + 1);
}

OutputManager& Outputs(ISeqAutomationHost& host) {
    return *host.Show().AllModels.GetOutputManager();
}

// ---- protocols and ports, as the model property grid offers them ----------

// The protocols a model on `c` may use (Model::GetControllerProtocols); for a
// model on no controller, every pixel and serial protocol.
std::vector<std::string> AllowedProtocols(Controller* c) {
    if (c != nullptr) {
        if (auto* serial = dynamic_cast<ControllerSerial*>(c)) return { serial->GetProtocol() };
        if (ControllerCaps* caps = ControllerCaps::GetControllerConfig(c)) {
            return GetAllPixelTypes(caps->GetAllProtocols(), true, true, true);
        }
    }
    return GetAllPixelTypes(true, false);
}

// The allowed entry `protocol` names (case-insensitive), or "".
std::string MatchProtocol(const std::vector<std::string>& allowed, const std::string& protocol) {
    for (const auto& p : allowed) {
        if (Lower(p) == Lower(protocol)) return p;
    }
    return {};
}

int MaxPort(ControllerCaps* caps, const std::string& protocol) {
    if (caps == nullptr || protocol.empty()) return kMostPortsWeExpect;
    if (::IsSerialProtocol(protocol)) return caps->GetMaxSerialPort();
    if (::IsPixelProtocol(protocol)) return caps->GetMaxPixelPort();
    if (::IsLEDPanelMatrixProtocol(protocol)) return caps->GetMaxLEDPanelMatrixPort();
    if (::IsVirtualMatrixProtocol(protocol)) return caps->GetMaxVirtualMatrixPort();
    if (::IsPWMProtocol(protocol)) return caps->GetMaxPWMPort();
    return kMostPortsWeExpect;
}

bool PortAllowed(ControllerCaps* caps, const std::string& protocol, int port) {
    if (port <= MaxPort(caps, protocol)) return true;
    // Serial adapters an FPP controller can drive have their own port numbers.
    if (caps != nullptr && ::IsSerialProtocol(protocol) && caps->SupportsExtraSerialPorts()) {
        auto extra = caps->GetExtraSerialPorts();
        return std::find(extra.begin(), extra.end(), port) != extra.end();
    }
    return false;
}

int SmartRemoteCount(ControllerCaps* caps) {
    return caps != nullptr ? caps->GetSmartRemoteCount() : kSmartRemotesWithoutCaps;
}

int MaxSerialChannel(ControllerCaps* caps, const std::string& protocol) {
    if (IsLOREnhancedProtocol(protocol)) return LOR_ENHANCED_MAX_CHANNELS;
    return caps != nullptr ? std::max(1, caps->GetMaxSerialPortChannels()) : 512;
}

// ---- reading ----------------------------------------------------------------

json PortSettings(Model* m) {
    json j = json::object();
    if (m->IsCtrlPropertySet(CtrlProps::BRIGHTNESS_ACTIVE)) j["brightness"] = m->GetControllerBrightness();
    if (m->IsCtrlPropertySet(CtrlProps::GAMMA_ACTIVE)) j["gamma"] = std::round(m->GetControllerGamma() * 100.0) / 100.0;
    if (m->IsCtrlPropertySet(CtrlProps::COLOR_ORDER_ACTIVE)) j["colorOrder"] = m->GetControllerColorOrder();
    if (m->IsCtrlPropertySet(CtrlProps::START_NULLS_ACTIVE)) j["startNulls"] = m->GetControllerStartNulls();
    if (m->IsCtrlPropertySet(CtrlProps::END_NULLS_ACTIVE)) j["endNulls"] = m->GetControllerEndNulls();
    if (m->IsCtrlPropertySet(CtrlProps::GROUP_COUNT_ACTIVE)) j["groupCount"] = m->GetControllerGroupCount();
    if (m->IsCtrlPropertySet(CtrlProps::REVERSE_ACTIVE)) j["reverse"] = m->GetControllerReverse();
    if (m->IsCtrlPropertySet(CtrlProps::ZIG_ZAG_ACTIVE)) j["zigZag"] = m->GetControllerZigZag();
    return j;
}

bool SkipsOverlapCheck(Model* m) {
    // SequenceChecker's rule: a multi-string single line placed by "@model"
    // deliberately lays its strings over another model.
    return m->GetModelStartChannel().rfind('@', 0) == 0 && m->GetDisplayAs() == DisplayAsType::SingleLine && m->GetNumStrings() > 1;
}

bool TakesPartInOverlaps(Model* m) {
    return m != nullptr && m->GetDisplayAs() != DisplayAsType::ModelGroup && !SkipsOverlapCheck(m) && m->GetChanCount() != 0;
}

// Which models' channels overlap which (the Check Sequence rule: groups, a
// model without channels, an "@model" multi-string single line, and a shadow
// model and the model it shadows don't count). Each model's range is worked
// out once: a model's channel helpers walk all its nodes, and checking every
// pair with them took seconds on a large show. For the whole layout the
// ranges are swept in channel order, so it costs about as much as the
// overlaps it holds; a few named models are each checked against the layout
// instead, as sweeping would still visit every overlapping pair (all of them
// when new models all start at channel 1). Without `detail` only the count
// and the first few overlapping models (in model order) are kept per model.
class ChannelOverlaps {
public:
    static constexpr size_t kShown = 5;

    // `wanted`: the models asked about. With `whole`, every model in the
    // layout is, and the whole layout is swept.
    ChannelOverlaps(ModelManager& mm, bool detail, const std::vector<Model*>& wanted, bool whole) : _detail(detail) {
        for (const auto& [key, m] : mm) {
            if (!TakesPartInOverlaps(m)) continue;
            _index[m] = _entries.size();
            _entries.push_back(EntryOf(key, m));
        }
        if (whole) Sweep();
        for (Model* m : wanted) {
            if (!_swept || _index.find(m) == _index.end()) _scanned.emplace(m, Scan(m));
        }
    }

    // How many models overlap `m`, and the ones listed (all of them with
    // detail), as {model, firstChannel, lastChannel}.
    size_t Count(Model* m) const { return Of(m).count; }
    json List(Model* m) const {
        json out = json::array();
        for (size_t i : Of(m).shown) {
            const Entry& e = _entries[i];
            out.push_back({ { "model", *e.key }, { "firstChannel", e.first }, { "lastChannel", e.last } });
        }
        return out;
    }

private:
    struct Entry {
        const std::string* key; // the model manager's name for it
        Model* model;
        std::string name;
        std::string shadowFor;
        long long first;
        long long last;
    };
    struct Found {
        size_t count = 0;
        std::vector<size_t> shown; // entry indices: model order
    };

    static Entry EntryOf(const std::string& key, Model* m) {
        return { &key, m, m->GetName(), m->GetShadowModelFor(), (long long)m->GetFirstChannel() + 1, (long long)m->GetLastChannel() + 1 };
    }
    static bool Inverted(const Entry& e) { return e.first > e.last; }
    static bool Overlap(const Entry& a, const Entry& b) { return b.first <= a.last && b.last >= a.first; }
    // Whether `other` counts against `of` (a shadow model and the model it
    // shadows don't), as the per-model check read it.
    static bool Counts(const Entry& of, const Entry& other) {
        if (!other.shadowFor.empty() && other.shadowFor == of.name) return false;
        if (!of.shadowFor.empty() && of.shadowFor == *other.key) return false;
        return true;
    }

    const Found& Of(Model* m) const {
        static const Found none;
        if (auto it = _scanned.find(m); it != _scanned.end()) return it->second;
        if (_swept) {
            if (auto it = _index.find(m); it != _index.end()) return _found[it->second];
        }
        return none;
    }

    void Sweep() {
        _swept = true;
        _found.resize(_entries.size());
        std::vector<size_t> order;
        order.reserve(_entries.size());
        for (size_t i = 0; i < _entries.size(); ++i) {
            if (!Inverted(_entries[i])) order.push_back(i);
        }
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            return _entries[a].first != _entries[b].first ? _entries[a].first < _entries[b].first : a < b;
        });
        // Every range still active when `i` starts holds i's first channel.
        std::vector<size_t> active;
        for (size_t i : order) {
            const long long start = _entries[i].first;
            active.erase(std::remove_if(active.begin(), active.end(), [&](size_t a) { return _entries[a].last < start; }), active.end());
            for (size_t a : active) Pair(a, i);
            active.push_back(i);
        }
        // A model whose nodes have no channel yet works out to a range that
        // ends before it starts; it overlaps only a range covering both ends.
        for (size_t i = 0; i < _entries.size(); ++i) {
            if (!Inverted(_entries[i])) continue;
            for (size_t j = 0; j < _entries.size(); ++j) {
                if (!Inverted(_entries[j]) && Overlap(_entries[i], _entries[j])) Pair(i, j);
            }
        }
        if (_detail) {
            for (auto& f : _found) std::sort(f.shown.begin(), f.shown.end());
        }
    }

    void Add(size_t to, size_t other) {
        Found& f = _found[to];
        ++f.count;
        if (_detail) {
            f.shown.push_back(other);
            return;
        }
        auto at = std::lower_bound(f.shown.begin(), f.shown.end(), other);
        if (f.shown.size() < kShown) {
            f.shown.insert(at, other);
        } else if (at != f.shown.end()) {
            f.shown.insert(at, other);
            f.shown.pop_back();
        }
    }
    void Pair(size_t a, size_t b) {
        if (Counts(_entries[a], _entries[b])) Add(a, b);
        if (Counts(_entries[b], _entries[a])) Add(b, a);
    }

    // One model against every model in the layout, in model order. Also how a
    // submodel asked for by name is checked: the layout doesn't list it.
    Found Scan(Model* m) const {
        Found f;
        if (!TakesPartInOverlaps(m)) return f;
        auto it = _index.find(m);
        static const std::string none;
        const Entry self = it != _index.end() ? _entries[it->second] : EntryOf(none, m);
        for (size_t i = 0; i < _entries.size(); ++i) {
            const Entry& e = _entries[i];
            if (e.model == m || !Overlap(self, e) || !Counts(self, e)) continue;
            ++f.count;
            if (_detail || f.shown.size() < kShown) f.shown.push_back(i);
        }
        return f;
    }

    bool _detail;
    bool _swept = false;
    std::vector<Entry> _entries; // model order
    std::vector<Found> _found;   // per entry, once swept
    std::unordered_map<const Model*, size_t> _index;
    std::unordered_map<const Model*, Found> _scanned; // wanted models checked one by one
};

void AddOverlaps(json& j, const ChannelOverlaps& overlaps, Model* m) {
    const size_t count = overlaps.Count(m);
    if (count == 0) return;
    json list = overlaps.List(m);
    j["overlapCount"] = count;
    j["overlapsTruncated"] = list.size() < count;
    j["overlaps"] = std::move(list);
}

json WiringOf(ISeqAutomationHost& host, Model* m, const ChannelOverlaps& overlaps) {
    json j = json::object();
    j["model"] = m->GetName();
    j["controller"] = m->GetControllerName();
    j["protocol"] = m->GetControllerProtocol();
    j["port"] = m->GetControllerPort(1);
    if (m->GetSmartRemote() > 0 && m->IsCtrlPropertySet(CtrlProps::USE_SMART_REMOTE)) {
        j["smartRemote"] = m->GetSmartRemote();
        j["smartRemoteLetter"] = std::string(1, m->GetSmartRemoteLetter());
        j["smartRemoteType"] = m->GetSmartRemoteType();
    }
    const std::string chain = m->GetModelChain();
    j["chainAfter"] = chain.rfind('>', 0) == 0 ? chain.substr(1) : chain;
    if (::IsSerialProtocol(m->GetControllerProtocol())) j["dmxChannel"] = m->GetControllerDMXChannel();
    j["startChannel"] = m->GetModelStartChannel();
    j["valid"] = m->CouldComputeStartChannel;
    j["firstChannel"] = (long long)m->GetFirstChannel() + 1;
    j["lastChannel"] = (long long)m->GetLastChannel() + 1;
    j["channels"] = m->GetChanCount();
    j["controllerStart"] = m->GetFirstChannelInStartChannelFormat(&Outputs(host));
    json ps = PortSettings(m);
    if (!ps.empty()) j["portSettings"] = ps;
    AddOverlaps(j, overlaps, m);
    return j;
}

json ControllerJson(Controller* c) {
    json j = json::object();
    j["name"] = c->GetName();
    j["autoLayout"] = c->IsAutoLayout();
    j["autoSize"] = c->IsAutoSize();
    j["firstChannel"] = c->GetStartChannel();
    j["lastChannel"] = c->GetEndChannel();
    j["protocols"] = AllowedProtocols(c);
    ControllerCaps* caps = ControllerCaps::GetControllerConfig(c);
    if (caps != nullptr) {
        j["maxPixelPort"] = caps->GetMaxPixelPort();
        j["maxSerialPort"] = caps->GetMaxSerialPort();
        if (caps->GetMaxPWMPort() > 0) j["maxPWMPort"] = caps->GetMaxPWMPort();
        if (caps->GetMaxVirtualMatrixPort() > 0) j["maxVirtualMatrixPort"] = caps->GetMaxVirtualMatrixPort();
        if (caps->GetMaxLEDPanelMatrixPort() > 0) j["maxLEDPanelMatrixPort"] = caps->GetMaxLEDPanelMatrixPort();
        if (caps->GetSmartRemoteCount() > 0) {
            j["smartRemotes"] = caps->GetSmartRemoteCount();
            j["smartRemoteTypes"] = caps->GetSmartRemoteTypes();
        }
    }
    return j;
}

SeqAutomationResult CmdGetModelWiring(ISeqAutomationHost& host, const json& args) {
    std::string err;
    auto names = GetStringList(args, "models", err);
    const bool controllers = BoolOr(args, "controllers", true, err);
    const bool detail = BoolOr(args, "overlapsDetail", false, err);
    const bool onlyProblems = BoolOr(args, "onlyProblems", false, err);
    if (!err.empty()) return BadArgs(err);
    ModelManager& mm = host.Show().AllModels;
    std::vector<Model*> wanted;
    if (names) {
        for (const auto& n : *names) {
            Model* m = mm.GetModel(n);
            if (m == nullptr) return NotFound("No model named '" + n + "'.");
            if (m->GetDisplayAs() == DisplayAsType::ModelGroup) return BadArgs("'" + n + "' is a group; only models are wired to controllers.");
            wanted.push_back(m);
        }
    } else {
        for (const auto& [name, m] : mm) {
            if (m != nullptr && m->GetDisplayAs() != DisplayAsType::ModelGroup) wanted.push_back(m);
        }
    }
    const ChannelOverlaps overlaps(mm, detail, wanted, !names);
    json models = json::array();
    for (Model* m : wanted) {
        // A problem: overlapping channels or a start channel that can't be
        // worked out. Checked first, as the rest of a model's wiring can be
        // slow to work out (its start channel's chain is walked to the root).
        if (onlyProblems && overlaps.Count(m) == 0 && m->CouldComputeStartChannel) continue;
        models.push_back(WiringOf(host, m, overlaps));
    }
    json body;
    body["models"] = models;
    if (controllers) {
        json cs = json::array();
        for (Controller* c : Outputs(host).GetControllers()) cs.push_back(ControllerJson(c));
        body["controllers"] = cs;
    }
    return Ok(body);
}

// ---- writing ----------------------------------------------------------------

// One per-port setting: its key in the request, its ControllerConnection
// attribute (and the legacy spelling the reader also takes), and its range.
struct PortSetting {
    const char* key;
    const char* attr;
    const char* legacy;
    double min, max;
    bool whole;
};
const PortSetting kPortSettings[] = {
    { "brightness", "Brightness", "brightness", 0, 100, true },
    { "gamma", "gamma", nullptr, 0.1, 5.0, false },
    { "startNulls", "nullNodes", nullptr, 0, 100, true },
    { "endNulls", "endNullNodes", nullptr, 0, 100, true },
    { "groupCount", "groupCount", nullptr, 1, 500, true },
    { "reverse", "Reverse", "reverse", 0, 1, true },
    { "zigZag", "ZigZag", "zigZag", 0, 1000, true },
};

const std::set<std::string> kWiringKeys = { "model", "controller", "protocol", "port", "smartRemote", "smartRemoteType",
                                            "chainAfter", "dmxChannel", "startChannel", "portSettings" };

// Why `sc` isn't a start channel this model can have ("" when it is).
// Model references are checked against the records being edited.
std::string BadStartChannel(ISeqAutomationHost& host, pugi::xml_node models, const std::string& self, const std::string& raw) {
    const std::string sc = Trimmed(raw);
    if (IsPositive(sc)) return {};
    const auto colon = sc.find(':');
    if (sc.empty() || colon == std::string::npos) {
        return "a start channel is a number (\"1\"), \"!controller:channel\", \">model:channel\" (after a model), \"@model:channel\" (from a model's start), or \"#universe:channel\" / \"#ip:universe:channel\"";
    }
    std::vector<std::string> parts;
    std::stringstream ss(sc);
    for (std::string p; std::getline(ss, p, ':');) parts.push_back(Trimmed(p));
    const char kind = sc[0];
    if (kind == '!') {
        if (parts.size() != 2 || !IsPositive(parts[1])) return "use \"!controller:channel\" with a channel of 1 or more";
        if (Outputs(host).GetController(parts[0].substr(1)) == nullptr) return "there is no controller named '" + parts[0].substr(1) + "'";
        return {};
    }
    if (kind == '>' || kind == '@') {
        if (parts.size() != 2 || !IsPositive(parts[1])) return std::string("use \"") + kind + "model:channel\" with a channel of 1 or more";
        const std::string target = parts[0].substr(1);
        if (target == self) return "a model can't start from itself";
        if (!LayoutRecords::FindByName(models, "model", target)) return "there is no model named '" + target + "'";
        return {};
    }
    if (kind == '#') {
        OutputManager& om = Outputs(host);
        if (parts.size() == 2) {
            if (!IsPositive(parts[0].substr(1)) || !IsPositive(parts[1])) return "use \"#universe:channel\"";
            if (om.GetOutput((int)std::strtol(parts[0].c_str() + 1, nullptr, 10), "") == nullptr) return "no controller has universe " + parts[0].substr(1);
            return {};
        }
        if (parts.size() == 3) {
            if (!IsPositive(parts[1]) || !IsPositive(parts[2])) return "use \"#ip:universe:channel\"";
            if (om.GetOutput((int)std::strtol(parts[1].c_str(), nullptr, 10), parts[0].substr(1)) == nullptr) return "no controller at " + parts[0].substr(1) + " has universe " + parts[1];
            return {};
        }
        return "use \"#universe:channel\" or \"#ip:universe:channel\"";
    }
    return "a start channel is a number (\"1\"), \"!controller:channel\", \">model:channel\", \"@model:channel\" or \"#universe:channel\"";
}

// The model a "@model:n" / ">model:n" start channel depends on, or "".
std::string StartDependency(const std::string& sc) {
    const std::string s = Trimmed(sc);
    if (s.size() < 2 || (s[0] != '>' && s[0] != '@')) return {};
    const auto colon = s.find(':');
    return Trimmed(s.substr(1, colon == std::string::npos ? std::string::npos : colon - 1));
}

// A model whose start channel leads back to itself through other models'
// start channels, starting from `name` ("" when there is none).
std::string StartLoop(pugi::xml_node models, const std::string& name) {
    std::set<std::string> seen{ name };
    std::string at = name;
    for (int i = 0; i < 100000; ++i) {
        pugi::xml_node rec = LayoutRecords::FindByName(models, "model", at);
        if (!rec) return {};
        at = StartDependency(rec.attribute("StartChannel").as_string());
        if (at.empty()) return {};
        if (!seen.insert(at).second) return at;
    }
    return {};
}

void SetCC(pugi::xml_node cc, const char* key, const std::string& value) {
    LayoutRecords::SetAttribute(cc, key, value);
}

void RemoveSmartRemote(pugi::xml_node cc) {
    for (const char* k : { "SmartRemote", "SRMaxCascade", "SRCascadeOnPort", "SmartRemoteType", "ts" }) cc.remove_attribute(k);
}

// Edits one model's wiring record. Validates against the record's values
// after the change (controller, protocol and port are checked together).
SeqAutomationResult EditWiring(ISeqAutomationHost& host, pugi::xml_node models, pugi::xml_node rec, const json& c, const std::string& at) {
    const std::string name = rec.attribute("name").as_string();
    for (auto& [key, val] : c.items()) {
        if (!kWiringKeys.count(key)) return BadArgs(at + ": '" + key + "' isn't a wiring field (" + "controller, protocol, port, smartRemote, smartRemoteType, chainAfter, dmxChannel, startChannel, portSettings).");
    }
    pugi::xml_node cc = rec.child("ControllerConnection");
    auto ccNode = [&]() {
        if (!cc) cc = rec.append_child("ControllerConnection");
        return cc;
    };
    std::string err;
    auto str = [&](const char* k) -> std::optional<std::string> {
        if (!c.contains(k) || c[k].is_null()) return std::nullopt;
        if (!c[k].is_string()) {
            err = std::string("'") + k + "' must be a string.";
            return std::nullopt;
        }
        return c[k].get<std::string>();
    };
    auto num = [&](const char* k) -> std::optional<int> {
        if (!c.contains(k) || c[k].is_null()) return std::nullopt;
        int v = 0;
        if (!JsonToInt(c[k], v)) {
            err = std::string("'") + k + "' must be a whole number.";
            return std::nullopt;
        }
        return v;
    };
    auto controllerArg = str("controller");
    auto protocolArg = str("protocol");
    auto portArg = num("port");
    auto smartArg = num("smartRemote");
    auto srTypeArg = str("smartRemoteType");
    auto chainArg = str("chainAfter");
    auto dmxArg = num("dmxChannel");
    auto startArg = str("startChannel");
    if (!err.empty()) return BadArgs(at + ": " + err);
    if (c.contains("smartRemote") && c["smartRemote"].is_null()) smartArg = 0;
    if (c.contains("chainAfter") && c["chainAfter"].is_null()) chainArg = std::string();

    // The values after the change.
    std::string controller = controllerArg ? Trimmed(*controllerArg) : std::string(rec.attribute("Controller").as_string());
    if (controller == USE_START_CHANNEL) controller.clear();
    std::string protocol = protocolArg ? Trimmed(*protocolArg) : std::string(cc.attribute("Protocol").as_string());
    int port = portArg ? *portArg : cc.attribute("Port").as_int(0);

    Controller* ctl = nullptr;
    if (!controller.empty() && controller != NO_CONTROLLER) {
        ctl = Outputs(host).GetController(controller);
        if (ctl == nullptr) return BadArgs(at + ": there is no controller named '" + controller + "' (getModelWiring lists them). Nothing was changed.");
        if (!ctl->IsAutoLayout() && controllerArg) {
            return BadArgs(at + ": controller '" + controller + "' isn't set to auto layout, so models can't be placed on its ports. Turn on its auto layout, or use controller \"\" with a start channel like \"!" + controller + ":1\". Nothing was changed.");
        }
    }
    ControllerCaps* caps = ctl != nullptr ? ControllerCaps::GetControllerConfig(ctl) : nullptr;
    if (controller.empty() && !startArg.has_value() && StartDependency(rec.attribute("StartChannel").as_string()).empty() &&
        std::string(rec.attribute("StartChannel").as_string()).rfind('!', 0) == 0) {
        // On "use start channel" a "!controller:n" start says which controller the ports are on.
        const std::string sc = rec.attribute("StartChannel").as_string();
        ctl = Outputs(host).GetController(Trimmed(sc.substr(1, sc.find(':') - 1)));
        caps = ctl != nullptr ? ControllerCaps::GetControllerConfig(ctl) : nullptr;
    }

    if (controller == NO_CONTROLLER) {
        if ((portArg && *portArg != 0) || (chainArg && !chainArg->empty()) || startArg) {
            return BadArgs(at + ": a model on \"No Controller\" takes the channels after every controller; it has no port, chain or start channel to set. Nothing was changed.");
        }
        port = 0;
    }
    if (!protocol.empty()) {
        const std::string match = MatchProtocol(AllowedProtocols(ctl), protocol);
        if (match.empty()) {
            std::string list;
            for (const auto& p : AllowedProtocols(ctl)) list += (list.empty() ? "" : ", ") + p;
            return BadArgs(at + ": " + (ctl != nullptr ? "controller '" + ctl->GetName() + "'" : std::string("a model")) + " doesn't take protocol '" + protocol + "'; it takes " + list + ". Nothing was changed.");
        }
        protocol = match;
    }
    if (port < 0 || !PortAllowed(caps, protocol, port)) {
        return BadArgs(at + ": port " + std::to_string(port) + " is out of range; " + (protocol.empty() ? std::string("ports") : protocol + " ports") + " go from 1 to " + std::to_string(MaxPort(caps, protocol)) + (ctl != nullptr ? " on '" + ctl->GetName() + "'" : std::string()) + " (0 for none). Nothing was changed.");
    }
    if (startArg && !controller.empty()) {
        return BadArgs(at + ": the start channel of a model on a controller follows its port and chain; set controller to \"\" (use start channel) to give it one. Nothing was changed.");
    }
    if (startArg) {
        if (std::string why = BadStartChannel(host, models, name, *startArg); !why.empty()) return BadArgs(at + ": '" + *startArg + "' isn't a start channel: " + why + ". Nothing was changed.");
    }
    const bool pixel = ::IsPixelProtocol(protocol);
    int smart = smartArg ? *smartArg : (cc.attribute("SmartRemote") ? cc.attribute("SmartRemote").as_int(0) : 0);
    if (!pixel) {
        if (smartArg && *smartArg != 0) return BadArgs(at + ": smart remotes are only for pixel protocols. Nothing was changed.");
        smart = 0;
    }
    if (smart < 0 || smart > SmartRemoteCount(caps)) {
        return BadArgs(at + ": smartRemote must be from 0 (none) to " + std::to_string(SmartRemoteCount(caps)) + (ctl != nullptr ? " on '" + ctl->GetName() + "'" : std::string()) + ". Nothing was changed.");
    }
    if (srTypeArg) {
        if (smart == 0) return BadArgs(at + ": smartRemoteType needs a smart remote. Nothing was changed.");
        if (caps != nullptr) {
            auto types = caps->GetSmartRemoteTypes();
            if (std::find(types.begin(), types.end(), *srTypeArg) == types.end()) {
                std::string list;
                for (const auto& t : types) list += (list.empty() ? "" : ", ") + t;
                return BadArgs(at + ": '" + *srTypeArg + "' isn't a smart remote type of '" + ctl->GetName() + "'" + (list.empty() ? std::string() : " (" + list + ")") + ". Nothing was changed.");
            }
        }
    }
    if (dmxArg) {
        if (!::IsSerialProtocol(protocol)) return BadArgs(at + ": dmxChannel is only for serial protocols (DMX, Renard, ...). Nothing was changed.");
        if (*dmxArg < 1 || *dmxArg > MaxSerialChannel(caps, protocol)) return BadArgs(at + ": dmxChannel must be from 1 to " + std::to_string(MaxSerialChannel(caps, protocol)) + ". Nothing was changed.");
    }

    // Write.
    if (controllerArg) {
        LayoutRecords::SetAttribute(rec, "Controller", controller);
        if (controller == NO_CONTROLLER) {
            // Model::SetControllerName: the start channel, chain and port go.
            rec.remove_attribute("ModelChain");
            LayoutRecords::SetAttribute(rec, "StartChannel", "1");
            if (cc) SetCC(cc, "Port", "0");
        }
    }
    if (protocolArg) SetCC(ccNode(), "Protocol", protocol);
    if (portArg) SetCC(ccNode(), "Port", std::to_string(port));
    if (smart == 0) {
        if (cc) RemoveSmartRemote(cc);
    } else if (smartArg || srTypeArg) {
        pugi::xml_node n = ccNode();
        SetCC(n, "SmartRemote", std::to_string(smart));
        if (!n.attribute("SRMaxCascade")) SetCC(n, "SRMaxCascade", "1");
        if (!n.attribute("SRCascadeOnPort")) SetCC(n, "SRCascadeOnPort", "FALSE");
        if (srTypeArg) SetCC(n, "SmartRemoteType", *srTypeArg);
    }
    if (dmxArg) SetCC(ccNode(), "channel", std::to_string(*dmxArg));
    if (chainArg) {
        const std::string target = *chainArg == "Beginning" ? std::string() : (chainArg->rfind('>', 0) == 0 ? chainArg->substr(1) : *chainArg);
        if (target.empty()) {
            rec.remove_attribute("ModelChain");
        } else {
            LayoutRecords::SetAttribute(rec, "ModelChain", ">" + target);
        }
    }
    if (startArg) {
        LayoutRecords::SetAttribute(rec, "StartChannel", Trimmed(*startArg));
        // One start for the model, not one per string.
        rec.remove_attribute("Advanced");
    }
    if (c.contains("portSettings")) {
        const json& ps = c["portSettings"];
        if (!ps.is_object()) return BadArgs(at + ": 'portSettings' must be an object (null removes a setting).");
        for (auto& [key, val] : ps.items()) {
            if (key == "colorOrder") {
                if (val.is_null()) {
                    if (cc) cc.remove_attribute("colorOrder");
                    continue;
                }
                const auto& orders = Model::CONTROLLER_COLORORDER;
                if (!val.is_string() || std::find(orders.begin(), orders.end(), val.get<std::string>()) == orders.end()) {
                    return BadArgs(at + ": colorOrder must be one of RGB, RBG, GBR, GRB, BRG, BGR (or with W, e.g. GRBW, WRGB). Nothing was changed.");
                }
                SetCC(ccNode(), "colorOrder", val.get<std::string>());
                continue;
            }
            const PortSetting* s = nullptr;
            for (const auto& p : kPortSettings) {
                if (key == p.key) s = &p;
            }
            if (s == nullptr) return BadArgs(at + ": '" + key + "' isn't a port setting (brightness, gamma, colorOrder, startNulls, endNulls, groupCount, reverse, zigZag).");
            if (val.is_null()) {
                if (cc) {
                    cc.remove_attribute(s->attr);
                    if (s->legacy) cc.remove_attribute(s->legacy);
                }
                continue;
            }
            double v = 0;
            if (val.is_number()) {
                v = val.get<double>();
            } else if (val.is_string()) {
                char* end = nullptr;
                const std::string t = val.get<std::string>();
                v = std::strtod(t.c_str(), &end);
                if (t.empty() || end == nullptr || *end != '\0') v = std::nan("");
            } else {
                v = std::nan("");
            }
            if (!(v >= s->min && v <= s->max) || (s->whole && std::floor(v) != v)) {
                std::ostringstream range;
                range << s->min << " to " << s->max;
                return BadArgs(at + ": " + key + " must be " + (s->whole ? "a whole number " : "a number ") + "from " + range.str() + ". Nothing was changed.");
            }
            pugi::xml_node n = ccNode();
            if (s->legacy) n.remove_attribute(s->legacy);
            std::ostringstream text;
            text << v;
            SetCC(n, s->attr, s->whole ? std::to_string((long)v) : text.str());
        }
    }
    return Ok();
}

// A chained model must follow one on the same controller port (the port's
// chain is rebuilt from these and drops a link to a model elsewhere).
std::string BadChain(pugi::xml_node models, pugi::xml_node rec) {
    std::string chain = rec.attribute("ModelChain").as_string();
    if (chain.empty() || chain == "Beginning") return {};
    if (chain[0] == '>') chain = chain.substr(1);
    const std::string name = rec.attribute("name").as_string();
    if (chain == name) return "a model can't chain after itself";
    pugi::xml_node target = LayoutRecords::FindByName(models, "model", chain);
    if (!target) return "there is no model named '" + chain + "'";
    auto port = [](pugi::xml_node r) {
        pugi::xml_node cc = r.child("ControllerConnection");
        std::string p = Lower(cc.attribute("Protocol").as_string());
        std::string key = std::string(r.attribute("Controller").as_string()) + "\n" + p + "\n" + std::to_string(cc.attribute("Port").as_int(0));
        if (::IsPixelProtocol(p)) key += "\n" + std::to_string(cc.attribute("SmartRemote").as_int(0));
        return key;
    };
    if (port(target) != port(rec)) return "'" + chain + "' isn't on the same controller, protocol, port and smart remote";
    // Walk the chain back: it must reach the start of the port.
    std::set<std::string> seen{ name };
    for (pugi::xml_node at = target; at;) {
        if (!seen.insert(at.attribute("name").as_string()).second) return "that would make a loop in the port's chain";
        std::string next = at.attribute("ModelChain").as_string();
        if (next.empty() || next == "Beginning") break;
        if (next[0] == '>') next = next.substr(1);
        at = LayoutRecords::FindByName(models, "model", next);
    }
    return {};
}

} // namespace

bool SettleControllerStarts(ISeqAutomationHost& host, const Collab::LayoutFiles& applied, Collab::LayoutFiles& settled) {
    ModelManager& mm = host.Show().AllModels;
    mm.ReworkStartChannel();
    mm.RecalcStartChannels();
    pugi::xml_document doc;
    if (!doc.load_string(applied.rgbEffects.c_str())) return false;
    pugi::xml_node root = doc.document_element();
    for (pugi::xml_node rec : root.child("models").children("model")) {
        Model* m = mm.GetModel(rec.attribute("name").as_string());
        if (m == nullptr) continue;
        if (m->GetModelStartChannel() != rec.attribute("StartChannel").as_string()) LayoutRecords::SetAttribute(rec, "StartChannel", m->GetModelStartChannel());
        if (m->GetModelChain() != rec.attribute("ModelChain").as_string()) {
            if (m->GetModelChain().empty()) {
                rec.remove_attribute("ModelChain");
            } else {
                LayoutRecords::SetAttribute(rec, "ModelChain", m->GetModelChain());
            }
        }
        if (m->GetControllerName() != rec.attribute("Controller").as_string()) LayoutRecords::SetAttribute(rec, "Controller", m->GetControllerName());
        if (!m->HasIndividualStartChannels() && rec.attribute("Advanced").as_int(0) != 0) rec.remove_attribute("Advanced");
        pugi::xml_node cc = rec.child("ControllerConnection");
        if (cc && cc.attribute("Port").as_int(0) != m->GetControllerPort(1)) SetCC(cc, "Port", std::to_string(m->GetControllerPort(1)));
    }
    std::ostringstream out;
    doc.save(out, "  ");
    settled.rgbEffects = out.str();
    // An auto-sized controller grows or shrinks to what its ports now hold.
    Collab::LayoutFiles now;
    settled.networks = host.SerializeLayout(now) ? now.networks : applied.networks;
    return true;
}

namespace {

SeqAutomationResult CmdSetModelWiring(ISeqAutomationHost& host, const json& args) {
    if (!args.contains("changes") || !args["changes"].is_array() || args["changes"].empty()) {
        return BadArgs("'changes' is required: [{\"model\":..., \"controller\", \"protocol\", \"port\", ...}, ...].");
    }
    const json changes = args["changes"];
    std::vector<std::string> touched;
    SeqAutomationResult r = RunLayoutEdit(
        host, LabelOr(args, "Set model wiring"),
        [&](pugi::xml_node root) -> SeqAutomationResult {
            pugi::xml_node models = LayoutSection(root, LayoutKind::Model);
            for (size_t i = 0; i < changes.size(); ++i) {
                const json& c = changes[i];
                const std::string at = "changes[" + std::to_string(i) + "]";
                if (!c.is_object()) return BadArgs(at + " must be an object.");
                std::string err;
                const std::string name = StringOr(c, "model", "", err);
                if (!err.empty()) return BadArgs(at + ": " + err);
                if (name.empty()) return BadArgs(at + ": 'model' is required.");
                pugi::xml_node rec = LayoutRecords::FindByName(models, "model", name);
                if (!rec) {
                    LayoutKind k = LayoutKind::Model;
                    if (FindLayoutRecord(root, name, std::nullopt, k)) return BadArgs(at + ": '" + name + "' is a " + LayoutKindName(k) + "; only models are wired to controllers. Nothing was changed.");
                    return NotFound(at + ": no model named '" + name + "'. Nothing was changed.");
                }
                if (auto bad = EditWiring(host, models, rec, c, at); bad.code >= 400) return bad;
                if (std::find(touched.begin(), touched.end(), name) == touched.end()) touched.push_back(name);
            }
            // Checked once every change is in: a chain or start can name a
            // model this call also moves.
            for (const auto& name : touched) {
                pugi::xml_node rec = LayoutRecords::FindByName(models, "model", name);
                if (std::string why = BadChain(models, rec); !why.empty()) return BadArgs("'" + name + "' can't chain there: " + why + ". Nothing was changed.");
                if (std::string loop = StartLoop(models, name); !loop.empty()) return BadArgs("The start channel of '" + name + "' would depend on itself through '" + loop + "'. Nothing was changed.");
                Model* m = ScratchModel(host, rec);
                if (m == nullptr) return BadArgs("With that wiring '" + name + "' isn't a valid model. Nothing was changed.");
                delete m;
            }
            return Ok();
        },
        [&](const Collab::LayoutFiles& applied, Collab::LayoutFiles& settled) { return SettleControllerStarts(host, applied, settled); });
    if (r.code >= 400) return r;
    ModelManager& mm = host.Show().AllModels;
    json out = json::array();
    json warnings = r.body.contains("warnings") ? r.body["warnings"] : json::array();
    std::vector<Model*> changed;
    for (const auto& name : touched) {
        if (Model* m = mm.GetModel(name); m != nullptr) changed.push_back(m);
    }
    const ChannelOverlaps overlaps(mm, false, changed, false);
    auto range = [](const json& j) { return "(" + std::to_string(j["firstChannel"].get<long long>()) + "-" + std::to_string(j["lastChannel"].get<long long>()) + ")"; };
    constexpr size_t kExamples = 3;
    size_t overlapping = 0;
    std::vector<std::string> examples;
    for (const auto& name : touched) {
        Model* m = mm.GetModel(name);
        if (m == nullptr) continue;
        json w = WiringOf(host, m, overlaps);
        if (!m->CouldComputeStartChannel) warnings.push_back("The start channel of '" + name + "' can't be worked out (" + m->GetModelStartChannel() + "); it is placed at channel 1.");
        if (w.contains("overlapCount")) {
            ++overlapping;
            if (examples.size() < kExamples) {
                const json& o = w["overlaps"][0];
                const size_t more = w["overlapCount"].get<size_t>() - 1;
                examples.push_back("'" + name + "' " + range(w) + " overlaps '" + o["model"].get<std::string>() + "' " + range(o) +
                                   (more == 0 ? "" : " and " + std::to_string(more) + (more == 1 ? " other model" : " other models")));
            }
        }
        out.push_back(std::move(w));
    }
    // One line however many overlap: right after models are added they all
    // start at channel 1, and a line per overlap would be thousands.
    if (overlapping > 0) {
        std::string msg = overlapping == 1 ? "" : std::to_string(overlapping) + " of the changed models overlap other models' channels: ";
        for (size_t i = 0; i < examples.size(); ++i) msg += (i == 0 ? "" : "; ") + examples[i];
        if (overlapping > examples.size()) msg += "; and " + std::to_string(overlapping - examples.size()) + " more";
        msg += ". getModelWiring with onlyProblems lists them (the first 5 overlaps each; overlapsDetail for all).";
        warnings.push_back(msg);
    }
    r.body["models"] = out;
    if (!warnings.empty()) r.body["warnings"] = warnings;
    return r;
}

// ---- model sets -------------------------------------------------------------

json SetsJson(ModelSetManager& sets) {
    json out = json::array();
    for (const auto& s : sets.GetAllSets()) {
        out.push_back({ { "name", s->GetName() }, { "members", s->GetMembers() } });
    }
    return out;
}

SeqAutomationResult CmdGetModelSets(ISeqAutomationHost& host, const json& args) {
    (void)args;
    json body;
    body["sets"] = SetsJson(host.Show().AllModels.GetSetManager());
    return Ok(body);
}

SeqAutomationResult CmdSetModelSet(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const std::string name = StringOr(args, "name", "", err);
    const std::string rename = Trimmed(StringOr(args, "rename", "", err));
    const bool remove = BoolOr(args, "delete", false, err);
    auto members = GetStringList(args, "members", err);
    auto add = GetStringList(args, "addMembers", err);
    auto drop = GetStringList(args, "removeMembers", err);
    if (!err.empty()) return BadArgs(err);
    if (name.empty()) return BadArgs("'name' is required: the model set to create, change or delete.");
    if (remove && (members || add || drop || !rename.empty())) return BadArgs("'delete' can't be combined with member changes or a rename.");
    if (!remove && !members && !add && !drop && rename.empty()) return BadArgs("Nothing to do: give members, addMembers, removeMembers, rename or delete.");
    std::vector<std::string> dissolved;
    json result;
    SeqAutomationResult r = RunLayoutEdit(host, LabelOr(args, remove ? "Delete model set " + name : "Edit model set " + name), [&](pugi::xml_node root) -> SeqAutomationResult {
        pugi::xml_node sets = root.child("modelSets");
        if (!sets) sets = root.append_child("modelSets");
        pugi::xml_node set;
        for (pugi::xml_node s : sets.children("modelSet")) {
            if (name == s.attribute("name").as_string()) set = s;
        }
        if (remove) {
            if (!set) return NotFound("No model set named '" + name + "'.");
            sets.remove_child(set);
            return Ok();
        }
        const bool create = !set;
        std::vector<std::string> list = create ? std::vector<std::string>() : LayoutRecords::SplitMembers(set.attribute("models").as_string());
        if (members) list = *members;
        if (add) list.insert(list.end(), add->begin(), add->end());
        if (drop) {
            for (const auto& d : *drop) {
                if (std::find(list.begin(), list.end(), d) == list.end()) return BadArgs("'" + d + "' isn't in model set '" + name + "'. Nothing was changed.");
                list.erase(std::remove(list.begin(), list.end(), d), list.end());
            }
        }
        std::vector<std::string> unique;
        for (auto m : list) {
            m = Trimmed(m);
            if (m.empty() || std::find(unique.begin(), unique.end(), m) != unique.end()) continue;
            pugi::xml_node rec = LayoutRecords::FindByName(root.child("models"), "model", m);
            if (!rec) {
                LayoutKind k = LayoutKind::Model;
                if (FindLayoutRecord(root, m, std::nullopt, k)) return BadArgs("'" + m + "' is a " + std::string(LayoutKindName(k)) + "; model sets hold models. Nothing was changed.");
                return NotFound("No model named '" + m + "'. Nothing was changed.");
            }
            unique.push_back(m);
        }
        if (unique.size() < 2) {
            return BadArgs("A model set needs at least two models (it would have " + std::to_string(unique.size()) + "); use delete:true to remove it. Nothing was changed.");
        }
        const std::string finalName = rename.empty() ? name : rename;
        if (!rename.empty() && rename != name) {
            for (pugi::xml_node s : sets.children("modelSet")) {
                if (rename == s.attribute("name").as_string()) return Refused("There is already a model set named '" + rename + "'. Nothing was changed.");
            }
        }
        // A model is in one set at most: joining this one takes it out of
        // another, which goes when it is left with fewer than two.
        std::vector<pugi::xml_node> emptied;
        for (pugi::xml_node s : sets.children("modelSet")) {
            if (s == set) continue;
            std::vector<std::string> kept;
            for (const auto& m : LayoutRecords::SplitMembers(s.attribute("models").as_string())) {
                if (std::find(unique.begin(), unique.end(), m) == unique.end()) kept.push_back(m);
            }
            LayoutRecords::SetAttribute(s, "models", LayoutRecords::JoinMembers(kept));
            if (kept.size() < 2) emptied.push_back(s);
        }
        for (auto& s : emptied) {
            dissolved.push_back(s.attribute("name").as_string());
            sets.remove_child(s);
        }
        if (create) set = sets.append_child("modelSet");
        LayoutRecords::SetAttribute(set, "name", finalName);
        LayoutRecords::SetAttribute(set, "models", LayoutRecords::JoinMembers(unique));
        result = { { "name", finalName }, { "members", unique }, { "created", create } };
        return Ok();
    });
    if (r.code >= 400) return r;
    if (!result.is_null()) r.body["set"] = result;
    if (!dissolved.empty()) {
        r.body["dissolved"] = dissolved;
        r.body["warnings"].push_back("Model set(s) left with fewer than two models were removed: " + LayoutRecords::JoinMembers(dissolved) + ".");
    }
    return r;
}

// ---- layout settings --------------------------------------------------------

const char* const kMainPreviews[] = { "Default", "All Models", "Unassigned" };

bool IsMainPreview(const std::string& p) {
    return std::find(std::begin(kMainPreviews), std::end(kMainPreviews), p) != std::end(kMainPreviews);
}

// The value of <settings><key value="..."/></settings>, or `def`.
std::string Setting(pugi::xml_node root, const char* key, const std::string& def) {
    pugi::xml_node s = root.child("settings").child(key);
    return s ? std::string(s.attribute("value").as_string()) : def;
}

void PutSetting(pugi::xml_node root, const char* key, const std::string& value) {
    pugi::xml_node settings = root.child("settings");
    if (!settings) settings = root.append_child("settings");
    pugi::xml_node s = settings.child(key);
    if (!s) s = settings.append_child(key);
    LayoutRecords::SetAttribute(s, "value", value);
}

int IntOrDefault(const std::string& v, int def) {
    char* end = nullptr;
    long n = std::strtol(v.c_str(), &end, 10);
    return (v.empty() || end == v.c_str()) ? def : (int)n;
}

json BackgroundJson(const std::string& image, int brightness, int alpha, bool scale) {
    return { { "backgroundImage", image }, { "backgroundBrightness", brightness }, { "backgroundAlpha", alpha }, { "scaleBackground", scale } };
}

json LayoutSettingsJson(pugi::xml_node root, const std::string& only) {
    json previews = json::array();
    if (only.empty() || IsMainPreview(only)) {
        json d = BackgroundJson(Setting(root, "backgroundImage", ""), IntOrDefault(Setting(root, "backgroundBrightness", "100"), 100),
                                IntOrDefault(Setting(root, "backgroundAlpha", "100"), 100), IntOrDefault(Setting(root, "scaleImage", "0"), 0) > 0);
        d["preview"] = "Default";
        previews.push_back(d);
    }
    for (pugi::xml_node g : root.child("layoutGroups").children("layoutGroup")) {
        const std::string n = g.attribute("name").as_string();
        if (n.empty() || (!only.empty() && only != n)) continue;
        json j = BackgroundJson(g.attribute("backgroundImage").as_string(), g.attribute("backgroundBrightness").as_int(100),
                                g.attribute("backgroundAlpha").as_int(100), g.attribute("scaleImage").as_int(0) > 0);
        j["preview"] = n;
        previews.push_back(j);
    }
    json body;
    int w = IntOrDefault(Setting(root, "previewWidth", "1280"), 1280);
    int h = IntOrDefault(Setting(root, "previewHeight", "720"), 720);
    if (w <= 0 || h <= 0) { // what the apps use then
        w = 1280;
        h = 720;
    }
    body["width"] = w;
    body["height"] = h;
    body["mode"] = Setting(root, "LayoutMode3D", "0") == "1" ? "3D" : "2D";
    body["previews"] = previews;
    return body;
}

pugi::xml_node FindLayoutGroup(pugi::xml_node root, const std::string& name) {
    for (pugi::xml_node g : root.child("layoutGroups").children("layoutGroup")) {
        if (name == g.attribute("name").as_string()) return g;
    }
    return {};
}

SeqAutomationResult CmdGetLayoutSettings(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const std::string preview = StringOr(args, "preview", "", err);
    if (!err.empty()) return BadArgs(err);
    Collab::LayoutFiles files;
    if (!host.SerializeLayout(files)) return Error(503, "This app can't read its layout from automation right now.");
    pugi::xml_document doc;
    if (!doc.load_string(files.rgbEffects.c_str())) return Error(500, "The layout in memory could not be read.");
    pugi::xml_node root = doc.document_element();
    if (!preview.empty() && !IsMainPreview(preview) && !FindLayoutGroup(root, preview)) return NotFound("No preview (layout group) named '" + preview + "'.");
    return Ok(LayoutSettingsJson(root, preview));
}

SeqAutomationResult CmdSetLayoutSettings(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const std::string preview = StringOr(args, "preview", "Default", err);
    auto image = GetString(args, "backgroundImage", err);
    auto brightness = GetInt(args, "backgroundBrightness", err);
    auto alpha = GetInt(args, "backgroundAlpha", err);
    auto scale = GetBool(args, "scaleBackground", err);
    auto width = GetInt(args, "width", err);
    auto height = GetInt(args, "height", err);
    auto mode = GetString(args, "mode", err);
    if (!err.empty()) return BadArgs(err);
    if (!image && !brightness && !alpha && !scale && !width && !height && !mode) {
        return BadArgs("Nothing to set: give backgroundImage, backgroundBrightness, backgroundAlpha, scaleBackground, width, height or mode.");
    }
    if (brightness && (*brightness < 0 || *brightness > 100)) return BadArgs("'backgroundBrightness' must be from 0 to 100.");
    if (alpha && (*alpha < 0 || *alpha > 100)) return BadArgs("'backgroundAlpha' must be from 0 (clear) to 100 (opaque).");
    if ((width && (*width < 1 || *width > 16384)) || (height && (*height < 1 || *height > 16384))) return BadArgs("'width' and 'height' must be from 1 to 16384.");
    const bool main = IsMainPreview(preview);
    if (!main && (width || height || mode)) {
        return BadArgs("width, height and mode belong to the whole layout; set them without a preview (or with preview \"Default\").");
    }
    std::string modeValue;
    if (mode) {
        const std::string m = Lower(*mode);
        if (m == "3d") modeValue = "1";
        else if (m == "2d") modeValue = "0";
        else return BadArgs("'mode' must be \"2D\" or \"3D\".");
    }
    if (image && !image->empty()) {
        if (auto bad = CheckLayoutAttribute(host, LayoutKind::Object, "backgroundImage", *image); bad.code != 0) return bad;
        if (CallerMayUseFiles(host) && !FileExists(*image) && !FileInShow(host, *image)) return BadArgs("'" + *image + "' doesn't exist.");
    }
    SeqAutomationResult r = RunLayoutEdit(host, LabelOr(args, "Set layout settings"), [&](pugi::xml_node root) -> SeqAutomationResult {
        if (main) {
            if (image) PutSetting(root, "backgroundImage", *image);
            if (brightness) PutSetting(root, "backgroundBrightness", std::to_string(*brightness));
            if (alpha) PutSetting(root, "backgroundAlpha", std::to_string(*alpha));
            if (scale) PutSetting(root, "scaleImage", *scale ? "1" : "0");
            if (width || height) {
                // The apps take a zero or missing size as 1280x720.
                int w = IntOrDefault(Setting(root, "previewWidth", "1280"), 1280);
                int h = IntOrDefault(Setting(root, "previewHeight", "720"), 720);
                if (w <= 0 || h <= 0) {
                    w = 1280;
                    h = 720;
                }
                PutSetting(root, "previewWidth", std::to_string(width ? *width : w));
                PutSetting(root, "previewHeight", std::to_string(height ? *height : h));
            }
            if (mode) PutSetting(root, "LayoutMode3D", modeValue);
        } else {
            pugi::xml_node g = FindLayoutGroup(root, preview);
            if (!g) return NotFound("No preview (layout group) named '" + preview + "'.");
            if (image) LayoutRecords::SetAttribute(g, "backgroundImage", *image);
            if (brightness) LayoutRecords::SetAttribute(g, "backgroundBrightness", std::to_string(*brightness));
            if (alpha) LayoutRecords::SetAttribute(g, "backgroundAlpha", std::to_string(*alpha));
            if (scale) LayoutRecords::SetAttribute(g, "scaleImage", *scale ? "1" : "0");
        }
        return Ok();
    });
    if (r.code >= 400) return r;
    Collab::LayoutFiles files;
    pugi::xml_document doc;
    if (host.SerializeLayout(files) && doc.load_string(files.rgbEffects.c_str())) {
        json now = LayoutSettingsJson(doc.document_element(), main ? std::string("Default") : preview);
        for (auto& [k, v] : now.items()) r.body[k] = v;
    }
    return r;
}

} // namespace

void RegisterLayoutWiringCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getModelWiring",
                    "How models are wired: controller (\"\" = use start channel, \"No Controller\", or a controller), protocol, port, "
                    "smart remote, chainAfter (the model before it on the port, \"\" = first), DMX channel, the start channel as "
                    "stored, the absolute first/last channel it works out to, port settings and the models whose channels it "
                    "overlaps: overlapCount, the first 5 in overlaps and overlapsTruncated (overlapsDetail lists them all). "
                    "onlyProblems lists only models with overlaps or a start channel that can't be worked out (valid false). "
                    "With controllers (default true) also lists the controllers with the protocols, ports and smart remotes "
                    "each takes.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "models":{"type":"array","items":{"type":"string"},"description":"Only these models (default all)."},
                        "onlyProblems":{"type":"boolean","description":"Only models that overlap others or whose start channel can't be worked out (default false)."},
                        "overlapsDetail":{"type":"boolean","description":"List every overlapping model, not just the first 5 (default false). New models all start at channel 1, so this can be large."},
                        "controllers":{"type":"boolean","description":"Include the controller list (default true)."}}})"),
                    &CmdGetModelWiring, false, false, false });
    SeqAutomationCommand set{ "setModelWiring",
                              "Wire models to controllers as one layout undo step (all or nothing). Per model: controller, protocol, "
                              "port, smartRemote (0 = none), smartRemoteType, chainAfter, dmxChannel (serial protocols), startChannel "
                              "(only with controller \"\": \"1\", \"!controller:1\", \">model:1\", \"@model:1\", \"#universe:1\") and "
                              "portSettings {brightness, gamma, colorOrder, startNulls, endNulls, groupCount, reverse, zigZag; null "
                              "removes}. A model on a controller port gets its start channel from the port and chain, as in the "
                              "app. Replies with each model's resulting channels (overlaps as getModelWiring gives them) and one warning that sums up any overlaps. Needs an edit session asked "
                              "for with \"layout\": true.",
                              nlohmann::json::parse(R"({"type":"object","properties":{
                        "changes":{"type":"array","items":{"type":"object","properties":{
                            "model":{"type":"string"},
                            "controller":{"type":"string"},
                            "protocol":{"type":"string"},
                            "port":{"type":"integer","minimum":0},
                            "smartRemote":{"type":["integer","null"],"minimum":0},
                            "smartRemoteType":{"type":"string"},
                            "chainAfter":{"type":["string","null"]},
                            "dmxChannel":{"type":"integer","minimum":1},
                            "startChannel":{"type":"string"},
                            "portSettings":{"type":"object"}},
                            "required":["model"]}},
                        "label":{"type":"string","description":"The undo step's name."}},
                        "required":["changes"]})"),
                              &CmdSetModelWiring, true, false, false };
    set.layout = true;
    out.push_back(std::move(set));

    out.push_back({ "getModelSets", "List the model sets: models that move together when one is dragged in the layout.",
                    nlohmann::json::parse(R"({"type":"object","properties":{}})"), &CmdGetModelSets, false, false, false });
    SeqAutomationCommand sets{ "setModelSet",
                               "Create, change, rename or delete a model set (models that move together in the layout) as one layout "
                               "undo step. A set needs at least two models and a model is in one set at most: adding it here takes it "
                               "out of its other set, which is removed if left with fewer than two. Needs an edit session asked for "
                               "with \"layout\": true.",
                               nlohmann::json::parse(R"({"type":"object","properties":{
                        "name":{"type":"string","description":"The set; created when there is none of that name."},
                        "members":{"type":"array","items":{"type":"string"},"description":"The set's models (replaces them)."},
                        "addMembers":{"type":"array","items":{"type":"string"}},
                        "removeMembers":{"type":"array","items":{"type":"string"}},
                        "rename":{"type":"string"},
                        "delete":{"type":"boolean"},
                        "label":{"type":"string"}},
                        "required":["name"]})"),
                               &CmdSetModelSet, true, false, false };
    sets.layout = true;
    out.push_back(std::move(sets));

    out.push_back({ "getLayoutSettings",
                    "The layout's canvas size (width, height), 2D/3D mode, and each preview's background: image, brightness "
                    "(0-100), alpha (0-100, 100 opaque) and scaleBackground (stretch to fill). \"Default\" is the main preview; "
                    "the others are the layout groups.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "preview":{"type":"string","description":"Only this preview (default all)."}}})"),
                    &CmdGetLayoutSettings, false, false, false });
    SeqAutomationCommand ls{ "setLayoutSettings",
                             "Set a preview's background (image, brightness, alpha, scaleBackground) and, for the whole layout, the "
                             "canvas width/height and the 2D/3D mode, as one layout undo step. backgroundImage \"\" removes the image; "
                             "callers on other computers may only name files in the show or media folders. Needs an edit session asked "
                             "for with \"layout\": true.",
                             nlohmann::json::parse(R"({"type":"object","properties":{
                        "preview":{"type":"string","description":"\"Default\" (default) or a layout group."},
                        "backgroundImage":{"type":"string"},
                        "backgroundBrightness":{"type":"integer","minimum":0,"maximum":100},
                        "backgroundAlpha":{"type":"integer","minimum":0,"maximum":100},
                        "scaleBackground":{"type":"boolean"},
                        "width":{"type":"integer","minimum":1,"maximum":16384},
                        "height":{"type":"integer","minimum":1,"maximum":16384},
                        "mode":{"type":"string","enum":["2D","3D"]},
                        "label":{"type":"string"}}})"),
                             &CmdSetLayoutSettings, true, false, false };
    ls.layout = true;
    out.push_back(std::move(ls));
}

} // namespace SeqAuto
