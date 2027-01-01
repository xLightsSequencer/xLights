/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "XsqImport.h"

#include "EffectMapper.h"
#include "MapHintsIO.h"
#include "../models/Model.h"
#include "../render/Effect.h"
#include "../render/EffectLayer.h"
#include "../render/Element.h"
#include "../render/SequenceElements.h"
#include "../render/SequenceFile.h"
#include "../render/SequencePackage.h"
#include "../render/xLightsShowContext.h"
#include "../utils/string_utils.h"

#include <algorithm>
#include <filesystem>
#include <list>
#include <set>
#include <unordered_set>

#include <spdlog/spdlog.h>

namespace {

void Summarize(EffectLayer* layer, int& count, int& durationMS) {
    if (layer == nullptr) {
        return;
    }
    const int n = layer->GetEffectCount();
    count += n;
    if (n > 0) {
        if (Effect* last = layer->GetEffect(n - 1)) {
            durationMS = std::max(durationMS, last->GetEndTimeMS());
        }
    }
}

// The flat source list (same shape as the desktop dialog's): AutoMapper
// splits names on '/' to descend into the target tree.
void CollectSources(XsqImportSource& src, SequenceElements& target) {
    src.available.clear();
    src.elementMap.clear();
    src.layerMap.clear();
    src.timing.clear();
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
        if (el == nullptr) {
            continue;
        }
        if (el->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            auto* tel = dynamic_cast<TimingElement*>(el);
            if (tel == nullptr) {
                continue;
            }
            XsqImportTimingTrack t;
            t.name = tel->GetName();
            t.element = tel;
            for (size_t l = 0; l < tel->GetEffectLayerCount(); ++l) {
                if (EffectLayer* layer = tel->GetEffectLayer(l)) {
                    t.effects += layer->GetEffectCount();
                }
            }
            if (t.effects == 0) {
                continue;
            }
            TimingElement* existing = target.GetTimingElement(t.name);
            t.alreadyExists = existing != nullptr && existing->HasEffects();
            src.timing.push_back(t);
            continue;
        }
        if (el->GetType() != ElementType::ELEMENT_TYPE_MODEL) {
            continue;
        }
        auto* modelEl = dynamic_cast<ModelElement*>(el);
        int count = 0;
        int dur = 0;
        for (size_t l = 0; l < el->GetEffectLayerCount(); ++l) {
            Summarize(el->GetEffectLayer(l), count, dur);
        }
        if (count > 0) {
            add(el->GetName(), "Model", count, dur);
            src.elementMap[el->GetName()] = el;
        }
        if (modelEl == nullptr) {
            continue;
        }
        int strandCounter = 0;
        for (int sm = 0; sm < modelEl->GetSubModelAndStrandCount(); ++sm) {
            SubModelElement* sme = modelEl->GetSubModel(sm);
            if (sme == nullptr) {
                continue;
            }
            auto* ste = dynamic_cast<StrandElement*>(sme);
            std::string smName = sme->GetName();
            if (ste != nullptr) {
                ++strandCounter;
                if (smName.empty()) {
                    smName = "Strand " + std::to_string(strandCounter);
                }
            }
            const std::string flat = el->GetName() + "/" + smName;
            if (sme->HasEffects()) {
                int c = 0;
                int d = 0;
                for (int l = 0; l < sme->GetEffectLayerCount(); ++l) {
                    Summarize(sme->GetEffectLayer(l), c, d);
                }
                add(flat, ste != nullptr ? "Strand" : "SubModel", c, d);
                src.elementMap[flat] = sme;
            }
            if (ste == nullptr) {
                continue;
            }
            for (int n = 0; n < ste->GetNodeLayerCount(); ++n) {
                NodeLayer* nl = ste->GetNodeLayer(n, true);
                if (nl == nullptr || nl->GetEffectCount() == 0) {
                    continue;
                }
                std::string nodeName = nl->GetNodeName();
                if (nodeName.empty()) {
                    nodeName = "Node " + std::to_string(n + 1);
                }
                int c = 0;
                int d = 0;
                Summarize(nl, c, d);
                add(flat + "/" + nodeName, "Node", c, d);
                src.layerMap[flat + "/" + nodeName] = nl;
            }
        }
    }
}

} // namespace

