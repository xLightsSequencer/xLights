/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SeqAutomation.h"
#include "SeqAutomationAgents.h"
#include "SeqAutomationInternal.h"
#include "SeqAutomationConsent.h"

#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"
#include "SequenceElements.h"
#include "UndoManager.h"
#include "xLightsShowContext.h"
#include "../collab/CollabController.h"
#include "../collab/CollabRoles.h"
#include "../models/ModelGroup.h"
#include "../models/ModelManager.h"
#include "../utils/UtilClasses.h"

#include <spdlog/spdlog.h>

#include <cerrno>
#include <filesystem>
#include <limits>
#include <chrono>
#include <cmath>
#include <set>
#include <cstdlib>

int64_t ISeqAutomationHost::NowMS() const {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool ISeqAutomationHost::UndoRedo(bool redo) {
    UndoManager& undo = Show().GetSequenceElements().get_undo_mgr();
    if (redo ? !undo.CanRedo() : !undo.CanUndo()) {
        return false;
    }
    return redo ? undo.RedoLastStep() : undo.UndoLastStep();
}

namespace SeqAuto {

// ---- results -------------------------------------------------------------

SeqAutomationResult Ok(nlohmann::json body) {
    SeqAutomationResult r;
    r.code = 200;
    r.body = body.is_object() ? std::move(body) : nlohmann::json::object();
    r.body["worked"] = true;
    return r;
}

SeqAutomationResult Error(int code, const std::string& msg) {
    SeqAutomationResult r;
    r.code = code;
    r.body = nlohmann::json::object();
    r.body["worked"] = false;
    r.body["msg"] = msg;
    return r;
}

// ---- argument readers ----------------------------------------------------

bool PathStaysInShow(const std::string& name) {
    if (name.empty() || name[0] == '/' || name[0] == '\\') return false;
    if (name.size() > 1 && name[1] == ':') return false; // C:...
    size_t start = 0;
    while (start <= name.size()) {
        size_t end = name.find_first_of("/\\", start);
        if (end == std::string::npos) end = name.size();
        if (name.compare(start, end - start, "..") == 0) return false;
        start = end + 1;
    }
    return true;
}

bool FileInShow(ISeqAutomationHost& host, const std::string& path) {
    if (!PathStaysInShow(path)) return false;
    // Must resolve here, not through FixFile: when nothing in the show or
    // media folders matches, FixFile tries the path against the app's working
    // directory.
    if (host.HasOpenSequence() && Seq(host).GetSequenceMedia().HasMedia(path)) return true;
    auto existsUnder = [&](const std::string& dir) {
        if (dir.empty()) return false;
        std::error_code ec;
        return std::filesystem::exists(std::filesystem::path(dir) / std::filesystem::path(path), ec);
    };
    if (existsUnder(host.Show().GetShowDirectory())) return true;
    for (const auto& dir : host.Show().GetMediaFolders()) {
        if (existsUnder(dir)) return true;
    }
    return false;
}

std::string FileSettingOutsideShow(ISeqAutomationHost& host, const nlohmann::json& settings) {
    auto isFileKey = [](const std::string& k) { return k.find("FILEPICKER") != std::string::npos || k.find("Filename") != std::string::npos; };
    std::vector<std::pair<std::string, std::string>> kv;
    if (settings.is_object()) {
        for (auto it = settings.begin(); it != settings.end(); ++it) {
            if (it.value().is_string()) kv.emplace_back(it.key(), it.value().get<std::string>());
        }
    } else if (settings.is_string()) {
        SettingsMap m;
        m.Parse(nullptr, settings.get<std::string>(), "");
        for (const auto& [k, v] : m) kv.emplace_back(k, (const std::string&)v);
    }
    for (const auto& [k, v] : kv) {
        if (isFileKey(k) && !v.empty() && !FileInShow(host, v)) return k;
    }
    return {};
}

bool JsonToInt(const nlohmann::json& v, int& out) {
    long long n = 0;
    if (v.is_number_unsigned()) {
        if (v.get<unsigned long long>() > (unsigned long long)std::numeric_limits<int>::max()) return false;
        n = (long long)v.get<unsigned long long>();
    } else if (v.is_number_integer()) {
        n = v.get<long long>();
    } else if (v.is_number_float()) {
        const double d = v.get<double>();
        if (!(d >= (double)std::numeric_limits<int>::min() && d <= (double)std::numeric_limits<int>::max())) return false;
        n = std::llround(d);
    } else if (v.is_string()) {
        const std::string s = v.get<std::string>();
        char* end = nullptr;
        errno = 0;
        n = std::strtoll(s.c_str(), &end, 10);
        if (s.empty() || end == nullptr || *end != '\0' || errno == ERANGE) return false;
    } else {
        return false;
    }
    // Every integer argument is a count, index or time that fits an int; a
    // larger one would wrap when cast (4294967296 becoming layer 0).
    if (n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max()) return false;
    out = (int)n;
    return true;
}

std::optional<long long> GetInt(const nlohmann::json& args, const char* key, std::string& err) {
    if (!args.is_object() || !args.contains(key) || args[key].is_null()) {
        return std::nullopt;
    }
    int n = 0;
    if (JsonToInt(args[key], n)) {
        return n;
    }
    err = std::string("'") + key + "' must be an integer from " + std::to_string(std::numeric_limits<int>::min()) + " to " +
          std::to_string(std::numeric_limits<int>::max()) + ".";
    return std::nullopt;
}

std::optional<bool> GetBool(const nlohmann::json& args, const char* key, std::string& err) {
    if (!args.is_object() || !args.contains(key) || args[key].is_null()) {
        return std::nullopt;
    }
    const auto& v = args[key];
    if (v.is_boolean()) {
        return v.get<bool>();
    }
    if (v.is_number_integer()) {
        return v.get<long long>() != 0;
    }
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        if (s == "true" || s == "1") return true;
        if (s == "false" || s == "0") return false;
    }
    err = std::string("'") + key + "' must be true or false.";
    return std::nullopt;
}

std::optional<std::string> GetString(const nlohmann::json& args, const char* key, std::string& err) {
    if (!args.is_object() || !args.contains(key) || args[key].is_null()) {
        return std::nullopt;
    }
    const auto& v = args[key];
    if (v.is_string()) {
        return v.get<std::string>();
    }
    if (v.is_number_integer()) {
        return std::to_string(v.get<long long>());
    }
    err = std::string("'") + key + "' must be a string.";
    return std::nullopt;
}

long long IntOr(const nlohmann::json& args, const char* key, long long def, std::string& err) {
    auto v = GetInt(args, key, err);
    return v ? *v : def;
}

bool BoolOr(const nlohmann::json& args, const char* key, bool def, std::string& err) {
    auto v = GetBool(args, key, err);
    return v ? *v : def;
}

std::string StringOr(const nlohmann::json& args, const char* key, const std::string& def, std::string& err) {
    auto v = GetString(args, key, err);
    return v ? *v : def;
}

std::optional<std::vector<std::string>> GetStringList(const nlohmann::json& args, const char* key, std::string& err) {
    if (!args.is_object() || !args.contains(key) || args[key].is_null()) {
        return std::nullopt;
    }
    const auto& v = args[key];
    std::vector<std::string> out;
    if (v.is_string()) {
        out.push_back(v.get<std::string>());
        return out;
    }
    if (v.is_array()) {
        for (const auto& e : v) {
            if (!e.is_string()) {
                err = std::string("'") + key + "' must be a list of strings.";
                return std::nullopt;
            }
            out.push_back(e.get<std::string>());
        }
        return out;
    }
    err = std::string("'") + key + "' must be a string or a list of strings.";
    return std::nullopt;
}

// ---- identity -------------------------------------------------------------

std::string UidString(SeqObjectId uid) {
    return std::to_string((unsigned long long)uid);
}

std::optional<SeqObjectId> ParseUid(const nlohmann::json& v) {
    if (v.is_number_unsigned()) {
        return (SeqObjectId)v.get<unsigned long long>();
    }
    if (v.is_number_integer()) {
        long long n = v.get<long long>();
        if (n > 0) return (SeqObjectId)n;
        return std::nullopt;
    }
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        if (s.empty() || s[0] == '-') return std::nullopt;
        char* end = nullptr;
        unsigned long long n = std::strtoull(s.c_str(), &end, 10);
        if (end != nullptr && *end == '\0' && n != 0) {
            return (SeqObjectId)n;
        }
    }
    return std::nullopt;
}

