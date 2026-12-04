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

#include "../import_export/AutoMapper.h"
#include "../import_export/BasicImportMappingNode.h"
#include "../import_export/EffectMapper.h"
#include "../import_export/MapHintsIO.h"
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

struct ImportSource {
    std::unique_ptr<SequencePackage> pkg;
    std::unique_ptr<SequenceFile> file;
    std::unique_ptr<SequenceElements> elements;
    std::vector<AvailableSource> available;
    std::map<std::string, Element*> elementMap;
    std::map<std::string, EffectLayer*> layerMap;
    struct Timing {
        std::string name;
        TimingElement* element = nullptr;
        int effects = 0;
    };
    std::vector<Timing> timing;

    const AvailableSource* Find(const std::string& name) const {
        const std::string canon = Lower(Trim(name));
        for (const auto& a : available) {
            if (a.displayName == name) return &a;
        }
        for (const auto& a : available) {
            if (a.canonicalName == canon) return &a;
        }
        return nullptr;
    }
};

void Summarize(EffectLayer* layer, int& count, int& durationMS) {
    if (layer == nullptr) return;
    const int n = layer->GetEffectCount();
    count += n;
    if (n > 0) {
        if (Effect* last = layer->GetEffect(n - 1)) durationMS = std::max(durationMS, last->GetEndTimeMS());
    }
}

void BuildAvailable(ImportSource& src) {
    auto add = [&](const std::string& name, const std::string& type, int count, int durationMS) {
        AvailableSource a;
        a.displayName = name;
        a.canonicalName = Lower(Trim(name));
        a.modelType = type;
        a.effectCount = count;
        a.durationMs = durationMS;
        src.available.push_back(a);
    };
    SequenceElements& se = *src.elements;
    for (size_t e = 0; e < se.GetElementCount(); ++e) {
        Element* el = se.GetElement(e);
        if (el == nullptr) continue;
        if (el->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            if (auto* tel = dynamic_cast<TimingElement*>(el)) {
                ImportSource::Timing t;
                t.name = tel->GetName();
                t.element = tel;
                for (size_t l = 0; l < tel->GetEffectLayerCount(); ++l) {
                    if (EffectLayer* layer = tel->GetEffectLayer(l)) t.effects += layer->GetEffectCount();
                }
                if (t.effects > 0) src.timing.push_back(t);
            }
            continue;
        }
        if (el->GetType() != ElementType::ELEMENT_TYPE_MODEL) continue;
        auto* modelEl = dynamic_cast<ModelElement*>(el);
        int count = 0, dur = 0;
        for (size_t l = 0; l < el->GetEffectLayerCount(); ++l) Summarize(el->GetEffectLayer(l), count, dur);
        if (count > 0) {
            add(el->GetName(), "Model", count, dur);
            src.elementMap[el->GetName()] = el;
        }
        if (modelEl == nullptr) continue;
        int strandCounter = 0;
        for (int sm = 0; sm < modelEl->GetSubModelAndStrandCount(); ++sm) {
            SubModelElement* sme = modelEl->GetSubModel(sm);
            if (sme == nullptr) continue;
            StrandElement* ste = dynamic_cast<StrandElement*>(sme);
            std::string smName = sme->GetName();
            if (ste != nullptr) {
                ++strandCounter;
                if (smName.empty()) smName = "Strand " + std::to_string(strandCounter);
            }
            const std::string flat = el->GetName() + "/" + smName;
            if (sme->HasEffects()) {
                int c = 0, d = 0;
                for (int l = 0; l < sme->GetEffectLayerCount(); ++l) Summarize(sme->GetEffectLayer(l), c, d);
                add(flat, ste != nullptr ? "Strand" : "SubModel", c, d);
                src.elementMap[flat] = sme;
            }
            if (ste == nullptr) continue;
            for (int n = 0; n < ste->GetNodeLayerCount(); ++n) {
                NodeLayer* nl = ste->GetNodeLayer(n, true);
                if (nl == nullptr || nl->GetEffectCount() == 0) continue;
                std::string nodeName = nl->GetNodeName();
                if (nodeName.empty()) nodeName = "Node " + std::to_string(n + 1);
                int c = 0, d = 0;
                Summarize(nl, c, d);
                add(flat + "/" + nodeName, "Node", c, d);
                src.layerMap[flat + "/" + nodeName] = nl;
            }
        }
    }
}

