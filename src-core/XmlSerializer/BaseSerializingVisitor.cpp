/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// BaseSerializingVisitor.cpp — all shared Visit() implementations and
// attribute/child-element helpers for the XML serialization visitor hierarchy.

#include "BaseSerializingVisitor.h"

#include <charconv>
#include <cmath>

#include "../models/ArchesModel.h"
#include "../models/BaseObject.h"
#include "../utils/LayoutObjectId.h"
#include "../models/BaseObjectVisitor.h"
#include "../models/CandyCaneModel.h"
#include "../models/ChannelBlockModel.h"
#include "../models/CircleModel.h"
#include "Color.h"
#include "../models/CubeModel.h"
#include "../models/CustomModel.h"
#include "XModelFiles.h"
#include "DimmingCurve.h"
#include "../models/GridlinesObject.h"
#include "../models/IciclesModel.h"
#include "../models/ImageModel.h"
#include "../models/ControllerObject.h"
#include "../models/ImageObject.h"
#include "../models/LabelModel.h"
#include "../models/MatrixModel.h"
#include "../models/MultiPointModel.h"
#include "../models/MeshObject.h"
#include "../models/Model.h"
#include "../models/ModelGroup.h"
#include "../models/PolyLineModel.h"
#include "../models/RulerObject.h"
#include "../models/SingleLineModel.h"
#include "../models/SphereModel.h"
#include "../models/SpinnerModel.h"
#include "../models/StarModel.h"
#include "../models/SubModel.h"
#include "../models/TerrainObject.h"
#include "../models/TerrainScreenLocation.h"
#include "../models/ThreePointScreenLocation.h"
#include "../models/TreeModel.h"
#include "../models/WindowFrameModel.h"
#include "../models/WreathModel.h"
#include "xLightsVersion.h"
#include "../models/Pixels.h"
#include "../models/DMX/DmxBeamAbility.h"
#include "../models/DMX/DmxColorAbilityCMY.h"
#include "../models/DMX/DmxColorAbilityRGB.h"
#include "../models/DMX/DmxColorAbilityWheel.h"
#include "../models/DMX/DmxPrismAbility.h"
#include "../models/DMX/DmxPresetAbility.h"
#include "../models/DMX/DmxDimmerAbility.h"
#include "../models/DMX/DmxOpticsAbility.h"
#include "../models/DMX/DmxGoboAbility.h"
#include "../models/DMX/DmxGoboImages.h"
#include "../models/DMX/DmxFloodArea.h"
#include "../models/DMX/DmxFloodlight.h"
#include "../models/DMX/DmxFountain.h"
#include "../models/DMX/DmxColdSpark.h"
#include "../models/DMX/DmxFlame.h"
#include "../models/DMX/DmxCO2.h"
#include "../models/DMX/DmxSmoke.h"
#include "../models/DMX/DmxSnow.h"
#include "../models/DMX/DmxBubble.h"
#include "../models/DMX/DmxLightBar.h"
#include "../models/DMX/DmxGeneral.h"
#include "../models/DMX/DmxImage.h"
#include "../models/DMX/DmxShutterAbility.h"
#include "../models/DMX/DmxMovingHeadAdv.h"
#include "../models/DMX/DmxMovingHead.h"
#include "../models/DMX/DmxServo.h"
#include "../models/DMX/DmxServo3D.h"
#include "../models/DMX/DmxSkull.h"
#include "../models/DMX/Mesh.h"
#include "../models/DMX/Servo.h"

#include "XmlNodeKeys.h"
#include "../utils/FileUtils.h"

#include <algorithm>
#include <spdlog/fmt/fmt.h>

// ---------------------------------------------------------------------------
// File-local helpers
// ---------------------------------------------------------------------------

static std::string LowerStr(const std::string& s) {
    std::string result = s;
    std::transform(result.begin(), result.end(), result.begin(), ::tolower);
    return result;
}

// Files inside the show or a media folder are saved relative to whichever one
// contains them (with '/' separators) so layouts survive show folders being
// moved or synced across platforms; anything else keeps its absolute path.
// forExport keeps everything absolute so an exported document stands alone.
std::string BaseSerializingVisitor::FilePathToWrite(const std::string& file) const {
    if (forExport) {
        return packer != nullptr ? packer->Add(file) : file;
    }
    return FileUtils::MakeRelativeFileOrOriginal(file);
}

void BaseSerializingVisitor::WriteEmbeddedFiles() {
    if (packer == nullptr) return;
    for (const auto& f : packer->TakePending()) {
        AttrCollector attrs;
        attrs.Add(XModelFiles::PathAttribute, f.path);
        WriteOpenTag(XModelFiles::NodeName, attrs, false);
        WriteBodyText(f.base64);
        WriteCloseTag();
    }
}

// ---------------------------------------------------------------------------
// Static utilities
// ---------------------------------------------------------------------------

// static
std::string BaseSerializingVisitor::FloatToString(float f) {
    // Note: deliberately using snprintf rather than std::to_chars. The floating-point
    // overloads of std::to_chars are only available in Apple's libc++ starting with
    // macOS 13.3; xLights supports macOS 11, so using them causes a dyld "Symbol not
    // found" crash at launch on older systems.
    char buf[32];
    int n = std::snprintf(buf, sizeof(buf), "%.6g", f);
    if (n < 0) return {};
    if (static_cast<size_t>(n) >= sizeof(buf)) n = sizeof(buf) - 1;
    return std::string(buf, n);
}

// static
void BaseSerializingVisitor::SortAttributes(AttrCollector& collector) {
    const std::string attrToPrioritize       = "name";
    const std::string attrToPrioritizeSecond = "DisplayAs";
    const std::string attrToDePrioritize     = "CustomModel";

    auto custom_comparator = [&](const std::pair<std::string, std::string>& a,
                                  const std::pair<std::string, std::string>& b) {
        if (a.first == b.first) return false;
        if (a.first == attrToPrioritize) return true;
        if (b.first == attrToPrioritize) return false;
        if (a.first == attrToPrioritizeSecond) return true;
        if (b.first == attrToPrioritizeSecond) return false;
        if (a.first.find(attrToDePrioritize) != std::string::npos) return false;
        if (b.first.find(attrToDePrioritize) != std::string::npos) return true;
        return LowerStr(a.first) < LowerStr(b.first);
    };

    std::sort(collector.attrs.begin(), collector.attrs.end(), custom_comparator);
}

// ---------------------------------------------------------------------------
// Attribute helpers
// ---------------------------------------------------------------------------

void BaseSerializingVisitor::AddBaseObjectAttributes(const BaseObject& base, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::NameAttribute, base.GetName());
    attrs.Add(XmlNodeKeys::DisplayAsAttribute, DisplayAsTypeToString(base.GetDisplayAs()));
    attrs.Add(XmlNodeKeys::LayoutGroupAttribute, base.GetLayoutGroup());
    if (!base.IsActive()) {
        attrs.Add(XmlNodeKeys::ActiveAttribute, "0");
    }
    if (base.IsFromBase()) {
        attrs.Add(XmlNodeKeys::FromBaseAttribute, "1");
    }
    AddObjectId(base.GetObjectId(), attrs);
}

// An exported document becomes a new record wherever it is imported, so it
// carries no identity of its own.
void BaseSerializingVisitor::AddObjectId(const std::string& id, AttrCollector& attrs) const {
    if (!forExport && !id.empty()) {
        attrs.Add(LayoutObjectId::ATTRIBUTE, id);
    }
}

void BaseSerializingVisitor::AddCommonModelAttributes(const Model& model, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::StartSideAttribute, model.GetStartSide());
    attrs.Add(XmlNodeKeys::DirAttribute, model.GetDirection());
    // Note: parm1/2/3 are no longer written here.
    // Each model's Visit() method writes its own named attributes.
    attrs.Add(XmlNodeKeys::AntialiasAttribute, std::to_string((long)model.GetPixelStyle()));
    attrs.Add(XmlNodeKeys::PixelSizeAttribute, std::to_string(model.GetPixelSize()));
    if (model.GetChanCountPerNode() > 3) {
        attrs.Add(XmlNodeKeys::RGBWHandleAttribute, model.GetRGBWHandling());
    }
    attrs.Add(XmlNodeKeys::StringTypeAttribute, model.GetStringType());
    attrs.Add(XmlNodeKeys::TransparencyAttribute, std::to_string(model.GetTransparency()));
    if (model.GetBlackTransparency() != 0) {
        attrs.Add(XmlNodeKeys::BTransparencyAttribute, std::to_string(model.GetBlackTransparency()));
    }
    if (!model.GetDescription().empty()) {
        attrs.Add(XmlNodeKeys::DescriptionAttribute, model.GetDescription());
    }
    if (!model.GetTagColourAsString().empty() && model.GetTagColourAsString() != "#000000") {
        attrs.Add(XmlNodeKeys::TagColourAttribute, model.GetTagColourAsString());
    }
    attrs.Add(XmlNodeKeys::StartChannelAttribute, model.GetModelStartChannel());
    if (!model.GetNodeNames().empty()) {
        attrs.Add(XmlNodeKeys::NodeNamesAttribute, model.GetNodeNames());
    }
    if (!model.GetStrandNames().empty()) {
        attrs.Add(XmlNodeKeys::StrandNamesAttribute, model.GetStrandNames());
    }
    if (!model.GetPixelSpacing().empty()) {
        attrs.Add(XmlNodeKeys::PixelSpacingAttribute, model.GetPixelSpacing());
    }
    if (!model.GetPixelCount().empty()) {
        attrs.Add(XmlNodeKeys::PixelCountAttribute, model.GetPixelCount());
    }
    if (!model.GetPixelType().empty()) {
        attrs.Add(XmlNodeKeys::PixelTypeAttribute, model.GetPixelType());
    }
    attrs.Add(XmlNodeKeys::ControllerAttribute, model.GetControllerName());
    attrs.Add(XmlNodeKeys::versionNumberAttribute, CUR_MODEL_POS_VER);
    attrs.Add(XmlNodeKeys::xlightsVersionAttr, xlights_version_string);

    if (!model.GetModelChain().empty()) {
        attrs.Add(XmlNodeKeys::ModelChainAttribute, model.GetModelChain());
    }
    if (model.GetCustomColor() != xlBLACK) {
        attrs.Add(XmlNodeKeys::CustomColorAttribute, model.GetCustomColor());
    }
    if (!model.GetShadowModelFor().empty()) {
        attrs.Add(XmlNodeKeys::ShadowModelAttribute, model.GetShadowModelFor());
    }
    if (!model.GetMotionParent().empty()) {
        attrs.Add(XmlNodeKeys::MotionParentAttribute, model.GetMotionParent());
        attrs.Add(XmlNodeKeys::MotionParentPartAttribute, model.GetMotionParentPart());
    }

    // Individual Start Channels
    if (model.HasIndividualStartChannels()) {
        attrs.Add(XmlNodeKeys::AdvancedAttribute, "1");
        int numStrings = model.GetNumStrings();
        for (int i = 0; i < numStrings; i++) {
            attrs.Add(Model::StartChanAttrName(i), model.GetIndividualStartChannel(i));
        }
    }
}

void BaseSerializingVisitor::AddSuperStrings(const Model& model, AttrCollector& attrs) {
    int num_colors = model.GetNumSuperStringColours();
    if (num_colors == 0) return;
    for (int i = 0; i < num_colors; ++i) {
        std::string key = fmt::format("SuperStringColour{}", i);
        attrs.Add(key, model.GetSuperStringColour(i));
    }
}

