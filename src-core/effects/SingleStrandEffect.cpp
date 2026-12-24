/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <algorithm>
#include <cassert>

#include "SingleStrandEffect.h"
#include "render/ValueCurve.h"
#include "../render/Effect.h"
#include "../render/EffectLayer.h"
#include "../render/Element.h"
#include "../render/RenderBuffer.h"
#include "../render/SequenceElements.h"
#include "UtilClasses.h"

#define XLIGHTS_FX 
#include "FX.h"

#include "../../include/singleStrand-16.xpm"
#include "../../include/singleStrand-64.xpm"

// Fallback defaults (used until OnMetadataLoaded replaces them with
// SingleStrand.json values). Chase_Rotations + Chase_Offset use divisor=10.
double SingleStrandEffect::sRotationsDefault = 1.0;
double SingleStrandEffect::sRotationsMin = 1;
double SingleStrandEffect::sRotationsMax = 500;
int SingleStrandEffect::sRotationsDivisor = 10;
int SingleStrandEffect::sChasesDefault = 1;
int SingleStrandEffect::sChasesMin = 1;
int SingleStrandEffect::sChasesMax = 20;
int SingleStrandEffect::sColourMixDefault = 10;
int SingleStrandEffect::sColourMixMin = 1;
int SingleStrandEffect::sColourMixMax = 100;
double SingleStrandEffect::sOffsetDefault = 0.0;
double SingleStrandEffect::sOffsetMin = -5000;
double SingleStrandEffect::sOffsetMax = 5000;
int SingleStrandEffect::sOffsetDivisor = 10;
int SingleStrandEffect::sFXIntensityDefault = 128;
int SingleStrandEffect::sFXIntensityMin = 0;
int SingleStrandEffect::sFXIntensityMax = 255;
int SingleStrandEffect::sFXSpeedDefault = 128;
int SingleStrandEffect::sFXSpeedMin = 0;
int SingleStrandEffect::sFXSpeedMax = 255;
std::string SingleStrandEffect::sColorsDefault = "Palette";
std::string SingleStrandEffect::sChaseTypeDefault = "Left-Right";
std::string SingleStrandEffect::sFadeTypeDefault = "None";
bool SingleStrandEffect::sGroupAllDefault = false;
int SingleStrandEffect::sSkipsBandSizeDefault = 1;
int SingleStrandEffect::sSkipsSkipSizeDefault = 1;
int SingleStrandEffect::sSkipsStartPosDefault = 1;
int SingleStrandEffect::sSkipsAdvanceDefault = 0;
std::string SingleStrandEffect::sTimingTrackDefault = "";

SingleStrandEffect::SingleStrandEffect(int id)
    : RenderableEffect(id, "SingleStrand", singleStrand_16, singleStrand_64, singleStrand_64, singleStrand_64, singleStrand_64)
{
    //ctor
    tooltip = "Single Strand";
}

void SingleStrandEffect::OnMetadataLoaded()
{
    sRotationsDefault = GetDoubleDefault("Chase_Rotations", sRotationsDefault);
    sRotationsMin = GetMinFromMetadata("Chase_Rotations", sRotationsMin);
    sRotationsMax = GetMaxFromMetadata("Chase_Rotations", sRotationsMax);
    sRotationsDivisor = GetDivisorFromMetadata("Chase_Rotations", sRotationsDivisor);
    sChasesDefault = GetIntDefault("Number_Chases", sChasesDefault);
    sChasesMin = (int)GetMinFromMetadata("Number_Chases", sChasesMin);
    sChasesMax = (int)GetMaxFromMetadata("Number_Chases", sChasesMax);
    sColourMixDefault = GetIntDefault("Color_Mix1", sColourMixDefault);
    sColourMixMin = (int)GetMinFromMetadata("Color_Mix1", sColourMixMin);
    sColourMixMax = (int)GetMaxFromMetadata("Color_Mix1", sColourMixMax);
    sOffsetDefault = GetDoubleDefault("Chase_Offset", sOffsetDefault);
    sOffsetMin = GetMinFromMetadata("Chase_Offset", sOffsetMin);
    sOffsetMax = GetMaxFromMetadata("Chase_Offset", sOffsetMax);
    sOffsetDivisor = GetDivisorFromMetadata("Chase_Offset", sOffsetDivisor);
    sFXIntensityDefault = GetIntDefault("FX_Intensity", sFXIntensityDefault);
    sFXIntensityMin = (int)GetMinFromMetadata("FX_Intensity", sFXIntensityMin);
    sFXIntensityMax = (int)GetMaxFromMetadata("FX_Intensity", sFXIntensityMax);
    sFXSpeedDefault = GetIntDefault("FX_Speed", sFXSpeedDefault);
    sFXSpeedMin = (int)GetMinFromMetadata("FX_Speed", sFXSpeedMin);
    sFXSpeedMax = (int)GetMaxFromMetadata("FX_Speed", sFXSpeedMax);
    sColorsDefault = GetStringDefault("SingleStrand_Colors", sColorsDefault);
    sChaseTypeDefault = GetStringDefault("Chase_Type1", sChaseTypeDefault);
    sFadeTypeDefault = GetStringDefault("Fade_Type", sFadeTypeDefault);
    sGroupAllDefault = GetBoolDefault("Chase_Group_All", sGroupAllDefault);
    sSkipsBandSizeDefault = GetIntDefault("Skips_BandSize", sSkipsBandSizeDefault);
    sSkipsSkipSizeDefault = GetIntDefault("Skips_SkipSize", sSkipsSkipSizeDefault);
    sSkipsStartPosDefault = GetIntDefault("Skips_StartPos", sSkipsStartPosDefault);
    sSkipsAdvanceDefault = GetIntDefault("Skips_Advance", sSkipsAdvanceDefault);
    sTimingTrackDefault = GetStringDefault("SingleStrand_TimingTrack", sTimingTrackDefault);
    // SingleStrand_FX / SingleStrand_FX_Palette defaults mismatch
    // (JSON="" vs C++="Blink"/"Default") — left as legacy literals.
}

