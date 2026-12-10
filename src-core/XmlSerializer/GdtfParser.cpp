/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "GdtfParser.h"
#include "../models/Model.h"
#include "../models/BoxedScreenLocation.h"
#include "../models/DMX/DmxMovingHead.h"
#include "../models/DMX/DmxColorAbility.h"
#include "../models/DMX/DmxColorAbilityCMY.h"
#include "../models/DMX/DmxColorAbilityRGB.h"
#include "../models/DMX/DmxColorAbilityWheel.h"
#include "../models/DMX/DmxShutterAbility.h"
#include "../models/DMX/DmxDimmerAbility.h"
#include "../models/DMX/DmxOpticsAbility.h"
#include "../models/DMX/DmxGoboAbility.h"
#include "../models/DMX/DmxGoboImages.h"
#include "../models/ModelManager.h"
#include "../render/UICallbacks.h"
#include "../utils/TraceLog.h"
#include "../utils/string_utils.h"
#include "UtilFunctions.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <spdlog/fmt/fmt.h>

namespace XmlSerialize {
    // Helper function to parse value from GDTF format
    static int ParseDmxValue(const std::string& s, int channels) {
        auto slashPos = s.find('/');
        if (slashPos == std::string::npos) {
            return 0;
        }
        std::string first = s.substr(0, slashPos);
        std::string second = s.substr(slashPos + 1);
        int firstVal = (int)std::strtol(first.c_str(), nullptr, 10);
        if (second == "1") {
            if (channels == 2) {
                return firstVal << 8;
            }
            return firstVal;
        } else if (second == "2") {
            return firstVal;
        }
        return 0;
    }
    // Helper function to parse a DMX channel from XML
    static DMXChannelInfo ParseDmxChannel(pugi::xml_node channelNode) {
        DMXChannelInfo info;
        std::string offset = channelNode.attribute("Offset").as_string();
        std::vector<std::string> os;
        Split(offset, ',', os);
        if (!os.empty()) {
            info.channelStart = (int)std::strtol(os[0].c_str(), nullptr, 10);
            info.channels = os.size();
        }
        // ParseDmxValue gives values in the channel's own resolution
        const int shift = info.channels > 1 ? 8 * (std::min(info.channels, 2) - 1) : 0;
        for (pugi::xml_node nn = channelNode.first_child(); nn; nn = nn.next_sibling()) {
            if (std::string_view(nn.name()) == "LogicalChannel") {
                info.attribute = nn.attribute("Attribute").as_string();
                for (pugi::xml_node nnn = nn.first_child(); nnn; nnn = nnn.next_sibling()) {
                    if (std::string_view(nnn.name()) == "ChannelFunction") {
                        DMXChannelFunction fn;
                        fn.attribute = nnn.attribute("Attribute").as_string();
                        fn.name = nnn.attribute("Name").as_string();
                        fn.wheel = nnn.attribute("Wheel").as_string();
                        fn.dmxFrom = std::clamp(ParseDmxValue(nnn.attribute("DMXFrom").as_string(), info.channels) >> shift, 0, 255);
                        fn.physicalFrom = nnn.attribute("PhysicalFrom").as_float(0.0f);
                        fn.physicalTo = nnn.attribute("PhysicalTo").as_float(1.0f);
                        for (pugi::xml_node nnnn = nnn.first_child(); nnnn; nnnn = nnnn.next_sibling()) {
                            std::string_view nName = nnnn.attribute("Name").as_string();
                            const int wheelSlot = nnnn.attribute("WheelSlotIndex").as_int(0);
                            if (std::string_view(nnnn.name()) == "ChannelSet" && (!nName.empty() || wheelSlot > 0)) {
                                DMXChannelValue value;
                                value.description = std::string(nName);
                                value.wheelSlot = wheelSlot;
                                if (nnnn.attribute("PhysicalFrom") || nnnn.attribute("PhysicalTo")) {
                                    value.hasPhysical = true;
                                    value.physicalFrom = nnnn.attribute("PhysicalFrom").as_float(fn.physicalFrom);
                                    value.physicalTo = nnnn.attribute("PhysicalTo").as_float(fn.physicalTo);
                                }
                                value.low = ParseDmxValue(nnnn.attribute("DMXFrom").as_string(), info.channels);
                                pugi::xml_node nextNode = nnnn.next_sibling();
                                if (!nextNode) {
                                    value.high = value.low;
                                } else {
                                    value.high = ParseDmxValue(nextNode.attribute("DMXFrom").as_string(), info.channels) - 1;
                                }
                                // unnamed slot sets aren't useful as states
                                if (!nName.empty()) {
                                    info.values.push_back(value);
                                }
                                DMXChannelValue set8 = value;
                                set8.low = std::clamp(value.low >> shift, 0, 255);
                                set8.high = std::clamp(value.high >> shift, 0, 255);
                                fn.sets.push_back(set8);
                            }
                        }
                        info.functions.push_back(fn);
                    }
                }
            }
        }
        // a function runs up to where the next one starts
        for (size_t i = 0; i < info.functions.size(); ++i) {
            auto& fn = info.functions[i];
            fn.dmxTo = (i + 1 < info.functions.size()) ? std::max(fn.dmxFrom, info.functions[i + 1].dmxFrom - 1) : 255;
            // the last channel set of a function runs to the function's end
            if (!fn.sets.empty() && fn.sets.back().high == fn.sets.back().low) {
                fn.sets.back().high = fn.dmxTo;
            }
        }
        return info;
    }
    bool ParseGdtfDescriptionXml(
        pugi::xml_document& gdtf_doc,
        ModelManager& modelManager,
        UICallbacks* uiCallbacks,
        bool& cancelled,
        GdtfModelData& outData
    ) {
        pugi::xml_node root = gdtf_doc.document_element();
        if (!root) {
            return false;
        }
        // Parse all available DMX modes
        std::map<std::string, pugi::xml_node> modes;
        for (pugi::xml_node n = root.first_child(); n; n = n.next_sibling()) {
            if (std::string_view(n.name()) == "FixtureType") {
                for (pugi::xml_node nn = n.first_child(); nn; nn = nn.next_sibling()) {
                    if (std::string_view(nn.name()) == "DMXModes") {
                        for (pugi::xml_node nnn = nn.first_child(); nnn; nnn = nnn.next_sibling()) {
                            if (std::string_view(nnn.name()) == "DMXMode") {
                                modes[nnn.attribute("Name").as_string()] = nnn;
                            }
                        }
                    }
                }
            }
        }
        if (modes.empty()) {
            return false;
        }
        // Select mode (user choice if multiple modes)
        std::string selectedMode = modes.begin()->first;
        if (modes.size() > 1 && uiCallbacks) {
            std::vector<std::string> choices;
            for (const auto& it : modes) {
                choices.push_back(it.first);
            }
            auto selected = uiCallbacks->ChooseFromList("Select the model mode", choices);
            if (selected.empty()) {
                cancelled = true;
                return false;
            }
            selectedMode = selected.front();
        }
        outData.selectedMode = selectedMode;
        // wheels (gobo, colour, prism...) and the fixture's name for media folders
        for (pugi::xml_node n = root.first_child(); n; n = n.next_sibling()) {
            if (std::string_view(n.name()) != "FixtureType") {
                continue;
            }
            outData.fixtureName = n.attribute("Name").as_string();
            for (pugi::xml_node wheels = n.child("Wheels"); wheels; wheels = wheels.next_sibling("Wheels")) {
                for (pugi::xml_node wheel = wheels.child("Wheel"); wheel; wheel = wheel.next_sibling("Wheel")) {
                    auto& slots = outData.wheels[wheel.attribute("Name").as_string()];
                    for (pugi::xml_node slot = wheel.child("Slot"); slot; slot = slot.next_sibling("Slot")) {
                        GdtfWheelSlot s;
                        s.name = slot.attribute("Name").as_string();
                        s.mediaFileName = slot.attribute("MediaFileName").as_string();
                        slots.push_back(s);
                    }
                }
            }
        }
        // Parse channels for the selected mode
        outData.totalChannels = 0;
        outData.isMovingHead = false;
        for (pugi::xml_node n = modes[selectedMode].first_child(); n; n = n.next_sibling()) {
            if (std::string_view(n.name()) == "DMXChannels") {
                for (pugi::xml_node nn = n.first_child(); nn; nn = nn.next_sibling()) {
                    if (std::string_view(nn.name()) == "DMXChannel") {
                        DMXChannelInfo channelInfo = ParseDmxChannel(nn);
                        outData.channels.push_back(channelInfo);
                        outData.totalChannels = std::max(
                            outData.totalChannels,
                            channelInfo.channelStart + channelInfo.channels - 1
                        );
                        outData.isMovingHead |= channelInfo.IsMovingHead();
                    }
                }
            }
        }
        return true;
    }
    static bool StartsWith(const std::string& s, const char* prefix) {
        return s.rfind(prefix, 0) == 0;
    }