void BaseSerializingVisitor::AddModelScreenLocationAttributes(const BaseObject& base, AttrCollector& attrs) {
    glm::vec3 loc = base.GetBaseObjectScreenLocation().GetWorldPosition();
    attrs.Add(XmlNodeKeys::WorldPosXAttribute, std::to_string(loc.x));
    attrs.Add(XmlNodeKeys::WorldPosYAttribute, std::to_string(loc.y));
    attrs.Add(XmlNodeKeys::WorldPosZAttribute, std::to_string(loc.z));
    if (base.GetBaseObjectScreenLocation().IsLocked()) {
        attrs.Add(XmlNodeKeys::LockedAttribute, "1");
    }
}

void BaseSerializingVisitor::AddBoxedScreenLocationAttributes(const BaseObject& base, AttrCollector& attrs) {
    glm::vec3 scale = base.GetBaseObjectScreenLocation().GetScaleMatrix();
    attrs.Add(XmlNodeKeys::ScaleXAttribute, std::to_string(scale.x));
    attrs.Add(XmlNodeKeys::ScaleYAttribute, std::to_string(scale.y));
    attrs.Add(XmlNodeKeys::ScaleZAttribute, std::to_string(scale.z));
    glm::vec3 rotate = base.GetBaseObjectScreenLocation().GetRotation();
    attrs.Add(XmlNodeKeys::RotateXAttribute, std::to_string(rotate.x));
    attrs.Add(XmlNodeKeys::RotateYAttribute, std::to_string(rotate.y));
    attrs.Add(XmlNodeKeys::RotateZAttribute, std::to_string(rotate.z));
}

void BaseSerializingVisitor::AddTwoPointScreenLocationAttributes(const BaseObject& base, AttrCollector& attrs) {
    const TwoPointScreenLocation& screenLoc = dynamic_cast<const TwoPointScreenLocation&>(base.GetBaseObjectScreenLocation());
    attrs.Add(XmlNodeKeys::X2Attribute, std::to_string(screenLoc.GetX2()));
    attrs.Add(XmlNodeKeys::Y2Attribute, std::to_string(screenLoc.GetY2()));
    attrs.Add(XmlNodeKeys::Z2Attribute, std::to_string(screenLoc.GetZ2()));
}

void BaseSerializingVisitor::AddThreePointScreenLocationAttributes(const BaseObject& base, AttrCollector& attrs) {
    AddTwoPointScreenLocationAttributes(base, attrs);
    glm::vec3 rotate = base.GetBaseObjectScreenLocation().GetRotation();
    attrs.Add(XmlNodeKeys::RotateXAttribute, std::to_string(rotate.x));
    const ThreePointScreenLocation& screenLoc = dynamic_cast<const ThreePointScreenLocation&>(base.GetBaseObjectScreenLocation());
    attrs.Add(XmlNodeKeys::AngleAttribute, std::to_string(screenLoc.GetAngle()));
    attrs.Add(XmlNodeKeys::ShearAttribute, std::to_string(screenLoc.GetYShear()));
    attrs.Add(XmlNodeKeys::HeightAttribute, std::to_string(screenLoc.GetMHeight()));
}

void BaseSerializingVisitor::AddPolyPointScreenLocationAttributes(const BaseObject& base, AttrCollector& attrs) {
    const PolyPointScreenLocation& screenLoc = dynamic_cast<const PolyPointScreenLocation&>(base.GetBaseObjectScreenLocation());
    glm::vec3 scale = base.GetBaseObjectScreenLocation().GetScaleMatrix();
    attrs.Add(XmlNodeKeys::ScaleXAttribute, std::to_string(scale.x));
    attrs.Add(XmlNodeKeys::ScaleYAttribute, std::to_string(scale.y));
    attrs.Add(XmlNodeKeys::ScaleZAttribute, std::to_string(scale.z));
    attrs.Add(XmlNodeKeys::NumPointsAttribute, std::to_string(screenLoc.GetNumPoints()));
    attrs.Add(XmlNodeKeys::PointDataAttribute, screenLoc.GetPointDataAsString());
    attrs.Add(XmlNodeKeys::cPointDataAttribute, screenLoc.GetCurveDataAsString());
}

void BaseSerializingVisitor::AddMultiPointScreenLocationAttributes(const BaseObject& base, AttrCollector& attrs) {
    const PolyPointScreenLocation& screenLoc = dynamic_cast<const PolyPointScreenLocation&>(base.GetBaseObjectScreenLocation());
    attrs.Add(XmlNodeKeys::NumPointsAttribute, std::to_string(screenLoc.GetNumPoints()));
    attrs.Add(XmlNodeKeys::PointDataAttribute, screenLoc.GetPointDataAsString());
}

// ---------------------------------------------------------------------------
// DMX attribute helpers
// ---------------------------------------------------------------------------

void BaseSerializingVisitor::AddColorAbilityRGBAttributes(const DmxColorAbilityRGB* colors, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::DmxRedChannelAttribute,   std::to_string(colors->GetRedChannel()));
    attrs.Add(XmlNodeKeys::DmxGreenChannelAttribute, std::to_string(colors->GetGreenChannel()));
    attrs.Add(XmlNodeKeys::DmxBlueChannelAttribute,  std::to_string(colors->GetBlueChannel()));
    attrs.Add(XmlNodeKeys::DmxWhiteChannelAttribute, std::to_string(colors->GetWhiteChannel()));
    if (colors->GetRedBrightness()   != 100) attrs.Add("DmxRedBrightness",   std::to_string(colors->GetRedBrightness()));
    if (colors->GetGreenBrightness() != 100) attrs.Add("DmxGreenBrightness", std::to_string(colors->GetGreenBrightness()));
    if (colors->GetBlueBrightness()  != 100) attrs.Add("DmxBlueBrightness",  std::to_string(colors->GetBlueBrightness()));
    if (colors->GetWhiteBrightness() != 100) attrs.Add("DmxWhiteBrightness", std::to_string(colors->GetWhiteBrightness()));
    if (colors->GetRedGamma()   != 1.0f) attrs.Add("DmxRedGamma",   FloatToString(colors->GetRedGamma()));
    if (colors->GetGreenGamma() != 1.0f) attrs.Add("DmxGreenGamma", FloatToString(colors->GetGreenGamma()));
    if (colors->GetBlueGamma()  != 1.0f) attrs.Add("DmxBlueGamma",  FloatToString(colors->GetBlueGamma()));
    if (colors->GetWhiteGamma() != 1.0f) attrs.Add("DmxWhiteGamma", FloatToString(colors->GetWhiteGamma()));
}

void BaseSerializingVisitor::AddColorWheelAttributes(const DmxColorAbilityWheel* colors, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::DmxColorWheelChannelAttribute, std::to_string(colors->GetWheelChannel()));
    attrs.Add(XmlNodeKeys::DmxDimmerChannelAttribute,     std::to_string(colors->GetDimmerChannel()));
    attrs.Add(XmlNodeKeys::DmxColorWheelDelayAttribute,   std::to_string(colors->GetWheelDelay()));
    std::vector<WheelColor> settings = colors->GetWheelColorSettings();
    int index = 0;
    for (const auto& it : settings) {
        attrs.Add(XmlNodeKeys::DmxColorWheelColorAttribute + std::to_string(index), (std::string)it.color);
        attrs.Add(XmlNodeKeys::DmxColorWheelDMXAttribute   + std::to_string(index), std::to_string(it.dmxValue));
        ++index;
    }
    namespace K = XmlNodeKeys;
    if (colors->IsSplit()) {
        attrs.Add(K::DmxColorWheelSplitAttribute, "1");
    }
    const auto& scrolls = colors->GetScrolls();
    for (size_t i = 0; i < scrolls.size(); ++i) {
        const std::string b = K::DmxColorWheelScrollPart + std::to_string(i);
        attrs.Add(b + K::DmxGoboMinSuffix, std::to_string(scrolls[i].dmx_min));
        attrs.Add(b + K::DmxGoboMaxSuffix, std::to_string(scrolls[i].dmx_max));
        attrs.Add(b + K::DmxGoboFromSuffix, FloatToString(scrolls[i].phys_from));
        attrs.Add(b + K::DmxGoboToSuffix, FloatToString(scrolls[i].phys_to));
    }
}

void BaseSerializingVisitor::AddColorAbilityCMYAttributes(const DmxColorAbilityCMY* colors, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::DmxCyanChannelAttribute,    std::to_string(colors->GetCyanChannel()));
    attrs.Add(XmlNodeKeys::DmxMagentaChannelAttribute, std::to_string(colors->GetMagentaChannel()));
    attrs.Add(XmlNodeKeys::DmxYellowChannelAttribute,  std::to_string(colors->GetYellowChannel()));
    attrs.Add(XmlNodeKeys::DmxWhiteChannelAttribute,   std::to_string(colors->GetWhiteChannel()));
}

void BaseSerializingVisitor::AddColorAbilityAttributes(const DmxColorAbility* color_ability, AttrCollector& attrs) {
    auto color_type = color_ability->GetColorType();
    attrs.Add(XmlNodeKeys::DmxColorTypeAttribute, std::to_string((int)color_type));
    if (color_type == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_RGBW) {
        const auto* rgb = dynamic_cast<const DmxColorAbilityRGB*>(color_ability);
        if (rgb != nullptr) AddColorAbilityRGBAttributes(rgb, attrs);
    } else if (color_type == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_WHEEL) {
        const auto* wheel = dynamic_cast<const DmxColorAbilityWheel*>(color_ability);
        if (wheel != nullptr) AddColorWheelAttributes(wheel, attrs);
    } else if (color_type == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_CMYW) {
        const auto* cmy = dynamic_cast<const DmxColorAbilityCMY*>(color_ability);
        if (cmy != nullptr) AddColorAbilityCMYAttributes(cmy, attrs);
    }
}

void BaseSerializingVisitor::AddBeamAbilityAttributes(const DmxBeamAbility* beam, AttrCollector& attrs) {
    attrs.Add("DmxBeamLength", std::to_string(beam->GetBeamLength()));
    attrs.Add("DmxBeamWidth",  std::to_string(beam->GetBeamWidth()));
    if (beam->SupportsOrient()) {
        attrs.Add("DmxBeamOrient", std::to_string(beam->GetBeamOrient()));
    }
    if (beam->SupportsYOffset()) {
        attrs.Add("DmxBeamYOffset", std::to_string(beam->GetBeamYOffset()));
    }
}

void BaseSerializingVisitor::AddPresetAbilityAttributes(const DmxPresetAbility* presets, AttrCollector& attrs) {
    auto const& settings = presets->GetPresetSettings();
    int index { 0 };
    for (auto const& it : settings) {
        attrs.Add(XmlNodeKeys::DmxPresetChannelAttribute + std::to_string(index), std::to_string(it.DMXChannel));
        attrs.Add(XmlNodeKeys::DmxPresetValueAttribute   + std::to_string(index), std::to_string(it.DMXValue));
        attrs.Add(XmlNodeKeys::DmxPresetDescAttribute    + std::to_string(index), it.Description);
        ++index;
    }
}

