/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Automation commands: Copying effects between rows.

#include "SeqAutomationInternal.h"

#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <set>

namespace SeqAuto {

namespace {

constexpr int kMaxLayerIndex = 1000;
constexpr size_t kMaxTargets = 500;

bool IsTimingRow(const Element* el) {
    return el->GetType() == ElementType::ELEMENT_TYPE_TIMING;
}

bool Overlaps(const EffectLayer* layer, int s, int e) {
    for (const Effect* ef : layer->GetEffects()) {
        if (ef->GetStartTimeMS() < e && ef->GetEndTimeMS() > s) return true;
    }
    return false;
}

bool ReadLayers(const nlohmann::json& args, bool& all, std::vector<int>& out, std::string& err) {
    all = true;
    if (!args.contains("layers") || args["layers"].is_null()) return true;
    const auto& v = args["layers"];
    if (v.is_string() && v.get<std::string>() == "all") return true;
    all = false;
    auto toIndex = [](const nlohmann::json& x, int& o) { return JsonToInt(x, o); };
    const std::string msg = "'layers' must be \"all\" or a list of layer indexes.";
    if (v.is_array()) {
        for (const auto& x : v) {
            int i = 0;
            if (!toIndex(x, i)) { err = msg; return false; }
            out.push_back(i);
        }
    } else {
        int i = 0;
        if (!toIndex(v, i)) { err = msg; return false; }
        out.push_back(i);
    }
    return true;
}

struct Item {
    EffectState state; // times already clipped, shifted and clipped to the sequence
    int layerIdx = 0;  // target layer
    int srcLayer = 0;
};

SeqAutomationResult CmdCopyEffects(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string e;
    auto fromName = GetString(args, "from", e);
    auto toList = GetStringList(args, "to", e);
    auto start = GetInt(args, "start", e);
    auto end = GetInt(args, "end", e);
    const long long offsetRaw = IntOr(args, "offset", 0, e);
    const long long toLayer = IntOr(args, "toLayer", -1, e);
    const std::string mode = StringOr(args, "mode", "replace", e);
    const bool move = BoolOr(args, "move", false, e);
    const bool snap = BoolOr(args, "snap", true, e);
    bool allLayers = true;
    std::vector<int> wanted;
    ReadLayers(args, allLayers, wanted, e);
    if (!e.empty()) return BadArgs(e);
    if (!fromName || fromName->empty()) return BadArgs("'from' (the source row) is required.");
    if (!toList || toList->empty()) return BadArgs("'to' (a target row or a list of rows) is required.");
    if (mode != "replace" && mode != "merge") return BadArgs("'mode' must be \"replace\" or \"merge\".");
    if (toList->size() > kMaxTargets) return BadArgs("Too many target rows.");
    if (toLayer < -1 || toLayer > kMaxLayerIndex) return BadArgs("'toLayer' must be a layer index (0 = top).");

    Element* src = FindRow(host, *fromName);
    if (src == nullptr) return NotFound("No row named '" + *fromName + "'.");
    if (IsTimingRow(src)) return BadArgs("'" + *fromName + "' is a timing track; copyEffects copies effects between model rows.");
    std::vector<Element*> targets;
    for (const auto& n : *toList) {
        Element* t = FindRow(host, n);
        if (t == nullptr) return NotFound("No row named '" + n + "'.");
        if (IsTimingRow(t)) return BadArgs("'" + n + "' is a timing track; copyEffects copies effects between model rows.");
        if (std::find(targets.begin(), targets.end(), t) == targets.end()) targets.push_back(t);
    }

    std::set<int> srcLayers;
    if (allLayers) {
        for (size_t i = 0; i < src->GetEffectLayerCount(); ++i) srcLayers.insert((int)i);
    } else {
        for (int i : wanted) {
            if (i < 0 || src->GetEffectLayer(i) == nullptr) {
                return NotFound("Row '" + src->GetFullName() + "' has no layer " + std::to_string(i) + ".");
            }
            srcLayers.insert(i);
        }
    }
    std::vector<int> srcOrder(srcLayers.begin(), srcLayers.end());
    auto targetLayerFor = [&](size_t k) { return toLayer >= 0 ? (int)toLayer + (int)k : srcOrder[k]; };
    if (!srcOrder.empty() && targetLayerFor(srcOrder.size() - 1) > kMaxLayerIndex) {
        return BadArgs("The target layer index is too large (at most " + std::to_string(kMaxLayerIndex) + ").");
    }

    const int dur = host.SequenceDurationMS();
    int ws = start ? (snap ? SnapMS(host, *start) : (int)*start) : 0;
    int we = end ? (snap ? SnapMS(host, *end) : (int)*end) : (dur > 0 ? dur : 0);
    if (!end && dur <= 0) {
        for (int l : srcOrder) {
            for (const Effect* ef : src->GetEffectLayer(l)->GetEffects()) we = std::max(we, ef->GetEndTimeMS());
        }
    }
    if (ws < 0 || we <= ws) return BadArgs("'end' must be after 'start' (both >= 0) once snapped to frames.");
    if (offsetRaw > (1LL << 40) || offsetRaw < -(1LL << 40)) return BadArgs("'offset' is out of range.");
    const long long offset = snap ? (long long)SnapMS(host, offsetRaw) : (long long)offsetRaw;

    if (!move && offset == 0 && toLayer < 0) {
        for (Element* t : targets) {
            if (t == src) return BadArgs("Copying a row's effects onto the same layers with no offset changes nothing; give an 'offset' or a different 'to'.");
        }
    }

    // Everything is read before anything changes, so copying onto the source row is safe.
    std::vector<Item> items;
    std::vector<SeqObjectId> lockedSources;
    int skippedOutside = 0;
    std::vector<SeqObjectId> clippedSources;
    for (size_t k = 0; k < srcOrder.size(); ++k) {
        for (Effect* ef : src->GetEffectLayer(srcOrder[k])->GetEffects()) {
            const int s = std::max(ef->GetStartTimeMS(), ws);
            const int en = std::min(ef->GetEndTimeMS(), we);
            if (en <= s) continue;
            if (move && ef->IsLocked()) {
                lockedSources.push_back(ef->GetUid());
                continue;
            }
            long long ns = (long long)s + offset;
            long long ne = (long long)en + offset;
            bool clipped = false;
            if (ns < 0) {
                ns = 0;
                clipped = true;
            }
            if (dur > 0 && ne > dur) {
                ne = dur;
                clipped = true;
            }
            if (ne <= ns) {
                ++skippedOutside;
                continue;
            }
            if (clipped) clippedSources.push_back(ef->GetUid());
            if (ne > std::numeric_limits<int>::max()) {
                return BadArgs("The offset would put an effect past the largest time. Nothing was changed.");
            }
            Item it;
            it.state = EffectState::Of(*ef);
            it.state.startTimeMS = (int)ns;
            it.state.endTimeMS = (int)ne;
            it.srcLayer = srcOrder[k];
            it.layerIdx = targetLayerFor(k);
            items.push_back(std::move(it));
        }
    }

    long long twsL = std::max(0LL, (long long)ws + offset);
    long long tweL = (long long)we + offset;
    if (dur > 0) tweL = std::min(tweL, (long long)dur);
    if (tweL > std::numeric_limits<int>::max() || twsL > std::numeric_limits<int>::max()) {
        return BadArgs("The offset would put the target range past the largest time. Nothing was changed.");
    }
    int tws = (int)twsL;
    int twe = (int)tweL;

    if (move && skippedOutside > 0) {
        return Refused("Moving would push " + std::to_string(skippedOutside) +
                       " effect(s) outside the sequence, which would lose them. Nothing was changed; use a smaller offset or copy instead of move.");
    }
    if (move && !clippedSources.empty()) {
        return Refused("Moving would cut " + std::to_string(clippedSources.size()) +
                       " effect(s) short at the edge of the sequence. Nothing was changed; use a smaller offset or copy instead of move.");
    }
    CommandExecutor& exec = Exec(host);
    return RunEdit(host, LabelOr(args, move ? "Move Effects" : "Copy Effects"), true, [&]() -> SeqAutomationResult {
        std::string ce;
        int removed = 0;
        if (move) {
            for (int l : srcOrder) {
                ClearStats st;
                EffectLayer* layer = src->GetEffectLayer(l);
                if (layer == nullptr || !ClearLayerWindow(host, layer, ws, we, "trim", false, st, ce)) {
                    return Refused("Could not clear the source: " + ce);
                }
                removed += st.deleted + st.trimmed + st.split;
            }
        }
        nlohmann::json out = nlohmann::json::array();
        int totalCopied = 0;
        int totalSkipped = 0;
        for (Element* t : targets) {
            std::set<int> used;
            for (const Item& it : items) used.insert(it.layerIdx);
            for (int idx : used) {
                while ((int)t->GetEffectLayerCount() <= idx) {
                    if (exec.InsertLayer(t, (int)t->GetEffectLayerCount()) == nullptr) {
                        return Refused("Could not add a layer to '" + t->GetFullName() + "'.");
                    }
                }
                if (mode == "replace" && twe > tws) {
                    ClearStats st;
                    if (!ClearLayerWindow(host, t->GetEffectLayer(idx), tws, twe, "trim", false, st, ce)) {
                        return Refused("Could not clear the target window: " + ce);
                    }
                }
            }
            nlohmann::json uids = nlohmann::json::array();
            int copied = 0;
            int skippedOverlap = 0;
            for (const Item& it : items) {
                EffectLayer* layer = t->GetEffectLayer(it.layerIdx);
                const EffectState& st = it.state;
                if (layer == nullptr || Overlaps(layer, st.startTimeMS, st.endTimeMS)) {
                    ++skippedOverlap;
                    continue;
                }
                Effect* created = exec.AddEffect(layer, st.name, st.settings, st.palette, st.startTimeMS, st.endTimeMS, 0, st.isProtected);
                if (created == nullptr) {
                    ++skippedOverlap;
                    continue;
                }
                uids.push_back(UidString(created->GetUid()));
                ++copied;
            }
            if (move && skippedOverlap > 0) {
                return Refused("Moving to '" + t->GetFullName() + "' would skip " + std::to_string(skippedOverlap) +
                               " effect(s) that overlap existing ones, which would lose them. Nothing was changed; use mode \"replace\" or copy instead of move.");
            }
            nlohmann::json tj;
            tj["row"] = t->GetFullName();
            tj["copied"] = copied;
            tj["skipped"] = skippedOverlap + skippedOutside;
            tj["skippedOverlap"] = skippedOverlap;
            tj["skippedOutsideSequence"] = skippedOutside;
            tj["uids"] = uids;
            out.push_back(tj);
            totalCopied += copied;
            totalSkipped += skippedOverlap + skippedOutside;
        }
        nlohmann::json body;
        body["from"] = src->GetFullName();
        body["start"] = ws;
        body["end"] = we;
        body["offset"] = offset;
        body["moved"] = move;
        body["targets"] = out;
        body["copied"] = totalCopied;
        body["skipped"] = totalSkipped;
        nlohmann::json clippedUids = nlohmann::json::array();
        for (SeqObjectId id : clippedSources) clippedUids.push_back(UidString(id));
        body["clipped"] = clippedUids;
        body["removedFromSource"] = removed;
        body["skippedLockedSources"] = nlohmann::json::array();
        for (auto u : lockedSources) body["skippedLockedSources"].push_back(UidString(u));
        return Ok(body);
    });
}

} // namespace

void RegisterCopyCommands(std::vector<SeqAutomationCommand>& out) {
    using nlohmann::json;
    out.push_back({ "copyEffects",
                    "Copy the effects in a time window of one row to one or more other rows (or to the same row, shifted by "
                    "offset, to repeat a phrase) as ONE undo step. Settings, palette, times and the locked flag are copied; "
                    "effects crossing the window edges are clipped to it. Source layer i goes to target layer i (or toLayer + "
                    "position when toLayer is given); missing target layers are created. mode \"replace\" (default) first "
                    "clears the target window like clearTimeRange (locked target effects stay and block overlapping "
                    "copies); \"merge\" keeps everything and skips any copy that would overlap an existing effect. "
                    "move:true removes the copied part from the source (locked source effects are left alone and not "
                    "copied). Effect settings are copied verbatim: effects that name a model (e.g. Duplicate) keep that name. "
                    "Returns the new effect uids per target and copied/skipped counts.",
                    json::parse(R"({"type":"object","properties":{
                        "from":{"type":"string","description":"Source row (model, submodel or strand full name)."},
                        "to":{"description":"Target row name, or a list of row names.",
                              "oneOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]},
                        "layers":{"description":"Source layer indexes (0 = top) or \"all\" (default).",
                                  "oneOf":[{"type":"string","enum":["all"]},{"type":"array","items":{"type":"integer","minimum":0}}]},
                        "toLayer":{"type":"integer","minimum":0,"description":"Put the first selected source layer on this target layer, the next on the following one. Default: same layer index."},
                        "start":{"type":"integer","minimum":0,"description":"Window start in ms (default 0)."},
                        "end":{"type":"integer","minimum":1,"description":"Window end in ms (default the sequence end)."},
                        "offset":{"type":"integer","default":0,"description":"Shift the copies by this many ms (may be negative); copies are clipped to the sequence."},
                        "mode":{"type":"string","enum":["replace","merge"],"default":"replace"},
                        "move":{"type":"boolean","default":false,"description":"Remove the copied part from the source (a remap)."},
                        "snap":{"type":"boolean","default":true,"description":"Snap the window and offset to the frame grid."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["from","to"]})"),
                    &CmdCopyEffects, true, true, true });
}

} // namespace SeqAuto
