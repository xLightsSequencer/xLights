/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "EffectMapper.h"

#include "effects/BufferStyles.h"
#include "effects/EffectManager.h"
#include "effects/MovingHeadEffect.h"
#include "import_export/ImportMappingNode.h"
#include "import_export/LOREdit.h"
#include "import_export/Vixen3.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/RenderContext.h"
#include "render/SequenceElements.h"
#include "render/SequenceMedia.h"
#include "render/SequencePackage.h"
#include "utils/Base64.h"
#include "utils/string_utils.h"

#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <optional>
#include <regex>

// The render style "Convert render style" gives an effect that goes onto a group.
static std::string PerModelStyle(const std::string& style)
{
    if (style.empty()) {
        return "Per Model Default";
    }
    if (style == "Per Preview" || style == "Default" || style == "Single Line") {
        return "Per Model " + style;
    }
    return style;
}

// The props a Faces effect with this render style draws a face on, each by itself.
// Empty for a group drawn as one picture, where only picture faces show.
static std::list<Model*> PropsWithAFace(Model* model, std::string style)
{
    auto* group = dynamic_cast<ModelGroup*>(model);
    if (group == nullptr) {
        return { model };
    }
    if (style.empty() || style == "Default") {
        style = group->GetDefaultBufferStyle();
    }
    if (!StartsWith(style, "Per Model")) {
        return {};
    }
    if (EndsWith(style, "Deep")) {
        return group->GetFlatModels(false, true);
    }
    std::list<Model*> props;
    for (Model* m : group->ActiveModels()) {
        if (m != nullptr) {
            props.push_back(m);
        }
    }
    return props;
}

// A prop with faces of its own, none of them pictures (singing bulbs, node ranges),
// keeps them on import. Returns the face to use there: the one the renderer falls back
// to when the prop has no `face`, so that a picture face of that name in the sequence
// is not used instead. No value: the target can use a picture face.
static std::optional<std::string> OwnFace(Model* target, const std::string& style, const std::string& face)
{
    std::optional<std::string> own;
    if (target == nullptr) {
        return own;
    }
    for (const Model* prop : PropsWithAFace(target, style)) {
        const auto& faces = prop->GetFaceInfo();
        if (faces.empty() || std::any_of(faces.begin(), faces.end(), [](const auto& f) {
                auto type = f.second.find("Type");
                return type != f.second.end() && type->second == "Matrix";
            })) {
            return std::nullopt;
        }
        std::string name = face;
        // "Default" is the prop's first face already, "Rendered" needs no definition
        if (!face.empty() && face != "Default" && face != "Rendered" && !faces.contains(face)) {
            // the same order as FacesEffect::RenderFaces
            if (face == "Coro" && faces.contains("SingleNode")) {
                name = "SingleNode";
            } else if (face == "SingleNode" && faces.contains("Coro")) {
                name = "Coro";
            } else {
                auto first = std::find_if(faces.begin(), faces.end(), [](const auto& f) { return !f.first.empty(); });
                if (first != faces.end()) {
                    name = first->first;
                }
            }
        }
        // props of a group with different faces: each its first one
        own = (!own.has_value() || *own == name) ? name : "Default";
    }
    return own;
}

