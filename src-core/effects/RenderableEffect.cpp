/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "RenderableEffect.h"

#include <cstdlib>
#include <atomic>
#include <mutex>
#include <unordered_map>
#include <spdlog/fmt/fmt.h>
#include <nlohmann/json.hpp>

#include "../models/Model.h"
#include "../render/CommandExecutor.h"
#include "../render/Effect.h"
#include "../render/RenderBuffer.h"
#include "../render/SequenceElements.h"
#include "../render/ValueCurve.h"
#include "UtilFunctions.h"
#include "EffectManager.h"

#include "../render/ValueCurveConsts.h"
#include "../render/RenderContext.h"
#include "../render/SequenceMedia.h"
#include "../models/SubModel.h"
#include "utils/FileUtils.h"

RenderableEffect::RenderableEffect(int i, std::string n,
                                   const char **data16,
                                   const char **data24,
                                   const char **data32,
                                   const char **data48,
                                   const char **data64)
    : name(n), tooltip(n), id(i), mSequenceElements(nullptr),
      iconData{data16, data24, data32, data48, data64}
{
}

RenderableEffect::~RenderableEffect()
{
    //dtor
}

void RenderableEffect::SetMetadata(nlohmann::json md)
{
    mMetadata = std::move(md);
    // Give subclasses a chance to cache defaults/min/max into plain member
    // variables so Render() never has to touch the JSON.
    OnMetadataLoaded();
}

const nlohmann::json& RenderableEffect::GetMetadata() const
{
    return mMetadata;
}

bool RenderableEffect::HasMetadata() const
{
    return !mMetadata.is_null() && !mMetadata.empty();
}

const nlohmann::json* RenderableEffect::GetPropertyMetadata(const std::string& propId) const
{
    if (!HasMetadata()) {
        return nullptr;
    }
    auto propsIt = mMetadata.find("properties");
    if (propsIt == mMetadata.end() || !propsIt->is_array()) {
        return nullptr;
    }
    for (const auto& prop : *propsIt) {
        auto idIt = prop.find("id");
        if (idIt != prop.end() && idIt->is_string() && idIt->get<std::string>() == propId) {
            return &prop;
        }
    }
    return nullptr;
}

int RenderableEffect::GetIntDefault(const std::string& propId, int fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("default");
    if (it == prop->end() || !it->is_number()) {
        return fallback;
    }
    return it->get<int>();
}

double RenderableEffect::GetDoubleDefault(const std::string& propId, double fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("default");
    if (it == prop->end() || !it->is_number()) {
        return fallback;
    }
    return it->get<double>();
}
float RenderableEffect::GetFloatDefault(const std::string& propId, float fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("default");
    if (it == prop->end() || !it->is_number()) {
        return fallback;
    }
    return it->get<float>();
}
bool RenderableEffect::GetBoolDefault(const std::string& propId, bool fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("default");
    if (it == prop->end() || !it->is_boolean()) {
        return fallback;
    }
    return it->get<bool>();
}

std::string RenderableEffect::GetStringDefault(const std::string& propId, const std::string& fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("default");
    if (it == prop->end() || !it->is_string()) {
        return fallback;
    }
    return it->get<std::string>();
}

double RenderableEffect::GetMinFromMetadata(const std::string& propId, double fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("min");
    if (it == prop->end() || !it->is_number()) {
        return fallback;
    }
    return it->get<double>();
}

double RenderableEffect::GetMaxFromMetadata(const std::string& propId, double fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("max");
    if (it == prop->end() || !it->is_number()) {
        return fallback;
    }
    return it->get<double>();
}

int RenderableEffect::GetDivisorFromMetadata(const std::string& propId, int fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("divisor");
    if (it == prop->end() || !it->is_number()) {
        return fallback;
    }
    return it->get<int>();
}

double RenderableEffect::GetVCMinFromMetadata(const std::string& propId, double fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("vcMin");
    if (it != prop->end() && it->is_number()) {
        return it->get<double>();
    }
    it = prop->find("min");
    if (it != prop->end() && it->is_number()) {
        return it->get<double>();
    }
    return fallback;
}

