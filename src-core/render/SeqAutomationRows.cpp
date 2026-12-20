/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Automation commands: Display elements (sequence rows).

#include "SeqAutomationInternal.h"

#include "CommandExecutor.h"
#include "Element.h"
#include "xLightsShowContext.h"
#include "../models/ModelManager.h"
#include "SequenceElementCommands.h"
#include "SequenceElements.h"

#include <algorithm>

namespace SeqAuto {

namespace {

bool IsTop(const Element* el) {
    return el->GetType() == ElementType::ELEMENT_TYPE_MODEL || el->GetType() == ElementType::ELEMENT_TYPE_TIMING;
}

std::vector<Element*> ModelRows(ISeqAutomationHost& host) {
    std::vector<Element*> out;
    for (Element* el : AllRows(host, false, false)) out.push_back(el);
    return out;
}

SeqObjectId LastTimingUid(ISeqAutomationHost& host) {
    SeqObjectId last = kNoSeqObjectId;
    for (Element* el : AllRows(host, false, true)) {
        if (el->GetType() == ElementType::ELEMENT_TYPE_TIMING) last = el->GetUid();
    }
    return last;
}

// Where among the model rows (excluding `skip`) a request puts something:
// "before" / "after" name a model row, "index" counts model rows from 0
// (timing tracks are not counted). Absent all three: the end.
bool ReadPosition(ISeqAutomationHost& host, const nlohmann::json& args, const Element* skip, int& pos, SeqAutomationResult& err) {
    std::string e;
    auto before = GetString(args, "before", e);
    auto after = GetString(args, "after", e);
    const bool hasIndex = args.contains("index") && !args["index"].is_null();
    const long long index = IntOr(args, "index", 0, e);
    if (!e.empty()) { err = BadArgs(e); return false; }
    const int given = (before ? 1 : 0) + (after ? 1 : 0) + (hasIndex ? 1 : 0);
    if (given > 1) { err = BadArgs("Give only one of 'before', 'after' and 'index'."); return false; }
    std::vector<Element*> models = ModelRows(host);
    models.erase(std::remove(models.begin(), models.end(), skip), models.end());
    pos = (int)models.size();
    if (hasIndex) {
        if (index < 0 || index > (long long)models.size()) {
            err = BadArgs("'index' must be between 0 and " + std::to_string(models.size()) + ".");
            return false;
        }
        pos = (int)index;
        return true;
    }
    const std::string* anchor = before ? &*before : (after ? &*after : nullptr);
    if (anchor == nullptr) return true;
    Element* a = FindRow(host, *anchor);
    if (a == nullptr) { err = NotFound("No row named '" + *anchor + "'."); return false; }
    auto it = std::find(models.begin(), models.end(), a);
    if (it == models.end()) {
        err = Refused("'" + *anchor + "' is not a model or group row, so it cannot be used as a position.");
        return false;
    }
    pos = (int)(it - models.begin()) + (after ? 1 : 0);
    return true;
}

SeqObjectId AnchorAt(ISeqAutomationHost& host, const Element* skip, int pos) {
    std::vector<Element*> models = ModelRows(host);
    models.erase(std::remove(models.begin(), models.end(), skip), models.end());
    if (pos <= 0 || models.empty()) return LastTimingUid(host);
    return models[std::min<size_t>(pos, models.size()) - 1]->GetUid();
}

bool ReadRowNames(const nlohmann::json& args, const char* listKey, const char* oneKey, std::vector<std::string>& names, SeqAutomationResult& err) {
    std::string e;
    auto list = GetStringList(args, listKey, e);
    if (!e.empty()) { err = BadArgs(e); return false; }
    if (list) names = *list;
    if (oneKey != nullptr) {
        auto one = GetString(args, oneKey, e);
        if (!e.empty()) { err = BadArgs(e); return false; }
        if (one) names.push_back(*one);
    }
    if (names.empty()) {
        err = BadArgs(std::string("'") + listKey + "' is required.");
        return false;
    }
    std::vector<std::string> unique;
    for (const auto& n : names) {
        if (std::find(unique.begin(), unique.end(), n) == unique.end()) unique.push_back(n);
    }
    names = unique;
    return true;
}

nlohmann::json OrderJson(ISeqAutomationHost& host) {
    nlohmann::json a = nlohmann::json::array();
    for (Element* el : ModelRows(host)) a.push_back(el->GetName());
    return a;
}

// ---- addRows ------------------------------------------------------------------

SeqAutomationResult CmdAddRows(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::vector<std::string> names;
    SeqAutomationResult err;
    if (!ReadRowNames(args, "models", "model", names, err)) return err;
    SequenceElements& se = Seq(host);
    std::vector<std::string> toAdd;
    nlohmann::json already = nlohmann::json::array();
    for (const auto& n : names) {
        if (const Element* have = se.GetElement(n)) {
            if (IsTop(have)) {
                if (have->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
                    return Refused("'" + n + "' is a timing track; use addTimingTrack.");
                }
                already.push_back(n);
                continue;
            }
        }
        if (n.find('/') != std::string::npos) {
            return Refused("'" + n + "' is a sub row; rows for submodels and strands come with their model.");
        }
        if (host.Show().AllModels.GetModel(n) == nullptr) {
            return NotFound("No model or group named '" + n + "' in the layout.");
        }
        toAdd.push_back(n);
    }
    int pos = 0;
    if (!ReadPosition(host, args, nullptr, pos, err)) return err;
    CommandExecutor& exec = Exec(host);
    return RunEdit(host, LabelOr(args, "Add Rows"), true, [&]() -> SeqAutomationResult {
        SeqObjectId after = AnchorAt(host, nullptr, pos);
        int hint = (int)se.GetNumberOfTimingElements() + pos;
        nlohmann::json added = nlohmann::json::array();
        for (const auto& n : toAdd) {
            ElementSnapshot snap;
            snap.name = n;
            auto cmd = std::make_unique<AddElementCommand>(std::move(snap), after, hint++);
            const SeqObjectId uid = cmd->GetUid();
            CommandResult r = exec.Execute(std::move(cmd));
            if (!r.Ok()) return Refused("Could not add '" + n + "': " + r.message);
            Element* el = se.GetElementFromUid(uid);
            if (el == nullptr) return Refused("Could not add '" + n + "'.");
            after = el->GetUid();
            added.push_back(n);
        }
        nlohmann::json body;
        body["added"] = added;
        body["alreadyPresent"] = already;
        body["order"] = OrderJson(host);
        return Ok(body);
    });
}

// ---- removeRows ---------------------------------------------------------------

SeqAutomationResult CmdRemoveRows(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::vector<std::string> names;
    SeqAutomationResult err;
    if (!ReadRowNames(args, "rows", "row", names, err)) return err;
    std::vector<Element*> rows;
    for (const auto& n : names) {
        Element* el = FindRow(host, n);
        if (el == nullptr) return NotFound("No row named '" + n + "'.");
        if (el->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            return Refused("'" + n + "' is a timing track; use deleteTimingTrack.");
        }
        if (!IsTop(el)) {
            return Refused("'" + n + "' is a submodel/strand row; it can't be removed on its own. Remove its model row instead.");
        }
        rows.push_back(el);
    }
    CommandExecutor& exec = Exec(host);
    std::vector<std::pair<SeqObjectId, std::string>> targets;
    int effects = 0;
    for (Element* el : rows) {
        targets.push_back({ el->GetUid(), el->GetName() });
        effects += el->GetEffectCount();
    }
    return RunEdit(host, LabelOr(args, "Remove Rows"), true, [&]() -> SeqAutomationResult {
        nlohmann::json removed = nlohmann::json::array();
        for (const auto& t : targets) {
            // Keep the named views' definitions: a view skips names the
            // sequence doesn't have, and undo (or a rollback) only restores
            // the row itself, not a view membership dropped here.
            CommandResult r = exec.Execute(std::make_unique<DeleteElementCommand>(t.first, true));
            if (!r.Ok()) return Refused("Could not remove '" + t.second + "': " + r.message);
            removed.push_back(t.second);
        }
        nlohmann::json body;
        body["removed"] = removed;
        body["effectsRemoved"] = effects;
        body["order"] = OrderJson(host);
        return Ok(body);
    });
}

// ---- moveRow --------------------------------------------------------------------

SeqAutomationResult CmdMoveRow(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string e;
    auto name = GetString(args, "row", e);
    if (!e.empty()) return BadArgs(e);
    if (!name || name->empty()) return BadArgs("'row' is required.");
    Element* row = FindRow(host, *name);
    if (row == nullptr) return NotFound("No row named '" + *name + "'.");
    if (row->GetType() == ElementType::ELEMENT_TYPE_TIMING) return Refused("'" + *name + "' is a timing track; timing tracks can't be moved here.");
    if (!IsTop(row)) return Refused("'" + *name + "' is a submodel/strand row; it moves with its model.");
    const auto has = [&](const char* k) { return args.contains(k) && !args[k].is_null(); };
    if (!has("before") && !has("after") && !has("index")) return BadArgs("One of 'before', 'after' or 'index' is required.");
    SeqAutomationResult err;
    int pos = 0;
    if (!ReadPosition(host, args, row, pos, err)) return err;
    {
        std::vector<Element*> models = ModelRows(host);
        const int cur = (int)(std::find(models.begin(), models.end(), row) - models.begin());
        if (cur == pos) {
            nlohmann::json body;
            body["moved"] = false;
            body["order"] = OrderJson(host);
            return Ok(body);
        }
    }
    const SeqObjectId after = AnchorAt(host, row, pos);
    const int hint = (int)Seq(host).GetNumberOfTimingElements() + pos;
    CommandExecutor& exec = Exec(host);
    return RunEdit(host, LabelOr(args, "Move Row"), true, [&]() -> SeqAutomationResult {
        CommandResult r = exec.Execute(std::make_unique<MoveElementCommand>(row->GetUid(), after, hint));
        if (!r.Ok()) return Refused("Could not move '" + *name + "': " + r.message);
        nlohmann::json body;
        body["moved"] = true;
        body["index"] = pos;
        body["order"] = OrderJson(host);
        return Ok(body);
    });
}

// ---- setRowVisible ----------------------------------------------------------------

SeqAutomationResult CmdSetRowVisible(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::vector<std::string> names;
    SeqAutomationResult err;
    if (!ReadRowNames(args, "rows", "row", names, err)) return err;
    std::string e;
    if (!args.contains("visible")) return BadArgs("'visible' is required.");
    const bool visible = BoolOr(args, "visible", true, e);
    if (!e.empty()) return BadArgs(e);
    std::vector<Element*> rows;
    for (const auto& n : names) {
        Element* el = FindRow(host, n);
        if (el == nullptr) return NotFound("No row named '" + n + "'.");
        if (!IsTop(el)) return Refused("'" + n + "' is a submodel/strand row; show or hide its model row instead.");
        rows.push_back(el);
    }
    // Visibility changes directly, with no command for the session's watcher
    // to see, so check the session's rows here.
    if (const auto& allowed = host.SessionRows(); !allowed.empty()) {
        for (Element* el : rows) {
            const bool ok = std::any_of(allowed.begin(), allowed.end(), [&](const std::string& a) { return FindRow(host, a) == el; });
            if (!ok) {
                std::string list;
                for (const auto& a : allowed) list += (list.empty() ? "" : ", ") + a;
                return Refused("The edit session only allows changes to: " + list + ". Nothing was changed.");
            }
        }
    }
    nlohmann::json changed = nlohmann::json::array();
    for (Element* el : rows) {
        if (el->GetVisible() == visible) continue;
        el->SetVisible(visible);
        if (auto* te = dynamic_cast<TimingElement*>(el)) te->SetMasterVisible(visible);
        changed.push_back(el->GetName());
    }
    if (!changed.empty()) host.AfterEdit(true);
    nlohmann::json body;
    body["visible"] = visible;
    body["changed"] = changed;
    return Ok(body);
}

} // namespace

void RegisterRowsCommands(std::vector<SeqAutomationCommand>& out) {
    using nlohmann::json;
    out.push_back({ "addRows",
                    "Add model or group rows to the sequence (Display Elements). Each name must be a model or group in the "
                    "layout; rows already in the sequence are reported in alreadyPresent, not an error. New rows get one "
                    "empty layer; their submodel/strand rows come with them. Place them with before, after or index "
                    "(default: the end). Timing tracks have addTimingTrack. Only the master view is changed.",
                    json::parse(R"({"type":"object","properties":{
                        "models":{"type":"array","items":{"type":"string"},"description":"Model or group names."},
                        "model":{"type":"string","description":"A single model (instead of models)."},
                        "before":{"type":"string","description":"Insert before this model/group row."},
                        "after":{"type":"string","description":"Insert after this model/group row."},
                        "index":{"type":"integer","minimum":0,"description":"Insert at this model-row position (timing tracks not counted)."},
                        "label":{"type":"string","description":"Undo label."}}})"),
                    &CmdAddRows, true, true, true });
    out.push_back({ "removeRows",
                    "Remove model or group rows, with all their layers and effects, from the sequence. One undo step "
                    "restores the rows and their effects. Refused for timing tracks (use deleteTimingTrack), for "
                    "submodel/strand rows (remove the model row) and when a row holds a locked effect. Named views keep "
                    "the row's name, so it shows in them again if the row is added back.",
                    json::parse(R"({"type":"object","properties":{
                        "rows":{"type":"array","items":{"type":"string"},"description":"Model or group row names."},
                        "row":{"type":"string","description":"A single row (instead of rows)."},
                        "label":{"type":"string","description":"Undo label."}}})"),
                    &CmdRemoveRows, true, true, true });
    out.push_back({ "moveRow",
                    "Reorder one model or group row in the master view. Give exactly one of before / after (another model "
                    "or group row) or index (position among model rows, 0 = first below the timing tracks). Reply "
                    "has moved:false when it is already there, and the resulting order of model rows.",
                    json::parse(R"({"type":"object","properties":{
                        "row":{"type":"string"},
                        "before":{"type":"string","description":"Put the row immediately before this row."},
                        "after":{"type":"string","description":"Put the row immediately after this row."},
                        "index":{"type":"integer","minimum":0,"description":"Final position among model rows."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["row"]})"),
                    &CmdMoveRow, true, true, true });
    out.push_back({ "setRowVisible",
                    "Show or hide model, group or timing rows in the master view (the Display Elements checkboxes). A "
                    "display setting: it is not undoable and is not sent to collaborators, but like other changes it needs an edit session. Hidden rows "
                    "keep their effects.",
                    json::parse(R"({"type":"object","properties":{
                        "rows":{"type":"array","items":{"type":"string"}},
                        "row":{"type":"string","description":"A single row (instead of rows)."},
                        "visible":{"type":"boolean"}},
                        "required":["visible"]})"),
                    // An edit for approval purposes, though it records nothing to undo.
                    &CmdSetRowVisible, true, false, true });
}

} // namespace SeqAuto