// Opens a .xsq, or a packaged sequence (.xsqz / .zip), the way the iPad import does.
std::optional<SeqAutomationResult> LoadSource(ISeqAutomationHost& host, const std::string& path, ImportSource& out) {
    if (path.empty()) return BadArgs("'file' is required: the path of a .xsq or .xsqz sequence on this computer.");
    if (!CallerMayUseFiles(host)) {
        return Error(403, "Only programs on this computer may import from a file path.");
    }
    ObtainAccessToURL(path, false);
    if (!FileExists(path)) return NotFound("No file '" + path + "'.");
    xLightsShowContext& rc = host.Show();
    const std::string showDir = rc.GetShowDirectory();
    auto pkg = std::make_unique<SequencePackage>(std::filesystem::path(path), showDir, path, &rc.AllModels);
    if (pkg->IsPkg()) {
        pkg->Extract();
        if (!pkg->IsValid()) return BadArgs("'" + path + "' could not be extracted; it is not an xLights sequence package.");
    } else {
        pkg->FindRGBEffectsFile();
    }
    const std::string xsq = pkg->GetXsqFile().string();
    auto file = std::make_unique<SequenceFile>(xsq);
    auto doc = file->Open(showDir, /*ignore_audio*/ true, xsq);
    if (!doc.has_value()) return BadArgs("'" + path + "' is not a readable xLights sequence.");
    auto elements = std::make_unique<SequenceElements>(&rc);
    elements->SetFrequency(rc.GetSequenceElements().GetFrequency());
    elements->LoadSequencerFile(*file, *doc, showDir, /*importMode*/ true);
    file->AdjustEffectSettingsForVersion(*elements, &rc);
    pkg->SetSequenceElements(elements.get());
    out.pkg = std::move(pkg);
    out.file = std::move(file);
    out.elements = std::move(elements);
    BuildAvailable(out);
    return std::nullopt;
}

using Node = BasicImportMappingNode;

// The target tree: every model row, its submodels, strands and their nodes.
std::vector<std::unique_ptr<Node>> BuildTargets(ISeqAutomationHost& host) {
    std::vector<std::unique_ptr<Node>> roots;
    xLightsShowContext& rc = host.Show();
    SequenceElements& se = Seq(host);
    for (size_t i = 0; i < se.GetElementCount(); ++i) {
        Element* el = se.GetElement(i);
        if (el == nullptr || el->GetType() != ElementType::ELEMENT_TYPE_MODEL) continue;
        Model* m = rc.GetModel(el->GetName());
        std::list<std::string> aliases;
        std::string modelType;
        bool isGroup = false;
        if (m != nullptr) {
            const auto& a = m->GetAliases();
            aliases.assign(a.begin(), a.end());
            modelType = m->GetDisplayAsString();
            isGroup = (modelType == "ModelGroup");
        }
        auto node = std::make_unique<Node>(el->GetName(), "", "", isGroup, aliases, modelType, false);
        int total = 0;
        for (size_t l = 0; l < el->GetEffectLayerCount(); ++l) {
            if (EffectLayer* layer = el->GetEffectLayer(l)) total += layer->GetEffectCount();
        }
        node->_effectCount = total;
        if (m != nullptr) {
            node->_strandCount = m->GetNumStrands();
            auto* modelEl = dynamic_cast<ModelElement*>(el);
            for (int s = 0; s < m->GetNumSubModels(); ++s) {
                Model* sm = m->GetSubModel(s);
                if (sm == nullptr) continue;
                std::list<std::string> smAliases;
                const auto& sa = sm->GetAliases();
                smAliases.assign(sa.begin(), sa.end());
                int smEffects = 0;
                if (modelEl != nullptr) {
                    if (SubModelElement* sme = modelEl->GetSubModel(s)) {
                        for (auto* layer : sme->GetEffectLayers()) {
                            if (layer) smEffects += layer->GetEffectCount();
                        }
                    }
                }
                auto child = std::make_unique<Node>(el->GetName(), sm->GetName(), "", false, std::move(smAliases), sm->GetDisplayAsString(), true);
                child->_effectCount = smEffects;
                node->AddChild(std::move(child));
            }
            for (int s = 0; s < m->GetNumStrands(); ++s) {
                const std::string strandName = m->GetStrandName(s, true);
                auto strand = std::make_unique<Node>(el->GetName(), strandName, "", false, aliases, modelType, false);
                const int len = m->GetStrandLength(s);
                for (int n = 0; n < len; ++n) {
                    strand->AddChild(std::make_unique<Node>(el->GetName(), strandName, m->GetNodeName(n, true), false, aliases, modelType, false));
                }
                node->AddChild(std::move(strand));
            }
        }
        roots.push_back(std::move(node));
    }
    return roots;
}