// ---- sequence lookups ----------------------------------------------------

SequenceElements& Seq(ISeqAutomationHost& host) {
    return host.Show().GetSequenceElements();
}

CommandExecutor& Exec(ISeqAutomationHost& host) {
    return Seq(host).GetCommandExecutor();
}

int FrameMS(ISeqAutomationHost& host) {
    return Seq(host).GetFrameMS();
}

int SnapMS(ISeqAutomationHost& host, long long ms) {
    const int frame = FrameMS(host);
    if (frame <= 0) {
        return (int)ms;
    }
    long long f = ms >= 0 ? (ms + frame / 2) / frame : -((-ms + frame / 2) / frame);
    // Near the int limits rounding can step past them; stay on the last
    // frame inside instead of wrapping to the other sign.
    const long long hi = std::numeric_limits<int>::max() / frame;
    const long long lo = std::numeric_limits<int>::min() / frame;
    if (f > hi) f = hi;
    if (f < lo) f = lo;
    return (int)(f * frame);
}

Element* FindRow(ISeqAutomationHost& host, const std::string& fullName) {
    if (fullName.empty()) {
        return nullptr;
    }
    return Seq(host).GetElement(fullName);
}

const char* RowKindName(RowKind k) {
    switch (k) {
    case RowKind::Model: return "model";
    case RowKind::Group: return "group";
    case RowKind::SubModel: return "submodel";
    case RowKind::Strand: return "strand";
    case RowKind::Timing: return "timing";
    case RowKind::Node: return "node";
    }
    return "model";
}

RowKind KindOf(ISeqAutomationHost& host, const Element* row) {
    switch (row->GetType()) {
    case ElementType::ELEMENT_TYPE_TIMING: return RowKind::Timing;
    case ElementType::ELEMENT_TYPE_SUBMODEL: return RowKind::SubModel;
    case ElementType::ELEMENT_TYPE_STRAND: return RowKind::Strand;
    case ElementType::ELEMENT_TYPE_MODEL: break;
    }
    const Model* m = host.Show().AllModels.GetModel(row->GetName());
    if (m != nullptr && dynamic_cast<const ModelGroup*>(m) != nullptr) {
        return RowKind::Group;
    }
    return RowKind::Model;
}