void BaseSerializingVisitor::AddShutterAbilityAttributes(const DmxShutterAbility* shutter, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::DmxShutterChannelAttribute, std::to_string(shutter->GetShutterChannel()));
    attrs.Add(XmlNodeKeys::DmxShutterOpenAttribute,    std::to_string(shutter->GetShutterThreshold()));
    attrs.Add(XmlNodeKeys::DmxShutterOnValueAttribute, std::to_string(shutter->GetShutterOnValue()));
    int index = 0;
    for (const auto& r : shutter->GetRanges()) {
        std::string i = std::to_string(index++);
        attrs.Add(XmlNodeKeys::DmxShutterRangeTypeAttribute + i, DmxShutterAbility::RangeTypeName((DmxShutterAbility::RangeType)r.type));
        attrs.Add(XmlNodeKeys::DmxShutterRangeMinAttribute + i, std::to_string(r.dmx_min));
        attrs.Add(XmlNodeKeys::DmxShutterRangeMaxAttribute + i, std::to_string(r.dmx_max));
        if (DmxShutterAbility::RangeTypeHasRate((DmxShutterAbility::RangeType)r.type)) {
            attrs.Add(XmlNodeKeys::DmxShutterRangeFromAttribute + i, FloatToString(r.phys_from));
            attrs.Add(XmlNodeKeys::DmxShutterRangeToAttribute + i, FloatToString(r.phys_to));
        }
    }
}

void BaseSerializingVisitor::AddOpticsAbilityAttributes(const DmxOpticsAbility* optics, AttrCollector& attrs) {
    for (int f = 0; f < DmxOpticsAbility::FEATURE_COUNT; ++f) {
        const auto feature = (DmxOpticsAbility::Feature)f;
        const DmxLinearChannel& c = optics->Get(feature);
        if (!c.IsSet()) {
            continue;
        }
        const std::string base = std::string("Dmx") + DmxOpticsAbility::FeatureName(feature);
        attrs.Add(base + XmlNodeKeys::DmxOpticsChannelSuffix, std::to_string(c.coarse));
        if (c.fine > 0) {
            attrs.Add(base + XmlNodeKeys::DmxOpticsFineChannelSuffix, std::to_string(c.fine));
        }
        attrs.Add(base + XmlNodeKeys::DmxOpticsDmxMinSuffix, std::to_string(c.dmx_min));
        attrs.Add(base + XmlNodeKeys::DmxOpticsDmxMaxSuffix, std::to_string(c.dmx_max));
        if (feature != DmxOpticsAbility::Feature::Focus) {
            attrs.Add(base + XmlNodeKeys::DmxOpticsFromSuffix, FloatToString(c.phys_from));
            attrs.Add(base + XmlNodeKeys::DmxOpticsToSuffix, FloatToString(c.phys_to));
        }
    }
    if (optics->Get(DmxOpticsAbility::Feature::Focus).IsSet()) {
        attrs.Add(XmlNodeKeys::DmxFocusSharpAttribute, FloatToString(optics->GetFocusSharp()));
    }
}

void BaseSerializingVisitor::AddGoboAbilityAttributes(const DmxGoboAbility* gobo, AttrCollector& attrs) {
    namespace K = XmlNodeKeys;
    for (int w = 0; w < DmxGoboAbility::WHEEL_COUNT; ++w) {
        const DmxGoboWheel& wheel = gobo->GetWheel(w);
        if (!wheel.IsSet() && wheel.slots.empty()) {
            continue;
        }
        const std::string p = DmxGoboAbility::AttrPrefix(w);
        attrs.Add(p + K::DmxGoboChannelSuffix, std::to_string(wheel.channel));
        for (size_t i = 0; i < wheel.slots.size(); ++i) {
            const auto& s = wheel.slots[i];
            const std::string b = p + K::DmxGoboSlotPart + std::to_string(i);
            attrs.Add(b + K::DmxGoboNameSuffix, s.name);
            attrs.Add(b + K::DmxGoboImageSuffix, DmxGoboImages::BuiltinName(s.image).empty() ? FilePathToWrite(s.image) : s.image);
            attrs.Add(b + K::DmxGoboMinSuffix, std::to_string(s.dmx_min));
            attrs.Add(b + K::DmxGoboMaxSuffix, std::to_string(s.dmx_max));
        }
        for (size_t i = 0; i < wheel.shakes.size(); ++i) {
            const auto& r = wheel.shakes[i];
            const std::string b = p + K::DmxGoboShakePart + std::to_string(i);
            attrs.Add(b + K::DmxGoboShakeSlotSuffix, std::to_string(r.index + 1));
            attrs.Add(b + K::DmxGoboMinSuffix, std::to_string(r.dmx_min));
            attrs.Add(b + K::DmxGoboMaxSuffix, std::to_string(r.dmx_max));
            attrs.Add(b + K::DmxGoboFromSuffix, FloatToString(r.phys_from));
            attrs.Add(b + K::DmxGoboToSuffix, FloatToString(r.phys_to));
        }
        if (wheel.rotation_channel > 0) {
            attrs.Add(p + K::DmxGoboRotationChannelSuffix, std::to_string(wheel.rotation_channel));
        }
        if (wheel.rotation_fine > 0) {
            attrs.Add(p + K::DmxGoboRotationFineSuffix, std::to_string(wheel.rotation_fine));
        }
        for (size_t i = 0; i < wheel.rotations.size(); ++i) {
            const auto& r = wheel.rotations[i];
            const std::string b = p + K::DmxGoboRotationPart + std::to_string(i);
            attrs.Add(b + K::DmxGoboTypeSuffix, DmxGoboAbility::RotationTypeName((DmxGoboWheel::RotationType)r.type));
            attrs.Add(b + K::DmxGoboMinSuffix, std::to_string(r.dmx_min));
            attrs.Add(b + K::DmxGoboMaxSuffix, std::to_string(r.dmx_max));
            if (r.type != (int)DmxGoboWheel::RotationType::Stop) {
                attrs.Add(b + K::DmxGoboFromSuffix, FloatToString(r.phys_from));
                attrs.Add(b + K::DmxGoboToSuffix, FloatToString(r.phys_to));
            }
        }
    }
}

void BaseSerializingVisitor::AddPrismAbilityAttributes(const DmxPrismAbility* prism_ability, AttrCollector& attrs) {
    namespace K = XmlNodeKeys;
    const DmxPrism& prism = prism_ability->Get();
    if (!prism.IsSet() && prism.slots.empty()) {
        return;
    }
    const std::string p = K::DmxPrismPrefix;
    attrs.Add(p + K::DmxGoboChannelSuffix, std::to_string(prism.channel));
    for (size_t i = 0; i < prism.slots.size(); ++i) {
        const auto& s = prism.slots[i];
        const std::string b = p + K::DmxGoboSlotPart + std::to_string(i);
        attrs.Add(b + K::DmxGoboNameSuffix, s.name);
        attrs.Add(b + K::DmxPrismFacetsSuffix, std::to_string(s.facets));
        if (s.linear) {
            attrs.Add(b + K::DmxPrismLinearSuffix, "1");
        }
        attrs.Add(b + K::DmxGoboMinSuffix, std::to_string(s.dmx_min));
        attrs.Add(b + K::DmxGoboMaxSuffix, std::to_string(s.dmx_max));
    }
    if (prism.rotation_channel > 0) {
        attrs.Add(p + K::DmxGoboRotationChannelSuffix, std::to_string(prism.rotation_channel));
    }
    if (prism.rotation_fine > 0) {
        attrs.Add(p + K::DmxGoboRotationFineSuffix, std::to_string(prism.rotation_fine));
    }
    for (size_t i = 0; i < prism.rotations.size(); ++i) {
        const auto& r = prism.rotations[i];
        const std::string b = p + K::DmxGoboRotationPart + std::to_string(i);
        attrs.Add(b + K::DmxGoboTypeSuffix, DmxRotationTypeName((DmxRotationType)r.type));
        attrs.Add(b + K::DmxGoboMinSuffix, std::to_string(r.dmx_min));
        attrs.Add(b + K::DmxGoboMaxSuffix, std::to_string(r.dmx_max));
        if (r.type != (int)DmxRotationType::Stop) {
            attrs.Add(b + K::DmxGoboFromSuffix, FloatToString(r.phys_from));
            attrs.Add(b + K::DmxGoboToSuffix, FloatToString(r.phys_to));
        }
    }
}

void BaseSerializingVisitor::AddDimmerAbilityAttributes(const DmxDimmerAbility* dimmer, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::MhDimmerChannelAttribute, std::to_string(dimmer->GetDimmerChannel()));
}

void BaseSerializingVisitor::AddDmxModelAttributes(const DmxModel& dmx_model, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::DmxChannelCountAttribute, std::to_string(dmx_model.GetDmxChannelCount()));
    if (dmx_model.HasBeamAbility()) {
        AddBeamAbilityAttributes(dmx_model.GetBeamAbility(), attrs);
    }
    if (dmx_model.HasPresetAbility()) {
        AddPresetAbilityAttributes(dmx_model.GetPresetAbility(), attrs);
    }
    if (dmx_model.HasColorAbility()) {
        AddColorAbilityAttributes(dmx_model.GetColorAbility(), attrs);
    }
    if (dmx_model.HasShutterAbility()) {
        AddShutterAbilityAttributes(dmx_model.GetShutterAbility(), attrs);
    }
    if (dmx_model.HasDimmerAbility()) {
        AddDimmerAbilityAttributes(dmx_model.GetDimmerAbility(), attrs);
    }
    if (dmx_model.HasOpticsAbility()) {
        AddOpticsAbilityAttributes(dmx_model.GetOpticsAbility(), attrs);
    }
    if (dmx_model.HasGoboAbility()) {
        AddGoboAbilityAttributes(dmx_model.GetGoboAbility(), attrs);
    }
    if (dmx_model.HasPrismAbility()) {
        AddPrismAbilityAttributes(dmx_model.GetPrismAbility(), attrs);
    }
    AddBoxedScreenLocationAttributes(dmx_model, attrs);
}

void BaseSerializingVisitor::AddDmxMovingHeadCommAttributes(const DmxMovingHeadComm& model, AttrCollector& attrs) {
    AddDmxModelAttributes(model, attrs);
    if (!model.HasColorAbility()) {
        // A record without a colour type loads as RGBW.
        attrs.Add(XmlNodeKeys::DmxColorTypeAttribute, std::to_string((int)DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_UNUSED));
    }
    attrs.Add(XmlNodeKeys::DmxFixtureAttribute, model.GetFixture());
    // NOTE: Motor child elements are NOT written here. The calling Visit method
    // must write them via WriteDmxMotorElement after calling WriteOpenTag.
}

// ---------------------------------------------------------------------------
// Child-element writers
// ---------------------------------------------------------------------------

void BaseSerializingVisitor::WriteDmxMotorElement(const DmxMotor* motor) {
    AttrCollector attrs;
    attrs.Add(XmlNodeKeys::ChannelCoarseAttribute, std::to_string(motor->GetChannelCoarse()));
    attrs.Add(XmlNodeKeys::ChannelFineAttribute,   std::to_string(motor->GetChannelFine()));
    attrs.Add(XmlNodeKeys::MinLimitAttribute,      std::to_string(motor->GetMinLimit()));
    attrs.Add(XmlNodeKeys::MaxLimitAttribute,      std::to_string(motor->GetMaxLimit()));
    attrs.Add(XmlNodeKeys::RangeOfMotionAttribute, std::to_string(motor->GetRangeOfMotion()));
    attrs.Add(XmlNodeKeys::OrientZeroAttribute,    std::to_string(motor->GetOrientZero()));
    attrs.Add(XmlNodeKeys::OrientHomeAttribute,    std::to_string(motor->GetOrientHome()));
    attrs.Add(XmlNodeKeys::SlewLimitAttribute,     std::to_string(motor->GetSlewLimit()));
    attrs.Add(XmlNodeKeys::SpeedChannelAttribute,  std::to_string(motor->GetSpeedChannel()));
    attrs.Add(XmlNodeKeys::ReverseAttribute,       std::to_string(motor->GetReverse()));
    attrs.Add(XmlNodeKeys::UpsideDownAttribute,    std::to_string(motor->GetUpsideDown()));
    WriteOpenTag(motor->GetName(), attrs, true);
}