std::vector<std::string> SingleStrandEffect::GetSettingOptions(const std::string& setting) const {
    // NOTE: this parser mirrors DecodeMode/DecodePalette in FX.cpp. The
    // JSON_*_names blobs in FX.h contain quoted, comma-separated names with
    // no embedded commas. We pass trim=true defensively in case future entries
    // pick up incidental whitespace.
    //
    // The dropdown is sorted alphabetically before return so users can find
    // entries quickly. The render-side DecodeMode/DecodePalette in FX.cpp
    // parses the same source independently in its original (WLED) order, so
    // the FX number mapping is unaffected by sorting here.
    if (setting == "SingleStrand_FX") {
        std::string names(JSON_mode_names);
        Replace(names, "\n", "");
        Replace(names, "\"", "");
        Replace(names, "[", "");
        Replace(names, "]", "");
        auto result = Split(names, ',', true);
        std::sort(result.begin(), result.end());
        return result;
    }
    if (setting == "SingleStrand_FX_Palette") {
        std::string names(JSON_palette_names);
        std::erase(names, '\n');
        std::erase(names, '"');
        std::erase(names, '[');
        std::erase(names, ']');
        auto result = Split(names, ',', true);
        std::sort(result.begin(), result.end());
        return result;
    }
    return {};
}

SingleStrandEffect::~SingleStrandEffect()
{
    //dtor
}

void SingleStrandEffect::RenameTimingTrack(std::string oldname, std::string newname, Effect* effect)
{
    std::string timing = effect->GetSettings().Get("E_CHOICE_SingleStrand_TimingTrack", "");

    if (timing == oldname)
    {
        effect->GetSettings()["E_CHOICE_SingleStrand_TimingTrack"] = newname;
    }
}

Effect* SingleStrandEffect::GetTimingEvent(RenderBuffer& buffer, const std::string& timingTrack, uint32_t ms)
{
    if (timingTrack.empty())
        return nullptr;

    SequenceElements* seqEl = GetSequenceElements(buffer);
    if (seqEl == nullptr) return nullptr;

    TimingElement* t = seqEl->GetTimingElement(timingTrack);
    if (t == nullptr)
        return nullptr;

    EffectLayer* el = t->GetEffectLayer(0);
    for (int j = 0; j < el->GetEffectCount(); j++) {
        Effect* e = el->GetEffect(j);
        if ((uint32_t)e->GetStartTimeMS() <= ms && (uint32_t)e->GetEndTimeMS() > ms) {
            return e;
        }
        if ((uint32_t)e->GetStartTimeMS() > ms)
            return nullptr;
    }

    return nullptr;
}

int mapX(int x, int max, int direction, int &second) {
    second = -1;
    switch (direction) {
        case 0: //
            return x;
        case 1:
            return max - x - 1;
        case 2:
            second = max + x;
            return max - x - 1;
        case 3:
            second = max * 2 - x - 1;
            return x;
        default:
            break;
    }
    return -1;
}

int mapDirection(const std::string& d) {
    if ("Left" == d) {
        return 1;
    }
    if ("Right" == d) {
        return 0;
    }
    if ("From Middle" == d) {
        return 2;
    }
    if ("To Middle" == d) {
        return 3;
    }

    return 0;
}

static const int FADE_NONE = 0;
static const int FADE_FROM_HEAD = 1;
static const int FADE_FROM_TAIL = 2;
static const int FADE_HEAD_AND_TAIL = 3;
static const int FADE_MIDDLE = 4;

static int mapFadeType(const std::string& ft) {
    if (ft == "From Head") return FADE_FROM_HEAD;
    if (ft == "From Tail") return FADE_FROM_TAIL;
    if (ft == "Head and Tail") return FADE_HEAD_AND_TAIL;
    if (ft == "Middle") return FADE_MIDDLE;
    return FADE_NONE;
}

int mapChaseType(const std::string &Chase_Type) {
    if ("Left-Right" == Chase_Type) return 0;
    if ("Right-Left" == Chase_Type) return 1;
    if ("Bounce from Left" == Chase_Type) return 2;
    if ("Bounce from Right" == Chase_Type) return 3;
    if ("Dual Chase" == Chase_Type) return 4;
    if ("From Middle" == Chase_Type) return 5;
    if ("To Middle" == Chase_Type) return 6;
    if ("Bounce to Middle" == Chase_Type) return 7;
    if ("Bounce from Middle" == Chase_Type) return 8;
    if ("Static Left-Right" == Chase_Type) return 9;
    if ("Static Right-Left" == Chase_Type) return 10;
    if ("Static Dual" == Chase_Type) return 11;
    if ("Static From Middle" == Chase_Type) return 12;
    if ("Static To Middle" == Chase_Type) return 13;
    if ("Static Double-Ended" == Chase_Type) return 14;

    return 0;
}