XsqImportSource::XsqImportSource() = default;
XsqImportSource::~XsqImportSource() = default;
XsqImportSource::XsqImportSource(XsqImportSource&&) noexcept = default;
XsqImportSource& XsqImportSource::operator=(XsqImportSource&&) noexcept = default;

std::string XsqImportSource::Load(const std::string& path, xLightsShowContext& rc) {
    const std::string showDir = rc.GetShowDirectory();
    // Both a loose .xsq and a package (.xsqz / .zip / .piz): Extract()
    // unpacks to a temp dir and GetXsqFile() is the inner .xsq.
    auto p = std::make_unique<SequencePackage>(std::filesystem::path(path), showDir, path, &rc.AllModels);
    if (p->IsPkg()) {
        p->Extract();
        if (!p->IsValid()) {
            return "The package could not be extracted; it may be corrupt or not an xLights sequence package.";
        }
    } else {
        p->FindRGBEffectsFile();
    }
    const std::string xsq = p->GetXsqFile().string();
    auto f = std::make_unique<SequenceFile>(xsq);
    auto doc = f->Open(showDir, /*ignore_audio*/ true, xsq);
    if (!doc.has_value()) {
        return "Could not read the source sequence.";
    }
    auto els = std::make_unique<SequenceElements>(&rc);
    els->SetFrequency(rc.GetSequenceElements().GetFrequency());
    els->LoadSequencerFile(*f, *doc, showDir, /*importMode*/ true);
    f->AdjustEffectSettingsForVersion(*els, &rc);
    p->SetSequenceElements(els.get());
    pkg = std::move(p);
    file = std::move(f);
    elements = std::move(els);
    CollectSources(*this, rc.GetSequenceElements());
    return {};
}

const AvailableSource* XsqImportSource::Find(const std::string& name) const {
    for (const auto& a : available) {
        if (a.displayName == name) {
            return &a;
        }
    }
    const std::string canon = Lower(Trim(name));
    for (const auto& a : available) {
        if (a.canonicalName == canon) {
            return &a;
        }
    }
    return nullptr;
}

std::vector<std::unique_ptr<BasicImportMappingNode>> BuildXsqImportTargets(xLightsShowContext& rc) {
    using Node = BasicImportMappingNode;
    std::vector<std::unique_ptr<Node>> roots;
    SequenceElements& se = rc.GetSequenceElements();
    for (size_t i = 0; i < se.GetElementCount(); ++i) {
        Element* el = se.GetElement(i);
        if (el == nullptr || el->GetType() != ElementType::ELEMENT_TYPE_MODEL) {
            continue;
        }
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
            if (EffectLayer* layer = el->GetEffectLayer(l)) {
                total += layer->GetEffectCount();
            }
        }
        node->_effectCount = total;
        if (m != nullptr) {
            node->_strandCount = m->GetNumStrands();
            auto* modelEl = dynamic_cast<ModelElement*>(el);
            // Submodels carry their own aliases, so a vendor submodel name can
            // match the user's submodel alias.
            for (int s = 0; s < m->GetNumSubModels(); ++s) {
                Model* sm = m->GetSubModel(s);
                if (sm == nullptr) {
                    continue;
                }
                std::list<std::string> smAliases;
                const auto& sa = sm->GetAliases();
                smAliases.assign(sa.begin(), sa.end());
                int smEffects = 0;
                if (modelEl != nullptr) {
                    if (SubModelElement* sme = modelEl->GetSubModel(s)) {
                        for (auto* layer : sme->GetEffectLayers()) {
                            if (layer != nullptr) {
                                smEffects += layer->GetEffectCount();
                            }
                        }
                    }
                }
                auto child = std::make_unique<Node>(el->GetName(), sm->GetName(), "", false, std::move(smAliases), sm->GetDisplayAsString(), true);
                child->_effectCount = smEffects;
                node->AddChild(std::move(child));
            }
            // Strands take the model's aliases (the desktop convention).
            for (int s = 0; s < m->GetNumStrands(); ++s) {
                const std::string strandName = m->GetStrandName(s, true);
                auto strand = std::make_unique<Node>(el->GetName(), strandName, "", false, aliases, modelType, false);
                strand->_strandCount = 0;
                const int len = m->GetStrandLength(s);
                for (int n = 0; n < len; ++n) {
                    strand->AddChild(std::make_unique<Node>(el->GetName(), strandName, m->GetStrandNodeName(s, n, true), false, aliases, modelType, false));
                }
                node->AddChild(std::move(strand));
            }
        }
        roots.push_back(std::move(node));
    }
    return roots;
}