void BaseSerializingVisitor::WriteMeshElement(const Mesh* mesh) {
    AttrCollector attrs;
    attrs.Add(XmlNodeKeys::ObjFileAttribute,    FilePathToWrite(mesh->GetObjFile()));
    attrs.Add(XmlNodeKeys::MeshOnlyAttribute,   std::to_string(mesh->GetMeshOnly()));
    attrs.Add(XmlNodeKeys::BrightnessAttribute, std::to_string(mesh->GetBrightness()));
    attrs.Add(XmlNodeKeys::WidthAttribute,      std::to_string(mesh->GetWidth()));
    attrs.Add(XmlNodeKeys::HeightAttribute,     std::to_string(mesh->GetHeight()));
    attrs.Add(XmlNodeKeys::DepthAttribute,      std::to_string(mesh->GetDepth()));
    attrs.Add(XmlNodeKeys::ScaleXAttribute,     std::to_string(mesh->GetScaleX()));
    attrs.Add(XmlNodeKeys::ScaleYAttribute,     std::to_string(mesh->GetScaleY()));
    attrs.Add(XmlNodeKeys::ScaleZAttribute,     std::to_string(mesh->GetScaleZ()));
    attrs.Add(XmlNodeKeys::RotateXAttribute,    std::to_string(mesh->GetRotateX()));
    attrs.Add(XmlNodeKeys::RotateYAttribute,    std::to_string(mesh->GetRotateY()));
    attrs.Add(XmlNodeKeys::RotateZAttribute,    std::to_string(mesh->GetRotateZ()));
    attrs.Add(XmlNodeKeys::OffsetXAttribute,    std::to_string(mesh->GetOffsetX()));
    attrs.Add(XmlNodeKeys::OffsetYAttribute,    std::to_string(mesh->GetOffsetY()));
    attrs.Add(XmlNodeKeys::OffsetZAttribute,    std::to_string(mesh->GetOffsetZ()));
    WriteOpenTag(mesh->GetName(), attrs, true);
}

void BaseSerializingVisitor::WriteServoElement(const Servo* servo) {
    if (servo == nullptr) {
        return;
    }
    AttrCollector attrs;
    attrs.Add("Channel",             std::to_string(servo->GetChannel()));
    attrs.Add("MinLimit",            std::to_string(servo->GetMinLimit()));
    attrs.Add("MaxLimit",            std::to_string(servo->GetMaxLimit()));
    attrs.Add("RangeOfMotion",       std::to_string(servo->GetRangeOfMotion()));
    attrs.Add("PivotOffsetX",        std::to_string(servo->GetScaledPivotOffsetX()));
    attrs.Add("PivotOffsetY",        std::to_string(servo->GetScaledPivotOffsetY()));
    attrs.Add("PivotOffsetZ",        std::to_string(servo->GetScaledPivotOffsetZ()));
    attrs.Add("ServoStyle",          servo->GetStyle());
    attrs.Add("ControllerMin",       std::to_string(servo->GetControllerMin()));
    attrs.Add("ControllerMax",       std::to_string(servo->GetControllerMax()));
    attrs.Add("ControllerReverse",   servo->GetControllerReverse() ? "1" : "0");
    attrs.Add("ControllerZeroBehavior", servo->GetControllerZero());
    attrs.Add("ControllerDataType",  servo->GetControllerDataType());
    if (servo->GetDrive() != Servo::Drive::Proportional) {
        attrs.Add("Drive",               Servo::DriveToString(servo->GetDrive()));
        attrs.Add("ExtendTime",          std::to_string(servo->GetExtendMs()));
        attrs.Add("RetractTime",         std::to_string(servo->GetRetractMs()));
    }
    if (servo->GetRetractChannel() > 0) {
        attrs.Add("RetractChannel",      std::to_string(servo->GetRetractChannel()));
    }
    if (servo->GetTravelMs() > 0) {
        attrs.Add("TravelTime",          std::to_string(servo->GetTravelMs()));
    }
    if (!servo->GetAirSupply().empty()) {
        attrs.Add("AirSupply",           servo->GetAirSupply());
    }
    if (servo->GetAirMax() > 0) {
        attrs.Add("AirMax",              std::to_string(servo->GetAirMax()));
    }
    WriteOpenTag(servo->GetName(), attrs, true);
}

void BaseSerializingVisitor::WriteDmxImageElement(const DmxImage* img) {
    AttrCollector attrs;
    attrs.Add(XmlNodeKeys::ImageAttribute,   FilePathToWrite(img->GetImageFile()));
    attrs.Add(XmlNodeKeys::ScaleXAttribute,  std::to_string(img->GetScaleX()));
    attrs.Add(XmlNodeKeys::ScaleYAttribute,  std::to_string(img->GetScaleY()));
    attrs.Add(XmlNodeKeys::ScaleZAttribute,  std::to_string(img->GetScaleZ()));
    attrs.Add(XmlNodeKeys::RotateXAttribute, std::to_string(img->GetRotateX()));
    attrs.Add(XmlNodeKeys::RotateYAttribute, std::to_string(img->GetRotateY()));
    attrs.Add(XmlNodeKeys::RotateZAttribute, std::to_string(img->GetRotateZ()));
    attrs.Add(XmlNodeKeys::OffsetXAttribute, std::to_string(img->GetOffsetX() * img->OFFSET_SCALE));
    attrs.Add(XmlNodeKeys::OffsetYAttribute, std::to_string(img->GetOffsetY() * img->OFFSET_SCALE));
    attrs.Add(XmlNodeKeys::OffsetZAttribute, std::to_string(img->GetOffsetZ() * img->OFFSET_SCALE));
    WriteOpenTag(img->GetName(), attrs, true);
}

void BaseSerializingVisitor::WriteFacesAndStates(const Model* m) {
    FaceStateData faces = m->GetFaceInfo();
    for (const auto& f : faces) {
        AttrCollector attrs;
        attrs.Add(XmlNodeKeys::StateNameAttribute, f.first);
        auto type = f.second.find(XmlNodeKeys::StateTypeAttribute);
        const bool matrix = type != f.second.end() && type->second == XmlNodeKeys::MatrixType;
        for (const auto& f2 : f.second) {
            if (f2.first.empty()) continue;
            // a matrix face's Mouth/Eyes entries name image files
            const bool image = matrix && (f2.first.rfind("Mouth", 0) == 0 || f2.first.rfind("Eyes", 0) == 0);
            attrs.Add(f2.first, image && forExport && !f2.second.empty() ? FilePathToWrite(f2.second) : f2.second);
        }
        SortAttributes(attrs);
        WriteOpenTag(XmlNodeKeys::FaceNodeName, attrs, true);
    }

    FaceStateData states = m->GetStateInfo();
    for (const auto& s : states) {
        AttrCollector attrs;
        attrs.Add(XmlNodeKeys::StateNameAttribute, s.first);
        for (const auto& s2 : s.second) {
            if (!s2.first.empty()) attrs.Add(s2.first, s2.second);
        }
        SortAttributes(attrs);
        WriteOpenTag(XmlNodeKeys::StateNodeName, attrs, true);
    }
}

void BaseSerializingVisitor::WriteAliases(const std::list<std::string>& aliases) {
    if (aliases.empty()) return;
    AttrCollector hdrAttrs;
    WriteOpenTag(XmlNodeKeys::AliasesAttribute, hdrAttrs, false);
    for (const auto& a : aliases) {
        AttrCollector attrs;
        attrs.Add(XmlNodeKeys::NameAttribute, a);
        WriteOpenTag(XmlNodeKeys::AliasNodeName, attrs, true);
    }
    WriteCloseTag();
}

void BaseSerializingVisitor::WriteDimmingCurve(const Model* m) {
    std::map<std::string, std::map<std::string, std::string>> dcInfo = m->GetDimmingInfo();
    if (dcInfo.empty()) return;

    AttrCollector hdrAttrs;
    WriteOpenTag(XmlNodeKeys::DimmingNodeName, hdrAttrs, false);
    for (const auto& d1 : dcInfo) {
        AttrCollector attrs;
        for (const auto& d2 : d1.second) {
            attrs.Add(d2.first, d2.first == "filename" ? FilePathToWrite(d2.second) : d2.second);
        }
        WriteOpenTag(d1.first, attrs, true);
    }
    WriteCloseTag();
}

void BaseSerializingVisitor::WriteSubmodels(const Model* m) {
    const std::vector<Model*>& submodelList = m->GetSubModels();
    for (Model* s : submodelList) {
        const SubModel* submodel = dynamic_cast<const SubModel*>(s);
        if (submodel == nullptr) continue;
        AttrCollector attrs;
        attrs.Add(XmlNodeKeys::NameAttribute,        s->GetName());
        attrs.Add(XmlNodeKeys::LayoutAttribute,      submodel->GetSubModelLayout());
        attrs.Add(XmlNodeKeys::SMTypeAttribute,      submodel->GetSubModelType());
        attrs.Add(XmlNodeKeys::BufferStyleAttribute, submodel->GetSubModelBufferStyle());
        AddObjectId(s->GetObjectId(), attrs);
        if (submodel->IsRanges()) {
            for (int x = 0; x < submodel->GetNumRanges(); ++x) {
                attrs.Add("line" + std::to_string(x), std::string(submodel->GetRange(x)));
            }
        } else {
            attrs.Add("subBuffer", std::string(submodel->GetSubModelLines()));
        }
        SortAttributes(attrs);

        const auto& subAliases = s->GetAliases();
        if (subAliases.empty()) {
            WriteOpenTag(XmlNodeKeys::SubModelNodeName, attrs, true);
        } else {
            WriteOpenTag(XmlNodeKeys::SubModelNodeName, attrs, false);
            WriteAliases(subAliases);
            WriteCloseTag();
        }
    }
}

void BaseSerializingVisitor::WriteControllerConnectionElement(const Model* m) {
    auto const& cc = m->GetConstCtrlConn();
    int p = cc.GetCtrlPort();
    if (p == 0) return;
    Visit(cc);
}

void BaseSerializingVisitor::WriteOtherElements(const Model* m) {
    WriteFacesAndStates(m);
    WriteControllerConnectionElement(m);
    WriteDimmingCurve(m);
    WriteAliases(m->GetAliases());
    WriteSubmodels(m);
    WriteEmbeddedFiles();
}

