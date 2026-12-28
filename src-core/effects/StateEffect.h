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

#include <list>
#include <map>
#include <string>
#include <vector>
class SequenceElements;

class StateEffect : public RenderableEffect
{
    public:
        StateEffect(int id);
        virtual ~StateEffect();
        virtual bool CanBeRandom() override {return false;}
        virtual void Render(Effect *effect, const SettingsMap &settings, RenderBuffer &buffer) override;
        virtual FrameParallelism GetFrameParallelism(const SettingsMap& settings) const override { return FrameParallelism::Pure; }
        static std::list<std::string> GetStates(Model* cls, std::string model);
        // What an editor offers for E_CHOICE_State_State once the definition is chosen.
        static std::vector<std::string> StateChoices(Model* cls, const std::string& definition);
        // The settings a State effect that was just added starts with.
        static std::string NewEffectSettings(Model* cls);
        // The state to keep when the definition of an effect changes.
        static std::string StateForDefinition(Model* cls, const std::string& definition, const std::string& state);
        virtual void RenameTimingTrack(std::string oldname, std::string newname, Effect* effect) override;
        virtual std::list<std::string> CheckEffectSettings(const SettingsMap& settings, AudioManager* media, Model* model, Effect* eff, bool renderCache) override;
        virtual bool CanRenderPartialTimeInterval() const override { return true; }
        std::list<std::string> GetStatesUsed(const SettingsMap& SettingsMap);

        // Cached from State.json by OnMetadataLoaded().
        static int sFadeTimeDefault;
    protected:
        virtual void OnMetadataLoaded() override;
    private:
        void RenderState(RenderBuffer &buffer, SequenceElements *elements, const std::string &faceDefintion,
                         const std::string& Phoneme, const std::string& track, const std::string& mode, const std::string& colourmode, int fadeTime);
        std::string FindState(std::map<std::string, std::string>& map, std::string name);
        uint8_t CalculateAlpha(int fadeTime, int currentTime, int startTime, int endTime, RenderBuffer& buffer);
};