// Everything this effect reads that is not a value curve is fixed for the whole
// effect, but decoding it costs a std::map probe per setting plus a walk of up
// to fifteen string compares to turn the choice into an index - per frame, per
// model buffer.  SingleStrand is the most-rendered effect in a typical show, so
// that decode is cached here and redone only when needToInit marks a new effect
// (or when a cloned buffer arrives with no cache of its own).
class SingleStrandRenderCache : public EffectRenderCache
{
public:
    virtual ~SingleStrandRenderCache() {
        delete _fx;
    }

    void Decode(const SettingsMap& settings) {
        const std::string& type = settings["NOTEBOOK_SSEFFECT_TYPE"];
        mode = "Skips" == type ? MODE_SKIPS : ("FX" == type ? MODE_FX : MODE_CHASE);

        switch (mode) {
        case MODE_SKIPS:
            skipsBandSize = settings.GetInt("SLIDER_Skips_BandSize", SingleStrandEffect::sSkipsBandSizeDefault);
            skipsSkipSize = settings.GetInt("SLIDER_Skips_SkipSize", SingleStrandEffect::sSkipsSkipSizeDefault);
            skipsStartPos = settings.GetInt("SLIDER_Skips_StartPos", SingleStrandEffect::sSkipsStartPosDefault);
            skipsAdvance = settings.GetInt("SLIDER_Skips_Advance", SingleStrandEffect::sSkipsAdvanceDefault);
            skipsDirection = mapDirection(settings["CHOICE_Skips_Direction"]);
            break;
        case MODE_FX:
            // SingleStrand_FX / SingleStrand_FX_Palette defaults mismatch
            // (JSON="" vs C++="Blink"/"Default") - kept as legacy literals.
            fx = settings.Get("CHOICE_SingleStrand_FX", "Blink");
            fxPalette = settings.Get("CHOICE_SingleStrand_FX_Palette", "Default");
            break;
        default:
            colorScheme = "Palette" == settings.Get("CHOICE_SingleStrand_Colors", SingleStrandEffect::sColorsDefault);
            chaseType = mapChaseType(settings.Get("CHOICE_Chase_Type1", SingleStrandEffect::sChaseTypeDefault));
            fadeType = mapFadeType(settings.Get("CHOICE_Fade_Type", SingleStrandEffect::sFadeTypeDefault));
            groupAll = settings.GetBool("CHECKBOX_Chase_Group_All", SingleStrandEffect::sGroupAllDefault);
            timingTrack = settings.Get("CHOICE_SingleStrand_TimingTrack", SingleStrandEffect::sTimingTrackDefault);
            break;
        }
        decoded = true;
    }

    enum { MODE_CHASE, MODE_SKIPS, MODE_FX };

    bool decoded = false;
    int mode = MODE_CHASE;

    // Chase
    int colorScheme = 1;
    int chaseType = 0;
    int fadeType = FADE_NONE;
    bool groupAll = false;
    std::string timingTrack;

    // Skips
    int skipsBandSize = 1;
    int skipsSkipSize = 1;
    int skipsStartPos = 1;
    int skipsAdvance = 0;
    int skipsDirection = 0;

    // FX
    std::string fx;
    std::string fxPalette;
    WS2812FX* _fx = nullptr;
};

bool SingleStrandEffect::needToAdjustSettings(const std::string& version) {
    // give the base class a chance to adjust any settings
    return RenderableEffect::needToAdjustSettings(version) || IsVersionOlder("2024.15", version);
}

void SingleStrandEffect::adjustSettings(const std::string& version, Effect* effect, bool removeDefaults) {
    if (IsVersionOlder("2024.15", version)) {
        SettingsMap& settings = effect->GetSettings();
        bool Three_dfade_checked = settings.GetBool("E_CHECKBOX_Chase_3dFade1", false);

        if (Three_dfade_checked) {
            settings["E_CHOICE_Fade_Type"] = "From Head";
            settings.erase("E_CHECKBOX_Chase_3dFade1");
        }

        bool Three_dfade_unchecked = settings.GetBool("E_CHECKBOX_Chase_3dFade1", true);
        if (!Three_dfade_unchecked) {
            settings["E_CHOICE_Fade_Type"] = "None";
            settings.erase("E_CHECKBOX_Chase_3dFade1");
        }
    }
    
    if (IsVersionOlder("2024.05", version)) {
        std::string mn = effect->GetParentEffectLayer()->GetParentElement()->GetFullName();
        if (mn.find("/") != std::string::npos) {
            // submodel or strand or similar
            SettingsMap& settings = effect->GetSettings();
            std::string bs = settings.Get("B_CHOICE_BufferStyle", "Default");
            if (bs == "Single Line") {
                settings["B_CHOICE_BufferStyle"] = "Horizontal Per Strand";
                settings["E_CHECKBOX_Chase_Group_All"] = "1";
                std::string t = settings.Get("B_CHOICE_BufferTransform", "None");
                if (t.empty()) {
                    settings["B_CHOICE_BufferTransform"] = "Flip Vertical";
                }
            }
        }
    }
    // give the base class a chance to adjust any settings
    if (RenderableEffect::needToAdjustSettings(version)) {
        RenderableEffect::adjustSettings(version, effect, removeDefaults);
    }
    if (IsVersionOlder("2020.57", version)) {
        SettingsMap& settings = effect->GetSettings();
        if (settings.Contains("E_CHOICE_Chase_Type1")) {
            std::string val = settings["E_CHOICE_Chase_Type1"];
            if (val == "Dual Bounce") {
                settings["E_CHOICE_Chase_Type1"] = "Dual Chase";
            }
        }
    }
    if (IsVersionOlder("2021.40", version)) {
        SettingsMap& sm = effect->GetSettings();
        std::string rzRotations = sm.Get("E_VALUECURVE_Chase_Rotations", "");
        if (Contains(rzRotations, "VALUECURVE") && !Contains(rzRotations, "RV=TRUE")) {
            ValueCurve vc;
            vc.SetLimits(1, 500);
            vc.Deserialise(rzRotations);
            sm["E_VALUECURVE_Chase_Rotations"] = vc.Serialise();
            assert(vc.IsRealValue());
        }
    }
}

