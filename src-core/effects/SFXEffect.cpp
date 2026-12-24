/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SFXEffect.h"

#include "../../include/sfx-16.xpm"
#include "../../include/sfx-24.xpm"
#include "../../include/sfx-32.xpm"
#include "../../include/sfx-48.xpm"
#include "../../include/sfx-64.xpm"

#include "UtilFunctions.h"
#include "media/AudioManager.h"
#include "models/Model.h"
#include "models/ModelGroup.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/RenderBuffer.h"
#include "render/SequenceElements.h"

#include <algorithm>
#include <map>
#include <array>
#include <atomic>
#include <cmath>
#include <set>

#include <spdlog/fmt/fmt.h>

namespace {
// An output this far up counts as running.
constexpr float kOn = 0.001f;
// What a pump idles at between jets too close together to stop for.
constexpr float kIdleLevel = 0.004f;

// How long a Flash On Hit takes to settle, and what it settles to.
constexpr float kFlashMs = 400.0f;
constexpr float kFlashSettled = 0.3f;
// Samples of the Shape curve.
constexpr int kShapeSamples = 201;

enum class Lights { PerHead, FollowLevel, FlashOnHit, Timeline, FollowPitch, Off };
Lights LightsFromName(const std::string& s) {
    if (s == "Follow Level") return Lights::FollowLevel;
    if (s == "Flash On Hit") return Lights::FlashOnHit;
    if (s == "Colour Timeline") return Lights::Timeline;
    if (s == "Follow Pitch") return Lights::FollowPitch;
    if (s == "Off") return Lights::Off;
    return Lights::PerHead;
}

struct HeadPlan {
    const Model* model = nullptr;
    int head = 0;
    SfxHeadInfo info;
    // The buffer pixel of each of the model's channels.
    std::vector<int> pixels;
    // Place in the pattern, -1 when the head sits this effect out.
    int pos = -1;
    int leadMs = 0;
    bool blocked = false;
    int instance = 0;
    // Leapfrog: the level at which this head's burst lands on the next head; 0: the effect's level.
    float leapLevel = 0.0f;
    std::vector<sfx::Run> runs;
    std::vector<sfx::Run> valveRuns;
    std::vector<sfx::Run> idleRuns;
};

// `member`: the member of the effect's own group this is under, -1 at the top.
void AddHeads(const Model* m, std::vector<SFXEffect::Head>& out, int& instance, int member, std::set<const Model*>& visiting) {
    if (m == nullptr || !m->IsActive()) {
        return;
    }
    if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
        const ModelGroup* g = dynamic_cast<const ModelGroup*>(m);
        if (g != nullptr && visiting.insert(g).second) {
            int at = 0;
            for (const auto& name : g->ModelNames()) {
                AddHeads(g->GetModel(name), out, instance, member < 0 ? at : member, visiting);
                ++at;
            }
            visiting.erase(g);
        }
        return;
    }
    const int n = m->GetSfxHeadCount();
    if (n <= 0) {
        return;
    }
    for (int h = 0; h < n; ++h) {
        out.push_back({ m, h, instance, std::max(0, member) });
    }
    ++instance;
}

// What takes a turn: numbers each head's, from 0 without gaps in the order they
// come.
std::vector<int> TurnUnits(const std::vector<SFXEffect::Head>& heads, const std::string& by) {
    std::vector<int> unit(heads.size());
    int count = 0;
    for (size_t i = 0; i < heads.size(); ++i) {
        const bool same = i > 0 && ((by == "Model" && heads[i].instance == heads[i - 1].instance) ||
                                    (by == "Group Member" && heads[i].member == heads[i - 1].member));
        count += same ? 0 : 1;
        unit[i] = count - 1;
    }
    return unit;
}
} // namespace

struct SFXPlan {
    sfx::Params params;
    std::vector<HeadPlan> heads;
    // The high level at each frame of the effect.
    std::vector<float> maxLevel;
    // Driven by the audio: the smoothed level at each frame, one row for
    // every head or (Spectrum) one per position. Empty: not driven.
    std::vector<std::vector<float>> audio;
    bool audioWanted = false;
    // Follow Pitch: where the strongest note sits in the note range, 0..1,
    // at each frame.
    std::vector<float> pitch;
    int count = 0;
    int frameMs = 50;
    Lights lights = Lights::PerHead;
    bool holdColour = false;
    // Starts the machines' limits dropped and runs they cut short, and the
    // first head it happened to.
    int skipped = 0;
    int cut = 0;
    const Model* limited = nullptr;
    int limitedHead = 0;
    // Heads that fire sitting out a random pattern.
    int blocked = 0;
    // Starts the pattern has sooner after the effect's start than a command
    // sent early can make them, and the longest such lead.
    int early = 0;
    int earlyMs = 0;
    // The first model whose lights pulse without going dark faster than its
    // flash-rate limit, and how fast.
    const Model* pulsed = nullptr;
    float pulsedHz = 0.0f;
    sfx::AimParams aim;
    // Flashes a second for heads with a strobe; 0: open.
    float strobeHz = 0.0f;
    bool strobeFollows = false;
    // The first model whose flash-rate limit holds the strobe back.
    const Model* strobeHeld = nullptr;
    float strobeHeldHz = 0.0f;

    [[nodiscard]] float Level(const HeadPlan& h, double tMs) const {
        if (h.pos < 0 || h.blocked || maxLevel.empty() || tMs < 0) {
            return 0.0f;
        }
        sfx::Params p = params;
        const size_t f = std::min((size_t)(tMs / frameMs), maxLevel.size() - 1);
        p.maxLevel = maxLevel[f];
        p.minLevel = std::min(p.minLevel, p.maxLevel);
        float l = sfx::LevelAt(p, h.pos, count, tMs);
        if (audioWanted) {
            const auto* row = audio.empty() ? nullptr : &audio[std::min((size_t)h.pos, audio.size() - 1)];
            l *= row == nullptr || row->empty() ? 0.0f : (*row)[std::min(f, row->size() - 1)];
        }
        return l > 0.0f && h.leapLevel > 0.0f ? h.leapLevel : l;
    }
    [[nodiscard]] bool Active(const HeadPlan& h, double tMs) const {
        const float l = Level(h, tMs);
        if (h.info.variable) {
            return l > kOn;
        }
        const size_t f = std::min((size_t)(std::max(0.0, tMs) / frameMs), maxLevel.size() - 1);
        return l > kOn && l >= 0.5f * (std::min(params.minLevel, maxLevel[f]) + maxLevel[f]);
    }
};