void MapXLightsEffects(EffectLayer* target, EffectLayer* src,
                       std::vector<EffectLayer*>& mapped, bool eraseExisting,
                       SequencePackage& xsqPkg, bool lock,
                       const std::map<std::string, std::string>& mapping,
                       bool convertRender,
                       const std::map<std::string, std::string>& mappingModelType)
{
    if (eraseExisting)
        target->DeleteAllEffects();

    for (int x = 0; x < src->GetEffectCount(); ++x) {
        Effect* ef = src->GetEffect(x);
        if (!target->HasEffectsInTimeRange(ef->GetStartTimeMS(), ef->GetEndTimeMS())) {
            std::string settingsStr;
            std::optional<std::string> ownFace;
            if (ef->GetEffectIndex() == EffectManager::eff_FACES) {
                RenderContext* rc = target->GetParentElement()->GetSequenceElements()->GetRenderContext();
                std::string style = ef->GetSettings().Get("B_CHOICE_BufferStyle", "");
                ownFace = OwnFace(rc != nullptr ? rc->GetModel(target->GetParentElement()->GetModelName()) : nullptr,
                                  convertRender ? PerModelStyle(style) : style,
                                  ef->GetSettings().Get("E_CHOICE_Faces_FaceDefinition", ""));
            }
            if (ownFace.has_value()) {
                // no face or image to bring in
                settingsStr = ef->GetSettingsAsString();
            } else if (xsqPkg.HasMedia() && xsqPkg.GetImportOptions()->IsImportActive()) {
                // attempt to import it and fix settings
                settingsStr = xsqPkg.FixAndImportMedia(ef, target);
            } else {
                spdlog::info("MapXLightsEffects: skipping media import for '{}' effect on '{}' (HasMedia={}, ImportActive={}).",
                             ef->GetEffectName(), target->GetParentElement()->GetFullName(), xsqPkg.HasMedia(), xsqPkg.GetImportOptions()->IsImportActive());
                settingsStr = ef->GetSettingsAsString();
            }

            // Parse into a map so the key edits below are keyed lookups/assignments
            // rather than substring replaces on the serialized string — a prior
            // version matched ",Key=value" (with a leading comma) and silently
            // no-op'd whenever Key was the first/only setting in the string.
            SettingsMap settings;
            settings.Parse(nullptr, settingsStr, ef->GetEffectName());

            // If this is a duplicate effect map the duplicate to the model the original model was mapped to
            if (ef->GetEffectIndex() == EffectManager::eff_DUPLICATE && settings.Contains("E_CHOICE_Duplicate_Model")) {
                auto dupModel = settings.Get("E_CHOICE_Duplicate_Model", "");
                auto it = mapping.find(dupModel);
                if (it != mapping.end()) {
                    settings["E_CHOICE_Duplicate_Model"] = it->second;
                }
            }
            const char* mediaKey = nullptr;
            switch (ef->GetEffectIndex()) {
            case EffectManager::eff_PICTURES: mediaKey = "E_TEXTCTRL_Pictures_Filename"; break;
            case EffectManager::eff_SHADER: mediaKey = "E_0FILEPICKERCTRL_IFS"; break;
            case EffectManager::eff_SHAPE: mediaKey = "E_FILEPICKERCTRL_SVG"; break;
            case EffectManager::eff_RIPPLE: mediaKey = "E_FILEPICKERCTRL_Ripple_SVG"; break;
            case EffectManager::eff_TEXT: mediaKey = "E_FILEPICKERCTRL_Text_File"; break;
            default: break;
            }
            if (mediaKey != nullptr) {
                // Embedded images/shaders/SVGs/text files must stay embedded in the target
                auto& sm = ef->GetParentEffectLayer()->GetParentElement()->GetSequenceElements()->GetSequenceMedia();
                auto& tm = target->GetParentElement()->GetSequenceElements()->GetSequenceMedia();
                tm.CopyEmbeddedMedia(sm, settings.Get(mediaKey, ""));
            }
            if (ownFace.has_value()) {
                if (!ownFace->empty()) {
                    settings["E_CHOICE_Faces_FaceDefinition"] = *ownFace;
                }
            } else if (ef->GetEffectIndex() == EffectManager::eff_FACES) {
                // Sequence-level face definitions travel inside the .xsq, so
                // they can be imported even from a plain (non-package) .xsq.
                // Copy the definition the source actually rendered - model
                // definitions win over sequence-level ones on both sides, and
                // "Default"/empty resolves to the first model face, else the
                // first sequence face. Package imports run FixAndImportMedia
                // first, which also copies any external face images - this
                // pass then no-ops via the target-store check.
                std::string face = settings.Get("E_CHOICE_Faces_FaceDefinition", "");
                SequenceElements* srcSE = ef->GetParentEffectLayer()->GetParentElement()->GetSequenceElements();
                SequenceElements* tgtSE = target->GetParentElement()->GetSequenceElements();
                if (srcSE != nullptr && tgtSE != nullptr) {
                    const std::string& srcModelName = ef->GetParentEffectLayer()->GetParentElement()->GetModelName();
                    if (face == "Default" || face.empty()) {
                        const auto& seqFaces = srcSE->GetSequenceFaces().GetFaces();
                        face = (!xsqPkg.SourceModelHasFace(srcModelName, "") && !seqFaces.empty()) ? seqFaces.begin()->first : "";
                    } else if (xsqPkg.SourceModelHasFace(srcModelName, face)) {
                        face.clear(); // the source rendered the model definition
                    }
                    const auto* srcDef = face.empty() ? nullptr : srcSE->GetSequenceFaces().GetFace(face);
                    if (srcDef != nullptr && tgtSE->GetSequenceFaces().GetFace(face) == nullptr) {
                        Model* tgtModel = tgtSE->GetRenderContext() != nullptr ? tgtSE->GetRenderContext()->GetModel(target->GetParentElement()->GetModelName()) : nullptr;
                        if (tgtModel == nullptr || tgtModel->GetFaceInfo().find(face) == tgtModel->GetFaceInfo().end()) {
                            auto& sm = srcSE->GetSequenceMedia();
                            auto& tm = tgtSE->GetSequenceMedia();
                            for (const auto& [key, value] : *srcDef) {
                                if (!SequenceFaces::IsImageKey(key) || value.empty()) {
                                    continue;
                                }
                                if (!tm.HasImage(value) && sm.HasImage(value)) {
                                    auto img = sm.GetImage(value);
                                    if (img != nullptr && img->IsEmbedded()) {
                                        tm.AddEmbeddedImage(value, img->GetEmbeddedData());
                                    }
                                }
                                tm.MarkUsedByMetadata(value);
                            }
                            tgtSE->GetSequenceFaces().SetFace(face, *srcDef);
                        }
                    }
                }
                // Optionally bring a source *model* Matrix face definition into the
                // target sequence (embedded) instead of onto the mapped model. Runs
                // for plain .xsq imports too (FixAndImportMedia isn't called there).
                // No-op when the source rendered a sequence-level def (handled above)
                // or a node/Coro face; idempotent across effects.
                if (xsqPkg.ImportsFacesToSequence(target)) {
                    xsqPkg.ImportModelFaceToSequence(ef, target, settings.Get("E_CHOICE_Faces_FaceDefinition", ""));
                }
            }

            // if we are mapping the effect onto a group and it is a per preview render buffer then use the group's default camera
            //   unless there is a non-default 3D camera assigned to the effect, and it exists in the target layout
            if (!target->IsTimingLayer()) {
                RenderContext* rc = target->GetParentElement()->GetSequenceElements()->GetRenderContext();
                Model* m = rc->GetModel(target->GetParentElement()->GetModelName());
                if (m != nullptr) {
                    // Imported onto a different single-fixture moving-head model than the
                    // source effect was authored for: re-key its E_TEXTCTRL_MHn_Settings
                    // slots to this model's own fixture (xLights#7080). No-op for anything
                    // but a single DmxMovingHead/DmxMovingHeadAdv model.
                    if (ef->GetEffectName() == "Moving Head") {
                        MovingHeadEffect::RemapSingleFixtureSettings(settings, m);
                    }
                    auto mg = dynamic_cast<const ModelGroup*>(m);
                    if (mg != nullptr) {
                        if (convertRender) {
                            settings["B_CHOICE_BufferStyle"] = PerModelStyle(settings.Get("B_CHOICE_BufferStyle", ""));
                        }
                        // so is it a per preview render buffer
                        auto rb = settings.Get("B_CHOICE_BufferStyle", "");
                        if (BufferStyles::CanRenderBufferUseCamera(rb)) {
                            if (settings.Contains("B_CHOICE_PerPreviewCamera")) {
                                // MoC - There isn't a way to just indicate "use group's default", so instead we grab it as
                                //   a setting for the effect.
                                // That way if the group default changes, there is no effect on old / mapped effects
                                auto newCamera = mg->GetDefaultCamera();
                                auto effCamera = settings.Get("B_CHOICE_PerPreviewCamera", "");
                                if (effCamera != "2D" && effCamera != "Default" && rc->GetNamedCamera3D(effCamera)) {
                                    newCamera = effCamera;
                                }
                                settings["B_CHOICE_PerPreviewCamera"] = newCamera;
                            } else {
                                settings["B_CHOICE_PerPreviewCamera"] = mg->GetDefaultCamera();
                            }
                        }
                    }
                } else {
                    spdlog::warn("MapXLightsEffects: target model '{}' not found in current layout while mapping effects.",
                                 target->GetParentElement()->GetModelName());
                }
            }

            Effect* ne = target->AddEffect(0, ef->GetEffectName(), settings.AsString(), ef->GetPaletteAsString(),
                                           ef->GetStartTimeMS(), ef->GetEndTimeMS(), 0, false);
            if (ne != nullptr) {
                if (ef->GetEffectIndex() == EffectManager::eff_VIDEO) {
                    xsqPkg.AddImportedVideo(settings.Get("E_FILEPICKERCTRL_Video_Filename", ""));
                }
                // honour the "Lock effects on import" option only; never carry the source
                // effect's own lock status across (SetLocked() erases X_Effect_Locked from
                // the new effect's settings map when false, regardless of whether it
                // survived in the `settings` string above).
                ne->SetLocked(lock);
            }
        }
    }
    mapped.push_back(src);
}