std::vector<Element*> AllRows(ISeqAutomationHost& host, bool includeSubRows, bool includeTiming) {
    std::vector<Element*> out;
    SequenceElements& se = Seq(host);
    const size_t n = se.GetElementCount(MASTER_VIEW);
    for (size_t i = 0; i < n; ++i) {
        Element* el = se.GetElement(i, MASTER_VIEW);
        if (el == nullptr) continue;
        if (el->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            if (includeTiming) out.push_back(el);
            continue;
        }
        out.push_back(el);
        if (!includeSubRows || el->GetType() != ElementType::ELEMENT_TYPE_MODEL) continue;
        ModelElement* me = dynamic_cast<ModelElement*>(el);
        if (me == nullptr) continue;
        for (int s = 0; s < me->GetSubModelAndStrandCount(); ++s) {
            if (Element* sub = me->GetSubModel(s)) {
                out.push_back(sub);
            }
        }
    }
    return out;
}

std::string NodeRowName(const StrandElement* strand, int node) {
    return strand->GetFullName() + "/Node " + std::to_string(node + 1);
}

bool LooksLikeNodeRow(const std::string& fullName) {
    const size_t slash = fullName.rfind('/');
    return slash != std::string::npos && fullName.compare(slash + 1, 5, "Node ") == 0;
}

NodeRow FindNodeRow(ISeqAutomationHost& host, const std::string& fullName) {
    NodeRow out;
    const size_t slash = fullName.rfind('/');
    if (slash == std::string::npos || slash == 0) return out;
    StrandElement* strand = dynamic_cast<StrandElement*>(Seq(host).GetElement(fullName.substr(0, slash)));
    if (strand == nullptr) return out;
    const std::string tail = fullName.substr(slash + 1);
    const int count = strand->GetNodeLayerCount();
    if (tail.compare(0, 5, "Node ") == 0 && tail.size() > 5 && tail.find_first_not_of("0123456789", 5) == std::string::npos) {
        const long n = std::strtol(tail.c_str() + 5, nullptr, 10);
        if (n >= 1 && n <= count) {
            out.strand = strand;
            out.node = (int)n - 1;
            out.layer = strand->GetNodeLayer(out.node);
        }
        return out;
    }
    int hit = -1;
    for (int i = 0; i < count; ++i) {
        const NodeLayer* nl = strand->GetNodeLayer(i);
        if (nl != nullptr && !tail.empty() && nl->GetNodeName() == tail) {
            if (hit >= 0) return out; // not unique
            hit = i;
        }
    }
    if (hit >= 0) {
        out.strand = strand;
        out.node = hit;
        out.layer = strand->GetNodeLayer(hit);
    }
    return out;
}

std::string RowNameOf(const EffectRef& ref) {
    if (ref.row == nullptr) return {};
    if (ref.node >= 0) {
        if (const auto* strand = dynamic_cast<const StrandElement*>(ref.row)) return NodeRowName(strand, ref.node);
    }
    return ref.row->GetFullName();
}

EffectRef RefOf(Effect* effect) {
    EffectRef r;
    if (effect == nullptr) return r;
    r.effect = effect;
    r.layer = effect->GetParentEffectLayer();
    if (r.layer != nullptr) {
        r.row = r.layer->GetParentElement();
        if (auto* nl = dynamic_cast<NodeLayer*>(r.layer)) {
            if (auto* strand = dynamic_cast<StrandElement*>(r.row)) {
                r.node = strand->GetNodeNumber(nl);
                r.layerIndex = 0;
                return r;
            }
        }
        r.layerIndex = r.layer->GetLayerNumber() - 1; // GetLayerNumber is 1-based
    }
    return r;
}

EffectRef FindEffect(ISeqAutomationHost& host, SeqObjectId uid) {
    if (uid == kNoSeqObjectId) return {};
    for (Element* row : AllRows(host, true, true)) {
        for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) {
            EffectLayer* layer = row->GetEffectLayer((int)l);
            if (layer == nullptr) continue;
            if (Effect* e = layer->GetEffectFromUid(uid)) {
                EffectRef r;
                r.row = row;
                r.layer = layer;
                r.layerIndex = (int)l;
                r.effect = e;
                return r;
            }
        }
        // Node rows: only layers that hold effects, so a big model isn't a layer-by-layer search.
        if (auto* strand = dynamic_cast<StrandElement*>(row)) {
            for (int n = 0; n < strand->GetNodeLayerCount(); ++n) {
                NodeLayer* nl = strand->GetNodeLayer(n);
                if (nl == nullptr || nl->GetEffectCount() == 0) continue;
                if (Effect* e = nl->GetEffectFromUid(uid)) {
                    EffectRef r;
                    r.row = row;
                    r.layer = nl;
                    r.layerIndex = 0;
                    r.node = n;
                    r.effect = e;
                    return r;
                }
            }
        }
    }
    return {};
}

// ---- JSON views ------------------------------------------------------------

static nlohmann::json MapToJson(const SettingsMap& m) {
    nlohmann::json o = nlohmann::json::object();
    for (const auto& it : m) {
        o[it.first] = (const std::string&)it.second;
    }
    return o;
}

std::vector<std::string> PaletteColors(const Effect* effect) {
    std::vector<std::string> out;
    const SettingsMap& pm = effect->GetPaletteMap();
    for (int i = 1; i <= 8; ++i) {
        const std::string n = std::to_string(i);
        if (pm.Get("C_CHECKBOX_Palette" + n, "0") != "1") continue;
        const std::string v = pm.Get("C_BUTTON_Palette" + n, "");
        size_t hash = v.find('#');
        if (hash == std::string::npos || hash + 7 > v.size()) continue;
        std::string c = v.substr(hash, 7);
        for (size_t k = 1; k < c.size(); ++k) c[k] = (char)std::toupper((unsigned char)c[k]);
        out.push_back(c);
    }
    return out;
}