double RenderableEffect::GetVCMaxFromMetadata(const std::string& propId, double fallback) const
{
    const nlohmann::json* prop = GetPropertyMetadata(propId);
    if (prop == nullptr) {
        return fallback;
    }
    auto it = prop->find("vcMax");
    if (it != prop->end() && it->is_number()) {
        return it->get<double>();
    }
    it = prop->find("max");
    if (it != prop->end() && it->is_number()) {
        return it->get<double>();
    }
    return fallback;
}

// Strips the "E_VALUECURVE_" prefix (used by UpgradeValueCurve to identify the
// value-curve setting key) and looks up the matching property in metadata.
// Returns nullptr if the prefix is absent or the property is not described.
static const nlohmann::json* LookupVCProperty(const RenderableEffect* eff, const std::string& name)
{
    constexpr std::string_view kPrefix = "E_VALUECURVE_";
    if (name.size() <= kPrefix.size() || name.compare(0, kPrefix.size(), kPrefix) != 0) {
        return nullptr;
    }
    return eff->GetPropertyMetadata(name.substr(kPrefix.size()));
}

double RenderableEffect::GetSettingVCMin(const std::string& name) const
{
    const nlohmann::json* prop = LookupVCProperty(this, name);
    if (prop != nullptr) {
        // Prefer vcMin — a property can expose a narrower VC range than its
        // slider range (see Twinkle_Steps: slider 2..400, VC 2..100).
        auto it = prop->find("vcMin");
        if (it != prop->end() && it->is_number()) {
            return it->get<double>();
        }
        it = prop->find("min");
        if (it != prop->end() && it->is_number()) {
            return it->get<double>();
        }
    }
    assert(false);
    return 0.0;
}

double RenderableEffect::GetSettingVCMax(const std::string& name) const
{
    const nlohmann::json* prop = LookupVCProperty(this, name);
    if (prop != nullptr) {
        auto it = prop->find("vcMax");
        if (it != prop->end() && it->is_number()) {
            return it->get<double>();
        }
        it = prop->find("max");
        if (it != prop->end() && it->is_number()) {
            return it->get<double>();
        }
    }
    assert(false);
    return 100.0;
}

int RenderableEffect::GetSettingVCDivisor(const std::string& name) const
{
    const nlohmann::json* prop = LookupVCProperty(this, name);
    if (prop != nullptr) {
        auto it = prop->find("divisor");
        if (it != prop->end() && it->is_number()) {
            return it->get<int>();
        }
    }
    return 1;
}

int RenderableEffect::DrawEffectBackground(const Effect *e, int x1, int y1, int x2, int y2,
                                           xlVertexColorAccumulator &background, xlColor* colorMask, bool ramps) {
    if (e->HasBackgroundDisplayList()) {
        e->GetBackgroundDisplayList().addToAccumulator(x1, y1, x2-x1, y2-y1, background);
        return e->GetBackgroundDisplayList().iconSize;
    }
    return 1;
}


// return true if version string is older than compare string
bool RenderableEffect::IsVersionOlder(const std::string& compare, const std::string& version)
{
    return ::IsVersionOlder(compare, version);
}

bool RenderableEffect::SupportsRenderCache(const SettingsMap& settings) const
{
    for (const auto& it : settings.keys()) {
        // we want to cache blur because of compute cost
        if (Contains(it, "SLIDER_Blur") ||
            Contains(it, "VALUECURVE_Blur")) {
            return true;
        }
        
        // we want to cache rotations because of compute cost
        if (Contains(it, "VALUECURVE_Rotations")) {
            return true;
        }
    }
    return false;
}