void MapXLightsStrandEffects(EffectLayer* target, const std::string& name,
                             std::map<std::string, EffectLayer*>& layerMap,
                             SequenceElements& seqEl,
                             std::vector<EffectLayer*>& mapped, bool eraseExisting,
                             SequencePackage& xsqPkg, bool lock,
                             const std::map<std::string, std::string>& mapping,
                             const std::map<std::string, std::string>& mappingModelType)
{
    EffectLayer* src = layerMap[name];
    if (src == nullptr) {
        Element* srcEl = seqEl.GetElement(name);
        if (srcEl == nullptr) {
            std::printf("Source strand %s doesn't exist\n", name.c_str());
            return;
        }
        src = srcEl->GetEffectLayer(0);
    }
    if (src != nullptr) {
        MapXLightsEffects(target, src, mapped, eraseExisting, xsqPkg, lock, mapping, false, mappingModelType);
    } else {
        std::printf("Source strand %s doesn't exist\n", name.c_str());
    }
}

void MapXLightsEffects(Element* target,
                       const std::string& name,
                       SequenceElements& seqEl,
                       std::map<std::string, Element*>& elementMap,
                       std::map<std::string, EffectLayer*>& layerMap,
                       std::vector<EffectLayer*>& mapped, bool eraseExisting,
                       SequencePackage& xsqPkg, bool lock,
                       const std::map<std::string, std::string>& mapping, bool convertRender,
                       const std::map<std::string, std::string>& mappingModelType)
{
    if (target->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
        auto const strandName = fmt::format("Strand {}", ((StrandElement*)target)->GetStrand() + 1);
        spdlog::debug("Mapping xLights effect from {} to {}{}.", name, target->GetFullName(), strandName);
    } else {
        spdlog::debug("Mapping xLights effect from {} to {}.", name, target->GetFullName());
    }

    EffectLayer* src = layerMap[name];
    Element* el = elementMap[name];

    std::string srcModelType = "Unknown";
    auto it = mappingModelType.find(name);
    if (it != mappingModelType.end()) {
        srcModelType = it->second;
    }
    bool cr = convertRender;
    if (srcModelType == "ModelGroup") {
        cr = false;
    }

    if (src != nullptr) {
        MapXLightsEffects(target->GetEffectLayer(0), src, mapped, eraseExisting, xsqPkg, lock, mapping, cr, mappingModelType);
        return;
    }

    if (el == nullptr) {
        el = seqEl.GetElement(name);
    }

    if (el == nullptr) {
        spdlog::debug("Mapping xLights effect from {} to {} failed as the effect was not found in the source sequence.", name, target->GetName());
        return;
    }

    while (target->GetEffectLayerCount() < el->GetEffectLayerCount()) {
        target->AddEffectLayer();
    }
    for (size_t x = 0; x < el->GetEffectLayerCount(); ++x) {
        target->GetEffectLayer(x)->SetLayerName(el->GetEffectLayer(x)->GetLayerName());
        MapXLightsEffects(target->GetEffectLayer(x), el->GetEffectLayer(x), mapped, eraseExisting, xsqPkg, lock, mapping, cr, mappingModelType);
    }
}

