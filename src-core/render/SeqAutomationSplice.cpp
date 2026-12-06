/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// Sequence-length and audio-track automation: setSequenceDuration,
// spliceSequence (cut time ranges out, insert space), getAudioTracks,
// addAudioTrack, renameAudioTrack, removeAudioTrack.
//
// The duration and the alternate audio tracks live in the sequence file,
// not in the elements; they change through SetSequenceSettingsCommand so
// that each command is one undo step with its effect, mark, tag and song
// structure changes, and reaches a collaboration session like other edits.

#include "SeqAutomationInternal.h"

#include "CommandExecutor.h"
#include "Effect.h"
#include "EffectLayer.h"
#include "Element.h"
#include "SequenceElementCommands.h"
#include "SequenceElements.h"
#include "SequenceFile.h"
#include "SongStructureManager.h"
#include "xLightsShowContext.h"
#include "../utils/ExternalHooks.h"
#include "../utils/FileUtils.h"
#include "../utils/UtilClasses.h"

#include <functional>

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace SeqAuto {

namespace {

using nlohmann::json;

constexpr int kMaxDurationMS = 60 * 60 * 1000; // the desktop warns past an hour

SequenceFile* OpenFile(ISeqAutomationHost& host) {
    return host.Show().GetOpenSequenceFile();
}

// Why sequence settings can't change now, or code 0.
SeqAutomationResult SettingsRefusal(ISeqAutomationHost& host, const std::string& what) {
    if (host.IsCollabClient()) {
        return Refused("The sequence settings can't be changed (" + what + ") while joined to a collaboration session; run it on the host.");
    }
    if (host.Show().IsSequenceSettingsLocked()) {
        std::string why = host.Show().GetSequenceSettingsLockReason();
        return Refused("The sequence settings are locked" + (why.empty() ? std::string() : " (" + why + ")") + ", so " + what +
                       " isn't possible now.");
    }
    if (OpenFile(host) == nullptr) {
        return Error(503, "No sequence file is open.");
    }
    SeqAutomationResult ok;
    ok.code = 0;
    return ok;
}

SeqAutomationResult StopRender(ISeqAutomationHost& host) {
    if (!host.Show().AbortRender()) {
        return Error(503, "The render did not stop, so the sequence length can't change now; try again in a moment.");
    }
    SeqAutomationResult ok;
    ok.code = 0;
    return ok;
}

bool IsMediaSequence(SequenceFile* sf) {
    return sf->GetSequenceType() == "Media";
}

// Every effect layer of the sequence, timing tracks included, except the
// fixed-interval timing tracks (their marks are regenerated from the
// duration when the sequence opens and can't be edited).
struct LayerRef {
    Element* row = nullptr;
    EffectLayer* layer = nullptr;
    bool timing = false;
};

std::vector<LayerRef> EditableLayers(ISeqAutomationHost& host, std::vector<std::string>& fixedSkipped) {
    std::vector<LayerRef> out;
    for (Element* row : AllRows(host, true, true)) {
        const bool timing = row->GetType() == ElementType::ELEMENT_TYPE_TIMING;
        if (timing) {
            auto* te = dynamic_cast<TimingElement*>(row);
            if (te != nullptr && te->IsFixedTiming()) {
                fixedSkipped.push_back(row->GetName());
                continue;
            }
        }
        for (size_t l = 0; l < row->GetEffectLayerCount(); ++l) {
            if (EffectLayer* layer = row->GetEffectLayer((int)l)) {
                out.push_back({ row, layer, timing });
            }
        }
        if (auto* strand = dynamic_cast<StrandElement*>(row)) {
            for (int n = 0; n < strand->GetNodeLayerCount(); ++n) {
                if (EffectLayer* layer = strand->GetNodeLayer(n)) {
                    out.push_back({ row, layer, false });
                }
            }
        }
    }
    return out;
}

std::vector<Effect*> SortedEffects(EffectLayer* layer) {
    std::vector<Effect*> v;
    for (int i = 0; i < layer->GetEffectCount(); ++i) {
        if (Effect* e = layer->GetEffect(i)) v.push_back(e);
    }
    std::stable_sort(v.begin(), v.end(), [](const Effect* a, const Effect* b) { return a->GetStartTimeMS() < b->GetStartTimeMS(); });
    return v;
}

// Edits that keep a locked effect locked: unlock, change, lock again (what
// clearTimeRange does), so the steps are valid in strict mode too.
bool MoveKeepingLock(CommandExecutor& exec, Effect* ef, int start, int end, std::string& err) {
    const bool locked = ef->IsLocked();
    if (locked && !exec.SetEffectLocked(ef, false)) {
        err = "Could not unlock a locked effect.";
        return false;
    }
    if (!exec.MoveEffect(ef, start, end)) {
        err = "Could not move an effect.";
        return false;
    }
    if (locked && !exec.SetEffectLocked(ef, true)) {
        err = "Could not re-lock a moved effect.";
        return false;
    }
    return true;
}

bool DeleteKeepingNothing(CommandExecutor& exec, Effect* ef, std::string& err) {
    if (ef->IsLocked() && !exec.SetEffectLocked(ef, false)) {
        err = "Could not unlock a locked effect.";
        return false;
    }
    if (!exec.DeleteEffect(ef)) {
        err = "Could not delete an effect.";
        return false;
    }
    return true;
}

struct Counts {
    int deleted = 0;
    int trimmed = 0;
    int moved = 0;
    int split = 0;
    int stretched = 0;
    json ToJson() const {
        return json{ { "deleted", deleted }, { "trimmed", trimmed }, { "moved", moved }, { "split", split }, { "stretched", stretched } };
    }
};

// The effects or marks a change starting at `fromMS` would touch (end after
// it) that are locked.
std::vector<std::string> LockedAfter(const std::vector<LayerRef>& layers, int fromMS) {
    std::vector<std::string> out;
    for (const auto& l : layers) {
        for (int i = 0; i < l.layer->GetEffectCount(); ++i) {
            Effect* e = l.layer->GetEffect(i);
            if (e != nullptr && e->IsLocked() && e->GetEndTimeMS() > fromMS) out.push_back(UidString(e->GetUid()));
        }
    }
    return out;
}

SeqAutomationResult LockedRefusal(const std::vector<std::string>& locked, const std::string& what) {
    SeqAutomationResult r = Refused(std::to_string(locked.size()) + " locked effect(s) would be " + what +
                                    "; pass includeLocked:true to change them too (they stay locked). Nothing was changed.");
    r.body["locked"] = locked;
    return r;
}

// Removes [s, e) from one layer and pulls everything after it left.
bool CutLayer(CommandExecutor& exec, const LayerRef& l, int s, int e, Counts& c, std::string& err) {
    const int d = e - s;
    for (Effect* ef : SortedEffects(l.layer)) {
        const int es = ef->GetStartTimeMS();
        const int ee = ef->GetEndTimeMS();
        if (ee <= s) continue;
        if (es >= e) {
            if (!MoveKeepingLock(exec, ef, es - d, ee - d, err)) return false;
            ++c.moved;
        } else if (es >= s && ee <= e) {
            if (!DeleteKeepingNothing(exec, ef, err)) return false;
            ++c.deleted;
        } else if (es < s && ee <= e) {
            if (!MoveKeepingLock(exec, ef, es, s, err)) return false;
            ++c.trimmed;
        } else if (es >= s) { // starts inside, ends after
            if (!MoveKeepingLock(exec, ef, s, ee - d, err)) return false;
            ++c.trimmed;
        } else { // spans the whole cut: the two sides meet
            if (!MoveKeepingLock(exec, ef, es, ee - d, err)) return false;
            ++c.trimmed;
        }
    }
    return true;
}

// Opens [at, at + d) on one layer: everything from `at` on moves right; an
// effect across `at` is split (the tail moves) or stretched.
bool InsertLayer(CommandExecutor& exec, const LayerRef& l, int at, int d, bool split, Counts& c, std::string& err) {
    std::vector<Effect*> v = SortedEffects(l.layer);
    for (auto it = v.rbegin(); it != v.rend(); ++it) {
        Effect* ef = *it;
        const int es = ef->GetStartTimeMS();
        const int ee = ef->GetEndTimeMS();
        if (ee <= at) continue;
        if (es >= at) {
            if (!MoveKeepingLock(exec, ef, es + d, ee + d, err)) return false;
            ++c.moved;
        } else if (!split) {
            if (!MoveKeepingLock(exec, ef, es, ee + d, err)) return false;
            ++c.stretched;
        } else {
            const EffectState orig = EffectState::Of(*ef);
            const bool locked = ef->IsLocked();
            if (!MoveKeepingLock(exec, ef, es, at, err)) return false;
            Effect* tail = exec.AddEffect(l.layer, orig.name, orig.settings, orig.palette, at + d, ee + d, 0, orig.isProtected);
            if (tail == nullptr) {
                err = "Could not split an effect.";
                return false;
            }
            if (locked && !tail->IsLocked() && !exec.SetEffectLocked(tail, true)) {
                err = "Could not lock a split effect.";
                return false;
            }
            ++c.split;
        }
    }
    return true;
}

// The same cut / insert on the timeline tags and every song-structure view.
// Song-structure regions are contiguous sections, so one across the point
// of an insert (or ending on it) stretches instead of splitting.
int ShiftTags(SequenceElements& se, const std::function<int(int)>& map) {
    int moved = 0;
    for (int t = 0; t < SequenceElements::TagCount; ++t) {
        const int pos = se.GetTagPosition(t);
        if (pos < 0) continue;
        const int np = map(pos);
        if (np != pos && ElementEdits::SetTagPosition(se, t, np, true)) ++moved;
    }
    return moved;
}

bool ShiftSongStructure(SequenceElements& se, const std::function<bool(SongStructureRegion&)>& map) {
    return ElementEdits::EditSongStructure(se, [&](SongStructureManager& ssm) {
        std::vector<SongStructureView> views = ssm.GetViews();
        for (auto& v : views) {
            std::vector<SongStructureRegion> kept;
            for (auto r : v.regions) {
                if (map(r)) kept.push_back(r);
            }
            v.regions = std::move(kept);
        }
        ssm.ReplaceViews(views);
    });
}

// ---- setSequenceDuration ------------------------------------------------------

SeqAutomationResult CmdSetSequenceDuration(ISeqAutomationHost& host, const json& args) {
    std::string err;
    auto ms = GetInt(args, "ms", err);
    const bool clip = BoolOr(args, "clip", false, err);
    const bool keep = BoolOr(args, "keepEffects", false, err);
    const bool includeLocked = BoolOr(args, "includeLocked", false, err);
    const bool allowLong = BoolOr(args, "allowLong", false, err);
    if (!err.empty()) return BadArgs(err);
    if (!ms) return BadArgs("'ms' (the new length in milliseconds) is required.");
    if (clip && keep) return BadArgs("Pass clip or keepEffects, not both.");
    if (auto refuse = SettingsRefusal(host, "changing the duration"); refuse.code != 0) return refuse;
    SequenceFile* sf = OpenFile(host);
    if (IsMediaSequence(sf)) {
        return Refused("This sequence plays an audio file and its length follows the audio, as in Sequence Settings. Use "
                       "spliceSequence after editing the audio, or change the media.");
    }
    const int frame = FrameMS(host);
    int target = SnapMS(host, *ms);
    if (target < frame || target <= 0) return BadArgs("The duration must be at least one frame (" + std::to_string(frame) + " ms).");
    if (target > kMaxDurationMS && !allowLong) {
        return BadArgs("A sequence longer than an hour uses a lot of memory; pass allowLong:true if you mean it.");
    }
    const int before = sf->GetSequenceDurationMS();
    std::vector<std::string> fixed;
    std::vector<LayerRef> layers = EditableLayers(host, fixed);

    // What a shorter length leaves past the end.
    int beyond = 0, spanning = 0;
    std::vector<std::string> lockedPast;
    if (target < before) {
        for (const auto& l : layers) {
            for (int i = 0; i < l.layer->GetEffectCount(); ++i) {
                Effect* e = l.layer->GetEffect(i);
                if (e == nullptr || e->GetEndTimeMS() <= target) continue;
                if (e->GetStartTimeMS() >= target) ++beyond;
                else ++spanning;
                if (e->IsLocked()) lockedPast.push_back(UidString(e->GetUid()));
            }
        }
    }
    if ((beyond > 0 || spanning > 0) && !clip && !keep) {
        SeqAutomationResult r = Refused("Shortening to " + std::to_string(target) + " ms leaves " + std::to_string(beyond) +
                                        " effect(s)/mark(s) wholly past the new end and " + std::to_string(spanning) +
                                        " running over it. Pass clip:true to delete and trim them, or keepEffects:true to keep "
                                        "them past the end (they won't play), as Sequence Settings does. Nothing was changed.");
        r.body["pastEnd"] = beyond;
        r.body["overEnd"] = spanning;
        return r;
    }
    if (clip && !lockedPast.empty() && !includeLocked) {
        return LockedRefusal(lockedPast, "deleted or trimmed");
    }
    if (target == before) {
        return Ok(json{ { "duration", before }, { "changed", false } });
    }
    if (auto stop = StopRender(host); stop.code != 0) return stop;

    Counts c;
    SeqAutomationResult r = RunEdit(host, LabelOr(args, "Change Sequence Duration"), false, [&]() -> SeqAutomationResult {
        CommandExecutor& exec = Exec(host);
        if (clip && target < before) {
            std::string e2;
            for (const auto& l : layers) {
                for (Effect* ef : SortedEffects(l.layer)) {
                    if (ef->GetEndTimeMS() <= target) continue;
                    if (ef->GetStartTimeMS() >= target) {
                        if (!DeleteKeepingNothing(exec, ef, e2)) return Error(500, e2);
                        ++c.deleted;
                    } else {
                        if (!MoveKeepingLock(exec, ef, ef->GetStartTimeMS(), target, e2)) return Error(500, e2);
                        ++c.trimmed;
                    }
                }
            }
        }
        CommandResult res = exec.Execute(std::make_unique<SetSequenceSettingsCommand>(target, std::nullopt));
        if (!res.Ok()) return Refused("The duration could not be changed: " + res.message);
        json body{ { "duration", target }, { "previous", before }, { "changed", true } };
        if (clip) body["clipped"] = c.ToJson();
        if (keep) body["keptPastEnd"] = beyond + spanning;
        if (!fixed.empty()) body["fixedTimingTracks"] = fixed;
        return Ok(body);
    });
    return r;
}

// ---- spliceSequence -------------------------------------------------------------

SeqAutomationResult CmdSpliceSequence(ISeqAutomationHost& host, const json& args) {
    std::string err;
    const bool includeLocked = BoolOr(args, "includeLocked", false, err);
    const bool audioEdited = BoolOr(args, "audioEdited", false, err);
    const std::string spanning = StringOr(args, "spanning", "split", err);
    if (!err.empty()) return BadArgs(err);
    const bool hasCuts = args.contains("cuts") && !args["cuts"].is_null();
    const bool hasInsert = args.contains("insert") && !args["insert"].is_null();
    if (hasCuts == hasInsert) return BadArgs("Pass either 'cuts' (time ranges to remove) or 'insert' ({at, ms}).");
    if (spanning != "split" && spanning != "stretch") return BadArgs("'spanning' must be \"split\" or \"stretch\".");
    if (auto refuse = SettingsRefusal(host, "splicing the sequence"); refuse.code != 0) return refuse;
    SequenceFile* sf = OpenFile(host);
    const int before = sf->GetSequenceDurationMS();
    if (IsMediaSequence(sf) && !audioEdited) {
        return Refused("This sequence plays an audio file, and spliceSequence doesn't edit audio: cutting or inserting time "
                       "would no longer line up with the music. Edit the audio file the same way first, then pass "
                       "audioEdited:true. Nothing was changed.");
    }
    const int frame = FrameMS(host);

    std::vector<std::pair<int, int>> cuts;
    int insertAt = -1, insertMS = 0;
    if (hasCuts) {
        const json& a = args["cuts"];
        if (!a.is_array() || a.empty()) return BadArgs("'cuts' must be a non-empty list of {start, end}.");
        for (const auto& c : a) {
            int s = 0, e = 0;
            if (!c.is_object() || !c.contains("start") || !c.contains("end") || !JsonToInt(c["start"], s) || !JsonToInt(c["end"], e)) {
                return BadArgs("Each cut needs integer 'start' and 'end' (ms).");
            }
            s = SnapMS(host, s);
            e = SnapMS(host, e);
            if (s < 0 || e <= s) return BadArgs("A cut needs 0 <= start < end (after snapping to the " + std::to_string(frame) + " ms frame grid).");
            if (e > before) return BadArgs("A cut ends at " + std::to_string(e) + " ms, past the end of the sequence (" + std::to_string(before) + " ms).");
            cuts.emplace_back(s, e);
        }
        std::sort(cuts.begin(), cuts.end());
        for (size_t i = 1; i < cuts.size(); ++i) {
            if (cuts[i].first < cuts[i - 1].second) return BadArgs("Cuts must not overlap.");
        }
        int total = 0;
        for (const auto& c : cuts) total += c.second - c.first;
        if (before - total < frame) return BadArgs("The cuts would remove the whole sequence.");
    } else {
        const json& in = args["insert"];
        if (!in.is_object() || !in.contains("at") || !in.contains("ms") || !JsonToInt(in["at"], insertAt) || !JsonToInt(in["ms"], insertMS)) {
            return BadArgs("'insert' needs integer 'at' and 'ms'.");
        }
        insertAt = SnapMS(host, insertAt);
        insertMS = SnapMS(host, insertMS);
        if (insertAt < 0 || insertAt > before) return BadArgs("'insert.at' must be within the sequence (0 to " + std::to_string(before) + " ms).");
        if (insertMS <= 0) return BadArgs("'insert.ms' must be at least one frame (" + std::to_string(frame) + " ms).");
        if ((long long)before + insertMS > kMaxDurationMS) return BadArgs("The sequence would be longer than an hour.");
    }

    std::vector<std::string> fixed;
    std::vector<LayerRef> layers = EditableLayers(host, fixed);
    const int from = hasCuts ? cuts.front().first : insertAt;
    if (!includeLocked) {
        auto locked = LockedAfter(layers, from);
        if (!locked.empty()) return LockedRefusal(locked, hasCuts ? "moved, trimmed or deleted" : "moved or split");
    }
    if (auto stop = StopRender(host); stop.code != 0) return stop;

    const std::string defLabel = hasCuts ? "Cut Sequence Time" : "Insert Sequence Time";
    return RunEdit(host, LabelOr(args, defLabel), false, [&]() -> SeqAutomationResult {
        CommandExecutor& exec = Exec(host);
        SequenceElements& se = Seq(host);
        Counts effects, marks;
        std::string e2;
        int after = before;
        if (hasCuts) {
            // Latest first, so earlier cut positions stay valid.
            for (auto it = cuts.rbegin(); it != cuts.rend(); ++it) {
                for (const auto& l : layers) {
                    if (!CutLayer(exec, l, it->first, it->second, l.timing ? marks : effects, e2)) return Error(500, e2);
                }
                after -= it->second - it->first;
            }
        } else {
            for (const auto& l : layers) {
                if (!InsertLayer(exec, l, insertAt, insertMS, spanning == "split", l.timing ? marks : effects, e2)) return Error(500, e2);
            }
            after += insertMS;
        }
        // Tags and song structure follow the same edit.
        auto mapTime = [&](int t) {
            if (hasCuts) {
                int shift = 0;
                for (const auto& c : cuts) {
                    if (t >= c.second) shift += c.second - c.first;
                    else if (t > c.first) shift += t - c.first;
                }
                return t - shift;
            }
            return t >= insertAt ? t + insertMS : t;
        };
        const int tagsMoved = ShiftTags(se, mapTime);
        const bool songChanged = ShiftSongStructure(se, [&](SongStructureRegion& r) {
            if (hasCuts) {
                const int ns = mapTime(r.startTimeMS);
                const int ne = mapTime(r.endTimeMS);
                if (ne <= ns) return false;
                r.startTimeMS = ns;
                r.endTimeMS = ne;
                return true;
            }
            if (r.startTimeMS >= insertAt) {
                r.startTimeMS += insertMS;
                r.endTimeMS += insertMS;
            } else if (r.endTimeMS >= insertAt) {
                r.endTimeMS += insertMS;
            }
            return true;
        });
        CommandResult res = exec.Execute(std::make_unique<SetSequenceSettingsCommand>(after, std::nullopt));
        if (!res.Ok()) return Refused("The duration could not be changed: " + res.message);
        json body{ { "duration", after }, { "previous", before }, { "effects", effects.ToJson() }, { "marks", marks.ToJson() },
                   { "tagsMoved", tagsMoved }, { "songStructureChanged", songChanged } };
        if (!fixed.empty()) body["fixedTimingTracks"] = fixed;
        if (IsMediaSequence(sf)) {
            body["note"] = "The audio file was not changed by xLights; it must already match the new timing.";
        }
        return Ok(body);
    });
}

// ---- audio tracks --------------------------------------------------------------

std::string DisplayName(const AltTrackSetting& t, size_t index) {
    return t.shortname.empty() ? "Track" + std::to_string(index + 1) : t.shortname;
}

std::vector<AltTrackSetting> CurrentTracks(SequenceFile* sf) {
    std::vector<AltTrackSetting> out;
    for (int i = 0; i < sf->GetAltTrackCount(); ++i) {
        out.push_back({ sf->GetAltTrack(i).path, sf->GetAltTrack(i).shortname });
    }
    return out;
}

std::string VCToken(const std::string& name) {
    std::string s;
    for (char ch : name) {
        if (ch == '|') s += "&#124;";
        else s += ch;
    }
    return "|AT=" + s + "|";
}

bool IsTrackChoiceKey(const std::string& key) {
    return key.size() >= 11 && key.compare(key.size() - 11, 11, "_AudioTrack") == 0;
}

// The setting keys of `e` (settings and palette) that name audio track `name`.
std::vector<std::string> KeysUsing(const Effect* e, const std::string& name) {
    std::vector<std::string> keys;
    const std::string tok = VCToken(name);
    auto scan = [&](const SettingsMap& m) {
        for (const auto& [k, v] : m) {
            const std::string& val = v;
            if (IsTrackChoiceKey(k) && val == name) keys.push_back(k);
            else if (k.find("VALUECURVE") != std::string::npos && val.find(tok) != std::string::npos) keys.push_back(k);
        }
    };
    scan(e->GetSettings());
    scan(e->GetPaletteMap());
    return keys;
}

struct TrackUse {
    Effect* effect = nullptr;
    Element* row = nullptr;
    int layer = 0;
    std::vector<std::string> keys;
};

std::vector<TrackUse> UsesOf(ISeqAutomationHost& host, const std::string& name) {
    std::vector<TrackUse> out;
    std::vector<std::string> fixed;
    for (const auto& l : EditableLayers(host, fixed)) {
        if (l.timing) continue;
        for (int i = 0; i < l.layer->GetEffectCount(); ++i) {
            Effect* e = l.layer->GetEffect(i);
            if (e == nullptr) continue;
            auto keys = KeysUsing(e, name);
            if (!keys.empty()) out.push_back({ e, l.row, l.layer->GetLayerNumber() - 1, std::move(keys) });
        }
    }
    return out;
}

json UsesJson(const std::vector<TrackUse>& uses) {
    json a = json::array();
    for (const auto& u : uses) {
        a.push_back(json{ { "uid", UidString(u.effect->GetUid()) }, { "row", u.row->GetFullName() }, { "layer", u.layer },
                          { "effect", u.effect->GetEffectName() }, { "keys", u.keys } });
    }
    return a;
}

// Rewrites references from old track names to new ones ("" = the main
// track) in one pass over the original values, so swapped names don't chain.
bool RewriteReferences(ISeqAutomationHost& host, const std::map<std::string, std::string>& renames, int& changedEffects, std::string& err) {
    if (renames.empty()) return true;
    CommandExecutor& exec = Exec(host);
    std::vector<std::string> fixed;
    for (const auto& l : EditableLayers(host, fixed)) {
        if (l.timing) continue;
        for (int i = 0; i < l.layer->GetEffectCount(); ++i) {
            Effect* e = l.layer->GetEffect(i);
            if (e == nullptr) continue;
            auto rewrite = [&](const SettingsMap& m, SettingsChange& ch) {
                for (const auto& [k, v] : m) {
                    const std::string& val = v;
                    if (IsTrackChoiceKey(k)) {
                        auto it = renames.find(val);
                        if (it != renames.end()) ch.keys[k] = it->second.empty() ? std::string("Main") : it->second;
                    } else if (k.find("VALUECURVE") != std::string::npos && val.find("|AT=") != std::string::npos) {
                        std::string nv = val;
                        for (const auto& [from, to] : renames) {
                            const std::string tok = VCToken(from);
                            size_t p = val.find(tok);
                            if (p == std::string::npos) continue;
                            nv = val.substr(0, p) + (to.empty() ? std::string("|") : VCToken(to)) + val.substr(p + tok.size());
                            break;
                        }
                        if (nv != val) ch.keys[k] = nv;
                    }
                }
            };
            SettingsChange settings, palette;
            rewrite(e->GetSettings(), settings);
            rewrite(e->GetPaletteMap(), palette);
            if (settings.IsEmpty() && palette.IsEmpty()) continue;
            if (!exec.ModifyEffect(e, std::nullopt, settings, palette)) {
                err = "Could not update an effect that uses the track.";
                return false;
            }
            ++changedEffects;
        }
    }
    return true;
}

SeqAutomationResult AudioRefusal(ISeqAutomationHost& host, const std::string& what) {
    if (auto r = SettingsRefusal(host, what); r.code != 0) return r;
    if (Exec(host).GetGate() != nullptr) {
        return Refused("Alternate audio tracks can't change during a collaboration session: the other participants don't get the audio files.");
    }
    SeqAutomationResult ok;
    ok.code = 0;
    return ok;
}

// Replaces the track list with `next`; keptFrom[j] is the old index of new
// track j (or -1 for a new one). References to renamed tracks (including the
// automatic "TrackN" names that renumber) follow; references to removed
// tracks are refused unless `force`, which points them at the main track.
SeqAutomationResult ChangeTracks(ISeqAutomationHost& host, const std::string& label, const std::vector<AltTrackSetting>& next,
                                 const std::vector<int>& keptFrom, bool force, json extra) {
    SequenceFile* sf = OpenFile(host);
    const std::vector<AltTrackSetting> old = CurrentTracks(sf);
    std::set<std::string> seen;
    for (size_t j = 0; j < next.size(); ++j) {
        const std::string n = DisplayName(next[j], j);
        std::string lower = n;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
        if (lower == "main") return BadArgs("\"Main\" names the sequence's own audio; pick another track name.");
        if (!seen.insert(n).second) return Refused("Two audio tracks would both be called \"" + n + "\"; pick another name.");
    }
    std::map<std::string, std::string> renames;
    std::vector<bool> kept(old.size(), false);
    for (size_t j = 0; j < next.size(); ++j) {
        if (keptFrom[j] < 0) continue;
        kept[keptFrom[j]] = true;
        const std::string from = DisplayName(old[keptFrom[j]], keptFrom[j]);
        const std::string to = DisplayName(next[j], j);
        if (from != to) renames[from] = to;
    }
    json orphaned = json::array();
    int orphanCount = 0;
    for (size_t i = 0; i < old.size(); ++i) {
        if (kept[i]) continue;
        const std::string name = DisplayName(old[i], i);
        auto uses = UsesOf(host, name);
        if (!uses.empty()) {
            orphanCount += (int)uses.size();
            orphaned.push_back(json{ { "track", name }, { "usedBy", UsesJson(uses) } });
            renames[name] = ""; // with force: back to the main track
        }
    }
    if (orphanCount > 0 && !force) {
        SeqAutomationResult r = Refused(std::to_string(orphanCount) + " effect(s) use the track being removed. Pass force:true to "
                                        "remove it anyway and point them at the main audio. Nothing was changed.");
        r.body["usedBy"] = orphaned;
        return r;
    }
    if (auto stop = StopRender(host); stop.code != 0) return stop;
    return RunEdit(host, label, false, [&]() -> SeqAutomationResult {
        CommandResult res = Exec(host).Execute(std::make_unique<SetSequenceSettingsCommand>(std::nullopt, next));
        if (!res.Ok()) return Refused("The audio tracks could not be changed: " + res.message);
        int changed = 0;
        std::string e2;
        if (!RewriteReferences(host, renames, changed, e2)) return Error(500, e2);
        json body = std::move(extra);
        json names = json::array();
        for (size_t j = 0; j < next.size(); ++j) names.push_back(DisplayName(next[j], j));
        body["tracks"] = names;
        body["effectsUpdated"] = changed;
        if (orphanCount > 0) body["pointedAtMain"] = orphanCount;
        return Ok(body);
    });
}

int FindTrack(SequenceFile* sf, const std::string& name) {
    for (int i = 0; i < sf->GetAltTrackCount(); ++i) {
        if (sf->GetAltTrackDisplayName(i) == name) return i;
    }
    return -1;
}

SeqAutomationResult CmdGetAudioTracks(ISeqAutomationHost& host, const json& args) {
    (void)args;
    SequenceFile* sf = OpenFile(host);
    if (sf == nullptr) return Error(503, "No sequence file is open.");
    json body;
    body["main"] = json{ { "file", sf->GetMediaFile() }, { "loaded", sf->GetMedia() != nullptr }, { "type", sf->GetSequenceType() } };
    json tracks = json::array();
    for (int i = 0; i < sf->GetAltTrackCount(); ++i) {
        const auto& t = sf->GetAltTrack(i);
        const std::string name = sf->GetAltTrackDisplayName(i);
        tracks.push_back(json{ { "index", i }, { "name", name }, { "shortname", t.shortname }, { "file", t.path },
                               { "loaded", t.audio != nullptr }, { "usedBy", UsesJson(UsesOf(host, name)) } });
    }
    body["tracks"] = tracks;
    body["duration"] = sf->GetSequenceDurationMS();
    return Ok(body);
}

SeqAutomationResult CmdAddAudioTrack(ISeqAutomationHost& host, const json& args) {
    std::string err;
    auto file = GetString(args, "file", err);
    const std::string name = StringOr(args, "name", "", err);
    if (!err.empty()) return BadArgs(err);
    if (!file || file->empty()) return BadArgs("'file' (the audio file) is required.");
    if (auto r = AudioRefusal(host, "adding an audio track"); r.code != 0) return r;
    if (!CallerMayUseFiles(host) && !FileInShow(host, *file)) {
        return Error(403, "A request from another computer can only use audio files in the show or media folders: give a path relative to them.");
    }
    if (CallerMayUseFiles(host)) ObtainAccessToURL(*file);
    const std::string resolved = FileUtils::FixFile(host.Show().GetShowDirectory(), *file);
    if (!FileExists(resolved)) return NotFound("Audio file not found: " + *file);
    SequenceFile* sf = OpenFile(host);
    std::vector<AltTrackSetting> next = CurrentTracks(sf);
    std::vector<int> keptFrom;
    for (size_t i = 0; i < next.size(); ++i) keptFrom.push_back((int)i);
    next.push_back({ resolved, name });
    keptFrom.push_back(-1);
    json extra{ { "name", DisplayName(next.back(), next.size() - 1) }, { "file", resolved } };
    auto r = ChangeTracks(host, LabelOr(args, "Add Audio Track"), next, keptFrom, false, extra);
    if (r.code < 400 && sf->GetAltTrackMedia((int)next.size() - 1) == nullptr) {
        r.body["warning"] = "The track was added but its audio could not be loaded.";
    }
    return r;
}

SeqAutomationResult CmdRenameAudioTrack(ISeqAutomationHost& host, const json& args) {
    std::string err;
    auto name = GetString(args, "name", err);
    auto newName = GetString(args, "newName", err);
    if (!err.empty()) return BadArgs(err);
    if (!name || !newName) return BadArgs("'name' and 'newName' are required ('newName' \"\" goes back to the automatic TrackN name).");
    if (auto r = AudioRefusal(host, "renaming an audio track"); r.code != 0) return r;
    SequenceFile* sf = OpenFile(host);
    const int idx = FindTrack(sf, *name);
    if (idx < 0) return NotFound("No audio track named \"" + *name + "\".");
    std::vector<AltTrackSetting> next = CurrentTracks(sf);
    std::vector<int> keptFrom;
    for (size_t i = 0; i < next.size(); ++i) keptFrom.push_back((int)i);
    next[idx].shortname = *newName;
    if (next == CurrentTracks(sf)) return Ok(json{ { "changed", false } });
    return ChangeTracks(host, LabelOr(args, "Rename Audio Track"), next, keptFrom, false, json{ { "name", DisplayName(next[idx], idx) } });
}

SeqAutomationResult CmdRemoveAudioTrack(ISeqAutomationHost& host, const json& args) {
    std::string err;
    auto name = GetString(args, "name", err);
    const bool force = BoolOr(args, "force", false, err);
    if (!err.empty()) return BadArgs(err);
    if (!name) return BadArgs("'name' is required.");
    if (auto r = AudioRefusal(host, "removing an audio track"); r.code != 0) return r;
    SequenceFile* sf = OpenFile(host);
    const int idx = FindTrack(sf, *name);
    if (idx < 0) return NotFound("No audio track named \"" + *name + "\".");
    std::vector<AltTrackSetting> cur = CurrentTracks(sf);
    std::vector<AltTrackSetting> next;
    std::vector<int> keptFrom;
    for (size_t i = 0; i < cur.size(); ++i) {
        if ((int)i == idx) continue;
        next.push_back(cur[i]);
        keptFrom.push_back((int)i);
    }
    return ChangeTracks(host, LabelOr(args, "Remove Audio Track"), next, keptFrom, force, json{ { "removed", *name } });
}

} // namespace

void RegisterSpliceCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "setSequenceDuration",
                    "Change the open sequence's length (ms, snapped to frames). Shortening past effects or timing marks is "
                    "refused unless clip:true (delete what starts past the new end, trim what runs over it) or "
                    "keepEffects:true (leave them past the end, where they don't play; what Sequence Settings does). "
                    "Refused for a sequence with an audio file (its length follows the audio), on a collaboration client "
                    "and while the sequence settings are locked. Fixed-interval timing tracks keep their marks until "
                    "the sequence is reopened. One undo step.",
                    json::parse(R"({"type":"object","properties":{
                        "ms":{"type":"integer","minimum":1,"description":"New length in milliseconds."},
                        "clip":{"type":"boolean","default":false},
                        "keepEffects":{"type":"boolean","default":false},
                        "includeLocked":{"type":"boolean","default":false,"description":"With clip, also delete/trim locked effects."},
                        "allowLong":{"type":"boolean","default":false,"description":"Allow more than an hour."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["ms"]})"),
                    &CmdSetSequenceDuration, true, true, true });
    out.push_back({ "spliceSequence",
                    "Cut time out of the sequence or insert space into it, on every row and timing track at once. "
                    "cuts:[{start,end}] removes each range: effects and marks inside are deleted, ones across an edge "
                    "trimmed (one across a whole cut is shortened by it), everything after moves left, and the length "
                    "shrinks. insert:{at,ms} moves everything from 'at' right by 'ms' and grows the length; an effect "
                    "across 'at' is split (spanning:\"split\", default; the tail moves) or stretched. Tags and song "
                    "structure follow. Locked effects that would change refuse it unless includeLocked. Fixed-interval "
                    "timing tracks are skipped. Audio is NOT edited: a sequence with an audio file is refused unless "
                    "audioEdited:true (cut the audio the same way first, or the music no longer lines up). One undo step.",
                    json::parse(R"({"type":"object","properties":{
                        "cuts":{"type":"array","items":{"type":"object","properties":{
                            "start":{"type":"integer"},"end":{"type":"integer"}},"required":["start","end"]},
                            "description":"Time ranges (ms) to remove; they must not overlap."},
                        "insert":{"type":"object","properties":{"at":{"type":"integer"},"ms":{"type":"integer","minimum":1}},
                            "required":["at","ms"],"description":"Insert 'ms' of space at 'at'."},
                        "spanning":{"type":"string","enum":["split","stretch"],"default":"split"},
                        "includeLocked":{"type":"boolean","default":false},
                        "audioEdited":{"type":"boolean","default":false,"description":"The audio file already has the same cut/insert."},
                        "label":{"type":"string","description":"Undo label."}}})"),
                    &CmdSpliceSequence, true, true, true });
    out.push_back({ "getAudioTracks",
                    "List the open sequence's audio: the main media file and each alternate track (name, file, whether it "
                    "loaded, and the effects whose settings or value curves use it).",
                    json::parse(R"({"type":"object","properties":{}})"), &CmdGetAudioTracks, false, false, true });
    out.push_back({ "addAudioTrack",
                    "Add an alternate audio track (a stem) to the open sequence. A request from another computer must name "
                    "a file in the show or media folders. Refused during a collaboration session and while the sequence "
                    "settings are locked. One undo step.",
                    json::parse(R"({"type":"object","properties":{
                        "file":{"type":"string","description":"The audio file."},
                        "name":{"type":"string","description":"Short name (default: the automatic TrackN)."},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["file"]})"),
                    &CmdAddAudioTrack, true, true, true });
    out.push_back({ "renameAudioTrack",
                    "Rename an alternate audio track. Effects and value curves that use it are updated to the new name in "
                    "the same undo step. newName \"\" goes back to the automatic TrackN name.",
                    json::parse(R"({"type":"object","properties":{
                        "name":{"type":"string"},"newName":{"type":"string"},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["name","newName"]})"),
                    &CmdRenameAudioTrack, true, true, true });
    out.push_back({ "removeAudioTrack",
                    "Remove an alternate audio track. Refused while effects or value curves use it unless force:true, which "
                    "points them at the main audio. Automatic TrackN names after it renumber and their users follow. "
                    "One undo step.",
                    json::parse(R"({"type":"object","properties":{
                        "name":{"type":"string"},"force":{"type":"boolean","default":false},
                        "label":{"type":"string","description":"Undo label."}},
                        "required":["name"]})"),
                    &CmdRemoveAudioTrack, true, true, true });
}

} // namespace SeqAuto