RenderableEffect::FrameParallelism RenderableEffect::GetEffectiveFrameParallelism(const SettingsMap& settings) const
{
    FrameParallelism fp = GetFrameParallelism(settings);
    if (fp == FrameParallelism::Stateful) {
        return fp;
    }
    // Buffer-level features that make any effect's frame depend on another frame,
    // whatever the effect's own algorithm reports (keys are prefix-stripped in
    // the render SettingsMap - B_CHECKBOX_OverlayBkg -> CHECKBOX_OverlayBkg):
    //  - Persistent (OverlayBkg): the buffer is not cleared between frames.
    //  - Canvas: the effect reads lower layers' blended output.
    //  - Freeze / Suppress: specific frames reuse an earlier frame's output.
    if (settings.GetBool("CHECKBOX_OverlayBkg", false) ||
        settings.GetBool("CHECKBOX_Canvas", false) ||
        settings.GetInt("SPINCTRL_FreezeEffectAtFrame", 999999) < 999999 ||
        settings.GetInt("SPINCTRL_SuppressEffectUntil", 0) > 0) {
        return FrameParallelism::Stateful;
    }
    return fp;
}

bool RenderableEffect::needToAdjustSettings(const std::string &version) {
    return IsVersionOlder("2024.05", version);
}

void RenderableEffect::adjustSettings(const std::string &version, Effect *effect, bool removeDefaults) {
    if (IsVersionOlder("2024.05", version)) {
        std::string mn = effect->GetParentEffectLayer()->GetParentElement()->GetFullName();
        auto* ctx = effect->GetParentEffectLayer()->GetParentElement()->GetSequenceElements()->GetRenderContext();
        SubModel * m = dynamic_cast<SubModel*>(ctx->GetModel(mn));
        if (m != nullptr) {
            uint32_t mx = 0;
            for (size_t x = 0; x < m->GetNodeCount(); ++x) {
                mx = std::max(m->GetNode(x)->Coords.size(), mx);
            }
            if (mx > 1) {
                // SubModels with duplicate nodes using "Single Line" on old effects
                // need to use a legacy Single Line style
                std::string bs = effect->GetSettings().Get("B_CHOICE_BufferStyle", "Default");
                if (bs == "Single Line") {
                    effect->GetSettings()["B_CHOICE_BufferStyle"] = "** Single Line Legacy";
                }
            }
        }
    }
}
std::list<std::string> RenderableEffect::CheckEffectSettings(const SettingsMap& settings, AudioManager* media, Model* model, Effect* eff, bool renderCache)
{
    std::list<std::string> res;
    if (settings.Get("B_CHOICE_BufferStyle", "").starts_with("** ")) {
        res.push_back(fmt::format("    WARN: Effect using legacy buffer format '{}' which will be removed in the future. Model '{}', Start {}",
                                  settings.Get("B_CHOICE_BufferStyle", ""), model->GetFullName(),
                                  FORMATTIME(eff->GetStartTimeMS())));
    }
    return res;
};


// Memoization for the GetValueCurve* family.  Every call used to build 2-3
// key strings, probe the settings map up to 4 times and - when a curve is
// present - re-Deserialise it, per setting per FRAME; on small buffers that
// setup dwarfed the actual effect math.  The parse result depends only on the
// map contents, so it is cached on the SettingsMap itself (see
// SettingsMapRenderCache: any mutation of the map destroys the cache, and the
// engine rebuilds the map exactly when the covering effect changes).  Each
// entry replicates its variant's exact construction sequence - Int:
// SetDivisor/SetLimits BEFORE Deserialise (limits participate in the 0-100
// rescale); Double: ctor-Deserialise with default limits THEN SetLimits (the
// pre-existing asymmetry, preserved); IntMax: constant result resolved once -
// so evaluation state is bit-identical to the uncached path.  `fallback`
// points at the map's own node (stable until mutation, which also kills the
// cache) and the caller's `def` is applied per call, so entries are
// def-independent.  A SettingsMap instance is only ever used by one render
// thread at a time, which makes the lazy attach safe.
namespace {
constexpr char kVCMemoKind = 0;

struct VCMemo : public SettingsMapRenderCache {
    const void* CacheKind() const override { return &kVCMemoKind; }

