/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxMovingHeadComm.h"

#include <algorithm>
#include <cmath>

#include "../../graphics/IModelPreview.h"
#include "DmxColorAbilityWheel.h"
#include "DmxGoboAbility.h"
#include "DmxMotor.h"
#include "DmxPrismAbility.h"

uint32_t DmxMovingHeadComm::FrameDelta(const PanTiltState& st, uint32_t ms) {
    const uint32_t delta = ms > st.ms ? ms - st.ms : 0;
    // More than half a second: a jump of some sort.
    return delta > 500 ? 0 : delta;
}

void DmxMovingHeadComm::SlewPanTilt(const PanTiltState& st, uint32_t time_delta, float& pan, float& tilt) const {
    if (time_delta == 0) {
        return;
    }
    auto slew = [&](const DmxMotor* motor, float old, float& angle) {
        if (motor == nullptr) {
            return;
        }
        float rate = motor->GetSlewLimit();
        bool scaled = false;
        if (motor->GetSpeedChannel() > 0 && motor->GetSpeedChannel() <= (int)Nodes.size()) {
            rate *= (float)GetChannelValue(motor->GetSpeedChannel() - 1, false) / 255.0f;
            scaled = true;
        }
        // A speed channel scaling the rate to 0 means "don't move" (the
        // fixture's speed channel is at 0), not "unlimited"; only a slew
        // limit of 0 with no speed channel means instant movement.
        if (rate > 0.0f || scaled) {
            float limit = rate * (float)time_delta / 1000.0f;
            const float delta = angle - old;
            if (std::abs(delta) > limit) {
                angle = old + (delta < 0 ? -limit : limit);
            }
        }
    };
    slew(GetPanMotor(), st.pan_angle, pan);
    slew(GetTiltMotor(), st.tilt_angle, tilt);
}

int64_t DmxMovingHeadComm::GetPreviewMemoryMs() const {
    // Long enough for a motor to cross its range; a speed channel can slow
    // it to a crawl, so stop at a few seconds.
    constexpr int64_t kMaxMs = 5000;
    int64_t ms = 0;
    for (const DmxMotor* motor : { GetPanMotor(), GetTiltMotor() }) {
        if (motor == nullptr || motor->GetChannelCoarse() <= 0) {
            continue;
        }
        if (motor->GetSpeedChannel() > 0) {
            ms = kMaxMs;
        } else if (motor->GetSlewLimit() > 0.0f) {
            ms = std::max<int64_t>(ms, (int64_t)std::ceil(std::abs(motor->GetRangeOfMotion()) / motor->GetSlewLimit() * 1000.0f));
        }
    }
    if (dynamic_cast<const DmxColorAbilityWheel*>(color_ability.get()) != nullptr) {
        ms = std::max<int64_t>(ms, 1000);
    }
    return std::min(ms, kMaxMs);
}

void DmxMovingHeadComm::AdvancePreviewState(IModelPreview* preview) {
    PanTiltState& st = panTiltStates[preview->getName()];
    const uint32_t ms = preview->getCurrentFrameTime();
    if (ms == st.ms) {
        return;
    }
    const uint32_t delta = FrameDelta(st, ms);
    float pan = 0.0f;
    float tilt = 0.0f;
    TargetPanTilt(pan, tilt);
    SlewPanTilt(st, delta, pan, tilt);
    if (const auto* wheel = dynamic_cast<const DmxColorAbilityWheel*>(color_ability.get())) {
        if (wheel->IsValidModelSettings(this)) {
            (void)wheel->GetLook(Nodes, st.color_wheel_pos, delta);
        }
    }
    if (gobo_ability != nullptr && gobo_ability->IsValidModelSettings((int)Nodes.size())) {
        (void)gobo_ability->GetProjection(Nodes, st.gobo_angle, delta, ms);
    }
    if (prism_ability != nullptr && prism_ability->IsValidModelSettings((int)Nodes.size())) {
        (void)prism_ability->GetState(Nodes, st.prism_angle, delta);
    }
    st.NoteFrame(delta);
    st.ms = ms;
    st.pan_angle = pan;
    st.tilt_angle = tilt;
}
