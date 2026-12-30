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

class SequenceElements;

class DuplicateEffect : public RenderableEffect
{
    public:
        DuplicateEffect(int id);
        virtual ~DuplicateEffect();
        virtual bool CanBeRandom() override {return false;}
        virtual void Render(Effect *effect, const SettingsMap &settings, RenderBuffer &buffer) override;
        virtual bool CanRenderPartialTimeInterval() const override
        {
            return true;
        }
        virtual std::list<std::string> CheckEffectSettings(const SettingsMap& settings, AudioManager* media, Model* model, Effect* eff, bool renderCache) override;
        static int GetLayersForModel(const SequenceElements& sequenceElements, const std::string& model);

        static int sLayerDefault;

    protected:
        virtual void OnMetadataLoaded() override;
    private:
};