    struct Entry {
        uint8_t variant = 0; // 1 = Int, 2 = Double, 3 = IntMax
        bool resolved = false;
        double lo = 0, hi = 0;
        int divisor = 1;
        std::unique_ptr<ValueCurve> curve;      // active curve, fully constructed
        const SettingValue* fallback = nullptr; // SLIDER_/TEXTCTRL_ node when no active curve
        int maxValue = 0;                       // IntMax: resolved constant
        bool maxFromCurve = false;
    };
    // Guards entries AND every use of a cached ValueCurve: the per-model
    // fan-out in RenderEffectFromMap renders one effect across a group's
    // model buffers concurrently with a SHARED SettingsMap, and ValueCurve
    // evaluation itself memoizes internally (cached offsets), so lookup,
    // resolve and eval all serialize here.
    std::mutex mtx;
    std::unordered_map<std::string, Entry> entries;

    // Lock-free fast path.  An entry that resolved WITHOUT an active
    // ValueCurve - ~98% of settings in practice - is immutable and stateless
    // afterwards: the answer is a read of a settings node (or, for IntMax, a
    // constant).  Those get published here, and every later call for the same
    // setting skips `mtx` entirely.  This is what the fan-out costs without
    // it: one lock/unlock per setting per model per frame on the same mutex,
    // which on macOS drops into __psynch_mutexwait and dwarfs a cheap effect's
    // actual render.  Entries backed by a real ValueCurve deliberately stay on
    // the locked path - ValueCurve caches state inside its evaluation, so
    // concurrent eval of one curve is not safe.
    struct Fast {
        std::string name;
        const SettingValue* fallback = nullptr;
        double lo = 0, hi = 0;
        int divisor = 1;
        int maxValue = 0;
        uint8_t variant = 0;
        bool useMax = false;
    };
    static constexpr int MAX_FAST = 16;
    Fast fast[MAX_FAST];
    std::atomic<int> fastCount{ 0 };
};

VCMemo* AsVCMemo(SettingsMapRenderCache* c) {
    return (c != nullptr && c->CacheKind() == &kVCMemoKind) ? static_cast<VCMemo*>(c) : nullptr;
}

VCMemo* VCMemoFor(const SettingsMap& settings) {
    VCMemo* memo = AsVCMemo(settings.GetRenderCache());
    if (memo == nullptr) {
        memo = AsVCMemo(settings.AttachRenderCache(std::make_unique<VCMemo>()));
    }
    return memo;
}

// Both of these key on the full (name, variant, limits, divisor) tuple, the
// same thing VCMemoEntryLocked resets an entry on, so a caller that changes
// limits mid-run can never read another caller's answer.
const VCMemo::Fast* VCFastFind(const VCMemo* memo, const std::string& name, uint8_t variant, double lo, double hi, int divisor) {
    const int n = memo->fastCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; i++) {
        const VCMemo::Fast& f = memo->fast[i];
        if (f.variant == variant && f.divisor == divisor && f.lo == lo && f.hi == hi && f.name == name) {
            return &f;
        }
    }
    return nullptr;
}

// Call with memo->mtx held, right after an entry resolved with no active curve.
void VCFastPublish(VCMemo* memo, const std::string& name, uint8_t variant, double lo, double hi, int divisor, const VCMemo::Entry& e) {
    const int n = memo->fastCount.load(std::memory_order_relaxed);
    if (n >= VCMemo::MAX_FAST) {
        return;
    }
    VCMemo::Fast& f = memo->fast[n];
    f.name = name;
    f.fallback = e.fallback;
    f.lo = lo;
    f.hi = hi;
    f.divisor = divisor;
    f.maxValue = e.maxValue;
    f.variant = variant;
    f.useMax = e.maxFromCurve;
    memo->fastCount.store(n + 1, std::memory_order_release);
}

VCMemo::Entry& VCMemoEntryLocked(VCMemo* memo, const std::string& name, uint8_t variant, double lo, double hi, int divisor) {
    VCMemo::Entry& e = memo->entries[name];
    if (e.variant != variant || e.lo != lo || e.hi != hi || e.divisor != divisor) {
        e = VCMemo::Entry();
        e.variant = variant;
        e.lo = lo;
        e.hi = hi;
        e.divisor = divisor;
    }
    return e;
}

