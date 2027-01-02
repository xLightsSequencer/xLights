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

#include <map>
#include <string>

class Model;
class CommandExecutor;
class SettingsMap;
class SequenceElements;
class SequenceFaces;
class EffectLayer;
class FacesRenderCache;

class FacesEffect : public RenderableEffect
{
public:
    FacesEffect(int id);
    virtual ~FacesEffect();
    virtual bool CanBeRandom() override
    {
        return false;
    }
    virtual void Render(Effect* effect, const SettingsMap& settings, RenderBuffer& buffer) override;
    virtual void RenameTimingTrack(std::string oldname, std::string newname, Effect* effect) override;
    virtual std::list<std::string> CheckEffectSettings(const SettingsMap& settings, AudioManager* media, Model* model, Effect* eff, bool renderCache) override;
    virtual bool AppropriateOnNodes() const override
    {
        return false;
    }
    virtual std::list<std::string> GetFacesUsed(const SettingsMap& SettingsMap) const override;
    virtual std::list<std::string> GetFileReferences(RenderContext* ctx, Model* model, const SettingsMap& SettingsMap) const override;
    virtual FrameParallelism GetFrameParallelism(const SettingsMap& settings) const override;

    // Cached from Faces.json. The MouthMovements (phoneme/timing track) and
    // TransparentBlackRow are custom controls not represented as plain
    // properties — those remain hand-coded in Render.
    static std::string sFaceDefinitionDefault;
    static std::string sEyesDefault;
    static std::string sEyeBlinkFrequencyDefault;
    static std::string sEyeBlinkDurationDefault;
    static bool sOutlineDefault;
    static bool sSuppressShimmerDefault;
    static std::string sUseStateDefault;
    static bool sSuppressWhenNotSingingDefault;
    static int sLeadFramesDefault;
    static bool sFadeDefault;

    // Matrix-face picture-like controls (Faces.json)
    static std::string sDirectionDefault;
    static double sSpeedDefault;
    static double sFrameRateAdjDefault;
    static bool sPixelOffsetsDefault;
    static std::string sScalingDefault;
    static int sXCDefault;
    static int sYCDefault;
    static int sEndXCDefault;
    static int sEndYCDefault;
    static bool sWrapXDefault;
    static int sStartScaleDefault;
    static int sEndScaleDefault;

    // faceInfo attribute naming the state that a newly placed Faces effect
    // takes as its outline. Read only when an effect is created, never at
    // render time, so layout edits don't change effects already in sequences.
    static constexpr const char* STATE_OUTLINE_KEY = "StateOutline";
    // Only a NodeRange state with custom colours draws as an outline.
    [[nodiscard]] static bool IsOutlineState(const std::map<std::string, std::string>& state);
    // The outline state named by the face a new effect on this model would
    // use, or "" when there is none that would draw. A sequence face renders
    // instead of a model face of the same name the model lacks, and has none.
    [[nodiscard]] static std::string GetFaceStateOutline(const Model* model, const std::string& faceDefinition,
                                                         const SequenceFaces* sequenceFaces = nullptr);
    // Ticks Show outline and picks the face's outline state on a just created
    // Faces effect, with no undo of its own (undoing the add removes it).
    // Does nothing for other effects. Never call this for copies.
    static void ApplyStateOutline(CommandExecutor& exec, Effect* effect, const Model* model);
    // The user picked another face on an effect. A face with an outline state
    // ticks Show outline and picks it; a face without one removes an outline
    // state that came from another face. Returns whether settings changed.
    static bool ApplyFaceChange(SettingsMap& settings, const Model* model, const std::string& newFace);
    // An effect moved to another model's row. An outline that was the old
    // model's default (or none, where it had none) follows to the new model's
    // default; any other choice is kept. Returns whether settings changed.
    static bool ApplyModelChange(SettingsMap& settings, const Model* from, const Model* to,
                                 const SequenceFaces* sequenceFaces = nullptr);
    // For a face being copied from elsewhere: adds the state it names as its
    // outline to states, under a new name if a different state already has that
    // one, and repoints the face. The setting is dropped if sourceStates lacks it.
    static void ImportStateOutline(std::map<std::string, std::string>& face,
                                   const std::map<std::string, std::map<std::string, std::string>>& sourceStates,
                                   std::map<std::string, std::map<std::string, std::string>>& states);
    // Drops face references to states that no longer exist.
    static void PruneStateOutlines(std::map<std::string, std::map<std::string, std::string>>& faces,
                                   const std::map<std::string, std::map<std::string, std::string>>& states);

protected:
    virtual void OnMetadataLoaded() override;

private:
    const std::map<std::string, int> eyeBlinkMap;
    void mouth(RenderBuffer& buffer, int Phoneme, int BufferHt, int BufferWt, bool shimmer);
    void drawline1(RenderBuffer& buffer, int Phoneme, int x1, int x2, int y1, int y2, int colorIdx);
    void drawoutline(RenderBuffer& buffer, int Phoneme, bool outline, const std::string& eyes, const std::string& eyeBlinkFreq, const std::string& eyeBlinkDuration, int BufferHt, int BufferWi);
    void facesCircle(RenderBuffer& buffer, int Phoneme, int xc, int yc, double radius, int start_degrees, int end_degrees, int colorIdx);
    void drawline3(RenderBuffer& buffer, int Phoneme, int x1, int x2, int y6, int y7, int colorIdx);

    void RenderFaces(RenderBuffer& buffer, const std::string& Phoneme, const std::string& eyes, const std::string& eyeBlinkFreq, const std::string& eyeBlinkDuration, bool face_outline, uint8_t alpha, bool suppressShimmer);
    void RenderCoroFacesFromPGO(RenderBuffer& buffer, const std::string& Phoneme, const std::string& eyes, const std::string& eyeBlinkFreq, const std::string& eyeBlinkDuration, bool face_outline, uint8_t alpha, bool suppressShimmer);
    void RenderFaces(RenderBuffer& buffer, SequenceElements* elements, const std::string& faceDefintion,
                     const std::string& Phoneme, const std::string& track, const std::string& eyes, const std::string& eyeBlinkFreq, const std::string& eyeBlinkDuration, bool face_outline, bool transparentBlack, int transparentBlackLevel, uint8_t alpha, const std::string& outlineState, bool suppressShimmer,
                     const std::string& direction, float speed, float frameRateAdj, bool pixelOffsets, const std::string& scaling, int xc, int yc, int endXc, int endYc, bool wrapX, int startScale, int endScale);
    std::string MakeKey(int bufferWi, int bufferHt, std::string dirstr, std::string picture, std::string stf);
    uint8_t CalculateAlpha(SequenceElements* elements, int leadFrames, bool fade, const std::string& timingTrack, RenderBuffer& buffer);
    bool ShimmerState(RenderBuffer& buffer) const;
    int GetMaxEyeDelay( std::string& eyeBlinkFreq ) const;
    int GetEyeBlinkDuration(std::string& eyeBlinkDuration) const;
    bool IsAutoBlinkClosed(const RenderBuffer& buffer, std::string& eyeBlinkFreq, std::string& eyeBlinkDuration) const;
    bool IsAutoBlinkClosedInRest(const RenderBuffer& buffer, FacesRenderCache* cache, EffectLayer* layer, std::string& eyeBlinkFreq, std::string& eyeBlinkDuration) const;
};
