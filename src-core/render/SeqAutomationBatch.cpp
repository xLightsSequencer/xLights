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
#include "SequenceElements.h"
#include "UndoManager.h"
#include "xLightsShowContext.h"
#include "../effects/EffectManager.h"
#include "../effects/FacesEffect.h"

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <unordered_map>

namespace SeqAuto {

namespace {

constexpr size_t kMaxOps = 20000;
constexpr int kMaxLayerIndex = 1000;

struct OpError {
    int code = 400;
    std::string msg;
};

struct Parsed {
    std::string type;
    std::string ref;     // add: name to define; other ops: name of the effect to act on
    std::optional<SeqObjectId> uid;
    Element* row = nullptr;
    int node = -1; // >= 0: `row` is a strand and this is its node row
    bool hasLayer = false;
    bool autoLayer = false;
    int layer = 0;
    std::string name;
    bool hasName = false;
    std::optional<long long> start;
    std::optional<long long> end;
    bool snap = true;
    std::string overlap;
    std::string settingsNative;
    std::string paletteNative;
    std::optional<SettingsChange> settingsChange;
    std::optional<SettingsChange> paletteChange;
    bool value = true;
};

struct Batch {
    ISeqAutomationHost& host;
    CommandExecutor& exec;
    std::unordered_map<SeqObjectId, Effect*> cache;
    std::map<std::string, SeqObjectId> refs;

    explicit Batch(ISeqAutomationHost& h) :
        host(h), exec(Exec(h)) {}

    Effect* Lookup(SeqObjectId uid) {
        auto it = cache.find(uid);
        if (it != cache.end()) return it->second;
        EffectRef r = FindEffect(host, uid);
        if (!r) return nullptr;
        cache[uid] = r.effect;
        return r.effect;
    }
    // A trim can delete or re-create effects the cache still points at.
    void Forget() { cache.clear(); }
};

// Where an effect goes: a row, or one node row of a strand (which has just
// its one layer, and no layers to add or remove).
struct Target {
    Element* row = nullptr;
    int node = -1;
    bool IsNode() const { return node >= 0; }
    int LayerCount() const {
        if (IsNode()) return 1;
        return (int)row->GetEffectLayerCount();
    }
    EffectLayer* LayerAt(int i) const {
        if (IsNode()) {
            auto* strand = dynamic_cast<StrandElement*>(row);
            return i == 0 && strand != nullptr ? strand->GetNodeLayer(node) : nullptr;
        }
        return row->GetEffectLayer(i);
    }
    std::string Name() const {
        if (IsNode()) {
            if (const auto* strand = dynamic_cast<const StrandElement*>(row)) return NodeRowName(strand, node);
        }
        return row->GetFullName();
    }
};

Target TargetOf(const EffectRef& r) { return { r.row, r.node }; }

bool IsFixedTimingRow(const Element* row) {
    const auto* te = dynamic_cast<const TimingElement*>(row);
    return te != nullptr && te->IsFixedTiming();
}

std::string FixedTimingText(const Element* row) {
    return "'" + row->GetFullName() + "' is a fixed-interval timing track; its marks can't be edited.";
}

EffectRef LocOf(Effect* effect) {
    return RefOf(effect);
}

nlohmann::json ResultFor(const char* op, Effect* e) {
    EffectRef ref = LocOf(e);
    nlohmann::json j = nlohmann::json::object();
    j["op"] = op;
    j["uid"] = UidString(e->GetUid());
    j["row"] = RowNameOf(ref);
    j["layer"] = ref.layerIndex;
    j["name"] = e->GetEffectName();
    j["start"] = e->GetStartTimeMS();
    j["end"] = e->GetEndTimeMS();
    return j;
}

Effect* Overlapping(const EffectLayer* layer, int s, int e, const Effect* ignore) {
    for (Effect* ef : layer->GetEffects()) {
        if (ef != ignore && ef->GetStartTimeMS() < e && ef->GetEndTimeMS() > s) {
            return ef;
        }
    }
    return nullptr;
}

// Every non-timing row (model, submodel, strand) refuses an effect type that doesn't exist.
bool IsEffectRow(const Element* row) {
    return row != nullptr && row->GetType() != ElementType::ELEMENT_TYPE_TIMING;
}

bool KnownEffectName(ISeqAutomationHost& host, const std::string& name) {
    if (name.empty() || name == "Random") return false;
    return host.Show().GetEffectManager().GetEffectIndex(name) != -1;
}

std::optional<OpError> ParseTimes(ISeqAutomationHost& host, const nlohmann::json& op, bool snapAll, Parsed& p) {
    std::string err;
    p.snap = BoolOr(op, "snap", snapAll, err);
    auto s = GetInt(op, "start", err);
    auto e = GetInt(op, "end", err);
    if (!err.empty()) return OpError{ 400, err };
    if (s && *s < 0) return OpError{ 400, "'start' must not be negative." };
    if (s) p.start = p.snap ? SnapMS(host, *s) : *s;
    if (e) p.end = p.snap ? SnapMS(host, *e) : *e;
    if (p.start && *p.start < 0) return OpError{ 400, "'start' must not be negative." }; // and after snapping
    if (p.start && p.end && *p.end <= *p.start) {
        return OpError{ 400, "'end' must be after 'start' (times snap to the frame grid, an effect is at least one frame long)." };
    }
    return std::nullopt;
}

std::optional<OpError> ParseLayer(const nlohmann::json& op, Parsed& p) {
    p.layer = 0;
    p.autoLayer = false;
    p.hasLayer = op.contains("layer") && !op["layer"].is_null();
    if (!p.hasLayer) return std::nullopt;
    const auto& l = op["layer"];
    if (l.is_string() && l.get<std::string>() == "auto") {
        p.autoLayer = true;
        return std::nullopt;
    }
    std::string err;
    long long n = IntOr(op, "layer", -1, err);
    if (!err.empty() || n < 0 || n > kMaxLayerIndex) {
        return OpError{ 400, "'layer' must be a layer index (0 = top, at most " + std::to_string(kMaxLayerIndex) + ") or \"auto\"." };
    }
    p.layer = (int)n;
    return std::nullopt;
}

std::optional<OpError> ParseSettings(const nlohmann::json& op, bool forAdd, Parsed& p) {
    std::string err;
    const bool replace = BoolOr(op, "replace", false, err);
    if (!err.empty()) return OpError{ 400, err };
    for (const char* key : { "settings", "palette" }) {
        if (!op.contains(key) || op[key].is_null()) continue;
        const bool isSettings = std::string(key) == "settings";
        if (forAdd) {
            auto native = ToNativeSettings(op[key], err);
            if (!native) return OpError{ 400, std::string("'") + key + "': " + err };
            (isSettings ? p.settingsNative : p.paletteNative) = *native;
        } else {
            auto ch = ToSettingsChange(op[key], replace, err);
            if (!ch) return OpError{ 400, std::string("'") + key + "': " + err };
            (isSettings ? p.settingsChange : p.paletteChange) = std::move(*ch);
        }
    }
    return std::nullopt;
}

// Applies one parsed op. Fills `res`; returns an error, or std::nullopt (also
// when the op was skipped, which `res` then says).
class Applier {
public:
    Applier(Batch& b, const std::string& defaultOverlap) :
        _b(b), _defaultOverlap(defaultOverlap) {}

