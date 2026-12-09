/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "Servo.h"

#include <algorithm>
#include "../BaseObject.h"
#include "../ModelScreenLocation.h"
#include <glm/mat4x4.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

Servo::Servo(const std::string& _name, bool _is2d)
    : base_name(_name), offset_scale(_is2d ? 100.0f : 1.0f), is_2d(_is2d)
{
}

Servo::~Servo()
{
}

void Servo::Init(BaseObject* base) {
    this->base = base;
}

void Servo::SetStyle(const std::string& style) {
    servo_style = style;
    if (servo_style == "Translate X") {
        servo_style_val = SERVO_STYLE_TRANSLATEX;
    }
    else if (servo_style == "Translate Y") {
        servo_style_val = SERVO_STYLE_TRANSLATEY;
    }
    else if (servo_style == "Translate Z") {
        servo_style_val = SERVO_STYLE_TRANSLATEZ;
    }
    else if (servo_style == "Rotate X") {
        servo_style_val = SERVO_STYLE_ROTATEX;
    }
    else if (servo_style == "Rotate Y") {
        servo_style_val = SERVO_STYLE_ROTATEY;
    }
    else if (servo_style == "Rotate Z") {
        servo_style_val = SERVO_STYLE_ROTATEZ;
    } else {
        servo_style_val = SERVO_STYLE_TRANSLATEX;
    }
}

bool Servo::IsTranslate() const  {
    return (servo_style_val == SERVO_STYLE_TRANSLATEX ||
        servo_style_val == SERVO_STYLE_TRANSLATEY ||
        servo_style_val == SERVO_STYLE_TRANSLATEZ);
}

bool Servo::IsRotate() const {
    return (servo_style_val == SERVO_STYLE_ROTATEX ||
            servo_style_val == SERVO_STYLE_ROTATEY ||
            servo_style_val == SERVO_STYLE_ROTATEZ);
}

int Servo::ClampChannelValue(int channel_value) const {
    if (channel_value == 0) {
        channel_value = lastValue;
    }
    if (channel_value < min_limit) {
        channel_value = min_limit;
    }
    if (channel_value > max_limit) {
        channel_value = max_limit;
    }
    return channel_value;
}

float Servo::PositionForValue(int channel_value) const {
    return ((1.0 - ((channel_value - min_limit) / (float)(max_limit - min_limit))) * range_of_motion - range_of_motion);
}

float Servo::GetPosition(int channel_value) {
    channel_value = ClampChannelValue(channel_value);
    lastValue = channel_value;
    return PositionForValue(channel_value);
}

float Servo::GetPositionConst(int channel_value) const {
    return PositionForValue(ClampChannelValue(channel_value));
}

void Servo::FillMotionMatrix(float servo_pos, glm::mat4& motion_matrix) const {
    glm::vec3 scale = base->GetBaseObjectScreenLocation().GetScaleMatrix();
    
    glm::mat4 Identity = glm::mat4(1.0f);
    switch(servo_style_val) {
    case SERVO_STYLE_TRANSLATEX:
        motion_matrix = glm::translate(Identity, glm::vec3(-servo_pos / scale.x, 0.0f, 0.0f));
        break;
    case SERVO_STYLE_TRANSLATEY:
        motion_matrix = glm::translate(Identity, glm::vec3(0.0f, -servo_pos / scale.y, 0.0f));
        break;
    case SERVO_STYLE_TRANSLATEZ:
        motion_matrix = glm::translate(Identity, glm::vec3(0.0f, 0.0f, -servo_pos / scale.z));
        break;
    case SERVO_STYLE_ROTATEX:
        motion_matrix = glm::rotate(Identity, glm::radians(servo_pos), glm::vec3(1.0f, 0.0f, 0.0f));
        break;
    case SERVO_STYLE_ROTATEY:
        motion_matrix = glm::rotate(Identity, glm::radians(servo_pos), glm::vec3(0.0f, 1.0f, 0.0f));
        break;
    case SERVO_STYLE_ROTATEZ:
        motion_matrix = glm::rotate(Identity, glm::radians(servo_pos), glm::vec3(0.0f, 0.0f, 1.0f));
        break;
    }
}

void Servo::Set16Bit(bool value)
{
    _16bit = value;
    if (!_16bit) {
        if (min_limit > 255) {
            min_limit = 255;
        }
        if (max_limit > 255) {
            max_limit = 255;
        }
    }
}

void Servo::GetPWMOutputs(std::map<uint32_t, PWMOutput> &channels) const {
    if (channel > 0) {
        channels[channel] = PWMOutput(channel, PWMOutput::Type::SERVO, _16bit ? 2 : 1, base_name, controller_min, controller_max,
                                      controller_reverse, controller_zero, controller_dataType);
    }
}

Servo::Drive Servo::DriveFromString(const std::string& s) {
    if (s == "Pneumatic") {
        return Drive::Pneumatic;
    }
    if (s == "Pneumatic Double") {
        return Drive::PneumaticDouble;
    }
    return Drive::Proportional;
}

const std::string& Servo::DriveToString(Drive d) {
    static const std::string names[] = { "Proportional", "Pneumatic", "Pneumatic Double" };
    switch (d) {
    case Drive::Pneumatic: return names[1];
    case Drive::PneumaticDouble: return names[2];
    default: return names[0];
    }
}

void Servo::SetTravelMs(int ms) {
    travel_ms = std::clamp(ms, 0, 60000);
}

void Servo::SetExtendMs(int ms) {
    extend_ms = std::clamp(ms, 0, 60000);
}

void Servo::SetRetractMs(int ms) {
    retract_ms = std::clamp(ms, 0, 60000);
}

float Servo::GetRiseRate() const {
    const int ms = IsPneumatic() ? extend_ms : travel_ms;
    return ms > 0 ? 1.0f / (float)ms : 0.0f;
}

float Servo::GetFallRate() const {
    const int ms = IsPneumatic() ? retract_ms : travel_ms;
    return ms > 0 ? 1.0f / (float)ms : 0.0f;
}

float Servo::TargetFraction(const std::function<int(int ch)>& value, float previous) const {
    if (channel <= 0) {
        return previous;
    }
    switch (drive) {
    case Drive::Pneumatic:
        return value(channel) >= 128 ? 1.0f : 0.0f;
    case Drive::PneumaticDouble: {
        const bool out = value(channel) >= 128;
        const bool back = retract_channel > 0 && value(retract_channel) >= 128;
        if (out != back) {
            return out ? 1.0f : 0.0f;
        }
        return previous;
    }
    default:
        break;
    }
    const int raw = _16bit ? (value(channel) << 8) | value(channel + 1) : value(channel);
    if (raw == 0 || max_limit <= min_limit) {
        return previous;
    }
    const int v = std::clamp(raw, min_limit, max_limit);
    return (float)(v - min_limit) / (float)(max_limit - min_limit);
}

float Servo::PositionForFraction(float f) const {
    return -std::clamp(f, 0.0f, 1.0f) * range_of_motion;
}