nlohmann::json EffectToJson(const EffectRef& ref, const EffectJsonOptions& opts) {
    nlohmann::json j = nlohmann::json::object();
    const Effect* e = ref.effect;
    if (e == nullptr) return j;
    j["uid"] = UidString(e->GetUid());
    j["row"] = RowNameOf(ref);
    j["layer"] = ref.layerIndex;
    j["name"] = e->GetEffectName();
    j["start"] = e->GetStartTimeMS();
    j["end"] = e->GetEndTimeMS();
    j["locked"] = e->IsLocked();
    j["renderDisabled"] = e->IsEffectRenderDisabled();
    j["selected"] = e->GetSelected() != 0;
    if (opts.settings) j["settings"] = MapToJson(e->GetSettings());
    if (opts.palette) j["palette"] = MapToJson(e->GetPaletteMap());
    if (opts.colors) j["colors"] = PaletteColors(e);
    return j;
}

nlohmann::json MarkToJson(const Effect* mark) {
    nlohmann::json j = nlohmann::json::object();
    j["uid"] = UidString(mark->GetUid());
    j["label"] = mark->GetEffectName();
    j["start"] = mark->GetStartTimeMS();
    j["end"] = mark->GetEndTimeMS();
    return j;
}

EffectJsonOptions IncludeOptions(const nlohmann::json& args, const EffectJsonOptions& def) {
    if (!args.is_object() || !args.contains("include")) return def;
    EffectJsonOptions o;
    const auto& inc = args["include"];
    auto apply = [&](const std::string& s) {
        if (s == "settings") o.settings = true;
        else if (s == "palette") o.palette = true;
        else if (s == "colors") o.colors = true;
        else if (s == "all") o.settings = o.palette = o.colors = true;
    };
    if (inc.is_string()) apply(inc.get<std::string>());
    else if (inc.is_array()) {
        for (const auto& s : inc) {
            if (s.is_string()) apply(s.get<std::string>());
        }
    }
    return o;
}

// ---- settings / palette arguments ---------------------------------------

std::optional<std::string> ScalarToString(const nlohmann::json& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_boolean()) return std::string(v.get<bool>() ? "1" : "0");
    if (v.is_number_integer()) return std::to_string(v.get<long long>());
    if (v.is_number_float()) {
        std::string s = v.dump();
        return s;
    }
    return std::nullopt;
}

std::optional<SettingsChange> ToSettingsChange(const nlohmann::json& v, bool replace, std::string& err) {
    SettingsChange ch;
    ch.replaceAll = replace;
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        SettingsMap m;
        m.Parse(nullptr, s, "");
        for (const auto& it : m) {
            ch.keys[it.first] = (const std::string&)it.second;
        }
        return ch;
    }
    if (!v.is_object()) {
        err = "settings / palette must be an object of key -> value or a \"k=v,k2=v2\" string.";
        return std::nullopt;
    }
    for (auto& [k, val] : v.items()) {
        if (val.is_null()) {
            if (!replace) ch.keys[k] = std::nullopt;
            continue;
        }
        auto s = ScalarToString(val);
        if (!s) {
            err = "value of '" + k + "' must be a string, number, boolean or null.";
            return std::nullopt;
        }
        ch.keys[k] = *s;
    }
    return ch;
}

std::optional<std::string> ToNativeSettings(const nlohmann::json& v, std::string& err) {
    if (v.is_null()) return std::string();
    if (v.is_string()) return v.get<std::string>();
    if (!v.is_object()) {
        err = "settings / palette must be an object of key -> value or a \"k=v,k2=v2\" string.";
        return std::nullopt;
    }
    SettingsMap m;
    for (auto& [k, val] : v.items()) {
        if (val.is_null()) continue;
        auto s = ScalarToString(val);
        if (!s) {
            err = "value of '" + k + "' must be a string, number or boolean.";
            return std::nullopt;
        }
        m[k] = *s;
    }
    return m.AsString();
}

// ---- edits ----------------------------------------------------------------

std::string LabelOr(const nlohmann::json& args, const std::string& def) {
    if (args.is_object() && args.contains("label") && args["label"].is_string()) {
        std::string l = args["label"].get<std::string>();
        if (!l.empty()) return l;
    }
    return def;
}

bool CallerMayUseFiles(ISeqAutomationHost& host) {
    const auto kind = host.Caller().kind;
    return kind == AutomationCaller::Kind::InProcess || kind == AutomationCaller::Kind::Local;
}

static void FinishRollback(ISeqAutomationHost& host, bool undone, bool rowsChanged, SeqAutomationResult& r) {
    UndoManager& undo = Seq(host).get_undo_mgr();
    if (undone) {
        undo.ClearRedo();
    } else {
        // Undo can fail (the render didn't stop in time); the step is still
        // on the stack for the user, but the caller must not be told nothing changed.
        const std::string why = r.body.is_object() && r.body.contains("msg") && r.body["msg"].is_string() ? r.body["msg"].get<std::string>() : std::string();
        r = Error(500, (why.empty() ? std::string() : why + " ") +
                           "Undoing the partial edit failed, so the sequence may be partly changed; the user can undo it with Undo.");
        r.body["rollbackFailed"] = true;
    }
    host.AfterEdit(rowsChanged);
}

