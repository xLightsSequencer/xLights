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

#include <string>
#include <vector>

#define MOVING_HEAD_MIN -1800
#define MOVING_HEAD_MAX  1800
#define MOVING_HEAD_DIVISOR 10
#define MOVING_HEAD_GROUP_MIN 1
#define MOVING_HEAD_GROUP_MAX 6
#define MOVING_HEAD_TIME_MIN -1000
#define MOVING_HEAD_TIME_MAX 1000
#define MOVING_HEAD_SCALE_MIN -100
#define MOVING_HEAD_SCALE_MAX 100
#define MOVING_HEAD_PATTERN_ROTATION_MIN 0
#define MOVING_HEAD_PATTERN_ROTATION_MAX 360
// Zoom/Iris/Focus/Frost are percentages, Strobe is Hz with one decimal
#define MOVING_HEAD_OPTICS_MIN 0
#define MOVING_HEAD_OPTICS_MAX 100
#define MOVING_HEAD_STROBE_MIN 0
#define MOVING_HEAD_STROBE_MAX 500
#define MOVING_HEAD_STROBE_DIVISOR 10
// Gobo rotation in rpm (negative = counter-clockwise) and shake in Hz, both with one decimal
#define MOVING_HEAD_GOBO_ROTATE_MIN -1200
#define MOVING_HEAD_GOBO_ROTATE_MAX 1200
#define MOVING_HEAD_GOBO_SHAKE_MIN 0
#define MOVING_HEAD_GOBO_SHAKE_MAX 200
#define MOVING_HEAD_GOBO_DIVISOR 10

class DmxMotor;
class DmxColorAbility;

class MovingHeadEffect : public RenderableEffect
{
public:
    MovingHeadEffect(int id);
    virtual ~MovingHeadEffect();
    virtual bool CanBeRandom() override
    {
        return false;
    }
    virtual void Render(Effect* effect, const SettingsMap& settings, RenderBuffer& buffer) override;
    virtual FrameParallelism GetFrameParallelism(const SettingsMap& settings) const override { return FrameParallelism::Pure; }
    virtual void RenameTimingTrack(std::string oldname, std::string newname, Effect* effect) override;
    virtual bool CanRenderPartialTimeInterval() const override
    {
        return false;
    }
    virtual std::list<std::string> CheckEffectSettings(const SettingsMap& settings, AudioManager* media, Model* model, Effect* eff, bool renderCache) override;

    // Re-keys a single (non-group) moving-head model's "E_TEXTCTRL_MHn_Settings"
    // slots in `settings` so the model's own fixture slot (per
    // DmxMovingHeadComm::GetFixtureVal()) holds the effect's data and every
    // other slot is cleared. Placement-time fix for xLightsSequencer/xLights#7080:
    // an effect authored for one MH model's fixture number renders nothing once
    // it lands on a different single-fixture model (drag/paste/import), because
    // RenderMovingHeads only reads the slot matching the new model's own
    // fixture. Call this wherever an existing effect's settings can land on a
    // different model than the one it was authored for. adjustSettings()
    // (below) calls it too, but only for files saved by a version older than
    // the fix - every live placement path (paste, drag/move, import, clone)
    // must call it directly instead, since none of those are version
    // migrations. No-op for anything other than a
    // single DmxMovingHead/DmxMovingHeadAdv model (ModelGroup placements keep
    // all 8 slots, one per fixture, and are left untouched).
    static void RemapSingleFixtureSettings(SettingsMap& settings, const Model* model);
    static void MigrateSliderKeys(SettingsMap& settings);

    // Splits one "<type>: <value>" command of a "TEXTCTRL_MHx_Settings" string. The value is
    // empty when it is missing, so damaged presets and sequences don't throw.
    static void SplitCommand(const std::string& cmd, std::string& type, std::string& value);

    // Panel-time snapshot helper (NOT used by Render/RenderMovingHead): computes where a
    // single head (loc, 1-based fixture slot matching "Heads:" command indices) would sit
    // at the very start of an effect (eff_pos is always 0 there, regardless of Cycles) given
    // its raw "TEXTCTRL_MHx_Settings" command string. Returns false if the settings string
    // defines no position at all (mirrors RenderMovingHead's has_position).
    static bool GetHeadStartPosition(const std::string& mh_settings, int loc, long effStartMS, long effEndMS, float& pan, float& tilt);
    // The same at eff_pos (0..1, with Cycles already applied) of the effect.
    static bool GetHeadPosition(const std::string& mh_settings, int loc, long effStartMS, long effEndMS, double eff_pos, float& pan, float& tilt);