    std::optional<OpError> Apply(const Parsed& p, nlohmann::json& res) {
        if (p.type == "add") return Add(p, res);
        Effect* e = Resolve(p);
        if (e == nullptr) {
            return OpError{ 404, "The effect to act on no longer exists (deleted or replaced earlier in this batch)." };
        }
        if (p.type == "update") return Update(p, e, res);
        if (p.type == "move") return Move(p, e, res);
        if (p.type == "delete") return Delete(e, res);
        return SetFlag(p, e, res);
    }

private:
    Batch& _b;
    std::string _defaultOverlap;

    Effect* Resolve(const Parsed& p) {
        SeqObjectId uid = kNoSeqObjectId;
        if (p.uid) {
            uid = *p.uid;
        } else {
            auto it = _b.refs.find(p.ref);
            if (it == _b.refs.end()) return nullptr;
            uid = it->second;
        }
        return _b.Lookup(uid);
    }

    static std::string Describe(const Effect* e) {
        EffectRef r = LocOf(const_cast<Effect*>(e));
        return "effect " + UidString(e->GetUid()) + " (" + e->GetEffectName() + " " + std::to_string(e->GetStartTimeMS()) + "-" +
               std::to_string(e->GetEndTimeMS()) + " on " + RowNameOf(r) + " layer " +
               std::to_string(r.layerIndex) + ")";
    }

    struct Placement {
        EffectLayer* layer = nullptr;
        bool skipped = false;
        std::optional<OpError> err;
    };