bool RollBackLastStep(ISeqAutomationHost& host, bool rowsChanged, SeqAutomationResult& r) {
    UndoManager& undo = Seq(host).get_undo_mgr();
    if (undo.GetRedirect() != nullptr) {
        // The step has already gone to the collaboration session; undoing it
        // there could take back someone else's step instead. It stays, and
        // the caller is told so.
        const std::string why = r.body.is_object() && r.body.contains("msg") && r.body["msg"].is_string() ? r.body["msg"].get<std::string>() : std::string();
        r = Error(500, (why.empty() ? std::string() : why + " ") +
                           "The edit was already shared with the collaboration session, so it was not undone; the user can undo it with Undo.");
        r.body["rollbackFailed"] = true;
        host.AfterEdit(rowsChanged);
        return false;
    }
    const bool undone = undo.CanUndo() && undo.UndoLastStep();
    FinishRollback(host, undone, rowsChanged, r);
    return undone;
}

namespace {
// Set by RunSeqAutomation while an edit session limits rows: returns the
// refusal text once an edit has touched a row outside the session.
thread_local const std::function<std::string()>* g_editVeto = nullptr;
} // namespace

thread_local const std::string* g_agentToken = nullptr;

const std::string& CurrentAgentToken() {
    static const std::string none;
    return g_agentToken != nullptr ? *g_agentToken : none;
}

SeqAutomationResult RunEdit(ISeqAutomationHost& host, const std::string& label, bool rowsChanged,
                            const std::function<SeqAutomationResult()>& body) {
    SequenceElements& se = Seq(host);
    UndoManager& undo = se.get_undo_mgr();
    const uint64_t before = undo.GetHistorySerial();
    SeqAutomationResult r;
    // A failed or vetoed edit is closed without telling the observers (the
    // collaboration session among them), so nothing is published and the
    // rollback below is local: it can't reach the user's own earlier steps.
    {
        ScopedCommandBatch batch(se.GetCommandExecutor(), label);
        try {
            r = body();
        } catch (const std::exception& ex) {
            spdlog::error("Automation edit '{}' threw: {}", label, ex.what());
            r = Error(500, label + " failed: " + ex.what());
        }
        if (r.code < 400 && g_editVeto != nullptr) {
            if (std::string why = (*g_editVeto)(); !why.empty()) {
                r = Refused(why);
            }
        }
        if (r.code >= 400) {
            batch.Abort();
        }
    }
    const bool recorded = undo.GetHistorySerial() != before;
    if (r.code >= 400) {
        if (recorded) {
            const bool undone = undo.CanUndoLocal() && undo.UndoLastStepLocal();
            if (!undone) {
                // The step stays applied here, so it must reach collaborators
                // and the redirect's undo stack too: never applied but unpublished.
                se.GetCommandExecutor().CommitAbortedBatch();

                const std::string why = r.body.is_object() && r.body.contains("msg") && r.body["msg"].is_string() ? r.body["msg"].get<std::string>() : std::string();
                r = Error(500, (why.empty() ? std::string() : why + " ") +
                                   "Undoing the failed edit did not complete, so the edit was applied; it is on the Undo stack and can be undone with Undo.");
                r.body["rollbackFailed"] = true;
                r.body["undo"] = label;
                host.AfterEdit(rowsChanged);
            } else {
                undo.ClearRedo();
                host.AfterEdit(rowsChanged);
            }
        }
        return r;
    }
    if (recorded) {
        r.body["undo"] = label;
        host.AfterEdit(rowsChanged);
    }
    return r;
}

// ---- phase 5: getEffect --------------------------------------------------

static SeqAutomationResult CmdGetEffect(ISeqAutomationHost& host, const nlohmann::json& args) {
    if (!args.contains("uid")) return BadArgs("'uid' is required.");
    auto uid = ParseUid(args["uid"]);
    if (!uid) return BadArgs("'uid' must be an effect uid (a decimal string).");
    EffectRef ref = FindEffect(host, *uid);
    if (!ref) return NotFound("No effect with uid " + UidString(*uid) + ".");
    EffectJsonOptions def;
    def.settings = def.palette = def.colors = true;
    nlohmann::json body;
    body["effect"] = EffectToJson(ref, IncludeOptions(args, def));
    return Ok(body);
}

void RegisterCoreCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getEffect",
                    "Get one effect (or timing mark) of the open sequence by its uid: row, layer, type, times, "
                    "settings, palette and enabled colours.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "uid":{"type":"string","description":"The effect's uid."},
                        "include":{"type":"array","items":{"type":"string","enum":["settings","palette","colors","all"]},
                                   "description":"What to return besides the basics (default: all)."}},
                        "required":["uid"]})"),
                    &CmdGetEffect, false, false, true });
}

} // namespace SeqAuto

// ---- table and dispatch ----------------------------------------------------