    static bool ContainsNoCase(const std::string& s, const char* what) {
        return Lower(s).find(what) != std::string::npos;
    }

    // The ChannelFunction doing the channel's main job: the first whose
    // attribute is the logical channel's own, else the first.
    static const DMXChannelFunction* MainFunction(const DMXChannelInfo& channel) {
        for (const auto& fn : channel.functions) {
            if (fn.attribute == channel.attribute) {
                return &fn;
            }
        }
        return channel.functions.empty() ? nullptr : &channel.functions.front();
    }

    static void MapOpticsChannel(DmxOpticsAbility* optics, DmxOpticsAbility::Feature feature, const DMXChannelInfo& channel) {
        DmxLinearChannel& c = optics->Get(feature);
        c.coarse = channel.channelStart;
        c.fine = channel.channels >= 2 ? channel.channelStart + 1 : 0;
        if (const DMXChannelFunction* fn = MainFunction(channel)) {
            c.dmx_min = fn->dmxFrom;
            c.dmx_max = fn->dmxTo;
            // only zoom has a physical unit (degrees) we can use as is
            if (feature == DmxOpticsAbility::Feature::Zoom && fn->physicalFrom != fn->physicalTo && fn->physicalTo > 1.0f) {
                c.phys_from = fn->physicalFrom;
                c.phys_to = fn->physicalTo;
            }
        }
    }