void RunXsqImportAutoMap(std::vector<std::unique_ptr<BasicImportMappingNode>>& targets, const std::vector<AvailableSource>& available,
                         xLightsShowContext& rc, const MovingHeadImport::Conversion* movingHeads) {
    AutoMapper::AllowFn allow;
    if (movingHeads != nullptr) {
        allow = [&](const std::string& model, const std::string& source, bool wholeRow) { return MovingHeadImport::CanAutoMap(*movingHeads, source, model, wholeRow, rc); };
    }
    std::vector<ImportMappingNode*> roots;
    roots.reserve(targets.size());
    for (const auto& r : targets) {
        roots.push_back(r.get());
    }
    std::unordered_set<const ImportMappingNode*> noSelection;
    AutoMapper::Run(roots, available, rc, AutoMapper::MatchNorm, AutoMapper::MatchNorm, AutoMapper::MatchNorm, "", "", "B", false, noSelection, allow);
    AutoMapper::Run(roots, available, rc, AutoMapper::MatchAggressive, AutoMapper::MatchAggressive, AutoMapper::MatchAggressive, "", "", "B",
                    false, noSelection, allow);
    AutoMapper::RunSubModelFallback(roots, available, rc, false, noSelection, allow);
    for (const auto& h : LoadMapHintsFromShowDir(rc.GetShowDirectory())) {
        AutoMapper::Run(roots, available, rc, AutoMapper::MatchRegex, AutoMapper::MatchRegex, AutoMapper::MatchNorm, h.toRegex, h.fromModel,
                        h.applyTo, false, noSelection, allow);
    }
}

MovingHeadImport::Applied ApplyXsqImport(XsqImportSource& source, const std::vector<std::unique_ptr<BasicImportMappingNode>>& targets,
                                         const XsqImportOptions& opt, xLightsShowContext& rc) {
    return ApplyXsqImport(*source.pkg, *source.elements, source.elementMap, source.layerMap, targets, opt, rc);
}

