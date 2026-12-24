/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SeqAutomationInternal.h"

#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"
#include "SequenceElementCommands.h"
#include "SequenceElements.h"
#include "UndoManager.h"
#include "../lyrics/LyricBreakdown.h"
#include "../lyrics/PhonemeDictionary.h"
#include "../utils/string_utils.h"

#include <algorithm>
#include <climits>
#include <set>

namespace SeqAuto {

namespace {

constexpr int kMaxTimingLayers = 16;
constexpr size_t kMaxTimingMarks = 100000;

struct MarkSpec {
    int start = 0;
    int end = 0;
    std::string label;
};

TimingElement* FindTrack(ISeqAutomationHost& host, const std::string& name) {
    Element* row = FindRow(host, name);
    if (row == nullptr || row->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
        return nullptr;
    }
    return dynamic_cast<TimingElement*>(row);
}

std::vector<TimingElement*> AllTracks(ISeqAutomationHost& host) {
    std::vector<TimingElement*> out;
    for (Element* row : AllRows(host, false, true)) {
        if (auto* t = dynamic_cast<TimingElement*>(row)) {
            out.push_back(t);
        }
    }
    return out;
}

bool IsLyricStructure(const TimingElement* t) {
    return !t->IsFixedTiming() && t->GetEffectLayerCount() == 3;
}

bool Overlaps(const Effect* e, long long start, long long end) {
    return e->GetStartTimeMS() < end && e->GetEndTimeMS() > start;
}

std::vector<Effect*> MarksIn(EffectLayer* layer, long long start = LLONG_MIN, long long end = LLONG_MAX) {
    std::vector<Effect*> out;
    for (Effect* e : layer->GetAllEffects()) {
        if (Overlaps(e, start, end)) {
            out.push_back(e);
        }
    }
    return out;
}

bool AnyLocked(const std::vector<Effect*>& v) {
    return std::any_of(v.begin(), v.end(), [](const Effect* e) { return e->IsLocked(); });
}

bool BadTrackName(const std::string& n, std::string& err) {
    if (n.empty()) {
        err = "'name' must not be empty.";
        return true;
    }
    if (n.find_first_of("/<>&\"'\t\r\n") != std::string::npos) {
        err = "'name' must not contain / < > & \" ' or control characters.";
        return true;
    }
    return false;
}

std::optional<std::vector<MarkSpec>> ParseMarks(ISeqAutomationHost& host, const nlohmann::json& arr, const std::string& what, bool snap, std::string& err) {
    if (!arr.is_array()) {
        err = "'" + what + "' must be an array of {start, end, label} objects.";
        return std::nullopt;
    }
    if (arr.size() > kMaxTimingMarks) {
        err = "'" + what + "' has " + std::to_string(arr.size()) + " marks; at most " + std::to_string(kMaxTimingMarks) + " are accepted at once.";
        return std::nullopt;
    }
    std::vector<MarkSpec> out;
    int i = 0;
    for (const auto& m : arr) {
        const std::string where = what + "[" + std::to_string(i++) + "]";
        if (!m.is_object()) {
            err = where + " must be an object {start, end, label}.";
            return std::nullopt;
        }
        std::string e;
        auto s = GetInt(m, "start", e);
        auto en = GetInt(m, "end", e);
        std::string label = StringOr(m, "label", "", e);
        if (!e.empty()) {
            err = where + ": " + e;
            return std::nullopt;
        }
        if (!s || !en) {
            err = where + " needs integer 'start' and 'end' (ms).";
            return std::nullopt;
        }
        if (*s < 0 || *s > INT_MAX / 2 || *en > INT_MAX / 2) {
            err = where + ": start must be >= 0 and times must be sane millisecond values.";
            return std::nullopt;
        }
        MarkSpec ms;
        ms.start = snap ? SnapMS(host, *s) : (int)*s;
        ms.end = snap ? SnapMS(host, *en) : (int)*en;
        ms.label = label;
        if (ms.end <= ms.start) {
            err = where + ": end must be after start" + (snap ? " (after snapping to the frame grid)." : ".");
            return std::nullopt;
        }
        out.push_back(std::move(ms));
    }
    std::stable_sort(out.begin(), out.end(), [](const MarkSpec& a, const MarkSpec& b) { return a.start < b.start; });
    for (size_t k = 1; k < out.size(); ++k) {
        if (out[k].start < out[k - 1].end) {
            err = "Marks in '" + what + "' overlap at " + std::to_string(out[k].start) + " ms; marks in a layer must not overlap.";
            return std::nullopt;
        }
    }
    return out;
}

bool AddMarks(ISeqAutomationHost& host, EffectLayer* layer, const std::vector<MarkSpec>& marks, nlohmann::json* added, std::string& err) {
    CommandExecutor& exec = Exec(host);
    for (const MarkSpec& m : marks) {
        Effect* e = exec.AddEffect(layer, m.label, "", "", m.start, m.end, EFFECT_NOT_SELECTED, false);
        if (e == nullptr) {
            err = "Could not add the mark at " + std::to_string(m.start) + "-" + std::to_string(m.end) + " ms (it conflicts with an existing mark).";
            return false;
        }
        if (added != nullptr) {
            added->push_back(MarkToJson(e));
        }
    }
    return true;
}

void EnsureLayers(ISeqAutomationHost& host, Element* el, int count) {
    while ((int)el->GetEffectLayerCount() < count) {
        if (Exec(host).InsertLayer(el, (int)el->GetEffectLayerCount()) == nullptr) {
            return;
        }
    }
}

nlohmann::json LayerCounts(const Element* el) {
    nlohmann::json counts = nlohmann::json::array();
    for (size_t l = 0; l < el->GetEffectLayerCount(); ++l) {
        counts.push_back(el->GetEffectLayer((int)l)->GetEffectCount());
    }
    return counts;
}

// ---- getTimingTracks / getTimingMarks -----------------------------------

SeqAutomationResult CmdGetTimingTracks(ISeqAutomationHost& host, const nlohmann::json&) {
    nlohmann::json tracks = nlohmann::json::array();
    for (TimingElement* t : AllTracks(host)) {
        nlohmann::json j;
        j["name"] = t->GetName();
        j["layers"] = (int)t->GetEffectLayerCount();
        j["marks"] = LayerCounts(t);
        j["fixed"] = t->GetFixedTiming();
        j["lyrics"] = IsLyricStructure(t);
        j["active"] = t->GetActive();
        tracks.push_back(std::move(j));
    }
    nlohmann::json body;
    body["tracks"] = std::move(tracks);
    return Ok(body);
}

SeqAutomationResult CmdGetTimingMarks(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto name = GetString(args, "track", err);
    auto layer = GetInt(args, "layer", err);
    auto start = GetInt(args, "start", err);
    auto end = GetInt(args, "end", err);
    if (!err.empty()) return BadArgs(err);
    if (!name || name->empty()) return BadArgs("'track' is required.");
    TimingElement* t = FindTrack(host, *name);
    if (t == nullptr) return NotFound("No timing track named '" + *name + "'.");
    if (layer && (*layer < 0 || *layer >= (long long)t->GetEffectLayerCount())) {
        return NotFound("Timing track '" + *name + "' has no layer " + std::to_string(*layer) + ".");
    }
    const long long ws = start ? *start : LLONG_MIN;
    const long long we = end ? *end : LLONG_MAX;
    nlohmann::json layers = nlohmann::json::array();
    nlohmann::json indexes = nlohmann::json::array();
    for (int l = 0; l < (int)t->GetEffectLayerCount(); ++l) {
        if (layer && *layer != l) continue;
        nlohmann::json marks = nlohmann::json::array();
        for (Effect* e : MarksIn(t->GetEffectLayer(l), ws, we)) {
            marks.push_back(MarkToJson(e));
        }
        layers.push_back(std::move(marks));
        indexes.push_back(l);
    }
    nlohmann::json body;
    body["track"] = t->GetName();
    body["layers"] = std::move(layers);
    body["layerIndexes"] = std::move(indexes);
    return Ok(body);
}

// ---- addTimingTrack ---------------------------------------------------

SeqAutomationResult CmdAddTimingTrack(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto name = GetString(args, "name", err);
    const bool lyrics = BoolOr(args, "lyrics", false, err);
    auto layersArg = GetInt(args, "layers", err);
    const long long index = IntOr(args, "index", -1, err);
    const std::string ifExists = StringOr(args, "ifExists", "error", err);
    const bool snap = BoolOr(args, "snap", true, err);
    if (!err.empty()) return BadArgs(err);
    if (!name) return BadArgs("'name' is required.");
    if (BadTrackName(*name, err)) return BadArgs(err);
    if (ifExists != "error" && ifExists != "replace" && ifExists != "unique") {
        return BadArgs("'ifExists' must be \"error\", \"replace\" or \"unique\".");
    }
    if (index < -1) return BadArgs("'index' must be -1 or a row position.");
    if (layersArg && (*layersArg < 1 || *layersArg > kMaxTimingLayers)) {
        return BadArgs("'layers' must be between 1 and " + std::to_string(kMaxTimingLayers) + ".");
    }
    if (args.contains("marks") && args.contains("layerMarks")) {
        return BadArgs("Give 'marks' or 'layerMarks', not both.");
    }

    std::vector<std::vector<MarkSpec>> fill;
    if (args.contains("marks")) {
        auto m = ParseMarks(host, args["marks"], "marks", snap, err);
        if (!m) return BadArgs(err);
        fill.push_back(std::move(*m));
    } else if (args.contains("layerMarks")) {
        const auto& lm = args["layerMarks"];
        if (!lm.is_array()) return BadArgs("'layerMarks' must be an array of mark arrays, one per layer.");
        for (size_t l = 0; l < lm.size(); ++l) {
            auto m = ParseMarks(host, lm[l], "layerMarks[" + std::to_string(l) + "]", snap, err);
            if (!m) return BadArgs(err);
            fill.push_back(std::move(*m));
        }
    }
    int layerCount = lyrics ? 3 : (layersArg ? (int)*layersArg : 1);
    if ((int)fill.size() > layerCount) {
        if (lyrics || layersArg) {
            return BadArgs("More mark layers (" + std::to_string(fill.size()) + ") than the track's " + std::to_string(layerCount) + " layers.");
        }
        layerCount = (int)fill.size();
    }
    if (layerCount > kMaxTimingLayers) return BadArgs("Too many layers.");

    std::string trackName = *name;
    TimingElement* existing = nullptr;
    if (Element* clash = FindRow(host, trackName)) {
        if (ifExists == "error") {
            return Refused("'" + trackName + "' already exists. Use ifExists \"replace\" or \"unique\", or another name.");
        }
        if (ifExists == "replace") {
            existing = dynamic_cast<TimingElement*>(clash);
            if (existing == nullptr || clash->GetType() != ElementType::ELEMENT_TYPE_TIMING) {
                return Refused("'" + trackName + "' is a model row, not a timing track; it can't be replaced.");
            }
            if (existing->IsFixedTiming()) {
                return Refused("'" + trackName + "' is a fixed-interval timing track; its marks can't be edited.");
            }
            for (size_t l = 0; l < existing->GetEffectLayerCount(); ++l) {
                if (AnyLocked(MarksIn(existing->GetEffectLayer((int)l)))) {
                    return Refused("'" + trackName + "' has locked marks.");
                }
            }
        } else {
            int n = 1;
            std::string candidate;
            do {
                candidate = *name + "-" + std::to_string(n++);
            } while (FindRow(host, candidate) != nullptr);
            trackName = candidate;
        }
    }

    const bool created = existing == nullptr;
    return RunEdit(host, LabelOr(args, "Add Timing Track"), true, [&]() -> SeqAutomationResult {
        TimingElement* t = existing;
        if (created) {
            t = ElementEdits::AddTimingTrack(Seq(host), (int)index, trackName, "");
            if (t == nullptr) return Refused("Could not add the timing track '" + trackName + "'.");
            // As the UI does, so the track shows on the view the user has open.
            Seq(host).AddTimingToCurrentView(trackName);
        } else {
            CommandExecutor& exec = Exec(host);
            for (size_t l = 0; l < t->GetEffectLayerCount(); ++l) {
                for (Effect* e : MarksIn(t->GetEffectLayer((int)l))) {
                    if (!exec.DeleteEffect(e)) return Refused("Could not clear the existing marks of '" + trackName + "'.");
                }
            }
        }
        EnsureLayers(host, t, layerCount);
        if ((int)t->GetEffectLayerCount() < layerCount) return Refused("Could not add the timing layers.");
        std::string e;
        for (size_t l = 0; l < fill.size(); ++l) {
            if (!AddMarks(host, t->GetEffectLayer((int)l), fill[l], nullptr, e)) return Refused(e);
        }
        nlohmann::json body;
        body["track"] = t->GetName();
        body["created"] = created;
        body["layers"] = LayerCounts(t);
        return Ok(body);
    });
}

// ---- setTimingMarks -------------------------------------------------------

SeqAutomationResult CmdSetTimingMarks(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto name = GetString(args, "track", err);
    const long long layerIdx = IntOr(args, "layer", 0, err);
    auto start = GetInt(args, "start", err);
    auto end = GetInt(args, "end", err);
    const bool trim = BoolOr(args, "trim", true, err);
    const bool snap = BoolOr(args, "snap", true, err);
    if (!err.empty()) return BadArgs(err);
    if (!name || name->empty()) return BadArgs("'track' is required.");
    if (!args.contains("marks")) return BadArgs("'marks' is required (use an empty array to clear).");
    auto marks = ParseMarks(host, args["marks"], "marks", snap, err);
    if (!marks) return BadArgs(err);
    TimingElement* t = FindTrack(host, *name);
    if (t == nullptr) return NotFound("No timing track named '" + *name + "'.");
    if (layerIdx < 0 || layerIdx >= (long long)t->GetEffectLayerCount()) {
        return NotFound("Timing track '" + *name + "' has no layer " + std::to_string(layerIdx) + ".");
    }
    if (t->IsFixedTiming()) {
        return Refused("'" + *name + "' is a fixed-interval timing track; its marks can't be edited.");
    }
    EffectLayer* layer = t->GetEffectLayer((int)layerIdx);

    const bool windowed = start.has_value() || end.has_value();
    long long ws = LLONG_MIN, we = LLONG_MAX;
    if (windowed) {
        ws = start ? (snap ? SnapMS(host, *start) : *start) : 0;
        we = end ? (snap ? SnapMS(host, *end) : *end) : INT_MAX;
        if (we <= ws) return BadArgs("'end' must be after 'start'.");
        for (const MarkSpec& m : *marks) {
            if (m.start < ws || m.end > we) {
                return BadArgs("Mark " + std::to_string(m.start) + "-" + std::to_string(m.end) + " ms lies outside the window " + std::to_string(ws) + "-" + std::to_string(we) + " ms.");
            }
        }
    }

    struct Change {
        Effect* e;
        bool remove;
        bool split;
        int keepStart, keepEnd;
        int tailStart, tailEnd;
        std::string label;
    };
    std::vector<Change> plan;
    int deleted = 0, trimmed = 0;
    for (Effect* e : MarksIn(layer, ws, we)) {
        if (e->IsLocked()) {
            return Refused("A locked mark at " + std::to_string(e->GetStartTimeMS()) + " ms is in the way.");
        }
        Change c{ e, true, false, 0, 0, 0, 0, e->GetEffectName() };
        if (windowed && trim) {
            const bool leftOut = e->GetStartTimeMS() < ws;
            const bool rightOut = e->GetEndTimeMS() > we;
            if (leftOut && rightOut) {
                c.remove = false;
                c.split = true;
                c.keepStart = e->GetStartTimeMS();
                c.keepEnd = (int)ws;
                c.tailStart = (int)we;
                c.tailEnd = e->GetEndTimeMS();
            } else if (leftOut) {
                c.remove = false;
                c.keepStart = e->GetStartTimeMS();
                c.keepEnd = (int)ws;
            } else if (rightOut) {
                c.remove = false;
                c.keepStart = (int)we;
                c.keepEnd = e->GetEndTimeMS();
            }
        }
        if (c.remove) ++deleted; else ++trimmed;
        plan.push_back(std::move(c));
    }

    return RunEdit(host, LabelOr(args, "Set Timing Marks"), false, [&]() -> SeqAutomationResult {
        CommandExecutor& exec = Exec(host);
        for (const Change& c : plan) {
            if (c.remove) {
                if (!exec.DeleteEffect(c.e)) return Refused("Could not remove an existing mark.");
            } else {
                if (!exec.MoveEffect(c.e, c.keepStart, c.keepEnd)) return Refused("Could not trim an existing mark.");
                if (c.split && exec.AddEffect(layer, c.label, "", "", c.tailStart, c.tailEnd, EFFECT_NOT_SELECTED, false) == nullptr) {
                    return Refused("Could not split an existing mark.");
                }
            }
        }
        nlohmann::json added = nlohmann::json::array();
        std::string e;
        if (!AddMarks(host, layer, *marks, &added, e)) return Refused(e);
        nlohmann::json body;
        body["deleted"] = deleted;
        body["trimmed"] = trimmed;
        body["added"] = (int)added.size();
        body["marks"] = std::move(added);
        return Ok(body);
    });
}

// ---- breakdownLyrics ----------------------------------------------------

struct Span {
    int start, end;
    std::string text;
};

std::vector<Span> SpansIn(EffectLayer* layer, long long ws, long long we) {
    std::vector<Span> out;
    for (Effect* e : MarksIn(layer, ws, we)) {
        out.push_back({ e->GetStartTimeMS(), e->GetEndTimeMS(), e->GetEffectName() });
    }
    return out;
}

SeqAutomationResult CmdBreakdownLyrics(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto name = GetString(args, "track", err);
    auto start = GetInt(args, "start", err);
    auto end = GetInt(args, "end", err);
    const bool doWords = BoolOr(args, "words", true, err);
    const bool doPhonemes = BoolOr(args, "phonemes", true, err);
    auto languageArg = GetString(args, "language", err);
    if (!err.empty()) return BadArgs(err);
    if (!name || name->empty()) return BadArgs("'track' is required.");
    TimingElement* t = FindTrack(host, *name);
    if (t == nullptr) return NotFound("No timing track named '" + *name + "'.");
    if (t->IsFixedTiming()) {
        return Refused("'" + *name + "' is a fixed-interval timing track; its marks can't be edited.");
    }
    const long long ws = start ? *start : LLONG_MIN;
    const long long we = end ? *end : LLONG_MAX;
    if (we <= ws) return BadArgs("'end' must be after 'start'.");
    const std::string language = languageArg && !languageArg->empty() ? Lower(*languageArg) : LYRIC_LANGUAGE_AUTO;
    const bool otherLanguage = language != LYRIC_LANGUAGE_AUTO && language != LYRIC_LANGUAGE_ENGLISH;
    PhonemeDictionary* dict = doPhonemes || otherLanguage ? host.Phonemes() : nullptr;
    if (dict != nullptr) {
        dict->LoadLanguage(language, false);
    }
    if (otherLanguage) {
        const auto known = dict != nullptr ? dict->GetLanguages() : std::vector<std::string>();
        if (std::find(known.begin(), known.end(), language) == known.end()) {
            std::string why;
            if (dict != nullptr) {
                for (const auto& e : dict->LoadErrors()) why += " " + e;
            }
            return BadArgs("No usable dictionary for lyric language '" + language + "' on this host." + why);
        }
    }
    if (doPhonemes && (dict == nullptr || dict->IsEmpty())) {
        std::string why;
        if (dict != nullptr) {
            for (const auto& e : dict->LoadErrors()) why += " " + e;
        }
        return Error(503, "The phoneme dictionary is not available on this host; use \"phonemes\": false to build words only." + why);
    }

    const std::vector<Span> phrases = SpansIn(t->GetEffectLayer(0), ws, we);
    {
        // Each character can become a word or phoneme mark.
        size_t chars = phrases.size();
        for (const Span& p : phrases) chars += p.text.size();
        if (chars > kMaxTimingMarks) {
            return Refused("The phrases are too long to break down at once (more than " + std::to_string(kMaxTimingMarks) +
                           " characters); use a start/end window. Nothing was changed.");
        }
    }
    // The phoneme pass clears under every word in the window, including words
    // outside any phrase (or all of them when the window has no phrases).
    std::vector<Span> existingWords;
    if (t->GetEffectLayerCount() > 1) {
        existingWords = SpansIn(t->GetEffectLayer(1), ws, we);
    }

    auto lockedIn = [&](int layer, const std::vector<Span>& ranges) {
        if ((int)t->GetEffectLayerCount() <= layer) return false;
        for (const Span& s : ranges) {
            if (AnyLocked(MarksIn(t->GetEffectLayer(layer), s.start, s.end))) return true;
        }
        return false;
    };
    if (doWords && (lockedIn(1, phrases) || (doPhonemes && lockedIn(2, phrases)))) {
        return Refused("Locked words or phonemes are in the way.");
    }
    if (doPhonemes && lockedIn(2, existingWords)) {
        return Refused("Locked phonemes are in the way.");
    }

    return RunEdit(host, LabelOr(args, "Breakdown Lyrics"), true, [&]() -> SeqAutomationResult {
        CommandExecutor& exec = Exec(host);
        SequenceElements& se = Seq(host);
        int words = 0, phonemes = 0;
        std::vector<std::string> unknown;
        std::set<std::string> seenUnknown;

        auto clearRange = [&](EffectLayer* layer, int s, int e) {
            for (Effect* ef : MarksIn(layer, s, e)) {
                if (!exec.DeleteEffect(ef)) return false;
            }
            return true;
        };

        if (doWords && !phrases.empty()) {
            EnsureLayers(host, t, 2);
            EffectLayer* wl = t->GetEffectLayer(1);
            if (wl == nullptr) return Error(500, "Could not create the word layer.");
            for (const Span& p : phrases) {
                if (!clearRange(wl, p.start, p.end)) return Refused("Could not clear the existing words.");
                BreakdownPhrase(wl, p.start, p.end, p.text, se.GetFrequency(), se.get_undo_mgr());
                words += (int)MarksIn(wl, p.start, p.end).size();
            }
        }

        if (doPhonemes && t->GetEffectLayerCount() > 1) {
            std::vector<Span> wordSpans = SpansIn(t->GetEffectLayer(1), ws, we);
            if (!wordSpans.empty()) {
                EnsureLayers(host, t, 3);
                EffectLayer* pl = t->GetEffectLayer(2);
                if (pl == nullptr) return Error(500, "Could not create the phoneme layer.");
                const LyricTrackLanguage trackLanguage(*dict, t, language);
                for (const Span& w : wordSpans) {
                    const std::string wordLanguage = trackLanguage.At(w.start);
                    if (!clearRange(pl, w.start, w.end)) return Refused("Could not clear the existing phonemes.");
                    std::vector<std::string> probe;
                    dict->BreakdownWord(w.text, probe, wordLanguage);
                    if (probe.empty() && seenUnknown.insert(w.text).second) {
                        unknown.push_back(w.text);
                    }
                    BreakdownWord(pl, w.start, w.end, w.text, se.GetFrequency(), *dict, se.get_undo_mgr(), wordLanguage);
                    phonemes += (int)MarksIn(pl, w.start, w.end).size();
                }
            }
        }

        nlohmann::json body;
        body["words"] = words;
        body["phonemes"] = phonemes;
        body["unknownWords"] = unknown;
        if (dict != nullptr && !dict->LoadErrors().empty()) {
            body["warnings"] = dict->LoadErrors();
        }
        return Ok(body);
    });
}

// ---- renameTimingTrack / deleteTimingTrack ------------------------------

static bool SameSettings(const SettingsMap& a, const SettingsMap& b) {
    if (a.size() != b.size()) return false;
    auto ib = b.begin();
    for (auto ia = a.begin(); ia != a.end(); ++ia, ++ib) {
        if (ia->first != ib->first || (const std::string&)ia->second != (const std::string&)ib->second) return false;
    }
    return true;
}

SeqAutomationResult CmdRenameTimingTrack(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto track = GetString(args, "track", err);
    auto name = GetString(args, "name", err);
    if (!err.empty()) return BadArgs(err);
    if (!track || track->empty()) return BadArgs("'track' is required.");
    if (!name) return BadArgs("'name' is required.");
    if (BadTrackName(*name, err)) return BadArgs(err);
    TimingElement* t = FindTrack(host, *track);
    if (t == nullptr) return NotFound("No timing track named '" + *track + "'.");
    if (*name != *track && FindRow(host, *name) != nullptr) {
        return Refused("'" + *name + "' already exists.");
    }
    // The rename rewrites the effects that name the track, on whatever row
    // they are, in one command the session check can't see inside. So in a
    // session limited to some rows, note every effect outside them that has
    // a setting naming the track (each effect type picks its own keys), and
    // refuse (rolling back) if the rename changed any of them.
    std::vector<std::pair<Effect*, SettingsMap>> outside;
    if (const auto& allowed = host.SessionRows(); !allowed.empty()) {
        std::set<Element*> ok;
        for (const auto& a : allowed) {
            Element* el = FindRow(host, a);
            if (el == nullptr) continue;
            ok.insert(el);
            if (auto* me = dynamic_cast<ModelElement*>(el)) {
                for (int i = 0; i < me->GetSubModelAndStrandCount(); ++i) ok.insert(me->GetSubModel(i));
            }
        }
        auto note = [&](Element* row, EffectLayer* layer) {
            if (ok.count(row) != 0) return;
            for (Effect* e : layer->GetAllEffects()) {
                for (const auto& kv : e->GetSettings()) {
                    if ((const std::string&)kv.second == *track) {
                        outside.emplace_back(e, e->GetSettings());
                        break;
                    }
                }
            }
        };
        for (Element* row : AllRows(host, false, false)) {
            for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) note(row, row->GetEffectLayer((int)l));
            if (auto* me = dynamic_cast<ModelElement*>(row)) {
                for (int i = 0; i < me->GetSubModelAndStrandCount(); ++i) {
                    SubModelElement* sub = me->GetSubModel(i);
                    if (sub == nullptr) continue;
                    for (size_t l = 0; l < sub->GetEffectLayerCount(); ++l) note(sub, sub->GetEffectLayer((int)l));
                    if (auto* st = dynamic_cast<StrandElement*>(sub)) {
                        for (int n = 0; n < st->GetNodeLayerCount(); ++n) note(st, st->GetNodeLayer(n));
                    }
                }
            }
        }
    }
    return RunEdit(host, LabelOr(args, "Rename Timing Track"), true, [&]() -> SeqAutomationResult {
        if (*name != *track && !ElementEdits::RenameTimingTrack(Seq(host), *track, *name)) {
            return Refused("Could not rename '" + *track + "'.");
        }
        for (const auto& [e, before] : outside) {
            if (!SameSettings(e->GetSettings(), before)) {
                return Refused("Effects on '" + e->GetParentEffectLayer()->GetParentElement()->GetFullName() +
                               "', outside the edit session's rows, use '" + *track + "'; renaming it would change them. Nothing was changed.");
            }
        }
        nlohmann::json body;
        body["track"] = *name;
        return Ok(body);
    });
}

int CountReferences(ISeqAutomationHost& host, const std::string& track) {
    int n = 0;
    for (Element* row : AllRows(host, true, false)) {
        for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) {
            for (Effect* e : row->GetEffectLayer((int)l)->GetAllEffects()) {
                for (const auto& kv : e->GetSettings()) {
                    if (((const std::string&)kv.second) == track &&
                        (kv.first.find("TimingTrack") != std::string::npos || kv.first.find("MIDITrack") != std::string::npos)) {
                        ++n;
                        break;
                    }
                }
            }
        }
    }
    return n;
}