    // Finds (or creates) the layer for [s, e) and settles overlaps.
    // `self` is an effect being moved that must not count as an overlap.
    Placement Place(const Target& t, bool autoLayer, int layerIdx, int s, int e, Effect* self, const std::string& overlap) {
        Placement out;
        Element* row = t.row;
        const int count = t.LayerCount();
        if (autoLayer) {
            for (int l = 0; l < count; ++l) {
                EffectLayer* layer = t.LayerAt(l);
                if (layer != nullptr && Overlapping(layer, s, e, self) == nullptr) {
                    out.layer = layer;
                    return out;
                }
            }
            if (t.IsNode()) {
                out.err = OpError{ 409, "'" + t.Name() + "' is a node row, which has one layer, and it is already occupied there." };
                return out;
            }
            out.layer = _b.exec.InsertLayer(row, count);
            if (out.layer == nullptr) out.err = OpError{ 409, "Could not add a layer to '" + row->GetFullName() + "'." };
            return out;
        }
        if (t.IsNode() && layerIdx != 0) {
            out.err = OpError{ 400, "'" + t.Name() + "' is a node row; it has only layer 0." };
            return out;
        }
        while (t.LayerCount() <= layerIdx) {
            if (_b.exec.InsertLayer(row, t.LayerCount()) == nullptr) {
                out.err = OpError{ 409, "Could not add a layer to '" + row->GetFullName() + "'." };
                return out;
            }
        }
        EffectLayer* layer = t.LayerAt(layerIdx);
        if (layer == nullptr) {
            out.err = OpError{ 404, "Layer " + std::to_string(layerIdx) + " does not exist on '" + t.Name() + "'." };
            return out;
        }
        out.layer = layer;
        Effect* other = Overlapping(layer, s, e, self);
        if (other == nullptr) return out;
        if (overlap == "skip") {
            out.skipped = true;
            return out;
        }
        if (overlap == "trim") {
            std::vector<std::pair<int, int>> windows;
            if (self != nullptr && self->GetParentEffectLayer() == layer) {
                const int cs = self->GetStartTimeMS();
                const int ce = self->GetEndTimeMS();
                if (s < std::min(e, cs)) windows.push_back({ s, std::min(e, cs) });
                if (e > std::max(s, ce)) windows.push_back({ std::max(s, ce), e });
            } else {
                windows.push_back({ s, e });
            }
            // A locked effect isn't trimmed, so the op would fail after its
            // unlocked neighbours were already cut; refuse before touching any.
            for (const auto& w : windows) {
                for (int i = 0; i < layer->GetEffectCount(); ++i) {
                    Effect* ef = layer->GetEffect(i);
                    if (ef == self || !ef->IsLocked()) continue;
                    if (ef->GetStartTimeMS() < w.second && ef->GetEndTimeMS() > w.first) {
                        out.err = OpError{ 409, "The window overlaps " + Describe(ef) + ", which is locked; nothing was trimmed." };
                        return out;
                    }
                }
            }
            _b.Forget();
            for (const auto& w : windows) {
                ClearStats stats;
                std::string err;
                if (!ClearLayerWindow(_b.host, layer, w.first, w.second, "trim", false, stats, err)) {
                    out.err = OpError{ 409, "Could not clear the window: " + err };
                    return out;
                }
            }
            other = Overlapping(layer, s, e, self);
            if (other == nullptr) return out;
            out.err = OpError{ 409, "The window still overlaps " + Describe(other) + " after trimming (locked effects are not trimmed)." };
            return out;
        }
        out.err = OpError{ 409, "The new time range overlaps " + Describe(other) + "; use onOverlap \"skip\" or \"trim\" to resolve overlaps." };
        return out;
    }

    // An op that fails (or is skipped) after Place added layers to the end of
    // `row` takes the empty ones away again, so a non-atomic batch doesn't
    // leave them behind.
    void DropAddedLayers(const Target& t, int before) {
        Element* row = t.row;
        while (!t.IsNode() && (int)row->GetEffectLayerCount() > before) {
            const int last = (int)row->GetEffectLayerCount() - 1;
            EffectLayer* layer = row->GetEffectLayer(last);
            if (layer == nullptr || layer->GetEffectCount() != 0 || !_b.exec.RemoveLayer(row, last)) break;
        }
        _b.Forget();
    }

    std::string OverlapOf(const Parsed& p) const { return p.overlap.empty() ? _defaultOverlap : p.overlap; }

    std::optional<OpError> Add(const Parsed& p, nlohmann::json& res) {
        const int s = (int)*p.start;
        const int e = (int)*p.end;
        const Target target{ p.row, p.node };
        const int layersBefore = target.LayerCount();
        Placement pl = Place(target, p.autoLayer, p.layer, s, e, nullptr, OverlapOf(p));
        if (pl.err) {
            DropAddedLayers(target, layersBefore);
            return pl.err;
        }
        if (pl.skipped) {
            DropAddedLayers(target, layersBefore);
            res = { { "op", "add" }, { "skipped", "overlap" } };
            return std::nullopt;
        }
        Effect* eff = _b.exec.AddEffect(pl.layer, p.name, p.settingsNative, p.paletteNative, s, e, 0, false);
        if (eff == nullptr) {
            DropAddedLayers(target, layersBefore);
            return OpError{ 409, "The effect could not be added (overlap, bad times or unknown effect type)." };
        }
        // As in the sequencer, unless the caller said what outline it wants.
        const SettingsMap& given = std::as_const(*eff).GetSettings();
        if (given.FindValue("E_CHECKBOX_Faces_Outline") == nullptr && given.FindValue("E_CHOICE_Faces_UseState") == nullptr) {
            FacesEffect::ApplyStateOutline(_b.exec, eff, _b.host.Show().AllModels[target.row->GetModelName()]);
        }
        _b.cache[eff->GetUid()] = eff;
        if (!p.ref.empty()) _b.refs[p.ref] = eff->GetUid();
        res = ResultFor("add", eff);
        if (!p.ref.empty()) res["ref"] = p.ref;
        return std::nullopt;
    }

