/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Layout commands for the controllers themselves: what kinds there are, and
// adding, changing, renaming, ordering and deleting them. The edit is made on
// a private OutputManager loaded from the serialized controllers, through the
// same setters the property editors use, and applied like every other layout
// command (RunShowEdit), so a refused call changes nothing and undo is one step.

#include "SeqAutomationInternal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <map>
#include <set>

#include <nlohmann/json.hpp>
#include <pugixml.hpp>

#include "collab/CollabLayout.h"
#include "controllers/ControllerCaps.h"
#include "models/ControllerObject.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/ControllerNull.h"
#include "outputs/ControllerSerial.h"
#include "outputs/DDPOutput.h"
#include "outputs/OutputManager.h"
#include "outputs/SerialOutput.h"
#include "utils/LayoutObjectId.h"
#include "utils/LayoutRecords.h"
#include "utils/LayoutRenameHints.h"
#include "utils/ShowFileMerge.h"
#include "utils/SpecialOptions.h"
#include "utils/ip_utils.h"
#include "xLightsShowContext.h"

#ifdef SetPort
#undef SetPort // Windows winspool.h defines SetPort as SetPortW
#endif

namespace SeqAuto {

namespace {

using json = nlohmann::json;

const char* const kMulticast = "MULTICAST";
constexpr int kMaxUniverses = 1000; // the property editors' limit

// Every setting, with its JSON type and what it means; the argument schema is built from it.
struct SettingInfo {
    const char* key;
    const char* type;
    const char* description;
};
const SettingInfo kSettings[] = {
    { "name", "string", "Unique name; changing it renames the controller and everything that refers to it." },
    { "description", "string", "Free text." },
    { "vendor", "string", "Vendor, from listControllerTypes; \"\" for none (then no ports or upload are known)." },
    { "model", "string", "The vendor's model." },
    { "variant", "string", "The model's variant (default the first)." },
    { "protocol", "string", "How data is sent: DDP, E131, ArtNet, KINET, OPC, Twinkly, Player Only, or for serial DMX, LOR, Renard... A model may take only some, and picks its preferred one when set." },
    { "ip", "string", "Ethernet (and serial through an FPP): IP address or host name; \"MULTICAST\" for E131 multicast." },
    { "fppProxy", "string", "IP or host name of an FPP that bridges to the controller's network; \"\" for none." },
    { "forceLocalIP", "string", "Send from this address of this computer; \"\" for the default." },
    { "priority", "integer", "E131 priority, 0-100." },
    { "id", "integer", "1-65335, unique; controllers without universes only." },
    { "universe", "integer", "First universe (KINET: port); the others follow it." },
    { "universes", "integer", "How many universes. Only with autoSize off." },
    { "channels", "integer", "Universe protocols: channels in each universe (170, 510 or 512 usually; OPC up to 65535). Others: all the controller's channels, only with autoSize off." },
    { "universePerString", "boolean", "Start each string on its own universe (some models, with autoSize on)." },
    { "kinetVersion", "integer", "KINET version, 1 or 2." },
    { "channelsPerPacket", "integer", "DDP, 1-1440; rarely worth changing." },
    { "keepChannelNumbers", "boolean", "DDP: send xLights' channel numbers instead of starting each controller at 1. FPP needs it on." },
    { "active", "string", "\"Active\", \"Inactive\" (no output) or \"xLights Only\" (output from xLights but not from an uploaded show)." },
    { "autoLayout", "boolean", "Models are placed by port and xLights works out their channels. Needed to wire models to ports with setModelWiring." },
    { "autoSize", "boolean", "The channel count follows the models on the controller. Needs autoLayout." },
    { "autoUpload", "boolean", "Upload the port configuration whenever output to lights is turned on." },
    { "fullxLightsControl", "boolean", "An upload also clears the ports nothing is on." },
    { "defaultBrightness", "integer", "5-100, for ports whose models don't set one (with fullxLightsControl)." },
    { "defaultGamma", "number", "0.1-5, for ports whose models don't set one (with fullxLightsControl)." },
    { "monitor", "boolean", "The show player checks that the controller is reachable." },
    { "suppressDuplicates", "boolean", "Don't resend a frame that is the same as the last one." },
    { "port", "string", "Serial: the port, e.g. \"COM3\", \"/dev/ttyUSB0\", \"NotConnected\"; through an FPP, the port on it (\"ttyUSB0\")." },
    { "speed", "integer", "Serial: baud rate, for the protocols that let you choose." },
    { "prefix", "string", "Generic Serial: bytes sent before the data (\\xNN, \\n...)." },
    { "postfix", "string", "Generic Serial: bytes sent after the data." },
    { "extraProperties", "object", "Settings particular to the model (listControllerTypes with its vendor lists them)." },
};

std::string LowerText(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

std::string TrimText(const std::string& s) {
    const char* ws = " \t\r\n";
    size_t b = s.find_first_not_of(ws);
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(ws) - b + 1);
}

template <class List>
std::string Joined(const List& l) {
    std::string out;
    for (const auto& s : l) {
        if (!s.empty()) out += (out.empty() ? "" : ", ") + s;
    }
    return out;
}

// The entry of `l` that `v` names, whatever its case.
template <class List>
std::optional<std::string> MatchEntry(const List& l, const std::string& v) {
    for (const auto& s : l) {
        if (LowerText(s) == LowerText(v)) return s;
    }
    return std::nullopt;
}

bool HasUniverses(const std::string& protocol) {
    return protocol == OUTPUT_E131 || protocol == OUTPUT_ARTNET || protocol == OUTPUT_KINET || protocol == OUTPUT_OPC || protocol == OUTPUT_xxxETHERNET;
}

std::pair<int, int> UniverseRange(const std::string& protocol) {
    if (protocol == OUTPUT_E131) return { 1, 64000 };
    if (protocol == OUTPUT_ARTNET) return { 0, 32767 };
    if (protocol == OUTPUT_KINET || protocol == OUTPUT_OPC) return { 0, 255 };
    return { 0, 64000 };
}

// The protocols the property editors offer. Deprecated and hidden ones only
// for a controller already on them (`current`).
std::vector<std::string> ProtocolChoices(const std::string& type, const ControllerCaps* caps, const std::string& current) {
    static const std::map<std::string, std::string> ethernet = {
        { "e131", OUTPUT_E131 }, { "artnet", OUTPUT_ARTNET }, { "kinet", OUTPUT_KINET }, { "ddp", OUTPUT_DDP }, { "opc", OUTPUT_OPC },
        { "player only", OUTPUT_PLAYER_ONLY }, { "twinkly", OUTPUT_TWINKLY }, { "zcpp", OUTPUT_ZCPP }, { "xxx ethernet", OUTPUT_xxxETHERNET }
    };
    static const std::map<std::string, std::string> serial = {
        { "dmx", OUTPUT_DMX }, { "lor", OUTPUT_LOR }, { "lor optimised", OUTPUT_LOR_OPT }, { "opendmx", OUTPUT_OPENDMX }, { "pixelnet", OUTPUT_PIXELNET },
        { "openpixelnet", OUTPUT_OPENPIXELNET }, { "pixelnet-open", OUTPUT_OPENPIXELNET }, { "renard", OUTPUT_RENARD }, { "dlight", OUTPUT_DLIGHT },
        { "generic serial", OUTPUT_GENERICSERIAL }, { "genericserial", OUTPUT_GENERICSERIAL }, { "xxx serial", OUTPUT_xxxSERIAL }
    };
    if (type != CONTROLLER_ETHERNET && type != CONTROLLER_SERIAL) return {};
    const bool eth = type == CONTROLLER_ETHERNET;
    const auto& names = eth ? ethernet : serial;
    std::vector<std::string> out;
    auto add = [&](const std::string& p) {
        const bool hidden = p == OUTPUT_ZCPP || ((p == OUTPUT_xxxETHERNET || p == OUTPUT_xxxSERIAL) && SpecialOptions::GetOption("xxx") != "true");
        if (hidden && p != current) return;
        if (std::find(out.begin(), out.end(), p) == out.end()) out.push_back(p);
    };
    if (caps == nullptr) {
        if (eth) {
            for (const char* p : { OUTPUT_E131, OUTPUT_ARTNET, OUTPUT_DDP, OUTPUT_OPC, OUTPUT_KINET, OUTPUT_TWINKLY, OUTPUT_PLAYER_ONLY, OUTPUT_ZCPP, OUTPUT_xxxETHERNET }) add(p);
        } else {
            for (const char* p : { OUTPUT_DMX, OUTPUT_LOR, OUTPUT_LOR_OPT, OUTPUT_OPENDMX, OUTPUT_PIXELNET, OUTPUT_OPENPIXELNET, OUTPUT_RENARD, OUTPUT_DLIGHT, OUTPUT_GENERICSERIAL, OUTPUT_xxxSERIAL }) add(p);
        }
        return out;
    }
    for (const auto& p : caps->GetInputProtocols()) {
        if (auto it = names.find(LowerText(p)); it != names.end()) {
            add(it->second);
        } else if (!eth && LowerText(p) == "ddp-input") {
            for (const auto& s : caps->GetSerialProtocols()) {
                if (auto is = serial.find(LowerText(s)); is != serial.end()) add(is->second);
            }
        }
    }
    return out;
}

std::vector<std::string> ProtocolChoices(const Controller* c) {
    return ProtocolChoices(c->GetType(), c->GetControllerCaps(), c->GetProtocol());
}

bool IsSerialViaFPP(const Controller* c) {
    return c->GetType() == CONTROLLER_SERIAL && c->GetModel() == "FPP";
}

DDPOutput* DdpOf(const Controller* c) {
    return c->GetType() == CONTROLLER_ETHERNET && c->GetProtocol() == OUTPUT_DDP ? dynamic_cast<DDPOutput*>(c->GetFirstOutput()) : nullptr;
}

double Round2(double v) { return std::round(v * 100.0) / 100.0; }

// The settings that apply to `c` as it is now, in the shape setControllers takes.
json SettingsJson(const Controller* c) {
    json j = json::object();
    j["name"] = c->GetName();
    j["description"] = c->GetDescription();
    j["active"] = Controller::DecodeActiveState(c->GetActive());
    j["autoLayout"] = c->IsAutoLayout();
    j["monitor"] = c->IsMonitoring();
    const std::string type = c->GetType();
    const std::string protocol = c->GetProtocol();
    if (type != CONTROLLER_NULL) {
        j["vendor"] = c->GetVendor();
        j["model"] = c->GetModel();
        j["variant"] = c->GetVariant();
        j["protocol"] = protocol;
    }
    // A null controller is resized too, though the editor doesn't show it.
    const bool sizes = c->IsAutoLayout() && (c->SupportsAutoSize() || type == CONTROLLER_NULL || c->IsAutoSize());
    if (sizes) j["autoSize"] = c->IsAutoSize();
    if (c->IsNeedsId()) j["id"] = c->GetId();
    if (c->SupportsAutoUpload()) j["autoUpload"] = c->IsAutoUpload();
    if (c->SupportsSuppressDuplicateFrames()) j["suppressDuplicates"] = c->IsSuppressDuplicateFrames();
    if (c->SupportsFullxLightsControl()) {
        j["fullxLightsControl"] = c->IsFullxLightsControl();
        if (c->IsFullxLightsControl()) {
            if (c->SupportsDefaultBrightness()) j["defaultBrightness"] = c->GetDefaultBrightnessUnderFullControl();
            if (c->SupportsDefaultGamma()) j["defaultGamma"] = Round2(c->GetDefaultGammaUnderFullControl());
        }
    }
    Output* first = c->GetFirstOutput();
    if (auto* eth = dynamic_cast<const ControllerEthernet*>(c)) {
        j["ip"] = eth->GetIP();
        j["forceLocalIP"] = eth->GetControllerForceLocalIP();
        if (eth->IsFPPProxyable()) j["fppProxy"] = eth->GetControllerFPPProxy();
        if (protocol == OUTPUT_E131 || protocol == OUTPUT_ZCPP) j["priority"] = eth->GetPriority();
        if (protocol == OUTPUT_KINET) j["kinetVersion"] = eth->GetVersion();
        if (HasUniverses(protocol) && first != nullptr) {
            j["universe"] = first->GetUniverse();
            j["universes"] = c->GetOutputCount();
            // Mixed sizes have no one value; "universeSizes" reports them.
            if (eth->AllSameSize()) j["channels"] = first->GetChannels();
        } else if (first != nullptr) {
            j["channels"] = first->GetChannels();
        }
        if (eth->SupportsUniversePerString() && eth->IsAutoSize()) j["universePerString"] = eth->IsUniversePerString();
        if (DDPOutput* ddp = DdpOf(c)) {
            j["channelsPerPacket"] = ddp->GetChannelsPerPacket();
            j["keepChannelNumbers"] = ddp->IsKeepChannelNumbers();
        }
    } else if (auto* serial = dynamic_cast<const ControllerSerial*>(c)) {
        std::string port = serial->GetPort();
        if (IsSerialViaFPP(c)) {
            const size_t colon = port.find(':');
            j["ip"] = colon == std::string::npos ? std::string() : port.substr(0, colon);
            if (colon != std::string::npos) port = port.substr(colon + 1);
            j["fppProxy"] = serial->GetControllerFPPProxy();
        }
        j["port"] = port;
        if (IsSerialViaFPP(c) || (serial->GetSerialOutput() != nullptr && serial->GetSerialOutput()->AllowsBaudRateSetting())) j["speed"] = serial->GetSpeed();
        if (protocol == OUTPUT_GENERICSERIAL) {
            j["prefix"] = serial->GetSaveablePreFix();
            j["postfix"] = serial->GetSaveablePostFix();
        }
        if (protocol != OUTPUT_LOR_OPT && first != nullptr) j["channels"] = first->GetChannels();
    } else if (first != nullptr) {
        j["channels"] = first->GetChannels();
    }
    if (ControllerCaps* caps = c->GetControllerCaps()) {
        json extra = json::object();
        for (const auto& p : caps->GetExtraPropertyDefs()) extra[p.name] = c->GetExtraProperty(p.name, p.defaultValue);
        if (!extra.empty()) j["extraProperties"] = extra;
    }
    return j;
}

json ControllerToJson(const Controller* c, int position) {
    json j = json::object();
    j["controller"] = c->GetName();
    j["type"] = c->GetType();
    j["position"] = position;
    j["settings"] = SettingsJson(c);
    if (c->GetType() != CONTROLLER_NULL) j["protocols"] = ProtocolChoices(c);
    j["firstChannel"] = c->GetStartChannel();
    j["lastChannel"] = c->GetEndChannel();
    j["totalChannels"] = c->GetChannels();
    if (c->IsFromBase()) j["fromBase"] = true;
    if (auto* eth = dynamic_cast<const ControllerEthernet*>(c); eth != nullptr && !eth->AllSameSize()) {
        json s = json::array();
        for (const auto* o : c->GetOutputs()) s.push_back(o->GetChannels());
        j["universeSizes"] = s;
    }
    return j;
}

// Reads one setting of the right type; the first wrong one is kept in `err`.
class SettingReader {
public:
    SettingReader(const json& s, std::string at) : _s(s), _at(std::move(at)) {}
    bool Has(const char* k) const { return _s.contains(k); }
    std::string Str(const char* k) {
        if (_s[k].is_string()) return _s[k].get<std::string>();
        return Wrong(k, "a string"), std::string();
    }
    bool Bool(const char* k) {
        std::string err;
        auto v = GetBool(_s, k, err);
        if (!v || !err.empty()) return Wrong(k, "true or false"), false;
        return *v;
    }
    int Int(const char* k, int lo, int hi) {
        int v = 0;
        if (!JsonToInt(_s[k], v) || v < lo || v > hi) return Wrong(k, "a whole number from " + std::to_string(lo) + " to " + std::to_string(hi)), lo;
        return v;
    }
    void Wrong(const std::string& k, const std::string& want) { Fail("'" + k + "' must be " + want + "."); }
    void Fail(const std::string& why) {
        if (err.empty()) err = _at + ": " + why + " Nothing was changed.";
    }
    bool Failed() const { return !err.empty(); }
    std::string err;

private:
    const json& _s;
    std::string _at;
};

void SetVendorModelVariant(Controller* c, SettingReader& in) {
    const std::string type = c->GetType();
    if (type == CONTROLLER_NULL) return in.Fail("a null controller has no vendor or model.");
    bool changed = false;
    if (in.Has("vendor")) {
        const std::string want = TrimText(in.Str("vendor"));
        if (in.Failed()) return;
        const auto vendors = ControllerCaps::GetVendors(type);
        // The stored one may no longer be listed; it can still be sent back.
        const auto vendor = want == c->GetVendor() ? std::optional(want) : MatchEntry(vendors, want);
        if (!vendor) return in.Fail("'" + want + "' isn't a vendor of " + type + " controllers; they are " + Joined(vendors) + ".");
        if (*vendor != c->GetVendor()) {
            c->SetVendor(*vendor);
            c->SetModel("");
            c->SetVariant("");
            changed = true;
        }
    }
    const auto models = ControllerCaps::GetModels(type, c->GetVendor());
    if (in.Has("model")) {
        const std::string want = TrimText(in.Str("model"));
        if (in.Failed()) return;
        const bool same = !changed && want == c->GetModel();
        const auto model = same ? std::optional(want) : MatchEntry(models, want);
        if (!model || (!same && model->empty() && !c->GetVendor().empty())) {
            return in.Fail(c->GetVendor().empty() ? std::string("give the vendor of model '" + want + "' too.")
                                                  : "'" + want + "' isn't a model of " + c->GetVendor() + "; its models are " + Joined(models) + ".");
        }
        if (*model != c->GetModel()) {
            c->SetModel(*model);
            changed = true;
        }
    } else if (changed && !c->GetVendor().empty()) {
        // GetModels starts with a blank entry.
        if (models.size() != 2) return in.Fail("choose a 'model' of " + c->GetVendor() + ": " + Joined(models) + ".");
        c->SetModel(models.back());
    }
    const auto variants = ControllerCaps::GetVariants(type, c->GetVendor(), c->GetModel());
    if (in.Has("variant")) {
        const std::string want = TrimText(in.Str("variant"));
        if (in.Failed()) return;
        const auto variant = !changed && want == c->GetVariant() ? std::optional(want) : MatchEntry(variants, want);
        if (!variant) return in.Fail("'" + want + "' isn't a variant of " + c->GetVendor() + " " + c->GetModel() + "; " + (Joined(variants).empty() ? std::string("it has none.") : "its variants are " + Joined(variants) + "."));
        c->SetVariant(*variant);
    } else if (changed) {
        c->SetVariant(variants.empty() ? std::string() : variants.front());
    }
    if (changed) {
        const ControllerCaps* caps = c->GetControllerCaps();
        if (caps != nullptr && caps->IsPlayerOnly() && c->GetActive() == Controller::ACTIVESTATE::ACTIVE) c->SetActive("xLights Only");
    }
}

void SetProtocolOf(Controller* c, const std::string& protocol) {
    if (auto* eth = dynamic_cast<ControllerEthernet*>(c)) {
        eth->SetProtocol(protocol);
        // Player Only has no outputs to convert.
        if (HasUniverses(protocol) && eth->GetOutputCount() == 0) eth->AddOutput();
    } else if (auto* serial = dynamic_cast<ControllerSerial*>(c)) {
        serial->SetProtocol(protocol);
    }
}

// SetProtocol keeps the old universes as they were; brings those the new
// protocol can't have (their numbers, or their size) into its range.
void FitUniverses(ControllerEthernet* eth, SettingReader& in, std::vector<std::string>& warnings) {
    const std::string protocol = eth->GetProtocol();
    if (!HasUniverses(protocol) || eth->GetFirstOutput() == nullptr) return;
    const auto [lo, hi] = UniverseRange(protocol);
    const int most = eth->GetFirstOutput()->GetMaxChannels();
    const auto outputs = eth->GetOutputs();
    if (std::any_of(outputs.begin(), outputs.end(), [&](auto* o) { return o->GetChannels() > most; })) {
        constexpr int kSize = 510;
        const int count = (eth->GetChannels() + kSize - 1) / kSize;
        while (eth->GetOutputCount() < count) eth->AddOutput();
        eth->RemoveTrailingOutputs(count);
        int u = eth->GetFirstOutput()->GetUniverse();
        for (auto* o : eth->GetOutputs()) {
            o->SetChannels(kSize);
            o->SetUniverse(u++);
        }
        if (!in.Has("universes") && !in.Has("channels")) warnings.push_back("'" + eth->GetName() + "': its universes were too large for " + protocol + ", so it now has " + std::to_string(count) + " of " + std::to_string(kSize) + " channels.");
    }
    const auto now = eth->GetOutputs();
    if (std::all_of(now.begin(), now.end(), [&, lo = lo, hi = hi](auto* o) { return o->GetUniverse() >= lo && o->GetUniverse() <= hi; })) return;
    if (!in.Has("universes") && lo + eth->GetOutputCount() - 1 > hi) return in.Fail(protocol + " can't have " + std::to_string(eth->GetOutputCount()) + " universes.");
    int u = lo;
    for (auto* o : now) o->SetUniverse(u++);
    if (!in.Has("universe")) warnings.push_back("'" + eth->GetName() + "': " + protocol + " can't have the universes it had, so they now start at " + std::to_string(lo) + ".");
}

void SetProtocolSetting(Controller* c, SettingReader& in) {
    const auto choices = ProtocolChoices(c);
    if (in.Has("protocol")) {
        const std::string want = TrimText(in.Str("protocol"));
        if (in.Failed()) return;
        auto match = MatchEntry(choices, want);
        std::string plain = LowerText(want);
        plain.erase(std::remove(plain.begin(), plain.end(), '.'), plain.end());
        if (!match && plain == "sacn") match = MatchEntry(choices, OUTPUT_E131);
        if (!match) match = MatchEntry(choices, plain);
        if (!match) return in.Fail("'" + want + "' isn't a protocol " + (c->GetVendor().empty() ? std::string("controllers of this type") : c->GetVendor() + " " + c->GetModel()) + " can use: " + Joined(choices) + ".");
        if (*match != c->GetProtocol()) SetProtocolOf(c, *match);
    } else if (!choices.empty() && std::find(choices.begin(), choices.end(), c->GetProtocol()) == choices.end()) {
        if (choices.size() != 1) return in.Fail(c->GetVendor() + " " + c->GetModel() + " doesn't take " + c->GetProtocol() + "; choose a 'protocol': " + Joined(choices) + ".");
        SetProtocolOf(c, choices.front());
    }
}

void SetAddress(Controller* c, SettingReader& in) {
    const std::string ip = TrimText(in.Str("ip"));
    if (in.Failed()) return;
    const bool multicast = LowerText(ip) == "multicast";
    if (multicast && c->GetProtocol() != OUTPUT_E131 && c->GetProtocol() != OUTPUT_ZCPP) return in.Fail("only E131 can be multicast.");
    if (!multicast && !ip.empty() && !ip_utils::IsIPValidOrHostname(ip)) return in.Fail("'" + ip + "' isn't an IP address or host name.");
    if (auto* eth = dynamic_cast<ControllerEthernet*>(c)) {
        eth->SetIP(multicast ? std::string(kMulticast) : ip);
    } else if (auto* serial = dynamic_cast<ControllerSerial*>(c)) {
        std::string port = serial->GetPort();
        if (const size_t colon = port.find(':'); colon != std::string::npos) port = port.substr(colon + 1);
        serial->SetPort(ip + ":" + port);
    }
}

void SetUniverses(ControllerEthernet* eth, SettingReader& in) {
    const ControllerCaps* caps = eth->GetControllerCaps();
    if (in.Has("channels")) {
        int lo = 1, hi = eth->GetFirstOutput()->GetMaxChannels();
        // The models' limits are for DMX sized universes, which OPC doesn't have.
        if (caps != nullptr && eth->GetProtocol() != OUTPUT_OPC) {
            if (caps->GetMaxInputUniverseChannels() > 0) hi = std::min(hi, caps->GetMaxInputUniverseChannels());
            lo = std::clamp(caps->GetMinInputUniverseChannels(), 1, hi);
        }
        const int channels = in.Int("channels", lo, hi);
        if (in.Failed()) return;
        for (auto* o : eth->GetOutputs()) o->SetChannels(channels);
        eth->SetForceSizes(false);
    }
    const auto [lo, hi] = UniverseRange(eth->GetProtocol());
    int first = eth->GetFirstOutput()->GetUniverse();
    int count = eth->GetOutputCount();
    if (in.Has("universe")) first = in.Int("universe", lo, hi);
    if (in.Has("universes")) {
        const int most = caps != nullptr && caps->GetMaxInputE131Universes() > 0 ? caps->GetMaxInputE131Universes() : kMaxUniverses;
        count = in.Int("universes", 1, most);
    }
    if (in.Failed()) return;
    if ((in.Has("universe") || in.Has("universes")) && first + count - 1 > hi) return in.Fail("universes " + std::to_string(first) + " to " + std::to_string(first + count - 1) + " go past " + std::to_string(hi) + ", the last one " + eth->GetProtocol() + " has.");
    while (eth->GetOutputCount() < count) eth->AddOutput();
    eth->RemoveTrailingOutputs(count);
    if (in.Has("universe")) {
        int u = first;
        for (auto* o : eth->GetOutputs()) o->SetUniverse(u++);
    }
}

void SetTotalChannels(Controller* c, SettingReader& in) {
    Output* first = c->GetFirstOutput();
    int most = first->GetMaxChannels();
    auto* serial = dynamic_cast<ControllerSerial*>(c);
    if (serial != nullptr) {
        if (serial->GetSerialOutput() != nullptr) most = serial->GetSerialOutput()->GetMaxChannels();
        if (const ControllerCaps* caps = c->GetControllerCaps(); caps != nullptr && caps->GetMaxSerialPortChannels() > 0) most = std::min(most, caps->GetMaxSerialPortChannels());
    }
    const int channels = in.Int("channels", 1, std::max(1, most));
    if (in.Failed()) return;
    if (serial != nullptr) serial->SetChannels(channels);
    else first->SetChannels(channels);
}

void SetExtraProperties(Controller* c, const json& given, SettingReader& in) {
    if (!given.is_object()) return in.Wrong("extraProperties", "an object");
    const auto defs = c->GetControllerCaps()->GetExtraPropertyDefs();
    for (const auto& [key, val] : given.items()) {
        auto def = std::find_if(defs.begin(), defs.end(), [&k = key](const auto& d) { return d.name == k; });
        if (def == defs.end()) {
            std::vector<std::string> names;
            for (const auto& d : defs) names.push_back(d.name);
            return in.Fail("extraProperties has no '" + key + "' for this model; it has " + Joined(names) + ".");
        }
        auto text = ScalarToString(val);
        if (!text) return in.Wrong("extraProperties." + key, "a string");
        if (def->type == "Enum") {
            text = MatchEntry(def->values, *text);
            if (!text) return in.Wrong("extraProperties." + key, "one of " + Joined(def->values));
        }
        (void)c->SetExtraProperty(key, *text);
    }
}

// Applies `s` to `c`, which `om` holds. Settings that decide which others
// exist (vendor, protocol, auto size...) go first, so what is given explicitly
// wins over what choosing a model sets.
std::string ApplySettings(OutputManager& om, Controller* c, const json& s, const std::string& at, std::vector<std::string>& warnings) {
    SettingReader in(s, at);
    for (const auto& [key, val] : s.items()) {
        if (std::none_of(std::begin(kSettings), std::end(kSettings), [&k = key](const SettingInfo& i) { return k == i.key; })) {
            std::vector<std::string> keys;
            for (const auto& i : kSettings) keys.push_back(i.key);
            in.Fail("'" + key + "' isn't a controller setting; they are " + Joined(keys) + ".");
            return in.err;
        }
        if (val.is_null()) {
            in.Fail("'" + key + "' can't be null; leave it out to keep it.");
            return in.err;
        }
    }

    if (in.Has("name")) {
        const std::string name = TrimText(in.Str("name"));
        if (!in.Failed() && name != c->GetName()) {
            // A ':' ends the name in a "!controller:channel" start channel.
            if (name.empty() || name == NO_CONTROLLER || name == USE_START_CHANNEL || name.find(':') != std::string::npos) in.Fail("'" + name + "' can't be a controller's name (it can't be blank, \"" NO_CONTROLLER "\" or hold a ':').");
            else if (om.GetController(name) != nullptr) in.Fail("there is already a controller named '" + name + "'.");
            else c->SetName(name);
        }
    }
    // Before the model, whose preferred protocol is only taken with auto layout on.
    if (!in.Failed() && in.Has("autoLayout")) {
        const bool on = in.Bool("autoLayout");
        if (!in.Failed()) {
            c->SetAutoLayout(on);
            if (!on) c->SetAutoSize(false, nullptr);
        }
    }
    const std::string oldIP = c->GetIP();
    const std::string oldVMV = c->GetVMV();
    const std::string oldProtocol = c->GetProtocol();
    if (!in.Failed() && (in.Has("vendor") || in.Has("model") || in.Has("variant"))) SetVendorModelVariant(c, in);
    // Sent back as they were, neither is checked: the model may no longer list the protocol.
    if (!in.Failed() && (c->GetVMV() != oldVMV || (in.Has("protocol") && s["protocol"] != oldProtocol))) {
        if (c->GetType() == CONTROLLER_NULL) in.Fail("a null controller has no protocol.");
        else SetProtocolSetting(c, in);
    }
    if (auto* e = dynamic_cast<ControllerEthernet*>(c); e != nullptr && !in.Failed() && c->GetProtocol() != oldProtocol) FitUniverses(e, in, warnings);
    // Before the address, so one that is made inactive isn't looked up.
    if (!in.Failed() && in.Has("active") && s["active"] != Controller::DecodeActiveState(c->GetActive())) {
        const auto state = MatchEntry(std::vector<std::string>{ "Active", "Inactive", "xLights Only" }, in.Str("active"));
        if (state) c->SetActive(*state);
        else in.Wrong("active", "\"Active\", \"Inactive\" or \"xLights Only\"");
    }
    // Before autoSize, which a controller sharing its address can't have.
    if (!in.Failed() && in.Has("ip")) {
        const json had = SettingsJson(c);
        if (had.contains("ip") && had["ip"] != s["ip"]) SetAddress(c, in);
    }
    if (!in.Failed() && in.Has("autoSize")) {
        const bool on = in.Bool("autoSize");
        if (!in.Failed() && on != c->IsAutoSize()) {
            if (on && !SettingsJson(c).contains("autoSize")) in.Fail(c->IsAutoLayout() ? "this controller can't be auto sized." : "autoSize needs autoLayout on.");
            else c->SetAutoSize(on, nullptr);
        }
    }
    if (!in.Failed() && in.Has("fullxLightsControl") && c->SupportsFullxLightsControl()) {
        const bool on = in.Bool("fullxLightsControl");
        if (!in.Failed()) c->SetFullxLightsControl(on);
    }
    if (in.Failed()) return in.err;

    // What is left only applies to some controllers; one that is already as
    // asked is left alone, so settings can be read, edited and sent back.
    const json now = SettingsJson(c);
    json rest = json::object();
    for (const auto& [key, val] : s.items()) {
        static const std::set<std::string> done = { "name", "vendor", "model", "variant", "protocol", "autoLayout", "autoSize", "active" };
        if (done.count(key) || (key == "ip" && now.contains(key))) continue;
        const bool mixedSizes = key == "channels" && HasUniverses(c->GetProtocol()) && c->GetFirstOutput() != nullptr;
        if (!now.contains(key) && !mixedSizes) {
            std::string why = "'" + key + "' doesn't apply to this controller (" + c->GetType() + (c->GetProtocol().empty() ? "" : ", " + c->GetProtocol()) + ")";
            if (key == "defaultBrightness" || key == "defaultGamma") why += ", or only with fullxLightsControl on";
            if (key == "id") why += "; it has universes instead";
            in.Fail(why + ".");
            return in.err;
        }
        if (!now.contains(key) || now[key] != val) rest[key] = val;
    }
    SettingReader r(rest, at);
    auto* eth = dynamic_cast<ControllerEthernet*>(c);
    auto* serial = dynamic_cast<ControllerSerial*>(c);
    const bool universes = HasUniverses(c->GetProtocol());
    if (c->IsAutoSize() && (r.Has("universes") || (r.Has("channels") && !universes))) {
        r.Fail(std::string("'") + (r.Has("universes") ? "universes" : "channels") + "' follows the models while autoSize is on; set autoSize false to choose it.");
        return r.err;
    }

    // Where universes can follow the strings, an auto size starts its universes
    // again from 1 unless they do, and works out their size either way.
    if (eth != nullptr && universes && c->IsAutoSize() && eth->SupportsUniversePerString() && (r.Has("universe") || r.Has("channels"))) {
        const bool perString = r.Has("universePerString") ? r.Bool("universePerString") : eth->IsUniversePerString();
        if (r.Has("channels")) r.Fail("this controller's universe size is worked out while autoSize is on; set autoSize false to choose 'channels'.");
        else if (!perString) r.Fail("this controller's universes start at 1 while autoSize is on without universePerString; set universePerString true or autoSize false to choose 'universe'.");
        if (r.Failed()) return r.err;
    }

    if (r.Has("description")) c->SetDescription(TrimText(r.Str("description")));
    if (r.Has("fppProxy")) {
        const std::string proxy = TrimText(r.Str("fppProxy"));
        if (!proxy.empty() && !ip_utils::IsIPValidOrHostname(proxy)) r.Fail("fppProxy '" + proxy + "' isn't an IP address or host name.");
        else if (!proxy.empty() && proxy == c->GetIP()) r.Fail("a controller can't be its own FPP proxy.");
        else if (eth != nullptr) eth->SetFPPProxy(proxy);
        else serial->SetFPPProxy(proxy);
    }
    // The proxy it had can be the address it was just given.
    if (!r.Failed() && c->GetIP() != oldIP && now.contains("fppProxy") && !c->GetIP().empty() && c->GetControllerFPPProxy() == c->GetIP()) r.Fail("a controller can't be its own FPP proxy; change 'fppProxy' too.");
    if (r.Has("forceLocalIP")) {
        const std::string ip = TrimText(r.Str("forceLocalIP"));
        const auto ips = ip_utils::GetLocalIPs();
        if (!ip.empty() && std::find(ips.begin(), ips.end(), ip) == ips.end()) r.Fail("forceLocalIP '" + ip + "' isn't an address of this computer (" + Joined(ips) + ").");
        else eth->SetForceLocalIP(ip);
    }
    if (r.Has("priority")) {
        const int v = r.Int("priority", 0, 100);
        if (!r.Failed()) eth->SetPriority(v);
    }
    if (r.Has("kinetVersion")) {
        const int v = r.Int("kinetVersion", 1, 2);
        if (!r.Failed()) eth->SetVersion(v);
    }
    if (r.Has("id")) {
        const int v = r.Int("id", 1, 65335);
        if (!r.Failed() && om.IsIDUsed(v, c)) r.Fail("id " + std::to_string(v) + " is used by another controller (" + std::to_string(om.UniqueId()) + " is free).");
        if (!r.Failed()) c->SetId(v);
    }
    if (!r.Failed() && (r.Has("universe") || r.Has("universes") || r.Has("channels"))) {
        if (universes) SetUniverses(eth, r);
        else SetTotalChannels(c, r);
    }
    if (r.Has("universePerString")) {
        const bool v = r.Bool("universePerString");
        if (!r.Failed()) eth->SetUniversePerString(v);
    }
    if (r.Has("channelsPerPacket")) {
        const int v = r.Int("channelsPerPacket", 1, 1440);
        if (!r.Failed()) DdpOf(c)->SetChannelsPerPacket(v);
    }
    if (r.Has("keepChannelNumbers")) {
        const bool v = r.Bool("keepChannelNumbers");
        if (!r.Failed()) DdpOf(c)->SetKeepChannelNumber(v);
        if (!r.Failed() && !v && c->GetVendor() == "FPP") warnings.push_back("'" + c->GetName() + "': many FPP setups don't work with keepChannelNumbers off; sequences uploaded with FPP Connect won't play correctly.");
    }
    if (r.Has("autoUpload")) c->SetAutoUpload(r.Bool("autoUpload"));
    if (r.Has("monitor")) c->SetMonitoring(r.Bool("monitor"));
    if (r.Has("suppressDuplicates")) c->SetSuppressDuplicateFrames(r.Bool("suppressDuplicates"));
    if (r.Has("defaultBrightness")) c->SetDefaultBrightnessUnderFullControl(r.Int("defaultBrightness", 5, 100));
    if (r.Has("defaultGamma")) {
        const json& v = rest["defaultGamma"];
        if (!v.is_number() || !(v.get<double>() >= 0.1 && v.get<double>() <= 5.0)) r.Wrong("defaultGamma", "a number from 0.1 to 5");
        else c->SetDefaultGammaUnderFullControl(v.get<float>());
    }
    if (r.Has("port")) {
        std::string port = TrimText(r.Str("port"));
        if (port.empty() || (IsSerialViaFPP(c) && port.find(':') != std::string::npos)) r.Wrong("port", "the name of a serial port");
        if (!r.Failed()) {
            const std::string old = serial->GetPort();
            if (IsSerialViaFPP(c)) port = (old.find(':') == std::string::npos ? std::string(":") : old.substr(0, old.find(':') + 1)) + port;
            serial->SetPort(port);
        }
    }
    if (r.Has("speed")) {
        const int v = r.Int("speed", 0, 100000000);
        const auto speeds = SerialOutput::GetPossibleBaudRates();
        // An FPP's port may be SPI or I2C, where it is a clock or an address.
        if (!r.Failed() && !IsSerialViaFPP(c) && std::find(speeds.begin(), speeds.end(), std::to_string(v)) == speeds.end()) r.Wrong("speed", "one of " + Joined(speeds));
        if (!r.Failed()) serial->SetSpeed(v);
    }
    if (r.Has("prefix")) serial->SetPrefix(r.Str("prefix"));
    if (r.Has("postfix")) serial->SetPostfix(r.Str("postfix"));
    if (r.Has("extraProperties") && !r.Failed()) SetExtraProperties(c, rest["extraProperties"], r);
    return r.err;
}

// What is allowed but likely not meant, for the controllers a call touched.
void AddWarnings(const OutputManager& om, const std::vector<std::string>& names, std::vector<std::string>& warnings) {
    std::set<const Controller*> seen; // each pair is reported once
    for (const auto& name : names) {
        const Controller* c = om.GetController(name);
        if (c == nullptr || !seen.insert(c).second) continue;
        const std::string who = "'" + name + "'";
        if (c->IsFromBase()) warnings.push_back(who + " comes from the base show folder, so the next update from there replaces changes made here.");
        if (c->GetProtocol() == OUTPUT_E131 && c->IsAutoSize() && c->GetFirstOutput() != nullptr) {
            const int size = c->GetFirstOutput()->GetChannels();
            if (size != 170 && size != 510 && size != 512) warnings.push_back(who + ": auto size works best with 170, 510 or 512 channels per universe, not " + std::to_string(size) + ".");
        }
        const bool needsIP = (c->GetType() == CONTROLLER_ETHERNET && c->GetProtocol() != OUTPUT_PLAYER_ONLY) || IsSerialViaFPP(c);
        if (needsIP && c->GetIP().empty()) warnings.push_back(who + " has no ip yet, so nothing can be sent to it.");
        const auto* serial = dynamic_cast<const ControllerSerial*>(c);
        for (const Controller* o : om.GetControllers()) {
            if (seen.count(o)) continue;
            if (serial != nullptr) {
                const auto* other = dynamic_cast<const ControllerSerial*>(o);
                if (other != nullptr && serial->GetPort() == other->GetPort() && serial->GetPort() != "NotConnected" && !(IsSerialViaFPP(c) && c->GetIP().empty())) warnings.push_back(who + " and '" + o->GetName() + "' use the same serial port.");
                continue;
            }
            if (c->GetType() != CONTROLLER_ETHERNET || o->GetType() != CONTROLLER_ETHERNET || c->GetIP().empty() || c->GetIP() != o->GetIP()) continue;
            if (c->GetProtocol() == OUTPUT_DDP || c->GetProtocol() == OUTPUT_ZCPP || o->GetProtocol() == OUTPUT_DDP || o->GetProtocol() == OUTPUT_ZCPP) {
                warnings.push_back(who + " and '" + o->GetName() + "' have the same ip; a " + (c->GetProtocol() == OUTPUT_ZCPP || o->GetProtocol() == OUTPUT_ZCPP ? "ZCPP" : "DDP") + " controller needs its own.");
            } else if (HasUniverses(c->GetProtocol()) && c->GetProtocol() == o->GetProtocol() && c->GetOutputCount() > 0 && o->GetOutputCount() > 0) {
                const int a = c->GetFirstOutput()->GetUniverse(), b = o->GetFirstOutput()->GetUniverse();
                if (a < b + o->GetOutputCount() && b < a + c->GetOutputCount()) warnings.push_back(who + " and '" + o->GetName() + "' send the same universes to " + c->GetIP() + ".");
            }
        }
    }
}

// Start channels written as "#ip:universe:channel" follow the address. `was` is
// each controller's address before the call; all are moved at once, so two
// controllers can swap addresses. One another controller still has stays.
void FollowAddresses(pugi::xml_node root, const std::map<const Controller*, std::string>& was) {
    std::map<std::string, std::set<std::string>> now;
    for (const auto& [c, ip] : was) now[ip].insert(c->GetIP());
    std::map<std::string, std::string> moved;
    for (const auto& [ip, to] : now) {
        if (to.size() == 1 && *to.begin() != ip && ip_utils::IsIPValid(ip) && ip_utils::IsIPValid(*to.begin())) moved[ip] = *to.begin();
    }
    if (moved.empty()) return;
    for (pugi::xml_node m : root.child("models").children("model")) {
        for (pugi::xml_attribute a : m.attributes()) {
            if (std::string_view(a.name()) != "StartChannel" && !LayoutRecords::IsStringStartChannelAttribute(a.name())) continue;
            const std::string sc = a.value();
            const size_t colon = sc.find(':');
            if (sc.empty() || sc[0] != '#' || colon == std::string::npos) continue;
            if (auto it = moved.find(sc.substr(1, colon - 1)); it != moved.end()) a.set_value(("#" + it->second + sc.substr(colon)).c_str());
        }
    }
}

void FollowRename(pugi::xml_node root, const std::string& from, const std::string& to, const std::string& id) {
    ShowFileMerge::RenameControllerReferences(root, from, to);
    for (pugi::xml_node o : root.child("view_objects").children("view_object")) {
        if (o.attribute("Controller").as_string() == to && o.attribute("name").as_string() == ControllerObject::ObjectNameFor(from)) {
            LayoutRecords::SetAttribute(o, "name", ControllerObject::ObjectNameFor(to));
        }
    }
    LayoutRenameHints hints;
    hints.Load(root.child(LayoutRenameHints::SECTION));
    hints.Add({ LayoutRenameHints::TYPE_CONTROLLER, from, to, std::time(nullptr), id });
    hints.WriteTo(root);
}

// Takes every model off a controller that is going, as Model::DeleteController
// does, and removes its box in the layout. Returns the models.
std::vector<std::string> DetachController(pugi::xml_node root, const std::string& name) {
    std::vector<std::string> models;
    for (pugi::xml_node m : root.child("models").children("model")) {
        bool touched = false;
        if (m.attribute("Controller").as_string() == name) {
            LayoutRecords::SetAttribute(m, "Controller", NO_CONTROLLER);
            LayoutRecords::SetAttribute(m, "StartChannel", "1");
            m.remove_attribute("ModelChain");
            if (pugi::xml_attribute port = m.child("ControllerConnection").attribute("Port")) port.set_value("0");
            touched = true;
        }
        for (pugi::xml_attribute a : m.attributes()) {
            if (std::string_view(a.name()) != "StartChannel" && !LayoutRecords::IsStringStartChannelAttribute(a.name())) continue;
            const std::string sc = TrimText(a.value());
            if (sc.empty() || sc[0] != '!' || TrimText(sc.substr(1, sc.find(':') == std::string::npos ? std::string::npos : sc.find(':') - 1)) != name) continue;
            a.set_value("1");
            touched = true;
        }
        if (touched) models.push_back(m.attribute("name").as_string());
    }
    pugi::xml_node objects = root.child("view_objects");
    for (pugi::xml_node o = objects.child("view_object"); o;) {
        pugi::xml_node next = o.next_sibling("view_object");
        if (o.attribute("Controller").as_string() == name) objects.remove_child(o);
        o = next;
    }
    return models;
}

OutputManager& LiveOutputs(ISeqAutomationHost& host) {
    return *host.Show().AllModels.GetOutputManager();
}

json DescribeControllers(ISeqAutomationHost& host, const std::vector<std::string>* names) {
    json list = json::array();
    int position = 0;
    for (const Controller* c : LiveOutputs(host).GetControllers()) {
        ++position;
        if (names == nullptr || std::find(names->begin(), names->end(), c->GetName()) != names->end()) list.push_back(ControllerToJson(c, position));
    }
    return list;
}

// Runs `edit` on a private copy of the controllers and applies the outcome.
// `touched` are the controllers to report.
SeqAutomationResult RunControllerEdit(ISeqAutomationHost& host, const std::string& label, std::vector<std::string>& touched,
                                      const std::function<SeqAutomationResult(pugi::xml_node root, OutputManager& om, std::vector<std::string>& warnings)>& edit) {
    std::vector<std::string> warnings;
    SeqAutomationResult r = RunShowEdit(
        host, label,
        [&](pugi::xml_node root, std::string& networks) -> SeqAutomationResult {
            OutputManager om;
            if (!om.LoadFromText(host.Show().showDirectory, networks, false)) return Error(500, "The controllers in memory could not be read.");
            auto res = edit(root, om, warnings);
            if (res.code >= 400) return res;
            AddWarnings(om, touched, warnings);
            networks = om.SaveToString();
            return res;
        },
        [&host](const Collab::LayoutFiles& applied, Collab::LayoutFiles& settled) { return SettleControllerStarts(host, applied, settled); });
    if (r.code >= 400) return r;
    r.body["controllers"] = DescribeControllers(host, &touched);
    for (const auto& w : warnings) r.body["warnings"].push_back(w);
    return r;
}

// The 1-based "position" of an entry, 0 when it has none.
std::string ReadPosition(const json& e, int count, int& position) {
    position = 0;
    if (!e.contains("position")) return {};
    if (!JsonToInt(e["position"], position) || position < 1 || position > count) return "'position' must be a whole number from 1 to " + std::to_string(count) + ".";
    return {};
}

std::string UnknownKey(const json& e, const std::set<std::string>& keys) {
    for (const auto& [key, val] : e.items()) {
        if (!keys.count(key)) return "'" + key + "' isn't expected here; controller settings go in 'settings'.";
    }
    return {};
}

// ---- commands --------------------------------------------------------------

json VariantJson(const std::string& type, const ControllerCaps* caps) {
    json j = json::object();
    j["variant"] = caps->GetVariantName();
    j["protocols"] = ProtocolChoices(type, caps, "");
    if (const std::string p = caps->GetPreferredInputProtocol(); !p.empty()) j["preferredProtocol"] = p;
    auto count = [&](const char* key, int v) {
        if (v > 0) j[key] = v;
    };
    count("maxPixelPort", caps->GetMaxPixelPort());
    if (caps->GetMaxPixelPort() > 0) count("maxPixelPortChannels", caps->GetMaxPixelPortChannels());
    count("maxSerialPort", caps->GetMaxSerialPort());
    if (caps->GetMaxSerialPort() > 0) count("maxSerialPortChannels", caps->GetMaxSerialPortChannels());
    count("maxPWMPort", caps->GetMaxPWMPort());
    count("maxVirtualMatrixPort", caps->GetMaxVirtualMatrixPort());
    count("maxLEDPanelMatrixPort", caps->GetMaxLEDPanelMatrixPort());
    count("maxUniverses", caps->GetMaxInputE131Universes());
    count("smartRemotes", caps->GetSmartRemoteCount());
    j["autoLayout"] = caps->SupportsAutoLayout();
    j["upload"] = caps->SupportsUpload();
    json extra = json::array();
    for (const auto& p : caps->GetExtraPropertyDefs()) {
        json e = { { "name", p.name }, { "label", p.label }, { "default", p.defaultValue } };
        if (p.type == "Enum") e["values"] = p.values;
        extra.push_back(e);
    }
    if (!extra.empty()) j["extraProperties"] = extra;
    return j;
}

SeqAutomationResult CmdListControllerTypes(ISeqAutomationHost&, const json& args) {
    std::string err;
    const std::string type = StringOr(args, "type", CONTROLLER_ETHERNET, err);
    const std::string wanted = StringOr(args, "vendor", "", err);
    if (!err.empty()) return BadArgs(err);
    const auto kind = MatchEntry(std::vector<std::string>{ CONTROLLER_ETHERNET, CONTROLLER_SERIAL, CONTROLLER_NULL }, type);
    if (!kind) return BadArgs("'type' must be \"Ethernet\", \"Serial\" or \"Null\".");
    json body = json::object();
    body["type"] = *kind;
    if (*kind == CONTROLLER_NULL) {
        body["msg"] = "A null controller only takes up channels; nothing is sent. It has no vendor or protocol.";
        return Ok(body);
    }
    const auto vendors = ControllerCaps::GetVendors(*kind);
    if (wanted.empty()) {
        json list = json::array();
        for (const auto& v : vendors) {
            if (v.empty()) continue;
            json models = json::array();
            for (const auto& m : ControllerCaps::GetModels(*kind, v)) {
                if (!m.empty()) models.push_back(m);
            }
            list.push_back({ { "vendor", v }, { "models", models } });
        }
        body["vendors"] = list;
        body["protocols"] = ProtocolChoices(*kind, nullptr, "");
        body["msg"] = "Pass a vendor for its models' variants, protocols, ports and extra properties. 'protocols' are for a controller with no vendor.";
        return Ok(body);
    }
    const auto vendor = MatchEntry(vendors, wanted);
    if (!vendor) return NotFound("'" + wanted + "' isn't a vendor of " + *kind + " controllers; they are " + Joined(vendors) + ".");
    json models = json::array();
    for (const auto& m : ControllerCaps::GetModels(*kind, *vendor)) {
        if (m.empty()) continue;
        json variants = json::array();
        for (const auto& v : ControllerCaps::GetVariants(*kind, *vendor, m)) {
            if (const ControllerCaps* caps = ControllerCaps::GetControllerConfig(*vendor, m, v)) variants.push_back(VariantJson(*kind, caps));
        }
        models.push_back({ { "model", m }, { "variants", variants } });
    }
    body["vendor"] = *vendor;
    body["models"] = models;
    return Ok(body);
}

SeqAutomationResult CmdGetControllerSettings(ISeqAutomationHost& host, const json& args) {
    std::string err;
    auto names = GetStringList(args, "names", err);
    if (!err.empty()) return BadArgs(err);
    if (names) {
        for (auto& n : *names) {
            const Controller* c = LiveOutputs(host).GetController(n);
            if (c == nullptr) return NotFound("No controller named '" + n + "'.");
            n = c->GetName();
        }
    }
    json body = json::object();
    body["controllers"] = DescribeControllers(host, names ? &*names : nullptr);
    return Ok(body);
}

SeqAutomationResult CmdAddControllers(ISeqAutomationHost& host, const json& args) {
    if (!args.contains("controllers") || !args["controllers"].is_array() || args["controllers"].empty()) {
        return BadArgs("'controllers' is required: [{\"type\":\"Ethernet\", \"settings\":{\"name\":..., \"vendor\":..., \"model\":..., \"ip\":...}}, ...].");
    }
    const json list = args["controllers"];
    std::vector<std::string> added;
    return RunControllerEdit(host, LabelOr(args, list.size() == 1 ? "Add controller" : "Add controllers"), added,
                             [&](pugi::xml_node, OutputManager& om, std::vector<std::string>& warnings) -> SeqAutomationResult {
        for (size_t i = 0; i < list.size(); ++i) {
            const json& e = list[i];
            const std::string at = "controllers[" + std::to_string(i) + "]";
            if (!e.is_object()) return BadArgs(at + " must be an object.");
            if (std::string why = UnknownKey(e, { "type", "position", "settings" }); !why.empty()) return BadArgs(at + ": " + why);
            std::string err;
            const std::string type = StringOr(e, "type", CONTROLLER_ETHERNET, err);
            if (!err.empty()) return BadArgs(at + ": " + err);
            const json settings = e.value("settings", json::object());
            if (!settings.is_object()) return BadArgs(at + ": 'settings' must be an object.");
            int position = 0;
            if (std::string why = ReadPosition(e, (int)om.GetControllers().size() + 1, position); !why.empty()) return BadArgs(at + ": " + why);
            const auto kind = MatchEntry(std::vector<std::string>{ CONTROLLER_ETHERNET, CONTROLLER_SERIAL, CONTROLLER_NULL }, type);
            if (!kind) return BadArgs(at + ": 'type' must be \"Ethernet\", \"Serial\" or \"Null\".");
            Controller* c = nullptr;
            if (*kind == CONTROLLER_ETHERNET) c = new ControllerEthernet(&om);
            else if (*kind == CONTROLLER_SERIAL) c = new ControllerSerial(&om);
            else c = new ControllerNull(&om);
            if (*kind == CONTROLLER_SERIAL) {
                // Starts as an FPP on Apple systems only; a show is the same everywhere.
                c->SetVendor("");
                c->SetModel("");
            }
            om.AddController(c, position == 0 ? -1 : position - 1);
            if (std::string why = ApplySettings(om, c, settings, at, warnings); !why.empty()) return BadArgs(why);
            added.push_back(c->GetName());
        }
        return Ok();
    });
}

SeqAutomationResult CmdSetControllers(ISeqAutomationHost& host, const json& args) {
    if (!args.contains("changes") || !args["changes"].is_array() || args["changes"].empty()) {
        return BadArgs("'changes' is required: [{\"controller\":..., \"settings\":{...}, \"position\":...}, ...].");
    }
    const json changes = args["changes"];
    std::vector<std::string> touched;
    return RunControllerEdit(host, LabelOr(args, changes.size() == 1 ? "Change controller" : "Change controllers"), touched,
                             [&](pugi::xml_node root, OutputManager& om, std::vector<std::string>& warnings) -> SeqAutomationResult {
        std::map<const Controller*, std::string> was;
        for (const Controller* c : om.GetControllers()) was[c] = c->GetIP();
        for (size_t i = 0; i < changes.size(); ++i) {
            const json& e = changes[i];
            const std::string at = "changes[" + std::to_string(i) + "]";
            if (!e.is_object()) return BadArgs(at + " must be an object.");
            if (std::string why = UnknownKey(e, { "controller", "position", "settings" }); !why.empty()) return BadArgs(at + ": " + why);
            std::string err;
            const std::string name = StringOr(e, "controller", "", err);
            if (!err.empty()) return BadArgs(at + ": " + err);
            Controller* c = om.GetController(name);
            if (c == nullptr) return NotFound(at + ": no controller named '" + name + "'. Nothing was changed.");
            const json settings = e.value("settings", json::object());
            if (!settings.is_object()) return BadArgs(at + ": 'settings' must be an object.");
            int position = 0;
            if (std::string why = ReadPosition(e, (int)om.GetControllers().size(), position); !why.empty()) return BadArgs(at + ": " + why);
            const std::string oldName = c->GetName();
            if (std::string why = ApplySettings(om, c, settings, at, warnings); !why.empty()) return BadArgs(why);
            if (position > 0) om.MoveController(c, position - 1);
            if (c->GetName() != oldName) {
                FollowRename(root, oldName, c->GetName(), c->GetObjectId());
                std::replace(touched.begin(), touched.end(), oldName, c->GetName());
            }
            if (std::find(touched.begin(), touched.end(), c->GetName()) == touched.end()) touched.push_back(c->GetName());
        }
        FollowAddresses(root, was);
        return Ok();
    });
}

SeqAutomationResult CmdDeleteControllers(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const auto names = GetStringList(args, "names", err);
    if (!err.empty()) return BadArgs(err);
    if (!names || names->empty()) return BadArgs("'names' is required: the controllers to delete.");
    std::vector<std::string> none;
    return RunControllerEdit(host, LabelOr(args, names->size() == 1 ? "Delete controller" : "Delete controllers"), none,
                             [&](pugi::xml_node root, OutputManager& om, std::vector<std::string>& warnings) -> SeqAutomationResult {
        json unwired = json::array();
        std::set<std::string> found; // GetController trims what it is given
        for (const auto& n : *names) {
            const Controller* c = om.GetController(n);
            if (c == nullptr) return NotFound("No controller named '" + n + "'. Nothing was changed.");
            found.insert(c->GetName());
        }
        for (const auto& n : found) {
            if (om.GetController(n)->IsFromBase()) warnings.push_back("'" + n + "' comes from the base show folder, so the next update from there adds it back.");
            om.DeleteController(n);
            for (const auto& m : DetachController(root, n)) unwired.push_back(m);
        }
        json body = json::object();
        body["deleted"] = found;
        body["modelsUnwired"] = unwired;
        return Ok(body);
    });
}

json SettingsSchema() {
    json props = json::object();
    for (const auto& s : kSettings) props[s.key] = { { "type", s.type }, { "description", s.description } };
    return { { "type", "object" }, { "properties", props } };
}

} // namespace

void RegisterLayoutControllersCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "listControllerTypes",
                    "The controllers addControllers can add. Without a vendor: every vendor with its models. With one: each model's "
                    "variants with the protocols they take, the preferred one, port counts and limits, smart remotes, whether models "
                    "can be auto laid out and the configuration uploaded, and any extra properties.",
                    json::parse(R"({"type":"object","properties":{
                        "type":{"type":"string","enum":["Ethernet","Serial","Null"],"description":"Default Ethernet."},
                        "vendor":{"type":"string"}}})"),
                    &CmdListControllerTypes, false, false, false });
    out.push_back({ "getControllerSettings",
                    "Every setting of the controllers, as setControllers takes them (only those that apply to each), with the protocols "
                    "each can use, its position in the list (which decides channel order) and its channels.",
                    json::parse(R"({"type":"object","properties":{
                        "names":{"type":"array","items":{"type":"string"},"description":"Only these controllers (default all)."}}})"),
                    &CmdGetControllerSettings, false, false, false });

    json add = json::parse(R"({"type":"object","properties":{
        "controllers":{"type":"array","items":{"type":"object","properties":{
            "type":{"type":"string","enum":["Ethernet","Serial","Null"],"description":"Default Ethernet."},
            "position":{"type":"integer","minimum":1,"description":"Place in the controller list, 1 = first (default last)."}}}},
        "label":{"type":"string","description":"The undo step's name."}},
        "required":["controllers"]})");
    add["properties"]["controllers"]["items"]["properties"]["settings"] = SettingsSchema();
    SeqAutomationCommand adds{ "addControllers",
                               "Add controllers as one layout undo step (all or nothing). Give each a name, vendor and model "
                               "(listControllerTypes) and ip; the model picks its preferred protocol, and new controllers have auto layout "
                               "and auto size on, so channels need no thought: wire models to its ports with setModelWiring. Replies with "
                               "the resulting settings and warnings. Nothing is sent to the controller. Needs an edit session asked for "
                               "with \"layout\": true.",
                               add, &CmdAddControllers, true, false, false };
    adds.layout = true;
    out.push_back(std::move(adds));

    json set = json::parse(R"({"type":"object","properties":{
        "changes":{"type":"array","items":{"type":"object","properties":{
            "controller":{"type":"string","description":"The controller to change."},
            "position":{"type":"integer","minimum":1,"description":"Move it to this place in the controller list, 1 = first."}},
            "required":["controller"]}},
        "label":{"type":"string","description":"The undo step's name."}},
        "required":["changes"]})");
    set["properties"]["changes"]["items"]["properties"]["settings"] = SettingsSchema();
    SeqAutomationCommand sets{ "setControllers",
                               "Change, rename or reorder controllers as one layout undo step (all or nothing). Settings left out keep "
                               "their value; getControllerSettings' settings can be edited and sent back. Renaming (settings.name) updates "
                               "the models wired to it. Choosing another vendor or model also switches to its preferred protocol unless "
                               "protocol is given (while autoLayout is on). Models' start channels are worked out again. Needs an edit session asked for with "
                               "\"layout\": true.",
                               set, &CmdSetControllers, true, false, false };
    sets.layout = true;
    out.push_back(std::move(sets));

    SeqAutomationCommand del{ "deleteControllers",
                              "Delete controllers as one layout undo step (all or nothing). Models on them move to \"No Controller\" and "
                              "are listed in modelsUnwired. Needs an edit session asked for with \"layout\": true.",
                              json::parse(R"({"type":"object","properties":{
                        "names":{"type":"array","items":{"type":"string"}},
                        "label":{"type":"string","description":"The undo step's name."}},
                        "required":["names"]})"),
                              &CmdDeleteControllers, true, false, false };
    del.layout = true;
    out.push_back(std::move(del));
}

} // namespace SeqAuto