void BaseSerializingVisitor::WriteDimensionsElement(const Model& model) {
    auto ruler = RulerObject::GetRuler();
    if (ruler == nullptr) return;

    std::string u = "mm";
    switch (ruler->GetUnits()) {
    case RULER_UNITS_INCHES: u = "i";  break;
    case RULER_UNITS_FEET:   u = "f";  break;
    case RULER_UNITS_YARDS:  u = "y";  break;
    case RULER_UNITS_MM:     u = "mm"; break;
    case RULER_UNITS_CM:     u = "cm"; break;
    case RULER_UNITS_M:      u = "m";  break;
    }
    float height = (model.GetDisplayAs() == DisplayAsType::Icicles)
        ? model.GetModelScreenLocation().GetRestorableMHeight()
        : model.GetModelScreenLocation().GetRealHeight();
    AttrCollector attrs;
    attrs.Add(XmlNodeKeys::DimUnitsAttribute,  u);
    attrs.Add(XmlNodeKeys::DimWidthAttribute,  FloatToString(model.GetModelScreenLocation().GetRealWidth()));
    attrs.Add(XmlNodeKeys::DimHeightAttribute, FloatToString(height));
    attrs.Add(XmlNodeKeys::DimDepthAttribute,  FloatToString(model.GetModelScreenLocation().GetRealDepth()));
    WriteOpenTag(XmlNodeKeys::DimNodeName, attrs, true);
}

void BaseSerializingVisitor::Visit(const ControllerConnection& cc) {
    AttrCollector attrs;
    attrs.Add(XmlNodeKeys::PortAttribute,     std::to_string(cc.GetCtrlPort()));
    attrs.Add(XmlNodeKeys::ProtocolAttribute, cc.GetProtocol());
    if (cc.IsSerialProtocol()) {
        attrs.Add(XmlNodeKeys::ChannelAttribute,       std::to_string(cc.GetDMXChannel()));
        attrs.Add(XmlNodeKeys::ProtocolSpeedAttribute, std::to_string(cc.GetProtocolSpeed()));
        if (cc.GetLORPortPixels() != 170) {
            attrs.Add(XmlNodeKeys::LORPortPixelsAttribute, std::to_string(cc.GetLORPortPixels()));
        }
    }
    if (cc.GetSmartRemote() && cc.IsPropertySet(CtrlProps::USE_SMART_REMOTE)) {
        attrs.Add(XmlNodeKeys::SmartRemoteAttribute,     std::to_string(cc.GetSmartRemote()));
        attrs.Add(XmlNodeKeys::SRMaxCascadeAttribute,    std::to_string(cc.GetSRMaxCascade()));
        attrs.Add(XmlNodeKeys::SRCascadeOnPortAttribute, cc.GetSRCascadeOnPort() ? "TRUE" : "FALSE");
        attrs.Add(XmlNodeKeys::SmartRemoteTypeAttribute, cc.GetSmartRemoteType());
        if (cc.IsPropertySet(CtrlProps::TS_ACTIVE))
            attrs.Add(XmlNodeKeys::SmartRemoteTsAttribute, std::to_string(cc.GetSmartTs()));
    }
    if (cc.IsPropertySet(CtrlProps::START_NULLS_ACTIVE))
        attrs.Add(XmlNodeKeys::StartNullAttribute, std::to_string(cc.GetStartNulls()));
    if (cc.IsPropertySet(CtrlProps::END_NULLS_ACTIVE))
        attrs.Add(XmlNodeKeys::EndNullAttribute, std::to_string(cc.GetEndNulls()));
    if (cc.IsPropertySet(CtrlProps::BRIGHTNESS_ACTIVE))
        attrs.Add(XmlNodeKeys::BrightnessAttribute, std::to_string(cc.GetBrightness()));
    if (cc.IsPropertySet(CtrlProps::GAMMA_ACTIVE))
        attrs.Add(XmlNodeKeys::GammaAttribute, FloatToString(cc.GetGamma()));
    if (cc.IsPropertySet(CtrlProps::COLOR_ORDER_ACTIVE))
        attrs.Add(XmlNodeKeys::ColorOrderAttribute, cc.GetColorOrder());
    if (cc.IsPropertySet(CtrlProps::REVERSE_ACTIVE))
        attrs.Add(XmlNodeKeys::ReverseAttribute, std::to_string(cc.GetReverse()));
    if (cc.IsPropertySet(CtrlProps::GROUP_COUNT_ACTIVE))
        attrs.Add(XmlNodeKeys::GroupCountAttribute, std::to_string(cc.GetGroupCount()));
    if (cc.IsPropertySet(CtrlProps::ZIG_ZAG_ACTIVE))
        attrs.Add(XmlNodeKeys::ZigZagAttribute, std::to_string(cc.GetZigZag()));

    WriteOpenTag(XmlNodeKeys::CtrlConnectionName, attrs, true);
}

// ---------------------------------------------------------------------------
// Common visit preambles
// ---------------------------------------------------------------------------

void BaseSerializingVisitor::CommonVisitSteps(const Model& model, AttrCollector& attrs) {
    AddBaseObjectAttributes(model, attrs);
    AddCommonModelAttributes(model, attrs);
    AddModelScreenLocationAttributes(model, attrs);
    AddSuperStrings(model, attrs);
}

void BaseSerializingVisitor::CommonObjectVisitSteps(const ViewObject& object, AttrCollector& attrs) {
    AddBaseObjectAttributes(object, attrs);
    AddModelScreenLocationAttributes(object, attrs);
}

// ---------------------------------------------------------------------------
// Model Visit() implementations
// ---------------------------------------------------------------------------

