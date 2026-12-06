/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Automation commands: Song structure (views and regions).

#include "SeqAutomationInternal.h"

#include "SequenceElementCommands.h"
#include "SequenceElements.h"
#include "SongStructureManager.h"

#include <climits>
#include <cstdio>
#include <cstdlib>

namespace SeqAuto {

namespace {

constexpr size_t kMaxViews = 64;
constexpr size_t kMaxRegions = 10000;

std::string ColorToString(uint32_t argb) {
    char buf[16];
    snprintf(buf, sizeof(buf), "#%08X", (unsigned)argb);
    return buf;
}

// "#RRGGBB" (the usual translucent alpha) or "#AARRGGBB".
bool ParseColor(const std::string& s, uint32_t& out) {
    if ((s.size() != 7 && s.size() != 9) || s[0] != '#') return false;
    for (size_t i = 1; i < s.size(); ++i) {
        if (!isxdigit((unsigned char)s[i])) return false;
    }
    const uint32_t v = (uint32_t)strtoul(s.c_str() + 1, nullptr, 16);
    out = s.size() == 7 ? (0x40000000u | v) : v;
    return true;
}

nlohmann::json ViewsToJson(const SongStructureManager& ssm) {
    nlohmann::json views = nlohmann::json::array();
    for (const SongStructureView& v : ssm.GetViews()) {
        nlohmann::json regions = nlohmann::json::array();
        for (const SongStructureRegion& r : v.regions) {
            regions.push_back({ { "name", r.name }, { "start", r.startTimeMS }, { "end", r.endTimeMS }, { "color", ColorToString(r.colorARGB) } });
        }
        views.push_back({ { "name", v.name }, { "regions", std::move(regions) } });
    }
    nlohmann::json body;
    body["views"] = std::move(views);
    body["activeView"] = ssm.GetActiveViewIndex();
    return body;
}

SeqAutomationResult CmdGetSongStructure(ISeqAutomationHost& host, const nlohmann::json&) {
    return Ok(ViewsToJson(Seq(host).GetSongStructureManager()));
}

std::optional<std::vector<SongStructureView>> ParseViews(const nlohmann::json& arr, int durationMS, std::string& err) {
    if (!arr.is_array()) {
        err = "'views' must be an array of {name, regions:[{name, start, end, color}]} objects.";
        return std::nullopt;
    }
    if (arr.size() > kMaxViews) {
        err = "Too many views.";
        return std::nullopt;
    }
    std::vector<SongStructureView> out;
    int vi = 0;
    for (const auto& v : arr) {
        const std::string vwhere = "views[" + std::to_string(vi++) + "]";
        if (!v.is_object()) {
            err = vwhere + " must be an object {name, regions}.";
            return std::nullopt;
        }
        std::string e;
        SongStructureView view(StringOr(v, "name", "", e));
        if (!e.empty()) {
            err = vwhere + ": " + e;
            return std::nullopt;
        }
        if (view.name.empty()) {
            err = vwhere + " needs a non-empty 'name'.";
            return std::nullopt;
        }
        for (const auto& o : out) {
            if (o.name == view.name) {
                err = "Two views are named '" + view.name + "'.";
                return std::nullopt;
            }
        }
        if (!v.contains("regions") || !v["regions"].is_array()) {
            err = vwhere + " needs a 'regions' array.";
            return std::nullopt;
        }
        if (v["regions"].size() > kMaxRegions) {
            err = vwhere + " has too many regions.";
            return std::nullopt;
        }
        int ri = 0;
        int prevEnd = 0;
        for (const auto& r : v["regions"]) {
            const std::string where = vwhere + ".regions[" + std::to_string(ri) + "]";
            if (!r.is_object()) {
                err = where + " must be an object {name, start, end, color}.";
                return std::nullopt;
            }
            std::string re;
            auto s = GetInt(r, "start", re);
            auto en = GetInt(r, "end", re);
            std::string name = StringOr(r, "name", "", re);
            std::string color = StringOr(r, "color", "", re);
            if (!re.empty()) {
                err = where + ": " + re;
                return std::nullopt;
            }
            if (!s || !en) {
                err = where + " needs integer 'start' and 'end' (ms).";
                return std::nullopt;
            }
            if (*s < 0 || *en > durationMS || *s > INT_MAX || *en > INT_MAX) {
                err = where + ": times must be within the sequence (0 to " + std::to_string(durationMS) + " ms).";
                return std::nullopt;
            }
            if (*en <= *s) {
                err = where + ": end must be after start.";
                return std::nullopt;
            }
            if (ri > 0 && *s < prevEnd) {
                err = where + ": regions must be sorted by start and must not overlap.";
                return std::nullopt;
            }
            uint32_t argb = SongStructureManager::GetPaletteColor(ri);
            if (!color.empty() && !ParseColor(color, argb)) {
                err = where + ": 'color' must be \"#RRGGBB\" or \"#AARRGGBB\".";
                return std::nullopt;
            }
            view.regions.emplace_back(ri + 1, (int)*s, (int)*en, name, argb);
            prevEnd = (int)*en;
            ++ri;
        }
        view.nextId = ri + 1;
        out.push_back(std::move(view));
    }
    return out;
}

SeqAutomationResult CmdSetSongStructure(ISeqAutomationHost& host, const nlohmann::json& args) {
    if (!args.contains("views")) return BadArgs("'views' is required (use an empty array to clear the song structure).");
    std::string err;
    auto views = ParseViews(args["views"], host.SequenceDurationMS(), err);
    if (!views) return BadArgs(err);
    long long active = IntOr(args, "activeView", -1, err);
    if (!err.empty()) return BadArgs(err);
    if (active >= (long long)views->size() || active < -1) return BadArgs("'activeView' must be the index of one of the views.");
    const std::string label = LabelOr(args, "Set song structure");
    SequenceElements& se = Seq(host);
    bool changed = false;
    auto r = RunEdit(host, label, false, [&]() {
        changed = ElementEdits::EditSongStructure(se, [&](SongStructureManager& m) {
            m.ReplaceViews(std::move(*views));
            if (active >= 0) m.SetActiveView((int)active);
        }, true, true);
        return Ok();
    });
    if (r.code < 400) {
        r.body["changed"] = changed;
        nlohmann::json now = ViewsToJson(se.GetSongStructureManager());
        r.body["views"] = std::move(now["views"]);
        r.body["activeView"] = now["activeView"];
    }
    return r;
}

} // namespace

void RegisterSongStructureCommands(std::vector<SeqAutomationCommand>& out) {
    using nlohmann::json;
    out.push_back({ "getSongStructure",
                    "Read the sequence's song structure: named views, each a list of labelled time regions (the coloured bands "
                    "above the timeline marking intro / verse / chorus and so on). Reply {views:[{name, regions:[{name, start, "
                    "end, color}]}], activeView} with times in ms and color as \"#AARRGGBB\". activeView is the index of the view "
                    "shown in xLights (-1 when there are no views).",
                    json::parse(R"({"type":"object","properties":{}})"),
                    &CmdGetSongStructure, false, false, true });
    out.push_back({ "setSongStructure",
                    "Replace the whole song structure (every view and region) in one undo step. 'views' has the same shape "
                    "getSongStructure returns: [{name, regions:[{name, start, end, color}]}] with times in ms. Within a view "
                    "regions must be sorted, must not overlap, and must lie inside the sequence (start < end); view names must "
                    "be unique. color is optional (\"#RRGGBB\" or \"#AARRGGBB\"; default cycles through a palette). An empty "
                    "'views' array clears the song structure. Optional activeView selects which view is shown. Reply has "
                    "changed plus the resulting structure.",
                    json::parse(R"({"type":"object","properties":{
                        "views":{"type":"array","items":{"type":"object","properties":{
                            "name":{"type":"string"},
                            "regions":{"type":"array","items":{"type":"object","properties":{
                                "name":{"type":"string"},
                                "start":{"type":"integer","description":"ms"},
                                "end":{"type":"integer","description":"ms"},
                                "color":{"type":"string","description":"#RRGGBB or #AARRGGBB"}},
                                "required":["start","end"]}}},
                            "required":["name","regions"]}},
                        "activeView":{"type":"integer","description":"Index of the view to show."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["views"]})"),
                    &CmdSetSongStructure, true, false, true });
}

} // namespace SeqAuto