static void MapS5Face(Element* target, const LOREdit& lorEdit, const std::string& faceSource, int offset, bool eraseExisting);

// LOR gives every motion row its own layer. Once imported, move each effect
// up to the highest layer it can occupy without passing an effect that
// overlaps it in time - so nothing that was drawn between it and its old
// layer changes, and the result renders the same - then drop the emptied
// layers. Only for layers that held nothing before the import.
static void CompactS5Layers(Element* el, int first, int count)
{
    for (int j = first + 1; j < first + count; ++j) {
        EffectLayer* from = el->GetEffectLayer(j);
        for (int idx = 0; idx < from->GetEffectCount();) {
            Effect* e = from->GetEffect(idx);
            int start = e->GetStartTimeMS();
            int end = e->GetEndTimeMS();
            int k = j;
            while (k > first && !el->GetEffectLayer(k - 1)->HasEffectsInTimeRange(start, end)) {
                --k;
            }
            if (k == j) {
                ++idx;
                continue;
            }
            el->GetEffectLayer(k)->AddEffect(0, e->GetEffectName(), e->GetSettingsAsString(), e->GetPaletteAsString(), start, end, false, false);
            from->RemoveEffect(idx);
        }
    }
    for (int j = first + count - 1; j >= first; --j) {
        if (el->GetEffectLayerCount() > 1 && el->GetEffectLayer(j)->GetEffectCount() == 0) {
            el->RemoveEffectLayer(j);
        }
    }
}

static void MapS5TrackLayers(const EffectManager& effectManager, Element* el, const LOREdit& lorEdit, const std::string& mapping, Model* m, int frequency, int offset, bool eraseExisting)
{
    int layers = lorEdit.GetModelLayers(mapping);
    bool fresh = true;
    for (int i = 0; i < layers && i < (int)el->GetEffectLayerCount(); ++i) {
        if (!eraseExisting && el->GetEffectLayer(i)->GetEffectCount() > 0) {
            fresh = false;
        }
    }
    for (int i = 0; i < layers; i++) {
        if ((int)el->GetEffectLayerCount() < i + 1) {
            el->AddEffectLayer();
        }
        MapS5(effectManager, i, el->GetEffectLayer(i), lorEdit, mapping, m, frequency, offset, eraseExisting);
    }
    if (fresh && layers > 1) {
        CompactS5Layers(el, 0, layers);
    }
}

namespace {
// Adds one converted LOR track effect, embedding any LOR picture it uses into
// the target sequence's media so the .xsq is self-contained.
void AddS5TrackEffect(EffectLayer* el, const LOREdit& lorEdit, const LOREditEffect& it)
{
    std::string palette = it.GetPalette();
    std::string ef = it.GetxLightsEffect();
    if (ef.empty()) {
        return;
    }
    std::string settings = it.GetSettings(palette);
    if (it.effectType == "sketch") {
        std::string svg = it.GetSketchSVG();
        el->GetParentElement()->GetSequenceElements()->GetSequenceMedia().AddEmbeddedImage(it.GetSketchPictureName(), Base64::Encode((const uint8_t*)svg.data(), svg.size()));
    } else if (ef == "Pictures") {
        static const std::string key = "E_TEXTCTRL_Pictures_Filename=";
        auto pos = settings.find(key);
        if (pos != std::string::npos) {
            pos += key.size();
            std::string name = settings.substr(pos, settings.find(',', pos) - pos);
            for (const auto& [lorName, data] : lorEdit.GetEmbeddedPictures()) {
                if (LOREdit::EmbeddedPictureName(lorName) == name) {
                    el->GetParentElement()->GetSequenceElements()->GetSequenceMedia().AddEmbeddedImage(name, data);
                    break;
                }
            }
        }
    }
    el->AddEffect(0, ef, settings, palette, it.startMS, it.endMS, false, false);
}
}

