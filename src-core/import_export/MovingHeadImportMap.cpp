/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Which source head each of the user's heads follows, and whether their setup
// can take the result.

#include "MovingHeadImport.h"

#include "../render/EffectLayer.h"
#include "../utils/string_utils.h"

#include <algorithm>
#include <set>
#include <cmath>

#include <spdlog/fmt/fmt.h>

namespace MovingHeadImport {

namespace {

// Each of n source heads used in turn, the extra ones doubled from the outside in.
std::vector<int> Stretch(int n, int m) {
    std::vector<int> count(n, m / n);
    int extra = m % n;
    for (int low = 0, high = n - 1; low <= high && extra > 0; ++low, --high) {
        ++count[low];
        --extra;
        if (high != low && extra > 0) {
            ++count[high];
            --extra;
        }
    }
    std::vector<int> result;
    for (int i = 0; i < n; ++i) {
        result.insert(result.end(), count[i], i);
    }
    return result;
}

std::string Join(const std::vector<std::string>& parts, const char* between) {
    std::string text;
    for (const std::string& p : parts) {
        text += (text.empty() ? "" : between) + p;
    }
    return text;
}

} // namespace

bool FillApplies(Fill fill, int sourceHeads, int heads) {
    switch (fill) {
    case Fill::Mirror:
    case Fill::Repeat:
        return sourceHeads < heads;
    case Fill::Ends:
    case Fill::Center:
        return sourceHeads > heads;
    default:
        return true;
    }
}

std::string FillNote(Fill fill, int sourceHeads, int heads) {
    switch (fill) {
    case Fill::Mirror:
        return "Your right half copies the same heads as your left half, in reverse order.";
    case Fill::Repeat:
        return "Your right half copies the same heads as your left half, in the same order.";
    case Fill::Ends:
        return "Copies the heads at both ends of the sequence's line and leaves out the middle ones.";
    case Fill::Center:
        return "Copies the heads in the middle of the sequence's line and leaves out the outer ones.";
    default:
        break;
    }
    if (sourceHeads == heads) {
        return "Each of your heads copies the head in the same place, left to right.";
    }
    return sourceHeads < heads ? "Follows the sequence's heads from left to right. Some of your heads share one."
                               : "Follows the sequence's heads from left to right and skips some along the way.";
}

std::vector<int> FillPattern(int n, int m, Fill fill) {
    std::vector<int> result;
    if (n <= 0 || m <= 0) {
        return result;
    }
    if (n >= m) {
        for (int i = 0; i < m; ++i) {
            if (fill == Fill::Ends) {
                const int half = m / 2;
                result.push_back(i < half ? i : (m % 2 == 1 && i == half) ? (n - 1) / 2 : n - m + i);
            } else if (fill == Fill::Center) {
                result.push_back((n - m) / 2 + i);
            } else {
                // Halves go to the even head, so the pick stays the same on both sides.
                result.push_back(m == 1 ? 0 : (int)std::nearbyint((double)i * (n - 1) / (m - 1)));
            }
        }
        return result;
    }
    if (fill != Fill::Mirror && fill != Fill::Repeat) {
        return Stretch(n, m);
    }
    const int half = (m + 1) / 2;
    std::vector<int> left;
    if (n >= half) {
        for (int i = 0; i < half; ++i) {
            left.push_back(i);
        }
    } else {
        left = Stretch(n, half);
    }
    std::vector<int> right(left.begin(), left.begin() + (m - half));
    if (fill == Fill::Mirror) {
        std::reverse(right.begin(), right.end());
    }
    result = left;
    result.insert(result.end(), right.begin(), right.end());
    return result;
}

SetupCheck CheckSetup(const ScanResult& scan, const std::vector<int>& mapping) {
    SetupCheck check;
    std::vector<const Head*> heads;
    for (size_t i = 0; i < scan.heads.size() && i < mapping.size(); ++i) {
        if (mapping[i] >= 0) {
            heads.push_back(&scan.heads[i]);
        }
    }

    for (const Head* h : heads) {
        std::vector<std::string> missing;
        if (h->pan.channel < 1) {
            missing.push_back("pan");
        }
        if (h->tilt.channel < 1) {
            missing.push_back("tilt");
        }
        if (!missing.empty()) {
            check.stops.push_back(fmt::format("{}'s {} {} no channel.", h->name, Join(missing, " and "), missing.size() > 1 ? "have" : "has"));
            continue;
        }
        if (h->pan.channel == h->tilt.channel) {
            check.stops.push_back(fmt::format("{}'s pan and tilt are both on channel {}.", h->name, h->pan.channel));
            continue;
        }
        std::vector<std::string> past;
        for (const auto& [what, channel] : { std::pair<const char*, int>{ "pan", h->pan.channel }, { "pan fine", h->pan.fine }, { "tilt", h->tilt.channel }, { "tilt fine", h->tilt.fine } }) {
            if (channel > h->channels) {
                past.push_back(fmt::format("{} is on channel {}", what, channel));
            }
        }
        if (!past.empty()) {
            check.stops.push_back(fmt::format("{}'s {}, but the head has only {} channel{}.", h->name, Join(past, " and "), h->channels, h->channels == 1 ? "" : "s"));
        }
    }

    // Light on rows of its own needs a row to go to, of a type that takes one value per head.
    std::set<std::string> told;
    for (size_t i = 0; i < scan.heads.size() && i < mapping.size(); ++i) {
        if (mapping[i] < 0 || mapping[i] >= (int)scan.sourceHeads.size()) {
            continue;
        }
        const Head& head = scan.heads[i];
        const Head& source = scan.sourceHeads[mapping[i]];
        for (const auto& [role, what] : { std::pair<Role, const char*>{ Role::Dimmer, "dimmer" }, { Role::Shutter, "shutter" }, { Role::Color, "color" } }) {
            const int channel = head.ChannelOf(role);
            const int from = source.ChannelOf(role);
            const auto row = scan.sourceChannelRows.find({ source.name, from });
            if (channel == 0 || from == 0 || from == source.pan.channel || from == source.tilt.channel || row == scan.sourceChannelRows.end()) {
                continue;
            }
            const auto model = scan.channelModels.find({ head.name, channel });
            if (model == scan.channelModels.end()) {
                if (role != Role::Shutter || source.shutter != source.dimmer) {
                    check.stops.push_back(fmt::format("{} has no {} model, so there is no row for its {} effects.", head.name, what, what));
                }
                continue;
            }
            const auto& [name, type, node] = model->second;
            if (!StartsWith(type, "Single Color") && type != "Node Single Color") {
                if (told.insert(name).second) {
                    check.stops.push_back(fmt::format("The String Type of '{}' is {}. It needs one channel for each light, such as Single Color Intensity.", name, type));
                }
            } else if (type == "Node Single Color" && std::any_of(row->second.begin(), row->second.end(), [](const ChannelLayer& l) { return l.layer->HasEffectsByType("DMX"); })) {
                if (told.insert(name).second) {
                    check.warnings.push_back(fmt::format("The String Type of '{}' is Node Single Color, and DMX effects send nothing there. Single Color Intensity works with every effect.", name));
                }
            }
        }
    }

    // One head turning the other way than all the others, which agree.
    if (heads.size() > 2) {
        for (const Head* h : heads) {
            if (std::all_of(heads.begin(), heads.end(), [&](const Head* o) { return o == h || o->pan.reverse != h->pan.reverse; })) {
                check.warnings.push_back(fmt::format("Check {} before you convert. Its pan direction is the opposite of all your other heads. "
                                                     "If that doesn't match your real head, it will aim the wrong way.",
                                                     h->name));
            }
        }
    }
    return check;
}

}
