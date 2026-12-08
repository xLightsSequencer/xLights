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

#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"

#include <algorithm>

namespace SeqAuto {

namespace {

constexpr int kMaxInsertCount = 1000;

// "row" for one row; "rows" for a list.
bool ReadRows(ISeqAutomationHost& host, const nlohmann::json& args, std::vector<Element*>& out, std::vector<NodeRow>& nodeRows, SeqAutomationResult& err) {
    std::string e;
    std::vector<std::string> names;
    auto list = GetStringList(args, "rows", e);
    if (!e.empty()) { err = BadArgs(e); return false; }
    if (list) names = *list;
    auto one = GetString(args, "row", e);
    if (!e.empty()) { err = BadArgs(e); return false; }
    if (one) names.push_back(*one);
    if (names.empty()) { err = BadArgs("'row' (or 'rows') is required."); return false; }
    for (const auto& n : names) {
        Element* el = FindRow(host, n);
        if (el == nullptr) {
            if (NodeRow nr = FindNodeRow(host, n)) {
                const bool have = std::any_of(nodeRows.begin(), nodeRows.end(), [&](const NodeRow& o) { return o.layer == nr.layer; });
                if (!have) nodeRows.push_back(nr);
                continue;
            }
            err = NotFound("No row named '" + n + "'.");
            return false;
        }
        if (std::find(out.begin(), out.end(), el) == out.end()) out.push_back(el);
    }
    return true;
}

bool ReadSingleRow(ISeqAutomationHost& host, const nlohmann::json& args, Element*& row, SeqAutomationResult& err) {
    std::string e;
    auto n = GetString(args, "row", e);
    if (!e.empty()) { err = BadArgs(e); return false; }
    if (!n || n->empty()) { err = BadArgs("'row' is required."); return false; }
    row = FindRow(host, *n);
    if (row == nullptr && FindNodeRow(host, *n)) {
        err = Refused("'" + *n + "' is a node row; it has one layer that can't be added to or removed. Use editEffects or clearTimeRange on it.");
        return false;
    }
    if (row == nullptr) { err = NotFound("No row named '" + *n + "'."); return false; }
    return true;
}

bool IsTiming(const Element* el) {
    return el->GetType() == ElementType::ELEMENT_TYPE_TIMING;
}

std::optional<SeqAutomationResult> FixedTimingRefusal(const Element* el) {
    const auto* te = dynamic_cast<const TimingElement*>(el);
    if (te == nullptr || !te->IsFixedTiming()) return std::nullopt;
    return Refused("'" + el->GetName() + "' is a fixed-interval timing track; its marks and layers can't be edited.");
}

nlohmann::json LayerJson(EffectLayer* layer, int index) {
    nlohmann::json j;
    j["index"] = index;
    j["name"] = layer->GetLayerName();
    const auto& effects = layer->GetEffects();
    j["effects"] = (int)effects.size();
    if (!effects.empty()) {
        int lo = effects.front()->GetStartTimeMS();
        int hi = effects.front()->GetEndTimeMS();
        for (const Effect* e : effects) {
            lo = std::min(lo, e->GetStartTimeMS());
            hi = std::max(hi, e->GetEndTimeMS());
        }
        j["start"] = lo;
        j["end"] = hi;
    }
    return j;
}

std::vector<Effect*> EffectsOf(EffectLayer* layer) {
    const auto& v = layer->GetEffects();
    return std::vector<Effect*>(v.begin(), v.end());
}

bool DeleteWithUnlock(CommandExecutor& exec, Effect* e, std::string& err) {
    if (e->IsLocked() && !exec.SetEffectLocked(e, false)) {
        err = "Could not unlock a locked effect.";
        return false;
    }
    if (!exec.DeleteEffect(e)) {
        err = "Could not delete an effect.";
        return false;
    }
    return true;
}

// ---- getLayers --------------------------------------------------------------

SeqAutomationResult CmdGetLayers(ISeqAutomationHost& host, const nlohmann::json& args) {
    Element* row = nullptr;
    SeqAutomationResult err;
    if (!ReadSingleRow(host, args, row, err)) return err;
    nlohmann::json layers = nlohmann::json::array();
    for (size_t i = 0; i < row->GetEffectLayerCount(); ++i) {
        layers.push_back(LayerJson(row->GetEffectLayer((int)i), (int)i));
    }
    nlohmann::json body;
    body["row"] = row->GetName();
    body["layers"] = layers;
    return Ok(body);
}

// ---- insertLayer ------------------------------------------------------------

SeqAutomationResult CmdInsertLayer(ISeqAutomationHost& host, const nlohmann::json& args) {
    Element* row = nullptr;
    SeqAutomationResult err;
    if (!ReadSingleRow(host, args, row, err)) return err;
    if (auto fixed = FixedTimingRefusal(row)) return *fixed;
    std::string e;
    const long long index = IntOr(args, "index", 0, e);
    const long long count = IntOr(args, "count", 1, e);
    auto name = GetString(args, "name", e);
    if (!e.empty()) return BadArgs(e);
    const long long have = (long long)row->GetEffectLayerCount();
    if (index < 0 || index > have) {
        return BadArgs("'index' must be between 0 and " + std::to_string(have) + " (the layer count appends).");
    }
    if (count < 1 || count > kMaxInsertCount) {
        return BadArgs("'count' must be between 1 and " + std::to_string(kMaxInsertCount) + ".");
    }
    CommandExecutor& exec = Exec(host);
    return RunEdit(host, LabelOr(args, "Insert Layer"), true, [&]() -> SeqAutomationResult {
        for (long long i = 0; i < count; ++i) {
            EffectLayer* layer = exec.InsertLayer(row, (int)(index + i));
            if (layer == nullptr) return Refused("Could not insert a layer.");
            if (name && !name->empty() && !exec.SetLayerName(layer, *name)) {
                return Refused("Could not name the new layer.");
            }
        }
        nlohmann::json body;
        body["layers"] = (int)row->GetEffectLayerCount();
        return Ok(body);
    });
}

// ---- deleteLayer ------------------------------------------------------------

SeqAutomationResult CmdDeleteLayer(ISeqAutomationHost& host, const nlohmann::json& args) {
    Element* row = nullptr;
    SeqAutomationResult err;
    if (!ReadSingleRow(host, args, row, err)) return err;
    if (auto fixed = FixedTimingRefusal(row)) return *fixed;
    std::string e;
    auto index = GetInt(args, "index", e);
    const std::string mode = StringOr(args, "ifNotEmpty", "error", e);
    if (!e.empty()) return BadArgs(e);
    if (!index) return BadArgs("'index' is required.");
    if (mode != "error" && mode != "delete") return BadArgs("'ifNotEmpty' must be \"error\" or \"delete\".");
    EffectLayer* layer = row->GetEffectLayer((int)*index);
    if (*index < 0 || layer == nullptr) {
        return NotFound("Row '" + row->GetName() + "' has no layer " + std::to_string(*index) + ".");
    }
    std::vector<Effect*> effects = EffectsOf(layer);
    if (!effects.empty() && mode == "error") {
        return Refused("Layer " + std::to_string(*index) + " of '" + row->GetName() + "' has " +
                       std::to_string(effects.size()) + " effects; pass ifNotEmpty:\"delete\" to delete it anyway.");
    }
    for (const Effect* ef : effects) {
        if (ef->IsLocked()) return Refused("Layer " + std::to_string(*index) + " of '" + row->GetName() + "' has locked effects.");
    }
    const bool onlyLayer = row->GetEffectLayerCount() <= 1;
    CommandExecutor& exec = Exec(host);
    return RunEdit(host, LabelOr(args, "Delete Layer"), !onlyLayer, [&]() -> SeqAutomationResult {
        std::string de;
        for (Effect* ef : effects) {
            if (!DeleteWithUnlock(exec, ef, de)) return Refused(de);
        }
        if (!onlyLayer && !exec.RemoveLayer(row, (int)*index)) {
            return Refused("Could not remove the layer.");
        }
        nlohmann::json body;
        body["layers"] = (int)row->GetEffectLayerCount();
        body["cleared"] = onlyLayer;
        return Ok(body);
    });
}

// ---- setLayerName -----------------------------------------------------------

SeqAutomationResult CmdSetLayerName(ISeqAutomationHost& host, const nlohmann::json& args) {
    Element* row = nullptr;
    SeqAutomationResult err;
    if (!ReadSingleRow(host, args, row, err)) return err;
    std::string e;
    auto index = GetInt(args, "index", e);
    auto name = GetString(args, "name", e);
    if (!e.empty()) return BadArgs(e);
    if (!index) return BadArgs("'index' is required.");
    if (!name) return BadArgs("'name' is required.");
    EffectLayer* layer = row->GetEffectLayer((int)*index);
    if (*index < 0 || layer == nullptr) {
        return NotFound("Row '" + row->GetName() + "' has no layer " + std::to_string(*index) + ".");
    }
    CommandExecutor& exec = Exec(host);
    return RunEdit(host, LabelOr(args, "Set Layer Name"), false, [&]() -> SeqAutomationResult {
        if (layer->GetLayerName() != *name && !exec.SetLayerName(layer, *name)) {
            return Refused("Could not rename the layer.");
        }
        nlohmann::json body;
        body["row"] = row->GetName();
        body["index"] = *index;
        body["name"] = *name;
        return Ok(body);
    });
}

// ---- clearTimeRange ---------------------------------------------------------

bool ReadLayerSelection(const nlohmann::json& args, bool& all, std::vector<int>& indexes, std::string& err) {
    all = true;
    if (!args.contains("layers") || args["layers"].is_null()) return true;
    const auto& v = args["layers"];
    auto toIndex = [&](const nlohmann::json& x, int& out) {
        return JsonToInt(x, out);
    };
    if (v.is_string() && v.get<std::string>() == "all") return true;
    all = false;
    if (v.is_array()) {
        for (const auto& x : v) {
            int i = 0;
            if (!toIndex(x, i)) { err = "'layers' must be \"all\" or a list of layer indexes."; return false; }
            indexes.push_back(i);
        }
        return true;
    }
    int i = 0;
    if (!toIndex(v, i)) { err = "'layers' must be \"all\" or a list of layer indexes."; return false; }
    indexes.push_back(i);
    return true;
}

SeqAutomationResult CmdClearTimeRange(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::vector<Element*> rows;
    std::vector<NodeRow> nodeRows;
    SeqAutomationResult err;
    if (!ReadRows(host, args, rows, nodeRows, err)) return err;
    std::string e;
    auto start = GetInt(args, "start", e);
    auto end = GetInt(args, "end", e);
    const std::string mode = StringOr(args, "mode", "trim", e);
    const bool includeLocked = BoolOr(args, "includeLocked", false, e);
    const bool includeTiming = BoolOr(args, "includeTiming", false, e);
    const bool snap = BoolOr(args, "snap", true, e);
    bool allLayers = true;
    std::vector<int> indexes;
    ReadLayerSelection(args, allLayers, indexes, e);
    if (!e.empty()) return BadArgs(e);
    if (!start || !end) return BadArgs("'start' and 'end' are required.");
    if (mode != "trim" && mode != "overlapping" && mode != "inside") {
        return BadArgs("'mode' must be \"trim\", \"overlapping\" or \"inside\".");
    }
    const int s = snap ? SnapMS(host, *start) : (int)*start;
    const int en = snap ? SnapMS(host, *end) : (int)*end;
    if (s < 0 || en <= s) return BadArgs("'end' must be after 'start' (both >= 0) once snapped to frames.");
    for (const Element* row : rows) {
        if (auto fixed = FixedTimingRefusal(row)) return *fixed;
        if (IsTiming(row) && !includeTiming) {
            return BadArgs("'" + row->GetName() + "' is a timing track; pass includeTiming:true to clear it.");
        }
        for (int i : indexes) {
            if (i < 0 || row->GetEffectLayer(i) == nullptr) {
                return NotFound("Row '" + row->GetName() + "' has no layer " + std::to_string(i) + ".");
            }
        }
    }

    for (const NodeRow& nr : nodeRows) {
        for (int i : indexes) {
            if (i != 0) return NotFound("Node row '" + NodeRowName(nr.strand, nr.node) + "' has only layer 0.");
        }
    }

    return RunEdit(host, LabelOr(args, "Clear Time Range"), false, [&]() -> SeqAutomationResult {
        ClearStats stats;
        std::string ce;
        for (const NodeRow& nr : nodeRows) {
            if (!allLayers && indexes.empty()) continue;
            if (!ClearLayerWindow(host, nr.layer, s, en, mode, includeLocked, stats, ce)) {
                return Refused(ce);
            }
        }
        for (Element* row : rows) {
            std::vector<int> which = indexes;
            if (allLayers) {
                which.clear();
                for (size_t i = 0; i < row->GetEffectLayerCount(); ++i) which.push_back((int)i);
            }
            for (int i : which) {
                if (!ClearLayerWindow(host, row->GetEffectLayer(i), s, en, mode, includeLocked, stats, ce)) {
                    return Refused(ce);
                }
            }
        }
        nlohmann::json body;
        body["deleted"] = stats.deleted;
        body["trimmed"] = stats.trimmed;
        body["split"] = stats.split;
        body["skippedLocked"] = nlohmann::json::array();
        for (auto u : stats.skippedLocked) body["skippedLocked"].push_back(UidString(u));
        body["created"] = nlohmann::json::array();
        for (auto u : stats.created) body["created"].push_back(UidString(u));
        body["start"] = s;
        body["end"] = en;
        return Ok(body);
    });
}

} // namespace

bool ClearLayerWindow(ISeqAutomationHost& host, EffectLayer* layer, int startMS, int endMS,
                      const std::string& mode, bool includeLocked, ClearStats& stats, std::string& err) {
    if (layer == nullptr) {
        err = "No such layer.";
        return false;
    }
    if (mode != "trim" && mode != "overlapping" && mode != "inside") {
        err = "Unknown clear mode '" + mode + "'.";
        return false;
    }
    CommandExecutor& exec = Exec(host);
    for (Effect* ef : EffectsOf(layer)) {
        const int s = ef->GetStartTimeMS();
        const int en = ef->GetEndTimeMS();
        if (s >= endMS || en <= startMS) continue;
        const bool inside = s >= startMS && en <= endMS;
        if (mode == "inside" && !inside) continue;
        if (ef->IsLocked() && !includeLocked) {
            stats.skippedLocked.push_back(ef->GetUid());
            continue;
        }
        if (mode == "overlapping" || inside) {
            if (!DeleteWithUnlock(exec, ef, err)) return false;
            ++stats.deleted;
            continue;
        }

        const bool wasLocked = ef->IsLocked();
        const EffectState orig = EffectState::Of(*ef);
        if (wasLocked && !exec.SetEffectLocked(ef, false)) {
            err = "Could not unlock a locked effect.";
            return false;
        }
        if (s < startMS && en > endMS) {
            if (!exec.MoveEffect(ef, s, startMS)) {
                err = "Could not trim an effect.";
                return false;
            }
            Effect* tail = exec.AddEffect(layer, orig.name, orig.settings, orig.palette, endMS, en, 0, orig.isProtected);
            if (tail == nullptr) {
                err = "Could not split an effect.";
                return false;
            }
            stats.created.push_back(tail->GetUid());
            ++stats.split;
        } else {
            const bool ok = s < startMS ? exec.MoveEffect(ef, s, startMS) : exec.MoveEffect(ef, endMS, en);
            if (!ok) {
                err = "Could not trim an effect.";
                return false;
            }
            ++stats.trimmed;
        }
        if (wasLocked && !exec.SetEffectLocked(ef, true)) {
            err = "Could not re-lock a trimmed effect.";
            return false;
        }
    }
    return true;
}

void RegisterLayerCommands(std::vector<SeqAutomationCommand>& out) {
    using nlohmann::json;
    out.push_back({ "getLayers",
                    "List the layers of one row (model, submodel, strand or timing track): index (0 = top), name, "
                    "effect count and the first/last effect time.",
                    json::parse(R"({"type":"object","properties":{
                        "row":{"type":"string","description":"Full row name, e.g. \"Arch 1\" or \"Arch 1/Left\"."}},
                        "required":["row"]})"),
                    &CmdGetLayers, false, false, true });
    out.push_back({ "insertLayer",
                    "Insert empty layers into a row. index 0 makes a new top layer and pushes existing layers down; "
                    "index equal to the layer count appends. Returns the new layer count.",
                    json::parse(R"({"type":"object","properties":{
                        "row":{"type":"string"},
                        "index":{"type":"integer","minimum":0,"default":0,"description":"Where the first new layer goes."},
                        "count":{"type":"integer","minimum":1,"default":1},
                        "name":{"type":"string","description":"Name for the new layers."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["row"]})"),
                    &CmdInsertLayer, true, true, true });
    out.push_back({ "deleteLayer",
                    "Delete a layer from a row. A layer with effects is refused unless ifNotEmpty is \"delete\"; a row's "
                    "only layer is cleared instead of removed. Locked effects block the delete.",
                    json::parse(R"({"type":"object","properties":{
                        "row":{"type":"string"},
                        "index":{"type":"integer","minimum":0},
                        "ifNotEmpty":{"type":"string","enum":["error","delete"],"default":"error"},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["row","index"]})"),
                    &CmdDeleteLayer, true, true, true });
    out.push_back({ "setLayerName",
                    "Set the name of one layer of a row (an empty name clears it).",
                    json::parse(R"({"type":"object","properties":{
                        "row":{"type":"string"},
                        "index":{"type":"integer","minimum":0},
                        "name":{"type":"string"},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["row","index","name"]})"),
                    &CmdSetLayerName, true, false, true });
    out.push_back({ "clearTimeRange",
                    "Remove effects from a time window on one or more rows. mode \"trim\" (default) deletes effects inside "
                    "the window, trims ones straddling an edge and splits one spanning the whole window; \"overlapping\" "
                    "deletes anything touching the window; \"inside\" deletes only effects wholly inside it. Locked effects "
                    "are skipped unless includeLocked.",
                    json::parse(R"({"type":"object","properties":{
                        "rows":{"type":"array","items":{"type":"string"},"description":"Full row names."},
                        "row":{"type":"string","description":"A single row (instead of rows)."},
                        "layers":{"description":"\"all\" (default) or a list of layer indexes.",
                                  "oneOf":[{"type":"string","enum":["all"]},{"type":"array","items":{"type":"integer"}}]},
                        "start":{"type":"integer","description":"Window start, ms."},
                        "end":{"type":"integer","description":"Window end, ms."},
                        "mode":{"type":"string","enum":["trim","overlapping","inside"],"default":"trim"},
                        "includeLocked":{"type":"boolean","default":false},
                        "includeTiming":{"type":"boolean","default":false,"description":"Allow timing-track rows."},
                        "snap":{"type":"boolean","default":true,"description":"Snap times to the frame grid."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["start","end"]})"),
                    &CmdClearTimeRange, true, true, true });
}

} // namespace SeqAuto