void Visit(Node* n, const std::function<void(Node*)>& f) {
    f(n);
    for (unsigned int i = 0; i < n->GetChildCount(); ++i) {
        if (Node* c = n->GetNthChild(i)) Visit(c, f);
    }
}

// The dialog's Auto Map button: exact pass, loose pass, submodel fallback, then the show's map hints.
void AutoMap(ISeqAutomationHost& host, std::vector<std::unique_ptr<Node>>& targets, const std::vector<AvailableSource>& available) {
    xLightsShowContext& rc = host.Show();
    std::vector<ImportMappingNode*> roots;
    for (const auto& r : targets) roots.push_back(r.get());
    std::unordered_set<const ImportMappingNode*> none;
    AutoMapper::Run(roots, available, rc, AutoMapper::MatchNorm, AutoMapper::MatchNorm, AutoMapper::MatchNorm, "", "", "B", false, none);
    AutoMapper::Run(roots, available, rc, AutoMapper::MatchAggressive, AutoMapper::MatchAggressive, AutoMapper::MatchAggressive, "", "", "B", false, none);
    AutoMapper::RunSubModelFallback(roots, available, rc, false, none);
    for (const auto& h : LoadMapHintsFromShowDir(rc.GetShowDirectory())) {
        AutoMapper::Run(roots, available, rc, AutoMapper::MatchRegex, AutoMapper::MatchRegex, AutoMapper::MatchNorm, h.toRegex, h.fromModel,
                        h.applyTo, false, none);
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

// ---- apply (the dialog-free import flow of the iPad's XLImportSession) -------------
struct ApplyOptions {
    bool erase = false;
    bool lock = false;
    bool convertRender = false;
    bool importFaces = false;
    std::vector<std::string> timing;
};

void ApplyImport(ISeqAutomationHost& host, ImportSource& src, std::vector<std::unique_ptr<Node>>& targets, const ApplyOptions& opt) {
    xLightsShowContext& rc = host.Show();
    SequenceElements& targetSE = Seq(host);
    SequencePackage& pkg = *src.pkg;
    pkg.SetImportFacesToSequence(opt.importFaces);

    std::map<std::string, std::string> mapping;
    std::map<std::string, std::string> mappingModelType;
    for (const auto& root : targets) {
        if (root->_mapping.empty()) continue;
        mapping[root->_mapping] = root->_model;
        mappingModelType[root->_mapping] = root->_mappingModelType;
    }
    std::map<std::string, Element*> elementMap = src.elementMap;
    std::map<std::string, EffectLayer*> layerMap = src.layerMap;
    std::vector<EffectLayer*> mapped;

    for (const auto& name : opt.timing) {
        TimingElement* tel = nullptr;
        for (const auto& t : src.timing) {
            if (t.name == name) tel = t.element;
        }
        if (tel == nullptr) continue;
        TimingElement* target = nullptr;
        TimingElement* existing = targetSE.GetTimingElement(tel->GetName());
        if (existing != nullptr && existing->GetEffectLayerCount() > 0 && existing->GetEffectLayer(0)->GetEffectCount() == 0) {
            target = existing;
        }
        if (target == nullptr) {
            target = static_cast<TimingElement*>(targetSE.AddElement(tel->GetName(), "timing", true, tel->GetCollapsed(), tel->GetActive(), false, false));
            for (char cnt = '1'; target == nullptr && cnt <= '9'; ++cnt) {
                target = static_cast<TimingElement*>(
                    targetSE.AddElement(tel->GetName() + "-" + cnt, "timing", true, tel->GetCollapsed(), tel->GetActive(), false, false));
            }
        }
        if (target == nullptr) continue;
        for (int l = 0; l < (int)tel->GetEffectLayerCount(); ++l) {
            while (l >= (int)target->GetEffectLayerCount()) target->AddEffectLayer();
            std::vector<EffectLayer*> m2;
            MapXLightsEffects(target->GetEffectLayer(l), tel->GetEffectLayer(l), m2, opt.erase, pkg, opt.lock, mapping, opt.convertRender,
                              mappingModelType);
        }
    }

    // A stacked source goes on new layers below an empty separator; it never erases.
    auto appendStacked = [&](Element* target, const std::string& srcName) {
        EffectLayer* single = layerMap.count(srcName) ? layerMap[srcName] : nullptr;
        Element* srcEl = elementMap.count(srcName) ? elementMap[srcName] : nullptr;
        if (srcEl == nullptr) srcEl = src.elements->GetElement(srcName);
        if (single != nullptr) {
            target->AddEffectLayer();
            EffectLayer* layer = target->AddEffectLayer();
            std::vector<EffectLayer*> m2;
            MapXLightsEffects(layer, single, m2, false, pkg, opt.lock, mapping, opt.convertRender, mappingModelType);
        } else if (srcEl != nullptr) {
            target->AddEffectLayer();
            for (size_t x = 0; x < srcEl->GetEffectLayerCount(); ++x) {
                EffectLayer* layer = target->AddEffectLayer();
                layer->SetLayerName(srcEl->GetEffectLayer(x)->GetLayerName());
                std::vector<EffectLayer*> m2;
                MapXLightsEffects(layer, srcEl->GetEffectLayer(x), m2, false, pkg, opt.lock, mapping, opt.convertRender, mappingModelType);
            }
        }
    };

    for (const auto& root : targets) {
        if (!root->HasMapping()) continue;
        Element* targetEl = targetSE.GetElement(root->_model);
        if (targetEl == nullptr) continue;
        auto* targetModel = dynamic_cast<ModelElement*>(targetEl);
        if (!root->_mapping.empty()) {
            MapXLightsEffects(targetEl, root->_mapping, *src.elements, elementMap, layerMap, mapped, opt.erase, pkg, opt.lock, mapping,
                              opt.convertRender, mappingModelType);
            for (const auto& s : root->_stackedMappings) appendStacked(targetEl, s);
        }
        if (targetModel == nullptr) continue;
        for (unsigned int j = 0; j < root->GetChildCount(); ++j) {
            Node* child = root->GetNthChild(j);
            if (child == nullptr) continue;
            SubModelElement* ste = targetModel->GetSubModel((int)j);
            if (!child->_mapping.empty() && ste != nullptr) {
                MapXLightsEffects(ste, child->_mapping, *src.elements, elementMap, layerMap, mapped, opt.erase, pkg, opt.lock, mapping,
                                  opt.convertRender, mappingModelType);
                for (const auto& s : child->_stackedMappings) appendStacked(ste, s);
            }
            StrandElement* stre = dynamic_cast<StrandElement*>(ste);
            if (stre == nullptr) continue;
            for (unsigned int n = 0; n < child->GetChildCount(); ++n) {
                Node* nodeNode = child->GetNthChild(n);
                if (nodeNode == nullptr || nodeNode->_mapping.empty()) continue;
                NodeLayer* nl = stre->GetNodeLayer((int)n, true);
                if (nl == nullptr) continue;
                MapXLightsStrandEffects(nl, nodeNode->_mapping, layerMap, *src.elements, mapped, opt.erase, pkg, opt.lock, mapping,
                                        mappingModelType);
            }
        }
    }
    // Imported effects never registered their media; a sequence open does it, so do it now.
    SequenceFile::LoadEffectFiles(targetSE, &rc);
    rc.MarkRgbEffectsChanged();
}

// ---- commands ---------------------------------------------------------------------
SeqAutomationResult PreviewImport(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    const std::string file = StringOr(args, "file", "", err);
    if (!err.empty()) return BadArgs(err);
    ImportSource src;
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
        TimingElement* existing = Seq(host).GetTimingElement(t.name);
        timing.push_back({ { "name", t.name }, { "effects", t.effects }, { "alreadyExists", existing != nullptr && existing->HasEffects() } });
    }
    body["timingTracks"] = timing;

    auto targets = BuildTargets(host);
    nlohmann::json tj = nlohmann::json::array();
    for (auto& r : targets) {
        Visit(r.get(), [&](Node* n) {
            if (!n->_node.empty()) return; // node rows are too numerous to list
            tj.push_back({ { "name", n->GetModelName() }, { "type", TypeOf(n) }, { "effects", n->_effectCount } });
        });
    }
    body["targets"] = tj;
    AutoMap(host, targets, src.available);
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
    ApplyOptions opt;
    opt.erase = BoolOr(args, "eraseExisting", false, err);
    opt.lock = BoolOr(args, "lock", false, err);
    opt.convertRender = BoolOr(args, "convertRender", false, err);
    opt.importFaces = BoolOr(args, "importFaces", false, err);
    const bool autoMap = BoolOr(args, "auto", false, err);
    if (!err.empty()) return BadArgs(err);
    auto timingArg = GetStringList(args, "timingTracks", err);
    if (!err.empty()) return BadArgs(err);
    if (args.contains("mapping") && !args["mapping"].is_object()) {
        return BadArgs("'mapping' must be an object of target row name to source row name.");
    }
    ImportSource src;
    if (auto r = LoadSource(host, file, src)) return *r;

    auto targets = BuildTargets(host);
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
    if (autoMap) AutoMap(host, targets, src.available);

    if (timingArg) {
        for (const auto& name : *timingArg) {
            auto it = std::find_if(src.timing.begin(), src.timing.end(), [&](const auto& t) { return t.name == name; });
            if (it == src.timing.end()) return NotFound("'" + file + "' has no timing track '" + name + "' with marks.");
            opt.timing.push_back(it->name);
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
    if (mappedRows == 0 && opt.timing.empty()) {
        return BadArgs("Nothing to import: give a 'mapping', or set 'auto' to map rows by name, or list 'timingTracks'.");
    }

    ISeqAutomationHost& h = host;
    return RunEdit(host, LabelOr(args, "Import Sequence"), true, [&]() -> SeqAutomationResult {
        // The importer edits the sequence directly; the capture records the result as commands
        // in this undo step, so undo, collaboration and the row watchers see an ordinary edit.
        SequenceEditCapture capture(Seq(h), "Import Sequence");
        ApplyImport(h, src, targets, opt);
        capture.Commit();
        nlohmann::json body = nlohmann::json::object();
        body["mappedRows"] = mappedRows;
        body["mapping"] = mappingOut;
        body["timingTracks"] = opt.timing;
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
                        "importFaces":{"type":"boolean","description":"Keep a source model's face definitions in this sequence."},
                        "timingTracks":{"type":"array","items":{"type":"string"},"description":"Timing tracks of the source to copy too."},
                        "label":{"type":"string","description":"Undo step name."}},
                        "required":["file"]})"),
                    &ImportSequence, true, true, true });
}

} // namespace SeqAuto