RenderableEffect::FrameParallelism SingleStrandEffect::GetFrameParallelism(const SettingsMap& settings) const {
    return settings.Get("NOTEBOOK_SSEFFECT_TYPE", "") == "FX" ? FrameParallelism::Stateful : FrameParallelism::Pure;
}

void SingleStrandEffect::Render(Effect* effect, const SettingsMap& SettingsMap, RenderBuffer& buffer)
{
    SingleStrandRenderCache* cache = (SingleStrandRenderCache*)buffer.infoCache[id];
    if (cache == nullptr) {
        cache = new SingleStrandRenderCache();
        buffer.infoCache[id] = cache;
    }
    if (buffer.needToInit || !cache->decoded) {
        cache->Decode(SettingsMap);
    }

    double eff_pos = buffer.GetEffectTimeIntervalPosition();
    if (cache->mode == SingleStrandRenderCache::MODE_SKIPS) {
        RenderSingleStrandSkips(buffer, effect, *cache);
    } else if (cache->mode == SingleStrandRenderCache::MODE_FX) {
        RenderSingleStrandFX(buffer, effect, *cache,
                             GetValueCurveInt("FX_Intensity", sFXIntensityDefault, SettingsMap, eff_pos, sFXIntensityMin, sFXIntensityMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()),
                             GetValueCurveInt("FX_Speed", sFXSpeedDefault, SettingsMap, eff_pos, sFXSpeedMin, sFXSpeedMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    } else {
        RenderSingleStrandChase(buffer, effect, *cache,
                                GetValueCurveInt("Number_Chases", sChasesDefault, SettingsMap, eff_pos, sChasesMin, sChasesMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()),
                                GetValueCurveInt("Color_Mix1", sColourMixDefault, SettingsMap, eff_pos, sColourMixMin, sColourMixMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()),
                                GetValueCurveDouble("Chase_Rotations", sRotationsDefault, SettingsMap, eff_pos, sRotationsMin, sRotationsMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS(), sRotationsDivisor),
                                GetValueCurveDouble("Chase_Offset", sOffsetDefault, SettingsMap, eff_pos, sOffsetMin, sOffsetMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS(), sOffsetDivisor));
    }
}

void SingleStrandEffect::RenderSingleStrandSkips(RenderBuffer &buffer, Effect *eff, const SingleStrandRenderCache& cache)
{
    const int Skips_BandSize = cache.skipsBandSize;
    const int Skips_SkipSize = cache.skipsSkipSize;
    const int advances = cache.skipsAdvance;

    int x = cache.skipsStartPos - 1;
    xlColor color;
    int second = 0;
    int max = buffer.BufferWi;
    int direction = cache.skipsDirection;
    if (direction > 1) {
        max++;
        max /= 2;
    }

    int colorcnt = (int)buffer.GetColorCount();
    double position = buffer.GetEffectTimeIntervalPosition() * (advances + 1.0) * 0.99;

    x += int(position) * Skips_BandSize;
    while (x > max) {
        x -= (Skips_BandSize + Skips_SkipSize) * colorcnt;
    }

    const bool init = buffer.needToInit;
    buffer.needToInit = false;
    if (eff->IsBackgroundDisplayListEnabled() && buffer.perModelIndex == 0) {
        std::lock_guard<std::recursive_mutex> lock(eff->GetBackgroundDisplayList().lock);
        size_t rects = (size_t)(Skips_SkipSize + Skips_BandSize) * (buffer.curEffEndPer - buffer.curEffStartPer + 1);
        if (init || eff->GetBackgroundDisplayList().size() < rects * 6) {
            eff->GetBackgroundDisplayList().resize(rects * 6);
        }
    }

    int firstX = x;
    int colorIdx = 0;

    while (x < max) {
        buffer.palette.GetColor(colorIdx, color);
        colorIdx++;
        if (colorIdx >= colorcnt) colorIdx = 0;

        if (buffer.palette.IsSpatial(colorIdx)) {
            buffer.palette.GetSpatialColor(colorIdx, 1.0 - (float)x / (float)max, 0, color);
        }

        for (int cnt = 0; cnt < Skips_BandSize && x < max; cnt++) {
            int mappedX = mapX(x, max, direction, second);
            if (mappedX >= 0 && mappedX < buffer.BufferWi) {
                buffer.SetPixelColumn(mappedX, color);
            }
            if (second >= 0 && second < buffer.BufferWi) {
                buffer.SetPixelColumn(second, color);
            }
            x++;
        }
        x += Skips_SkipSize;
    }

    colorIdx = buffer.GetColorCount() - 1;
    x = firstX - 1;
    while (x >= 0) {
        x -= Skips_SkipSize;

        buffer.palette.GetColor(colorIdx, color);
        if (buffer.palette.IsSpatial(colorIdx)) {
            buffer.palette.GetSpatialColor(colorIdx, 1.0 - (float)x / (float)firstX, 0, color);
        }

        colorIdx--;
        if (colorIdx < 0) colorIdx = buffer.GetColorCount() - 1;

        for (int cnt = 0; cnt < Skips_BandSize && x >= 0; cnt++) {
            int mappedX = mapX(x, max, direction, second);
            if (mappedX >= 0 && mappedX < buffer.BufferWi) {
                buffer.SetPixelColumn(mappedX, color);
            }

            if (second >= 0 && second < buffer.BufferWi) {
                buffer.SetPixelColumn(second, color);
            }
            x--;
        }
    }

    max = Skips_SkipSize + Skips_BandSize - 1;
    if (max >= buffer.BufferWi) max = buffer.BufferWi - 1;

    if (eff->IsBackgroundDisplayListEnabled() && buffer.perModelIndex == 0) {
        buffer.CopyPixelsToDisplayListX(eff, 0, 0, max);
    }
}

void SingleStrandEffect::RenderSingleStrandFX(RenderBuffer& buffer, Effect* eff, SingleStrandRenderCache& cache, int intensity, int speed)
{
    if (cache._fx == nullptr) {
        cache._fx = new WS2812FX();
    }

    auto pfx = cache._fx;
    assert(pfx != nullptr);

    pfx->SetBuffer(&buffer);

    if (buffer.needToInit) {
        buffer.ClearTempBuf();
        pfx->SetBuffer(&buffer);
        pfx->setSegment(0, 0, buffer.BufferWi);
        pfx->setMode(0, DecodeMode(cache.fx));
        pfx->getSegment(0).palette = DecodePalette(cache.fxPalette);
        pfx->finalizeInit();
    }

    pfx->getSegment(0).intensity = intensity;
    pfx->getSegment(0).speed = speed;
    if (buffer.GetColorCount() == 0) {
        pfx->getSegment(0).colors[0] = convertColour(xlWHITE);
    } else {
        for (size_t i = 0; i < NUM_COLORS; i++) {
            if (buffer.GetColorCount() > i) {
                pfx->getSegment(0).colors[i] = convertColour(buffer.GetPalette().GetColor(i)); // dont use set colour as it transitions
            } else {
                pfx->getSegment(0).colors[i] = 0xFF000000;
            }
        }
    }

    pfx->service();

    buffer.needToInit = false;
}

void SingleStrandEffect::RenderSingleStrandChase(RenderBuffer& buffer, Effect* eff,
    const SingleStrandRenderCache& cache, int Number_Chases, int chaseSize,
    float chaseSpeed, float offset)
{
    // When a timing track is selected, the chase performs chaseSpeed (Cycles) traversals
    // between each pair of timing marks instead of over the whole effect duration. Outside
    // the marked region (before the first mark / after the last mark) nothing is drawn, the
    // same convention VUMeterEffect::GetTimingEvent-based renders use.
    Effect* timingEvent = nullptr;
    if (!cache.timingTrack.empty()) {
        timingEvent = GetTimingEvent(buffer, cache.timingTrack, (uint32_t)(buffer.curPeriod * buffer.frameTimeInMs));
        if (timingEvent == nullptr) {
            return;
        }
    }

    int ColorScheme = cache.colorScheme;
    const bool Chase_Group_All = cache.groupAll;
    const int chaseType = cache.chaseType;
    const int fadeType = cache.fadeType;

    int curEffStartPer, curEffEndPer;
    buffer.GetEffectPeriods(curEffStartPer, curEffEndPer);

    int MaxNodes;
    if (Chase_Group_All) {
        MaxNodes = buffer.BufferWi * buffer.BufferHt;
    } else {
        MaxNodes = buffer.BufferWi;
    }

    int ChaseDirection = (chaseType == 0 || chaseType == 2 || chaseType == 6 ||
                          chaseType == 9 || chaseType == 13 || chaseType == 14);

    //chasesize is a value curve item and can change throughout the effect and thus
    //the number of rects could change
    int numRects = chaseSize;
    int rectInc = 1;
    if (chaseSize > MaxNodes) {
        numRects = MaxNodes;
    }
    if (numRects > 32) {
        rectInc = numRects / 32;
    }
    int rects = (std::floor(numRects / rectInc) + 1) * (buffer.curEffEndPer - buffer.curEffStartPer + 1) * 6;
    if (!eff->IsBackgroundDisplayListEnabled() && buffer.perModelIndex == 0) {
        rects = 0;
    }
    if (buffer.needToInit || rects >= (int)eff->GetBackgroundDisplayList().size()) {
        buffer.needToInit = false;
        if (eff->IsBackgroundDisplayListEnabled() && buffer.perModelIndex == 0) {
            std::lock_guard<std::recursive_mutex> lock(eff->GetBackgroundDisplayList().lock);
            eff->GetBackgroundDisplayList().resize(rects);
        }
    }

    bool Mirror = false;
    bool AutoReverse = false;
    bool Dual_Chases = false;
    bool Static = (chaseType >= 9 && chaseType <= 14);
    bool DoubleEnd = (chaseType == 14);
    switch (chaseType)
    {
    case 6:
    case 13:
        Mirror = true;
    case 0: // "Normal. L-R"
    case 9:
        break;
    case 5:
    case 12:
        Mirror = true;
    case 1: // "Normal. R-L"
    case 10:
        break;
    case 2: // "Auto reverse l-r"
        AutoReverse = true;
        break;
    case 3: // "Auto reverse r-l"
        AutoReverse = true;
        break;
    case 4: // "Dual Chase"
    case 11:
        Dual_Chases = true;
        break;
    case 7: // "Bounce to Middle"
    case 8: // "Bounce from Middle"
        Dual_Chases = true;
        AutoReverse = true;
        break;
    case 14:
        Dual_Chases = true;
        break;
    default:
        break;
    }

    int width;
    if (Chase_Group_All) {
        width = MaxNodes;
    } else {
        width = buffer.BufferWi;
    }
    
    if (Mirror) {
        if ((width % 2) == 0) {
            width /= 2;
        } else {
            width = (width + 1) / 2;
        }
    }

    if (width == 0) width = 1;

    // Make this a variable since it's used regularly
    int scaledChaseWidth = width * chaseSize / 100.0;
    // Make sure the chase is at least 1 pixel wide
    if (scaledChaseWidth < 1) {
        scaledChaseWidth = 1;
    }

    // This is a 0.0-1.0 value that determine how far along the current chase cycle we are
    double basePos;
    if (timingEvent != nullptr) {
        double lengthOfTiming = timingEvent->GetEndTimeMS() - timingEvent->GetStartTimeMS();
        if (lengthOfTiming < 1) lengthOfTiming = 1;
        basePos = (buffer.curPeriod * buffer.frameTimeInMs - timingEvent->GetStartTimeMS()) / lengthOfTiming;
    } else {
        basePos = buffer.GetEffectTimeIntervalPosition();
    }
    double rtval = Static ? 0 : basePos;
    if (chaseType == 8) {
        // need to start in the middle for Bounce from Middle
        rtval += 0.25 / chaseSpeed;
        if (rtval > 1.0f) {
            rtval -= 1.0f;
        }
    }
    rtval *= chaseSpeed;
    rtval += (offset / 100);
    while (rtval > 1.0) {
        rtval -= 1.0;
    }
    while (rtval < 0.0) {
        rtval += 1.0;
    }
    if (AutoReverse) {
        rtval *= 2.0;
    }

    if (Number_Chases < 1) Number_Chases = 1;
    if (ColorScheme < 0) ColorScheme = 0;
    float dx = double(width) / double(Number_Chases);
    if (dx < 1.0) dx = 1.0;

    // All of this math needs to happen with integers because we can only deal with integer number of pixels when we render, so it doesn't do us any good to deal with floats
    int startState;
    // If we are wrapping, cap the width the buffer width
    if (Number_Chases > 1) {
        startState = width * rtval + 1;
    } else if (DoubleEnd) {
        startState = (width + scaledChaseWidth * 2 - 1) * rtval + 1; // -2) + 1
    } else {
        // If we aren't wrapping, add the chaseWidth to the total so the chase fully completes
        // The -1 assures divides the time appropriately so an equal amount of time is spent at each index
        // Imagine a 10 pixel wide buffer, and a 2 pixel wide chase. We want to start the chase with 1 pixel visible, and end with 1 pixel visible, so that means there are actually 11 time slots ( [width] + [scaledChaseWidth] - 1 )
        // The only problem is when we hit 1.0 exactly for the time, we'll roll over to the 12th slot, so the if statement fudges the math so the last slot actually gets 1 extra frame
        // The +1 assure that the chases start at index 0 rather than index -1
        startState = (width + scaledChaseWidth - 1) * rtval + 1; // -2) + 1
        if (rtval >= 0.999999) {
            startState -= 1;
        }
    }

    // Loop through each chase
    for (int chase = 0; chase < Number_Chases; chase++) {
        int x;
        // Bouncing chases
        if (AutoReverse) {
            x = chase * dx + width * rtval - scaledChaseWidth / 2.0;
        } else {
            // Full width chases
            x = chase * dx + startState - scaledChaseWidth; // L-R
        }

        draw_chase(buffer, DoubleEnd ? width - x - 1 * scaledChaseWidth : x, Chase_Group_All, ColorScheme, Number_Chases, AutoReverse, width, chaseSize, fadeType, bool(ChaseDirection) != DoubleEnd, Mirror); // Turn pixel on
        if (Dual_Chases) {
            draw_chase(buffer, DoubleEnd ? x - 1 * scaledChaseWidth : x, Chase_Group_All, ColorScheme, Number_Chases, AutoReverse, width, chaseSize, fadeType, bool(ChaseDirection) == DoubleEnd, Mirror);
        }
    }
    if (eff->IsBackgroundDisplayListEnabled() && buffer.perModelIndex == 0) {
        buffer.CopyPixelsToDisplayListX(eff, 0, 0, numRects, rectInc);
    }
}

void SingleStrandEffect::draw_chase(RenderBuffer& buffer,
                                    int x, bool GroupAll,
                                    int ColorScheme,
                                    int Number_Chases,
                                    bool AutoReverse,
                                    int width,
                                    int Chase_Width,
                                    int fadeType,
                                    int ChaseDirection,
                                    bool mirror) {
    int colorcnt = (int)buffer.GetColorCount();

    int max_chase_width = width * Chase_Width / 100.0;
    int middle_chase_index = 0; 
    if (max_chase_width < 1) max_chase_width = 1;

    assert(Number_Chases != 0);

    int pixels_per_chase = width / Number_Chases;
    if (pixels_per_chase < 1) {
        pixels_per_chase = 1;
    }

    HSVValue hsv;
    buffer.palette.GetHSV(0, hsv);
    // if colour scheme is rainbow then we have to set colour to non-white
    if (ColorScheme == 0) {
        hsv = xlRED.asHSV();
    }
    float orig_v = hsv.value;

    /*
     RRRRGGGG........+........................
     .RRRRGGGG.......+........................
     ..RRRRGGGG......+........................
     ...RRRRGGGG.....+........................
     ....RRRRGGGG....+........................
     .....RRRRGGGG...+........................
     ......RRRRGGGG..+........................
     .......RRRRGGGG.+........................
     ........RRRRGGGG+..............<===========   this is what fist version would end at
     .........RRRRGGG+........................
     .........RRRRGG+........................
     .........RRRRG+........................
     .........RRRR+........................
     .........RRR+........................
     */

    int firstX = x;
    int direction = 1;

    if (AutoReverse) {
        if (firstX < 0 && firstX > -max_chase_width) {
            firstX = -firstX - 1;
            direction = -1;
        }
        if (firstX < 0 || firstX >= width) {
            int dif;
            if (firstX < 0) {
                firstX = -firstX - 1;
                direction = -1;
                dif = 0;
            } else {
                dif = firstX - width + 1;
                firstX = width;
                direction = -1;
            }

            while (dif) {
                dif--;
                firstX += direction;
                if (firstX == (width - 1)) {
                    direction = -1;
                }
                if (firstX == 0) {
                    direction = 1;
                }
            }
        }
    }

    if (max_chase_width >= 1) {
        if (fadeType != FADE_NONE) {
            if (max_chase_width % 2 == 0) {
                middle_chase_index = (max_chase_width / 2) - 1.0;
            } else{
                middle_chase_index = (max_chase_width / 2.0);
            }
        }
        // Nothing outside the `i < pixels_per_chase` body is observable and i only
        // grows, so the tail of the loop that used to run past it was pure loss.
        const int chase_pixels = std::min(max_chase_width, pixels_per_chase);
        int bandColorIdx = -1;
        bool bandSpatial = false;
        xlColor bandColor;
        for (int i = 0; i < chase_pixels; i++) {
            xlColor color;
            if (ColorScheme == 0) {
                if (max_chase_width) hsv.hue = 1.0 - (i*1.0 / max_chase_width); // rainbow hue
                color = hsv;
            }

            int new_x;
            if (AutoReverse) {
                new_x = firstX + direction;

                while (new_x < 0) {
                    direction = 1;
                    new_x = 0;
                }
                while (new_x >= width) {
                    direction = -1;
                    new_x = width - 1;
                }
                firstX = new_x;
            } else if (Number_Chases > 1) {
                new_x = x + i;

                while (new_x < 0) {
                    new_x += width;
                }
                while (new_x >= width) {
                    new_x -= width;
                }
            } else {
                new_x = x + i;
            }

            { // the chase always fits now - chase_pixels is the old i < pixels_per_chase test
                if (ChaseDirection == 0) {// are we going R-L?
                    new_x = width - new_x - 1;
                }

                if (ColorScheme != 0) {
                    int colorIdx;
                    if (colorcnt == 1) {
                        colorIdx = 0;
                    } else {
                        // Integer form of ceil((max_chase_width - i) * colorcnt / max_chase_width) - 1.
                        // Both operands are small positive ints, so the old double
                        // divide could never land on the wrong side of a boundary.
                        const int num = (max_chase_width - i) * colorcnt;
                        colorIdx = (num + max_chase_width - 1) / max_chase_width - 1;
                    }
                    if (colorIdx >= colorcnt) colorIdx = colorcnt - 1;

                    // colorIdx only steps once per colour band, so the palette
                    // probe and the spatial test go with it rather than per pixel.
                    if (colorIdx != bandColorIdx) {
                        bandColorIdx = colorIdx;
                        buffer.palette.GetColor(colorIdx, bandColor);
                        bandSpatial = buffer.palette.IsSpatial(colorIdx);
                    }
                    color = bandColor;

                    if (bandSpatial) {
                        float x2 = 0;
                        if (colorcnt < max_chase_width) {
                            x2 = ((float)(i % (int)((float)max_chase_width / (float)colorcnt)));
                        }
                        float x3 = ((float)max_chase_width / (float)colorcnt);
                        buffer.palette.GetSpatialColor(colorIdx,  x2 / x3, 0.0, color);
                    }
                }

                switch (fadeType) {
                case FADE_FROM_HEAD:
                    if (buffer.allowAlpha) {
                        color.alpha = 255.0 * (i + 1.0) / max_chase_width;
                    } else {
                        HSVValue hsv1 = color.asHSV();
                        hsv1.value = orig_v - ((max_chase_width - (i + 1.0)) / max_chase_width);
                        if (hsv1.value < 0.0) hsv1.value = 0.0;
                        color = hsv1;
                    }
                    break;
                case FADE_FROM_TAIL:
                    if (buffer.allowAlpha) {
                        color.alpha = 255.0 * (max_chase_width - i) / max_chase_width;
                    } else {
                        HSVValue hsv1 = color.asHSV();
                        hsv1.value = ((max_chase_width - (i + 1.0)) / max_chase_width);
                        if (hsv1.value < 0.0) hsv1.value = 0.0;
                        color = hsv1;
                    }
                    break;
                case FADE_HEAD_AND_TAIL:
                    if (buffer.allowAlpha) {
                        if (i <= middle_chase_index) {
                            color.alpha = 255.0 * ((max_chase_width - (2.0 * i) + 0.0)) / max_chase_width;
                        } else {
                            if (((2.0 * i + 1.0 - max_chase_width) / max_chase_width) > 1.0) {
                                color.alpha = 255.0;
                            } else {
                                color.alpha = 255.0 * ((2 * i + 1 - max_chase_width)) / max_chase_width;
                            }
                        }
                    } else {
                        HSVValue hsv1 = color.asHSV();
                        if (i <= middle_chase_index) {
                            hsv1.value = orig_v * (1.0 - (2.0 * i) / max_chase_width);
                        } else {
                            hsv1.value = orig_v * ((2.0 * (i - middle_chase_index)) / max_chase_width);
                        }
                        if (hsv1.value > orig_v) hsv1.value = orig_v;
                        if (hsv1.value < 0.0) hsv1.value = 0.0;
                        color = hsv1;
                    }
                    break;
                case FADE_MIDDLE:
                    if (buffer.allowAlpha) {
                        if (i >= middle_chase_index) {
                            if ((((max_chase_width - (i) + 0.0)) / (.5 * max_chase_width)) > 1) {
                                color.alpha = 255.0;
                            } else {
                                color.alpha = 255.0 * ((max_chase_width - (i) + 0.0)) / (.5 * max_chase_width);
                            }
                        } else {
                            if (((i + 1 - max_chase_width) / (.5 * max_chase_width)) > 1) {
                                color.alpha = 255.0;
                            } else {
                                color.alpha = 255.0 * ((i + 1 - max_chase_width)) / (.5 * max_chase_width);
                            }
                        }
                    } else {
                        HSVValue hsv1 = color.asHSV();
                        if (i > middle_chase_index) {
                            hsv1.value = ((max_chase_width - (i + 1.0)) / (.5 * max_chase_width));
                        } else {
                            hsv1.value = orig_v - ((max_chase_width - (2.0 * i + 1.0)) / max_chase_width);
                        }
                        if (hsv1.value < 0.0) hsv1.value = 0.0;
                        color = hsv1;
                    }
                    break;
                default:
                    break;
                }

                if (new_x >= 0 && new_x <= width) {
                    if (GroupAll) {
                        int y = 0;
                        int mirrorx = buffer.BufferWi*buffer.BufferHt - new_x - 1;
                        int mirrory = 0;

                        y += new_x / buffer.BufferWi;
                        new_x = new_x % buffer.BufferWi;
                        mirrory += mirrorx / buffer.BufferWi;
                        mirrorx = mirrorx % buffer.BufferWi;
                        if (fadeType != FADE_NONE) {
                            xlColor c;
                            buffer.GetPixel(new_x, y, c);
                            if (c != xlBLACK) {
                                if (buffer.allowAlpha) {
                                    int a = color.alpha;
                                    color = color.AlphaBlend(c);
                                    color.alpha = c.alpha > a ? c.alpha : a;
                                } else {
                                    // only blend new fade types for hsv types to allow for backward compatabilty
                                    // overcomes leading black on bounce effects overriding trailing brightness
                                    if (fadeType == FADE_MIDDLE || fadeType == FADE_FROM_TAIL || fadeType == FADE_HEAD_AND_TAIL) {
                                        color = color.ChannelMax(c);
                                    }
                                }
                            }
                        }

                        buffer.SetPixel(new_x, y, color); // Turn pixel on
                        if (mirror) {
                            buffer.SetPixel(mirrorx, mirrory, color); // Turn pixel on
                        }
                    } else {
                        if (fadeType != FADE_NONE) {
                            xlColor c;
                            buffer.GetPixel(new_x, 0, c);
                            if (c != xlBLACK) {
                                if (buffer.allowAlpha) {
                                    int a = color.alpha;
                                    color = color.AlphaBlend(c);
                                    color.alpha = c.alpha > a ? c.alpha : a;
                                } else {
                                    // only blend new fade types for hsv types to allow for backward compatabilty
                                    // overcomes leading black on bounce effects overriding trailing brightness
                                    if (fadeType == FADE_MIDDLE || fadeType == FADE_FROM_TAIL || fadeType == FADE_HEAD_AND_TAIL) {
                                        color = color.ChannelMax(c);
                                    }
                                }
                            }
                        }
                        buffer.SetPixelColumn(new_x, color); // Turn pixel on
                        if (mirror) {
                            buffer.SetPixelColumn(buffer.BufferWi - new_x - 1, color); // Turn pixel on
                        }
                    }
                }
            }
        }
    }
}