    virtual double GetSettingVCMin(const std::string& name) const override
    {
        if (name == "E_VALUECURVE_MHPan")
            return MOVING_HEAD_MIN;
        if (name == "E_VALUECURVE_MHTilt")
            return MOVING_HEAD_MIN;
        if (name == "E_VALUECURVE_MHFanPan")
            return MOVING_HEAD_MIN;
        if (name == "E_VALUECURVE_MHFanTilt")
            return MOVING_HEAD_MIN;
        if (name == "E_VALUECURVE_MHPanOffset")
            return MOVING_HEAD_MIN;
        if (name == "E_VALUECURVE_MHTiltOffset")
            return MOVING_HEAD_MIN;
        if (name == "E_VALUECURVE_MHGroupings")
            return MOVING_HEAD_GROUP_MIN;
        if (name == "E_VALUECURVE_MHTimeOffset")
            return MOVING_HEAD_TIME_MIN;
        if (name == "E_VALUECURVE_MHPathScale")
            return MOVING_HEAD_SCALE_MIN;
        if (IsOpticsVC(name))
            return MOVING_HEAD_OPTICS_MIN;
        if (name == "E_VALUECURVE_MHStrobe")
            return MOVING_HEAD_STROBE_MIN;
        if (IsRpmVC(name))
            return MOVING_HEAD_GOBO_ROTATE_MIN;
        if (IsGoboShakeVC(name))
            return MOVING_HEAD_GOBO_SHAKE_MIN;
        return RenderableEffect::GetSettingVCMin(name);
    }
    virtual double GetSettingVCMax(const std::string& name) const override
    {
        if (name == "E_VALUECURVE_MHPan")
            return MOVING_HEAD_MAX;
        if (name == "E_VALUECURVE_MHTilt")
            return MOVING_HEAD_MAX;
        if (name == "E_VALUECURVE_MHFanPan")
            return MOVING_HEAD_MAX;
        if (name == "E_VALUECURVE_MHFanTilt")
            return MOVING_HEAD_MAX;
        if (name == "E_VALUECURVE_MHPanOffset")
            return MOVING_HEAD_MAX;
        if (name == "E_VALUECURVE_MHTiltOffset")
            return MOVING_HEAD_MAX;
        if (name == "E_VALUECURVE_MHGroupings")
            return MOVING_HEAD_GROUP_MAX;
        if (name == "E_VALUECURVE_MHTimeOffset")
            return MOVING_HEAD_TIME_MAX;
        if (name == "E_VALUECURVE_MHPathScale")
            return MOVING_HEAD_SCALE_MAX;
        if (IsOpticsVC(name))
            return MOVING_HEAD_OPTICS_MAX;
        if (name == "E_VALUECURVE_MHStrobe")
            return MOVING_HEAD_STROBE_MAX;
        if (IsRpmVC(name))
            return MOVING_HEAD_GOBO_ROTATE_MAX;
        if (IsGoboShakeVC(name))
            return MOVING_HEAD_GOBO_SHAKE_MAX;
        return RenderableEffect::GetSettingVCMax(name);
    }
    virtual int GetSettingVCDivisor(const std::string& name) const override
    {
        if (name == "E_VALUECURVE_MHPan")
            return MOVING_HEAD_DIVISOR;
        if (name == "E_VALUECURVE_MHTilt")
            return MOVING_HEAD_DIVISOR;
        if (name == "E_VALUECURVE_MHFanPan")
            return MOVING_HEAD_DIVISOR;
        if (name == "E_VALUECURVE_MHFanTilt")
            return MOVING_HEAD_DIVISOR;
        if (name == "E_VALUECURVE_MHPanOffset")
            return MOVING_HEAD_DIVISOR;
        if (name == "E_VALUECURVE_MHTiltOffset")
            return MOVING_HEAD_DIVISOR;
        if (name == "E_VALUECURVE_MHTimeOffset")
            return MOVING_HEAD_DIVISOR;
        if (name == "E_VALUECURVE_MHPathScale")
            return MOVING_HEAD_DIVISOR;
        if (name == "E_VALUECURVE_MHStrobe")
            return MOVING_HEAD_STROBE_DIVISOR;
        if (IsRpmVC(name) || IsGoboShakeVC(name))
            return MOVING_HEAD_GOBO_DIVISOR;
        return RenderableEffect::GetSettingVCDivisor(name);
    }