    // GDTF Shutter1 functions: plain Shutter1 (with Open/Closed sets), and the
    // Shutter1Strobe* family whose physical values are rates in Hz.
    static void MapShutterChannel(DmxShutterAbility* shutter, const DMXChannelInfo& channel) {
        using RT = DmxShutterAbility::RangeType;
        shutter->SetShutterChannel(channel.channelStart);
        std::vector<DmxChannelRange> ranges;
        for (const auto& fn : channel.functions) {
            if (ranges.size() >= DmxShutterAbility::MAX_RANGES) {
                break;
            }
            DmxChannelRange r;
            r.dmx_min = fn.dmxFrom;
            r.dmx_max = fn.dmxTo;
            const std::string& a = fn.attribute;
            if (a.find("Strobe") != std::string::npos) {
                if (a.find("Random") != std::string::npos) {
                    r.type = (int)RT::Random;
                } else if (a.find("PulseOpen") != std::string::npos) {
                    r.type = (int)RT::RampUp;
                } else if (a.find("PulseClose") != std::string::npos) {
                    r.type = (int)RT::RampDown;
                } else if (a.find("Pulse") != std::string::npos) {
                    r.type = (int)RT::Pulse;
                } else {
                    r.type = (int)RT::Strobe;
                }
                bool hasRate = fn.physicalFrom != fn.physicalTo && std::max(fn.physicalFrom, fn.physicalTo) > 1.0f;
                r.phys_from = hasRate ? fn.physicalFrom : 1.0f;
                r.phys_to = hasRate ? fn.physicalTo : 20.0f;
                ranges.push_back(r);
            } else if (StartsWith(a, "Shutter")) {
                if (!fn.sets.empty()) {
                    for (const auto& set : fn.sets) {
                        if (ranges.size() >= DmxShutterAbility::MAX_RANGES) {
                            break;
                        }
                        DmxChannelRange sr;
                        sr.dmx_min = set.low;
                        sr.dmx_max = std::max(set.low, set.high);
                        sr.type = ContainsNoCase(set.description, "clos") ? (int)RT::Closed : (int)RT::Open;
                        ranges.push_back(sr);
                    }
                } else {
                    r.type = ContainsNoCase(fn.name, "clos") ? (int)RT::Closed : (int)RT::Open;
                    ranges.push_back(r);
                }
            }
        }
        shutter->SetRanges(ranges);
        if (const DmxChannelRange* open = DmxChannelRange::FindType(ranges, (int)RT::Open)) {
            shutter->SetShutterOnValue(open->dmx_min);
            shutter->SetShutterThreshold(std::max(1, open->dmx_min));
        }
    }

