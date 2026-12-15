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

#include <functional>
#include <string>
#include <glm/glm.hpp>

#include "../PWMOutput.h"
#include <map>

class BaseObject;

class Servo
{
public:
    Servo(const std::string& _name, bool _is2d);
    virtual ~Servo();

    void Init(BaseObject* base);
    
    int GetChannel() const { return channel; }
    int GetMinLimit() const { return min_limit; }
    int GetMaxLimit() const { return max_limit; }
    int GetRangeOfMotion() const { return range_of_motion; }
    float GetPivotOffsetX() const { return pivot_offset_x; }
    float GetPivotOffsetY() const { return pivot_offset_y; }
    float GetPivotOffsetZ() const { return pivot_offset_z; }
    const std::string GetStyle() const { return servo_style; }

    bool IsTranslate() const;
    bool IsRotate() const;
    void FillMotionMatrix(float servo_pos, glm::mat4& motion_matrix) const;
    float GetPosition(int channel_value);
    // Same as GetPosition, but doesn't record the value used for "0 = hold".
    float GetPositionConst(int channel_value) const;
    bool Is16Bit() const { return _16bit; }
    bool Is2D() const { return is_2d; }
    
    void SetChannel(int chan) { channel = chan; }
    void SetMinLimit(int val) { min_limit = val; }
    void SetMaxLimit(int val) { max_limit = val; }
    void SetRangeOfMotion(float val) { range_of_motion = val; }
    void SetStyle(const std::string& style);
    void Set16Bit(bool value);
    
    void SetControllerMin(int val) { controller_min = val; }
    void SetControllerMax(int val) { controller_max = val; }
    void SetControllerReverse(bool val) { controller_reverse = val; }
    void SetControllerZero(const std::string& val) { controller_zero = val; }
    void SetControllerDataType(const std::string& val) { controller_dataType = val; }
    
    const std::string GetName() const { return base_name; }
    int GetControllerMin() const { return controller_min; }
    int GetControllerMax() const { return controller_max; }
    bool GetControllerReverse() const { return controller_reverse; }
    const std::string& GetControllerZero() const { return controller_zero; }
    const std::string& GetControllerDataType() const { return controller_dataType; }
    
    void SetScaledPivotOffsetX(float val) { pivot_offset_x = val / offset_scale; }
    void SetScaledPivotOffsetY(float val) { pivot_offset_y = val / offset_scale; }
    void SetScaledPivotOffsetZ(float val) { pivot_offset_z = val / offset_scale; }
    float GetScaledPivotOffsetX() const { return pivot_offset_x * offset_scale; }
    float GetScaledPivotOffsetY() const { return pivot_offset_y * offset_scale; }
    float GetScaledPivotOffsetZ() const { return pivot_offset_z * offset_scale; }
    
    void GetPWMOutputs(std::map<uint32_t, PWMOutput> &channels) const;

    // Proportional: a servo, positioned by its channel value between the
    // limits. Pneumatic: a cylinder on a valve, all the way out while the
    // channel is at or above half and all the way back (spring return)
    // below it. Pneumatic Double: separate extend and retract valves; with
    // neither (or both) open the cylinder stays where it is.
    enum class Drive { Proportional = 0, Pneumatic = 1, PneumaticDouble = 2 };
    static Drive DriveFromString(const std::string& s);
    static const std::string& DriveToString(Drive d);
    Drive GetDrive() const { return drive; }
    void SetDrive(Drive d) { drive = d; }
    bool IsPneumatic() const { return drive != Drive::Proportional; }
    // 1-based channel of a double-acting cylinder's retract valve; 0 for none.
    int GetRetractChannel() const { return retract_channel; }
    void SetRetractChannel(int ch) { retract_channel = ch < 0 ? 0 : ch; }
    // Proportional: time to move across the whole range between the limits
    // (ms, 0 = instant). Pneumatic: time for a full stroke out and back.
    int GetTravelMs() const { return travel_ms; }
    int GetExtendMs() const { return extend_ms; }
    int GetRetractMs() const { return retract_ms; }
    void SetTravelMs(int ms);
    void SetExtendMs(int ms);
    void SetRetractMs(int ms);
    // Full-range moves per ms toward the extended (max) and retracted (min)
    // ends; 0 = instant.
    float GetRiseRate() const;
    float GetFallRate() const;
    // Cylinders that share a compressor name the same air supply, and Check
    // Sequence warns when more than `air_max` of them are moving at once
    // (0 = not checked).
    const std::string& GetAirSupply() const { return air_supply; }
    void SetAirSupply(const std::string& s) { air_supply = s; }
    int GetAirMax() const { return air_max; }
    void SetAirMax(int n) { air_max = n < 0 ? 0 : n; }
    // Where the channel data asks the servo or cylinder to be, as a
    // fraction of the way from the min limit (0) to the max limit (1).
    // `value(ch)` reads 1-based channel `ch` of the model (0..255). A value
    // that means "stay where you are" (0 on a proportional servo, no valve
    // open on a double-acting cylinder) returns `previous`.
    float TargetFraction(const std::function<int(int ch)>& value, float previous) const;
    // The servo position (what FillMotionMatrix takes) at fraction `f`.
    float PositionForFraction(float f) const;

protected:
    
private:
    int ClampChannelValue(int channel_value) const;
    float PositionForValue(int channel_value) const;

    enum SERVO_STYLE {
        SERVO_STYLE_TRANSLATEX,
        SERVO_STYLE_TRANSLATEY,
        SERVO_STYLE_TRANSLATEZ,
        SERVO_STYLE_ROTATEX,
        SERVO_STYLE_ROTATEY,
        SERVO_STYLE_ROTATEZ
    };

    std::string base_name;
    int channel {0};
    int min_limit {1};
    int max_limit {65535};
    float range_of_motion {180.0f};
    float pivot_offset_x {0};
    float pivot_offset_y {0};
    float pivot_offset_z {0};
    int servo_style_val {SERVO_STYLE_TRANSLATEX};
    std::string servo_style {"Translate X"};
    bool _16bit {true};
    float offset_scale {1.0f};
    bool is_2d {false};
    BaseObject* base;

    // used for display only in the previews
    int lastValue = 0;

    int controller_min {1000};
    int controller_max {2000};
    bool controller_reverse {false};
    std::string controller_zero {"Hold"};
    std::string controller_dataType {"Scaled"};

    Drive drive {Drive::Proportional};
    int retract_channel {0};
    int travel_ms {0};
    int extend_ms {300};
    int retract_ms {300};
    std::string air_supply;
    int air_max {0};
};

