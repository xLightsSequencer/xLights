/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Automation commands: Importing another sequence with a JSON mapping.

#include "SeqAutomationInternal.h"

#include "../import_export/XsqImport.h"
#include "../models/Model.h"
#include "../utils/ExternalHooks.h"
#include "../utils/string_utils.h"
#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"
#include "RenderContext.h"
#include "SequenceEditCapture.h"
#include "SequenceElements.h"
#include "SequenceFile.h"
#include "SequencePackage.h"
#include "xLightsShowContext.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <unordered_set>

namespace SeqAuto {

namespace {

// Opens a .xsq, or a packaged sequence (.xsqz / .zip), the way the iPad import does.
std::optional<SeqAutomationResult> LoadSource(ISeqAutomationHost& host, const std::string& path, XsqImportSource& out) {
    if (path.empty()) return BadArgs("'file' is required: the path of a .xsq or .xsqz sequence on this computer.");
    if (!CallerMayUseFiles(host)) {
        return Error(403, "Only programs on this computer may import from a file path.");
    }
    ObtainAccessToURL(path, false);
    if (!FileExists(path)) return NotFound("No file '" + path + "'.");
    if (std::string why = out.Load(path, host.Show()); !why.empty()) {
        return BadArgs("'" + path + "': " + why);
    }
    return std::nullopt;
}

using Node = BasicImportMappingNode;

void Visit(Node* n, const std::function<void(Node*)>& f) {
    f(n);
    for (unsigned int i = 0; i < n->GetChildCount(); ++i) {
        if (Node* c = n->GetNthChild(i)) Visit(c, f);
    }
}

nlohmann::json TypeOf(const Node* n) {
    if (!n->_node.empty()) return "Node";
    if (n->_strand.empty()) return n->_group ? "ModelGroup" : "Model";
    return n->_isSubmodel ? "SubModel" : "Strand";
}

Node* FindTarget(std::vector<std::unique_ptr<Node>>& targets, const std::string& name) {
    Node* found = nullptr;
    const std::string canon = Lower(Trim(name));
    for (int pass = 0; pass < 2 && found == nullptr; ++pass) {
        for (auto& r : targets) {
            Visit(r.get(), [&](Node* n) {
                if (found != nullptr) return;
                const std::string full = n->GetModelName();
                if (pass == 0 ? full == name : Lower(Trim(full)) == canon) found = n;
            });
        }
    }
    return found;
}

// ---- commands ---------------------------------------------------------------------
SeqAutomationResult PreviewImport(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string file = StringOr(args, "file", "", err);
    if (!err.empty()) return BadArgs(err);
    XsqImportSource src;
    if (auto r = LoadSource(host, file, src)) return *r;

    nlohmann::json body = nlohmann::json::object();
    body["file"] = file;
    nlohmann::json rows = nlohmann::json::array();
    for (const auto& a : src.available) {
        rows.push_back({ { "name", a.displayName }, { "type", a.modelType }, { "effects", a.effectCount }, { "durationMS", a.durationMs } });
    }
    body["rows"] = rows;
    nlohmann::json timing = nlohmann::json::array();
    for (const auto& t : src.timing) {
        timing.push_back({ { "name", t.name }, { "effects", t.effects }, { "alreadyExists", t.alreadyExists } });
    }
    body["timingTracks"] = timing;

    auto targets = BuildXsqImportTargets(host.Show());
    nlohmann::json tj = nlohmann::json::array();
    for (auto& r : targets) {
        Visit(r.get(), [&](Node* n) {
            if (!n->_node.empty()) return; // node rows are too numerous to list
            tj.push_back({ { "name", n->GetModelName() }, { "type", TypeOf(n) }, { "effects", n->_effectCount } });
        });
    }
    body["targets"] = tj;
    RunXsqImportAutoMap(targets, src.available, host.Show());
    nlohmann::json sug = nlohmann::json::object();
    for (auto& r : targets) {
        Visit(r.get(), [&](Node* n) {
            if (!n->_mapping.empty()) sug[n->GetModelName()] = n->_mapping;
        });
    }
    body["suggestions"] = sug;
    return Ok(body);
}

SeqAutomationResult ImportSequence(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string file = StringOr(args, "file", "", err);
    XsqImportOptions opt;
    opt.eraseExisting = BoolOr(args, "eraseExisting", false, err);
    opt.lock = BoolOr(args, "lock", false, err);
    opt.convertRender = BoolOr(args, "convertRender", false, err);
    opt.importFaces = BoolOr(args, "importFaces", false, err);
    opt.allowLayoutChanges = false; // keep every change inside this command's undo step
    const bool autoMap = BoolOr(args, "auto", false, err);
    if (!err.empty()) return BadArgs(err);
    auto timingArg = GetStringList(args, "timingTracks", err);
    if (!err.empty()) return BadArgs(err);
    if (args.contains("mapping") && !args["mapping"].is_object()) {
        return BadArgs("'mapping' must be an object of target row name to source row name.");
    }
    XsqImportSource src;
    if (auto r = LoadSource(host, file, src)) return *r;

    auto targets = BuildXsqImportTargets(host.Show());
    std::vector<std::pair<std::string, std::string>> pairs; // for the reply
    if (args.contains("mapping")) {
        for (const auto& [target, value] : args["mapping"].items()) {
            std::vector<std::string> sources;
            if (value.is_string()) {
                sources.push_back(value.get<std::string>());
            } else if (value.is_array()) {
                for (const auto& v : value) {
                    if (!v.is_string()) return BadArgs("The sources for '" + target + "' must be strings.");
                    sources.push_back(v.get<std::string>());
                }
            } else {
                return BadArgs("The source for '" + target + "' must be a row name or a list of row names.");
            }
            if (sources.empty()) continue;
            Node* node = FindTarget(targets, target);
            if (node == nullptr) return NotFound("This sequence has no row '" + target + "' to import onto.");
            for (size_t i = 0; i < sources.size(); ++i) {
                const AvailableSource* a = src.Find(sources[i]);
                if (a == nullptr) return NotFound("'" + file + "' has no row '" + sources[i] + "' with effects.");
                if (i == 0) {
                    node->Map(a->displayName, a->modelType);
                } else {
                    node->AddStackedMapping(a->displayName, a->modelType);
                }
            }
        }
    }
    if (autoMap) RunXsqImportAutoMap(targets, src.available, host.Show());

    std::vector<std::string> timingNames;
    if (timingArg) {
        for (const auto& name : *timingArg) {
            auto it = std::find_if(src.timing.begin(), src.timing.end(), [&](const auto& t) { return t.name == name; });
            if (it == src.timing.end()) return NotFound("'" + file + "' has no timing track '" + name + "' with marks.");
            opt.timingTracks.push_back(it->element);
            timingNames.push_back(it->name);
        }
    }
    int mappedRows = 0;
    nlohmann::json mappingOut = nlohmann::json::object();
    for (auto& r : targets) {
        Visit(r.get(), [&](Node* n) {
            if (n->_mapping.empty()) return;
            ++mappedRows;
            mappingOut[n->GetModelName()] = n->_mapping;
        });
    }
    if (mappedRows == 0 && opt.timingTracks.empty()) {
        return BadArgs("Nothing to import: give a 'mapping', or set 'auto' to map rows by name, or list 'timingTracks'.");
    }

    if (opt.eraseExisting) {
        // Erasing a row takes its locked effects too, which every other
        // automation edit refuses to touch.
        SequenceElements& seq = Seq(host);
        std::string lockedRow;
        auto check = [&](EffectLayer* layer, Element* row) {
            if (layer == nullptr || !lockedRow.empty()) return;
            for (Effect* e : layer->GetAllEffects()) {
                if (e->IsLocked()) {
                    lockedRow = row->GetFullName();
                    return;
                }
            }
        };
        auto checkRow = [&](Element* row) {
            if (row == nullptr) return;
            for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) check(row->GetEffectLayer((int)l), row);
        };
        for (auto& root : targets) {
            if (!root->HasMapping()) continue;
            Element* el = seq.GetElement(root->_model);
            if (el == nullptr) continue;
            if (!root->_mapping.empty()) checkRow(el);
            auto* me = dynamic_cast<ModelElement*>(el);
            if (me == nullptr) continue;
            for (unsigned int j = 0; j < root->GetChildCount(); ++j) {
                Node* child = root->GetNthChild(j);
                SubModelElement* sub = child != nullptr ? me->GetSubModel((int)j) : nullptr;
                if (sub == nullptr) continue;
                if (!child->_mapping.empty()) checkRow(sub);
                if (auto* st = dynamic_cast<StrandElement*>(sub)) {
                    for (unsigned int n = 0; n < child->GetChildCount() && (int)n < st->GetNodeLayerCount(); ++n) {
                        Node* node = child->GetNthChild(n);
                        if (node != nullptr && !node->_mapping.empty()) check(st->GetNodeLayer((int)n), st);
                    }
                }
            }
        }
        for (TimingElement* tel : opt.timingTracks) {
            checkRow(seq.GetElement(tel->GetName()));
        }
        if (!lockedRow.empty()) {
            return Refused("'" + lockedRow + "' has locked effects, and eraseExisting would delete them. Unlock them, or import without "
                           "eraseExisting. Nothing was changed.");
        }
    }

