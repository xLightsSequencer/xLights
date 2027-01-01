/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MovingHeadImport.h"
#include "MovingHeadImportColor.h"
#include "MovingHeadImportLight.h"
#include "MovingHeadImportRows.h"
#include "MovingHeadImportScan.h"

#include "../models/ModelGroup.h"
#include "../render/Effect.h"
#include "../render/EffectLayer.h"
#include "../render/Element.h"
#include "../render/SequenceElementCommands.h"
#include "../render/SequenceElements.h"
#include "../render/xLightsShowContext.h"
#include "../utils/string_utils.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <spdlog/fmt/fmt.h>

namespace MovingHeadImport {

namespace {

constexpr double WORTH_A_NOTE = 0.5; // degrees held back at the limit

struct SourceMove {
    size_t layer = 0;
    int startMS = 0;
    int endMS = 0;
    Effect* effect = nullptr; // null when it says nothing about the light: a pan or tilt row, or a Moving Head effect
    Move move;
};

struct SourceMoves {
    LayerStack stack;
    std::optional<EffectColors> colors;
    std::vector<SourceMove> moves;
    int unreadable = 0; // follow the music or a timing track
    int otherEffects = 0;
    bool useShutter = false;
};

SourceMoves ReadMoves(const ScanResult& scan, const Head& head, int frameMS) {
    SourceMoves result;
    result.stack = SourceStack(scan, head.name);
    result.colors.emplace(result.stack, head, frameMS);
    int closed = 0;
    int gated = 0;
    const bool ownShutter = head.shutter > 0 && scan.sourceChannelRows.count({ head.name, head.shutter }) == 0;
    for (size_t l = 0; l < result.stack.size(); ++l) {
        for (Effect* e : result.stack[l]->GetEffects()) {
            if (std::optional<Move> move; e->GetEffectName() == "Moving Head" && ReadPosition(e, head, e->GetStartTimeMS(), e->GetEndTimeMS(), frameMS, move)) {
                if (move) {
                    result.moves.push_back({ l + 1, e->GetStartTimeMS(), e->GetEndTimeMS(), nullptr, std::move(*move) });
                } else {
                    ++result.unreadable;
                }
                continue;
            }
            if (e->GetEffectName() != "DMX") {
                ++result.otherEffects;
                continue;
            }
            auto pan = ReadSignal(result.stack, l, e, head.pan.channel, frameMS);
            auto tilt = ReadSignal(result.stack, l, e, head.tilt.channel, frameMS);
            if (!pan || !tilt) {
                ++result.unreadable;
                continue;
            }
            if (ownShutter) {
                if (const auto s = ReadSignal(result.stack, l, e, head.shutter, frameMS); s) {
                    const auto shut = std::count_if(s->values.begin(), s->values.end(), [&](double v) { return !head.ShutterOpen(v); });
                    gated += shut > 0;
                    closed += shut == (long)s->values.size();
                }
            }
            result.moves.push_back({ l + 1, e->GetStartTimeMS(), e->GetEndTimeMS(), e, { std::move(*pan), std::move(*tilt) } });
        }
    }
    // A shutter that opens and closes is how the light is switched. One that is
    // never open was never set up, and the light would be out all song.
    result.useShutter = gated > 0 && closed < (int)result.moves.size();
    AxisMoves separate = ReadAxisRows(scan, head, frameMS);
    result.unreadable += separate.unreadable;
    for (AxisMove& m : separate.moves) {
        result.moves.push_back({ 0, m.startMS, m.endMS, nullptr, std::move(m.move) });
    }
    return result;
}

// The color of a move for a head without a color row. The effect finds the wheel's slot by its color.
std::string WheelCommand(const std::optional<Signal>& value, const Head& source, const Head& head, double level) {
    if (!value || value->values.empty()) {
        return "";
    }
    const int dmx = TranslateWheel(source, head, (int)std::lround(value->values.front()));
    const auto slot = std::find_if(head.wheel.begin(), head.wheel.end(), [&](const WheelSlot& s) { return s.dmx == dmx; });
    if (dmx <= 0 || slot == head.wheel.end()) {
        return "";
    }
    const HSVValue c = xlColor((uint8_t)slot->rgb[0], (uint8_t)slot->rgb[1], (uint8_t)slot->rgb[2]).asHSV();
    return fmt::format(";Wheel: {:.6f},{:.6f},{:.6f}", c.hue, c.saturation, head.wheelDims ? level : c.value);
}

std::string Mixing(Effect* effect, int frameMS) {
    SettingsMap settings;
    if (effect != nullptr && !IsMixed(effect, frameMS)) {
        for (const auto& [key, value] : effect->GetSettings()) {
            if (key.rfind("T_", 0) == 0) {
                settings[key] = value;
            }
        }
    }
    return settings.AsString();
}

std::string Time(int ms) {
    return fmt::format("{}:{:05.2f}", ms / 60000, (ms % 60000) / 1000.0);
}

} // namespace

Conversion Convert(const ScanResult& scan, const std::vector<int>& mapping, const Options& options) {
    Conversion result;
    result.notes = scan.notes;
    if (!scan.CanConvert()) {
        return result;
    }
    const int frameMS = std::max(1, scan.source->GetFrameMS());
    Conversion light;
    const std::set<std::pair<std::string, int>> lit = ConvertLightRows(scan, mapping, light);
    std::map<int, SourceMoves> read;
    std::map<size_t, std::vector<int>> fits; // for each head and aim, how many moves fit
    std::map<size_t, int> suitsAll;          // for each aim, how many moves of all heads
    for (size_t h = 0; h < scan.heads.size() && h < mapping.size(); ++h) {
        const int from = mapping[h];
        if (from < 0 || from >= (int)scan.sourceHeads.size()) {
            continue;
        }
        if (read.count(from) == 0) {
            read.emplace(from, ReadMoves(scan, scan.sourceHeads[from], frameMS));
        }
        const std::vector<SourceMove>& moves = read[from].moves;
        for (const Aim& aim : FindAims(scan.sourceHeads[from], scan.heads[h])) {
            const int n = (int)std::count_if(moves.begin(), moves.end(), [&](const SourceMove& m) { return Fits(m.move, aim, scan.heads[h]); });
            suitsAll[fits[h].size()] += n;
            fits[h].push_back(n);
        }
    }
    std::set<int> noted;
    std::vector<HeadMoves> converted;
    for (size_t h = 0; h < scan.heads.size() && h < mapping.size(); ++h) {
        const int from = mapping[h];
        if (from < 0 || from >= (int)scan.sourceHeads.size()) {
            continue;
        }
        const Head& source = scan.sourceHeads[from];
        const Head& head = scan.heads[h];
        const SourceMoves& moves = read[from];
        if (noted.insert(from).second) {
            const SourceMoves& m = moves;
            if (m.unreadable > 0) {
                result.notes.push_back(fmt::format("{}: {} move{} left out, because the value can't be read outside the other sequence.",
                                                   source.name, m.unreadable, m.unreadable == 1 ? " was" : "s were"));
            }
            if (m.otherEffects > 0) {
                result.notes.push_back(fmt::format("{}: {} effect{} other than DMX {} not converted.", source.name, m.otherEffects, m.otherEffects == 1 ? "" : "s",
                                                   m.otherEffects == 1 ? "was" : "were"));
            }
        }
        if (moves.moves.empty()) {
            continue;
        }

        // The aim that suits the most moves is used wherever it can be, so the
        // head doesn't turn round between one move and the next. Of equals, the
        // one that suits the other heads too, so an even spread stays one.
        const std::vector<Aim> aims = FindAims(source, head);
        const std::vector<int>& suits = fits[h];
        size_t best = 0;
        for (size_t a = 1; a < aims.size(); ++a) {
            if (suits[a] > suits[best] || (suits[a] == suits[best] && suitsAll[a] > suitsAll[best])) {
                best = a;
            }
        }

        // Where a row of its own has the light, a move that also sent a level could black it out.
        const bool shutterRow = lit.count({ head.name, head.shutter }) != 0 && !source.ShutterOpen(0.0);
        auto opens = [&](const SourceMove& m) {
            const auto own = m.effect != nullptr ? ReadSignal(moves.stack, m.layer - 1, m.effect, source.shutter, frameMS) : std::nullopt;
            return own && std::any_of(own->values.begin(), own->values.end(), [&](double v) { return source.ShutterOpen(v); });
        };
        const bool wheelRow = head.colorWheel == 0 || head.wheel.empty() || scan.channelModels.count({ head.name, head.colorWheel }) != 0;
        const bool dark = lit.count({ head.name, head.dimmer }) != 0 && std::all_of(moves.moves.begin(), moves.moves.end(), [&](const SourceMove& m) {
            if (m.effect == nullptr) {
                return true;
            }
            const auto level = ReadLight(moves.stack, m.layer - 1, m.effect, source, moves.useShutter, *moves.colors, frameMS);
            return level && std::all_of(level->begin(), level->end(), [](double v) { return v <= 0.0; });
        });

        int colorless = 0;
        int tooWide = 0;
        int tooWideAt = 0;
        double widest = 0.0;
        HeadMoves out;
        out.head = &head;
        out.layers.resize(moves.stack.size() + 1); // separate rows on top
        for (const SourceMove& m : moves.moves) {
            const Aim* aim = Fits(m.move, aims[best], head) ? &aims[best] : nullptr;
            for (size_t a = 0; aim == nullptr && a < aims.size(); ++a) {
                if (Fits(m.move, aims[a], head)) {
                    aim = &aims[a];
                }
            }
            const bool clamp = aim == nullptr;
            if (clamp) {
                // Held at the limit for the part it can't reach: better than no move at all.
                aim = &aims[best];
                double least = Overshoot(m.move, aims[best], head);
                for (const Aim& a : aims) {
                    if (const double o = Overshoot(m.move, a, head); o < least) {
                        least = o;
                        aim = &a;
                    }
                }
                if (least >= WORTH_A_NOTE) {
                    tooWideAt = tooWide++ == 0 ? m.startMS : std::min(tooWideAt, m.startMS);
                    widest = std::max(widest, least);
                }
            }
            Piece piece{ m.startMS, m.endMS, Mixing(m.effect, frameMS), m.move, *aim, clamp };
            if (head.dimmer > 0 && m.effect != nullptr && (!dark || !wheelRow)) {
                const auto light = ReadLight(moves.stack, m.layer - 1, m.effect, source, moves.useShutter, *moves.colors, frameMS);
                const std::vector<double> levels = light.value_or(std::vector<double>{ 1.0 });
                if (!wheelRow) {
                    piece.color = WheelCommand(ReadSignal(moves.stack, m.layer - 1, m.effect, source.ChannelOf(Role::Color), frameMS), source, head, levels.front());
                    const bool steady = std::all_of(levels.begin(), levels.end(), [&](double v) { return v == levels.front(); });
                    if (!piece.color.empty() && head.wheelDims && !steady) {
                        piece.color.clear(); // the color would hold the light at one level
                        ++colorless;
                    }
                }
                if (!dark || !piece.color.empty()) {
                    piece.dimmer = levels;
                }
            }
            piece.shutter = head.shutter > 0 && (!shutterRow || opens(m));
            out.layers[m.layer].push_back(std::move(piece));
            ++result.moves;
        }
        if (tooWide > 0) {
            const std::string how = fmt::format("{:.0f} degree{}", widest, std::lround(widest) == 1 ? "" : "s");
            result.notes.push_back(tooWide == 1 ? fmt::format("{} at {}: the move is {} wider than this head can go, so it waits at the limit for that part.", head.name, Time(tooWideAt), how)
                                                : fmt::format("{}: {} moves are up to {} wider than this head can go, so it waits at the limit for those parts. The first is at {}.",
                                                              head.name, tooWide, how, Time(tooWideAt)));
        }
        if (colorless > 0) {
            result.notes.push_back(fmt::format("{}: the color of {} move{} was left out, because the light changes during the move. A model on this head's color channel would keep it.",
                                               head.name, colorless, colorless == 1 ? "" : "s"));
        }
        if (head.MixesColor()) {
            const HeadColor colors(scan, source, moves.useShutter, frameMS);
            out.colors = MixedColors(colors, head, lit.count({ head.name, head.dimmer }) != 0, frameMS);
            if (head.dimmer == 0 && colors.Unreadable() > 0) {
                result.notes.push_back(fmt::format("{} has no dimmer channel, so it can't follow {} light effect{} such as Twinkle. It stays lit for as long as {}.", head.name,
                                                   colors.Unreadable(), colors.Unreadable() == 1 ? "" : "s", colors.Unreadable() == 1 ? "it lasts" : "they last"));
            }
        }
        converted.push_back(std::move(out));
        result.headNames.insert(head.name);
        ++result.heads;
        for (int channel : { head.pan.channel, head.tilt.channel }) {
            if (const auto it2 = scan.channelModels.find({ head.name, channel }); it2 != scan.channelModels.end()) {
                result.axisRows.insert(it2->second.name);
            }
        }
    }
    if (result.heads > 0) {
        std::vector<const Head*> heads;
        int endMS = scan.source->GetSequenceEnd();
        for (const HeadMoves& h : converted) {
            heads.push_back(h.head);
            for (const auto& layer : h.layers) {
                for (const Piece& p : layer) {
                    endMS = std::max(endMS, p.endMS);
                }
            }
        }
        if (options.groupRow) {
            std::string why;
            result.group = PickGroup(scan, heads, why);
            if (result.group.empty() && heads.size() > 1) {
                result.notes.push_back(fmt::format("The moves are on a row for each head, because {}.", why));
            }
        }
        result.rows = BuildRows(converted, result.group, options.waits, endMS, frameMS);
        result.lightRows = std::move(light.lightRows);
        result.lightTargets = std::move(light.lightTargets);
        std::move(light.rows.begin(), light.rows.end(), std::back_inserter(result.rows));
        result.notes.insert(result.notes.end(), light.notes.begin(), light.notes.end());
    }
    result.sourceAxisRows = scan.sourceAxisRows;
    // Also the heads nobody follows: their raw values are no better on a converted head.
    auto addRow = [&](const std::string& name) {
        if (const Element* row = scan.source->GetElement(name); row != nullptr) {
            for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) {
                if (row->GetEffectLayer((int)l)->HasEffectsByType("DMX") || row->GetEffectLayer((int)l)->HasEffectsByType("Moving Head")) {
                    result.sourceRows.insert(name);
                }
            }
        }
    };
    for (const Head& source : scan.sourceHeads) {
        addRow(source.name);
        for (const auto& [group, members] : scan.sourceGroups) {
            if (std::find(members.begin(), members.end(), source.name) != members.end()) {
                addRow(group);
            }
        }
    }
    return result;
}