// Replicates SettingsMap::GetInt's empty-value fallback semantics on a
// cached value node.
int SettingValueInt(const SettingValue* v, int def) {
    if (v == nullptr || v->length() == 0) {
        return def;
    }
    return v->getInt(def);
}
double SettingValueDouble(const SettingValue* v, double def) {
    if (v == nullptr || v->length() == 0) {
        return def;
    }
    return v->getDouble(def);
}
} // namespace

double RenderableEffect::GetValueCurveDouble(const std::string &name, double def, const SettingsMap &SettingsMap, float offset, double min, double max, long startMS, long endMS, int divisor)
{
    VCMemo* memo = VCMemoFor(SettingsMap);
    if (memo != nullptr) {
        const VCMemo::Fast* f = VCFastFind(memo, name, 2, min, max, divisor);
        if (f != nullptr) {
            return SettingValueDouble(f->fallback, def);
        }
    }
    VCMemo::Entry local;
    std::unique_lock<std::mutex> lk;
    if (memo != nullptr) {
        lk = std::unique_lock<std::mutex>(memo->mtx);
    }
    VCMemo::Entry& e = memo != nullptr ? VCMemoEntryLocked(memo, name, 2, min, max, divisor) : local;
    if (!e.resolved) {
        e.resolved = true;
        const std::string vn = "VALUECURVE_" + name;
        const std::string& vc = SettingsMap.Get(vn, xlEMPTY_STRING);
        if (vc != xlEMPTY_STRING) {
            auto valc = std::make_unique<ValueCurve>(vc);
            if (valc->IsActive()) {
                valc->SetLimits(min, max);
                valc->SetDivisor(divisor);
                e.curve = std::move(valc);
            }
        }
        if (e.curve == nullptr) {
            const std::string sn = "SLIDER_" + name;
            const std::string tn = "TEXTCTRL_" + name;
            e.fallback = SettingsMap.FindValue(sn);
            if (e.fallback == nullptr) {
                e.fallback = SettingsMap.FindValue(tn);
            }
            if (memo != nullptr) {
                VCFastPublish(memo, name, 2, min, max, divisor, e);
            }
        }
    }
    if (e.curve != nullptr) {
        return e.curve->GetOutputValueAtDivided(offset, startMS, endMS);
    }
    return SettingValueDouble(e.fallback, def);
}

int RenderableEffect::GetValueCurveIntMax(const std::string& name, int def, const SettingsMap& SettingsMap, int min, int max, int divisor)
{
    VCMemo* memo = VCMemoFor(SettingsMap);
    if (memo != nullptr) {
        const VCMemo::Fast* f = VCFastFind(memo, name, 3, min, max, divisor);
        if (f != nullptr) {
            return f->useMax ? f->maxValue : SettingValueInt(f->fallback, def);
        }
    }
    VCMemo::Entry local;
    std::unique_lock<std::mutex> lk;
    if (memo != nullptr) {
        lk = std::unique_lock<std::mutex>(memo->mtx);
    }
    VCMemo::Entry& e = memo != nullptr ? VCMemoEntryLocked(memo, name, 3, min, max, divisor) : local;
    if (!e.resolved) {
        e.resolved = true;
        const std::string vn = "E_VALUECURVE_" + name;
        if (SettingsMap.Contains(vn)) {
            const std::string& vc = SettingsMap.Get(vn, xlEMPTY_STRING);
            ValueCurve valc;
            valc.SetDivisor(divisor);
            valc.SetLimits(min, max);
            valc.Deserialise(vc);
            if (valc.IsActive()) {
                e.maxValue = valc.GetMaxValueDivided();
                e.maxFromCurve = true;
            }
        }
        if (!e.maxFromCurve) {
            const std::string sn = "E_SLIDER_" + name;
            const std::string tn = "E_TEXTCTRL_" + name;
            e.fallback = SettingsMap.FindValue(sn);
            if (e.fallback == nullptr) {
                e.fallback = SettingsMap.FindValue(tn);
            }
        }
        // IntMax never evaluates a curve per call - both outcomes are constants.
        if (memo != nullptr) {
            VCFastPublish(memo, name, 3, min, max, divisor, e);
        }
    }
    if (e.maxFromCurve) {
        return e.maxValue;
    }
    return SettingValueInt(e.fallback, def);
}