    ISeqAutomationHost& h = host;
    return RunEdit(host, LabelOr(args, "Import Sequence"), true, [&]() -> SeqAutomationResult {
        // The importer edits the sequence directly; the capture records the result as commands
        // in this undo step, so undo, collaboration and the row watchers see an ordinary edit.
        SequenceEditCapture capture(Seq(h), "Import Sequence");
        ApplyXsqImport(src, targets, opt, h.Show());
        // Imported effects never registered their media; a sequence open does it, so do it now.
        SequenceFile::LoadEffectFiles(Seq(h), &h.Show());
        if (src.pkg) {
            // Whatever the host does to freshly imported videos (the iPad turns GIF videos into Pictures effects).
            h.ImportedVideos(std::vector<std::string>(src.pkg->GetImportedVideos().begin(), src.pkg->GetImportedVideos().end()));
        }
        capture.Commit();
        nlohmann::json body = nlohmann::json::object();
        body["mappedRows"] = mappedRows;
        body["mapping"] = mappingOut;
        body["timingTracks"] = timingNames;
        return Ok(body);
    });
}

} // namespace

void RegisterImportCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "previewImport",
                    "Looks inside another xLights sequence (.xsq, or a packaged .xsqz / .zip) without changing anything: its rows "
                    "that have effects (models, submodels, strands, nodes: name, type, effect count, duration), its timing tracks, "
                    "this sequence's rows an import could fill (targets), and the name matches xLights' Auto Map would make "
                    "(suggestions: target row -> source row). Use it to build the mapping for importSequence. The file must be on "
                    "this computer, so only programs running here may use it.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "file":{"type":"string","description":"Path of the .xsq / .xsqz / .zip on this computer."}},
                        "required":["file"]})"),
                    &PreviewImport, false, false, true });
    out.push_back({ "importSequence",
                    "Copies effects from another xLights sequence (.xsq, or a packaged .xsqz / .zip) onto this sequence's rows, as "
                    "one undo step. mapping says which source row feeds each target row: {\"Target model\": \"Source model\", "
                    "\"Target model/Submodel\": \"Source model/Submodel\", ...} (strands are \"Model/Strand 1\"; a list of source "
                    "names stacks them on new layers). Names come from previewImport. auto fills the targets you left out by name, "
                    "like Auto Map. Effects keep their times; media in a package is brought into the show. The file must be on "
                    "this computer, so only programs running here may use it.",
                    nlohmann::json::parse(R"({"type":"object","properties":{
                        "file":{"type":"string","description":"Path of the .xsq / .xsqz / .zip on this computer."},
                        "mapping":{"type":"object","description":"Target row full name -> source row full name (or a list of them).",
                                   "additionalProperties":{"oneOf":[{"type":"string"},{"type":"array","items":{"type":"string"}}]}},
                        "auto":{"type":"boolean","description":"Also map targets not in mapping by name (Auto Map)."},
                        "eraseExisting":{"type":"boolean","description":"Clear each mapped target row first (default: add to it)."},
                        "lock":{"type":"boolean","description":"Lock the imported effects."},
                        "convertRender":{"type":"boolean","description":"Convert each effect's render style to suit the target model."},
                        "importFaces":{"type":"boolean","description":"Keep a source model's face definitions in this sequence. The layout is never changed, so faces a package brings always go to the sequence's own faces; a model that has only node faces keeps its own and gets none; media files a package brings are copied into the show and stay after undo."},
                        "timingTracks":{"type":"array","items":{"type":"string"},"description":"Timing tracks of the source to copy too."},
                        "label":{"type":"string","description":"Undo step name."}},
                        "required":["file"]})"),
                    &ImportSequence, true, true, true });
}

} // namespace SeqAuto
