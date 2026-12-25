#pragma once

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
#include "SfxPattern.h"

#include <vector>

class Model;
struct SFXPlan;

// Choreographs the heads of special-effect models (fountain nozzles, flame
// heads, spark machines, jets): one pattern across every head of a model or
// of a model group, inside each machine's limits.
class SFXEffect : public RenderableEffect {
public:
    SFXEffect(int id);
    virtual ~SFXEffect();

    virtual bool CanBeRandom() override { return false; }
    virtual void Render(Effect* effect, const SettingsMap& settings, RenderBuffer& buffer) override;
    // Not Pure, though a frame depends only on its time: the plan for the whole
    // effect is worked out once and kept, and the engine starts a Pure effect
    // afresh on every frame it renders in parallel.
    virtual bool CanRenderPartialTimeInterval() const override { return true; }
    virtual std::list<std::string> CheckEffectSettings(const SettingsMap& settings, AudioManager* media, Model* model, Effect* eff, bool renderCache) override;
    // Each time the heads run, as their output arrives; only the heads that
    // fire when there are any, so a fire cue is not hidden by the water.
    virtual std::vector<std::pair<int, int>> GetTimingCues(Effect* effect, Model* model, AudioManager* media, int frameMs) override;
    virtual void RenameTimingTrack(std::string oldname, std::string newname, Effect* effect) override;
    virtual bool BackgroundNeedsPalette() const override { return false; }
    // The bar in the sequencer grid: the first head's level over the effect in its light colour, over the
    // highest level of any head.
    virtual int DrawEffectBackground(const Effect* e, int x1, int y1, int x2, int y2,
                                     xlVertexColorAccumulator& backgrounds, xlColor* colorMask, bool ramps) override;

    // One head of the models an effect is on, in pattern order.
    struct Head {
        const Model* model = nullptr;
        int head = 0;
        // The model's place among the buffer's models with heads.
        int instance = 0;
        // Which member of the group the head came in by, however deep (0 when
        // the effect is on a single model).
        int member = 0;
    };
    // The heads of a model, or of every model in a group (and its groups),
    // in member order.
    [[nodiscard]] static std::vector<Head> GatherHeads(const Model* model);
    // How many times a render has worked out an effect's plan (diagnostics).
    [[nodiscard]] static int PlanBuildCount();

private:
    // What every head does over the effect, inside its machine's limits.
    // `settings` are the effect's, without their E_ prefix.
    void BuildPlan(SFXPlan& plan, Effect* effect, const SettingsMap& settings, const Model* model, AudioManager* media, int frameMs, bool forRender);
};
