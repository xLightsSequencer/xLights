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
#include "../models/DMX/DmxLightBar.h"
#include "../models/DMX/DmxPresetAbility.h"
#include "../models/DMX/DmxColorAbility.h"
#include "../models/DMX/DmxColorAbilityCMY.h"
#include "../models/DMX/DmxColorAbilityRGB.h"
#include "../models/DMX/DmxColorAbilityWheel.h"
#include "../models/DMX/DmxShutterAbility.h"
#include "../models/DMX/DmxDimmerAbility.h"
#include "../models/DMX/DmxOpticsAbility.h"
#include "../models/DMX/DmxGoboAbility.h"
#include "../models/DMX/DmxGoboImages.h"
#include "../models/DMX/DmxPrismAbility.h"
#include "../models/ModelManager.h"
#include "../render/UICallbacks.h"
#include "../utils/TraceLog.h"
#include "../utils/string_utils.h"
#include "UtilFunctions.h"
#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cmath>
#include <filesystem>
#include <functional>
#include <list>
#include <map>
#include <set>
#include <fstream>
#include <string_view>
#include <spdlog/fmt/fmt.h>

namespace XmlSerialize {
    // Helper function to parse value from GDTF format
    // "value/bytes" scaled to a channel of the given width (1 to 4 bytes)
    static int64_t ParseDmxValue(const std::string& s, int channels) {
        auto slashPos = s.find('/');
        if (slashPos == std::string::npos) {
            return 0;
        }
        const int bytes = (int)std::strtol(s.c_str() + slashPos + 1, nullptr, 10);
        if (bytes < 1 || bytes > 4) {
            return 0;
        }
        int64_t value = std::strtoll(s.substr(0, slashPos).c_str(), nullptr, 10);
        const int width = std::clamp(channels, 1, 4);
        if (width > bytes) {
            value <<= 8 * (width - bytes);
        } else {
            value >>= 8 * (bytes - width);
        }
        return value;
    }
    static int Dmx8(int64_t value, int channels) {
        return (int)std::clamp<int64_t>(value >> (8 * (std::clamp(channels, 1, 4) - 1)), 0, 255);
    }
    // Helper function to parse a DMX channel from XML
    static DMXChannelInfo ParseDmxChannel(pugi::xml_node channelNode) {
        DMXChannelInfo info;
        std::string offset = channelNode.attribute("Offset").as_string();
        std::vector<std::string> os;
        Split(offset, ',', os);
        for (const auto& o : os) {
            char* end = nullptr;
            const long v = std::strtol(o.c_str(), &end, 10);
            if (end == o.c_str() || v <= 0) {
                info.offsets.clear();
                break;
            }
            info.offsets.push_back((int)v);
        }
        if (!info.offsets.empty()) {
            info.channelStart = info.offsets.front();
            info.channels = (int)info.offsets.size();
        } else {
            info.isVirtual = true;
        }
        info.geometry = channelNode.attribute("Geometry").as_string();
        // the named channel sets of each function, at the channel's resolution
        std::vector<std::list<DMXChannelValue>> named;
        for (pugi::xml_node nn = channelNode.first_child(); nn; nn = nn.next_sibling()) {
            if (std::string_view(nn.name()) == "LogicalChannel") {
                info.attribute = nn.attribute("Attribute").as_string();
                for (pugi::xml_node nnn = nn.first_child(); nnn; nnn = nnn.next_sibling()) {
                    if (std::string_view(nnn.name()) == "ChannelFunction") {
                        DMXChannelFunction fn;
                        fn.attribute = nnn.attribute("Attribute").as_string();
                        fn.name = nnn.attribute("Name").as_string();
                        fn.wheel = nnn.attribute("Wheel").as_string();
                        fn.dmxFrom = Dmx8(ParseDmxValue(nnn.attribute("DMXFrom").as_string(), info.channels), info.channels);
                        fn.physicalFrom = nnn.attribute("PhysicalFrom").as_float(0.0f);
                        fn.physicalTo = nnn.attribute("PhysicalTo").as_float(1.0f);
                        fn.modeMaster = nnn.attribute("ModeMaster").as_string();
                        if (!fn.modeMaster.empty()) {
                            fn.modeFrom = ParseDmxValue(nnn.attribute("ModeFrom").as_string(), 4);
                        }
                        if (pugi::xml_attribute d = nnn.attribute("Default"); d && info.channels > 0) {
                            fn.defaultValue = Dmx8(ParseDmxValue(d.as_string(), info.channels), info.channels);
                        }
                        named.emplace_back();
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
                                const int64_t low = ParseDmxValue(nnnn.attribute("DMXFrom").as_string(), info.channels);
                                pugi::xml_node nextNode = nnnn.next_sibling();
                                const int64_t high = nextNode ? ParseDmxValue(nextNode.attribute("DMXFrom").as_string(), info.channels) - 1 : low;
                                value.low = (int)std::min<int64_t>(low, INT_MAX);
                                value.high = (int)std::min<int64_t>(high, INT_MAX);
                                // unnamed slot sets aren't useful as states
                                if (!nName.empty()) {
                                    named.back().push_back(value);
                                }
                                DMXChannelValue set8 = value;
                                set8.low = Dmx8(low, info.channels);
                                set8.high = Dmx8(high, info.channels);
                                fn.sets.push_back(set8);
                            }
                        }
                        info.functions.push_back(fn);
                    }
                }
            }
        }
        // Functions that depend on a mode master come in groups, one per
        // master range (or per master function), each restarting at DMX 0.
        // Keep one group: the master's lowest range, its usual default, and
        // of masters tied there the first listed. Functions that would then
        // start where a kept one already does are dropped (placeholders such
        // as NoFeature for the other modes).
        const DMXChannelFunction* group = nullptr;
        for (const auto& fn : info.functions) {
            if (!fn.modeMaster.empty() && (group == nullptr || fn.modeFrom < group->modeFrom)) {
                group = &fn;
            }
        }
        const std::string master = group != nullptr ? group->modeMaster : std::string();
        const int64_t mode = group != nullptr ? group->modeFrom : 0;
        std::vector<DMXChannelFunction> kept;
        for (size_t i = 0; i < info.functions.size(); ++i) {
            auto& fn = info.functions[i];
            if (!fn.modeMaster.empty() && (fn.modeMaster != master || fn.modeFrom != mode)) {
                continue;
            }
            if (group != nullptr && std::any_of(kept.begin(), kept.end(), [&](const DMXChannelFunction& k) { return k.dmxFrom == fn.dmxFrom; })) {
                continue;
            }
            kept.push_back(std::move(fn));
            info.values.splice(info.values.end(), named[i]);
        }
        info.functions = std::move(kept);
        // Where the fixture rests: GDTF 1.0 gives the channel a Default; 1.1
        // gives each function one and names the first to use (InitialFunction
        // "Geometry_Attribute.Logical.Function", else the first function).
        if (pugi::xml_attribute d = channelNode.attribute("Default"); d && info.channels > 0) {
            info.defaultValue = Dmx8(ParseDmxValue(d.as_string(), info.channels), info.channels);
        } else if (!info.functions.empty()) {
            const std::string initial = channelNode.attribute("InitialFunction").as_string();
            const std::string initialName = initial.substr(initial.rfind('.') == std::string::npos ? 0 : initial.rfind('.') + 1);
            const DMXChannelFunction* first = &info.functions.front();
            for (const auto& fn : info.functions) {
                if (!initialName.empty() && fn.name == initialName) {
                    first = &fn;
                    break;
                }
            }
            info.defaultValue = first->defaultValue;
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
    bool PositionOffset(const std::string& matrix, float& x, float& y) {
        std::vector<float> v;
        const char* p = matrix.c_str();
        while (*p != 0) {
            if (*p == '-' || *p == '+' || *p == '.' || std::isdigit((unsigned char)*p)) {
                char* end = nullptr;
                const float f = std::strtof(p, &end);
                if (end == p) {
                    ++p;
                    continue;
                }
                v.push_back(f);
                p = end;
            } else {
                ++p;
            }
        }
        if (v.size() != 16) {
            return false;
        }
        x = v[3];
        y = v[7];
        if (x == 0.0f && y == 0.0f) {
            x = v[12];
            y = v[13];
        }
        return true;
    }

    static bool IsColorAttribute(const std::string& a) {
        return a.rfind("ColorAdd_", 0) == 0 || a.rfind("ColorRGB_", 0) == 0;
    }

    // The cells a mode's channels are spread over. A GeometryReference
    // repeats a geometry whose channels are written once (offsets from 1)
    // at its Break's DMXOffset: each such channel becomes one per repeat.
    // Without references, sibling geometries that each have the same
    // colour channels (Pixel 1, Pixel 2...) are the cells.
    static void SpreadOverCells(pugi::xml_node root, GdtfModelData& data) {
        std::map<std::string, std::string> topOf; // geometry -> its top-level geometry
        std::map<std::string, std::pair<float, float>> positionOf;
        std::vector<GdtfCell> refs;
        std::function<void(pugi::xml_node, const std::string&)> walk = [&](pugi::xml_node node, const std::string& top) {
            for (pugi::xml_node c = node.first_child(); c; c = c.next_sibling()) {
                const std::string_view kind = c.name();
                const std::string name = c.attribute("Name").as_string();
                float x = 0.0f;
                float y = 0.0f;
                const bool hasPos = PositionOffset(c.attribute("Position").as_string(), x, y);
                if (kind == "GeometryReference") {
                    pugi::xml_node brk = c.child("Break");
                    if (!brk) {
                        continue;
                    }
                    GdtfCell cell;
                    cell.name = name;
                    cell.geometry = c.attribute("Geometry").as_string();
                    cell.dmxOffset = std::max(1, brk.attribute("DMXOffset").as_int(1));
                    cell.hasPosition = hasPos;
                    cell.x = x;
                    cell.y = y;
                    refs.push_back(cell);
                    continue;
                }
                if (!name.empty()) {
                    const std::string t = top.empty() ? name : top;
                    topOf.emplace(name, t);
                    if (hasPos) {
                        positionOf.emplace(name, std::make_pair(x, y));
                    }
                    walk(c, t);
                }
            }
        };
        for (pugi::xml_node ft = root.child("FixtureType"); ft; ft = ft.next_sibling("FixtureType")) {
            for (pugi::xml_node g = ft.child("Geometries"); g; g = g.next_sibling("Geometries")) {
                walk(g, std::string());
            }
        }
        auto templateOf = [&](const std::string& geometry) {
            auto it = topOf.find(geometry);
            return it == topOf.end() ? geometry : it->second;
        };

        if (!refs.empty()) {
            std::set<std::string> written;
            for (const auto& ch : data.channels) {
                written.insert(templateOf(ch.geometry));
            }
            std::vector<GdtfCell> used;
            for (const auto& r : refs) {
                if (written.count(r.geometry) != 0) {
                    used.push_back(r);
                }
            }
            std::stable_sort(used.begin(), used.end(), [](const GdtfCell& a, const GdtfCell& b) { return a.dmxOffset < b.dmxOffset; });
            if (!used.empty()) {
                std::list<DMXChannelInfo> spread;
                for (const auto& ch : data.channels) {
                    const std::string t = templateOf(ch.geometry);
                    bool repeated = false;
                    for (size_t i = 0; i < used.size(); ++i) {
                        if (used[i].geometry != t) {
                            continue;
                        }
                        repeated = true;
                        DMXChannelInfo copy = ch;
                        copy.cell = (int)i;
                        if (!copy.isVirtual) {
                            for (auto& o : copy.offsets) {
                                o += used[i].dmxOffset - 1;
                            }
                            copy.channelStart = copy.offsets.front();
                        }
                        spread.push_back(std::move(copy));
                    }
                    if (!repeated) {
                        spread.push_back(ch);
                    }
                }
                data.channels = std::move(spread);
                data.cells = std::move(used);
                return;
            }
        }

        // Sibling geometries with the same colour channels.
        std::map<std::string, std::vector<std::pair<std::string, int>>> signature;
        std::map<std::string, int> firstChannel;
        for (const auto& ch : data.channels) {
            if (ch.IsVirtual() || ch.geometry.empty()) {
                continue;
            }
            signature[ch.geometry].emplace_back(ch.attribute, ch.channels);
            auto [it, added] = firstChannel.emplace(ch.geometry, ch.channelStart);
            if (!added) {
                it->second = std::min(it->second, ch.channelStart);
            }
        }
        std::map<std::vector<std::pair<std::string, int>>, std::vector<std::string>> groups;
        for (auto& [geometry, sig] : signature) {
            if (std::none_of(sig.begin(), sig.end(), [](const auto& a) { return IsColorAttribute(a.first); })) {
                continue;
            }
            std::sort(sig.begin(), sig.end());
            groups[sig].push_back(geometry);
        }
        const std::vector<std::string>* best = nullptr;
        for (const auto& [sig, geometries] : groups) {
            if (geometries.size() >= 2 && (best == nullptr || geometries.size() > best->size())) {
                best = &geometries;
            }
        }
        if (best == nullptr) {
            return;
        }
        std::vector<std::string> order = *best;
        std::stable_sort(order.begin(), order.end(), [&](const std::string& a, const std::string& b) { return firstChannel[a] < firstChannel[b]; });
        for (const auto& geometry : order) {
            GdtfCell cell;
            cell.name = geometry;
            cell.geometry = geometry;
            cell.dmxOffset = firstChannel[geometry];
            if (auto it = positionOf.find(geometry); it != positionOf.end()) {
                cell.hasPosition = true;
                cell.x = it->second.first;
                cell.y = it->second.second;
            }
            data.cells.push_back(cell);
        }
        for (auto& ch : data.channels) {
            auto it = std::find(order.begin(), order.end(), ch.geometry);
            if (it != order.end() && !ch.IsVirtual()) {
                ch.cell = (int)(it - order.begin());
            }
        }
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
                        s.color = slot.attribute("Color").as_string();
                        std::vector<std::pair<float, float>> offsets;
                        for (pugi::xml_node f = slot.child("Facet"); f; f = f.next_sibling("Facet")) {
                            ++s.facets;
                            float x = 0.0f, y = 0.0f;
                            if (FacetOffset(f.attribute("Rotation").as_string(), x, y)) {
                                offsets.emplace_back(x, y);
                            }
                        }
                        s.facetsInLine = (int)offsets.size() == s.facets && FacetOffsetsInLine(offsets);
                        slots.push_back(s);
                    }
                }
            }
        }
        // Parse channels for the selected mode
        outData.totalChannels = 0;
        outData.isMovingHead = false;
        outData.channels.clear();
        outData.cells.clear();
        for (pugi::xml_node n = modes[selectedMode].first_child(); n; n = n.next_sibling()) {
            if (std::string_view(n.name()) == "DMXChannels") {
                for (pugi::xml_node nn = n.first_child(); nn; nn = nn.next_sibling()) {
                    if (std::string_view(nn.name()) == "DMXChannel") {
                        outData.channels.push_back(ParseDmxChannel(nn));
                    }
                }
            }
        }
        SpreadOverCells(root, outData);
        for (const auto& channelInfo : outData.channels) {
            outData.totalChannels = std::max(outData.totalChannels, channelInfo.channelStart + channelInfo.channels - 1);
            outData.isMovingHead |= channelInfo.IsMovingHead();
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
        c.fine = channel.Fine();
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

    bool FacetOffset(const std::string& rotation, float& x, float& y) {
        float m[9];
        int n = 0;
        const char* c = rotation.c_str();
        while (*c != 0 && n < 9) {
            if (*c == '-' || *c == '+' || *c == '.' || std::isdigit((unsigned char)*c)) {
                char* end = nullptr;
                m[n++] = std::strtof(c, &end);
                if (end == c) {
                    return false;
                }
                c = end;
            } else {
                ++c;
            }
        }
        if (n != 9) {
            return false;
        }
        if (m[2] != 0.0f || m[5] != 0.0f) {
            x = m[2];
            y = m[5];
        } else {
            x = m[6];
            y = m[7];
        }
        return true;
    }

    bool FacetOffsetsInLine(const std::vector<std::pair<float, float>>& offsets) {
        if (offsets.size() < 3) {
            return false;
        }
        size_t a = 0, b = 0;
        float span2 = 0.0f;
        for (size_t i = 0; i < offsets.size(); ++i) {
            for (size_t j = i + 1; j < offsets.size(); ++j) {
                float dx = offsets[j].first - offsets[i].first;
                float dy = offsets[j].second - offsets[i].second;
                if (dx * dx + dy * dy > span2) {
                    span2 = dx * dx + dy * dy;
                    a = i;
                    b = j;
                }
            }
        }
        if (span2 < 1e-6f) {
            return false;
        }
        const float span = std::sqrt(span2);
        const float ux = (offsets[b].first - offsets[a].first) / span;
        const float uy = (offsets[b].second - offsets[a].second) / span;
        for (const auto& p : offsets) {
            float off = std::fabs((p.first - offsets[a].first) * uy - (p.second - offsets[a].second) * ux);
            if (off > span * 0.05f) {
                return false;
            }
        }
        return true;
    }

    int ExtractGdtfWheelMedia(GdtfModelData& data,
                              const std::map<std::string, std::vector<uint8_t>>& wheelFiles,
                              const std::string& showDir) {
        if (showDir.empty()) {
            return 0;
        }
        std::string folder = data.fixtureName;
        for (auto& ch : folder) {
            if (!std::isalnum((unsigned char)ch) && ch != ' ' && ch != '-' && ch != '_' && ch != '.') {
                ch = '_';
            }
        }
        // "..", or trailing dots Windows drops, would name a folder outside gobos/
        const auto first = folder.find_first_not_of(". ");
        folder = first == std::string::npos ? std::string("fixture") : folder.substr(first, folder.find_last_not_of(". ") - first + 1);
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
                    static const std::set<std::string> imageTypes = { ".png", ".jpg", ".jpeg", ".bmp", ".gif", ".svg" };
                    if (fp.stem().string() != slot.mediaFileName || bytes.empty() || !imageTypes.contains(ext)) {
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
        if (saved > 0) {
            // a re-import may have rewritten files already in the cache
            DmxGoboImages::ClearCache();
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
        if (rest == "Pos" || rest == "PosRotate") {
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

    // <x>Pos indexes (degrees); <x>PosRotate spins, its physical values an
    // angular speed in degrees per second. Used for gobos and prisms.
    static void MapRotation(int& rotation_channel, int& rotation_fine, std::vector<DmxChannelRange>& rotations, const DMXChannelInfo& channel, int max_ranges) {
        rotation_channel = channel.channelStart;
        rotation_fine = channel.Fine();
        for (const auto& fn : channel.functions) {
            if ((int)rotations.size() >= max_ranges) {
                break;
            }
            DmxChannelRange r;
            r.dmx_min = fn.dmxFrom;
            r.dmx_max = fn.dmxTo;
            const bool hasPhys = fn.physicalFrom != fn.physicalTo && std::max(std::abs(fn.physicalFrom), std::abs(fn.physicalTo)) > 1.0f;
            if (fn.attribute.ends_with("PosRotate")) {
                r.type = (int)DmxRotationType::Spin;
                if (hasPhys) {
                    r.phys_from = fn.physicalFrom / 6.0f;
                    r.phys_to = fn.physicalTo / 6.0f;
                } else {
                    bool ccw = ContainsNoCase(fn.name, "ccw") || ContainsNoCase(fn.name, "counter");
                    r.phys_from = ccw ? -1.0f : 1.0f;
                    r.phys_to = ccw ? -60.0f : 60.0f;
                }
            } else if (fn.attribute.ends_with("Pos")) {
                r.type = (int)DmxRotationType::Index;
                r.phys_from = hasPhys ? fn.physicalFrom : 0.0f;
                r.phys_to = hasPhys ? fn.physicalTo : 360.0f;
            } else {
                continue;
            }
            rotations.push_back(r);
        }
    }

    static void MapGoboRotation(DmxGoboWheel& wheel, const DMXChannelInfo& channel) {
        MapRotation(wheel.rotation_channel, wheel.rotation_fine, wheel.rotations, channel, DmxGoboAbility::MAX_RANGES);
    }

    // Prism1 selects a prism wheel slot (its Facet count); Prism1Pos and
    // Prism1PosRotate turn it.
    static void MapPrismChannel(DmxPrism& prism, const DMXChannelInfo& channel, const GdtfModelData& data) {
        prism.channel = channel.channelStart;
        std::set<int> seen;
        for (const auto& fn : channel.functions) {
            if (fn.attribute != channel.attribute) {
                continue;
            }
            auto wit = data.wheels.find(fn.wheel.empty() ? channel.attribute : fn.wheel);
            int setNumber = 0;
            for (const auto& set : fn.sets) {
                ++setNumber;
                int key = set.wheelSlot > 0 ? set.wheelSlot : setNumber;
                if (seen.count(key) || (int)prism.slots.size() >= DmxPrismAbility::MAX_SLOTS) {
                    continue;
                }
                seen.insert(key);
                const GdtfWheelSlot* ws = nullptr;
                if (wit != data.wheels.end() && key >= 1 && key <= (int)wit->second.size()) {
                    ws = &wit->second[key - 1];
                }
                DmxPrismSlot s;
                s.dmx_min = set.low;
                s.dmx_max = std::max(set.low, set.high);
                s.name = ws != nullptr && !ws->name.empty() ? ws->name : (!set.description.empty() ? set.description : "Slot " + std::to_string(key));
                s.facets = ws != nullptr ? std::min(ws->facets, DmxPrismAbility::MAX_FACETS) : 0;
                if (s.facets < 2) {
                    // no facets listed: take the count from a name like "3-facet"
                    s.facets = 0;
                    for (size_t c = 0; c < s.name.size(); ++c) {
                        if (std::isdigit((unsigned char)s.name[c])) {
                            int n = (int)std::strtol(s.name.c_str() + c, nullptr, 10);
                            if (n >= 2 && n <= DmxPrismAbility::MAX_FACETS) {
                                s.facets = n;
                            }
                            break;
                        }
                    }
                }
                s.linear = (ws != nullptr && ws->facetsInLine) || ContainsNoCase(s.name, "linear");
                prism.slots.push_back(s);
            }
        }
        // a prism function without slot sets: one range that is the prism in
        if (prism.slots.empty()) {
            for (const auto& fn : channel.functions) {
                if (fn.attribute != channel.attribute || (int)prism.slots.size() >= DmxPrismAbility::MAX_SLOTS) {
                    continue;
                }
                DmxPrismSlot s;
                s.name = fn.name.empty() ? "Prism" : fn.name;
                s.facets = 3;
                s.dmx_min = fn.dmxFrom;
                s.dmx_max = fn.dmxTo;
                prism.slots.push_back(s);
            }
        }
    }

    // CIE x,y,Y to an sRGB colour at full brightness (white if unreadable).
    static xlColor CieToColor(const std::string& xyY) {
        std::vector<std::string> parts;
        Split(xyY, ',', parts);
        if (parts.size() < 2) {
            return xlWHITE;
        }
        float x = (float)std::strtod(parts[0].c_str(), nullptr);
        float y = (float)std::strtod(parts[1].c_str(), nullptr);
        if (y <= 0.0001f) {
            return xlWHITE;
        }
        float X = x / y;
        float Z = (1.0f - x - y) / y;
        float lin[3] = { 3.2406f * X - 1.5372f - 0.4986f * Z,
                         -0.9689f * X + 1.8758f + 0.0415f * Z,
                         0.0557f * X - 0.2040f + 1.0570f * Z };
        float mx = std::max({ lin[0], lin[1], lin[2], 0.0001f });
        uint8_t out[3];
        for (int i = 0; i < 3; ++i) {
            float v = std::clamp(lin[i] / mx, 0.0f, 1.0f);
            v = v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
            out[i] = (uint8_t)std::lround(v * 255.0f);
        }
        return xlColor(out[0], out[1], out[2]);
    }

    // Color1 selects colour wheel slots (each slot's Color is the filter);
    // Color1WheelSpin scrolls the wheel. Sets named like "Red/Blue" or "split"
    // mean the wheel stops between slots.
    static void MapColorWheel(DmxColorAbilityWheel& wheel, const DMXChannelInfo& channel, const GdtfModelData& data) {
        wheel.SetWheelChannel(channel.channelStart);
        wheel.ClearColors();
        wheel.GetScrolls().clear();
        bool split = false;
        std::set<int> seen;
        for (const auto& fn : channel.functions) {
            const bool spin = fn.attribute.find("Spin") != std::string::npos;
            if (spin) {
                if ((int)wheel.GetScrolls().size() >= DmxColorAbilityWheel::MAX_SCROLLS) {
                    continue;
                }
                DmxChannelRange r;
                r.type = (int)DmxRotationType::Spin;
                r.dmx_min = fn.dmxFrom;
                r.dmx_max = fn.dmxTo;
                const bool hasPhys = fn.physicalFrom != fn.physicalTo && std::max(std::abs(fn.physicalFrom), std::abs(fn.physicalTo)) > 1.0f;
                if (hasPhys) {
                    r.phys_from = fn.physicalFrom / 6.0f;
                    r.phys_to = fn.physicalTo / 6.0f;
                } else {
                    bool ccw = ContainsNoCase(fn.name, "ccw") || ContainsNoCase(fn.name, "counter") || ContainsNoCase(fn.name, "reverse");
                    r.phys_from = ccw ? -1.0f : 1.0f;
                    r.phys_to = ccw ? -30.0f : 30.0f;
                }
                wheel.GetScrolls().push_back(r);
                continue;
            }
            if (fn.attribute != channel.attribute) {
                continue;
            }
            auto wit = data.wheels.find(fn.wheel.empty() ? channel.attribute : fn.wheel);
            for (const auto& set : fn.sets) {
                if (set.description.find('/') != std::string::npos || ContainsNoCase(set.description, "split") || ContainsNoCase(set.description, "half")) {
                    split = true;
                }
                if (set.wheelSlot <= 0 || seen.count(set.wheelSlot) || (int)wheel.GetColorWheelColorSize() >= DmxColorAbilityWheel::MAX_COLORS) {
                    continue;
                }
                seen.insert(set.wheelSlot);
                xlColor c = xlWHITE;
                if (wit != data.wheels.end() && set.wheelSlot <= (int)wit->second.size() && !wit->second[set.wheelSlot - 1].color.empty()) {
                    c = CieToColor(wit->second[set.wheelSlot - 1].color);
                }
                wheel.AddWheelColor(c, (uint8_t)std::clamp((set.low + std::max(set.low, set.high)) / 2, 0, 255));
            }
        }
        wheel.SetSplit(split);
    }

    // Cyan, magenta, yellow mixing: 0, 1, 2; -1 otherwise. GDTF 1.0 files
    // name them ColorRGB_Cyan... rather than ColorSub_C...
    static int CmyIndex(const std::string& attribute) {
        if (attribute == "ColorSub_C" || attribute == "ColorRGB_Cyan") {
            return 0;
        }
        if (attribute == "ColorSub_M" || attribute == "ColorRGB_Magenta") {
            return 1;
        }
        if (attribute == "ColorSub_Y" || attribute == "ColorRGB_Yellow") {
            return 2;
        }
        return -1;
    }

    // Pan/tilt: both channels, and the travel from the function's physical
    // range (e.g. -270..270 degrees). Home goes at the fixture's 0 degrees,
    // so the Moving Head effect's 0 is the fixture's own, and the limits
    // stop at the ends of the travel; Orient Zero makes the preview agree.
    static void MapMotor(DmxMotor* motor, const DMXChannelInfo& channel) {
        motor->SetChannelCoarse(channel.channelStart);
        motor->SetChannelFine(channel.Fine());
        for (const auto& fn : channel.functions) {
            if (fn.attribute != channel.attribute) {
                continue;
            }
            const float lo = std::min(fn.physicalFrom, fn.physicalTo);
            const float hi = std::max(fn.physicalFrom, fn.physicalTo);
            // 0..1 is GDTF's default: no travel given
            if (hi - lo < 10.0f || hi - lo > 3600.0f || lo > 0.0f || hi < 0.0f) {
                break;
            }
            const bool reverse = fn.physicalTo < fn.physicalFrom;
            const int home = (int)std::lround(reverse ? hi : -lo);
            motor->SetRangeOfMOtion(hi - lo);
            motor->SetReverse(reverse);
            motor->Init();
            motor->SetOrientHome(home);
            motor->SetOrientZero(reverse ? -home : home);
            motor->SetMinLimit((int)std::lround(lo));
            motor->SetMaxLimit((int)std::lround(hi));
            break;
        }
    }

    // A cell channel's letter in a light bar's cell string.
    static char CellLetterFor(const std::string& a) {
        if (a == "ColorAdd_R" || a == "ColorRGB_Red") return 'R';
        if (a == "ColorAdd_G" || a == "ColorRGB_Green") return 'G';
        if (a == "ColorAdd_B" || a == "ColorRGB_Blue") return 'B';
        if (a == "ColorAdd_W" || a == "ColorAdd_WW" || a == "ColorAdd_CW") return 'W';
        if (a == "ColorAdd_A") return 'A';
        if (a == "ColorAdd_UV") return 'U';
        if (a == "Dimmer") return 'D';
        if (a == "Shutter" || a == "Shutter1" || a == "StrobeFrequency") return 'S';
        if (a == "Tilt") return 'T';
        if (a == "Zoom") return 'Z';
        return '-';
    }

    // A fixture-wide channel's letter: the light bar drives only these.
    static char FixtureLetterFor(const std::string& a) {
        const char l = CellLetterFor(a);
        return l == 'D' || l == 'S' || l == 'T' || l == 'Z' ? l : '-';
    }

    static void AddChannelStates(FaceStateData& stateInfo, const DMXChannelInfo& channel) {
        if (channel.values.empty()) {
            return;
        }
        std::map<std::string, std::string> states;
        states["Type"] = "NodeRange";
        states["CustomColors"] = "1";
        int stateNum = 1;
        for (const auto& value : channel.values) {
            states[fmt::format("s{}-Name", stateNum)] = value.description;
            states[fmt::format("s{}", stateNum)] = std::to_string(channel.channelStart);
            const int level = Dmx8(value.low, channel.channels);
            states[fmt::format("s{}-Color", stateNum)] = fmt::format("#{:02x}{:02x}{:02x}", level, level, level);
            stateNum++;
        }
        stateInfo[channel.attribute] = states;
    }

    Model* CreateLightBarFromGdtfData(const GdtfModelData& d, ModelManager& modelManager, const std::string& startChannel) {
        const int n = (int)d.cells.size();
        if (n < 2 || n > DmxLightBar::kMaxCells || d.totalChannels <= 0) {
            return nullptr;
        }
        // Every byte of the mode: who it belongs to and what it does.
        struct Byte {
            const DMXChannelInfo* channel = nullptr;
            int index = 0;  // byte of the channel, 0 = coarse
            int coarse = 0; // the channel's coarse byte
            char letter = '-';
        };
        std::vector<std::map<int, Byte>> cellBytes((size_t)n);
        std::map<int, Byte> fixtureBytes;
        std::set<int> taken;
        for (const auto& ch : d.channels) {
            if (ch.IsVirtual()) {
                continue;
            }
            if (ch.attribute == "Pan" || ch.cell >= n) {
                return nullptr;
            }
            const char letter = ch.cell >= 0 ? CellLetterFor(ch.attribute) : FixtureLetterFor(ch.attribute);
            for (size_t b = 0; b < ch.offsets.size(); ++b) {
                const int at = ch.offsets[b];
                if (at <= 0 || at > d.totalChannels || !taken.insert(at).second) {
                    return nullptr;
                }
                Byte byte{ &ch, (int)b, ch.offsets.front(), letter };
                (ch.cell >= 0 ? cellBytes[(size_t)ch.cell] : fixtureBytes)[at] = byte;
            }
        }
        // Each cell's bytes from its first: the same in every cell.
        std::vector<int> start((size_t)n);
        for (int i = 0; i < n; ++i) {
            if (cellBytes[(size_t)i].empty()) {
                return nullptr;
            }
            start[(size_t)i] = cellBytes[(size_t)i].begin()->first;
        }
        auto shape = [&](int i) {
            std::vector<std::tuple<int, int, int, char>> v;
            for (const auto& [at, b] : cellBytes[(size_t)i]) {
                v.emplace_back(at - start[(size_t)i], b.index, b.coarse - start[(size_t)i], b.letter);
            }
            return v;
        };
        const auto first = shape(0);
        for (int i = 1; i < n; ++i) {
            if (shape(i) != first) {
                return nullptr;
            }
        }
        std::vector<int> order((size_t)n);
        for (int i = 0; i < n; ++i) {
            order[(size_t)i] = i;
        }
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return start[(size_t)a] < start[(size_t)b]; });
        const int base = start[(size_t)order[0]];
        const int span = std::get<0>(first.back()) + 1;
        auto evenly = [&](int stride) {
            for (int k = 0; k < n; ++k) {
                if (start[(size_t)order[(size_t)k]] != base + k * stride) {
                    return false;
                }
            }
            return true;
        };
        auto isFineOf = [](char coarse) { return coarse == 'D' || coarse == 'T' || coarse == 'Z'; };
        // Every cell's channels together (RGBRGB...), or every cell's first
        // channel then every cell's second (RR..GG..BB..).
        std::string letters;
        DmxLightBar::CellLayout layout = DmxLightBar::CellLayout::PerCell;
        const int stride = start[(size_t)order[1]] - base;
        if (stride >= span && evenly(stride)) {
            letters.assign((size_t)stride, '-');
            for (const auto& [rel, index, coarse, letter] : first) {
                if (index == 0) {
                    letters[(size_t)rel] = letter;
                } else if (index == 1 && rel == coarse + 1 && isFineOf(letter)) {
                    letters[(size_t)rel] = 'F';
                }
            }
        } else if (stride == 1 && evenly(1)) {
            layout = DmxLightBar::CellLayout::Grouped;
            for (const auto& entry : first) {
                if (std::get<0>(entry) % n != 0) {
                    return nullptr;
                }
            }
            letters.assign((size_t)((span - 1) / n + 1), '-');
            for (const auto& [rel, index, coarse, letter] : first) {
                if (index == 0) {
                    letters[(size_t)(rel / n)] = letter;
                } else if (index == 1 && rel == coarse + n && isFineOf(letter)) {
                    letters[(size_t)(rel / n)] = 'F';
                }
            }
        } else {
            return nullptr;
        }
        if ((int)letters.size() > DmxLightBar::kMaxLetters || letters.find_first_of("RGBWAU") == std::string::npos) {
            return nullptr;
        }
        const int blockEnd = base + n * (int)letters.size() - 1;
        if (blockEnd > d.totalChannels) {
            return nullptr;
        }
        // The fixture-wide channels before and after the cells; only the
        // first of each kind is driven.
        std::string before((size_t)(base - 1), '-');
        std::string after((size_t)(d.totalChannels - blockEnd), '-');
        if ((int)before.size() > DmxLightBar::kMaxLetters || (int)after.size() > DmxLightBar::kMaxLetters) {
            return nullptr;
        }
        auto letterAt = [&](int at) -> char& { return at < base ? before[(size_t)(at - 1)] : after[(size_t)(at - blockEnd - 1)]; };
        std::set<char> seen;
        for (const auto& [at, b] : fixtureBytes) {
            if (at >= base && at <= blockEnd) {
                return nullptr;
            }
            if (b.index == 0) {
                if (b.letter != '-' && seen.insert(b.letter).second) {
                    letterAt(at) = b.letter;
                }
            } else if (b.index == 1 && at == b.coarse + 1 && isFineOf(letterAt(b.coarse))) {
                letterAt(at) = 'F';
            }
        }

        Model* model = modelManager.CreateDefaultModel("DmxLightBar", startChannel);
        auto* lb = dynamic_cast<DmxLightBar*>(model);
        if (lb == nullptr) {
            delete model;
            return nullptr;
        }
        lb->SetCellLayout(layout);
        lb->SetCellChannels(letters);
        lb->SetChannelsBefore(before);
        lb->SetChannelsAfter(after);

        // The grid from where the cells sit, in DMX order: x across from the
        // left, y up from the bottom. Without positions, one row.
        lb->SetColumns(1);
        lb->SetRows(1);
        lb->SetColumns(n);
        lb->SetStartCorner(DmxLightBar::StartCorner::TopLeft);
        lb->SetZigZag(false);
        if (std::all_of(d.cells.begin(), d.cells.end(), [](const GdtfCell& c) { return c.hasPosition; })) {
            auto distinct = [&](auto get) {
                std::vector<float> v;
                for (const auto& c : d.cells) {
                    v.push_back(get(c));
                }
                std::sort(v.begin(), v.end());
                const float tol = std::max(1e-5f, 1e-3f * (v.back() - v.front()));
                std::vector<float> out;
                for (float f : v) {
                    if (out.empty() || f - out.back() > tol) {
                        out.push_back(f);
                    }
                }
                return std::make_pair(out, tol);
            };
            const auto [xs, xtol] = distinct([](const GdtfCell& c) { return c.x; });
            const auto [ys, ytol] = distinct([](const GdtfCell& c) { return c.y; });
            const int cols = (int)xs.size();
            const int rows = (int)ys.size();
            auto slot = [](const std::vector<float>& v, float f, float tol) {
                for (size_t i = 0; i < v.size(); ++i) {
                    if (std::abs(v[i] - f) <= tol) {
                        return (int)i;
                    }
                }
                return -1;
            };
            std::vector<std::pair<int, int>> where;
            std::set<std::pair<int, int>> used;
            for (int k = 0; k < n; ++k) {
                const GdtfCell& c = d.cells[(size_t)order[(size_t)k]];
                where.emplace_back(slot(xs, c.x, xtol), slot(ys, c.y, ytol));
                used.insert(where.back());
            }
            if (cols * rows == n && (int)used.size() == n && cols <= DmxLightBar::kMaxColumns && rows <= DmxLightBar::kMaxRows) {
                lb->SetColumns(1);
                lb->SetRows(rows);
                lb->SetColumns(cols);
                bool matched = false;
                for (int corner = 0; corner < 4 && !matched; ++corner) {
                    for (int zig = 0; zig < (rows > 1 ? 2 : 1) && !matched; ++zig) {
                        lb->SetStartCorner((DmxLightBar::StartCorner)corner);
                        lb->SetZigZag(zig == 1);
                        matched = true;
                        for (int k = 0; k < n && matched; ++k) {
                            int col = 0;
                            int row = 0;
                            lb->GetCellPosition(k, col, row);
                            matched = where[(size_t)k] == std::make_pair(col, row);
                        }
                    }
                }
                if (!matched) {
                    lb->SetColumns(1);
                    lb->SetRows(1);
                    lb->SetColumns(n);
                    lb->SetStartCorner(DmxLightBar::StartCorner::TopLeft);
                    lb->SetZigZag(false);
                }
            }
        }

        if (lb->GetNumCells() != n) {
            delete model;
            return nullptr;
        }

        // Tilt, zoom and the shutter from the first channel of each (the
        // fixture's own, else the first cell's).
        auto find = [&](char letter) -> const DMXChannelInfo* {
            const DMXChannelInfo* cellOne = nullptr;
            for (const auto& ch : d.channels) {
                if (ch.IsVirtual() || CellLetterFor(ch.attribute) != letter) {
                    continue;
                }
                if (ch.cell < 0) {
                    return &ch;
                }
                if (cellOne == nullptr && ch.cell == order[0]) {
                    cellOne = &ch;
                }
            }
            return cellOne;
        };
        if (const DMXChannelInfo* tilt = find('T')) {
            if (const DMXChannelFunction* fn = MainFunction(*tilt)) {
                const float range = std::abs(fn->physicalTo - fn->physicalFrom);
                if (range >= 2.0f) {
                    lb->SetTiltRange((int)std::lround(range));
                }
            }
        }
        if (const DMXChannelInfo* zoom = find('Z')) {
            if (const DMXChannelFunction* fn = MainFunction(*zoom)) {
                if (fn->physicalFrom != fn->physicalTo && std::max(fn->physicalFrom, fn->physicalTo) > 1.0f) {
                    lb->SetZoomAt0((int)std::lround(fn->physicalFrom));
                    lb->SetZoomAt255((int)std::lround(fn->physicalTo));
                }
            }
        }
        if (const DMXChannelInfo* shutter = find('S')) {
            MapShutterChannel(lb->GetShutterAbility(), *shutter);
        }

        // Fixture-wide channels the bar doesn't drive (mode, control,
        // macros) are held where the fixture rests.
        for (const auto& [at, b] : fixtureBytes) {
            if (b.index == 0 && letterAt(at) == '-' && b.channel->defaultValue > 0) {
                lb->GetPresetAbility()->AddPreset((uint16_t)at, (uint8_t)b.channel->defaultValue, b.channel->attribute);
            }
        }

        // Names: the light bar's own, and the GDTF attribute for the rest.
        std::vector<std::string> names = lb->GenerateNodeNames();
        std::vector<int> cellNumber((size_t)n);
        for (int k = 0; k < n; ++k) {
            cellNumber[(size_t)order[(size_t)k]] = k + 1;
        }
        auto nameRest = [&](const std::map<int, Byte>& bytes) {
            for (const auto& [at, b] : bytes) {
                if (at - 1 >= (int)names.size() || !names[(size_t)(at - 1)].empty()) {
                    continue;
                }
                std::string name = b.channel->channels > 1 ? fmt::format("{}-{}", b.channel->attribute, b.index + 1) : b.channel->attribute;
                if (b.channel->cell >= 0) {
                    name = fmt::format("Cell {} {}", cellNumber[(size_t)b.channel->cell], name);
                }
                names[(size_t)(at - 1)] = name;
            }
        };
        nameRest(fixtureBytes);
        for (const auto& bytes : cellBytes) {
            nameRest(bytes);
        }
        std::string joined;
        for (size_t i = 0; i < names.size(); ++i) {
            if (i > 0) {
                joined += ",";
            }
            joined += names[i];
        }
        lb->SetUpdateNodeNames(false);
        model->SetNodeNames(joined);
        return model;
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
        // Fixtures of repeated cells (LED bars, blinders, moving bars) are
        // light bars.
        if (Model* bar = CreateLightBarFromGdtfData(gdtfData, modelManager, startChannel)) {
            bar->SetHcenterPos(x);
            bar->SetVcenterPos(y);
            // As wide as the moving head would be (5 x the custom model),
            // and as tall as its cells need.
            const auto* lb = static_cast<DmxLightBar*>(bar);
            const float aspect = std::max(0.125f, (float)lb->GetRows() / (float)std::max(1, lb->GetColumns()));
            ((BoxedScreenLocation&)bar->GetModelScreenLocation()).SetScale(w * 5, w * 5 * aspect);
            bar->SetLayoutGroup(lg);
            if (!gdtfData.selectedMode.empty()) {
                bar->SetDescription("Mode: " + gdtfData.selectedMode);
            }
            FaceStateData stateInfo;
            for (const auto& channel : gdtfData.channels) {
                if (!channel.IsVirtual() && channel.cell < 0) {
                    AddChannelStates(stateInfo, channel);
                }
            }
            if (!stateInfo.empty()) {
                bar->SetStateInfo(stateInfo);
                bar->UpdateStateInfoNodes();
            }
            bar->Selected(true);
            return bar;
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
        // Colour: RGB mixing if the fixture has it, else CMY mixing, else a
        // colour wheel. The model has one colour ability, so a CMY spot's
        // wheel isn't mapped.
        bool rgb = false;
        bool cmy = false;
        bool hasWheel = false;
        for (const auto& channel : gdtfData.channels) {
            if (channel.IsVirtual()) {
                continue;
            }
            rgb |= channel.attribute == "ColorRGB_Red" || channel.attribute == "ColorRGB_Green" || channel.attribute == "ColorRGB_Blue" ||
                   channel.attribute == "ColorAdd_R" || channel.attribute == "ColorAdd_G" || channel.attribute == "ColorAdd_B";
            cmy |= CmyIndex(channel.attribute) >= 0;
            hasWheel |= channel.attribute == "Color1";
        }
        if (!rgb && cmy) {
            mh->InitColorAbility((int)DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_CMYW);
        } else if (!rgb && hasWheel) {
            mh->InitColorAbility((int)DmxColorAbility::DMX_COLOR_TYPE::DMX_COLOR_WHEEL);
        }
        // A new model comes with sample channels (pan 1, tilt 3, RGB 5-7);
        // only what the fixture has should be driven.
        mh->GetPanMotor()->SetChannelCoarse(0);
        mh->GetTiltMotor()->SetChannelCoarse(0);
        if (auto* sample = dynamic_cast<DmxColorAbilityRGB*>(mh->GetColorAbility()); sample != nullptr) {
            sample->SetRedChannel(0);
            sample->SetGreenChannel(0);
            sample->SetBlueChannel(0);
            sample->SetWhiteChannel(0);
        }
        // Setup node names and state info
        std::vector<std::string> nodeNames(gdtfData.totalChannels);
        FaceStateData stateInfo;
        // Process each channel
        for (const auto& channel : gdtfData.channels) {
            // a virtual channel has no DMX address to drive
            if (channel.IsVirtual()) {
                continue;
            }
            // Map standard DMX attributes to model attributes; a head with
            // repeated cells (pixel rings) gets its colours from the first.
            if (channel.cell > 0) {
            } else if (channel.attribute == "Pan") {
                MapMotor(mh->GetPanMotor(), channel);
            } else if (channel.attribute == "Tilt") {
                MapMotor(mh->GetTiltMotor(), channel);
            } else if (CmyIndex(channel.attribute) >= 0) {
                if (auto* ability = dynamic_cast<DmxColorAbilityCMY*>(mh->GetColorAbility()); ability != nullptr) {
                    const int c = CmyIndex(channel.attribute);
                    if (c == 0) {
                        ability->SetCyanChannel(channel.channelStart);
                    } else if (c == 1) {
                        ability->SetMagentaChannel(channel.channelStart);
                    } else {
                        ability->SetYellowChannel(channel.channelStart);
                    }
                }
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
            } else if (channel.attribute == "Color1") {
                if (auto* wheel = dynamic_cast<DmxColorAbilityWheel*>(mh->GetColorAbility()); wheel != nullptr) {
                    MapColorWheel(*wheel, channel, gdtfData);
                }
            } else if (channel.attribute == "Prism1" && mh->HasPrismAbility()) {
                MapPrismChannel(mh->GetPrismAbility()->Get(), channel, gdtfData);
            } else if ((channel.attribute == "Prism1Pos" || channel.attribute == "Prism1PosRotate") && mh->HasPrismAbility()) {
                DmxPrism& prism = mh->GetPrismAbility()->Get();
                MapRotation(prism.rotation_channel, prism.rotation_fine, prism.rotations, channel, DmxPrismAbility::MAX_RANGES);
            } else if (bool rotation = false; mh->HasGoboAbility() && GoboWheelFor(channel.attribute, rotation) >= 0) {
                DmxGoboWheel& wheel = mh->GetGoboAbility()->GetWheel(GoboWheelFor(channel.attribute, rotation));
                if (rotation) {
                    MapGoboRotation(wheel, channel);
                } else {
                    MapGoboChannel(wheel, channel, gdtfData);
                }
            }
            // Setup node names for this channel
            const std::string cellName = channel.cell >= 0 && channel.cell < (int)gdtfData.cells.size() ? gdtfData.cells[(size_t)channel.cell].name + " " : std::string();
            for (int i = 0; i < channel.channels; ++i) {
                int nodeIndex = channel.channelStart + i - 1;
                if (nodeIndex >= 0 && nodeIndex < (int)nodeNames.size()) {
                    if (channel.channels == 1) {
                        nodeNames[nodeIndex] = cellName + channel.attribute;
                    } else {
                        nodeNames[nodeIndex] = fmt::format("{}{}-{}", cellName, channel.attribute, i + 1);
                    }
                }
            }
            // Add state information for channels with values
            if (channel.cell <= 0) {
                AddChannelStates(stateInfo, channel);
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