const std::vector<SeqAutomationCommand>& SeqAutomationCommands() {
    static const std::vector<SeqAutomationCommand> table = [] {
        std::vector<SeqAutomationCommand> t;
        SeqAuto::RegisterCoreCommands(t);
        SeqAuto::RegisterTimingCommands(t);
        SeqAuto::RegisterBatchCommands(t);
        SeqAuto::RegisterLayerCommands(t);
        SeqAuto::RegisterQueryCommands(t);
        SeqAuto::RegisterConsentCommands(t);
        SeqAuto::RegisterRenderCommands(t);
        SeqAuto::RegisterSongStructureCommands(t);
        SeqAuto::RegisterMediaCommands(t);
        SeqAuto::RegisterRowsCommands(t);
        SeqAuto::RegisterCopyCommands(t);
        SeqAuto::RegisterMiscCommands(t);
        SeqAuto::RegisterImportCommands(t);
        SeqAuto::RegisterLayoutCommands(t);
        SeqAuto::RegisterLayoutLocationCommands(t);
        SeqAuto::RegisterLayoutModelsCommands(t);
        SeqAuto::RegisterLayoutObjectsCommands(t);
        SeqAuto::RegisterLayoutWiringCommands(t);
        SeqAuto::RegisterLayoutControllersCommands(t);
        SeqAuto::RegisterLayoutSubModelsCommands(t);
        SeqAuto::RegisterEffectMetaCommands(t);
        SeqAuto::RegisterSpliceCommands(t);
        SeqAuto::RegisterAudioCommands(t);
        SeqAuto::RegisterAppCommands(t);
        SeqAuto::RegisterCheckCommands(t);
        SeqAuto::RegisterAgentCommands(t);
        for (auto& c : t) {
            if (!c.edits) continue;
            if (!c.inputSchema.is_object()) c.inputSchema = nlohmann::json::object();
            if (!c.inputSchema.contains("properties")) c.inputSchema["properties"] = nlohmann::json::object();
            nlohmann::json prop = nlohmann::json::object();
            prop["type"] = "string";
            prop["description"] = "The edit-session token from requestEditSession / getEditSession (required when xLights asks the user to approve edits).";
            c.inputSchema["properties"]["session"] = prop;
        }
        return t;
    }();
    return table;
}

const SeqAutomationCommand* FindSeqAutomationCommand(const std::string& name) {
    for (const auto& c : SeqAutomationCommands()) {
        if (c.name == name) return &c;
    }
    return nullptr;
}

bool AutomationNeedsDialogsClosed(const std::string& cmd, AutomationCaller::Kind caller) {
    if (const SeqAutomationCommand* found = FindSeqAutomationCommand(cmd); found != nullptr) {
        // For a script run inside xLights, RunSeqAutomation refuses the layout
        // commands (LayoutBusyReason); its sequence edits still run.
        return (found->edits || found->layout) && caller != AutomationCaller::Kind::InProcess;
    }
    // Old-style commands that load another show or change models, whoever sends them.
    static const std::set<std::string> layoutCommands = {
        "changeShowFolder",
        "setModelProperty",
        "deleteAllAliases",
        "cleanupFileLocations",
        "addEthernetController",
    };
    return layoutCommands.count(cmd) != 0;
}

namespace {
// Watches what an edit for a row-limited session writes. The executor's edit
// methods aren't gated, so instead the commands are checked as they are
// recorded and a step that wrote any other row is undone afterwards.
// The rows and time span a command's edits touched, for EditsApplied.
class ChangeCollector : public ICommandObserver {
public:
    explicit ChangeCollector(ISeqAutomationHost& host) :
        _host(host), _exec(SeqAuto::Exec(host)) {
        _exec.AddObserver(this);
    }
    ~ChangeCollector() override { _exec.RemoveObserver(this); }
    ChangeCollector(const ChangeCollector&) = delete;
    ChangeCollector& operator=(const ChangeCollector&) = delete;

    void OnCommandApplied(const SequenceCommand& applied, const SequenceCommand& inverse) override {
        Collab::MergeChange(_change, Collab::SummarizeChange(SeqAuto::Seq(_host), applied, inverse));
        _any = true;
    }
    bool Any() const { return _any; }
    const Collab::SequenceChange& Change() const { return _change; }

private:
    ISeqAutomationHost& _host;
    CommandExecutor& _exec;
    Collab::SequenceChange _change;
    bool _any = false;
};

class SessionRowWatcher : public ICommandObserver {
public:
    SessionRowWatcher(ISeqAutomationHost& host, const std::vector<std::string>& rows) :
        _exec(SeqAuto::Exec(host)), _names(rows) {
        for (const auto& name : rows) {
            Element* el = SeqAuto::FindRow(host, name);
            if (el == nullptr) continue;
            _allowed.insert(el->GetUid());
            if (ModelElement* me = dynamic_cast<ModelElement*>(el)) {
                for (int s = 0; s < me->GetSubModelAndStrandCount(); ++s) {
                    if (Element* sub = me->GetSubModel(s)) _allowed.insert(sub->GetUid());
                }
            }
        }
        _exec.AddObserver(this);
        _exec.AddRecordListener(this);
    }
    ~SessionRowWatcher() override {
        _exec.RemoveObserver(this);
        _exec.RemoveRecordListener(this);
    }
    SessionRowWatcher(const SessionRowWatcher&) = delete;
    SessionRowWatcher& operator=(const SessionRowWatcher&) = delete;

