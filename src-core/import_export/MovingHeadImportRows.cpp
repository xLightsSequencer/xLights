/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MovingHeadImportRows.h"

#include "../utils/UtilClasses.h"
#include "../utils/string_utils.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <set>

#include <spdlog/fmt/fmt.h>

namespace MovingHeadImport {

namespace {

constexpr const char* PALETTE = "C_BUTTON_Palette1=#FFFFFF,C_CHECKBOX_Palette1=1";
constexpr double FAN_CLOSE = 0.5;   // degrees a head may be off an even spread, a quarter of what 8 bits can tell apart

// What one head does in an effect.
struct Slot {
    std::string pan;
    std::string tilt;
    std::string rest; // light and color
    std::optional<double> stillPan;
    std::optional<double> stillTilt;
    bool steady = false; // the same all through, light included
};

struct GroupEffect {
    int startMS = 0;
    int endMS = 0;
    std::string mixing;
    std::map<int, Slot> slots; // by fixture
};
using GroupLayer = std::vector<GroupEffect>;

template<typename A, typename B>
bool Overlap(const A& a, const B& b) {
    return a.startMS < b.endMS && b.startMS < a.endMS;
}

template<typename T>
void SortByTime(std::vector<T>& effects) {
    std::sort(effects.begin(), effects.end(), [](const T& a, const T& b) { return a.startMS < b.startMS; });
}

// Moves each effect up to the highest layer that is free, but never past one it
// overlaps and that has something to do with it, so what is on top of what never changes.
template<typename T, typename Related>
void Compact(std::vector<std::vector<T>>& layers, Related&& related) {
    std::vector<std::vector<T>> result;
    for (auto& layer : layers) {
        const size_t above = result.size();
        for (T& e : layer) {
            size_t at = 0;
            for (size_t l = 0; l < above; ++l) {
                if (std::any_of(result[l].begin(), result[l].end(), [&](const T& o) { return Overlap(o, e) && related(o, e); })) {
                    at = l + 1;
                }
            }
            while (at < result.size() && std::any_of(result[at].begin(), result[at].end(), [&](const T& o) { return Overlap(o, e); })) {
                ++at;
            }
            if (at == result.size()) {
                result.emplace_back();
            }
            result[at].push_back(std::move(e));
        }
    }
    for (auto& layer : result) {
        SortByTime(layer);
    }
    layers = std::move(result);
}

// Where frame `ms` is in an effect, 0..1.
double Through(int ms, int startMS, int endMS, int frameMS) {
    const int first = startMS / frameMS;
    const int last = std::max(first, (endMS - 1) / frameMS);
    return last > first ? std::clamp((double)(ms / frameMS - first) / (last - first), 0.0, 1.0) : 0.0;
}

// The part of values spread over an effect between two points of it.
std::vector<double> Part(const std::vector<double>& values, double from, double to) {
    if (values.size() < 2) {
        return values;
    }
    std::vector<double> part(SAMPLES);
    for (int i = 0; i < SAMPLES; ++i) {
        const double at = (from + (to - from) * i / (SAMPLES - 1)) * (double)(values.size() - 1);
        const size_t low = std::min((size_t)at, values.size() - 1);
        const size_t high = std::min(low + 1, values.size() - 1);
        part[i] = values[low] + (values[high] - values[low]) * (at - (double)low);
    }
    if (std::all_of(part.begin(), part.end(), [&](double v) { return std::abs(v - part[0]) < 1e-6; })) {
        part.resize(1);
    }
    return part;
}

Piece Cut(const Piece& piece, int startMS, int endMS, int frameMS) {
    if (piece.startMS == startMS && piece.endMS == endMS) {
        return piece;
    }
    const double from = Through(startMS, piece.startMS, piece.endMS, frameMS);
    const double to = Through(endMS - 1, piece.startMS, piece.endMS, frameMS);
    Piece part = piece;
    part.startMS = startMS;
    part.endMS = endMS;
    for (Signal* s : { &part.move.pan, &part.move.tilt }) {
        if (!s->IsFixed()) {
            *s = Signal{ Part(s->values, from, to) };
        }
    }
    part.dimmer = Part(piece.dimmer, from, to);
    return part;
}

ColorEffect Cut(const ColorEffect& color, int startMS, int endMS, int frameMS) {
    auto at = [&](int ms) {
        const double x = Through(ms, color.startMS, color.endMS, frameMS);
        std::array<int, 3> c{};
        for (size_t i = 0; i < 3; ++i) {
            c[i] = (int)std::lround(color.from[i] + (color.to[i] - color.from[i]) * x);
        }
        return c;
    };
    return { startMS, endMS, at(startMS), at(endMS - 1) };
}

double StartPan(const Piece& p, const Head& h) { return StartDegrees(p.move.pan, p.aim.panScale, p.aim.panOffset, h.pan, p.clamp); }
double StartTilt(const Piece& p, const Head& h) { return StartDegrees(p.move.tilt, p.aim.tiltScale, p.aim.tiltOffset, h.tilt, p.clamp); }

Slot SlotFor(const Piece& p, const Head& h) {
    Slot slot;
    slot.pan = AxisCommand("Pan", p.move.pan, p.aim.panScale, p.aim.panOffset, h.pan, p.clamp);
    slot.tilt = AxisCommand("Tilt", p.move.tilt, p.aim.tiltScale, p.aim.tiltOffset, h.tilt, p.clamp);
    if (p.move.pan.IsFixed()) {
        slot.stillPan = StartPan(p, h);
    }
    if (p.move.tilt.IsFixed()) {
        slot.stillTilt = StartTilt(p, h);
    }
    slot.steady = slot.stillPan && slot.stillTilt && p.dimmer.size() < 2;
    slot.rest = p.shutter ? ";Shutter: On" : "";
    if (!p.dimmer.empty()) {
        slot.rest += ";Dimmer: " + PointList(p.dimmer);
    }
    slot.rest += p.color;
    return slot;
}

Slot SlotFor(const ColorEffect& c, const Head&) {
    Slot slot;
    slot.rest = ";" + ColorCommand(c);
    return slot;
}

struct Wait {
    int startMS = 0;
    int endMS = 0;
    double pan = 0.0;
    double tilt = 0.0;
};

Slot SlotFor(const Wait& w) {
    Slot slot;
    slot.pan = fmt::format("Pan: {:.1f}", w.pan);
    slot.tilt = fmt::format("Tilt: {:.1f}", w.tilt);
    slot.stillPan = w.pan;
    slot.stillTilt = w.tilt;
    return slot;
}

std::vector<Wait> FindWaits(const HeadMoves& moves, int endMS, int frameMS) {
    std::vector<const Piece*> pieces; // where two start together the one on top comes first
    for (const auto& layer : moves.layers) {
        for (const Piece& p : layer) {
            pieces.push_back(&p);
        }
    }
    std::stable_sort(pieces.begin(), pieces.end(), [](const Piece* a, const Piece* b) { return a->startMS < b->startMS; });
    std::vector<Wait> waits;
    int covered = 0;
    for (const Piece* p : pieces) {
        if (p->startMS - covered >= frameMS) {
            waits.push_back({ covered, p->startMS, StartPan(*p, *moves.head), StartTilt(*p, *moves.head) });
        }
        covered = std::max(covered, p->endMS);
    }
    if (!pieces.empty() && endMS - covered >= frameMS) {
        const Position front = Facing(*moves.head, FRONT, FRONT_UP);
        waits.push_back({ covered, endMS, front.pan, front.tilt });
    }
    return waits;
}

std::string SettingsFor(const GroupEffect& e, const std::map<int, std::string>& commands, double panOffset, double tiltOffset, int groupings) {
    SettingsMap settings;
    settings.Parse(nullptr, e.mixing, "Moving Head");
    settings["B_CHOICE_BufferStyle"] = "Per Model Default";
    const Slot& first = e.slots.begin()->second;
    if (first.pan.empty()) {
        settings["E_NOTEBOOK1"] = "Control";
    } else {
        auto slider = [](const std::string& command) {
            const size_t colon = command.find(": ");
            return command.find(" VC:") != std::string::npos ? std::string("0") : std::to_string(std::lround(std::strtod(command.c_str() + colon + 2, nullptr) * 10.0));
        };
        const std::string& all = commands.begin()->second;
        settings["E_CHECKBOX_AUTO_SHUTTER"] = "0";
        settings["E_CHECKBOX_MHIgnorePan"] = "0";
        settings["E_CHECKBOX_MHIgnoreTilt"] = "0";
        settings["E_CHECKBOX_MHShutterEnable"] = first.rest.find(";Shutter: On") != std::string::npos ? "1" : "0";
        settings["E_NOTEBOOK1"] = "Position";
        settings["E_SLIDER_MHCycles"] = "10";
        settings["E_SLIDER_MHGroupings"] = std::to_string(groupings);
        settings["E_SLIDER_MHPan"] = slider(all.substr(0, all.find(';')));
        settings["E_SLIDER_MHPanOffset"] = std::to_string(std::lround(panOffset * 10.0));
        settings["E_SLIDER_MHPathScale"] = "0";
        settings["E_SLIDER_MHTilt"] = slider(all.substr(all.find(';') + 1));
        settings["E_SLIDER_MHTiltOffset"] = std::to_string(std::lround(tiltOffset * 10.0));
        settings["E_SLIDER_MHTimeOffset"] = "0";
        settings["E_TEXTCTRL_MHPathDef"] = "";
    }
    for (int i = 1; i <= 8; ++i) {
        const auto it = commands.find(i);
        settings["E_TEXTCTRL_MH" + std::to_string(i) + "_Settings"] = it != commands.end() ? it->second : "";
    }
    return settings.AsString();
}

// One axis of several heads as a middle and an even spread, the way the effect's Fan sliders make them.
struct Fan {
    std::string command;
    double offset = 0.0;
};

std::optional<Fan> FanFor(const std::map<int, Slot>& slots, int groupings, const char* name, std::string Slot::*text, std::optional<double> Slot::*still) {
    const std::string& first = slots.begin()->second.*text;
    if (std::all_of(slots.begin(), slots.end(), [&](const auto& s) { return s.second.*text == first; })) {
        return Fan{ first };
    }
    std::vector<double> from;
    double sum = 0.0;
    double spread = 0.0;
    double weight = 0.0;
    std::vector<double> values;
    for (const auto& [fixture, slot] : slots) {
        if (!(slot.*still)) {
            return std::nullopt;
        }
        from.push_back((double)(values.size() % groupings) + 1.0 - (groupings / 2.0 + 0.5));
        values.push_back(*(slot.*still));
        sum += values.back();
        spread += values.back() * from.back();
        weight += from.back() * from.back();
    }
    const double middle = std::round(sum / values.size() * 10.0) / 10.0;
    const double offset = std::round(spread / weight * 10.0) / 10.0;
    for (size_t i = 0; i < values.size(); ++i) {
        if (std::abs(middle + from[i] * offset - values[i]) > FAN_CLOSE) {
            return std::nullopt;
        }
    }
    return Fan{ fmt::format("{}: {:.1f}", name, middle), offset };
}

NewEffect Write(const GroupEffect& e) {
    std::string everyone;
    for (const auto& [fixture, slot] : e.slots) {
        everyone += (everyone.empty() ? "" : ",") + std::to_string(fixture);
    }
    auto command = [](const std::string& pan, const std::string& tilt, double panOffset, double tiltOffset, int groupings, const std::string& heads, const std::string& rest) {
        if (pan.empty()) {
            return "Heads: " + heads + rest;
        }
        return fmt::format("{};{};PanOffset: {:.1f};TiltOffset: {:.1f};Groupings: {}.0;Cycles: 1.0;Heads: {}{}", pan, tilt, panOffset, tiltOffset, groupings, heads, rest);
    };
    std::map<int, std::string> commands;
    double panOffset = 0.0;
    double tiltOffset = 0.0;
    int groupings = 1;
    const int count = (int)e.slots.size();
    const std::string& rest = e.slots.begin()->second.rest;
    if (count > 1 && std::all_of(e.slots.begin(), e.slots.end(), [&](const auto& s) { return s.second.rest == rest; })) {
        // Fan over all of them, or repeated over each half, third and so on.
        for (int g = count; g > 1 && commands.empty(); --g) {
            if (count % g != 0) {
                continue;
            }
            const auto pan = FanFor(e.slots, g, "Pan", &Slot::pan, &Slot::stillPan);
            const auto tilt = pan ? FanFor(e.slots, g, "Tilt", &Slot::tilt, &Slot::stillTilt) : std::nullopt;
            if (tilt) {
                panOffset = pan->offset;
                tiltOffset = tilt->offset;
                groupings = g == count ? 1 : g;
                for (const auto& [fixture, slot] : e.slots) {
                    commands[fixture] = command(pan->command, tilt->command, panOffset, tiltOffset, groupings, everyone, rest);
                }
            }
        }
    }
    if (commands.empty()) {
        for (const auto& [fixture, slot] : e.slots) {
            commands[fixture] = command(slot.pan, slot.tilt, 0.0, 0.0, 1, std::to_string(fixture), slot.rest);
        }
    }
    return { "Moving Head", SettingsFor(e, commands, panOffset, tiltOffset, groupings), PALETTE, e.startMS, e.endMS };
}

// One layer with what every head does, cut wherever one of them starts or ends something.
template<typename T>
GroupLayer Together(const std::vector<std::pair<const Head*, std::vector<const T*>>>& heads, const std::string& mixing, int frameMS) {
    std::set<int> edges;
    for (const auto& [head, effects] : heads) {
        for (const T* e : effects) {
            edges.insert({ e->startMS, e->endMS });
        }
    }
    GroupLayer layer;
    for (auto it = edges.begin(); it != edges.end() && std::next(it) != edges.end(); ++it) {
        GroupEffect e{ *it, *std::next(it), mixing };
        for (const auto& [head, effects] : heads) {
            const auto here = std::find_if(effects.begin(), effects.end(), [&](const T* p) { return p->startMS <= e.startMS && e.endMS <= p->endMS; });
            if (here != effects.end()) {
                e.slots[head->fixture] = SlotFor(Cut(**here, e.startMS, e.endMS, frameMS), *head);
            }
        }
        if (!e.slots.empty()) {
            layer.push_back(std::move(e));
        }
    }
    return layer;
}

// Effects for heads that wait during a stretch in which a layer is free.
void AddWaits(GroupLayer& layer, int startMS, int endMS, const std::vector<std::pair<int, Wait>>& waits) {
    std::set<int> edges{ startMS, endMS };
    for (const auto& [fixture, w] : waits) {
        for (int ms : { w.startMS, w.endMS }) {
            if (ms > startMS && ms < endMS) {
                edges.insert(ms);
            }
        }
    }
    for (auto it = edges.begin(); std::next(it) != edges.end(); ++it) {
        GroupEffect e{ *it, *std::next(it) };
        for (const auto& [fixture, w] : waits) {
            if (w.startMS <= e.startMS && e.endMS <= w.endMS) {
                e.slots[fixture] = SlotFor(w);
            }
        }
        if (!e.slots.empty()) {
            layer.push_back(std::move(e));
        }
    }
}

// Only a plain effect can take a waiting head along: another would mix it with what is underneath.
bool IsPlain(const std::string& mixing) {
    SettingsMap settings;
    settings.Parse(nullptr, mixing, "Moving Head");
    return settings.Get("T_CHOICE_LayerMethod", "Normal") == "Normal" && settings.GetFloat("T_TEXTCTRL_Fadein", 0.0f) == 0.0f && settings.GetFloat("T_TEXTCTRL_Fadeout", 0.0f) == 0.0f;
}

// Whether what is on top sets all the light and color that is set underneath.
bool Hides(const Slot& top, const Slot& under) {
    const std::vector<std::string> commands = Split(under.rest, ';');
    return std::all_of(commands.begin(), commands.end(), [&](const std::string& c) {
        return c.empty() || top.rest.find(";" + c.substr(0, c.find(':') + 1)) != std::string::npos;
    });
}

// Puts an effect that holds heads still into the layer above it: into the gaps there, and into
// the effects that leave its heads alone. False if that would change what a head does.
bool FoldInto(GroupLayer& above, const GroupEffect& still) {
    if (!IsPlain(still.mixing) || std::any_of(still.slots.begin(), still.slots.end(), [](const auto& s) { return !s.second.steady; })) {
        return false;
    }
    for (const GroupEffect& e : above) {
        const bool within = still.startMS <= e.startMS && e.endMS <= still.endMS;
        const bool hasAll = std::all_of(still.slots.begin(), still.slots.end(), [&](const auto& s) { return e.slots.count(s.first) != 0; });
        const bool hides = std::all_of(still.slots.begin(), still.slots.end(), [&](const auto& s) {
            const auto it = e.slots.find(s.first);
            return it == e.slots.end() || Hides(it->second, s.second);
        });
        if (Overlap(e, still) && (!IsPlain(e.mixing) || !hides || !(within || hasAll))) {
            return false;
        }
    }
    GroupLayer added;
    auto fill = [&](int startMS, int endMS) {
        if (startMS < endMS) {
            GroupEffect e = still;
            e.startMS = startMS;
            e.endMS = endMS;
            added.push_back(std::move(e));
        }
    };
    int free = still.startMS;
    for (GroupEffect& e : above) {
        if (Overlap(e, still)) {
            fill(free, e.startMS);
            free = e.endMS;
            e.slots.insert(still.slots.begin(), still.slots.end());
        }
    }
    fill(free, still.endMS);
    above.insert(above.end(), std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
    SortByTime(above);
    return true;
}

// Only when it saves the whole layer: one long effect is easier to work with than many short ones.
void FoldStillLayers(std::vector<GroupLayer>& layers) {
    for (size_t l = 1; l < layers.size();) {
        GroupLayer above = layers[l - 1];
        if (std::all_of(layers[l].begin(), layers[l].end(), [&](const GroupEffect& e) { return FoldInto(above, e); })) {
            layers[l - 1] = std::move(above);
            layers.erase(layers.begin() + l);
        } else {
            ++l;
        }
    }
}

void AddGroupWaits(std::vector<GroupLayer>& layers, const std::vector<HeadMoves>& heads, int endMS, int frameMS) {
    std::vector<std::pair<int, Wait>> waits;
    for (const HeadMoves& h : heads) {
        for (const Wait& w : FindWaits(h, endMS, frameMS)) {
            waits.emplace_back(h.head->fixture, w);
        }
    }
    if (layers.empty() || waits.empty()) {
        return;
    }
    // In the top layer where they can be; under it for a wait that is only part of an effect there.
    std::vector<std::pair<int, Wait>> under;
    GroupLayer& top = layers.front();
    for (GroupEffect& e : top) {
        for (const auto& [fixture, w] : waits) {
            if (!Overlap(e, w)) {
                continue;
            }
            if (w.startMS <= e.startMS && e.endMS <= w.endMS && e.slots.count(fixture) == 0 && IsPlain(e.mixing)) {
                e.slots[fixture] = SlotFor(w);
            } else {
                under.push_back({ fixture, { std::max(e.startMS, w.startMS), std::min(e.endMS, w.endMS), w.pan, w.tilt } });
            }
        }
    }
    GroupLayer added;
    int free = 0;
    for (const GroupEffect& e : top) {
        if (e.startMS > free) {
            AddWaits(added, free, e.startMS, waits);
        }
        free = std::max(free, e.endMS);
    }
    if (endMS > free) {
        AddWaits(added, free, endMS, waits);
    }
    top.insert(top.end(), std::make_move_iterator(added.begin()), std::make_move_iterator(added.end()));
    SortByTime(top);
    if (!under.empty()) {
        AddWaits(layers.emplace_back(), 0, endMS, under);
    }
}

Row WriteRow(const std::string& name, const std::vector<GroupLayer>& layers) {
    Row row;
    row.model = name;
    for (const GroupLayer& layer : layers) {
        auto& to = row.layers.emplace_back();
        for (const GroupEffect& e : layer) {
            to.push_back(Write(e));
        }
    }
    return row;
}

Row BuildGroupRow(const std::vector<HeadMoves>& heads, const std::string& group, bool waits, int endMS, int frameMS) {
    size_t depth = 0;
    for (const HeadMoves& h : heads) {
        depth = std::max(depth, h.layers.size());
    }
    std::vector<GroupLayer> layers;
    for (size_t l = 0; l < depth; ++l) {
        std::map<std::string, std::vector<std::pair<const Head*, std::vector<const Piece*>>>> alike; // by the way they mix
        for (const HeadMoves& h : heads) {
            if (l >= h.layers.size()) {
                continue;
            }
            std::map<std::string, std::vector<const Piece*>> mine;
            for (const Piece& p : h.layers[l]) {
                mine[p.mixing].push_back(&p);
            }
            for (auto& [mixing, pieces] : mine) {
                alike[mixing].emplace_back(h.head, std::move(pieces));
            }
        }
        for (const auto& [mixing, who] : alike) {
            layers.push_back(Together(who, mixing, frameMS));
        }
    }
    auto shareHead = [](const GroupEffect& a, const GroupEffect& b) {
        return std::any_of(a.slots.begin(), a.slots.end(), [&](const auto& s) { return b.slots.count(s.first) != 0; });
    };
    Compact(layers, shareHead);
    FoldStillLayers(layers);
    if (waits) {
        AddGroupWaits(layers, heads, endMS, frameMS);
        Compact(layers, shareHead);
    }
    std::vector<std::pair<const Head*, std::vector<const ColorEffect*>>> colors;
    for (const HeadMoves& h : heads) {
        auto& mine = colors.emplace_back(h.head, std::vector<const ColorEffect*>{}).second;
        for (const ColorEffect& c : h.colors) {
            mine.push_back(&c);
        }
    }
    if (GroupLayer layer = Together(colors, "", frameMS); !layer.empty()) {
        layers.insert(layers.begin(), std::move(layer));
    }
    return WriteRow(group, layers);
}

Row BuildHeadRow(HeadMoves& h, bool waits, int endMS, int frameMS) {
    const std::vector<Wait> idle = waits ? FindWaits(h, endMS, frameMS) : std::vector<Wait>{};
    std::vector<GroupLayer> layers;
    for (const auto& pieces : h.layers) {
        GroupLayer& layer = layers.emplace_back();
        for (const Piece& p : pieces) {
            layer.push_back({ p.startMS, p.endMS, p.mixing, { { h.head->fixture, SlotFor(p, *h.head) } } });
        }
    }
    GroupLayer& last = layers.emplace_back();
    for (const Wait& w : idle) {
        last.push_back({ w.startMS, w.endMS, "", { { h.head->fixture, SlotFor(w) } } });
    }
    auto sameHead = [](const GroupEffect&, const GroupEffect&) { return true; };
    Compact(layers, sameHead);
    FoldStillLayers(layers);
    if (!h.colors.empty()) {
        GroupLayer colors;
        for (const ColorEffect& c : h.colors) {
            colors.push_back({ c.startMS, c.endMS, "", { { h.head->fixture, SlotFor(c, *h.head) } } });
        }
        layers.insert(layers.begin(), std::move(colors));
        Compact(layers, sameHead);
    }
    return WriteRow(h.head->name, layers);
}

}

std::vector<Row> BuildRows(std::vector<HeadMoves>& heads, const std::string& group, bool waits, int endMS, int frameMS) {
    std::vector<Row> rows;
    if (heads.empty()) {
        return rows;
    }
    if (!group.empty()) {
        rows.push_back(BuildGroupRow(heads, group, waits, endMS, frameMS));
        return rows;
    }
    for (HeadMoves& h : heads) {
        rows.push_back(BuildHeadRow(h, waits, endMS, frameMS));
    }
    return rows;
}

std::string PickGroup(const ScanResult& scan, const std::vector<const Head*>& heads, std::string& why) {
    why = "your layout has no group of just your moving heads";
    std::string best;
    size_t size = 0;
    for (const auto& [name, members] : scan.groups) {
        if (!std::all_of(heads.begin(), heads.end(), [&](const Head* h) { return std::find(members.begin(), members.end(), h->name) != members.end(); })) {
            if (best.empty() && size == 0) {
                why = fmt::format("your group '{}' doesn't have all of them", name);
            }
            continue;
        }
        std::set<int> fixtures;
        for (const Head& h : scan.heads) {
            if (std::find(members.begin(), members.end(), h.name) != members.end()) {
                fixtures.insert(h.fixture);
            }
        }
        if (fixtures.size() != members.size()) {
            why = fmt::format("two heads in your group '{}' have the same fixture number", name);
            size = std::max<size_t>(size, 1);
            continue;
        }
        if (best.empty() || members.size() < size) {
            best = name;
            size = members.size();
        }
    }
    return best;
}

std::string FindGroup(const ScanResult& scan, const std::vector<int>& mapping, std::string& why) {
    std::vector<const Head*> heads;
    for (size_t h = 0; h < scan.heads.size() && h < mapping.size(); ++h) {
        if (mapping[h] >= 0) {
            heads.push_back(&scan.heads[h]);
        }
    }
    return PickGroup(scan, heads, why);
}

}