namespace {
class SFXRenderCache : public EffectRenderCache {
public:
    SFXPlan plan;
};
} // namespace

SFXEffect::SFXEffect(int id) :
    RenderableEffect(id, "SFX", sfx_16, sfx_24, sfx_32, sfx_48, sfx_64) {
}

SFXEffect::~SFXEffect() {
}

std::vector<SFXEffect::Head> SFXEffect::GatherHeads(const Model* model) {
    std::vector<Head> heads;
    int instance = 0;
    std::set<const Model*> visiting;
    AddHeads(model, heads, instance, -1, visiting);
    return heads;
}

std::list<std::string> SFXEffect::CheckEffectSettings(const SettingsMap& settings, AudioManager* media, Model* model, Effect* eff, bool renderCache) {
    std::list<std::string> res = RenderableEffect::CheckEffectSettings(settings, media, model, eff, renderCache);
    if (model != nullptr && GatherHeads(model).empty()) {
        res.push_back(fmt::format("    WARN: SFX effect on a model with no special-effect heads (fountain, flame, cold spark, CO2, smoke, snow, bubble, servo, skull or light bar models, or a group of them). It does nothing. Model '{}', Start {}", model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
    }
    SequenceElements* se = eff->GetParentEffectLayer()->GetParentElement()->GetSequenceElements();
    if (model != nullptr && se != nullptr) {
        SettingsMap stripped;
        eff->CopySettingsMap(stripped, true);
        SFXPlan plan;
        BuildPlan(plan, eff, stripped, model, media, std::max(1, se->GetFrameMS()), false);
        if (plan.skipped > 0 || plan.cut > 0) {
            const std::string where = plan.limited == nullptr ? std::string() : plan.limitedHead < 0 ? fmt::format(" First on '{}', every head at once.", plan.limited->GetFullName()) : fmt::format(" First on '{}' head {}.", plan.limited->GetFullName(), plan.limitedHead + 1);
            res.push_back(fmt::format("    WARN: SFX effect asks for more than the machines' limits allow, so {} starts are dropped and {} runs cut short.{} Model '{}', Start {}", plan.skipped, plan.cut, where, model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
        }
        if (plan.strobeHeld != nullptr) {
            res.push_back(fmt::format("    WARN: SFX effect asks for a strobe of {} flashes a second, more than the {} that '{}' allows, so it is held to that. Model '{}', Start {}", (int)plan.strobeHz, (int)plan.strobeHeldHz, plan.strobeHeld->GetFullName(), model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
        }
        if (plan.params.pattern == sfx::Pattern::Cross && !plan.heads.empty() &&
            std::none_of(plan.heads.begin(), plan.heads.end(), [](const HeadPlan& h) { return h.info.hasPan || h.info.hasTilt; })) {
            res.push_back(fmt::format("    WARN: SFX effect's Cross pattern leans the heads at each other, but none of them has a pan or tilt channel, so nothing crosses unless they are aimed that way already. Model '{}', Start {}", model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
        }
        if (plan.params.marksWanted && plan.params.marks.empty() &&
            sfx::TakesTurns(plan.params)) {
            res.push_back(fmt::format("    WARN: SFX effect fires on timing marks or on beats found in the audio, and there are none inside it, so nothing fires. Model '{}', Start {}", model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
        }
        if (plan.early > 0) {
            res.push_back(fmt::format("    WARN: SFX effect sends its commands early so the heads hit on time, and {} starts come sooner after the effect's start than the heads can answer (up to {} ms), so they are not made. Start the effect that much sooner, or turn off Hit On Time. Model '{}', Start {}", plan.early, plan.earlyMs, model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
        }
        if (plan.pulsed != nullptr) {
            res.push_back(fmt::format("    WARN: SFX effect swings the lights of '{}' about {:.0f} times a second without going dark, more than the flashes a second the model allows. The limit only holds lights that go dark between flashes. Lower Cycles or raise Low Level's swing. Model '{}', Start {}", plan.pulsed->GetFullName(), plan.pulsedHz, model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
        }
        if (plan.blocked > 0) {
            res.push_back(fmt::format("    WARN: SFX effect uses a random pattern, so {} heads that fire sit it out. Turn on Random Patterns May Fire to let them. Model '{}', Start {}", plan.blocked, model->GetFullName(), FORMATTIME(eff->GetStartTimeMS())));
        }
    }
    if (settings.Get("E_CHOICE_SFX_Audio", "Off") != "Off" && media == nullptr) {
        res.push_back(fmt::format("    WARN: SFX effect is driven by the audio but the sequence has none. It does nothing. Model '{}', Start {}", model != nullptr ? model->GetFullName() : std::string(), FORMATTIME(eff->GetStartTimeMS())));
    } else if (settings.Get("E_CHOICE_SFX_Lights", "Per Head") == "Follow Pitch" && media == nullptr) {
        res.push_back(fmt::format("    WARN: SFX effect's lights follow the pitch of the audio but the sequence has none, so they stay on the first colour. Model '{}', Start {}", model != nullptr ? model->GetFullName() : std::string(), FORMATTIME(eff->GetStartTimeMS())));
    }
    if (settings.GetBool("E_CHECKBOX_SFX_MarkHold", false) && settings.Get("E_CHOICE_SFX_TimingTrack", "").empty()) {
        res.push_back(fmt::format("    WARN: SFX effect holds each shot for its timing mark's length but has no timing track, so shots use the Shot Length. Model '{}', Start {}", model != nullptr ? model->GetFullName() : std::string(), FORMATTIME(eff->GetStartTimeMS())));
    }
    const std::string track = settings.Get("E_CHOICE_SFX_TimingTrack", "");
    if (!track.empty()) {
        if (se == nullptr || GetTiming(track, se) == nullptr) {
            res.push_back(fmt::format("    ERR: SFX effect uses timing track '{}' which does not exist. Model '{}', Start {}", track, model != nullptr ? model->GetFullName() : std::string(), FORMATTIME(eff->GetStartTimeMS())));
        }
    }
    return res;
}

std::vector<std::pair<int, int>> SFXEffect::GetTimingCues(Effect* effect, Model* model, AudioManager* media, int frameMs) {
    std::vector<std::pair<int, int>> cues;
    if (effect == nullptr || model == nullptr) {
        return cues;
    }
    SettingsMap stripped;
    effect->CopySettingsMap(stripped, true);
    SFXPlan plan;
    BuildPlan(plan, effect, stripped, model, media, std::max(1, frameMs), false);
    const bool fire = std::any_of(plan.heads.begin(), plan.heads.end(), [](const HeadPlan& h) { return h.info.fire && h.pos >= 0 && !h.blocked; });
    const int start = effect->GetStartTimeMS();
    const int end = effect->GetEndTimeMS();
    for (const auto& h : plan.heads) {
        if (h.pos < 0 || (fire && !h.info.fire)) {
            continue;
        }
        for (const auto& r : h.runs) {
            const int a = std::min(end, start + r.startMs + h.leadMs);
            const int b = std::min(end, start + r.endMs + h.leadMs);
            if (b > a) {
                cues.emplace_back(a, b);
            }
        }
    }
    std::sort(cues.begin(), cues.end());
    std::vector<std::pair<int, int>> merged;
    for (const auto& c : cues) {
        // Two heads' turns that only touch stay two cues.
        if (!merged.empty() && c.first < merged.back().second) {
            merged.back().second = std::max(merged.back().second, c.second);
        } else {
            merged.push_back(c);
        }
    }
    return merged;
}

void SFXEffect::RenameTimingTrack(std::string oldname, std::string newname, Effect* effect) {
    if (effect->GetSettings().Get("E_CHOICE_SFX_TimingTrack", "") == oldname) {
        effect->GetSettings()["E_CHOICE_SFX_TimingTrack"] = newname;
    }
}

namespace {
std::atomic<int> planBuilds{ 0 };
} // namespace

int SFXEffect::PlanBuildCount() {
    return planBuilds.load();
}

void SFXEffect::BuildPlan(SFXPlan& out, Effect* effect, const SettingsMap& settings, const Model* model, AudioManager* media, int frameMs, bool forRender) {
    SFXPlan* cache = &out;
    const int startMs = effect->GetStartTimeMS();
    const int durationMs = std::max(frameMs, effect->GetEndTimeMS() - startMs);
    out = SFXPlan();
    cache->heads.clear();
    cache->frameMs = frameMs;
    cache->lights = LightsFromName(settings.Get("CHOICE_SFX_Lights", "Per Head"));
    const std::string between = settings.Get("CHOICE_SFX_BetweenTurns", "Off");
    cache->holdColour = between == "Hold Colour" || between == "Hold Both";
    cache->strobeHz = (float)std::clamp(settings.GetInt("SLIDER_SFX_Strobe", 0), 0, 30);
    cache->strobeFollows = settings.GetBool("CHECKBOX_SFX_StrobeFollows", false);
    cache->aim.aim = sfx::AimFromName(settings.Get("CHOICE_SFX_Aim", "Fixed"));
    cache->aim.cycles = std::max(0.1f, settings.GetFloat("TEXTCTRL_SFX_AimCycles", 1.0f));
    cache->aim.range = std::clamp(settings.GetInt("SLIDER_SFX_AimRange", 50), 0, 100) / 100.0f;
    cache->aim.durationMs = durationMs;
    if (settings.Get("CHOICE_SFX_Pattern", "Steady") == "Cross") {
        cache->aim.crossLean = std::clamp(settings.GetInt("SLIDER_SFX_CrossLean", 50), 0, 100) / 100.0f;
    }

    sfx::Params& p = cache->params;
    p = sfx::Params();
    p.pattern = sfx::PatternFromName(settings.Get("CHOICE_SFX_Pattern", "Steady"));
    p.direction = sfx::DirectionFromName(settings.Get("CHOICE_SFX_Direction", "Forward"));
    p.minLevel = std::clamp(settings.GetInt("SLIDER_SFX_MinLevel", 0), 0, 100) / 100.0f;
    p.cycles = std::max(0.1f, settings.GetFloat("TEXTCTRL_SFX_Cycles", 1.0f));
    p.waves = std::max(0.1f, settings.GetFloat("TEXTCTRL_SFX_Waves", 1.0f));
    p.overlap = std::clamp(settings.GetInt("SLIDER_SFX_Overlap", 0), 0, 95) / 100.0f;
    p.shotOrder = sfx::ShotOrderFromName(settings.Get("CHOICE_SFX_ShotOrder", "All"));
    p.shotMs = std::max(frameMs, settings.GetInt("SLIDER_SFX_ShotMs", 300));
    p.durationMs = durationMs;
    p.holdLevel = between == "Hold Level" || between == "Hold Both";
    if (p.pattern == sfx::Pattern::Shape) {
        p.shapeInTurn = settings.Get("CHOICE_SFX_ShapeMode", "In Turn") != "Together";
        p.shape.resize(kShapeSamples);
        for (int i = 0; i < kShapeSamples; ++i) {
            p.shape[i] = std::clamp(GetValueCurveInt("SFX_Shape", 100, settings, (float)i / (float)(kShapeSamples - 1), 0, 100, effect->GetStartTimeMS(), effect->GetEndTimeMS()), 0, 100) / 100.0f;
        }
    }
    p.seed = (uint32_t)startMs * 2654435761u;

    const int frames = std::max(1, durationMs / frameMs);
    cache->maxLevel.resize(frames);
    for (int f = 0; f < frames; ++f) {
        const float offset = frames > 1 ? (float)f / (float)(frames - 1) : 0.0f;
        cache->maxLevel[f] = std::clamp(GetValueCurveInt("SFX_MaxLevel", 100, settings, offset, 0, 100, effect->GetStartTimeMS(), effect->GetEndTimeMS()), 0, 100) / 100.0f;
    }

    const std::string track = settings.Get("CHOICE_SFX_TimingTrack", "");
    p.marksWanted = !track.empty() || settings.Get("CHOICE_SFX_Audio", "Off") == "Onsets";
    if (!track.empty()) {
        Element* row = effect->GetParentEffectLayer()->GetParentElement();
        SequenceElements* se = row->GetSequenceElements();
        if (se != nullptr) {
            if (forRender) {
                se->AddRenderDependency(track, row->GetModelName());
            }
            EffectLayer* marks = GetTiming(track, se);
            if (marks != nullptr) {
                std::unique_lock<std::recursive_mutex> lock(marks->GetLock());
                const bool hold = settings.GetBool("CHECKBOX_SFX_MarkHold", false);
                std::vector<std::pair<int, int>> found;
                for (int j = 0; j < marks->GetEffectCount(); ++j) {
                    const Effect* m = marks->GetEffect(j);
                    const int at = m->GetStartTimeMS() - startMs;
                    if (at >= 0 && at < durationMs) {
                        found.emplace_back(at, m->GetEndTimeMS() - m->GetStartTimeMS());
                    }
                }
                std::sort(found.begin(), found.end());
                for (const auto& [at, len] : found) {
                    p.marks.push_back(at);
                    if (hold) {
                        p.markLens.push_back(len);
                        p.longestMarkLen = std::max(p.longestMarkLen, len);
                    }
                }
            }
        }
    }

    const std::vector<Head> heads = GatherHeads(model);
    const std::vector<int> unit = TurnUnits(heads, settings.Get("CHOICE_SFX_TurnsBy", "Head"));
    // Each is where the middle of its heads is.
    std::vector<std::array<float, 3>> where(unit.empty() ? 0 : (size_t)unit.back() + 1);
    std::vector<int> headsIn(where.size());
    for (const int u : unit) {
        ++headsIn[(size_t)u];
    }
    for (size_t i = 0; i < heads.size(); ++i) {
        const SfxHeadInfo info = heads[i].model->GetSfxHeadInfo(heads[i].head);
        auto& at = where[(size_t)unit[i]];
        const float share = (float)headsIn[(size_t)unit[i]];
        at[0] += info.x / share;
        at[1] += info.y / share;
        at[2] += info.z / share;
    }
    const std::vector<int> place = sfx::OrderPlaces(where, sfx::HeadOrderFromName(settings.Get("CHOICE_SFX_Order", "Group Order")),
                                                    settings.GetBool("CHECKBOX_SFX_LevelTogether", false));
    // Heads sharing a place are chosen, counted and take their turns as one.
    const int places = place.empty() ? 0 : *std::max_element(place.begin(), place.end()) + 1;
    const std::vector<int> chosen = sfx::SelectPositions(places,
                                                         sfx::NozzlesFromName(settings.Get("CHOICE_SFX_Heads", "All")),
                                                         settings.GetInt("SPINCTRL_SFX_HeadsNth", 2),
                                                         settings.GetInt("SPINCTRL_SFX_HeadsFirst", 1),
                                                         settings.GetInt("SPINCTRL_SFX_HeadsLast", 0));
    cache->count = (int)chosen.size();
    p.startAt = cache->count > 0 ? std::clamp(settings.GetInt("SPINCTRL_SFX_StartAt", 1) - 1, 0, cache->count - 1) : 0;
    if (p.direction == sfx::Direction::Reverse && cache->count > 0) {
        // Counted from the end the pattern sets off from.
        p.startAt = cache->count - 1 - p.startAt;
    }
    const bool hitOnTime = settings.GetBool("CHECKBOX_SFX_HitOnTime", true);
    const bool randomFire = settings.GetBool("CHECKBOX_SFX_RandomFire", false);
    const bool random = p.pattern == sfx::Pattern::Dance || (p.pattern == sfx::Pattern::Shot && p.shotOrder == sfx::ShotOrder::Random);

    for (size_t i = 0; i < heads.size(); ++i) {
        const Head& h = heads[i];
        HeadPlan plan;
        plan.model = h.model;
        plan.head = h.head;
        plan.info = h.model->GetSfxHeadInfo(h.head);
        plan.instance = h.instance;
        const auto it = std::find(chosen.begin(), chosen.end(), place[(size_t)unit[i]]);
        plan.pos = it == chosen.end() ? -1 : (int)(it - chosen.begin());
        plan.leadMs = hitOnTime ? std::max(0, plan.info.leadMs) : 0;
        // A machine that fires takes a random pattern only when asked.
        plan.blocked = plan.info.fire && random && !randomFire;
        cache->blocked += plan.blocked && plan.pos >= 0 ? 1 : 0;
        if (plan.pos >= 0 && plan.info.hasStrobe && plan.info.strobeMaxHz > 0.0f && cache->strobeHz > plan.info.strobeMaxHz && cache->strobeHeld == nullptr) {
            cache->strobeHeld = plan.model;
            cache->strobeHeldHz = plan.info.strobeMaxHz;
        }
        cache->heads.push_back(std::move(plan));
    }
    const std::string drive = settings.Get("CHOICE_SFX_Audio", "Off");
    int noteLow = std::clamp(settings.GetInt("SLIDER_SFX_NoteLow", 48), 0, 127);
    int noteHigh = std::clamp(settings.GetInt("SLIDER_SFX_NoteHigh", 84), 0, 127);
    if (noteHigh < noteLow) {
        std::swap(noteLow, noteHigh);
    }
    if (cache->lights == Lights::FollowPitch && media != nullptr) {
        std::vector<int> note((size_t)frames, -1);
        float loudest = 0.0f;
        std::vector<float> level((size_t)frames, 0.0f);
        for (int f = 0; f < frames; ++f) {
            const FrameData* fd = media->GetFrameData(startMs / frameMs + f, "");
            if (fd == nullptr) {
                continue;
            }
            for (int n = noteLow; n <= noteHigh && n < (int)fd->vu.size(); ++n) {
                if (fd->vu[(size_t)n] > level[(size_t)f]) {
                    level[(size_t)f] = fd->vu[(size_t)n];
                    note[(size_t)f] = n;
                }
            }
            loudest = std::max(loudest, level[(size_t)f]);
        }
        // A frame with next to nothing in the range has no note.
        for (int f = 0; f < frames; ++f) {
            if (level[(size_t)f] < 0.15f * loudest) {
                note[(size_t)f] = -1;
            }
        }
        cache->pitch = sfx::PitchTrack(note, noteLow, noteHigh, frameMs);
    }
    if (drive != "Off") {
        // Sampled at the time a level is asked for, which is already ahead
        // of the output by the head's delay, so the water peaks on the beat.
        const float gain = std::clamp(settings.GetInt("SLIDER_SFX_AudioGain", 100), 0, 400) / 100.0f;
        const int rise = std::max(0, settings.GetInt("SLIDER_SFX_AudioRise", 0));
        const int fall = std::max(0, settings.GetInt("SLIDER_SFX_AudioFall", 300));
        const int first = startMs / frameMs;
        // Bands of the spectrum, which has one value per MIDI note.
        constexpr int kLowTop = 59;   // below about 250 Hz
        constexpr int kMidTop = 95;   // below about 2 kHz
        constexpr int kSpanLow = 24;  // the notes a Spectrum is spread over
        constexpr int kSpanHigh = 107;
        // Notes only where the spectrum peaks, for the drives that tell notes apart
        const bool peaksOnly = drive == "Notes" || drive == "Strongest Note";
        auto band = [&](int lo, int hi) {
            std::vector<float> v((size_t)frames, 0.0f);
            for (int f = 0; f < frames && media != nullptr; ++f) {
                const FrameData* fd = media->GetFrameData(first + f, "");
                if (fd == nullptr) {
                    continue;
                }
                if (lo < 0) {
                    v[(size_t)f] = fd->max;
                    continue;
                }
                const std::vector<float> peaks = peaksOnly ? sfx::SpectrumPeaks(fd->vu) : std::vector<float>();
                const std::vector<float>& vu = peaksOnly ? peaks : fd->vu;
                for (int n = lo; n <= hi && n < (int)vu.size(); ++n) {
                    v[(size_t)f] = std::max(v[(size_t)f], vu[(size_t)n]);
                }
            }
            return v;
        };
        if (drive == "Onsets") {
            // Beats stand in for a timing track: where a part of the spectrum
            // gains energy from one frame to the next. Music that is loud
            // throughout still has those, where its overall level is flat.
            if (p.marks.empty()) {
                // Compared in a few broad bands: single notes of the analysis
                // jitter from frame to frame even in a steady sound.
                constexpr int kBands = 6;
                std::vector<float> flux((size_t)frames, 0.0f);
                std::array<float, kBands> last{};
                bool any = false;
                for (int f = 0; f < frames && media != nullptr; ++f) {
                    const FrameData* fd = media->GetFrameData(first + f, "");
                    if (fd == nullptr || fd->vu.empty()) {
                        continue;
                    }
                    std::array<float, kBands> now{};
                    for (int n = kSpanLow; n <= kSpanHigh && n < (int)fd->vu.size(); ++n) {
                        now[(size_t)((n - kSpanLow) * kBands / (kSpanHigh + 1 - kSpanLow))] += fd->vu[(size_t)n];
                    }
                    for (int k = 0; any && k < kBands; ++k) {
                        flux[(size_t)f] += std::max(0.0f, now[(size_t)k] - last[(size_t)k]);
                    }
                    last = now;
                    any = true;
                }
                // A quarter of the largest as well: with only a few beats in
                // the effect the percentile is the noise between them.
                const float top = std::max(sfx::Percentile(flux, 0.98f), 0.25f * *std::max_element(flux.begin(), flux.end()));
                if (top > 1e-4f) {
                    for (auto& v : flux) {
                        v = std::min(1.0f, v / top);
                    }
                    p.marks = sfx::FindOnsets(flux, frameMs, std::clamp(settings.GetInt("SLIDER_SFX_AudioSensitivity", 50), 0, 100) / 100.0f);
                }
            }
        } else {
            cache->audioWanted = true;
            if (drive == "Notes" || drive == "Strongest Note") {
                // The note range across the positions, low notes first.
                const int n = std::max(1, cache->count);
                const int span = noteHigh + 1 - noteLow;
                std::vector<std::vector<float>> rows;
                for (int k = 0; k < n; ++k) {
                    const int lo = noteLow + span * k / n;
                    const int hi = noteLow + span * (k + 1) / n - 1;
                    rows.push_back(band(lo, std::max(lo, hi)));
                }
                for (const auto& row : sfx::NoteRows(rows, drive == "Strongest Note")) {
                    cache->audio.push_back(sfx::SmoothLevels(row, frameMs, gain, rise, fall));
                }
            } else if (drive == "Spectrum") {
                const int n = std::max(1, cache->count);
                std::vector<std::vector<float>> rows;
                std::vector<float> all;
                for (int k = 0; k < n; ++k) {
                    const int lo = kSpanLow + (kSpanHigh + 1 - kSpanLow) * k / n;
                    const int hi = kSpanLow + (kSpanHigh + 1 - kSpanLow) * (k + 1) / n - 1;
                    rows.push_back(band(lo, std::max(lo, hi)));
                    all.insert(all.end(), rows.back().begin(), rows.back().end());
                }
                // Each band over its own range, so the weaker high notes
                // still move their heads, but a band holding only a trace is
                // not spread over the whole range.
                const float floorHi = 0.25f * sfx::Percentile(all, 0.98f);
                for (const auto& row : rows) {
                    cache->audio.push_back(sfx::SmoothLevels(sfx::StretchLevels(row, floorHi), frameMs, gain, rise, fall));
                }
            } else {
                const std::vector<float> raw = drive == "Low" ? band(0, kLowTop) : drive == "Mid" ? band(kLowTop + 1, kMidTop) : drive == "High" ? band(kMidTop + 1, 127) : drive == "Note Range" ? band(noteLow, noteHigh) : band(-1, -1);
                cache->audio.push_back(sfx::SmoothLevels(sfx::StretchLevels(raw), frameMs, gain, rise, fall));
            }
        }
    }
    if (p.pattern == sfx::Pattern::Leapfrog) {
        // A burst lands as the next head's sets off: the heads' time in the
        // air, which goes with the square root of the height.
        int64_t flight = 0;
        int flying = 0;
        if (settings.GetBool("CHECKBOX_SFX_LeapLand", true)) {
            // Each head at the height that lands its burst on its neighbour
            // in the same model.
            for (auto& h : cache->heads) {
                const HeadPlan* next = nullptr;
                auto apart = [&h](const HeadPlan& o) { return std::hypot(o.info.mx - h.info.mx, o.info.mz - h.info.mz); };
                for (const int want : { h.pos + 1, h.pos - 1 }) {
                    if (next != nullptr) {
                        break;
                    }
                    for (const auto& o : cache->heads) {
                        // A head sitting out has no place, so -1 is no neighbour.
                        // Of several sharing the place, the nearest.
                        if (h.pos >= 0 && want >= 0 && o.pos == want && o.model == h.model && o.instance == h.instance &&
                            (next == nullptr || apart(o) < apart(*next))) {
                            next = &o;
                        }
                    }
                }
                if (next == nullptr) {
                    continue;
                }
                int ms = 0;
                const float level = h.model->GetSfxLevelForReach(h.head, apart(*next), ms);
                if (level > 0.0f) {
                    h.leapLevel = level;
                    flight += ms;
                    ++flying;
                }
            }
        }
        if (flying > 0) {
            p.stepMs = std::max(frameMs, (int)std::lround((double)flight / flying));
        } else {
            for (const auto& h : cache->heads) {
                if (h.pos >= 0 && h.info.flightMs > 0) {
                    flight += h.info.flightMs;
                    ++flying;
                }
            }
            p.stepMs = flying > 0 ? std::max(frameMs, (int)std::lround((double)flight / flying * std::sqrt(std::max(0.0f, cache->maxLevel.front())))) : 0;
        }
    }
    for (auto& h : cache->heads) {
        if (h.pos < 0) {
            continue;
        }
        const auto asked = sfx::FindRuns(durationMs, frameMs, [&](int t) { return cache->Active(h, t + h.leadMs); });
        if (h.leadMs > 0) {
            // What the pattern has over before a command sent at the
            // effect's start could be there.
            const int lead = std::min(h.leadMs, durationMs);
            for (const auto& r : sfx::FindRuns(lead, frameMs, [&](int t) { return cache->Active(h, t); })) {
                if (r.endMs < lead) {
                    ++cache->early;
                    cache->earlyMs = std::max(cache->earlyMs, h.leadMs);
                }
            }
        }
        if (h.info.lightOutput && h.info.output.minCycleMs > 0 && cache->pulsed == nullptr) {
            // A light that swings without going dark is one run, which the
            // limit between starts does not hold; find how fast it swings.
            float lo = 1.0f;
            float hi = 0.0f;
            for (int t = 0; t < durationMs; t += frameMs) {
                const float l = cache->Level(h, t);
                lo = std::min(lo, l);
                hi = std::max(hi, l);
            }
            const float mid = (lo + hi) / 2.0f;
            int lastUp = -1;
            int fastest = 0;
            bool above = false;
            bool dark = true;
            for (int t = 0; hi - lo >= 0.25f && t < durationMs; t += frameMs) {
                const float l = cache->Level(h, t);
                dark = dark || l <= kOn;
                if (l > mid && !above) {
                    if (lastUp >= 0 && !dark && (fastest == 0 || t - lastUp < fastest)) {
                        fastest = t - lastUp;
                    }
                    lastUp = t;
                    dark = false;
                }
                above = l > mid;
            }
            if (fastest > 0 && fastest < h.info.output.minCycleMs) {
                cache->pulsed = h.model;
                cache->pulsedHz = 1000.0f / (float)fastest;
            }
        }
        int skipped = 0;
        int cut = 0;
        h.runs = sfx::FitRuns(asked, h.info.output, durationMs, &skipped, &cut);
        if ((skipped > 0 || cut > 0) && cache->limited == nullptr) {
            cache->limited = h.model;
            cache->limitedHead = h.head;
        }
        cache->skipped += skipped;
        cache->cut += cut;
    }

    // A machine with a limit on every head running at once: when the
    // pattern has them all on for longer, they all stop there.
    for (size_t i = 0; i < cache->heads.size();) {
        size_t j = i;
        while (j < cache->heads.size() && cache->heads[j].model == cache->heads[i].model && cache->heads[j].instance == cache->heads[i].instance) {
            ++j;
        }
        const int limit = cache->heads[i].info.allOnMaxMs;
        bool every = limit > 0 && j - i >= 2 && (int)(j - i) == cache->heads[i].model->GetSfxHeadCount();
        for (size_t k = i; k < j && every; ++k) {
            every = cache->heads[k].pos >= 0;
        }
        if (every) {
            const auto together = sfx::FindRuns(durationMs, frameMs, [&](int t) {
                for (size_t k = i; k < j; ++k) {
                    if (!sfx::InRuns(cache->heads[k].runs, t)) {
                        return false;
                    }
                }
                return true;
            });
            for (const auto& all : together) {
                if (all.endMs - all.startMs <= limit) {
                    continue;
                }
                const int stop = all.startMs + limit;
                for (size_t k = i; k < j; ++k) {
                    auto& h = cache->heads[k];
                    // A cut like the head's own: it rests after it (as long
                    // as the run had gone, when no rest is set), and the
                    // head's other limits still hold.
                    int ranFrom = -1;
                    for (auto& r : h.runs) {
                        if (r.startMs <= stop && r.endMs > stop) {
                            ranFrom = r.startMs;
                            r.endMs = stop;
                        }
                    }
                    if (ranFrom < 0) {
                        continue;
                    }
                    const int until = stop + (h.info.output.restMs > 0 ? h.info.output.restMs : stop - ranFrom);
                    std::vector<sfx::Run> kept;
                    for (sfx::Run r : h.runs) {
                        if (r.startMs >= stop && r.startMs < until) {
                            if (r.endMs <= until) {
                                ++cache->skipped;
                                continue;
                            }
                            r.startMs = until;
                        }
                        kept.push_back(r);
                    }
                    h.runs = sfx::FitRuns(kept, h.info.output, durationMs);
                }
                ++cache->cut;
                if (cache->limited == nullptr) {
                    cache->limited = cache->heads[i].model;
                    cache->limitedHead = -1;
                }
            }
        }
        i = j;
    }
    for (auto& h : cache->heads) {
        if (h.pos < 0) {
            continue;
        }
        if (h.info.hasValve) {
            h.valveRuns = sfx::FitRuns(h.runs, h.info.valve, durationMs);
        } else if (h.info.minRestartMs > 0 && !h.info.fire && h.info.variable) {
            for (size_t r = 1; r < h.runs.size(); ++r) {
                if (h.runs[r].startMs - h.runs[r - 1].endMs < h.info.minRestartMs) {
                    h.idleRuns.push_back({ h.runs[r - 1].endMs, h.runs[r].startMs });
                }
            }
        }
    }
}

void SFXEffect::Render(Effect* effect, const SettingsMap& settings, RenderBuffer& buffer) {
    const Model* model = buffer.GetModel();
    if (model == nullptr) {
        return;
    }
    const int frameMs = std::max(1, buffer.frameTimeInMs);
    const int startMs = effect->GetStartTimeMS();

    SFXRenderCache* rc = static_cast<SFXRenderCache*>(buffer.infoCache[id]);
    if (rc == nullptr || buffer.needToInit) {
        buffer.needToInit = false;
        if (rc == nullptr) {
            rc = new SFXRenderCache();
            buffer.infoCache[id] = rc;
        }
        ++planBuilds;
        BuildPlan(rc->plan, effect, settings, model, buffer.GetMedia(), frameMs, true);
        // Where each model's channels landed in the buffer, by channel
        // (-1: not in it). A model's nodes come together, each model's after
        // the last one's; in a group a model there twice running gives its
        // nodes twice, so its second copy starts after as many nodes as the
        // model gives a group.
        std::vector<std::vector<int>> pixels;
        const bool grouped = model->GetDisplayAs() == DisplayAsType::ModelGroup;
        std::map<const Model*, size_t> gives;
        const Model* last = nullptr;
        size_t taken = 0;
        for (const auto& node : buffer.GetNodes()) {
            const Model* nm = node->model;
            if (node->Coords.empty()) {
                continue;
            }
            if (nm == nullptr || nm->GetSfxHeadCount() <= 0) {
                last = nullptr;
                continue;
            }
            if (grouped && !gives.contains(nm)) {
                std::vector<NodeBaseClassPtr> own;
                int w = 0;
                int ht = 0;
                nm->InitGroupMemberNodes(Model::SFX_CHANNELS_BUFFER_STYLE, "2D", "None", own, w, ht, 0);
                gives[nm] = std::max<size_t>(1, own.size());
            }
            if (nm != last || (grouped && taken >= gives[nm])) {
                pixels.emplace_back(nm->GetChanCount(), -1);
                last = nm;
                taken = 0;
            }
            ++taken;
            const int64_t ch = (int64_t)node->ActChan - (int64_t)nm->GetFirstChannel();
            if (ch >= 0 && ch < (int64_t)nm->GetChanCount() && pixels.back()[(size_t)ch] < 0) {
                pixels.back()[(size_t)ch] = node->Coords[0].bufX;
            }
        }

        for (auto& h : rc->plan.heads) {
            if (h.instance < (int)pixels.size()) {
                h.pixels = pixels[h.instance];
            }
        }
    }
    SFXPlan* cache = &rc->plan;

    const int t = buffer.curPeriod * frameMs - startMs;
    if (t < 0) {
        return;
    }
    const HeadPlan* bar = nullptr;
    float barLevel = 0.0f;
    float allLevel = 0.0f;
    xlColor barColour = xlWHITE;
    xlColor allColour = xlWHITE;
    // The level (and valve) a head is sent now.
    auto commandLevel = [&](const HeadPlan& h, SfxHeadCommand& cmd) {
        if (sfx::InRuns(h.runs, t)) {
            cmd.level = h.info.variable ? std::max(kOn, cache->Level(h, t + h.leadMs)) : 1.0f;
            cmd.valve = !h.info.hasValve || sfx::InRuns(h.valveRuns, t);
            if (h.info.hasValve && !cmd.valve && h.info.fire) {
                cmd.level = 0.0f;
            }
        } else if (sfx::InRuns(h.idleRuns, t)) {
            cmd.level = kIdleLevel;
        }
    };
    // Flashes a second asked of a head now.
    auto strobeOf = [&](const HeadPlan& h, float level) {
        if (!h.info.hasStrobe || cache->strobeHz <= 0.0f || level <= 0.0f) {
            return 0.0f;
        }
        // Following the level, the flashes speed up as it rises.
        return cache->strobeFollows ? std::max(1.0f, cache->strobeHz * level) : cache->strobeHz;
    };
    // A strobe the heads of a model share takes the fastest any is asked.
    std::map<std::pair<const Model*, int>, float> sharedStrobe;
    for (const auto& h : cache->heads) {
        if (h.pos >= 0 && h.info.hasStrobe && cache->strobeHz > 0.0f) {
            SfxHeadCommand now;
            commandLevel(h, now);
            float& hz = sharedStrobe[{ h.model, h.instance }];
            hz = std::max(hz, strobeOf(h, now.level));
        }
    }
    for (const auto& h : cache->heads) {
        if (h.pos < 0) {
            continue;
        }
        SfxHeadCommand cmd;
        // A head that fires and sits the pattern out is not armed either.
        cmd.armed = !h.blocked;
        commandLevel(h, cmd);
        if (h.info.hasLights && cache->lights != Lights::Off) {
            cmd.lights = true;
            // The lights follow the water, not the command sent ahead of it,
            // and go dark with the jet so they never light an empty basin.
            const size_t f = std::min((size_t)(t / frameMs), cache->maxLevel.size() - 1);
            const float top = std::max(cache->maxLevel[f], kOn);
            const float level = cache->Level(h, t);
            const float part = std::clamp(level / top, 0.0f, 1.0f);
            const sfx::Turn turn = sfx::TurnAt(cache->params, h.pos, cache->count, t);
            const bool held = cache->holdColour && !turn.in && turn.had;
            const bool lit = level > kOn && sfx::InRuns(h.runs, t - h.leadMs);
            float where = cache->count > 1 ? (float)h.pos / (float)(cache->count - 1) : 0.0f;
            float bright = lit ? std::sqrt(part) : 0.0f;
            switch (cache->lights) {
            case Lights::FollowLevel:
                // From the first colour at a low jet to the last at the top.
                where = part;
                bright = lit ? 1.0f : 0.0f;
                break;
            case Lights::FlashOnHit: {
                float since = kFlashMs;
                for (const auto& r : h.runs) {
                    const int hit = r.startMs + h.leadMs;
                    if (hit <= t) {
                        since = (float)(t - hit);
                    }
                }
                bright = lit ? std::max(kFlashSettled, 1.0f - since / kFlashMs) : 0.0f;
                break;
            }
            case Lights::Timeline:
                where = held ? 1.0f : turn.progress;
                bright = lit ? 1.0f : 0.0f;
                break;
            case Lights::FollowPitch:
                // Low notes the first colour, high notes the last.
                where = cache->pitch.empty() ? 0.0f : cache->pitch[std::min(f, cache->pitch.size() - 1)];
                bright = lit ? 1.0f : 0.0f;
                break;
            default:
                break;
            }
            if (h.info.lightOutput) {
                // The model dims the colour to the level itself.
                bright = 1.0f;
            }
            if (held) {
                bright = 1.0f;
                if (cache->lights == Lights::FollowLevel) {
                    where = cache->params.shape.empty() ? 0.0f : cache->params.shape.back();
                }
            }
            xlColor c = xlWHITE;
            if (buffer.GetColorCount() > 0) {
                buffer.GetMultiColorBlend(where, false, c);
            }
            cmd.color = xlColor((uint8_t)std::lround(c.red * bright), (uint8_t)std::lround(c.green * bright), (uint8_t)std::lround(c.blue * bright));
        }
        cmd.strobeHz = strobeOf(h, cmd.level);
        if (const auto shared = sharedStrobe.find({ h.model, h.instance }); shared != sharedStrobe.end()) {
            cmd.sharedStrobeHz = shared->second;
        }
        if (h.info.hasPan || h.info.hasTilt) {
            const sfx::AimAtResult aim = sfx::AimAt(cache->aim, h.pos, cache->count, t, h.info.hasPan, h.info.hasTilt);
            cmd.aimed = cache->aim.aim != sfx::Aim::Fixed || cache->aim.crossLean > 0.0f;
            cmd.pan = aim.pan;
            cmd.tilt = aim.tilt;
        }
        // The bar shows the output as it arrives, the head's delay after
        // the command, so it lines up with the marks the user is hitting.
        const float shown = sfx::InRuns(h.runs, t - h.leadMs) ? (h.info.variable ? std::max(kOn, cache->Level(h, t)) : 1.0f) : 0.0f;
        const xlColor colour = cmd.lights && (cmd.color.red | cmd.color.green | cmd.color.blue) != 0 ? cmd.color : h.info.fire ? xlColor(255, 140, 20) : xlColor(80, 160, 255);
        if (bar == nullptr || shown > allLevel) {
            // The dim part takes the colour of the head that is highest.
            allLevel = std::max(allLevel, shown);
            allColour = colour;
        }
        if (bar == nullptr) {
            bar = &h;
            barLevel = shown;
            barColour = colour;
        }
        h.model->WriteSfxHead(h.head, cmd, [&](int ch, uint8_t v) {
            if (ch >= 0 && ch < (int)h.pixels.size() && h.pixels[ch] >= 0) {
                buffer.SetPixel(h.pixels[ch], 0, xlColor(v, v, v), false, false, true);
            }
        });
    }
    if (bar != nullptr && effect->IsBackgroundDisplayListEnabled() && buffer.perModelIndex == 0) {
        std::unique_lock<std::recursive_mutex> lock(effect->GetBackgroundDisplayList().lock);
        const int total = buffer.curEffEndPer - buffer.curEffStartPer + 1;
        const int at = buffer.curPeriod - buffer.curEffStartPer;
        if (total > 0 && at >= 0 && at < total) {
            // The highest any head is, dim, with the first head over it.
            effect->GetBackgroundDisplayList().resize(total * 12);
            const float x1 = (float)at / (float)total;
            const float x2 = (float)(at + 1) / (float)total;
            const xlColor dim(allColour.red / 3, allColour.green / 3, allColour.blue / 3);
            buffer.SetDisplayListVRect(effect, at * 12, x1, 1.0f - std::clamp(allLevel, 0.0f, 1.0f), x2, 1.0f, dim, dim);
            buffer.SetDisplayListVRect(effect, at * 12 + 6, x1, 1.0f - std::clamp(barLevel, 0.0f, 1.0f), x2, 1.0f, barColour, barColour);
        }
    }
}

int SFXEffect::DrawEffectBackground(const Effect* e, int x1, int y1, int x2, int y2,
                                    xlVertexColorAccumulator& backgrounds, xlColor* colorMask, bool ramps) {
    if (e->HasBackgroundDisplayList()) {
        e->GetBackgroundDisplayList().addToAccumulator(x1, y1, x2 - x1, y2 - y1, backgrounds);
        return e->GetBackgroundDisplayList().iconSize;
    }
    return 1;
}