void MapS5(const EffectManager& effect_manager, int layer, EffectLayer* el, const LOREdit& lorEdit, const std::string& model, Model* m, int frequency, int offset, bool eraseExisting)
{
    if (el == nullptr)
        return;

    if (eraseExisting)
        el->DeleteAllEffects();

    bool channelBlock = (m != nullptr && m->GetDisplayAs() == DisplayAsType::ChannelBlock);

    auto st = lorEdit.GetSequencingType(model);

    if (st == loreditType::CHANNELS) {
        auto effects = lorEdit.GetChannelEffects(model, 0, m, offset);

        for (const auto& it : effects) {
            if (!el->HasEffectsInTimeRange(it.startMS, it.endMS)) {
                std::string palette = it.GetPalette();
                // for channel blocks we always use white as the colour comes from the channel block
                if (channelBlock)
                    palette = "C_BUTTON_Palette1=#ffffff,C_CHECKBOX_Palette1=1";
                std::string ef = it.GetxLightsEffect();
                if (ef != "") {
                    std::string settings = it.GetSettings(palette);
                    el->AddEffect(0, ef, settings, palette, it.startMS, it.endMS, false, false);
                }
            }
        }
    } else if (st == loreditType::TRACKS) {
        // pixel effects on a node ... not useful but whatever
        auto effects = lorEdit.GetTrackEffects(model, layer, offset);

        for (const auto& it : effects) {
            if (!el->HasEffectsInTimeRange(it.startMS, it.endMS)) {
                AddS5TrackEffect(el, lorEdit, it);
            }
        }
    }
}

void MapS5ChannelEffects(const EffectManager& effectManager, int node, EffectLayer* nl, Model* m, const LOREdit& lorEdit, const std::string& mapping, int frequency, int offset, bool eraseExisting)
{
    if (nl == nullptr)
        return;

    if (eraseExisting)
        nl->DeleteAllEffects();

    bool channelBlock = (m != nullptr && m->GetDisplayAs() == DisplayAsType::ChannelBlock);

    auto st = lorEdit.GetSequencingType(mapping);

    if (st == loreditType::CHANNELS) {
        auto effects = lorEdit.GetChannelEffects(mapping, node, m, offset);

        for (const auto& it : effects) {
            if (!nl->HasEffectsInTimeRange(it.startMS, it.endMS)) {
                std::string palette = it.GetPalette();
                // for channel blocks we always use white as the colour comes from the channel block
                if (channelBlock)
                    palette = "C_BUTTON_Palette1=#ffffff,C_CHECKBOX_Palette1=1";
                std::string ef = it.GetxLightsEffect();
                if (ef != "") {
                    std::string settings = it.GetSettings(palette);
                    nl->AddEffect(0, ef, settings, palette, it.startMS, it.endMS, false, false);
                }
            }
        }
    } else if (st == loreditType::TRACKS) {
        // pixel effects on a node ... not useful but whatever
        auto effects = lorEdit.GetTrackEffects(mapping, 0, offset);

        for (const auto& it : effects) {
            if (!nl->HasEffectsInTimeRange(it.startMS, it.endMS)) {
                AddS5TrackEffect(nl, lorEdit, it);
            }
        }
    }
}

void MapS5ChannelEffects(const EffectManager& effectManager, EffectLayer* layer, const LOREdit& lorEdit, const std::string& mapping, int frequency, int offset, bool eraseExisting)
{
    if (eraseExisting)
        layer->DeleteAllEffects();

    Model* m = layer->GetParentElement()->GetSequenceElements()->GetRenderContext()->GetModel(layer->GetParentElement()->GetModelName());
    bool channelBlock = (m != nullptr && m->GetDisplayAs() == DisplayAsType::ChannelBlock);

    static const std::regex regex(R"(\[(\d+),(\d+),(\d+)\]\[(.*)\])");
    std::smatch mm;
    if (std::regex_search(mapping, mm, regex)) {
        int const row = (int)std::strtol(mm[1].str().c_str(), nullptr, 10);
        int const col = (int)std::strtol(mm[2].str().c_str(), nullptr, 10);
        int const color = (int)std::strtol(mm[3].str().c_str(), nullptr, 10);
        std::string strColor = mm[4].str();
        std::string name = mm.prefix().str() + mm.suffix().str();

        auto effects = lorEdit.GetChannelEffects(name, row, col, color, offset);

        for (auto& it : effects) {
            if (!layer->HasEffectsInTimeRange(it.startMS, it.endMS)) {
                LOREdit::setNodeColor(strColor, it);
                std::string palette = it.GetPalette();
                // for channel blocks we always use white as the colour comes from the channel block
                if (channelBlock)
                    palette = "C_BUTTON_Palette1=#ffffff,C_CHECKBOX_Palette1=1";
                std::string ef = it.GetxLightsEffect();
                if (ef != "") {
                    std::string settings = it.GetSettings(palette);
                    layer->AddEffect(0, ef, settings, palette, it.startMS, it.endMS, false, false);
                }
            }
        }
    }
}