SeqAutomationResult CmdDeleteTimingTrack(ISeqAutomationHost& host, const nlohmann::json& args) {
    std::string err;
    auto track = GetString(args, "track", err);
    if (!err.empty()) return BadArgs(err);
    if (!track || track->empty()) return BadArgs("'track' is required.");
    TimingElement* t = FindTrack(host, *track);
    if (t == nullptr) return NotFound("No timing track named '" + *track + "'.");
    for (size_t l = 0; l < t->GetEffectLayerCount(); ++l) {
        if (AnyLocked(MarksIn(t->GetEffectLayer((int)l)))) {
            return Refused("'" + *track + "' has locked marks.");
        }
    }
    const int refs = CountReferences(host, *track);
    return RunEdit(host, LabelOr(args, "Delete Timing Track"), true, [&]() -> SeqAutomationResult {
        if (!ElementEdits::DeleteElement(Seq(host), *track)) {
            return Refused("Could not delete '" + *track + "'.");
        }
        nlohmann::json body;
        body["referencedBy"] = refs;
        return Ok(body);
    });
}

nlohmann::json Schema(const std::string& s) {
    return nlohmann::json::parse(s);
}

} // namespace

void RegisterTimingCommands(std::vector<SeqAutomationCommand>& out) {
    static const char* markDef = R"({"type":"object","properties":{
        "start":{"type":"integer","description":"Start in ms."},
        "end":{"type":"integer","description":"End in ms (after start)."},
        "label":{"type":"string","description":"Mark text (may be empty)."}},"required":["start","end"]})";
    const std::string mark = markDef;

    out.push_back({ "getTimingTracks",
                    "List the timing tracks of the open sequence: name, layer count, marks per layer, fixed interval "
                    "in ms (0 = not fixed), whether it has the lyric phrase/word/phoneme layers, and whether it is active.",
                    Schema(R"({"type":"object","properties":{}})"),
                    &CmdGetTimingTracks, false, false, true });

    out.push_back({ "getTimingMarks",
                    "Read the marks (start, end, label, uid) of a timing track, one array per layer. Optionally limit "
                    "to one layer and to marks overlapping a time window.",
                    Schema(R"({"type":"object","properties":{
                        "track":{"type":"string","description":"Timing track name."},
                        "layer":{"type":"integer","description":"Only this 0-based layer."},
                        "start":{"type":"integer","description":"Window start in ms."},
                        "end":{"type":"integer","description":"Window end in ms."}},
                        "required":["track"]})"),
                    &CmdGetTimingMarks, false, false, true });

    out.push_back({ "addTimingTrack",
                    "Create a timing track, optionally filled with marks (layer 0 via 'marks', several layers via "
                    "'layerMarks'). lyrics:true makes the 3 phrase/word/phoneme layers. Times snap to the frame grid. "
                    "One undo step.",
                    Schema(R"({"type":"object","properties":{
                        "name":{"type":"string"},
                        "lyrics":{"type":"boolean","description":"Create the 3 lyric layers (phrase, word, phoneme)."},
                        "layers":{"type":"integer","minimum":1,"maximum":16,"description":"Number of layers (default 1)."},
                        "index":{"type":"integer","description":"Row position; -1 (default) = after the existing timing tracks."},
                        "marks":{"type":"array","items":)" + mark + R"(,"description":"Marks for layer 0."},
                        "layerMarks":{"type":"array","items":{"type":"array","items":)" + mark + R"(},"description":"Marks per layer."},
                        "ifExists":{"type":"string","enum":["error","replace","unique"],"description":"If the name is taken: fail (default), replace its marks, or add as name-1."},
                        "snap":{"type":"boolean","description":"Snap times to the frame grid (default true)."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["name"]})"),
                    &CmdAddTimingTrack, true, true, true });

    out.push_back({ "setTimingMarks",
                    "Replace the marks of one timing layer, either the whole layer or only a time window (marks "
                    "straddling a window edge are trimmed unless trim:false). Refused for fixed-interval tracks. "
                    "One undo step.",
                    Schema(R"({"type":"object","properties":{
                        "track":{"type":"string"},
                        "layer":{"type":"integer","description":"0-based layer (default 0)."},
                        "marks":{"type":"array","items":)" + mark + R"(,"description":"The new marks; empty array clears."},
                        "start":{"type":"integer","description":"Window start in ms; omit start and end to replace the whole layer."},
                        "end":{"type":"integer","description":"Window end in ms."},
                        "trim":{"type":"boolean","description":"Trim (default) rather than delete marks straddling a window edge."},
                        "snap":{"type":"boolean","description":"Snap times to the frame grid (default true)."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["track","marks"]})"),
                    &CmdSetTimingMarks, true, true, true });

    out.push_back({ "breakdownLyrics",
                    "On a lyric timing track, rebuild the word layer from the phrase layer and the phoneme layer from "
                    "the words, for phrases/words overlapping an optional time window. Existing words and phonemes "
                    "there are replaced. Reports words the dictionary does not know. One undo step.",
                    Schema(R"({"type":"object","properties":{
                        "track":{"type":"string"},
                        "start":{"type":"integer","description":"Window start in ms (default: whole track)."},
                        "end":{"type":"integer","description":"Window end in ms."},
                        "words":{"type":"boolean","description":"Rebuild words from phrases (default true)."},
                        "phonemes":{"type":"boolean","description":"Rebuild phonemes from words (default true)."},
                        "language":{"type":"string","description":"Language of the lyrics: 'auto' (default, detected phrase by phrase), 'en', or the code of an installed one such as 'fr'."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["track"]})"),
                    &CmdBreakdownLyrics, true, true, true });

    out.push_back({ "renameTimingTrack",
                    "Rename a timing track; effects that reference it by name follow the rename. One undo step.",
                    Schema(R"({"type":"object","properties":{
                        "track":{"type":"string","description":"Current name."},
                        "name":{"type":"string","description":"New name."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["track","name"]})"),
                    &CmdRenameTimingTrack, true, false, true });

    out.push_back({ "deleteTimingTrack",
                    "Delete a timing track and its marks. Effects that name the track are left alone; the response "
                    "says how many ('referencedBy'). One undo step.",
                    Schema(R"({"type":"object","properties":{
                        "track":{"type":"string"},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["track"]})"),
                    &CmdDeleteTimingTrack, true, true, true });
}

} // namespace SeqAuto