int RenderableEffect::GetValueCurveInt(const std::string &name, int def, const SettingsMap &SettingsMap, float offset, int min, int max, long startMS, long endMS, int divisor)
{
    VCMemo* memo = VCMemoFor(SettingsMap);
    if (memo != nullptr) {
        const VCMemo::Fast* f = VCFastFind(memo, name, 1, min, max, divisor);
        if (f != nullptr) {
            return SettingValueInt(f->fallback, def);
        }
    }
    VCMemo::Entry local;
    std::unique_lock<std::mutex> lk;
    if (memo != nullptr) {
        lk = std::unique_lock<std::mutex>(memo->mtx);
    }
    VCMemo::Entry& e = memo != nullptr ? VCMemoEntryLocked(memo, name, 1, min, max, divisor) : local;
    if (!e.resolved) {
        e.resolved = true;
        const std::string vn = "VALUECURVE_" + name;
        if (SettingsMap.Contains(vn)) {
            const std::string& vc = SettingsMap.Get(vn, xlEMPTY_STRING);
            auto valc = std::make_unique<ValueCurve>();
            valc->SetDivisor(divisor);
            valc->SetLimits(min, max);
            valc->Deserialise(vc);
            if (valc->IsActive()) {
                e.curve = std::move(valc);
            }
        }
        if (e.curve == nullptr) {
            const std::string sn = "SLIDER_" + name;
            const std::string tn = "TEXTCTRL_" + name;
            e.fallback = SettingsMap.FindValue(sn);
            if (e.fallback == nullptr) {
                e.fallback = SettingsMap.FindValue(tn);
            }
            if (memo != nullptr) {
                VCFastPublish(memo, name, 1, min, max, divisor, e);
            }
        }
    }
    if (e.curve != nullptr) {
        return e.curve->GetOutputValueAt(offset, startMS, endMS);
    }
    return SettingValueInt(e.fallback, def);
}

std::string RenderableEffect::ResolveFileReference(RenderContext* ctx, const std::string& file)
{
    if (file.empty()) return file;
    if (ctx != nullptr && ctx->GetSequenceElements().GetSequenceMedia().GetMediaEmbedState(file).first) {
        return file;
    }
    return FileUtils::FixFile("", file);
}

EffectLayer* RenderableEffect::GetTiming(const std::string& timingtrack, SequenceElements* seqEl) const
{
    if (timingtrack == "" || seqEl == nullptr) return nullptr;

    for (int i = 0; i < (int)seqEl->GetElementCount(); i++) {
        Element* e = seqEl->GetElement(i);
        if (e->GetType() == ElementType::ELEMENT_TYPE_TIMING && e->GetName() == timingtrack) {
            return e->GetEffectLayer(0);
        }
    }
    return nullptr;
}

SequenceElements* RenderableEffect::GetSequenceElements(RenderBuffer& buffer) const {
    if (buffer.renderContext) {
        return &buffer.renderContext->GetSequenceElements();
    }
    return mSequenceElements;
}

std::string RenderableEffect::GetTimingTracks(const int max, const int equals) const
{
    std::string timingtracks = "";
    auto* seqEl = GetSequenceElements();
    if (!seqEl) return timingtracks;
    for (size_t i = 0; i < seqEl->GetElementCount(); i++)
    {
        Element* e = seqEl->GetElement(i);
        if (e->GetType() == ElementType::ELEMENT_TYPE_TIMING && (max < 1 || (int)e->GetEffectLayerCount() <= max) && (equals == 0 || (int)e->GetEffectLayerCount() == equals))
        {
            if (timingtracks != "")
            {
                timingtracks += "|";
            }
            timingtracks += e->GetName();
        }
    }
    return timingtracks;
}

