/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "CandleEffect.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <spdlog/fmt/fmt.h>
#include <map>
#include <vector>

#include "ispc/CandleFunctions.ispc.h"

#include "../render/Effect.h"
#include "../render/RenderBuffer.h"
#include "UtilClasses.h"
#include "../models/Model.h"
#include "UtilFunctions.h"
#include "Parallel.h"
#include "../utils/xlSize.h"

#include "../../include/candle-16.xpm"
#include "../../include/candle-24.xpm"
#include "../../include/candle-32.xpm"
#include "../../include/candle-48.xpm"
#include "../../include/candle-64.xpm"

int CandleEffect::sFlameAgilityDefault = 2;
int CandleEffect::sFlameAgilityMin = 1;
int CandleEffect::sFlameAgilityMax = 10;
int CandleEffect::sWindBaselineDefault = 30;
int CandleEffect::sWindBaselineMin = 0;
int CandleEffect::sWindBaselineMax = 255;
int CandleEffect::sWindVariabilityDefault = 5;
int CandleEffect::sWindVariabilityMin = 0;
int CandleEffect::sWindVariabilityMax = 10;
int CandleEffect::sWindCalmnessDefault = 2;
int CandleEffect::sWindCalmnessMin = 0;
int CandleEffect::sWindCalmnessMax = 10;
bool CandleEffect::sPerNodeDefault = false;
bool CandleEffect::sUsePaletteDefault = false;

CandleEffect::CandleEffect(int id) : RenderableEffect(id, "Candle", candle_16, candle_24, candle_32, candle_48, candle_64)
{
    //ctor
}

CandleEffect::~CandleEffect()
{
    //dtor
}

void CandleEffect::OnMetadataLoaded()
{
    sFlameAgilityDefault = GetIntDefault("Candle_FlameAgility", sFlameAgilityDefault);
    sFlameAgilityMin = (int)GetMinFromMetadata("Candle_FlameAgility", sFlameAgilityMin);
    sFlameAgilityMax = (int)GetMaxFromMetadata("Candle_FlameAgility", sFlameAgilityMax);
    sWindBaselineDefault = GetIntDefault("Candle_WindBaseline", sWindBaselineDefault);
    sWindBaselineMin = (int)GetMinFromMetadata("Candle_WindBaseline", sWindBaselineMin);
    sWindBaselineMax = (int)GetMaxFromMetadata("Candle_WindBaseline", sWindBaselineMax);
    sWindVariabilityDefault = GetIntDefault("Candle_WindVariability", sWindVariabilityDefault);
    sWindVariabilityMin = (int)GetMinFromMetadata("Candle_WindVariability", sWindVariabilityMin);
    sWindVariabilityMax = (int)GetMaxFromMetadata("Candle_WindVariability", sWindVariabilityMax);
    sWindCalmnessDefault = GetIntDefault("Candle_WindCalmness", sWindCalmnessDefault);
    sWindCalmnessMin = (int)GetMinFromMetadata("Candle_WindCalmness", sWindCalmnessMin);
    sWindCalmnessMax = (int)GetMaxFromMetadata("Candle_WindCalmness", sWindCalmnessMax);
    sPerNodeDefault = GetBoolDefault("PerNode", sPerNodeDefault);
    sUsePaletteDefault = GetBoolDefault("UsePalette", sUsePaletteDefault);
}