void BaseSerializingVisitor::Visit(const ArchesModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumArchesAttribute, std::to_string(model.GetNumArches()));
    attrs.Add(XmlNodeKeys::NodesPerArchAttribute, std::to_string(model.GetNodesPerArch()));
    attrs.Add(XmlNodeKeys::LightsPerNodeAttribute, std::to_string(model.GetLightsPerNode()));
    AddThreePointScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::ZigZagAttribute, model.GetZigZag() ? "true" : "false");
    attrs.Add(XmlNodeKeys::HollowAttribute, std::to_string(model.GetHollow()));
    if (model.GetGap()) {
        attrs.Add(XmlNodeKeys::GapAttribute, std::to_string(model.GetGap()));
    }
    attrs.Add(XmlNodeKeys::ArcAttribute, std::to_string(model.GetArc()));
    attrs.Add(XmlNodeKeys::LayerSizesAttribute, model.SerialiseLayerSizes());
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const CandyCaneModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumCanesAttribute, std::to_string(model.GetNumCanes()));
    attrs.Add(XmlNodeKeys::NodesPerCaneAttribute, std::to_string(model.GetNodesPerCane()));
    attrs.Add(XmlNodeKeys::LightsPerNodeAttribute, std::to_string(model.GetLightsPerNode()));
    AddThreePointScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::CCHeightAttribute,       std::to_string(model.GetCandyCaneHeight()));
    attrs.Add(XmlNodeKeys::CCReverseAttribute,      model.IsReverse() ? "true" : "false");
    attrs.Add(XmlNodeKeys::CCSticksAttribute,       model.IsSticks() ? "true" : "false");
    attrs.Add(XmlNodeKeys::AlternateNodesAttribute, model.HasAlternateNodes() ? "true" : "false");
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const CircleModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumCircleStrings()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetNodesPerString()));
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::CenterPercentAttribute, std::to_string(model.GetCenterPercent()));
    attrs.Add(XmlNodeKeys::InsideOutAttribute,  model.IsInsideOut() ? "1" : "0");
    attrs.Add(XmlNodeKeys::LayerSizesAttribute, model.SerialiseLayerSizes());
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const ChannelBlockModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumChannelsAttribute, std::to_string(model.GetNumChannels()));
    AddTwoPointScreenLocationAttributes(model, attrs);
    std::vector<std::string> cp = model.GetChannelColors();
    for (auto i = 0; i < (int)cp.size(); i++) {
        attrs.Add(XmlNodeKeys::ChannelColorAttribute + std::to_string(i + 1), cp[i]);
    }
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const CubeModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::CubeWidthAttribute, std::to_string(model.GetCubeWidth()));
    attrs.Add(XmlNodeKeys::CubeHeightAttribute, std::to_string(model.GetCubeHeight()));
    attrs.Add(XmlNodeKeys::CubeDepthAttribute, std::to_string(model.GetCubeDepth()));
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::StyleAttribute,          model.GetCubeStyle());
    attrs.Add(XmlNodeKeys::CubeStartAttribute,      model.GetCubeStart());
    attrs.Add(XmlNodeKeys::CubeStringsAttribute,    std::to_string(model.GetCubeStrings()));
    attrs.Add(XmlNodeKeys::StrandPerLineAttribute,  model.GetStrandStyle());
    attrs.Add(XmlNodeKeys::StrandPerLayerAttribute, model.IsStrandPerLayer() ? "TRUE" : "FALSE");
    attrs.Add(XmlNodeKeys::CubeShapeAttribute,     std::to_string(model.GetCubeShape()));
    attrs.Add(XmlNodeKeys::CubeHollowAttribute,    std::to_string(model.GetHollowPct()));
    attrs.Add(XmlNodeKeys::CubeRowOffsetAttribute, std::to_string(model.GetRowOffset()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const CustomModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::CustomWidthAttribute, std::to_string(model.GetCustomWidth()));
    attrs.Add(XmlNodeKeys::CustomHeightAttribute, std::to_string(model.GetCustomHeight()));
    AddBoxedScreenLocationAttributes(model, attrs);
    int depth = model.GetCustomDepth();
    attrs.Add(XmlNodeKeys::CMDepthAttribute, std::to_string(depth));
    std::string custom_data = model.GetCompressedData();
    if (custom_data == xlEMPTY_STRING) {
        custom_data = model.GetCustomData();
        attrs.Add(XmlNodeKeys::CustomModelAttribute, custom_data);
    } else {
        attrs.Add(XmlNodeKeys::CustomModelCmpAttribute, custom_data);
    }
    if (!model.GetCustomBackground().empty()) {
        attrs.Add(XmlNodeKeys::BkgImageAttribute,     FilePathToWrite(model.GetCustomBackground()));
        attrs.Add(XmlNodeKeys::BkgLightnessAttribute, std::to_string(model.GetCustomLightness()));
        attrs.Add(XmlNodeKeys::BkgScaleAttribute,      std::to_string(model.GetCustomBkgScale()));
        attrs.Add(XmlNodeKeys::BkgBrightnessAttribute, std::to_string(model.GetCustomBkgBrightness()));
        attrs.Add(XmlNodeKeys::BkgTransparencyAttribute, std::to_string(model.GetCustomBkgTransparency()));
    }
    if (model.HasIndivStartNodes()) {
        int cnt = model.GetIndivStartNodesCount();
        attrs.Add(XmlNodeKeys::CustomStringsAttribute, std::to_string(cnt));
        for (int x = 0; x < cnt; ++x) {
            attrs.Add(std::string(model.StartNodeAttrName(x)), std::to_string(model.GetIndivStartNode(x)));
        }
    }
    if (forExport && RulerObject::GetRuler() != nullptr) {
        float widthmm  = RulerObject::GetRuler()->Convert(RulerObject::GetRuler()->GetUnits(), "mm", RulerObject::GetRuler()->Measure(model.GetModelScreenLocation().GetMWidth()));
        float heightmm = RulerObject::GetRuler()->Convert(RulerObject::GetRuler()->GetUnits(), "mm", RulerObject::GetRuler()->Measure(model.GetModelScreenLocation().GetMHeight()));
        float depthmm  = RulerObject::GetRuler()->Convert(RulerObject::GetRuler()->GetUnits(), "mm", RulerObject::GetRuler()->Measure(model.GetModelScreenLocation().GetMDepth()));
        if (widthmm > 0)               attrs.Add("widthmm",  std::to_string((int)widthmm));
        if (heightmm > 0)              attrs.Add("heightmm", std::to_string((int)heightmm));
        if (depth != 1 && depthmm > 0) attrs.Add("depthmm",  std::to_string((int)depthmm));
    }
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const IciclesModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumIcicleStrings()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetLightsPerString()));
    AddThreePointScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::AlternateNodesAttribute, model.HasAlternateNodes() ? "true" : "false");
    attrs.Add(XmlNodeKeys::DropPatternAttribute,    model.GetDropPattern());
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const ImageModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::ImageAttribute,         FilePathToWrite(model.GetImageFile()));
    attrs.Add(XmlNodeKeys::WhiteAsAlphaAttribute,  model.IsWhiteAsAlpha() ? "True" : "False");
    attrs.Add(XmlNodeKeys::OffBrightnessAttribute, std::to_string(model.GetOffBrightness()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const LabelModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::LabelTextAttribute,      model.GetLabelText());
    attrs.Add(XmlNodeKeys::LabelFontSizeAttribute,  std::to_string(model.GetLabelFontSize()));
    attrs.Add(XmlNodeKeys::LabelTextColorAttribute, (std::string)model.GetLabelTextColor());
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const MatrixModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumMatrixStrings()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetNodesPerString()));
    attrs.Add(XmlNodeKeys::StrandsPerStringAttribute, std::to_string(model.GetStrandsPerString()));
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::VertMatrixAttribute,    model.isVerticalMatrix() ? "true" : "false");
    attrs.Add(XmlNodeKeys::LowDefinitionAttribute, std::to_string(model.GetLowDefFactor()));
    attrs.Add(XmlNodeKeys::AlternateNodesAttribute,model.HasAlternateNodes() ? "true" : "false");
    attrs.Add(XmlNodeKeys::NoZigZagAttribute,      model.IsNoZigZag() ? "true" : "false");
    if (model.UsesStartNodes()) {
        attrs.Add(XmlNodeKeys::MatrixStrandsAttribute, std::to_string(model.GetMatrixStrands()));
        attrs.Add(XmlNodeKeys::MatrixStrandPixelsAttribute, std::to_string(model.GetMatrixStrandPixels()));
        for (int x = 0; x < model.GetIndivStartNodesCount(); ++x) {
            attrs.Add(model.StartNodeAttrName(x), std::to_string(model.GetIndivStartNode(x)));
        }
    }
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const ModelGroup& model) {
    AttrCollector attrs;
    AddBaseObjectAttributes(model, attrs);
    attrs.Add("GridSize",      std::to_string(model.GetGridSize()));
    attrs.Add("layout",        model.GetLayout());
    attrs.Add("DefaultCamera", model.GetDefaultCamera());

    // Whole offsets keep their integer form; %.6g would switch large ones to an exponent.
    auto offsetString = [](float o) {
        float whole = std::trunc(o);
        return (o == whole && std::abs(o) < 2e9f) ? std::to_string(static_cast<long>(whole)) : FloatToString(o);
    };
    float xOffset = model.GetXCentreOffset();
    float yOffset = model.GetYCentreOffset();
    if (xOffset != 0) attrs.Add("XCentreOffset", offsetString(xOffset));
    if (yOffset != 0) attrs.Add("YCentreOffset", offsetString(yOffset));

    std::string modelsStr;
    const auto& modelNames = model.ModelNames();
    for (size_t i = 0; i < modelNames.size(); ++i) {
        if (i > 0) modelsStr += ",";
        modelsStr += modelNames[i];
    }
    attrs.Add("models", modelsStr);

    if (model.GetCentreDefined()) {
        attrs.Add("centreDefined", "1");
        attrs.Add("centrex",       std::to_string(model.GetCentreX()));
        attrs.Add("centrey",       std::to_string(model.GetCentreY()));
        attrs.Add("centreMinx",    std::to_string(model.GetCentreMinx()));
        attrs.Add("centreMiny",    std::to_string(model.GetCentreMiny()));
        attrs.Add("centreMaxx",    std::to_string(model.GetCentreMaxx()));
        attrs.Add("centreMaxy",    std::to_string(model.GetCentreMaxy()));
    }
    if (!model.GetTagColourAsString().empty() && model.GetTagColourAsString() != "#000000") {
        attrs.Add(XmlNodeKeys::TagColourAttribute, model.GetTagColourAsString());
    }

    SortAttributes(attrs);
    WriteOpenTag("modelGroup", attrs, false);
    WriteAliases(model.GetAliases());
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const MultiPointModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddMultiPointScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::MultiStringsAttribute, std::to_string(model.GetNumStrings()));
    attrs.Add(XmlNodeKeys::ModelHeightAttribute,  std::to_string(model.GetModelHeight()));
    // the start nodes decide which points each string takes
    if (model.HasIndivStartNodes()) {
        std::vector<int> nodeSize = model.GetNodeSizes();
        for (int i = 0; i < (int)nodeSize.size(); i++) {
            attrs.Add(model.StartNodeAttrName(i), std::to_string(nodeSize[i]));
        }
    }
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const SingleLineModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumLines()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetNodesPerString()));
    attrs.Add(XmlNodeKeys::LightsPerNodeAttribute, std::to_string(model.GetLightsPerNode()));
    AddTwoPointScreenLocationAttributes(model, attrs);
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const PolyLineModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::LightsPerNodeAttribute, std::to_string(model.GetLightsPerNode()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetTotalLightCount()));
    AddPolyPointScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::PolyStringsAttribute,    std::to_string(model.GetNumStrings()));
    attrs.Add(XmlNodeKeys::AlternateNodesAttribute, model.HasAlternateNodes() ? "true" : "false");
    attrs.Add(XmlNodeKeys::DropPatternAttribute,    model.GetDropPattern());
    std::vector<int> nodeSize = model.GetNodeSizes();
    for (auto i = 0; i < (int)nodeSize.size(); i++) {
        attrs.Add(std::string(model.StartNodeAttrName(i)), std::to_string(nodeSize[i]));
    }
    if (!model.GetAutoDistribute()) {
        std::vector<int> segSize = model.GetSegmentsSizes();
        for (auto i = 0; i < (int)segSize.size(); i++) {
            attrs.Add(std::string(model.SegAttrName(i)), std::to_string(segSize[i]));
        }
    }
    std::vector<std::string> cSize = model.GetCorners();
    for (auto i = 0; i < (int)cSize.size(); i++) {
        attrs.Add(std::string(model.CornerAttrName(i)), cSize[i]);
    }
    attrs.Add(XmlNodeKeys::SegsExpandedAttribute, model.AreSegsExpanded() ? "TRUE" : "FALSE");
    attrs.Add(XmlNodeKeys::ModelHeightAttribute,  std::to_string(model.GetModelHeight()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const SphereModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumMatrixStrings()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetNodesPerString()));
    attrs.Add(XmlNodeKeys::StrandsPerStringAttribute, std::to_string(model.GetStrandsPerString()));
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::DegreesAttribute,        std::to_string(model.GetSphereDegrees()));
    attrs.Add(XmlNodeKeys::StartLatAttribute,       std::to_string(model.GetStartLatitude()));
    attrs.Add(XmlNodeKeys::EndLatAttribute,         std::to_string(model.GetEndLatitude()));
    attrs.Add(XmlNodeKeys::LowDefinitionAttribute,  std::to_string(model.GetLowDefFactor()));
    attrs.Add(XmlNodeKeys::AlternateNodesAttribute, model.HasAlternateNodes() ? "true" : "false");
    attrs.Add(XmlNodeKeys::NoZigZagAttribute,       model.IsNoZigZag() ? "true" : "false");
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const SpinnerModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumSpinnerStrings()));
    attrs.Add(XmlNodeKeys::NodesPerArmAttribute, std::to_string(model.GetNodesPerArm()));
    attrs.Add(XmlNodeKeys::ArmsPerStringAttribute, std::to_string(model.GetArmsPerString()));
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::AlternateAttribute,  model.HasAlternateNodes() ? "true" : "false");
    attrs.Add(XmlNodeKeys::ZigZagAttribute,     model.HasZigZag() ? "true" : "false");
    attrs.Add(XmlNodeKeys::HollowAttribute,     std::to_string(model.GetHollowPercent()));
    attrs.Add(XmlNodeKeys::ArcAttribute,        std::to_string(model.GetArcAngle()));
    attrs.Add(XmlNodeKeys::StartAngleAttribute, std::to_string(model.GetStartAngle()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const StarModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumStarStrings()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetNodesPerString()));
    attrs.Add(XmlNodeKeys::StarPointsAttribute, std::to_string(model.GetStarPoints()));
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::LayerSizesAttribute,        model.SerialiseLayerSizes());
    attrs.Add(XmlNodeKeys::StarStartLocationAttribute, model.GetStartLocation());
    attrs.Add(XmlNodeKeys::StarRatioAttribute,         std::to_string(model.GetStarRatio()));
    attrs.Add(XmlNodeKeys::StarCenterPercentAttribute, std::to_string(model.GetInnerPercent()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const TreeModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumMatrixStrings()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetNodesPerString()));
    attrs.Add(XmlNodeKeys::StrandsPerStringAttribute, std::to_string(model.GetStrandsPerString()));
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::AlternateNodesAttribute,      model.HasAlternateNodes() ? "true" : "false");
    attrs.Add(XmlNodeKeys::NoZigZagAttribute,            model.IsNoZigZag() ? "true" : "false");
    attrs.Add(XmlNodeKeys::StrandDirAttribute,           model.isVerticalMatrix() ? "Vertical" : "Horizontal");
    attrs.Add(XmlNodeKeys::exportFirstStrandAttribute,   std::to_string(model.GetFirstStrand() + 1));
    attrs.Add(XmlNodeKeys::TreeBottomTopRatioAttribute,  std::to_string(model.GetBottomTopRatio()));
    attrs.Add(XmlNodeKeys::TreePerspectiveAttribute,     std::to_string(model.GetTreePerspective()));
    attrs.Add(XmlNodeKeys::TreeSpiralRotationsAttribute, std::to_string(model.GetSpiralRotations()));
    attrs.Add(XmlNodeKeys::TreeRotationAttribute,        std::to_string(model.GetTreeRotation()));
    attrs.Add(XmlNodeKeys::TreeTypeAttribute,            std::to_string(model.GetTreeType()));
    attrs.Add(XmlNodeKeys::TreeDegreesAttribute,         std::to_string(model.GetTreeDegrees()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const WindowFrameModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::TopNodesAttribute, std::to_string(model.GetTopNodes()));
    attrs.Add(XmlNodeKeys::SideNodesAttribute, std::to_string(model.GetSideNodes()));
    attrs.Add(XmlNodeKeys::BottomNodesAttribute, std::to_string(model.GetBottomNodes()));
    AddBoxedScreenLocationAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::RotationAttribute, model.GetRotation() ? "Counter Clockwise" : "Clockwise");
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const WreathModel& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    attrs.Add(XmlNodeKeys::NumStringsAttribute, std::to_string(model.GetNumWreathStrings()));
    attrs.Add(XmlNodeKeys::NodesPerStringAttribute, std::to_string(model.GetNodesPerString()));
    AddBoxedScreenLocationAttributes(model, attrs);
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxFloodArea& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxFloodlight& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::AddDmxEmitterAttributes(const DmxEmitter& model, AttrCollector& attrs) {
    attrs.Add(XmlNodeKeys::EmitterHeadsAttribute, std::to_string(model.GetNumHeads()));
    attrs.Add(XmlNodeKeys::EmitterHeight16BitAttribute, model.IsHeight16Bit() ? "1" : "0");
    attrs.Add(XmlNodeKeys::EmitterChannelLayoutAttribute, std::to_string(static_cast<int>(model.GetChannelLayout())));
    attrs.Add(XmlNodeKeys::EmitterArrangementAttribute, std::to_string(static_cast<int>(model.GetArrangement())));
    attrs.Add(XmlNodeKeys::EmitterReverseNumberingAttribute, model.GetReverseNumbering() ? "1" : "0");
    attrs.Add(XmlNodeKeys::EmitterPoolAttribute, model.GetDrawPool() ? "1" : "0");
    attrs.Add(XmlNodeKeys::EmitterMaxHeightAttribute, FloatToString(model.GetMaxHeight()));
    attrs.Add(XmlNodeKeys::EmitterHeightGammaAttribute, FloatToString(model.GetHeightGamma()));
    attrs.Add(XmlNodeKeys::EmitterHeightStartAttribute, std::to_string(model.GetHeightStart()));
    attrs.Add(XmlNodeKeys::EmitterHeightMaxAttribute, std::to_string(model.GetHeightMax()));
    attrs.Add(XmlNodeKeys::EmitterResponseAttribute, std::to_string(model.GetResponseMs()));
    attrs.Add(XmlNodeKeys::EmitterSprayAngleAttribute, FloatToString(model.GetSprayAngle()));
    attrs.Add(XmlNodeKeys::EmitterFixedTiltAttribute, FloatToString(model.GetFixedTilt()));
    attrs.Add(XmlNodeKeys::EmitterFixedPanAttribute, FloatToString(model.GetFixedPan()));
    attrs.Add(XmlNodeKeys::EmitterAimPatternAttribute, std::to_string(static_cast<int>(model.GetAimPattern())));
    attrs.Add(XmlNodeKeys::EmitterPanChannelAttribute, model.HasPanChannel() ? "1" : "0");
    attrs.Add(XmlNodeKeys::EmitterTiltChannelAttribute, model.HasTiltChannel() ? "1" : "0");
    attrs.Add(XmlNodeKeys::EmitterPanRangeAttribute, FloatToString(model.GetPanRange()));
    attrs.Add(XmlNodeKeys::EmitterTiltRangeAttribute, FloatToString(model.GetTiltRange()));
    attrs.Add(XmlNodeKeys::EmitterMotionResponseAttribute, std::to_string(model.GetMotionResponseMs()));
    if (model.IsFireMachine()) {
        attrs.Add(XmlNodeKeys::EmitterAllowPixelFireAttribute, model.GetAllowPixelFire() ? "1" : "0");
        attrs.Add(XmlNodeKeys::EmitterArmModeAttribute, std::to_string(static_cast<int>(model.GetArmMode())));
        attrs.Add(XmlNodeKeys::EmitterArmLayoutAttribute, std::to_string(static_cast<int>(model.GetArmLayout())));
        if (!model.GetArmAddress().empty()) {
            attrs.Add(XmlNodeKeys::EmitterArmAddressAttribute, model.GetArmAddress());
        }
    }
    if (model.SupportsFan()) {
        attrs.Add(XmlNodeKeys::EmitterFanAttribute, model.GetHasFanSetting() ? "1" : "0");
        attrs.Add(XmlNodeKeys::EmitterFanModeAttribute, std::to_string(static_cast<int>(model.GetFanMode())));
        attrs.Add(XmlNodeKeys::EmitterFanLevelAttribute, std::to_string(model.GetFanLevel()));
        attrs.Add(XmlNodeKeys::EmitterFanMinAttribute, std::to_string(model.GetFanMin()));
    }
    if (model.UsesDropHeight()) {
        attrs.Add(XmlNodeKeys::EmitterDropHeightAttribute, FloatToString(model.GetDropHeight()));
    }
}