Effect* RenderableEffect::GetCurrentTiming(const RenderBuffer& buffer, const std::string& timingtrack) const
{
    SequenceElements* seqEl = buffer.renderContext ? &buffer.renderContext->GetSequenceElements() : nullptr;
    EffectLayer* el = GetTiming(timingtrack, seqEl);

    if (el == nullptr) return nullptr;

    int currentMS = buffer.curPeriod * buffer.frameTimeInMs;
    for (int j = 0; j < el->GetEffectCount(); j++)
    {
        if (el->GetEffect(j)->GetStartTimeMS() <= currentMS &&
            el->GetEffect(j)->GetEndTimeMS() > currentMS)
        {
            return el->GetEffect(j);
        }
    }

    return nullptr;
}

// Upgrades any value curve where not stored as real values or the min/max/divisor has changed since the file was saved
std::string RenderableEffect::UpgradeValueCurve(EffectManager* effectManager, const std::string& name, const std::string& value, const std::string& effectName)
{
    // value curve has to be active
    if (value.find("Active=TRUE") != std::string::npos) {
        RenderableEffect* effect = effectManager->GetEffect(effectName);

        if (effect != nullptr) {
            double min = 0;
            double max = 100;
            int div = 1;
            bool doit = false;
            if (StartsWith(name, "E_VALUECURVE")) {
                // if divisor is 0xFFFF then the curve does not allow upgrading as the min/max/divisor dont come from xLights - mostly used in shaders
                if (effect->GetSettingVCDivisor(name) != 0xFFFF) {
                    min = effect->GetSettingVCMin(name);
                    max = effect->GetSettingVCMax(name);
                    div = effect->GetSettingVCDivisor(name);
                    doit = true;
                }
            } else if (StartsWith(name, "C_VALUECURVE")) {
                if (ValueCurveConsts::GetColorSettingVCDivisor(name) != 0xFFFF) {
                    min = ValueCurveConsts::GetColorSettingVCMin(name);
                    max = ValueCurveConsts::GetColorSettingVCMax(name);
                    div = ValueCurveConsts::GetColorSettingVCDivisor(name);
                    doit = true;
                }
            } else if (StartsWith(name, "T_VALUECURVE")) {
                if (ValueCurveConsts::GetTimingSettingVCDivisor(name) != 0xFFFF) {
                    min = ValueCurveConsts::GetTimingSettingVCMin(name);
                    max = ValueCurveConsts::GetTimingSettingVCMax(name);
                    div = ValueCurveConsts::GetTimingSettingVCDivisor(name);
                    doit = true;
                }
            } else if (StartsWith(name, "B_VALUECURVE")) {
                if (ValueCurveConsts::GetBufferSettingVCDivisor(name) != 0xFFFF) {
                    min = ValueCurveConsts::GetBufferSettingVCMin(name);
                    max = ValueCurveConsts::GetBufferSettingVCMax(name);
                    div = ValueCurveConsts::GetBufferSettingVCDivisor(name);
                    doit = true;
                }
            }
            if (doit) {
                ValueCurve valc;
                valc.SetLimits(min, max); // now set the limits
                valc.SetDivisor(div);
                valc.Deserialise(value, false);
                return valc.Serialise();
            }
        }
    }

    return value;
}

void RenderableEffect::ApplyGroupBufferStyle(CommandExecutor& exec, Effect* effect, const Model* model) {
    if (effect == nullptr || model == nullptr || model->GetDisplayAs() != DisplayAsType::ModelGroup) return;
    if (effect->GetEffectName() != "Faces" && effect->GetEffectName() != "State") return;
    const std::string style = std::as_const(*effect).GetSettings().Get("B_CHOICE_BufferStyle", "");
    if (!style.empty() && style != "Default") return;
    exec.SetEffectSetting(effect, "B_CHOICE_BufferStyle", std::string("Per Model Default"), false);
}