    void OnCommandApplied(const SequenceCommand& applied, const SequenceCommand& inverse) override {
        (void)inverse;
        Check(applied);
    }
    bool Violated() const { return _violated; }
    std::string Message() const {
        std::string list;
        for (const auto& n : _names) list += (list.empty() ? "" : ", ") + n;
        if (_wholeSequence) {
            return "That changes the whole sequence, not a row, and the edit session only allows changes to: " + list +
                   ". Ask for a session without a row list. Nothing was changed.";
        }
        return "The edit session only allows changes to: " + list + ". Nothing was changed.";
    }

private:
    // Each member of a batch on its own: CommandRows of the whole batch drops
    // the members that have no row, which would let a whole-sequence change
    // ride along with an allowed row change.
    void Check(const SequenceCommand& cmd) {
        if (cmd.Type() == CommandType::Batch) {
            for (const auto& m : static_cast<const BatchCommand&>(cmd).GetCommands()) {
                Check(*m);
            }
            return;
        }
        const std::vector<SeqObjectId> rows = Collab::CommandRows(cmd);
        if (rows.empty()) {
            // Belongs to the whole sequence (media, tags, song structure,
            // symbols, faces), so no row list can allow it.
            _wholeSequence = true;
            _violated = true;
        }
        for (SeqObjectId row : rows) {
            if (_allowed.find(row) == _allowed.end()) {
                _violated = true;
            }
        }
    }

    CommandExecutor& _exec;
    std::vector<std::string> _names;
    std::set<SeqObjectId> _allowed;
    bool _violated = false;
    bool _wholeSequence = false;
};
} // namespace