void MapS5ChannelEffects(const EffectManager& effectManager, int node, EffectLayer* nl, int nodes, const LOREdit& lorEdit, const std::string& mapping, int frequency, int offset, bool eraseExisting)
{
    if (nl == nullptr)
        return;

    if (eraseExisting)
        nl->DeleteAllEffects();

    Model* m = nl->GetParentElement()->GetSequenceElements()->GetRenderContext()->GetModel(nl->GetParentElement()->GetModelName());
    bool channelBlock = (m != nullptr && m->GetDisplayAs() == DisplayAsType::ChannelBlock);

    auto st = lorEdit.GetSequencingType(mapping);

    if (st == loreditType::CHANNELS) {
        auto effects = lorEdit.GetChannelEffects(mapping, node, nodes, offset);

        for (const auto& it : effects) {
            if (!nl->HasEffectsInTimeRange(it.startMS, it.endMS)) {
                std::string palette = it.GetPalette();
                // for channel blocks we always use white as the colour comes from the channel block
                if (channelBlock)
                    palette = "C_BUTTON_Palette1=#ffffff,C_CHECKBOX_Palette1=1";
                std::string ef = it.GetxLightsEffect();
                if (ef != "") {
                    std::string settings = it.GetSettings(palette);
                    nl->AddEffect(0, ef, settings, palette, it.startMS, it.endMS, false, false);
                }
            }
        }
    } else if (st == loreditType::TRACKS) {
        // pixel effects on a node ... not useful but whatever
        auto effects = lorEdit.GetTrackEffects(mapping, 0, offset);

        for (const auto& it : effects) {
            if (!nl->HasEffectsInTimeRange(it.startMS, it.endMS)) {
                AddS5TrackEffect(nl, lorEdit, it);
            }
        }
    }
}

void MapS5Effects(const EffectManager& effectManager, Element* model, const LOREdit& lorEdit, const std::string& mapping, int frequency, int offset, bool eraseExisting)
{
    if (LOREdit::IsFaceSource(mapping)) {
        MapS5Face(model, lorEdit, mapping, offset, eraseExisting);
        return;
    }
    auto st = lorEdit.GetSequencingType(mapping);
    Model* m = model->GetSequenceElements()->GetRenderContext()->GetModel(model->GetModelName());

    if (st == loreditType::CHANNELS) {
        if (m->GetNodeCount() == 1) {
            MapS5ChannelEffects(effectManager, 0, model->GetEffectLayer(0), m, lorEdit, mapping, frequency, offset, eraseExisting);
        } else {
            int lr, lc;
            lorEdit.GetModelChannels(mapping, lr, lc);

            if (lr == 1 && lc == 1) {
                MapS5ChannelEffects(effectManager, 0, model->GetEffectLayer(0), m, lorEdit, mapping, frequency, offset, eraseExisting);
            } else {
                for (uint32_t i = 0; i < m->GetNodeCount(); i++) {
                    NodeLayer* nl = model->GetNodeEffectLayer(i);
                    if (nl != nullptr) {
                        MapS5ChannelEffects(effectManager, i, nl, m, lorEdit, mapping, frequency, offset, eraseExisting);
                    }
                }
            }
        }
    } else if (st == loreditType::TRACKS) {
        MapS5TrackLayers(effectManager, model, lorEdit, mapping, m, frequency, offset, eraseExisting);
    }
}

void MapS5Effects(const EffectManager& effectManager, StrandElement* se, const LOREdit& lorEdit, const std::string& mapping, int frequency, int offset, bool eraseExisting)
{
    auto st = lorEdit.GetSequencingType(mapping);
    Model* m = se->GetSequenceElements()->GetRenderContext()->GetModel(se->GetModelName());

    if (st == loreditType::CHANNELS) {
        if (se->GetNodeLayerCount() == 1) {
            MapS5ChannelEffects(effectManager, 0, se->GetEffectLayer(0), 1, lorEdit, mapping, frequency, offset, eraseExisting);
        } else {
            int lr, lc;
            lorEdit.GetModelChannels(mapping, lr, lc);

            if (lr == 1 && lc == 1) {
                MapS5ChannelEffects(effectManager, 0, se->GetEffectLayer(0), 1, lorEdit, mapping, frequency, offset, eraseExisting);
            } else {
                int nodes = se->GetNodeLayerCount();
                for (int i = 0; i < nodes; i++) {
                    NodeLayer* nl = se->GetNodeEffectLayer(i);
                    if (nl != nullptr) {
                        MapS5ChannelEffects(effectManager, i, nl, nodes, lorEdit, mapping, frequency, offset, eraseExisting);
                    }
                }
            }
        }
    } else if (st == loreditType::TRACKS) {
        MapS5TrackLayers(effectManager, se, lorEdit, mapping, m, frequency, offset, eraseExisting);
    }
}

static TimingElement* AddS5LipSyncTrack(SequenceElements& se, const LOREdit& lorEdit, const std::string& name, int offset)
{
    TimingElement* target = (TimingElement*)se.AddElement(name, "timing", true, true, false, false, false);
    char cnt = '1';
    while (target == nullptr && cnt <= '9') {
        target = (TimingElement*)se.AddElement(name + "-" + cnt++, "timing", true, true, false, false, false);
    }
    if (target == nullptr) {
        spdlog::warn("S5 import: could not add lip sync timing element '{}'", name);
        return nullptr;
    }
    auto layers = lorEdit.GetLipSync(name, offset);
    for (size_t l = 0; l < layers.size(); ++l) {
        EffectLayer* layer = l < target->GetEffectLayerCount() ? target->GetEffectLayer((int)l) : target->AddEffectLayer();
        for (const auto& m : layers[l]) {
            layer->AddEffect(0, m.label, "", "", m.startMS, m.endMS, false, false);
        }
    }
    return target;
}