void BaseSerializingVisitor::Visit(const DmxFountain& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    AddDmxEmitterAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::FountainValveAttribute, model.HasValve() ? "1" : "0");
    attrs.Add(XmlNodeKeys::FountainMinValveCycleAttribute, std::to_string(model.GetMinValveCycleMs()));
    attrs.Add(XmlNodeKeys::FountainMinPumpRestartAttribute, std::to_string(model.GetMinPumpRestartS()));
    attrs.Add(XmlNodeKeys::FountainColorAttribute, std::to_string(static_cast<int>(model.GetColorMode())));
    attrs.Add(XmlNodeKeys::FountainStreamAttribute, std::to_string(static_cast<int>(model.GetStreamStyle())));
    attrs.Add(XmlNodeKeys::FountainSplashAttribute, model.HasSplash() ? "1" : "0");
    attrs.Add(XmlNodeKeys::FountainFallResponseAttribute, std::to_string(model.GetFallResponseMs()));
    attrs.Add(XmlNodeKeys::FountainInstantRiseAttribute, FloatToString(model.GetInstantRise()));
    attrs.Add(XmlNodeKeys::FountainPumpDelayAttribute, std::to_string(model.GetPumpDelayMs()));
    attrs.Add(XmlNodeKeys::FountainCenterHeightAttribute, FloatToString(model.GetCenterMaxHeight()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxColdSpark& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    AddDmxEmitterAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::ColdSparkArmAttribute, model.HasArm() ? "1" : "0");
    attrs.Add(XmlNodeKeys::ColdSparkBurnTimeAttribute, std::to_string(model.GetBurnTimeMs()));
    attrs.Add(XmlNodeKeys::ColdSparkWarmUpAttribute, std::to_string(model.GetWarmUpS()));
    attrs.Add(XmlNodeKeys::ColdSparkArmMinAttribute, std::to_string(model.GetArmMin()));
    attrs.Add(XmlNodeKeys::ColdSparkArmMaxAttribute, std::to_string(model.GetArmMax()));
    attrs.Add(XmlNodeKeys::ColdSparkArmOnAttribute, std::to_string(model.GetArmOn()));
    attrs.Add(XmlNodeKeys::ColdSparkFireModeAttribute, std::to_string(static_cast<int>(model.GetFireMode())));
    attrs.Add(XmlNodeKeys::ColdSparkMinTriggerAttribute, std::to_string(model.GetMinTriggerMs()));
    attrs.Add(XmlNodeKeys::ColdSparkMaxFireAttribute, FloatToString(model.GetMaxFireS()));
    attrs.Add(XmlNodeKeys::ColdSparkMinGapAttribute, FloatToString(model.GetMinGapS()));
    attrs.Add(XmlNodeKeys::ColdSparkIgnitionAttribute, std::to_string(model.GetIgnitionDelayMs()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxFlame& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    AddDmxEmitterAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::FlameFireModeAttribute, std::to_string(static_cast<int>(model.GetFireMode())));
    attrs.Add(XmlNodeKeys::FlameSafetyAttribute, model.HasSafety() ? "1" : "0");
    attrs.Add(XmlNodeKeys::FlameSafetyMinAttribute, std::to_string(model.GetSafetyMin()));
    attrs.Add(XmlNodeKeys::FlameSafetyMaxAttribute, std::to_string(model.GetSafetyMax()));
    attrs.Add(XmlNodeKeys::FlameSafetyOnAttribute, std::to_string(model.GetSafetyOn()));
    attrs.Add(XmlNodeKeys::FlameStyleAttribute, std::to_string(static_cast<int>(model.GetFlameStyle())));
    attrs.Add(XmlNodeKeys::FlameBurnOffAttribute, FloatToString(model.GetBurnOffS()));
    attrs.Add(XmlNodeKeys::FlameRiseAttribute, FloatToString(model.GetRiseSpeed()));
    attrs.Add(XmlNodeKeys::FlameMaxBurnAttribute, FloatToString(model.GetMaxBurnS()));
    attrs.Add(XmlNodeKeys::FlameMaxDutyAttribute, std::to_string(model.GetMaxDutyPct()));
    attrs.Add(XmlNodeKeys::FlameRequireSafetyAttribute, model.GetRequireSafety() ? "1" : "0");
    attrs.Add(XmlNodeKeys::FlameMaxBurnAllAttribute, FloatToString(model.GetMaxBurnAllS()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxCO2& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    AddDmxEmitterAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::CO2MinValveCycleAttribute, std::to_string(model.GetMinValveCycleMs()));
    attrs.Add(XmlNodeKeys::CO2MaxBlastAttribute, FloatToString(model.GetMaxBlastS()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxSmoke& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    AddDmxEmitterAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::SmokeStyleAttribute, std::to_string(static_cast<int>(model.GetSmokeStyle())));
    attrs.Add(XmlNodeKeys::SmokeMaxRunAttribute, FloatToString(model.GetMaxRunS()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxSnow& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    AddDmxEmitterAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::SnowMaxRunAttribute, FloatToString(model.GetMaxRunS()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxBubble& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    AddDmxEmitterAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::BubbleLightsAttribute, std::to_string(static_cast<int>(model.GetColorMode())));
    attrs.Add(XmlNodeKeys::BubbleSizeAttribute, FloatToString(model.GetBubbleSizeCm()));
    attrs.Add(XmlNodeKeys::BubbleMaxRunAttribute, FloatToString(model.GetMaxRunS()));
    if (model.HasHaze()) {
        attrs.Add(XmlNodeKeys::BubbleHazeAttribute, "1");
        attrs.Add(XmlNodeKeys::BubbleHazePixelsAttribute, model.GetHazeFromPixels() ? "1" : "0");
        attrs.Add(XmlNodeKeys::BubbleHazeWarmUpAttribute, std::to_string(model.GetHazeWarmUpS()));
    }
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxLightBar& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::LightBarColumnsAttribute, std::to_string(model.GetColumns()));
    attrs.Add(XmlNodeKeys::LightBarRowsAttribute, std::to_string(model.GetRows()));
    attrs.Add(XmlNodeKeys::LightBarCellChannelsAttribute, model.GetCellChannels());
    attrs.Add(XmlNodeKeys::LightBarBeforeAttribute, model.GetChannelsBefore());
    attrs.Add(XmlNodeKeys::LightBarAfterAttribute, model.GetChannelsAfter());
    attrs.Add(XmlNodeKeys::LightBarCellLayoutAttribute, std::to_string(static_cast<int>(model.GetCellLayout())));
    attrs.Add(XmlNodeKeys::LightBarStartCornerAttribute, std::to_string(static_cast<int>(model.GetStartCorner())));
    attrs.Add(XmlNodeKeys::LightBarZigZagAttribute, model.GetZigZag() ? "1" : "0");
    attrs.Add(XmlNodeKeys::LightBarWhiteModeAttribute, std::to_string(static_cast<int>(model.GetWhiteMode())));
    attrs.Add(XmlNodeKeys::LightBarDimmerLevelAttribute, std::to_string(model.GetDimmerLevel()));
    attrs.Add(XmlNodeKeys::LightBarMaxFlashRateAttribute, std::to_string(model.GetMaxFlashRate()));
    attrs.Add(XmlNodeKeys::LightBarTiltRangeAttribute, std::to_string(model.GetTiltRange()));
    attrs.Add(XmlNodeKeys::LightBarTiltTravelAttribute, std::to_string(model.GetTiltTravelMs()));
    attrs.Add(XmlNodeKeys::LightBarTiltHoldAttribute, std::to_string(model.GetTiltHold()));
    attrs.Add(XmlNodeKeys::LightBarZoomAt0Attribute, std::to_string(model.GetZoomAt0()));
    attrs.Add(XmlNodeKeys::LightBarZoomAt255Attribute, std::to_string(model.GetZoomAt255()));
    attrs.Add(XmlNodeKeys::LightBarZoomHoldAttribute, std::to_string(model.GetZoomHold()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxGeneral& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxMovingHeadAdv& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxMovingHeadCommAttributes(model, attrs);
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteDmxMotorElement(model.GetPanMotor());
    WriteDmxMotorElement(model.GetTiltMotor());
    WriteMeshElement(model.GetBaseMesh());
    WriteMeshElement(model.GetYokeMesh());
    WriteMeshElement(model.GetHeadMesh());
    for (const auto& zone : model.GetPositionZones()) {
        AttrCollector zoneAttrs;
        zoneAttrs.Add("Label", zone.label);
        zoneAttrs.Add("PanMin", std::to_string(zone.pan_min));
        zoneAttrs.Add("PanMax", std::to_string(zone.pan_max));
        zoneAttrs.Add("TiltMin", std::to_string(zone.tilt_min));
        zoneAttrs.Add("TiltMax", std::to_string(zone.tilt_max));
        zoneAttrs.Add("Channel", std::to_string(zone.channel));
        zoneAttrs.Add("Value", std::to_string(zone.value));
        WriteOpenTag("PositionZone", zoneAttrs, true);
    }
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxMovingHead& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxMovingHeadCommAttributes(model, attrs);
    attrs.Add(XmlNodeKeys::DmxStyleAttribute, model.GetDMXStyle());
    attrs.Add(XmlNodeKeys::HideBodyAttribute, model.GetHideBody() ? "True" : "False");
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteDmxMotorElement(model.GetPanMotor());
    WriteDmxMotorElement(model.GetTiltMotor());
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxServo& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    attrs.Add("NumServos",                        std::to_string(model.GetNumServos()));
    attrs.Add("Bits16",                           model.Is16Bit() ? "1" : "0");
    attrs.Add(XmlNodeKeys::BrightnessAttribute,   std::to_string(model.GetBrightness()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    for (int i = 0; i < model.GetNumServos(); ++i) {
        WriteServoElement(model.GetServo(i));
        WriteDmxImageElement(model.GetStaticImage(i));
        WriteDmxImageElement(model.GetMotionImage(i));
    }
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxServo3d& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    attrs.Add("NumServos", std::to_string(model.GetNumServos()));
    attrs.Add("NumStatic", std::to_string(model.GetNumStatic()));
    attrs.Add("NumMotion", std::to_string(model.GetNumMotion()));
    attrs.Add("Bits16",    model.Is16Bit() ? "1" : "0");
    attrs.Add(XmlNodeKeys::BrightnessAttribute, std::to_string(model.GetBrightness()));
    // Servo/mesh linkage attributes go on the parent model element — collect all
    // before WriteOpenTag because the element cannot be re-opened after writing.
    for (int i = 0; i < model.GetNumServos(); ++i) {
        std::string num = std::to_string(i + 1);
        attrs.Add("Servo" + num + "Linkage", "Mesh " + std::to_string(model.GetServoLink(i) + 1));
        attrs.Add("Mesh"  + num + "Linkage", "Mesh " + std::to_string(model.GetMeshLink(i) + 1));
    }
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    for (int i = 0; i < model.GetNumServos(); ++i) {
        WriteServoElement(model.GetServo(i));
    }
    for (int i = 0; i < model.GetNumStatic(); ++i) {
        WriteMeshElement(model.GetStaticMesh(i));
    }
    for (int i = 0; i < model.GetNumMotion(); ++i) {
        WriteMeshElement(model.GetMotionMesh(i));
    }
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

void BaseSerializingVisitor::Visit(const DmxSkull& model) {
    AttrCollector attrs;
    CommonVisitSteps(model, attrs);
    AddDmxModelAttributes(model, attrs);
    attrs.Add("DmxEyeBrtChannel", std::to_string(model.GetEyeBrightnessChannel()));
    attrs.Add("HasJaw",           model.HasJaw()   ? "1" : "0");
    attrs.Add("HasPan",           model.HasPan()   ? "1" : "0");
    attrs.Add("HasTilt",          model.HasTilt()  ? "1" : "0");
    attrs.Add("HasNod",           model.HasNod()   ? "1" : "0");
    attrs.Add("HasEyeUD",         model.HasEyeUD() ? "1" : "0");
    attrs.Add("HasEyeLR",         model.HasEyeLR() ? "1" : "0");
    attrs.Add("HasColor",         model.HasColor() ? "1" : "0");
    attrs.Add("Bits16",           model.Is16Bit()  ? "1" : "0");
    attrs.Add("MeshOnly",         model.IsMeshOnly() ? "1" : "0");
    attrs.Add("DmxJawOrient",     std::to_string(model.GetJawOrient()));
    attrs.Add("DmxPanOrient",     std::to_string(model.GetPanOrient()));
    attrs.Add("DmxTiltOrient",    std::to_string(model.GetTiltOrient()));
    attrs.Add("DmxNodOrient",     std::to_string(model.GetNodOrient()));
    attrs.Add("DmxEyeUDOrient",   std::to_string(model.GetEyeUDOrient()));
    attrs.Add("DmxEyeLROrient",   std::to_string(model.GetEyeLROrient()));
    SortAttributes(attrs);
    WriteOpenTag(XmlNodeKeys::ModelNodeName, attrs, false);
    WriteServoElement(model.GetJawServo());
    WriteServoElement(model.GetPanServo());
    WriteServoElement(model.GetTiltServo());
    WriteServoElement(model.GetNodServo());
    WriteServoElement(model.GetEyeUDServo());
    WriteServoElement(model.GetEyeLRServo());
    WriteMeshElement(model.GetHeadMesh());
    WriteMeshElement(model.GetJawMesh());
    WriteMeshElement(model.GetEyeLMesh());
    WriteMeshElement(model.GetEyeRMesh());
    WriteOtherElements(dynamic_cast<const Model*>(&model));
    WriteCloseTag();
}

// ---------------------------------------------------------------------------
// ViewObject Visit() implementations
// ---------------------------------------------------------------------------

void BaseSerializingVisitor::Visit(const GridlinesObject& object) {
    AttrCollector attrs;
    CommonObjectVisitSteps(object, attrs);
    AddBoxedScreenLocationAttributes(object, attrs);
    attrs.Add("GridLineSpacing", std::to_string(object.GetGridLineSpacing()));
    attrs.Add("GridWidth",       std::to_string(object.GetGridWidth()));
    attrs.Add("GridHeight",      std::to_string(object.GetGridHeight()));
    attrs.Add("GridColor",       object.GetGridColor());
    attrs.Add("GridAxis",        object.GetHasAxis() ? "1" : "0");
    attrs.Add("PointToFront",    object.GetPointToFront() ? "1" : "0");
    WriteOpenTag(XmlNodeKeys::ViewObjectNodeName, attrs, true);
}

void BaseSerializingVisitor::Visit(const TerrainObject& object) {
    AttrCollector attrs;
    CommonObjectVisitSteps(object, attrs);
    AddBoxedScreenLocationAttributes(object, attrs);
    attrs.Add(XmlNodeKeys::ImageAttribute,        FilePathToWrite(object.GetImageFile()));
    attrs.Add(XmlNodeKeys::TransparencyAttribute, std::to_string(object.GetTransparency()));
    attrs.Add(XmlNodeKeys::BrightnessAttribute,   std::to_string(object.GetBrightness()));
    attrs.Add(XmlNodeKeys::TerrainLineAttribute,  std::to_string(object.GetSpacing()));
    attrs.Add(XmlNodeKeys::TerrainWidthAttribute, std::to_string(object.GetWidth()));
    attrs.Add(XmlNodeKeys::TerrainDepthAttribute, std::to_string(object.GetDepth()));
    attrs.Add(XmlNodeKeys::HideGridAttribute,     object.IsHideGrid()  ? "1" : "0");
    attrs.Add(XmlNodeKeys::HideImageAttribute,    object.IsHideImage() ? "1" : "0");
    attrs.Add(XmlNodeKeys::GridColorAttribute,    object.GetGridColor());
    const TerrainScreenLocation& screenLoc = dynamic_cast<const TerrainScreenLocation&>(object.GetBaseObjectScreenLocation());
    attrs.Add(XmlNodeKeys::PointDataAttribute,    screenLoc.GetDataAsString());
    WriteOpenTag(XmlNodeKeys::ViewObjectNodeName, attrs, true);
}

void BaseSerializingVisitor::Visit(const ImageObject& object) {
    AttrCollector attrs;
    CommonObjectVisitSteps(object, attrs);
    AddBoxedScreenLocationAttributes(object, attrs);
    attrs.Add(XmlNodeKeys::ImageAttribute,        FilePathToWrite(object.GetImageFile()));
    attrs.Add(XmlNodeKeys::TransparencyAttribute, std::to_string(object.GetTransparency()));
    attrs.Add(XmlNodeKeys::BrightnessAttribute,   std::to_string(object.GetBrightness()));
    WriteOpenTag(XmlNodeKeys::ViewObjectNodeName, attrs, true);
}

void BaseSerializingVisitor::Visit(const MeshObject& object) {
    AttrCollector attrs;
    CommonObjectVisitSteps(object, attrs);
    AddBoxedScreenLocationAttributes(object, attrs);
    attrs.Add(XmlNodeKeys::ObjFileAttribute,    FilePathToWrite(object.GetObjFile()));
    attrs.Add(XmlNodeKeys::MeshOnlyAttribute,   object.IsMeshOnly() ? "1" : "0");
    attrs.Add(XmlNodeKeys::BrightnessAttribute, std::to_string(object.GetBrightness()));
    WriteOpenTag(XmlNodeKeys::ViewObjectNodeName, attrs, true);
}

void BaseSerializingVisitor::Visit(const ControllerObject& object) {
    AttrCollector attrs;
    CommonObjectVisitSteps(object, attrs);
    AddBoxedScreenLocationAttributes(object, attrs);
    attrs.Add(XmlNodeKeys::ControllerAttribute, object.GetControllerName());
    attrs.Add(XmlNodeKeys::VisibilityAttribute, ControllerObject::VisibilityToString(object.GetVisibility()));
    attrs.Add(XmlNodeKeys::ShowLabelAttribute, object.GetShowLabel() ? "1" : "0");
    attrs.Add(XmlNodeKeys::LabelSizeAttribute, std::to_string(object.GetLabelSize()));
    WriteOpenTag(XmlNodeKeys::ViewObjectNodeName, attrs, true);
}

void BaseSerializingVisitor::Visit(const RulerObject& object) {
    AttrCollector attrs;
    CommonObjectVisitSteps(object, attrs);
    AddTwoPointScreenLocationAttributes(object, attrs);
    attrs.Add(XmlNodeKeys::UnitsAttribute,  std::to_string(object.GetUnits()));
    attrs.Add(XmlNodeKeys::LengthAttribute, std::to_string(object.GetLength()));
    WriteOpenTag(XmlNodeKeys::ViewObjectNodeName, attrs, true);
}