    int ExtractGdtfWheelMedia(GdtfModelData& data,
                              const std::map<std::string, std::vector<uint8_t>>& wheelFiles,
                              const std::string& showDir) {
        if (showDir.empty()) {
            return 0;
        }
        std::string folder = data.fixtureName.empty() ? std::string("fixture") : data.fixtureName;
        for (auto& ch : folder) {
            if (!std::isalnum((unsigned char)ch) && ch != ' ' && ch != '-' && ch != '_' && ch != '.') {
                ch = '_';
            }
        }
        const std::filesystem::path dir = std::filesystem::path(showDir) / "gobos" / folder;
        int saved = 0;
        for (auto& [wheelName, slots] : data.wheels) {
            for (auto& slot : slots) {
                if (slot.mediaFileName.empty()) {
                    continue;
                }
                // MediaFileName has no extension; the archive holds e.g. gobo1.png
                for (const auto& [file, bytes] : wheelFiles) {
                    std::filesystem::path fp(file);
                    std::string ext = Lower(fp.extension().string());
                    if (fp.stem().string() != slot.mediaFileName || ext == ".svg" || bytes.empty()) {
                        continue;
                    }
                    std::error_code ec;
                    std::filesystem::create_directories(dir, ec);
                    const std::filesystem::path out = dir / fp.filename();
                    std::ofstream os(out, std::ios::binary | std::ios::trunc);
                    if (!os) {
                        break;
                    }
                    os.write((const char*)bytes.data(), (std::streamsize)bytes.size());
                    if (os) {
                        slot.imagePath = out.string();
                        ++saved;
                    }
                    break;
                }
            }
        }
        return saved;
    }

    // "Gobo1" -> wheel 0, slot channel; "Gobo2Pos" -> wheel 1, rotation. -1 otherwise.
    static int GoboWheelFor(const std::string& attribute, bool& rotation) {
        if (attribute.size() < 5 || !StartsWith(attribute, "Gobo") || (attribute[4] != '1' && attribute[4] != '2')) {
            return -1;
        }
        std::string rest = attribute.substr(5);
        if (rest.empty()) {
            rotation = false;
            return attribute[4] - '1';
        }
        if (rest == "Pos") {
            rotation = true;
            return attribute[4] - '1';
        }
        return -1;
    }