std::list<std::string> CandleEffect::CheckEffectSettings(const SettingsMap& settings, AudioManager* media, Model* model, Effect* eff, bool renderCache)
{
    std::list<std::string> res = RenderableEffect::CheckEffectSettings(settings, media, model, eff, renderCache);

    if (media == nullptr && settings.GetBool("E_CHECKBOX_Candle_GrowWithMusic", false)) {
        res.push_back(fmt::format("    WARN: Candle effect cant grow to music if there is no music. Model '{}', Start {}", model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
    }

    return res;
}

// the ISPC kernel indexes the state array as raw bytes with a stride of 5
static_assert(sizeof(CandleState) == 5, "CandleState must stay 5 packed bytes");

void CandleState::init(RenderBuffer& buffer) {
    flamer = buffer.rand01() * 255;
    flameprimer = buffer.rand01() * 255;
    flameg = buffer.rand01() * flamer;
    flameprimeg = buffer.rand01() * flameprimer;
    wind = buffer.rand01() * 255;
}

class CandleRenderCache : public EffectRenderCache
{
public:
    std::vector<CandleState> _states;
    int maxWid = 0;

    CandleRenderCache(){};
    virtual ~CandleRenderCache() {
        _states.clear();
    };
};

static CandleRenderCache* GetCache(RenderBuffer& buffer, int id)
{
    CandleRenderCache* cache = (CandleRenderCache*)buffer.infoCache[id];
    if (cache == nullptr) {
        cache = new CandleRenderCache();
        buffer.infoCache[id] = cache;
    }
    return cache;
}


void CandleEffect::Update(RenderBuffer& buffer, uint32_t seed, uint8_t& flameprime, uint8_t& flame, uint8_t& wind, size_t windVariability, size_t flameAgility, size_t windCalmness, size_t windBaseline)
{
    // Uses the stateless hash RNG keyed on distinct seeds rather than the serial
    // per-buffer stream so the result is reproducible regardless of call order.
    // We simulate a gust of wind by setting the wind var to a random value
    if (uint8_t(buffer.hashRand01(seed) * 255.0) < windVariability) {
        wind = uint8_t(buffer.hashRand01(seed + 1u) * 255.0);
    }

    // The wind constantly settles towards its baseline value
    if (wind > windBaseline) {
        wind--;
    }

    // The flame constantly gets brighter till the wind knocks it down
    if (flame < 255) {
        flame++;
    }

    // Depending on the wind strength and the calmness modifier we calculate the odds
    // of the wind knocking down the flame by setting it to random values
    if (uint8_t(buffer.hashRand01(seed + 2u) * 255) < (wind >> windCalmness)) {
        flame = uint8_t(buffer.hashRand01(seed + 3u) * 255);
    }

    // Real flames ook like they have inertia so we use this constant-aproach-rate filter
    // To lowpass the flame height
    if (flame > flameprime) {
        if (flameprime < (255 - flameAgility)) {
            flameprime += flameAgility;
        }
    } else {
        if (flameprime > flameAgility) {
            flameprime -= flameAgility;
        }
    }

    // How do we prevent jittering when the two are equal?
    // We don't. It adds to the realism.
}

std::vector<CandleState>* CandleEffect::getPerNodeStates(RenderBuffer& buffer, const SettingsMap& SettingsMap, int& maxWid)
{
    CandleRenderCache* cache = GetCache(buffer, id);
    std::vector<CandleState>& states = cache->_states;

    if (buffer.needToInit) {
        buffer.needToInit = false;

        xlSize maxBuffer = buffer.GetMaxBuffer(SettingsMap);
        int maxMWi = maxBuffer.width == -1 ? buffer.BufferWi : maxBuffer.width;
        int maxMHt = maxBuffer.height == -1 ? buffer.BufferHt : maxBuffer.height;
        cache->maxWid = maxMWi;
        int numStates = maxMWi * maxMHt;
        if (numStates > (int)states.size()) {
            states.resize(numStates);
        }
        for (int x = 0; x < numStates; x++) {
            states[x].init(buffer);
        }
    }
    maxWid = cache->maxWid;
    return &states;
}

// What one frame is drawn from: this frame's finished pixels when every node has
// its own flame, or the one flame after it advanced. The flames themselves stay
// in CandleRenderCache.
struct CandleFrameState : public EffectFrameState {
    bool perNode = false;
    // Per node. A row longer than its flames leaves the rest of `pixels`
    // unwritten, see WrittenInRow.
    std::unique_ptr<ispc::uint8_t4[]> pixels;
    int npix = 0;
    int width = 0;
    int maxWid = 0;
    int numStates = 0;
    // One flame
    uint8_t flameprimer = 0;
    uint8_t flameprimeg = 0;

    int WrittenInRow(int y) const {
        int64_t left = (int64_t)numStates - (int64_t)y * maxWid;
        return (int)std::clamp<int64_t>(left, 0, width);
    }
};

RenderableEffect::FrameParallelism CandleEffect::GetFrameParallelism(const SettingsMap& settings) const {
    // All cross-frame state is CandleRenderCache (per-node 5-byte flame/wind
    // random-walk states), which only AdvanceState touches. Render needs just
    // the CandleFrameState it returned.
    return FrameParallelism::Snapshottable;
}

static void GetPaletteColors(Effect* effect, xlColor& c1, xlColor& c2)
{
    const auto& pal = effect->GetPalette();
    if (pal.empty()) {
        // No colors selected. Default to white. Set black as second color.
        c1 = xlWHITE;
        c2 = xlBLACK;
    } else {
        // One color selected, set black as second color.
        c1 = pal[0];
        c2 = (pal.size() > 1 ? pal[1] : xlBLACK);
    }
}

// Advances the live flames by this frame, once, and returns what the draw needs.
// The engine calls this once serially per frame and then draws via
// Render(pendingSnapshot) in both serial and frame-parallel rendering. It must
// not draw into the buffer: a frame-parallel window advances all of its frames
// on one buffer before any of them is drawn.
std::unique_ptr<EffectFrameState> CandleEffect::AdvanceState(Effect* effect, const SettingsMap& SettingsMap, RenderBuffer& buffer)
{
    float oset = buffer.GetEffectTimeIntervalPosition();
    int flameAgility = GetValueCurveInt("Candle_FlameAgility", sFlameAgilityDefault, SettingsMap, oset, sFlameAgilityMin, sFlameAgilityMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS());
    int windCalmness = GetValueCurveInt("Candle_WindCalmness", sWindCalmnessDefault, SettingsMap, oset, sWindCalmnessMin, sWindCalmnessMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS());
    int windVariability = GetValueCurveInt("Candle_WindVariability", sWindVariabilityDefault, SettingsMap, oset, sWindVariabilityMin, sWindVariabilityMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS());
    int windBaseline = GetValueCurveInt("Candle_WindBaseline", sWindBaselineDefault, SettingsMap, oset, sWindBaselineMin, sWindBaselineMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS());

    auto fs = std::make_unique<CandleFrameState>();
    fs->perNode = SettingsMap.GetBool("CHECKBOX_PerNode", sPerNodeDefault);

    if (fs->perNode) {
        // Seeds every flame from the serial random stream on the first frame.
        std::vector<CandleState>& states = *getPerNodeStates(buffer, SettingsMap, fs->maxWid);

        // Bounded by the real pixel allocation too: a variable sub-buffer can leave
        // GetPixelCount() below BufferWi*BufferHt.
        const int width = buffer.BufferWi;
        const int npix = (int)std::min<size_t>((size_t)buffer.BufferWi * buffer.BufferHt, buffer.GetPixelCount());
        fs->numStates = (int)states.size();
        fs->width = width;
        fs->npix = npix;
        if (states.empty() || npix <= 0) {
            return fs;
        }
        fs->pixels.reset(new ispc::uint8_t4[npix]); // not cleared: Render only reads what the kernel wrote

        ispc::CandleISPCData cd;
        cd.width = width;
        cd.height = buffer.BufferHt;
        cd.maxWid = fs->maxWid;
        cd.numStates = (uint32_t)states.size();
        cd.frameSeed = buffer.hashRandomFrameSeed();
        // Clamp to the ranges the kernel handles; windCalmness feeds a right shift,
        // so a value >= 32 would be UB. A value curve or hand-edited setting can
        // exceed the slider metadata bounds.
        cd.windVariability = std::clamp(windVariability, 0, 255);
        cd.flameAgility = std::clamp(flameAgility, 0, 254);
        cd.windCalmness = std::clamp(windCalmness, 0, 31);
        cd.windBaseline = std::clamp(windBaseline, 0, 255);
        cd.usePalette = SettingsMap.GetBool("CHECKBOX_UsePalette", sUsePaletteDefault) ? 1 : 0;
        xlColor c1, c2;
        if (cd.usePalette) {
            GetPaletteColors(effect, c1, c2);
        }
        cd.c1r = c1.red; cd.c1g = c1.green; cd.c1b = c1.blue;
        cd.c2r = c2.red; cd.c2g = c2.green; cd.c2b = c2.blue;

        uint8_t* statesPtr = reinterpret_cast<uint8_t*>(states.data());
        ispc::uint8_t4* pixels = fs->pixels.get();
        // A buffer wider than the rows of flames makes neighboring rows share
        // flames, so those rows have to run in order.
        if (npix >= 20000 && fs->maxWid >= width) {
            parallel_for(0, buffer.BufferHt, [&cd, pixels, statesPtr, width, npix](int y) {
                int start = y * width;
                int end = std::min(start + width, npix);
                if (start < end) {
                    ispc::CandleEffectISPC(&cd, start, end, statesPtr, pixels);
                }
            });
        } else {
            ispc::CandleEffectISPC(&cd, 0, npix, statesPtr, pixels);
        }
        return fs;
    }

    std::vector<CandleState>& states = GetCache(buffer, id)->_states;
    // Seed on an empty cache too: needToInit can already be clear when this
    // buffer's cache is empty, and states[0] would then be a null deref.
    if (buffer.needToInit || states.empty()) {
        buffer.needToInit = false;
        if (states.empty()) {
            states.resize(1);
        }
        states[0].init(buffer);
    }

    CandleState* state = &states[0];
    Update(buffer, 0u, state->flameprimer, state->flamer, state->wind, windVariability, flameAgility, windCalmness, windBaseline);
    Update(buffer, 4u, state->flameprimeg, state->flameg, state->wind, windVariability, flameAgility, windCalmness, windBaseline);
    if (state->flameprimeg > state->flameprimer) {
        state->flameprimeg = state->flameprimer;
    }
    if (state->flameg > state->flamer) {
        state->flameprimeg = state->flameprimer;
    }
    fs->flameprimer = state->flameprimer;
    fs->flameprimeg = state->flameprimeg;
    return fs;
}

// 10 <= HeightPct <= 100
void CandleEffect::Render(Effect* effect, const SettingsMap& SettingsMap, RenderBuffer& buffer)
{
    std::unique_ptr<EffectFrameState> owned;
    const EffectFrameState* snap = buffer.pendingSnapshot;
    if (snap == nullptr) {
        // A caller that skipped AdvanceState: advance here, then draw.
        owned = AdvanceState(effect, SettingsMap, buffer);
        snap = owned.get();
    }
    const CandleFrameState& fs = static_cast<const CandleFrameState&>(*snap);
    buffer.needToInit = false;

    if (fs.perNode) {
        if (fs.pixels == nullptr) {
            return;
        }
        if (buffer.dmx_buffer) {
            // DMX fixtures need the colour routed through SetPixel()
            const ispc::uint8_t4& p = fs.pixels[0];
            buffer.SetPixel(0, 0, xlColor(p.v[0], p.v[1], p.v[2], p.v[3]));
            return;
        }
        static_assert(sizeof(xlColor) == sizeof(ispc::uint8_t4), "the kernel's pixels are copied into the buffer as they are");
        const int npix = (int)std::min<size_t>(fs.npix, buffer.GetPixelCount());
        xlColor* pixels = buffer.GetPixels();
        for (int y = 0; y * fs.width < npix; y++) {
            const int start = y * fs.width;
            const int count = std::min(fs.WrittenInRow(y), npix - start);
            if (count > 0) {
                memcpy((void*)(pixels + start), fs.pixels.get() + start, count * sizeof(xlColor));
            }
        }
        return;
    }

    //  Now play Candle
    xlColor c;
    if (SettingsMap.GetBool("CHECKBOX_UsePalette", sUsePaletteDefault)) {
        xlColor c1, c2;
        GetPaletteColors(effect, c1, c2);
        float t = float(fs.flameprimer) / 255.0f;
        c.red = uint8_t(c1.red * (1.0f - t) + c2.red * t);
        c.green = uint8_t(c1.green * (1.0f - t) + c2.green * t);
        c.blue = uint8_t(c1.blue * (1.0f - t) + c2.blue * t);
    } else {
        c = xlColor(fs.flameprimer, fs.flameprimeg / 2, 0);
    }
    for (int y = 0; y < buffer.BufferHt; y++) {
        for (int x = 0; x < buffer.BufferWi; x++) {
            buffer.SetPixel(x, y, c);
        }
    }
}
