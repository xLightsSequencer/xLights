/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SeqAutomationInternal.h"

#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"

#include <map>
#include <set>

namespace SeqAuto {

namespace {

constexpr long long kDefaultLimit = 2000;
constexpr long long kMaxLimit = 20000;

int EffectsIn(const Element* row) {
    int n = 0;
    for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) {
        if (const EffectLayer* layer = row->GetEffectLayer((int)l)) {
            n += layer->GetEffectCount();
        }
    }
    return n;
}

nlohmann::json BuildRows(ISeqAutomationHost& host, bool allSubRows, nlohmann::json* effectTypes, nlohmann::json* timingTracks, bool includeNodes = false) {
    nlohmann::json rows = nlohmann::json::array();
    std::map<std::string, long long> types;
    std::string parent;
    for (Element* row : AllRows(host, true, true)) {
        const RowKind kind = KindOf(host, row);
        const int effects = EffectsIn(row);
        if (kind == RowKind::Model || kind == RowKind::Group) parent = row->GetFullName();
        if (kind == RowKind::Timing) {
            if (timingTracks != nullptr) timingTracks->push_back(row->GetName());
        } else if (effectTypes != nullptr) {
            for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) {
                const EffectLayer* layer = row->GetEffectLayer((int)l);
                if (layer == nullptr) continue;
                for (int i = 0; i < layer->GetEffectCount(); ++i) {
                    if (const Effect* e = layer->GetEffect(i)) ++types[e->GetEffectName()];
                }
            }
        }
        const bool sub = kind == RowKind::SubModel || kind == RowKind::Strand;
        if (!(sub && effects == 0 && !allSubRows)) {
            nlohmann::json r = nlohmann::json::object();
            r["name"] = row->GetFullName();
            r["type"] = RowKindName(kind);
            if (sub) r["parent"] = parent;
            r["layers"] = (int)row->GetEffectLayerCount();
            r["effects"] = effects;
            rows.push_back(std::move(r));
        }
        if (includeNodes && kind == RowKind::Strand) {
            if (const auto* strand = dynamic_cast<const StrandElement*>(row)) {
                for (int n = 0; n < strand->GetNodeLayerCount(); ++n) {
                    const NodeLayer* nl = strand->GetNodeLayer(n);
                    if (nl == nullptr) continue;
                    if (nl->GetEffectCount() == 0 && !allSubRows) continue;
                    nlohmann::json nr = nlohmann::json::object();
                    nr["name"] = NodeRowName(strand, n);
                    nr["type"] = RowKindName(RowKind::Node);
                    nr["parent"] = row->GetFullName();
                    if (!nl->GetNodeName().empty()) nr["nodeName"] = nl->GetNodeName();
                    nr["layers"] = 1;
                    nr["effects"] = nl->GetEffectCount();
                    rows.push_back(std::move(nr));
                }
            }
        }
    }
    if (effectTypes != nullptr) {
        *effectTypes = nlohmann::json::object();
        for (const auto& [k, v] : types) (*effectTypes)[k] = v;
    }
    return rows;
}

SeqAutomationResult CmdGetSequenceSummary(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const bool allSub = BoolOr(args, "allSubRows", false, err);
    if (!err.empty()) return BadArgs(err);
    nlohmann::json body = nlohmann::json::object();
    body["name"] = host.SequenceName();
    body["file"] = host.SequenceFile();
    body["media"] = host.SequenceMedia();
    body["frameMS"] = FrameMS(host);
    body["duration"] = host.SequenceDurationMS();
    nlohmann::json types, timing = nlohmann::json::array();
    body["rows"] = BuildRows(host, allSub, &types, &timing);
    body["effectTypes"] = std::move(types);
    body["timingTracks"] = std::move(timing);
    return Ok(body);
}