    // Slots come from the wheel's own function (its channel sets carry
    // WheelSlotIndex); shake ranges from the Gobo<n>SelectShake/WheelShake
    // functions. A slot without media gets a builtin stand-in so the preview
    // still tells gobos apart; "Open" slots stay open.
    static void MapGoboChannel(DmxGoboWheel& wheel, const DMXChannelInfo& channel, const GdtfModelData& data) {
        wheel.channel = channel.channelStart;
        std::map<int, int> slotForIndex; // GDTF WheelSlotIndex -> our slot
        const auto& builtins = DmxGoboImages::BuiltinNames();
        int standIn = 0;
        for (const auto& fn : channel.functions) {
            if (fn.attribute != channel.attribute) {
                continue;
            }
            auto wit = data.wheels.find(fn.wheel.empty() ? channel.attribute : fn.wheel);
            int setNumber = 0;
            for (const auto& set : fn.sets) {
                ++setNumber;
                int key = set.wheelSlot > 0 ? set.wheelSlot : setNumber;
                if (slotForIndex.count(key) || (int)wheel.slots.size() >= DmxGoboAbility::MAX_SLOTS) {
                    continue;
                }
                DmxGoboSlot s;
                s.dmx_min = set.low;
                s.dmx_max = std::max(set.low, set.high);
                const GdtfWheelSlot* ws = nullptr;
                if (wit != data.wheels.end() && key >= 1 && key <= (int)wit->second.size()) {
                    ws = &wit->second[key - 1];
                }
                s.name = ws != nullptr && !ws->name.empty() ? ws->name : (!set.description.empty() ? set.description : "Slot " + std::to_string(key));
                if (ws != nullptr && !ws->imagePath.empty()) {
                    s.image = ws->imagePath;
                } else if (ContainsNoCase(s.name, "open")) {
                    s.image = DmxGoboImages::BuiltinKey("Open");
                } else {
                    s.image = DmxGoboImages::BuiltinKey(builtins[1 + (standIn++ % (builtins.size() - 1))]);
                }
                slotForIndex[key] = (int)wheel.slots.size();
                wheel.slots.push_back(s);
            }
        }
        for (const auto& fn : channel.functions) {
            if (fn.attribute.find("Shake") == std::string::npos) {
                continue;
            }
            for (const auto& set : fn.sets) {
                auto it = slotForIndex.find(set.wheelSlot);
                if (it == slotForIndex.end() || (int)wheel.shakes.size() >= DmxGoboAbility::MAX_RANGES) {
                    continue;
                }
                DmxChannelRange r;
                r.index = it->second;
                r.dmx_min = set.low;
                r.dmx_max = std::max(set.low, set.high);
                float from = set.hasPhysical ? set.physicalFrom : fn.physicalFrom;
                float to = set.hasPhysical ? set.physicalTo : fn.physicalTo;
                bool hasRate = from != to && std::max(from, to) > 1.0f;
                r.phys_from = hasRate ? from : 1.0f;
                r.phys_to = hasRate ? to : 10.0f;
                wheel.shakes.push_back(r);
            }
        }
    }

    // Gobo<n>Pos indexes the gobo (degrees); Gobo<n>PosRotate spins it, its
    // physical values an angular speed in degrees per second.
    static void MapGoboRotation(DmxGoboWheel& wheel, const DMXChannelInfo& channel) {
        wheel.rotation_channel = channel.channelStart;
        wheel.rotation_fine = channel.channels >= 2 ? channel.channelStart + 1 : 0;
        for (const auto& fn : channel.functions) {
            if ((int)wheel.rotations.size() >= DmxGoboAbility::MAX_RANGES) {
                break;
            }
            DmxChannelRange r;
            r.dmx_min = fn.dmxFrom;
            r.dmx_max = fn.dmxTo;
            const bool hasPhys = fn.physicalFrom != fn.physicalTo && std::max(std::abs(fn.physicalFrom), std::abs(fn.physicalTo)) > 1.0f;
            if (fn.attribute.ends_with("PosRotate")) {
                r.type = (int)DmxGoboWheel::RotationType::Spin;
                if (hasPhys) {
                    r.phys_from = fn.physicalFrom / 6.0f;
                    r.phys_to = fn.physicalTo / 6.0f;
                } else {
                    bool ccw = ContainsNoCase(fn.name, "ccw") || ContainsNoCase(fn.name, "counter");
                    r.phys_from = ccw ? -1.0f : 1.0f;
                    r.phys_to = ccw ? -60.0f : 60.0f;
                }
            } else if (fn.attribute.ends_with("Pos")) {
                r.type = (int)DmxGoboWheel::RotationType::Index;
                r.phys_from = hasPhys ? fn.physicalFrom : 0.0f;
                r.phys_to = hasPhys ? fn.physicalTo : 360.0f;
            } else {
                continue;
            }
            wheel.rotations.push_back(r);
        }
    }