    // Applies a time change to an effect that stays where it is.
    std::optional<OpError> Retime(const Parsed& p, Effect* e, int ns, int ne, bool& skipped) {
        skipped = false;
        if (ns == e->GetStartTimeMS() && ne == e->GetEndTimeMS()) return std::nullopt;
        EffectLayer* layer = e->GetParentEffectLayer();
        const std::string overlap = OverlapOf(p);
        if (Overlapping(layer, ns, ne, e) != nullptr) {
            Placement pl = Place(TargetOf(LocOf(e)), false, LocOf(e).layerIndex, ns, ne, e, overlap);
            if (pl.err) return pl.err;
            if (pl.skipped) {
                skipped = true;
                return std::nullopt;
            }
            // a trim can have removed effects, but never e itself
            e = _b.Lookup(e->GetUid());
            if (e == nullptr) return OpError{ 409, "The effect was removed while clearing its new time range." };
        }
        if (!_b.exec.MoveEffect(e, ns, ne)) {
            return OpError{ 409, "The effect could not be moved to that time range." };
        }
        return std::nullopt;
    }

    std::optional<OpError> Update(const Parsed& p, Effect* e, nlohmann::json& res) {
        if (e->IsLocked()) return OpError{ 409, Describe(e) + " is locked." };
        if (p.hasName && IsEffectRow(LocOf(e).row) && !KnownEffectName(_b.host, p.name)) {
            return OpError{ 400, "Unknown effect type '" + p.name + "'." };
        }
        const int ns = p.start ? (int)*p.start : e->GetStartTimeMS();
        const int ne = p.end ? (int)*p.end : e->GetEndTimeMS();
        if (ne <= ns) return OpError{ 400, "'end' must be after 'start'." };
        const SeqObjectId uid = e->GetUid();
        bool skipped = false;
        if (p.start || p.end) {
            if (auto err = Retime(p, e, ns, ne, skipped)) return err;
            if (skipped) {
                res = { { "op", "update" }, { "uid", UidString(uid) }, { "skipped", "overlap" } };
                return std::nullopt;
            }
            e = _b.Lookup(uid);
        }
        const bool modify = p.hasName || p.settingsChange || p.paletteChange;
        if (modify) {
            std::optional<std::string> name;
            if (p.hasName) name = p.name;
            if (!_b.exec.ModifyEffect(e, name, p.settingsChange.value_or(SettingsChange{}), p.paletteChange.value_or(SettingsChange{}))) {
                return OpError{ 409, "The effect could not be modified." };
            }
        }
        res = ResultFor("update", e);
        return std::nullopt;
    }

    std::optional<OpError> Move(const Parsed& p, Effect* e, nlohmann::json& res) {
        if (e->IsLocked()) return OpError{ 409, Describe(e) + " is locked." };
        EffectRef cur = LocOf(e);
        const int duration = e->GetEndTimeMS() - e->GetStartTimeMS();
        const int ns = p.start ? (int)*p.start : e->GetStartTimeMS();
        const long long neL = p.end ? *p.end : (p.start ? (long long)ns + duration : e->GetEndTimeMS());
        if (neL > std::numeric_limits<int>::max()) return OpError{ 400, "The effect would end past the largest time." };
        const int ne = (int)neL;
        if (ne <= ns) return OpError{ 400, "'end' must be after 'start'." };
        Element* row = p.row != nullptr ? p.row : cur.row;
        const Target target = p.row != nullptr ? Target{ p.row, p.node } : TargetOf(cur);
        // Also checked here for a move whose effect came from a ref.
        if ((row->GetType() == ElementType::ELEMENT_TYPE_TIMING) != (cur.row->GetType() == ElementType::ELEMENT_TYPE_TIMING)) {
            return OpError{ 400, "Effects cannot move between timing tracks and model rows." };
        }
        const bool sameRow = row == cur.row && target.node == cur.node;
        const bool sameLayer = sameRow && (!p.hasLayer || (!p.autoLayer && p.layer == cur.layerIndex));
        const SeqObjectId oldUid = e->GetUid();
        if (sameLayer) {
            bool skipped = false;
            if (auto err = Retime(p, e, ns, ne, skipped)) return err;
            if (skipped) {
                res = { { "op", "move" }, { "uid", UidString(oldUid) }, { "skipped", "overlap" } };
                return std::nullopt;
            }
            res = ResultFor("move", _b.Lookup(oldUid));
            return std::nullopt;
        }
        const bool autoLayer = p.hasLayer ? p.autoLayer : false;
        const int layerIdx = p.hasLayer ? p.layer : cur.layerIndex;
        const int layersBefore = target.LayerCount();
        Placement pl = Place(target, autoLayer, layerIdx, ns, ne, nullptr, OverlapOf(p));
        if (pl.err) {
            DropAddedLayers(target, layersBefore);
            return pl.err;
        }
        if (pl.skipped) {
            DropAddedLayers(target, layersBefore);
            res = { { "op", "move" }, { "uid", UidString(oldUid) }, { "skipped", "overlap" } };
            return std::nullopt;
        }
        // Place may have trimmed away the cache; the source effect is on another layer so it is still alive.
        e = _b.Lookup(oldUid);
        if (e == nullptr) return OpError{ 409, "The effect was removed while clearing its new time range." };
        const EffectState st = EffectState::Of(*e);
        Effect* created = _b.exec.AddEffect(pl.layer, st.name, st.settings, st.palette, ns, ne, 0, st.isProtected);
        if (created == nullptr) {
            DropAddedLayers(target, layersBefore);
            return OpError{ 409, "The effect could not be re-created at its new position." };
        }
        if (!_b.exec.DeleteEffect(e)) {
            _b.exec.DeleteEffect(created);
            DropAddedLayers(target, layersBefore);
            return OpError{ 409, "The original effect could not be removed." };
        }
        _b.cache.erase(oldUid);
        _b.cache[created->GetUid()] = created;
        for (auto& r : _b.refs) {
            if (r.second == oldUid) r.second = created->GetUid();
        }
        res = ResultFor("move", created);
        res["oldUid"] = UidString(oldUid);
        return std::nullopt;
    }