void AddS5TimingTrack(SequenceElements& se, const LOREdit& lorEdit, const std::string& name, int offset)
{
    if (lorEdit.IsLipSyncTrack(name)) {
        AddS5LipSyncTrack(se, lorEdit, name, offset);
    } else {
        AddS5TimingTrack(se, name, lorEdit.GetTimings(name, offset));
    }
}

// A LOR singing face becomes one Faces effect over the singing, driven by the
// face's lip-sync timing track (created here if the import didn't add it).
static void MapS5Face(Element* target, const LOREdit& lorEdit, const std::string& faceSource, int offset, bool eraseExisting)
{
    SequenceElements* se = target->GetSequenceElements();
    std::string trackName = lorEdit.GetLipSyncTrackForFace(faceSource);
    uint32_t startMS = 0;
    uint32_t endMS = 0;
    if (trackName.empty() || !lorEdit.GetFaceSpan(faceSource, offset, startMS, endMS)) {
        return;
    }
    TimingElement* track = se->GetTimingElement(trackName);
    if (track == nullptr || track->GetEffectLayerCount() != 3) {
        track = AddS5LipSyncTrack(*se, lorEdit, trackName, offset);
        if (track == nullptr) {
            return;
        }
        trackName = track->GetName();
    }

    std::string definition = "Default";
    Model* m = se->GetRenderContext()->GetModel(target->GetModelName());
    if (m != nullptr && !m->GetFaceInfo().empty()) {
        definition = m->GetFaceInfo().begin()->first;
    }

    EffectLayer* layer = target->GetEffectLayer(0);
    if (eraseExisting) {
        layer->DeleteAllEffects();
    }
    if (layer->HasEffectsInTimeRange(startMS, endMS)) {
        layer = target->AddEffectLayer();
    }
    std::string settings = "E_CHOICE_Faces_TimingTrack=" + trackName + ",E_CHOICE_Faces_FaceDefinition=" + definition + ",E_CHOICE_Faces_Eyes=Auto";
    std::string palette = "C_BUTTON_Palette1=" + (std::string)lorEdit.GetFaceColour(faceSource) + ",C_CHECKBOX_Palette1=1";
    layer->AddEffect(0, "Faces", settings, palette, startMS, endMS, false, false);
}

void AddS5TimingTrack(SequenceElements& se, const std::string& name, const std::vector<std::pair<uint32_t, uint32_t>>& timings)
{
    TimingElement* target = (TimingElement*)se.AddElement(name, "timing", true, true, false, false, false);
    char cnt = '1';
    while (target == nullptr && cnt <= '9') {
        target = (TimingElement*)se.AddElement(name + "-" + cnt++, "timing", true, true, false, false, false);
    }
    if (target == nullptr) {
        spdlog::warn("S5 import: could not add timing element '{}'", name);
        return;
    }
    if (target->GetEffectLayerCount() == 0) {
        target->AddEffectLayer();
    }
    EffectLayer* targetLayer = target->GetEffectLayer(0);
    for (const auto& t : timings) {
        targetLayer->AddEffect(0, "", "", "", t.first, t.second, false, false);
    }
}

void ApplyS5Mapping(const EffectManager& effectManager, Element* target, ImportMappingNode* root,
                    const LOREdit& lorEdit, int frequency, int offset, bool eraseExisting, bool stackDuplicate)
{
    if (target == nullptr || root == nullptr) {
        return;
    }
    Model* mdl = target->GetSequenceElements()->GetRenderContext()->GetModel(target->GetModelName());

    const std::string& mapping = root->GetMapping();
    if (!mapping.empty()) {
        if (!LOREdit::IsNodeStrandMapping(mapping)) {
            MapS5Effects(effectManager, target, lorEdit, mapping, frequency, offset, eraseExisting);
        } else {
            EffectLayer* targetLayer = target->GetEffectLayer(0);
            if (stackDuplicate) {
                target->AddEffectLayer(); // empty separator before stacked mapping
                targetLayer = target->AddEffectLayer();
            }
            MapS5ChannelEffects(effectManager, targetLayer, lorEdit, mapping, frequency, offset, eraseExisting);
        }
    }

    ModelElement* model = dynamic_cast<ModelElement*>(target);
    if (model == nullptr) {
        return;
    }
    for (unsigned int j = 0; j < root->GetChildCount(); ++j) {
        ImportMappingNode* child = root->GetNthChild(j);
        if (child == nullptr) {
            continue;
        }
        SubModelElement* ste = model->GetSubModel((int)j);
        const std::string& childMapping = child->GetMapping();
        if (!childMapping.empty() && ste != nullptr) {
            if (!LOREdit::IsNodeStrandMapping(childMapping)) {
                MapS5Effects(effectManager, ste, lorEdit, childMapping, frequency, offset, eraseExisting);
            } else {
                MapS5ChannelEffects(effectManager, ste->GetEffectLayer(0), lorEdit, childMapping, frequency, offset, eraseExisting);
            }
        }

        StrandElement* stre = dynamic_cast<StrandElement*>(ste);
        if (stre == nullptr) {
            continue;
        }
        for (unsigned int n = 0; n < child->GetChildCount(); ++n) {
            ImportMappingNode* nodeNode = child->GetNthChild(n);
            if (nodeNode == nullptr || nodeNode->GetMapping().empty()) {
                continue;
            }
            NodeLayer* nl = stre->GetNodeLayer((int)n, true);
            if (nl == nullptr) {
                continue;
            }
            const std::string& nodeMapping = nodeNode->GetMapping();
            if (LOREdit::IsNodeStrandMapping(childMapping)) {
                MapS5ChannelEffects(effectManager, nl, lorEdit, childMapping, frequency, offset, eraseExisting);
            } else {
                auto st = lorEdit.GetSequencingType(nodeMapping);
                if (st == loreditType::CHANNELS) {
                    int nodeIndex = (mdl != nullptr) ? mdl->MapToNodeIndex(stre->GetStrand(), (int)n) : (int)n;
                    MapS5ChannelEffects(effectManager, nodeIndex, nl, mdl, lorEdit, nodeMapping, frequency, offset, eraseExisting);
                } else if (st == loreditType::TRACKS) {
                    MapS5(effectManager, 0, nl, lorEdit, nodeMapping, mdl, frequency, offset, eraseExisting);
                }
            }
        }
    }
}