MovingHeadImport::Applied ApplyXsqImport(SequencePackage& pkg, SequenceElements& sourceElements, const std::map<std::string, Element*>& sourceElementMap,
                                         const std::map<std::string, EffectLayer*>& sourceLayerMap, const std::vector<std::unique_ptr<BasicImportMappingNode>>& targets,
                                         const XsqImportOptions& opt, xLightsShowContext& rc) {
    SequenceElements& targetSE = rc.GetSequenceElements();
    // Without layout changes a face has nowhere else to go but the sequence's own faces.
    pkg.SetImportFacesToSequence(opt.importFaces || !opt.allowLayoutChanges);
    pkg.SetImportFacesToLayout(opt.allowLayoutChanges);

    std::map<std::string, std::string> mapping;
    std::map<std::string, std::string> mappingModelType;
    for (const auto& root : targets) {
        if (root->_mapping.empty()) {
            continue;
        }
        mapping[root->_mapping] = root->_model;
        mappingModelType[root->_mapping] = root->_mappingModelType;
    }
    std::map<std::string, Element*> elementMap = sourceElementMap;
    std::map<std::string, EffectLayer*> layerMap = sourceLayerMap;
    std::vector<EffectLayer*> mapped;

    // A timing track goes into an empty one of the same name, else a new one
    // (suffixed -1, -2... on a name clash), as on the desktop.
    for (TimingElement* tel : opt.timingTracks) {
        if (tel == nullptr) {
            continue;
        }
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
        if (target == nullptr) {
            spdlog::warn("XsqImport: could not add timing track '{}'", tel->GetName());
            continue;
        }
        for (int l = 0; l < (int)tel->GetEffectLayerCount(); ++l) {
            while (l >= (int)target->GetEffectLayerCount()) {
                target->AddEffectLayer();
            }
            std::vector<EffectLayer*> m2;
            MapXLightsEffects(target->GetEffectLayer(l), tel->GetEffectLayer(l), m2, opt.eraseExisting, pkg, opt.lock, mapping, opt.convertRender,
                              mappingModelType);
        }
    }

    // A stacked source goes on new layers below an empty separator (the
    // desktop's stack-duplicate); it never erases.
    auto appendStacked = [&](Element* target, const std::string& srcName) {
        EffectLayer* single = layerMap.count(srcName) ? layerMap[srcName] : nullptr;
        Element* srcEl = elementMap.count(srcName) ? elementMap[srcName] : nullptr;
        if (srcEl == nullptr) {
            srcEl = sourceElements.GetElement(srcName);
        }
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

    // The mapped effects leave what is already there alone, so the converted
    // moves go first and keep their rows.
    MovingHeadImport::Applied converted;
    std::set<std::string> convertedRows;
    if (opt.movingHeads != nullptr) {
        converted = MovingHeadImport::Apply(*opt.movingHeads, rc, opt.eraseExisting, opt.lock);
        for (const auto& row : opt.movingHeads->rows) {
            convertedRows.insert(row.model);
        }
    }
    auto covered = [&](const std::string& source, const std::string& target, bool wholeRow = false) {
        return opt.movingHeads != nullptr && !MovingHeadImport::CanMap(*opt.movingHeads, source, target, wholeRow, rc);
    };

    for (const auto& root : targets) {
        if (!root->HasMapping()) {
            continue;
        }
        const bool erase = opt.eraseExisting && convertedRows.count(root->_model) == 0;
        Element* targetEl = targetSE.GetElement(root->_model);
        if (targetEl == nullptr) {
            spdlog::warn("XsqImport: target row '{}' is not in the sequence", root->_model);
            continue;
        }
        auto* targetModel = dynamic_cast<ModelElement*>(targetEl);
        if (!root->_mapping.empty()) {
            if (!covered(root->_mapping, root->_model, true)) {
                MapXLightsEffects(targetEl, root->_mapping, sourceElements, elementMap, layerMap, mapped, erase, pkg, opt.lock, mapping,
                                  opt.convertRender, mappingModelType);
            }
            for (const auto& s : root->_stackedMappings) {
                if (!covered(s, root->_model, true)) {
                    appendStacked(targetEl, s);
                }
            }
        }
        if (targetModel == nullptr) {
            continue;
        }
        // Children are [submodels..., strands...], the order
        // ModelElement::GetSubModel(int) uses.
        for (unsigned int j = 0; j < root->GetChildCount(); ++j) {
            BasicImportMappingNode* child = root->GetNthChild(j);
            if (child == nullptr) {
                continue;
            }
            SubModelElement* ste = targetModel->GetSubModel((int)j);
            if (!child->_mapping.empty() && ste != nullptr) {
                if (!covered(child->_mapping, root->_model)) {
                    MapXLightsEffects(ste, child->_mapping, sourceElements, elementMap, layerMap, mapped, erase, pkg, opt.lock, mapping,
                                      opt.convertRender, mappingModelType);
                }
                for (const auto& s : child->_stackedMappings) {
                    if (!covered(s, root->_model)) {
                        appendStacked(ste, s);
                    }
                }
            }
            auto* stre = dynamic_cast<StrandElement*>(ste);
            if (stre == nullptr) {
                continue;
            }
            for (unsigned int n = 0; n < child->GetChildCount(); ++n) {
                BasicImportMappingNode* nodeNode = child->GetNthChild(n);
                if (nodeNode == nullptr || nodeNode->_mapping.empty() || covered(nodeNode->_mapping, root->_model)) {
                    continue;
                }
                NodeLayer* nl = stre->GetNodeLayer((int)n, true);
                if (nl == nullptr) {
                    continue;
                }
                MapXLightsStrandEffects(nl, nodeNode->_mapping, layerMap, sourceElements, mapped, erase, pkg, opt.lock, mapping,
                                        mappingModelType);
            }
        }
    }
    if (opt.allowLayoutChanges) {
        rc.MarkRgbEffectsChanged();
    }
    return converted;
}