    std::optional<OpError> Delete(Effect* e, nlohmann::json& res) {
        if (e->IsLocked()) return OpError{ 409, Describe(e) + " is locked." };
        const SeqObjectId uid = e->GetUid();
        if (!_b.exec.DeleteEffect(e)) {
            return OpError{ 409, "The effect could not be deleted." };
        }
        _b.cache.erase(uid);
        res = { { "op", "delete" }, { "uid", UidString(uid) } };
        return std::nullopt;
    }

    std::optional<OpError> SetFlag(const Parsed& p, Effect* e, nlohmann::json& res) {
        const bool locked = p.type == "setLocked";
        const bool ok = locked ? _b.exec.SetEffectLocked(e, p.value) : _b.exec.SetEffectRenderDisabled(e, p.value);
        if (!ok) {
            return OpError{ 409, std::string("The effect's ") + (locked ? "locked" : "renderDisabled") + " flag could not be changed." };
        }
        res = { { "op", p.type }, { "uid", UidString(e->GetUid()) }, { "value", p.value } };
        return std::nullopt;
    }
};

std::string OpTag(size_t i, const std::string& type) {
    return "ops[" + std::to_string(i) + "]" + (type.empty() ? std::string() : " (" + type + ")") + ": ";
}

SeqAutomationResult FailOp(size_t i, const std::string& type, const OpError& e) {
    SeqAutomationResult r = Error(e.code, OpTag(i, type) + e.msg);
    r.body["failedOp"] = (int)i;
    return r;
}

SeqAutomationResult CmdEditEffects(ISeqAutomationHost& host, const nlohmann::json& args) {
    if (!args.contains("ops") || !args["ops"].is_array() || args["ops"].empty()) {
        return BadArgs("'ops' must be a non-empty array of edit operations.");
    }
    const auto& ops = args["ops"];
    if (ops.size() > kMaxOps) {
        return BadArgs("At most " + std::to_string(kMaxOps) + " ops per call.");
    }
    std::string err;
    const bool atomic = BoolOr(args, "atomic", true, err);
    const bool snapAll = BoolOr(args, "snap", true, err);
    const std::string overlap = StringOr(args, "onOverlap", "error", err);
    if (!err.empty()) return BadArgs(err);
    auto validOverlap = [](const std::string& v) { return v == "error" || v == "skip" || v == "trim"; };
    if (!validOverlap(overlap)) return BadArgs("'onOverlap' must be \"error\", \"skip\" or \"trim\".");

    Batch batch(host);
    const bool collab = host.IsCollabClient();
    std::vector<Parsed> parsed;
    parsed.reserve(ops.size());
    std::set<std::string> defined;

    for (size_t i = 0; i < ops.size(); ++i) {
        const auto& op = ops[i];
        if (!op.is_object()) return FailOp(i, "", { 400, "Each op must be an object." });
        std::string e2;
        Parsed p;
        p.type = StringOr(op, "op", "", e2);
        if (!e2.empty()) return FailOp(i, "", { 400, e2 });
        static const std::set<std::string> kTypes = { "add", "update", "move", "delete", "setRenderDisabled", "setLocked" };
        if (!kTypes.count(p.type)) {
            return FailOp(i, p.type, { 400, "'op' must be one of add, update, move, delete, setRenderDisabled, setLocked." });
        }
        if (collab && (p.type == "add" || p.type == "delete")) {
            return FailOp(i, p.type, { 409, "Adding and deleting effects is not available while joined to a collaboration session; run it on the host." });
        }
        p.ref = StringOr(op, "ref", "", e2);
        p.overlap = StringOr(op, "onOverlap", "", e2);
        if (!e2.empty()) return FailOp(i, p.type, { 400, e2 });
        if (!p.overlap.empty() && !validOverlap(p.overlap)) {
            return FailOp(i, p.type, { 400, "'onOverlap' must be \"error\", \"skip\" or \"trim\"." });
        }
        if (collab && (p.overlap.empty() ? overlap : p.overlap) == "trim") {
            // Trimming splits and deletes the effects in the way.
            return FailOp(i, p.type, { 409, "onOverlap \"trim\" deletes and splits effects, which is not available while joined to a collaboration session; run it on the host." });
        }
        if (auto er = ParseTimes(host, op, snapAll, p)) return FailOp(i, p.type, *er);

        if (p.type == "add") {
            if (!p.ref.empty()) {
                if (!defined.insert(p.ref).second) return FailOp(i, p.type, { 400, "ref '" + p.ref + "' is defined twice." });
            }
            const std::string rowName = StringOr(op, "row", "", e2);
            p.row = FindRow(host, rowName);
            if (rowName.empty()) return FailOp(i, p.type, { 400, "'row' is required." });
            if (p.row == nullptr) {
                if (NodeRow nr = FindNodeRow(host, rowName)) {
                    p.row = nr.strand;
                    p.node = nr.node;
                }
            }
            if (p.row == nullptr) return FailOp(i, p.type, { 404, "No row named '" + rowName + "'." });
            if (IsFixedTimingRow(p.row)) return FailOp(i, p.type, { 409, FixedTimingText(p.row) });
            p.name = StringOr(op, "name", "", e2);
            if (p.name.empty()) return FailOp(i, p.type, { 400, "'name' (the effect type) is required." });
            if (IsEffectRow(p.row) && !KnownEffectName(host, p.name)) {
                return FailOp(i, p.type, { 400, "Unknown effect type '" + p.name + "'." });
            }
            p.hasName = true;
            if (!p.start || !p.end) return FailOp(i, p.type, { 400, "'start' and 'end' are required." });
            if (auto er = ParseLayer(op, p)) return FailOp(i, p.type, *er);
            if (auto er = ParseSettings(op, true, p)) return FailOp(i, p.type, *er);
            if (op.contains("settings") && !CallerMayUseFiles(host)) {
                if (std::string k = FileSettingOutsideShow(host, op["settings"]); !k.empty()) {
                    return FailOp(i, p.type, { 403, "'" + k + "' names a file that isn't in the show or media folders; only programs on this computer may do that." });
                }
            }
        } else {
            const bool hasUid = op.contains("uid") && !op["uid"].is_null();
            if (hasUid) {
                p.uid = ParseUid(op["uid"]);
                if (!p.uid) return FailOp(i, p.type, { 400, "'uid' must be an effect uid (a decimal string)." });
                if (batch.Lookup(*p.uid) == nullptr) {
                    return FailOp(i, p.type, { 404, "No effect with uid " + UidString(*p.uid) + "." });
                }
                if (EffectRef at = LocOf(batch.Lookup(*p.uid)); at.row != nullptr && IsFixedTimingRow(at.row)) {
                    return FailOp(i, p.type, { 409, FixedTimingText(at.row) });
                }
            } else if (!p.ref.empty()) {
                if (!defined.count(p.ref)) return FailOp(i, p.type, { 400, "ref '" + p.ref + "' is not defined by an earlier add." });
            } else {
                return FailOp(i, p.type, { 400, "'uid' (or a 'ref' from an earlier add) is required." });
            }
            if (p.type == "update") {
                if (op.contains("name") && !op["name"].is_null()) {
                    p.name = StringOr(op, "name", "", e2);
                    if (!e2.empty() || p.name.empty()) return FailOp(i, p.type, { 400, "'name' must be a non-empty effect type." });
                    p.hasName = true;
                }
                if (auto er = ParseSettings(op, false, p)) return FailOp(i, p.type, *er);
                if (op.contains("settings") && !CallerMayUseFiles(host)) {
                    if (std::string k = FileSettingOutsideShow(host, op["settings"]); !k.empty()) {
                        return FailOp(i, p.type, { 403, "'" + k + "' names a file that isn't in the show or media folders; only programs on this computer may do that." });
                    }
                }
            } else if (p.type == "move") {
                if (op.contains("row") && !op["row"].is_null()) {
                    const std::string rowName = StringOr(op, "row", "", e2);
                    p.row = FindRow(host, rowName);
                    if (p.row == nullptr) {
                        if (NodeRow nr = FindNodeRow(host, rowName)) {
                            p.row = nr.strand;
                            p.node = nr.node;
                        }
                    }
                    if (p.row == nullptr) return FailOp(i, p.type, { 404, "No row named '" + rowName + "'." });
                    if (IsFixedTimingRow(p.row)) return FailOp(i, p.type, { 409, FixedTimingText(p.row) });
                }
                if (auto er = ParseLayer(op, p)) return FailOp(i, p.type, *er);
                if (p.uid) {
                    Effect* eff = batch.Lookup(*p.uid);
                    EffectRef cur = LocOf(eff);
                    const bool isTiming = cur.row->GetType() == ElementType::ELEMENT_TYPE_TIMING;
                    if (p.row != nullptr && (p.row->GetType() == ElementType::ELEMENT_TYPE_TIMING) != isTiming) {
                        return FailOp(i, p.type, { 400, "Effects cannot move between timing tracks and model rows." });
                    }
                    const bool sameRow = p.row == nullptr || (p.row == cur.row && p.node == cur.node);
                    const bool sameLayer = sameRow && (!p.hasLayer || (!p.autoLayer && p.layer == cur.layerIndex));
                    if (collab && !sameLayer) {
                        return FailOp(i, p.type, { 409, "Moving an effect to another row or layer is not available while joined to a collaboration session; run it on the host." });
                    }
                } else if (collab) {
                    return FailOp(i, p.type, { 409, "Moving an effect to another row or layer is not available while joined to a collaboration session." });
                }
            } else if (p.type == "setRenderDisabled" || p.type == "setLocked") {
                p.value = BoolOr(op, "value", true, e2);
                if (!e2.empty()) return FailOp(i, p.type, { 400, e2 });
            }
        }
        parsed.push_back(std::move(p));
    }

    nlohmann::json results = nlohmann::json::array();
    bool rowsChanged = false;
    for (const auto& p : parsed) {
        if (p.type == "add" || p.type == "move") rowsChanged = true;
    }
    const std::string label = LabelOr(args, "Edit Effects");
    SeqAutomationResult r = RunEdit(host, label, rowsChanged, [&]() -> SeqAutomationResult {
        Applier applier(batch, overlap);
        for (size_t i = 0; i < parsed.size(); ++i) {
            nlohmann::json res = nlohmann::json::object();
            auto er = applier.Apply(parsed[i], res);
            if (er) {
                if (atomic) return FailOp(i, parsed[i].type, *er);
                res = { { "op", parsed[i].type }, { "error", er->msg }, { "res", er->code } };
            }
            results.push_back(std::move(res));
        }
        return Ok();
    });
    if (r.code >= 400) return r;
    r.body["results"] = std::move(results);
    return r;
}

std::string StripPrefix(std::string s, const std::string& prefix) {
    if (s == prefix) return std::string();
    if (s.compare(0, prefix.size() + 2, prefix + ": ") == 0) return s.substr(prefix.size() + 2);
    return s;
}

nlohmann::json UndoState(ISeqAutomationHost& host) {
    UndoManager& um = Seq(host).get_undo_mgr();
    nlohmann::json j = nlohmann::json::object();
    const bool canUndo = um.CanUndo();
    const bool canRedo = um.CanRedo();
    j["canUndo"] = canUndo;
    j["undoLabel"] = canUndo ? StripPrefix(um.GetUndoString(), "Undo") : std::string();
    j["canRedo"] = canRedo;
    j["redoLabel"] = canRedo ? StripPrefix(um.GetRedoString(), "Redo") : std::string();
    return j;
}

SeqAutomationResult RunUndoRedo(ISeqAutomationHost& host, const nlohmann::json& args, bool redo) {
    std::string err;
    const long long steps = IntOr(args, "steps", 1, err);
    if (!err.empty()) return BadArgs(err);
    if (steps < 1 || steps > 1000) return BadArgs("'steps' must be between 1 and 1000.");
    UndoManager& um = Seq(host).get_undo_mgr();
    if (!(redo ? um.CanRedo() : um.CanUndo())) {
        return Refused(redo ? "Nothing to redo." : "Nothing to undo.");
    }
    nlohmann::json done = nlohmann::json::array();
    for (long long i = 0; i < steps; ++i) {
        if (!(redo ? um.CanRedo() : um.CanUndo())) break;
        const std::string label = StripPrefix(redo ? um.GetRedoString() : um.GetUndoString(), redo ? "Redo" : "Undo");
        if (!host.UndoRedo(redo)) break;
        done.push_back(label);
    }
    if (done.empty()) {
        return Refused(redo ? "Nothing was redone: the next step isn't one made through automation." : "Nothing was undone: the latest step isn't one made through automation.");
    }
    nlohmann::json body = UndoState(host);
    body[redo ? "redone" : "undone"] = std::move(done);
    return Ok(body);
}

SeqAutomationResult CmdUndo(ISeqAutomationHost& host, const nlohmann::json& args) {
    return RunUndoRedo(host, args, false);
}

SeqAutomationResult CmdRedo(ISeqAutomationHost& host, const nlohmann::json& args) {
    return RunUndoRedo(host, args, true);
}

SeqAutomationResult CmdGetUndoState(ISeqAutomationHost& host, const nlohmann::json&) {
    return Ok(UndoState(host));
}

const char* kEditEffectsDescription =
    "Apply many effect edits to the open sequence in one call and one undo step. ops run in order; each is one of: "
    "add, update, move, delete, setRenderDisabled, setLocked. Effects are addressed by uid (a decimal string from "
    "getEffect / findEffects / an earlier result) or by a 'ref' name given to an earlier add in the same batch. "
    "Times are milliseconds and snap to the frame grid. With atomic:true (default) any failure changes nothing. "
    "A look several models share goes once on their group's row, not on each model. A setting key the effect doesn't have is stored "
    "without an error and does nothing. Setting keys, ranges and choices: listEffectTypes, then describeEffect {name} for the effect and for the Buffer, Color "
    "(palette keys) and Blending panels. An added Faces effect whose face has a stateOutline (see getFaces) gets "
    "Show outline and Use State as outline filled in, unless the op's settings give E_CHECKBOX_Faces_Outline or "
    "E_CHOICE_Faces_UseState.";

const char* kEditEffectsSchema = R"({
  "type": "object",
  "properties": {
    "label": {"type": "string", "description": "Undo label for the whole batch (default 'Edit Effects')."},
    "atomic": {"type": "boolean", "description": "true (default): validate everything first and apply all or nothing. false: apply what is valid and report a per-op 'error' for the rest (still one undo step)."},
    "onOverlap": {"type": "string", "enum": ["error", "skip", "trim"], "description": "What an add / move / time update does when its time range overlaps another effect on the target layer (effects on one layer can never overlap). error (default): the op fails with 409. skip: leave that op out and report skipped:'overlap'. trim: clear the window on that layer first (effects inside are deleted, straddling effects trimmed, an effect spanning the window is split), then place it; locked effects are not trimmed. Each op may override with its own onOverlap."},
    "snap": {"type": "boolean", "description": "Snap start/end to the frame grid (default true). Each op may override."},
    "ops": {
      "type": "array",
      "description": "At most 20000 ops. Op types and fields: add {row, name (effect type), start, end, layer? (index, 0 = top, layers are created down to it; or 'auto' = topmost layer where it fits, else a new bottom layer; default 0), settings?, palette?, ref? (name later ops can use instead of uid)}. update {uid|ref, name?, start?, end?, settings?, palette?, replace?}: settings and palette MERGE into the existing ones (a key with value null is removed); replace:true makes the given maps the complete new maps. Changing name keeps old settings keys the new type does not use. move {uid|ref, row?, layer? (index or 'auto'), start?, end?}: same row and layer = a time change; another row/layer re-creates the effect there (same type, settings, palette) and returns the new 'uid' plus 'oldUid'. If only start is given the duration is kept. delete {uid|ref}. setRenderDisabled {uid|ref, value?=true}. setLocked {uid|ref, value?=true}. Locked effects refuse update / move / delete (409) unless an earlier op in the batch unlocks them. Settings and palette are an object of key -> value (a null value removes the key) or xLights' native 'k=v,k2=v2' string, e.g. settings {'E_SLIDER_Bars_BarCount':'4'}, palette {'C_BUTTON_Palette1':'#FF0000','C_CHECKBOX_Palette1':'1'}.",
      "items": {
        "type": "object",
        "properties": {
          "op": {"type": "string", "enum": ["add", "update", "move", "delete", "setRenderDisabled", "setLocked"]},
          "uid": {"type": "string", "description": "Effect uid (update, move, delete, setRenderDisabled, setLocked)."},
          "ref": {"type": "string", "description": "add: name for the new effect; other ops: refer to the effect an earlier add named."},
          "row": {"type": "string", "description": "Row full name, e.g. 'Arch 1', 'Arch 1/Left'. add: required; move: destination row (default: unchanged)."},
          "layer": {"description": "Layer index (0 = top) or 'auto'.", "oneOf": [{"type": "integer", "minimum": 0}, {"type": "string", "enum": ["auto"]}]},
          "name": {"type": "string", "description": "Effect type, e.g. 'Bars'."},
          "start": {"type": "integer", "description": "Start time in ms."},
          "end": {"type": "integer", "description": "End time in ms (after start)."},
          "settings": {"description": "Object of settings, or a native 'k=v,k2=v2' string. null values remove keys (update)."},
          "palette": {"description": "Object of palette keys, or a native string."},
          "replace": {"type": "boolean", "description": "update: settings/palette given replace the whole map instead of merging."},
          "value": {"type": "boolean", "description": "setRenderDisabled / setLocked: the new state (default true)."},
          "onOverlap": {"type": "string", "enum": ["error", "skip", "trim"]},
          "snap": {"type": "boolean"}
        },
        "required": ["op"]
      }
    }
  },
  "required": ["ops"]
})";

} // namespace