void MapVixen3(Element* model, const Vixen3& vixen, const std::string& modelName, long offset, int frameMS, bool eraseExisting, int startLayer)
{
    if (eraseExisting) {
        for (const auto& it : model->GetEffectLayers()) {
            it->DeleteAllEffects();
        }
    }

    auto effects = vixen.GetEffects(modelName);

    for (const auto& it : effects) {
        long s = Vixen3::ConvertTiming(it.start + offset, frameMS);
        long e = Vixen3::ConvertTiming(it.end + offset, frameMS);

        // Vixen can have multiple effects in one time slot so add layers as needed
        EffectLayer* layer = nullptr;
        for (size_t li = startLayer; li < model->GetEffectLayerCount(); ++li) {
            if (!model->GetEffectLayer(li)->HasEffectsInTimeRange(s, e)) {
                layer = model->GetEffectLayer(li);
                break;
            }
        }

        if (layer == nullptr)
            layer = model->AddEffectLayer();

        // now we need to create the effect
        std::string newpalette = it.GetPalette();
        std::string newsettings = it.GetSettings();
        std::string type = it.GetXLightsType();
        if (type != "") {
            if (layer->GetParentElement()->GetSequenceElements()->GetEffectManager().GetEffectIndex(type) < 0) {
                spdlog::debug("Vixen 3 import {} -> {} is not a valid effect.", it.type, type);
            } else {
                layer->AddEffect(0, type, newsettings, newpalette, s, e, false, false);
            }
        }
    }
}

void MapVixen3Effects(const EffectManager& effectManager, Element* model, const Vixen3& vixen, const std::string& mapping, long offset, int frameMS, bool eraseExisting, int startLayer)
{
    spdlog::debug("Creating effects on model {} from {}", model->GetFullName(), mapping);
    MapVixen3(model, vixen, mapping, offset, frameMS, eraseExisting, startLayer);
}

void MapS5Effects(const EffectManager& effectManager, SubModelElement* se, const LOREdit& lorEdit, const std::string& mapping, int frequency, int offset, bool eraseExisting)
{
    if (LOREdit::IsFaceSource(mapping)) {
        MapS5Face(se, lorEdit, mapping, offset, eraseExisting);
        return;
    }
    if (dynamic_cast<StrandElement*>(se) != nullptr) {
        return MapS5Effects(effectManager, dynamic_cast<StrandElement*>(se), lorEdit, mapping, frequency, offset, eraseExisting);
    }

    auto st = lorEdit.GetSequencingType(mapping);
    Model* m = se->GetSequenceElements()->GetRenderContext()->GetModel(se->GetModelName());

    if (st == loreditType::CHANNELS) {
        if (m->GetNodeCount() == 1) {
            MapS5ChannelEffects(effectManager, 0, se->GetEffectLayer(0), m, lorEdit, mapping, frequency, offset, eraseExisting);
        } else {
            int lr, lc;
            lorEdit.GetModelChannels(mapping, lr, lc);

            if (lr == 1 && lc == 1) {
                MapS5ChannelEffects(effectManager, 0, se->GetEffectLayer(0), m, lorEdit, mapping, frequency, offset, eraseExisting);
            } else {
                for (uint32_t i = 0; i < m->GetNodeCount(); i++) {
                    NodeLayer* nl = se->GetNodeEffectLayer(i);
                    if (nl != nullptr) {
                        MapS5ChannelEffects(effectManager, i, nl, m, lorEdit, mapping, frequency, offset, eraseExisting);
                    }
                }
            }
        }
    } else if (st == loreditType::TRACKS) {
        MapS5TrackLayers(effectManager, se, lorEdit, mapping, m, frequency, offset, eraseExisting);
    }
}