std::string AutomationJsonText(const nlohmann::json& j) {
    return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::optional<SeqAutomationResult> RunSeqAutomation(ISeqAutomationHost& host, const std::string& name, const nlohmann::json& args) {
    const SeqAutomationCommand* cmd = FindSeqAutomationCommand(name);
    if (cmd == nullptr || cmd->handler == nullptr) {
        return std::nullopt;
    }
    if (!args.is_object()) {
        return SeqAuto::BadArgs("Arguments must be a JSON object.");
    }
    if (AutomationNeedsGrantForForeignHost(host.Caller(), host.RequiresConsent(), name)) {
        SeqAutomationSessions* sessions = host.Sessions();
        if (sessions == nullptr || !sessions->CallerHasAccess(host.CallerId(), host.NowMS())) {
            return SeqAuto::Error(403, "This request came through a web address that isn't this computer's own (" + host.CallerDescription() +
                                           "), so it needs the user's approval before it is answered: call requestEditSession and wait for the user to allow it.");
        }
    }
    if (std::string busy = host.BusyReason(); !busy.empty()) {
        return SeqAuto::Error(503, "xLights is busy (" + busy + "); try again when it has finished.");
    }
    if (cmd->edits && host.HasOpenSequence()) {
        // The user is mid-gesture (a drag records into a preview step) or
        // undo is replaying: an edit now would land inside their step, out
        // of sight of the session check and of the rollback.
        CommandExecutor& exec = SeqAuto::Exec(host);
        if (exec.InBatch() || exec.InPreview() || exec.IsApplying() || exec.IsCapturing() || SeqAuto::Seq(host).get_undo_mgr().IsReplaying()) {
            return SeqAuto::Error(503, "xLights is busy (the user is in the middle of an edit); try again in a moment.");
        }
    }
    if (cmd->needsSequence && !host.HasOpenSequence()) {
        return SeqAuto::Error(503, "No sequence is open.");
    }
    if (cmd->layout) {
        if (std::string why = host.LayoutBusyReason(); !why.empty()) {
            return SeqAuto::Refused("The layout can't be changed now: " + why + ".");
        }
    }
    if (cmd->structural && host.IsCollabClient()) {
        return SeqAuto::Refused("'" + name + "' is not available while joined to a collaboration session; run it on the host.");
    }
    EditSession* session = nullptr;
    const bool trustedCaller = cmd->trustLocal && (host.Caller().kind == AutomationCaller::Kind::InProcess || host.Caller().kind == AutomationCaller::Kind::Local);
    if (cmd->edits && host.RequiresConsent() && !trustedCaller) {
        SeqAutomationSessions* sessions = host.Sessions();
        if (sessions == nullptr) {
            return SeqAuto::Error(503, "Edits need the user's approval, and this app can't ask for it.");
        }
        std::string token;
        if (args.contains("session") && args["session"].is_string()) {
            token = args["session"].get<std::string>();
        }
        // A caller the user allowed as a whole needs no session.
        if (!(token.empty() && sessions->UseGrant(host.CallerId(), host.NowMS()))) {
            std::string why;
            session = sessions->Use(token, host.HasOpenSequence() ? host.SequenceFile() : std::string(), host.NowMS(), why, host.Show().GetShowDirectory());
            if (session == nullptr) {
                if (token.empty() && cmd->layout) {
                    why = "This command changes the layout and needs an approved edit session: call requestEditSession with "
                          "\"layout\": true, wait for the user to approve it (getEditSession), then pass \"session\":\"<token>\" "
                          "with each edit.";
                }
                return SeqAuto::Error(401, why);
            }
            if (cmd->layout && !session->layout) {
                // The layout is the whole show, beyond the sequence the user approved.
                return SeqAuto::Error(401, "This command changes the layout, and the edit session doesn't allow that. Request a new "
                                           "session with \"layout\": true.");
            }
        }
    }
    std::optional<SessionRowWatcher> watcher;
    if (session != nullptr && !session->rows.empty()) {
        if (name == "undo" || name == "redo") {
            // The undo stack is shared with the user, so a replay could change rows outside the session.
            return SeqAuto::Refused("'" + name + "' is not available in an edit session limited to some rows; revert with editEffects instead.");
        }
        watcher.emplace(host, session->rows);
    }
    host.SetSessionRows(session != nullptr ? session->rows : std::vector<std::string>());
    // The handler may end sessions (or the sequence may close), so count the
    // edit against the session found again by its token afterwards.
    const std::string sessionToken = session != nullptr ? session->token : std::string();
    // Whose steps these are (presence, undoing only theirs). A session passed
    // where none was needed (approval off, or a trusted program) still counts.
    std::string agentToken = sessionToken;
    std::string agentClient = session != nullptr ? session->client : std::string();
    std::string agentPurpose = session != nullptr ? session->purpose : std::string();
    if (agentToken.empty() && host.Sessions() != nullptr && args.contains("session") && args["session"].is_string()) {
        if (EditSession* s = host.Sessions()->Find(args["session"].get<std::string>())) {
            agentToken = s->token;
            agentClient = s->client;
            agentPurpose = s->purpose;
        }
    }
    session = nullptr;
    std::optional<SeqAutomationAgents::Scope> agentScope;
    if (!agentToken.empty() && host.HasOpenSequence() && host.Sessions() != nullptr) {
        SeqAutomationAgents& agents = host.Sessions()->Agents();
        agents.Attach(SeqAuto::Seq(host), host.SequenceFile());
        agentScope.emplace(agents, agentToken, agentClient, agentPurpose, host.NowMS());
    }
    const std::string* const priorAgent = SeqAuto::g_agentToken;
    SeqAuto::g_agentToken = agentScope ? &agentToken : nullptr;
    struct RestoreAgent {
        const std::string* prior;
        ~RestoreAgent() { SeqAuto::g_agentToken = prior; }
    } restoreAgent{ priorAgent };
    UndoManager& undo = SeqAuto::Seq(host).get_undo_mgr();
    const uint64_t historyBefore = undo.GetHistorySerial();
    std::optional<ChangeCollector> collector;
    if (cmd->edits && host.HasOpenSequence()) {
        collector.emplace(host);
    }
    // A failed edit leaves the document as it was (RunEdit and the watcher
    // roll back), but its step cleared the user's redo list on the way; keep
    // a copy to put back.
    std::optional<UndoManager::RedoSnapshot> redo;
    if (cmd->edits && host.HasOpenSequence() && name != "undo" && name != "redo" && undo.CanRedo()) {
        redo = undo.CopyRedo();
    }
    // With a capped history (the iPad keeps 50 steps) the edit's step would
    // push the user's oldest step out for good even when it is rolled back;
    // make room for it, and let the cap apply again only once it has stuck.
    const size_t maxSteps = undo.GetMaxSteps();
    const bool raiseCap = cmd->edits && maxSteps != 0 && name != "undo" && name != "redo";
    if (raiseCap) {
        undo.SetMaxSteps(maxSteps + 1);
    }
    SeqAutomationResult r;
    bool threw = false;
    // Lets RunEdit abort an edit that left the session's rows before it is
    // published, instead of undoing it afterwards.
    std::function<std::string()> veto;
    if (watcher) {
        veto = [&watcher]() { return watcher->Violated() ? watcher->Message() : std::string(); };
    }
    const auto* const priorVeto = SeqAuto::g_editVeto;
    SeqAuto::g_editVeto = watcher ? &veto : nullptr;
    struct RestoreVeto {
        const std::function<std::string()>* prior;
        ~RestoreVeto() { SeqAuto::g_editVeto = prior; }
    } restoreVeto{ priorVeto };
    try {
        r = cmd->handler(host, args);
    } catch (const std::exception& ex) {
        // Nothing above the handler catches on every path (the desktop's
        // HTTP handler doesn't), and an escape there ends the app.
        spdlog::error("Automation '{}' threw: {}", name, ex.what());
        r = SeqAuto::Error(500, std::string("'") + name + "' failed: " + ex.what());
        threw = true;
    }
    if (threw && cmd->edits && host.HasOpenSequence() && undo.GetHistorySerial() != historyBefore && name != "undo" && name != "redo") {
        SeqAuto::RollBackLastStep(host, true, r);
    }
    const bool rollbackAlreadyFailed = r.body.is_object() && r.body.contains("rollbackFailed");
    if (watcher && watcher->Violated() && !rollbackAlreadyFailed) {
        // A failed command has already undone its own step.
        const bool undoIt = r.code < 400 && undo.GetHistorySerial() != historyBefore;
        r = SeqAuto::Refused(watcher->Message());
        if (undoIt) {
            SeqAuto::RollBackLastStep(host, true, r);
        }
        collector.reset(); // rolled back: nothing to report
    }
    watcher.reset();
    bool rollbackFailed = false;
    if (r.body.is_object() && r.body.contains("rollbackFailed")) {
        rollbackFailed = true;
        r.body.erase("rollbackFailed");
    }
    if (agentScope) {
        agentScope->Finish(r.code < 400 && !rollbackFailed);
    }
    if (raiseCap) {
        undo.SetMaxSteps(maxSteps);
    }
    if (redo && r.code >= 400 && !rollbackFailed && host.HasOpenSequence()) {
        undo.ClearRedo();
        undo.RestoreRedo(std::move(*redo));
    }
    redo.reset();
    if (collector && collector->Any() && r.code < 400) {
        Collab::SequenceChange change = collector->Change();
        collector.reset();
        host.EditsApplied(change);
    }
    collector.reset();
    host.SetSessionRows({});
    if (!sessionToken.empty() && r.code < 400) {
        if (EditSession* s = host.Sessions() != nullptr ? host.Sessions()->Find(sessionToken) : nullptr) {
            ++s->edits;
        }
    }
    if (!r.body.is_object()) {
        r.body = nlohmann::json::object();
    }
    if (!r.body.contains("worked")) {
        r.body["worked"] = r.code < 400;
    }
    return r;
}