bool IsCovered(const Conversion& conversion, const std::string& sourceRow, const std::string& targetRow, xLightsShowContext& context) {
    auto among = [&](const std::set<std::string>& rows) { return rows.count(sourceRow) != 0 || rows.count(sourceRow.substr(0, sourceRow.find('/'))) != 0; };
    const bool axis = among(conversion.sourceAxisRows);
    if (conversion.lightTargets.count(targetRow) != 0 && among(conversion.lightRows)) {
        return true;
    }
    if (!axis && conversion.sourceRows.count(sourceRow) == 0) {
        return false;
    }
    if (axis && !conversion.rows.empty() && conversion.axisRows.count(targetRow) != 0) {
        return true;
    }
    auto converted = [&](const std::string& name) { return conversion.headNames.count(name) != 0; };
    if (converted(targetRow) || targetRow == conversion.group) {
        return true;
    }
    const auto* group = dynamic_cast<const ModelGroup*>(context.GetModel(targetRow));
    return group != nullptr && std::any_of(group->ModelNames().begin(), group->ModelNames().end(), converted);
}

bool NeedsNoMapping(const Conversion& conversion, const std::string& mapped, const std::string& targetRow, xLightsShowContext& context) {
    if (!conversion.rows.empty() &&
        (targetRow == conversion.group || conversion.headNames.count(targetRow) != 0 || conversion.axisRows.count(targetRow) != 0 || conversion.lightTargets.count(targetRow) != 0)) {
        return true;
    }
    return !mapped.empty() && IsCovered(conversion, mapped, targetRow, context);
}