    // Index of the DmxOpticsAbility feature a command ("Zoom", "Iris VC"...) sets, or -1.
    static int OpticsFeatureForCommand(const std::string& cmd);
    // Gobo commands: "Gobo1"/"Gobo2" (slot name), "Gobo<n>Rotate" (rpm),
    // "Gobo<n>Shake" (Hz), the last two with " VC" variants. Sets the 0-based
    // wheel and returns the kind, or GOBO_NONE.
    enum GoboCommandKind { GOBO_NONE, GOBO_SLOT, GOBO_ROTATE, GOBO_SHAKE };
    static GoboCommandKind ParseGoboCommand(const std::string& cmd, int& wheel, bool& is_vc);
    static bool IsGoboRotateVC(const std::string& name)
    {
        return name == "E_VALUECURVE_MHGobo1Rotate" || name == "E_VALUECURVE_MHGobo2Rotate";
    }
    // Value curves in rpm (one decimal): gobo and prism rotation, colour wheel scroll.
    static bool IsRpmVC(const std::string& name)
    {
        return IsGoboRotateVC(name) || name == "E_VALUECURVE_MHPrismRotate" || name == "E_VALUECURVE_MHColorScroll";
    }
    static bool IsGoboShakeVC(const std::string& name)
    {
        return name == "E_VALUECURVE_MHGobo1Shake" || name == "E_VALUECURVE_MHGobo2Shake";
    }
    // Every gobo slot name of wheel `wheel` across the moving heads in
    // `model` (a head or a group), first-seen order, for the effect's slot choice.
    static std::vector<std::string> GoboSlotNames(const Model* model, int wheel);
    // Every prism slot name across the moving heads in `model`, first-seen order.
    static std::vector<std::string> PrismSlotNames(const Model* model);
    static bool IsOpticsVC(const std::string& name)
    {
        return name == "E_VALUECURVE_MHZoom" || name == "E_VALUECURVE_MHIris" || name == "E_VALUECURVE_MHFocus" || name == "E_VALUECURVE_MHFrost";
    }

public:
    // Version-gated like any other migration: heals sequences saved by a
    // version older than this fix (xLights#7080), where a Moving Head effect
    // could have been saved with its settings keyed to the wrong fixture. Once
    // a file is re-saved with a fixed version this stops running for it -
    // every *live* placement path (paste, drag/move, import, clone) now calls
    // RemapSingleFixtureSettings directly instead of relying on this, since
    // those aren't version migrations and must run unconditionally.
    virtual bool needToAdjustSettings(const std::string& version) override;
    virtual void adjustSettings(const std::string& version, Effect* effect, bool removeDefaults = true) override;
protected:
    void WriteCmdToPixel(DmxMotor* motor, int value, RenderBuffer& buffer);
    void WriteDMXValue(int channel, int value, RenderBuffer& buffer);
    // A rotation channel: 16 bits over coarse and fine when there is a fine channel.
    void WriteRotation(int coarse, int fine, int value8, int value16, RenderBuffer& buffer);
    static std::list<const Model*> GetModels(const Model* model);
    void UpdateFixturePositions(const Model* cls){};//missing function body
    void RenderMovingHeads(const Model* model_info, const SettingsMap& SettingsMap, RenderBuffer& buffer);
    void RenderMovingHead(std::string mh_settings, int loc, const Model* model_info, RenderBuffer &buffer);
    xlColor GetMultiColorBlend(double eff_pos, const std::vector<std::string>& colors, RenderBuffer &buffer);
    xlColor GetWheelColor(double eff_pos, const std::vector<std::string>& colors);
    static void GetValueCurvePosition(float& position, const std::string& settings, double eff_pos, long startMS, long endMS);
    static void CalculatePosition(int location, float& position, std::vector<std::string>& heads, int groupings, float offset, float& delta );
public:
    // Public so preset preview UI (e.g. MHPatternPresetBitmapButton) can trace
    // the same shape the renderer produces without duplicating the math.
    static void CalculatePatternPoint(const std::string& algorithm, float iterator, float x_freq, float y_freq, float x_phase, float y_phase, float& x, float& y);
    // Public so the Pathing editor (MovingHeadPanel) can detect, ahead of
    // render time, when a path crosses the point directly behind the fixture
    // (the pan/tilt fold's singularity - see CalculatePathPositions' "adjust
    // pan if pointed backwards" branch) without duplicating this math.
    static void CalculatePathPositions(bool pan_path_active, bool tilt_path_active, float& pan_pos, float& tilt_pos, float time_offset, float path_scale, float delta, double eff_pos, const std::string& path_def);
protected:
    static void CalculatePatternPositions(bool pan_path_active, bool tilt_path_active, float& pan_pos, float& tilt_pos, const std::string& algorithm, float width, float height, float x_offset, float y_offset, float rotation, float start_offset, float phase_offset, float x_freq, float y_freq, float x_phase, float y_phase, float delta, double eff_pos);
    void CalculateDimmer(double eff_pos, std::vector<std::string>& dimmers, uint32_t dimmer_channel, RenderBuffer &buffer);
    void CalculateColorWheelShutter(DmxColorAbility* mh_color, double eff_pos, const std::vector<std::string>& colors, int shutter_channel, int shutter_on, RenderBuffer& buffer);
};