    Model* CreateDmxModelFromGdtfData(
        Model* existingModel,
        const GdtfModelData& gdtfData,
        ModelManager& modelManager
    ) {
        // Preserve existing model properties
        std::string startChannel = existingModel->GetModelStartChannel();
        auto x = existingModel->GetHcenterPos();
        auto y = existingModel->GetVcenterPos();
        auto w = ((BoxedScreenLocation&)existingModel->GetModelScreenLocation()).GetScaleX();
        auto h = ((BoxedScreenLocation&)existingModel->GetModelScreenLocation()).GetScaleY();
        auto lg = existingModel->GetLayoutGroup();
        TraceLog::AddTraceMessage("GetXlightsModel converted model to DMX");
        delete existingModel;
        existingModel = nullptr;
        if (gdtfData.totalChannels < 0 || gdtfData.totalChannels > 65536) {
            return nullptr;
        }
        // Create appropriate DMX model type
        Model* model = nullptr;
        // DmxMovingHeadAdv is a sibling of DmxMovingHead (both derive from
        // DmxMovingHeadComm), not a subclass of it.
        DmxMovingHeadComm* mh = nullptr;
        if (gdtfData.isMovingHead) {
            model = modelManager.CreateDefaultModel("DmxMovingHeadAdv", startChannel);
        } else {
            model = modelManager.CreateDefaultModel("DmxMovingHead", startChannel);
            if (auto* basic = dynamic_cast<DmxMovingHead*>(model)) {
                basic->SetDmxStyle("Moving Head Bars");
            }
        }
        if (model == nullptr) {
            return nullptr;
        }
        mh = dynamic_cast<DmxMovingHeadComm*>(model);
        if (mh == nullptr) {
            delete model;
            return nullptr;
        }
        // Restore position and scale
        model->SetHcenterPos(x);
        model->SetVcenterPos(y);
        // Multiply by 5 because default custom model has width and height set to 5 and DMX model is 1 pixel
        ((BoxedScreenLocation&)model->GetModelScreenLocation()).SetScale(w * 5, h * 5);
        model->SetLayoutGroup(lg);
        // Set number of channels
        if (auto* dmx = dynamic_cast<DmxModel*>(model)) {
            dmx->SetDmxChannelCount(gdtfData.totalChannels);
        }
        // Add mode description
        if (!gdtfData.selectedMode.empty()) {
            model->SetDescription("Mode: " + gdtfData.selectedMode);
        }
        // Setup node names and state info
        std::vector<std::string> nodeNames(gdtfData.totalChannels);
        FaceStateData stateInfo;
        // Process each channel
        for (const auto& channel : gdtfData.channels) {
            // Map standard DMX attributes to model attributes
            if (channel.attribute == "Pan") {
                DmxMotor* motor = mh->GetPanMotor();
                motor->SetChannelCoarse(channel.channelStart);
            } else if (channel.attribute == "Tilt") {
                DmxMotor* motor = mh->GetTiltMotor();
                motor->SetChannelCoarse(channel.channelStart);
            } else if (channel.attribute == "ColorAdd_W") {
                if (mh->HasColorAbility()) {
                    DmxColorAbility* color_ability = mh->GetColorAbility();
                    DmxColorAbility::DMX_COLOR_TYPE color_type = color_ability->GetColorType();
                    if (color_type == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_RGBW) {
                        auto ability = dynamic_cast<DmxColorAbilityRGB*>(color_ability);
                        ability->SetWhiteChannel(channel.channelStart);
                    } else if (color_type == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_CMYW) {
                        auto ability = dynamic_cast<DmxColorAbilityCMY*>(color_ability);
                        ability->SetWhiteChannel(channel.channelStart);
                    }
                }
            } else if (channel.attribute == "ColorRGB_Red" || channel.attribute == "ColorAdd_R") {
                if (mh->HasColorAbility()) {
                    DmxColorAbility* color_ability = mh->GetColorAbility();
                    DmxColorAbility::DMX_COLOR_TYPE color_type = color_ability->GetColorType();
                    if (color_type == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_RGBW) {
                        auto ability = dynamic_cast<DmxColorAbilityRGB*>(color_ability);
                        ability->SetRedChannel(channel.channelStart);
                    }
                }
            } else if (channel.attribute == "ColorRGB_Green" || channel.attribute == "ColorAdd_G") {
                if (mh->HasColorAbility()) {
                    DmxColorAbility* color_ability = mh->GetColorAbility();
                    DmxColorAbility::DMX_COLOR_TYPE color_type = color_ability->GetColorType();
                    if (color_type == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_RGBW) {
                        auto ability = dynamic_cast<DmxColorAbilityRGB*>(color_ability);
                        ability->SetGreenChannel(channel.channelStart);
                    }
                }
            } else if (channel.attribute == "ColorRGB_Blue" || channel.attribute == "ColorAdd_B") {
                if (mh->HasColorAbility()) {
                    DmxColorAbility* color_ability = mh->GetColorAbility();
                    DmxColorAbility::DMX_COLOR_TYPE color_type = color_ability->GetColorType();
                    if (color_type == DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_RGBW) {
                        auto ability = dynamic_cast<DmxColorAbilityRGB*>(color_ability);
                        ability->SetBlueChannel(channel.channelStart);
                    }
                }
            } else if (channel.attribute == "Shutter" || channel.attribute == "Shutter1") {
                if (mh->HasShutterAbility()) {
                    MapShutterChannel(mh->GetShutterAbility(), channel);
                }
            } else if (channel.attribute == "Dimmer") {
                if (mh->HasDimmerAbility()) {
                    mh->GetDimmerAbility()->SetDimmerChannel(channel.channelStart);
                }
            } else if (mh->HasOpticsAbility() && (channel.attribute == "Zoom" || channel.attribute == "Iris" ||
                                                 StartsWith(channel.attribute, "Focus") || StartsWith(channel.attribute, "Frost"))) {
                DmxOpticsAbility::Feature feature = DmxOpticsAbility::Feature::Zoom;
                if (channel.attribute == "Iris") {
                    feature = DmxOpticsAbility::Feature::Iris;
                } else if (StartsWith(channel.attribute, "Focus")) {
                    feature = DmxOpticsAbility::Feature::Focus;
                } else if (StartsWith(channel.attribute, "Frost")) {
                    feature = DmxOpticsAbility::Feature::Frost;
                }
                // first of a kind wins (Focus1 over Focus2, ...)
                if (!mh->GetOpticsAbility()->Get(feature).IsSet()) {
                    MapOpticsChannel(mh->GetOpticsAbility(), feature, channel);
                }
            } else if (bool rotation = false; mh->HasGoboAbility() && GoboWheelFor(channel.attribute, rotation) >= 0) {
                DmxGoboWheel& wheel = mh->GetGoboAbility()->GetWheel(GoboWheelFor(channel.attribute, rotation));
                if (rotation) {
                    MapGoboRotation(wheel, channel);
                } else {
                    MapGoboChannel(wheel, channel, gdtfData);
                }
            }
            // Setup node names for this channel
            for (int i = 0; i < channel.channels; ++i) {
                int nodeIndex = channel.channelStart + i - 1;
                if (nodeIndex >= 0 && nodeIndex < (int)nodeNames.size()) {
                    if (channel.channels == 1) {
                        nodeNames[nodeIndex] = channel.attribute;
                    } else {
                        nodeNames[nodeIndex] = fmt::format("{}-{}", channel.attribute, i + 1);
                    }
                }
            }
            // Add state information for channels with values
            if (!channel.values.empty()) {
                std::map<std::string, std::string> states;
                int stateNum = 1;
                for (const auto& value : channel.values) {
                    states[fmt::format("s{}-Name", stateNum)] = value.description;
                    states[fmt::format("s{}", stateNum)] = std::to_string(channel.channelStart);
                    states[fmt::format("s{}-Color", stateNum)] = fmt::format("#{:02x}{:02x}{:02x}", value.low, value.low, value.low);
                    stateNum++;
                }
                stateInfo[channel.attribute] = states;
            }
        }
        // Set node names
        std::string nodeNamesStr;
        for (const auto& name : nodeNames) {
            if (!nodeNamesStr.empty()) {
                nodeNamesStr += ",";
            }
            nodeNamesStr += name;
        }
        model->SetNodeNames(nodeNamesStr);
        // Set state information using the FaceStateData object
        if (!stateInfo.empty()) {
            model->SetStateInfo(stateInfo);
            model->UpdateStateInfoNodes();
        }
        model->Selected(true);
        return model;
    }
} // namespace XmlSerialize