bool CanMap(const Conversion& conversion, const std::string& sourceRow, const std::string& targetRow, bool wholeRow, xLightsShowContext& context) {
    return wholeRow ? !NeedsNoMapping(conversion, sourceRow, targetRow, context) : !IsCovered(conversion, sourceRow, targetRow, context);
}

bool CanAutoMap(const Conversion& conversion, const std::string& sourceRow, const std::string& targetRow, bool wholeRow, xLightsShowContext& context) {
    return CanMap(conversion, sourceRow, targetRow, wholeRow, context) &&
           (wholeRow || !NeedsNoMapping(conversion, "", targetRow, context) || IsCovered(conversion, sourceRow.substr(0, sourceRow.find('/')), targetRow, context));
}

// A row is drawn over the ones above it, with nothing where it has no value, so
// moves under the light rows would put the light out. Blending models has no such order.
static void PutMovesFirst(const Conversion& conversion, SequenceElements& elements, Applied& applied) {
    for (const Row& row : conversion.rows) {
        int light = -1;
        for (const std::string& name : conversion.lightTargets) {
            if (const int at = elements.GetElementIndex(name); at >= 0 && (light < 0 || at < light)) {
                light = at;
            }
        }
        if (light < 0 || conversion.lightTargets.count(row.model) != 0) {
            continue;
        }
        const int at = elements.GetElementIndex(row.model);
        if (at < 0) {
            ElementEdits::AddModel(elements, light, row.model, false);
        } else if (at > light && !elements.SupportsModelBlending() && ElementEdits::MoveElement(elements, at, light, MASTER_VIEW)) {
            applied.moved.push_back(row.model);
        }
    }
}