void RegisterBatchCommands(std::vector<SeqAutomationCommand>& out) {
    out.push_back({ "editEffects", kEditEffectsDescription, nlohmann::json::parse(kEditEffectsSchema), &CmdEditEffects, true, false, true });
    out.push_back({ "undo",
                    "Undo the last edit step(s) of the open sequence, the same as Edit > Undo (the user's own undo stack, so it also undoes the user's edits). Layout changes (models, groups, submodels, controllers...) are not in it: the user takes those back with Undo in the layout editor. Returns the undone labels and the new undo / redo state.",
                    nlohmann::json::parse(R"({"type":"object","properties":{"steps":{"type":"integer","minimum":1,"maximum":1000,"description":"How many steps to undo (default 1)."}}})"),
                    &CmdUndo, true, false, true });
    out.push_back({ "redo",
                    "Redo the last undone edit step(s) of the open sequence, the same as Edit > Redo.",
                    nlohmann::json::parse(R"({"type":"object","properties":{"steps":{"type":"integer","minimum":1,"maximum":1000,"description":"How many steps to redo (default 1)."}}})"),
                    &CmdRedo, true, false, true });
    out.push_back({ "getUndoState",
                    "Report whether undo / redo are available for the open sequence and the label of the step each would apply. Layout changes have their own undo, which only the user has.",
                    nlohmann::json::parse(R"({"type":"object","properties":{}})"),
                    &CmdGetUndoState, false, false, true });
}

} // namespace SeqAuto
