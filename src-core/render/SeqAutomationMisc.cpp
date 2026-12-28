/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Automation commands: Symbols, sequence faces, tags, row render-disable, timing fixed interval.

#include "SeqAutomationInternal.h"

#include <algorithm>
#include <limits>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "EffectSymbol.h"
#include "EffectSymbolManager.h"
#include "Element.h"
#include "SequenceElementCommands.h"
#include "SequenceElements.h"
#include "SequenceFaces.h"
#include "xLightsShowContext.h"

namespace SeqAuto {

namespace {

using json = nlohmann::json;

// ---- symbols ----------------------------------------------------------------

EffectSymbol* FindSymbol(ISeqAutomationHost& host, const std::string& idOrName) {
    EffectSymbolManager& mgr = Seq(host).GetEffectSymbolManager();
    if (EffectSymbol* s = mgr.GetSymbol(idOrName)) return s;
    return mgr.GetSymbolByName(idOrName);
}

json SymbolJson(ISeqAutomationHost& host, const EffectSymbol* s) {
    EffectSymbolManager& mgr = Seq(host).GetEffectSymbolManager();
    json j;
    j["id"] = s->GetId();
    j["name"] = s->GetName();
    j["effect"] = s->GetEffectType();
    j["settings"] = s->GetSettingsAsString();
    j["palette"] = s->GetPalette();
    json uids = json::array();
    for (const Effect* e : mgr.GetLinkedEffects(s->GetId())) {
        uids.push_back(UidString(e->GetUid()));
    }
    j["linked"] = uids;
    return j;
}

bool ReadSymbol(ISeqAutomationHost& host, const json& args, EffectSymbol*& sym, SeqAutomationResult& err) {
    std::string e;
    auto name = GetString(args, "symbol", e);
    if (!e.empty()) { err = BadArgs(e); return false; }
    if (!name || name->empty()) { err = BadArgs("'symbol' (a symbol name or id) is required."); return false; }
    sym = FindSymbol(host, *name);
    if (sym == nullptr) { err = NotFound("No symbol '" + *name + "'."); return false; }
    return true;
}

// Symbols are for effects; a timing mark's "effect" is its label, which
// linking would overwrite.
bool IsTimingMark(const Effect* e) {
    return e != nullptr && e->GetParentEffectLayer() != nullptr && e->GetParentEffectLayer()->IsTimingLayer();
}

bool ReadEffects(ISeqAutomationHost& host, const json& args, const char* key, std::vector<Effect*>& out, SeqAutomationResult& err) {
    std::string e;
    auto list = GetStringList(args, key, e);
    if (!e.empty()) { err = BadArgs(e); return false; }
    if (!list || list->empty()) { err = BadArgs(std::string("'") + key + "' (a list of effect uids) is required."); return false; }
    for (const auto& u : *list) {
        auto uid = ParseUid(u);
        if (!uid) { err = BadArgs("'" + u + "' is not an effect uid."); return false; }
        EffectRef ref = FindEffect(host, *uid);
        if (!ref) { err = NotFound("No effect with uid " + u + "."); return false; }
        if (IsTimingMark(ref.effect)) { err = BadArgs(u + " is a timing mark, not an effect."); return false; }
        if (std::find(out.begin(), out.end(), ref.effect) == out.end()) out.push_back(ref.effect);
    }
    return true;
}

SeqAutomationResult CmdListSymbols(ISeqAutomationHost& host, const json&) {
    json arr = json::array();
    for (const EffectSymbol* s : Seq(host).GetEffectSymbolManager().GetAllSymbols()) {
        arr.push_back(SymbolJson(host, s));
    }
    std::sort(arr.begin(), arr.end(), [](const json& a, const json& b) { return a["name"].get<std::string>() < b["name"].get<std::string>(); });
    return Ok({ { "symbols", arr } });
}

SeqAutomationResult CmdCreateSymbol(ISeqAutomationHost& host, const json& args) {
    std::string e;
    auto name = GetString(args, "name", e);
    auto from = GetString(args, "effect", e);
    auto type = GetString(args, "effectType", e);
    const bool link = BoolOr(args, "link", true, e);
    if (!e.empty()) return BadArgs(e);
    if (!name || name->empty()) return BadArgs("'name' is required.");
    if (from.has_value() == type.has_value()) return BadArgs("Give either 'effect' (the uid of an effect to copy) or 'effectType' (with optional 'settings' and 'palette').");
    SequenceElements& seq = Seq(host);
    EffectSymbolManager& mgr = seq.GetEffectSymbolManager();
    if (mgr.SymbolNameExists(*name)) return Refused("A symbol named '" + *name + "' already exists.");

    Effect* source = nullptr;
    EffectSymbol probe("", *name);
    if (from) {
        auto uid = ParseUid(*from);
        if (!uid) return BadArgs("'effect' is not an effect uid.");
        EffectRef ref = FindEffect(host, *uid);
        if (!ref) return NotFound("No effect with uid " + *from + ".");
        if (IsTimingMark(ref.effect)) return BadArgs(*from + " is a timing mark, not an effect.");
        source = ref.effect;
        probe.CopyFromEffect(source);
    } else {
        if (host.Show().GetEffectManager().GetEffectIndex(*type) == -1) return BadArgs("Unknown effect type '" + *type + "'.");
        probe.SetEffectType(*type);
        if (args.contains("settings") && !args["settings"].is_null()) {
            auto native = ToNativeSettings(args["settings"], e);
            if (!native) return BadArgs(e);
            if (!CallerMayUseFiles(host)) {
                // A symbol's settings reach effects through linkSymbol.
                if (std::string k = FileSettingOutsideShow(host, *native); !k.empty()) {
                    return Error(403, "'" + k + "' names a file that isn't in the show or media folders; only programs on this computer may do that.");
                }
            }
            probe.SetSettingsFromString(*native);
        }
        probe.SetPalette(StringOr(args, "palette", "", e));
        if (!e.empty()) return BadArgs(e);
    }
    CommandExecutor& exec = Exec(host);
    const std::string id = mgr.NewSymbolId();
    return RunEdit(host, LabelOr(args, "Create Symbol"), false, [&]() -> SeqAutomationResult {
        if (!exec.Execute(std::make_unique<SetEffectSymbolCommand>(id, EffectSymbolDef::Of(probe))).Ok()) {
            return Refused("Could not create the symbol.");
        }
        if (source != nullptr && link) {
            if (SymbolEdits::Link(seq, { source }, id, true, "Create Symbol") != 1) return Refused("Could not link the effect to the new symbol.");
        }
        EffectSymbol* made = mgr.GetSymbol(id);
        return Ok(made ? SymbolJson(host, made) : json::object());
    });
}

SeqAutomationResult CmdUpdateSymbol(ISeqAutomationHost& host, const json& args) {
    EffectSymbol* sym = nullptr;
    SeqAutomationResult err;
    if (!ReadSymbol(host, args, sym, err)) return err;
    std::string e;
    auto from = GetString(args, "effect", e);
    if (!e.empty()) return BadArgs(e);
    if (!from) return BadArgs("'effect' (the uid of the effect to take the definition from) is required.");
    auto uid = ParseUid(*from);
    if (!uid) return BadArgs("'effect' is not an effect uid.");
    EffectRef ref = FindEffect(host, *uid);
    if (!ref) return NotFound("No effect with uid " + *from + ".");
    if (IsTimingMark(ref.effect)) return BadArgs(*from + " is a timing mark, not an effect.");
    const std::string id = sym->GetId();
    SequenceElements& seq = Seq(host);
    for (Effect* linked : seq.GetEffectSymbolManager().GetLinkedEffects(id)) {
        if (linked != ref.effect && linked->IsLocked()) {
            return Refused("Effect " + UidString(linked->GetUid()) + ", linked to the symbol, is locked. Nothing was changed.");
        }
    }
    return RunEdit(host, LabelOr(args, "Update Symbol"), false, [&]() -> SeqAutomationResult {
        if (!SymbolEdits::UpdateFromEffect(seq, id, ref.effect, "Update Symbol")) return Refused("Could not update the symbol.");
        return Ok(SymbolJson(host, seq.GetEffectSymbolManager().GetSymbol(id)));
    });
}

SeqAutomationResult CmdLinkSymbol(ISeqAutomationHost& host, const json& args) {
    EffectSymbol* sym = nullptr;
    SeqAutomationResult err;
    if (!ReadSymbol(host, args, sym, err)) return err;
    std::vector<Effect*> effects;
    if (!ReadEffects(host, args, "effects", effects, err)) return err;
    for (Effect* e : effects) {
        if (e->IsLocked()) return Refused("Effect " + UidString(e->GetUid()) + " is locked. Nothing was changed.");
    }
    const std::string id = sym->GetId();
    SequenceElements& seq = Seq(host);
    return RunEdit(host, LabelOr(args, "Link to Symbol"), false, [&]() -> SeqAutomationResult {
        const int n = SymbolEdits::Link(seq, effects, id, true, "Link to Symbol");
        if (n != (int)effects.size()) return Refused("Could not link every effect.");
        return Ok({ { "linked", n }, { "symbol", SymbolJson(host, seq.GetEffectSymbolManager().GetSymbol(id)) } });
    });
}

SeqAutomationResult CmdUnlinkSymbol(ISeqAutomationHost& host, const json& args) {
    std::vector<Effect*> effects;
    SeqAutomationResult err;
    if (!ReadEffects(host, args, "effects", effects, err)) return err;
    SequenceElements& seq = Seq(host);
    return RunEdit(host, LabelOr(args, "Unlink from Symbol"), false, [&]() -> SeqAutomationResult {
        const int n = SymbolEdits::Unlink(seq, effects, true, "Unlink from Symbol");
        return Ok({ { "unlinked", n } });
    });
}

SeqAutomationResult CmdRenameSymbol(ISeqAutomationHost& host, const json& args) {
    EffectSymbol* sym = nullptr;
    SeqAutomationResult err;
    if (!ReadSymbol(host, args, sym, err)) return err;
    std::string e;
    auto name = GetString(args, "name", e);
    if (!e.empty()) return BadArgs(e);
    if (!name || name->empty()) return BadArgs("'name' is required.");
    if (*name == sym->GetName()) return Ok({ { "id", sym->GetId() }, { "name", *name } });
    SequenceElements& seq = Seq(host);
    if (seq.GetEffectSymbolManager().SymbolNameExists(*name)) return Refused("A symbol named '" + *name + "' already exists.");
    const std::string id = sym->GetId();
    return RunEdit(host, LabelOr(args, "Rename Symbol"), false, [&]() -> SeqAutomationResult {
        if (!SymbolEdits::Rename(seq, id, *name)) return Refused("Could not rename the symbol.");
        return Ok({ { "id", id }, { "name", *name } });
    });
}

SeqAutomationResult CmdDeleteSymbol(ISeqAutomationHost& host, const json& args) {
    EffectSymbol* sym = nullptr;
    SeqAutomationResult err;
    if (!ReadSymbol(host, args, sym, err)) return err;
    const std::string id = sym->GetId();
    const std::string name = sym->GetName();
    SequenceElements& seq = Seq(host);
    const size_t linked = seq.GetEffectSymbolManager().GetLinkedEffectCount(id);
    return RunEdit(host, LabelOr(args, "Delete Symbol"), false, [&]() -> SeqAutomationResult {
        if (!SymbolEdits::Delete(seq, id)) return Refused("Could not delete the symbol.");
        return Ok({ { "deleted", name }, { "unlinked", (int)linked } });
    });
}

// ---- sequence faces -----------------------------------------------------------

SeqAutomationResult CmdGetSequenceFaces(ISeqAutomationHost& host, const json&) {
    json faces = json::object();
    for (const auto& [name, def] : Seq(host).GetSequenceFaces().GetFaces()) {
        json d = json::object();
        for (const auto& [k, v] : def) d[k] = v;
        faces[name] = d;
    }
    return Ok({ { "faces", faces } });
}

SeqAutomationResult CmdSetSequenceFace(ISeqAutomationHost& host, const json& args) {
    std::string e;
    auto name = GetString(args, "name", e);
    if (!e.empty()) return BadArgs(e);
    if (!name || name->empty()) return BadArgs("'name' is required.");
    if (!args.contains("definition")) return BadArgs("'definition' is required (an object of strings, or null to delete the face).");
    const json& def = args["definition"];
    std::optional<SetSequenceFaceCommand::FaceDefinition> definition;
    if (!def.is_null()) {
        if (!def.is_object()) return BadArgs("'definition' must be an object of strings, or null.");
        SetSequenceFaceCommand::FaceDefinition d;
        for (auto it = def.begin(); it != def.end(); ++it) {
            if (!it.value().is_string()) return BadArgs("Every value in 'definition' must be a string.");
            d[it.key()] = it.value().get<std::string>();
            if (SequenceFaces::IsImageKey(it.key()) && !it.value().get<std::string>().empty() &&
                !CallerMayUseFiles(host) && !FileInShow(host, it.value().get<std::string>())) {
                return Error(403, "'" + it.key() + "' names a file that isn't in the show or media folders; only programs on this computer may do that.");
            }
        }
        definition = std::move(d);
    } else if (Seq(host).GetSequenceFaces().GetFace(*name) == nullptr) {
        return NotFound("No sequence face named '" + *name + "'.");
    }
    CommandExecutor& exec = Exec(host);
    return RunEdit(host, LabelOr(args, definition ? "Set Sequence Face" : "Delete Sequence Face"), false, [&]() -> SeqAutomationResult {
        auto r = exec.Execute(std::make_unique<SetSequenceFaceCommand>(*name, definition));
        if (!r.Ok()) return Refused("Could not change the face: " + r.message);
        return Ok({ { "name", *name }, { "deleted", !definition.has_value() } });
    });
}

// ---- tags ------------------------------------------------------------------------

SeqAutomationResult CmdGetTags(ISeqAutomationHost& host, const json&) {
    json tags = json::array();
    for (int i = 0; i < SequenceElements::TagCount; ++i) {
        const int p = Seq(host).GetTagPosition(i);
        tags.push_back({ { "index", i }, { "ms", p < 0 ? json(nullptr) : json(p) } });
    }
    return Ok({ { "tags", tags } });
}

SeqAutomationResult CmdSetTag(ISeqAutomationHost& host, const json& args) {
    std::string e;
    auto index = GetInt(args, "index", e);
    if (!e.empty()) return BadArgs(e);
    if (!index) return BadArgs("'index' is required.");
    if (*index < 0 || *index >= SequenceElements::TagCount) return BadArgs("'index' must be 0 to " + std::to_string(SequenceElements::TagCount - 1) + ".");
    long long ms = -1;
    if (args.contains("ms") && !args["ms"].is_null()) {
        auto v = GetInt(args, "ms", e);
        if (!e.empty()) return BadArgs(e);
        if (!v || *v < 0) return BadArgs("'ms' must be zero or more, or null to clear the tag.");
        ms = SnapMS(host, *v);
    }
    CommandExecutor& exec = Exec(host);
    return RunEdit(host, LabelOr(args, "Set Tag"), false, [&]() -> SeqAutomationResult {
        if (Seq(host).GetTagPosition((int)*index) != ms) {
            auto r = exec.Execute(std::make_unique<SetTagCommand>((int)*index, (int)ms));
            if (!r.Ok()) return Refused("Could not set the tag: " + r.message);
        }
        return Ok({ { "index", *index }, { "ms", ms < 0 ? json(nullptr) : json(ms) } });
    });
}

// ---- rows ---------------------------------------------------------------------------

SeqAutomationResult CmdSetRowRenderDisabled(ISeqAutomationHost& host, const json& args) {
    std::string e;
    std::vector<std::string> names;
    auto list = GetStringList(args, "rows", e);
    if (!e.empty()) return BadArgs(e);
    if (list) names = *list;
    auto one = GetString(args, "row", e);
    if (!e.empty()) return BadArgs(e);
    if (one) names.push_back(*one);
    if (names.empty()) return BadArgs("'rows' (or 'row') is required.");
    const bool disabled = BoolOr(args, "disabled", true, e);
    if (!e.empty()) return BadArgs(e);
    std::vector<Element*> rows;
    for (const auto& n : names) {
        Element* el = FindRow(host, n);
        if (el == nullptr) return NotFound("No row named '" + n + "'.");
        if (std::find(rows.begin(), rows.end(), el) == rows.end()) rows.push_back(el);
    }
    SequenceElements& seq = Seq(host);
    return RunEdit(host, LabelOr(args, disabled ? "Disable Rendering" : "Enable Rendering"), false, [&]() -> SeqAutomationResult {
        json changed = json::array();
        for (Element* el : rows) {
            if (el->IsRenderDisabledFlag() == disabled) continue;
            if (!ElementEdits::SetRenderDisabled(seq, el, disabled)) return Refused("Could not change row '" + el->GetName() + "'.");
            changed.push_back(el->GetName());
        }
        return Ok({ { "disabled", disabled }, { "changed", changed } });
    });
}

// Leaves the track with one layer that holds the marks of its interval.
bool MakeFixedMarks(ISeqAutomationHost& host, TimingElement* timing, int interval) {
    CommandExecutor& exec = Exec(host);
    while (timing->GetEffectLayerCount() > 1) {
        if (!exec.RemoveLayer(timing, (int)timing->GetEffectLayerCount() - 1)) return false;
    }
    EffectLayer* layer = timing->GetEffectLayerCount() == 0 ? exec.InsertLayer(timing, 0) : timing->GetEffectLayer(0);
    if (layer == nullptr) return false;

    const auto marks = TimingElement::FixedMarks(interval, host.SequenceDurationMS(), Seq(host).GetFrequency());
    const auto& now = layer->GetEffects();
    if (std::equal(now.begin(), now.end(), marks.begin(), marks.end(), [](const Effect* e, const std::pair<int, int>& m) {
            return e->GetStartTimeMS() == m.first && e->GetEndTimeMS() == m.second && e->GetEffectName().empty() && !e->IsLocked();
        })) {
        return true;
    }
    std::vector<EffectState> states(marks.size());
    for (size_t i = 0; i < marks.size(); ++i) {
        states[i].startTimeMS = marks[i].first;
        states[i].endTimeMS = marks[i].second;
    }
    return exec.ExecuteInStep(std::make_unique<ReplaceLayerContentsCommand>(LocatorOf(layer), std::move(states))).Ok();
}

SeqAutomationResult CmdSetTimingFixed(ISeqAutomationHost& host, const json& args) {
    std::string e;
    auto track = GetString(args, "track", e);
    auto ms = GetInt(args, "ms", e);
    if (!e.empty()) return BadArgs(e);
    if (!track || track->empty()) return BadArgs("'track' is required.");
    if (!ms) return BadArgs("'ms' is required (0 makes the track variable).");
    if (*ms < 0) return BadArgs("'ms' must be zero or more.");
    Element* row = FindRow(host, *track);
    TimingElement* timing = dynamic_cast<TimingElement*>(row);
    if (row == nullptr) return NotFound("No row named '" + *track + "'.");
    if (timing == nullptr) return BadArgs("'" + *track + "' is not a timing track.");
    if (*ms > 0) {
        if (*ms < FrameMS(host)) return BadArgs("'ms' must be at least the sequence's frame time (" + std::to_string(FrameMS(host)) + " ms).");
        if (*ms > std::numeric_limits<int>::max() - FrameMS(host)) return BadArgs("'ms' is too long.");
        if (host.IsCollabClient()) return Refused("A timing track can't be made fixed while joined to a collaboration session; run it on the host.");
        // A fixed track is saved as its interval alone, so its marks (words,
        // phonemes, locked marks) would be gone after the next save.
        bool marks = false;
        for (size_t l = 0; l < timing->GetEffectLayerCount() && !marks; ++l) {
            marks = timing->GetEffectLayer((int)l)->GetEffectCount() > 0;
        }
        bool discard = false;
        if (args.contains("discardMarks")) {
            if (!args["discardMarks"].is_boolean()) return BadArgs("'discardMarks' must be true or false.");
            discard = args["discardMarks"].get<bool>();
        }
        if (marks && !discard && timing->GetFixedTiming() == 0) {
            return Refused("'" + *track + "' has marks, and a fixed track is saved without them. Pass discardMarks:true to make it fixed anyway. Nothing was changed.");
        }
    }
    SequenceElements& seq = Seq(host);
    const int interval = TimingElement::FixedInterval((int)*ms, seq.GetFrequency());
    const bool rowsChange = interval > 0 && timing->GetEffectLayerCount() != 1;
    return RunEdit(host, LabelOr(args, "Set Timing Interval"), rowsChange, [&]() -> SeqAutomationResult {
        if (!ElementEdits::SetTimingFixed(seq, timing, interval)) return Refused("Could not change the track.");
        if (interval > 0 && !MakeFixedMarks(host, timing, interval)) return Refused("Could not make the track's marks.");
        return Ok({ { "track", timing->GetName() }, { "ms", interval } });
    });
}

} // namespace

void RegisterMiscCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "listSymbols",
                    "List the sequence's effect symbols. A symbol is a shared effect definition (effect type, settings, palette) "
                    "that effects can be linked to; changing the symbol changes every linked effect. Each entry has id, name, "
                    "effect, settings, palette and linked (the uids of the effects linked to it).",
                    json::parse(R"({"type":"object","properties":{}})"), &CmdListSymbols, false, false, true });
    out.push_back({ "createSymbol",
                    "Create an effect symbol (a shared effect definition). Give 'effect' (the uid of an effect to copy; it is "
                    "linked to the new symbol unless link is false) or 'effectType' with optional 'settings' and 'palette'. "
                    "Names are unique.",
                    json::parse(R"({"type":"object","properties":{
                        "name":{"type":"string"},
                        "effect":{"type":"string","description":"Uid of an effect to take type, settings and palette from."},
                        "effectType":{"type":"string","description":"Effect name (instead of 'effect'), e.g. \"Bars\"."},
                        "settings":{"description":"With effectType: settings object (key -> value) or native \"k=v,k2=v2\" string."},
                        "palette":{"type":"string","description":"With effectType: native palette string."},
                        "link":{"type":"boolean","default":true,"description":"With 'effect': link that effect to the symbol."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["name"]})"),
                    &CmdCreateSymbol, true, false, true });
    out.push_back({ "updateSymbol",
                    "Replace a symbol's definition with the type, settings and palette of an effect; every other effect "
                    "linked to the symbol takes the new definition.",
                    json::parse(R"({"type":"object","properties":{
                        "symbol":{"type":"string","description":"Symbol name or id."},
                        "effect":{"type":"string","description":"Uid of the effect to copy."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["symbol","effect"]})"),
                    &CmdUpdateSymbol, true, false, true });
    out.push_back({ "linkSymbol",
                    "Link effects to a symbol. Each effect takes the symbol's effect type, settings and palette (its timing is "
                    "kept) and follows later changes to the symbol.",
                    json::parse(R"({"type":"object","properties":{
                        "symbol":{"type":"string","description":"Symbol name or id."},
                        "effects":{"type":"array","items":{"type":"string"},"description":"Effect uids."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["symbol","effects"]})"),
                    &CmdLinkSymbol, true, false, true });
    out.push_back({ "unlinkSymbol",
                    "Unlink effects from their symbol. They keep the settings they have now. Effects that are not linked are skipped.",
                    json::parse(R"({"type":"object","properties":{
                        "effects":{"type":"array","items":{"type":"string"},"description":"Effect uids."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["effects"]})"),
                    &CmdUnlinkSymbol, true, false, true });
    out.push_back({ "renameSymbol",
                    "Rename an effect symbol. The new name must not be in use.",
                    json::parse(R"({"type":"object","properties":{
                        "symbol":{"type":"string","description":"Symbol name or id."},
                        "name":{"type":"string"},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["symbol","name"]})"),
                    &CmdRenameSymbol, true, false, true });
    out.push_back({ "deleteSymbol",
                    "Delete an effect symbol. Effects linked to it are unlinked and keep their current settings.",
                    json::parse(R"({"type":"object","properties":{
                        "symbol":{"type":"string","description":"Symbol name or id."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["symbol"]})"),
                    &CmdDeleteSymbol, true, false, true });
    out.push_back({ "getSequenceFaces",
                    "List the sequence-level face definitions (image-based Faces shared by every model in the sequence): "
                    "name -> {attribute -> value}, with image paths under Mouth-<PHONEME>-EyesOpen / -EyesClosed keys.",
                    json::parse(R"({"type":"object","properties":{}})"), &CmdGetSequenceFaces, false, false, true });
    out.push_back({ "setSequenceFace",
                    "Create, replace or delete a sequence-level face definition. definition is an object of string "
                    "attributes (same shape getSequenceFaces returns); null deletes the face.",
                    json::parse(R"({"type":"object","properties":{
                        "name":{"type":"string"},
                        "definition":{"description":"Object of string attributes, or null to delete.","oneOf":[{"type":"object","additionalProperties":{"type":"string"}},{"type":"null"}]},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["name","definition"]})"),
                    &CmdSetSequenceFace, true, false, true });
    out.push_back({ "getTags",
                    "List the ten timeline tags (bookmarks 0-9) with their position in ms, or null when unset.",
                    json::parse(R"({"type":"object","properties":{}})"), &CmdGetTags, false, false, true });
    out.push_back({ "setTag",
                    "Set timeline tag 0-9 to a time in ms (snapped to the frame grid), or clear it with ms null.",
                    json::parse(R"({"type":"object","properties":{
                        "index":{"type":"integer","minimum":0,"maximum":9},
                        "ms":{"type":["integer","null"],"minimum":0},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["index"]})"),
                    &CmdSetTag, true, false, true });
    out.push_back({ "setRowRenderDisabled",
                    "Leave rows out of rendering (or put them back). Applies to models, submodels, strands and timing rows; "
                    "the flag is saved in the sequence.",
                    json::parse(R"({"type":"object","properties":{
                        "rows":{"type":"array","items":{"type":"string"},"description":"Full row names."},
                        "row":{"type":"string","description":"A single row (instead of rows)."},
                        "disabled":{"type":"boolean","default":true},
                        "label":{"type":"string","description":"Undo label."}}})"),
                    &CmdSetRowRenderDisabled, true, false, true });
    out.push_back({ "setTimingFixed",
                    "Set a timing track's fixed interval in ms (a fixed track has evenly spaced marks that are not edited by "
                    "hand); 0 makes it a variable track. A fixed track is saved as its interval only, so making a track that "
                    "has marks fixed is refused unless discardMarks is true (its marks and extra layers are then replaced). "
                    "The interval must be at least the sequence's frame time and is rounded to whole frames; 'ms' in the "
                    "reply is the one used. Making a track fixed is refused on a collaboration client.",
                    json::parse(R"({"type":"object","properties":{
                        "track":{"type":"string","description":"Timing track name."},
                        "ms":{"type":"integer","minimum":0},
                        "discardMarks":{"type":"boolean","default":false,"description":"Make a track with marks fixed anyway."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["track","ms"]})"),
                    &CmdSetTimingFixed, true, false, true });
}

} // namespace SeqAuto