Applied Apply(const Conversion& conversion, xLightsShowContext& context, bool eraseExisting, bool lock) {
    Applied applied;
    SequenceElements& elements = context.GetSequenceElements();
    const int lastMS = elements.GetSequenceEnd();
    PutMovesFirst(conversion, elements, applied);
    if (eraseExisting && !conversion.group.empty()) {
        // What is on the heads' own rows would be mixed with the moves on the group's.
        for (const std::string& name : conversion.headNames) {
            Element* const element = elements.GetElement(name);
            for (size_t l = 0; element != nullptr && l < element->GetEffectLayerCount(); ++l) {
                element->GetEffectLayer((int)l)->DeleteAllEffects();
            }
        }
    }
    std::set<std::string> erased;
    for (const Row& row : conversion.rows) {
        if (elements.GetElement(row.model) == nullptr) {
            elements.AddMissingModelsToSequence(row.model);
        }
        Element* element = elements.GetElement(row.model);
        if (element == nullptr) {
            for (const auto& layer : row.layers) {
                applied.skipped += (int)layer.size();
            }
            continue;
        }
        StrandElement* strand = nullptr;
        Model* const layoutModel = context.GetModel(row.model);
        if (auto* model = dynamic_cast<ModelElement*>(element); model != nullptr && layoutModel != nullptr) {
            model->Init(*layoutModel);
            strand = model->GetStrand(0);
        }
        if (eraseExisting && erased.insert(row.model).second) {
            for (size_t l = 0; l < element->GetEffectLayerCount(); ++l) {
                element->GetEffectLayer((int)l)->DeleteAllEffects();
            }
            for (int n = 0; conversion.lightTargets.count(row.model) != 0 && strand != nullptr && n < strand->GetNodeLayerCount(); ++n) {
                strand->GetNodeLayer(n)->DeleteAllEffects();
            }
        }
        for (size_t l = 0; l < row.layers.size(); ++l) {
            EffectLayer* layer = nullptr;
            if (row.node >= 0) {
                layer = strand != nullptr ? strand->GetNodeLayer(row.node, true) : nullptr;
                if (layer == nullptr) {
                    applied.skipped += (int)row.layers[l].size();
                    continue;
                }
            } else {
                while (element->GetEffectLayerCount() <= l) {
                    element->AddEffectLayer();
                }
                layer = element->GetEffectLayer((int)l);
            }
            for (const NewEffect& e : row.layers[l]) {
                const int end = lastMS > 0 ? std::min(e.endMS, lastMS) : e.endMS;
                if (e.startMS >= end) {
                    ++applied.beyondEnd;
                    continue;
                }
                if (layer->HasEffectsInTimeRange(e.startMS, end)) {
                    ++applied.skipped;
                    continue;
                }
                Effect* added = layer->AddEffect(0, e.name, e.settings, e.palette, e.startMS, end, EFFECT_NOT_SELECTED, false);
                if (lock && added != nullptr) {
                    added->SetLocked(true);
                }
                ++applied.added;
            }
        }
    }
    return applied;
}

std::vector<std::string> Summary(const Conversion& conversion, const Applied& applied) {
    std::vector<std::string> lines;
    lines.push_back("Converted the moves of " + std::to_string(conversion.heads) + (conversion.heads == 1 ? " head. " : " heads. ") +
                    std::to_string(applied.added) + (applied.added == 1 ? " effect was added." : " effects were added."));
    if (!conversion.group.empty()) {
        lines.push_back("The moves are on '" + conversion.group + "'.");
    }
    if (!applied.moved.empty()) {
        std::string rows;
        for (const std::string& name : applied.moved) {
            rows += (rows.empty() ? "'" : ", '") + name + "'";
        }
        lines.push_back(rows + " moved above the rows with the light of your heads. Lower rows are drawn on top, and the moves would have put the light out.");
    }
    if (applied.beyondEnd > 0) {
        lines.push_back("Effects left out because they start after the end of your sequence: " + std::to_string(applied.beyondEnd) + ".");
    }
    if (applied.skipped > 0) {
        lines.push_back("Effects left out because their place was already taken: " + std::to_string(applied.skipped) +
                        ". Import again and erase the existing effects to replace them.");
    }
    return lines;
}

}