SeqAutomationResult CmdGetRows(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const bool allSub = BoolOr(args, "allSubRows", false, err);
    const bool nodes = BoolOr(args, "includeNodes", false, err);
    if (!err.empty()) return BadArgs(err);
    nlohmann::json body = nlohmann::json::object();
    body["rows"] = BuildRows(host, allSub, nullptr, nullptr, nodes);
    return Ok(body);
}

bool Overlaps(const Effect* e, long long start, long long end) {
    return e->GetEndTimeMS() > start && e->GetStartTimeMS() < end;
}

SeqAutomationResult CmdFindEffects(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto rowNames = GetStringList(args, "rows", err);
    if (!err.empty()) return BadArgs(err);
    auto typeList = GetStringList(args, "types", err);
    if (!err.empty()) return BadArgs(err);
    const std::string prefix = StringOr(args, "rowPrefix", "", err);
    const bool includeSub = BoolOr(args, "includeSubRows", true, err);
    const bool includeNodes = BoolOr(args, "includeNodes", false, err);
    const bool includeTiming = BoolOr(args, "includeTiming", false, err);
    const long long start = IntOr(args, "start", -1, err);
    const long long end = IntOr(args, "end", -1, err);
    const long long limit = IntOr(args, "limit", kDefaultLimit, err);
    const long long offset = IntOr(args, "offset", 0, err);
    if (!err.empty()) return BadArgs(err);
    const bool hasStart = args.contains("start") && !args["start"].is_null();
    const bool hasEnd = args.contains("end") && !args["end"].is_null();
    if (hasStart && hasEnd && start > end) return BadArgs("'start' must not be after 'end'.");
    if (limit < 1 || limit > kMaxLimit) return BadArgs("'limit' must be between 1 and " + std::to_string(kMaxLimit) + ".");
    if (offset < 0) return BadArgs("'offset' must not be negative.");

    std::set<int> layerSet;
    bool hasLayers = false;
    if (args.contains("layers") && !args["layers"].is_null()) {
        hasLayers = true;
        const auto& l = args["layers"];
        auto add = [&](const nlohmann::json& v) {
            int n = 0;
            if (v.is_number_integer() && JsonToInt(v, n) && n >= 0) layerSet.insert(n);
            else err = "'layers' must be a list of non-negative layer indexes.";
        };
        if (l.is_array()) {
            for (const auto& v : l) add(v);
        } else {
            add(l);
        }
        if (!err.empty()) return BadArgs(err);
    }

    std::vector<std::pair<std::string, std::string>> match;
    if (args.contains("settingsMatch") && !args["settingsMatch"].is_null()) {
        const auto& sm = args["settingsMatch"];
        if (!sm.is_object()) return BadArgs("'settingsMatch' must be an object of setting key -> value.");
        for (auto it = sm.begin(); it != sm.end(); ++it) {
            const auto& v = it.value();
            if (v.is_string()) match.emplace_back(it.key(), v.get<std::string>());
            else if (v.is_boolean()) match.emplace_back(it.key(), v.get<bool>() ? "1" : "0");
            else if (v.is_number_integer()) match.emplace_back(it.key(), std::to_string(v.get<long long>()));
            else if (v.is_number()) match.emplace_back(it.key(), v.dump());
            else return BadArgs("'settingsMatch' values must be strings, numbers or booleans (key '" + it.key() + "').");
        }
    }

    std::set<std::string> wanted;
    if (rowNames) {
        std::string missing;
        for (const auto& n : *rowNames) {
            if (FindRow(host, n) == nullptr && !FindNodeRow(host, n)) {
                if (!missing.empty()) missing += ", ";
                missing += "'" + n + "'";
            }
            wanted.insert(n);
        }
        if (!missing.empty()) return NotFound("No such row: " + missing + ". Call getRows for the row names.");
    }
    std::set<std::string> typeSet;
    if (typeList) typeSet.insert(typeList->begin(), typeList->end());

    const EffectJsonOptions opts = IncludeOptions(args, EffectJsonOptions());
    nlohmann::json out = nlohmann::json::array();
    long long total = 0;
    auto scanLayer = [&](Element* row, EffectLayer* layer, int l, int node, const std::string& full, bool timing) {
        if (layer == nullptr) return;
        const int n = layer->GetEffectCount();
        for (int i = 0; i < n; ++i) {
            Effect* e = layer->GetEffect(i);
            if (e == nullptr) continue;
            if (hasStart && e->GetEndTimeMS() <= start) continue;
            if (hasEnd && e->GetStartTimeMS() >= end) continue;
            if (!typeSet.empty() && typeSet.count(e->GetEffectName()) == 0) continue;
            if (!match.empty()) {
                bool ok = true;
                for (const auto& [k, v] : match) {
                    const SettingsMap& sm = e->GetSettings();
                    const SettingsMap& pm = e->GetPaletteMap();
                    if (sm.Contains(k)) ok = sm.Get(k, "") == v;
                    else if (pm.Contains(k)) ok = pm.Get(k, "") == v;
                    else ok = false;
                    if (!ok) break;
                }
                if (!ok) continue;
            }
            if (total >= offset && (long long)out.size() < limit) {
                if (timing) {
                    nlohmann::json m = MarkToJson(e);
                    m["row"] = full;
                    m["layer"] = l;
                    out.push_back(std::move(m));
                } else {
                    EffectRef ref;
                    ref.row = row;
                    ref.layer = layer;
                    ref.layerIndex = l;
                    ref.node = node;
                    ref.effect = e;
                    out.push_back(EffectToJson(ref, opts));
                }
            }
            ++total;
        }
    };
    std::string parent;
    bool parentWanted = false;
    for (Element* row : AllRows(host, true, true)) {
        const RowKind kind = KindOf(host, row);
        const std::string full = row->GetFullName();
        const bool timing = kind == RowKind::Timing;
        const bool sub = kind == RowKind::SubModel || kind == RowKind::Strand;
        if (!timing && !sub) {
            parent = full;
            parentWanted = wanted.count(full) > 0;
        }
        bool pass;
        if (timing) {
            pass = includeTiming || wanted.count(full) > 0;
        } else if (sub) {
            pass = wanted.count(full) > 0 || (includeSub && (!rowNames || parentWanted));
        } else {
            pass = !rowNames || wanted.count(full) > 0;
        }
        if (pass && !prefix.empty() && full.compare(0, prefix.size(), prefix) != 0) pass = false;
        if (pass) {
            for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) {
                if (hasLayers && layerSet.count((int)l) == 0) continue;
                scanLayer(row, row->GetEffectLayer((int)l), (int)l, -1, full, timing);
            }
        }
        // Node rows are searched when named, or on request (includeNodes) within the rows selected.
        if (kind == RowKind::Strand && (!wanted.empty() || includeNodes)) {
            const auto* strand = dynamic_cast<const StrandElement*>(row);
            for (int n = 0; strand != nullptr && n < strand->GetNodeLayerCount(); ++n) {
                NodeLayer* nl = strand->GetNodeLayer(n);
                if (nl == nullptr || nl->GetEffectCount() == 0) continue;
                const std::string nodeFull = NodeRowName(strand, n);
                bool nodePass = wanted.count(nodeFull) > 0;
                if (!nodePass && !nl->GetNodeName().empty()) nodePass = wanted.count(full + "/" + nl->GetNodeName()) > 0;
                if (!nodePass && includeNodes) nodePass = !rowNames || wanted.count(full) > 0 || parentWanted;
                if (nodePass && !prefix.empty() && nodeFull.compare(0, prefix.size(), prefix) != 0) nodePass = false;
                if (!nodePass || (hasLayers && layerSet.count(0) == 0)) continue;
                scanLayer(row, nl, 0, n, nodeFull, false);
            }
        }
    }
    nlohmann::json body = nlohmann::json::object();
    body["effects"] = std::move(out);
    body["total"] = total;
    body["truncated"] = offset + (long long)body["effects"].size() < total;
    return Ok(body);
}

} // namespace

void RegisterQueryCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "getSequenceSummary",
                    "Call this first to learn what is in the open sequence: its name, media, frame interval, duration, "
                    "every row (model, group, submodel, strand, timing) in display order with layer and effect counts, "
                    "how many effects of each type there are, and the timing track names. Submodel/strand rows with no "
                    "effects are left out unless allSubRows is true. Use findEffects next to list actual effects.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "allSubRows":{"type":"boolean","description":"List submodel and strand rows even when they have no effects (default false)."}}})"),
                    &CmdGetSequenceSummary, false, false, true });
    out.push_back({ "getRows",
                    "List only the rows of the open sequence (same rows array as getSequenceSummary, without the totals): "
                    "name, type (model, group, submodel, strand, node, timing), layers, effects. Cheaper than getSequenceSummary "
                    "when you only need row names to pass to findEffects or editEffects.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "allSubRows":{"type":"boolean","description":"List submodel and strand rows even when they have no effects (default false)."},
                        "includeNodes":{"type":"boolean","description":"Also list node rows (\"Model/Strand 1/Node 3\"), after their strand: only nodes with effects, or every node with allSubRows. Default false; a model can have thousands."}}})"),
                    &CmdGetRows, false, false, true });
    out.push_back({ "findEffects",
                    "List effects of the open sequence matching all the given filters (all optional): rows (exact full "
                    "row names, e.g. \"Arch 1\" or \"Arch 1/Left\"), rowPrefix, includeSubRows (default true: also search "
                    "submodel/strand rows of the matched models), types (effect names), start/end (ms window; effects "
                    "overlapping it), layers (layer indexes), settingsMatch (exact setting or palette key/value pairs). "
                    "Node rows (per-node layers of a strand) are searched only when named in rows or with includeNodes. Timing marks are returned only with includeTiming or when a timing track is named in rows. Results are "
                    "ordered by row, then layer, then start time. Page with limit (default 2000, max 20000) and offset: "
                    "total is the match count before paging and truncated says more remain. Use include "
                    "[\"settings\",\"palette\",\"colors\"] to get details; omit it for compact results.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "rows":{"type":"array","items":{"type":"string"},"description":"Exact full row names."},
                        "rowPrefix":{"type":"string","description":"Only rows whose full name starts with this."},
                        "includeSubRows":{"type":"boolean","description":"Include submodel/strand rows of the matched models (default true)."},
                        "includeNodes":{"type":"boolean","description":"Also search node rows (\"Model/Strand 1/Node 3\") of the selected strands (default false). Node rows named in rows are always searched."},
                        "types":{"type":"array","items":{"type":"string"},"description":"Effect names, e.g. Bars, On."},
                        "start":{"type":"integer","description":"Window start in ms: effects ending after it."},
                        "end":{"type":"integer","description":"Window end in ms: effects starting before it."},
                        "layers":{"type":"array","items":{"type":"integer","minimum":0},"description":"Layer indexes (0 is the first layer)."},
                        "settingsMatch":{"type":"object","description":"Setting or palette key -> exact value, e.g. {\"E_CHOICE_Bars_Direction\":\"up\"}."},
                        "include":{"type":"array","items":{"type":"string","enum":["settings","palette","colors","all"]},"description":"Extra detail per effect (default none)."},
                        "includeTiming":{"type":"boolean","description":"Also return marks of all timing tracks (default false)."},
                        "limit":{"type":"integer","minimum":1,"maximum":20000,"description":"Page size (default 2000)."},
                        "offset":{"type":"integer","minimum":0,"description":"Matches to skip (default 0)."}}})"),
                    &CmdFindEffects, false, false, true });
}

} // namespace SeqAuto
