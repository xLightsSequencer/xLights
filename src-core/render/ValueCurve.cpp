/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <pugixml.hpp>
#include <mutex>
#include "ValueCurve.h"
#include "xLightsVersion.h"
#include "RenderContext.h"
#include "UtilFunctions.h"
#include "utils/AppCallbacks.h"
#include "media/AudioManager.h"
#include "utils/ExternalHooks.h"
#include "SequenceElements.h"

#include <log.h>

#include <cassert>
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>

AudioManager* ValueCurve::__audioManager = nullptr;
std::map<std::string, AudioManager*> ValueCurve::__altAudioManagers;
SequenceElements* ValueCurve::__sequenceElements = nullptr;

static bool IsStartEndLevelType(const std::string& type)
{
    return type == "Exponential Up" || type == "Exponential Down" ||
           type == "Logarithmic Up" || type == "Logarithmic Down" ||
           type == "Parabolic Down" || type == "Parabolic Up";
}

static std::string fmtVC(float v) {
    // Note: deliberately using snprintf rather than std::to_chars. The floating-point
    // overloads of std::to_chars are only available in Apple's libc++ starting with
    // macOS 13.3; xLights supports macOS 12, so using them causes a dyld "Symbol not
    // found" crash at launch on older systems.
    //
    // Three decimals so custom points keep their 1/VC_X_POINTS (0.005) x grid and finer
    // y, but a trailing zero is dropped so any value that fits in two decimals is
    // written exactly as before ("1.00", "0.50") and existing sequences don't churn.
    char buf[32];
    int n = std::snprintf(buf, sizeof(buf), "%.3f", v);
    if (n < 0) return {};
    if (static_cast<size_t>(n) >= sizeof(buf)) n = sizeof(buf) - 1;
    if (n > 0 && buf[n - 1] == '0') --n;
    return std::string(buf, n);
}

float ValueCurve::SafeParameter(size_t p, float v)
{
    float low;
    float high;
    ValueCurve::GetRangeParm(p, _type, low, high);

    if (low == MINVOID) low = _min;
    if (high == MAXVOID) high = _max;

    assert(_min != MINVOIDF);
    assert(_max != MAXVOIDF);

    return std::min(high, std::max(low, v));
}

float ValueCurve::Safe01(float v)
{
    return std::min(1.0f, std::max(0.0f, v));
}

void ValueCurve::GetRangeParm(int parm, const std::string& type, float& low, float &high)
{
    switch (parm)
    {
    case 1:
        ValueCurve::GetRangeParm1(type, low, high);
        break;
    case 2:
        ValueCurve::GetRangeParm2(type, low, high);
        break;
    case 3:
        ValueCurve::GetRangeParm3(type, low, high);
        break;
    case 4:
        ValueCurve::GetRangeParm4(type, low, high);
        break;
    default:
        break;
    }
}

void ValueCurve::GetParameterRange(int parm, float& low, float& high) const
{
    low = 0;
    high = 100;
    GetRangeParm(parm, _type, low, high);
    if (low == MINVOID) low = _min;
    if (high == MAXVOID) high = _max;
}

float ValueCurve::Denormalise(int parm, float value) const
{
    float low;
    float high;
    ValueCurve::GetRangeParm(parm, _type, low, high);

    if (low == MINVOID)
    {
        assert(_min != MINVOIDF);
        low = _min;
    }
    if (high == MAXVOID)
    {
        assert(_max != MAXVOIDF);
        high = _max;
    }

    float res = value;

    if (low != 0 || high != 100)
    {
        float range = high - low;
        res = value * range / 100.0 + low;
    }

    if (res < low) res = low;
    if (res > high) res = high;

    return res;
}

std::string ValueCurve::GetValueCurveFolder(const std::string& showFolder)
{
    if (showFolder == "") return "";

    std::string vcf = showFolder + "/valuecurves";
    std::error_code ec;
    if (!std::filesystem::exists(vcf, ec))
    {
        std::filesystem::create_directory(vcf, ec);
        if (!std::filesystem::exists(vcf, ec))
        {
            return "";
        }
    }
    return vcf;
}

void ValueCurve::ConvertToRealValues(float oldmin, float oldmax)
{
    float min = _min;
    _min = oldmin;
    float max = _max;
    _max = oldmax;

    _parameter1 = Denormalise(1, _parameter1);
    _parameter2 = Denormalise(2, _parameter2);
    _parameter3 = Denormalise(3, _parameter3);
    _parameter4 = Denormalise(4, _parameter4);

    _min = min;
    _max = max;
}

void ValueCurve::GetRangeParm1(const std::string& type, float& low, float &high)
{
    low = 0;
    high = 100;

    if (type == "Custom")
    {
        low = 1;
        high = 10;
    }
    else if (type == "Flat")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Random")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Ramp")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Ramp Up/Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Ramp Up/Down Hold")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Saw Tooth")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Timing Track Toggle") {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Timing Track Fade Fixed") {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Timing Track Fade Proportional") {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Music")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Inverted Music")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Music Trigger Fade")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Square")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Parabolic Down")
    {
    }
    else if (type == "Parabolic Up")
    {
    }
    else if (type == "Logarithmic Up")
    {
    }
    else if (type == "Logarithmic Down")
    {
    }
    else if (type == "Exponential Up")
    {
    }
    else if (type == "Exponential Down")
    {
    }
    else if (type == "Sine")
    {
    }
    else if (type == "Decaying Sine")
    {
    }
    else if (type == "Abs Sine")
    {
    }
}

void ValueCurve::GetRangeParm2(const std::string& type, float& low, float &high)
{
    low = 0;
    high = 100;

    if (type == "Custom")
    {
    }
    else if (type == "Flat")
    {
    }
    else if (type == "Random")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Ramp")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Ramp Up/Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Timing Track Toggle") {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Timing Track Fade Fixed") {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Timing Track Fade Proportional") {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Inverted Music")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Music")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Music Trigger Fade")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Ramp Up/Down Hold")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Saw Tooth")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Square")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Parabolic Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Parabolic Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Logarithmic Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Logarithmic Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Exponential Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Exponential Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Sine")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Decaying Sine")
    {
        //low = MINVOID;
        //high = MAXVOID;
    }
    else if (type == "Abs Sine")
    {
        low = MINVOID;
        high = MAXVOID;
    }
}

void ValueCurve::GetRangeParm3(const std::string& type, float& low, float &high)
{
    low = 0;
    high = 100;

    if (type == "Custom")
    {
    }
    else if (type == "Flat")
    {
    }
    else if (type == "Ramp")
    {
    }
    else if (type == "Ramp Up/Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Random")
    {
        low = 1;
        high = VC_X_POINTS;
    }
    else if (type == "Ramp Up/Down Hold")
    {
    }
    else if (type == "Saw Tooth")
    {
    }
    else if (type == "Square")
    {
    }
    else if (type == "Parabolic Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Parabolic Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Logarithmic Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Logarithmic Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Exponential Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Exponential Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Sine")
    {
    }
    else if (type == "Decaying Sine")
    {
    }
    else if (type == "Abs Sine")
    {
    }
    else if (type == "Music Trigger Fade")
    {
    }
    else if (type == "Music")
    {
        low = -100;
        high = 100;
    }
    else if (type == "Inverted Music")
    {
        low = -100;
        high = 100;
    }
    else if (type == "Timing Track Toggle") {
    }
    else if (type == "Timing Track Fade Fixed") {
        low = 1;
        high = 1000;
    }
    else if (type == "Timing Track Fade Proportional") {
        low = 1;
        high = 100;
    }
}

void ValueCurve::GetRangeParm4(const std::string& type, float& low, float &high)
{
    low = 0;
    high = 100;

    if (type == "Custom")
    {
    }
    else if (type == "Flat")
    {
    }
    else if (type == "Ramp")
    {
    }
    else if (type == "Random")
    {
    }
    else if (type == "Ramp Up/Down")
    {
    }
    else if (type == "Ramp Up/Down Hold")
    {
    }
    else if (type == "Saw Tooth")
    {
    }
    else if (type == "Square")
    {
    }
    else if (type == "Parabolic Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Parabolic Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Logarithmic Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Logarithmic Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Exponential Up")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Exponential Down")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Sine")
    {
        low = MINVOID;
        high = MAXVOID;
    }
    else if (type == "Decaying Sine")
    {
    }
    else if (type == "Music Trigger Fade")
    {
    }
    else if (type == "Timing Track Toggle") {
    }
    else if (type == "Timing Track Fade Fixed") {
    }
    else if (type == "Timing Track Fade Proportional") {
    }
    else if (type == "Abs Sine")
    {
        low = MINVOID;
        high = MAXVOID;
    }
}

void ValueCurve::Reverse()
{
    // Only reverse the time offset if a non zero value was used
    if (_timeOffset != 0)
    {
        _timeOffset = 100 - _timeOffset;
    }

    if (_type == "Custom")
    {
        for (auto& it : _values)
        {
            it.x = 1.0 - it.x;
        }
        _values.sort();
        if (_parameter1 == 1.0f) {
            _baseCustomValues = _values;
        }
    }
    else if (_type == "Ramp")
    {
        float p1 = GetParameter1();
        SetParameter1(GetParameter2());
        SetParameter2(p1);
    }
    else if (_type == "Ramp Up/Down")
    {
        float p1 = GetParameter1();
        SetParameter1(GetParameter3());
        SetParameter3(p1);
    }
    //else if (_type == "Logarithmic Up")
    //{
    //    float p1 = GetParameter1();
    //    float p2 = GetParameter2();
    //    SetType("Logarithmic Down");
    //    SetParameter1(100.0 - p1);
    //    SetParameter2(p2);
    //}
    //else if (_type == "Logarithmic Down")
    //{
    //    float p1 = GetParameter1();
    //    float p2 = GetParameter2();
    //    SetType("Logarithmic Up");
    //    SetParameter1(100.0 - p1);
    //    SetParameter2(p2);
    //}
    //else if (_type == "Exponential Up")
    //{
    //    float p1 = GetParameter1();
    //    float p2 = GetParameter2();
    //    SetType("Exponential Down");
    //    SetParameter1(100.0 - p1);
    //    SetParameter2(p2);
    //}
    //else if (_type == "Exponential Down")
    //{
    //    float p1 = GetParameter1();
    //    float p2 = GetParameter2();
    //    SetType("Exponential Up");
    //    SetParameter1(100.0 - p1);
    //    SetParameter2(p2);
    //}
    else if (_type == "Sine" || _type == "Abs Sine")
    {
        // y(x) = sin(x * 2pi * cycles + phase) reversed in time is another sine with phase pi - 2pi * cycles - phase
        // (|sin| has period pi, so the half cycle shift is not needed for Abs Sine)
        float p = (_type == "Sine" ? 50.0f : 0.0f) - 10.0f * GetParameter3() - GetParameter1();
        p = std::fmod(p, 100.0f);
        if (p < 0) p += 100.0f;
        SetParameter1(p);
    }
    else if (_type == "Square")
    {
        float p1 = GetParameter1();
        SetParameter1(GetParameter2());
        SetParameter2(p1);
    }
}

void ValueCurve::Flip()
{
    if (_type == "Custom")
    {
        for (auto& it : _values)
        {
            it.y = 1.0 - it.y;
        }
        if (_parameter1 == 1.0f) {
            _baseCustomValues = _values;
        }
    }
    else if (_type == "Ramp" || _type == "Saw Tooth" || _type == "Square" || _type == "Random")
    {
        SetParameter1(GetMin() + GetMax() - GetParameter1());
        SetParameter2(GetMin() + GetMax() - GetParameter2());
    }
    else if (_type == "Ramp Up/Down" || _type == "Ramp Up/Down Hold")
    {
        SetParameter1(GetMin() + GetMax() - GetParameter1());
        SetParameter2(GetMin() + GetMax() - GetParameter2());
        if (_type == "Ramp Up/Down")
        {
            SetParameter3(GetMin() + GetMax() - GetParameter3());
        }
    }
    else if (_type == "Flat")
    {
        SetParameter1(GetMin() + GetMax() - GetParameter1());
    }
    else if (_type == "Parabolic Down")
    {
        SetType("Parabolic Up");
        SetParameter2(GetMin() + GetMax() - GetParameter2());
    }
    else if (_type == "Parabolic Up")
    {
        SetType("Parabolic Down");
        SetParameter2(GetMin() + GetMax() - GetParameter2());
    }
    else if (_type == "Exponential Up")
    {
        SetType("Exponential Down");
    }
    else if (_type == "Exponential Down")
    {
        SetType("Exponential Up");
    }
    else if (_type == "Sine") {}
    else if (_type == "Logarithmic Up") {}
    else if (_type == "Logarithmic Down") {}
    else if (_type == "Music") {}
    else if (_type == "Inverted Music") {}
    else if (_type == "Music Trigger Fade") {}
    else if (_type == "Timing Track Toggle") {
    }
    else if (_type == "Timing Track Fade Fixed") {
    }
    else if (_type == "Timing Track Fade Proportional") {
    }
    else if (_type == "Decaying Sine") {}
    else if (_type == "Abs Sine") {}
    else { assert(false); }
}

// call this function from adjustSettings when a value curve has been changed to have a different divider ... it will convert the values to the equivalent and then you can serialise the value curve
void ValueCurve::ConvertDivider(int oldDivider, int newDivider)
{
    _parameter1 = (_parameter1 * (float)newDivider) / (float)oldDivider;
    _parameter2 = (_parameter2 * (float)newDivider) / (float)oldDivider;
    _parameter3 = (_parameter3 * (float)newDivider) / (float)oldDivider;
    _parameter4 = (_parameter4 * (float)newDivider) / (float)oldDivider;
    _min = (_min * (float)newDivider) / (float)oldDivider;
    _max = (_max * (float)newDivider) / (float)oldDivider;

    // values are 0-1 normalised so dont need to be converted
}

float ValueCurve::Normalise(int parm, float value)
{
    float low;
    float high;
    ValueCurve::GetRangeParm(parm, _type, low, high);

    if (low == MINVOID)
    {
        assert(_min != MINVOIDF);
        low = _min;
    }
    if (high == MAXVOID)
    {
        assert(_max != MAXVOIDF);
        high = _max;
    }

    float res = value;
    if (low != 0 || high != 100)
    {
        float range = high - low;
        res = (value - low) * 100 / range;
    }

    if (res < 0) res = 0;
    if (res > 100) res = 100;

    return res;
}

// unfixes the changed scale from whatever it is now to 0-100
void ValueCurve::UnFixChangedScale(float newmin, float newmax)
{
    if (newmin == 0 && newmax == 100) return;

    float oldrange = newmax - newmin;
    float newrange = 100 - 0;
    float mindiff = -newmin * newrange / oldrange;

    float min, max;
    GetRangeParm(1, _type, min, max);
    if (min == MINVOID)
    {
        _parameter1 = _parameter1 * newrange / oldrange + mindiff;
    }

    GetRangeParm(2, _type, min, max);
    if (min == MINVOID)
    {
        _parameter2 = _parameter2 * newrange / oldrange + mindiff;
    }

    GetRangeParm(3, _type, min, max);
    if (min == MINVOID && (!IsStartEndLevelType(_type) || _hasStartEndLevel))
    {
        _parameter3 = _parameter3 * newrange / oldrange + mindiff;
    }

    GetRangeParm(4, _type, min, max);
    if (min == MINVOID && (!IsStartEndLevelType(_type) || _hasStartEndLevel))
    {
        _parameter4 = _parameter4 * newrange / oldrange + mindiff;
    }
}

// fixes curves that were saved with the wrong scale
void ValueCurve::FixScale(int scale)
{
    float min, max;
    GetRangeParm(1, _type, min, max);
    if (min == MINVOID)
    {
        _parameter1 *= scale;
    }

    GetRangeParm(2, _type, min, max);
    if (min == MINVOID)
    {
        _parameter2 *= scale;
    }

    GetRangeParm(3, _type, min, max);
    if (min == MINVOID)
    {
        _parameter3 *= scale;
    }

    GetRangeParm(4, _type, min, max);
    if (min == MINVOID)
    {
        _parameter4 *= scale;
    }
}

// fixes the changed scale from 0-100 to whatever it is now
void ValueCurve::FixChangedScale(float newmin, float newmax, int divisor)
{
    if (newmin == 0 && newmax == 100 && divisor == 1) return;

    float newrange = newmax - newmin;
    float oldrange = 100 - 0;
    float mindiff = newmin - 0;

    float min, max;
    GetRangeParm(1, _type, min, max);
    if (min == MINVOID)
    {
        _parameter1 = (_parameter1 * newrange / oldrange + mindiff); // / divisor;
    }

    GetRangeParm(2, _type, min, max);
    if (min == MINVOID)
    {
        _parameter2 = (_parameter2 * newrange / oldrange + mindiff); // / divisor;
    }

    GetRangeParm(3, _type, min, max);
    if (min == MINVOID && (!IsStartEndLevelType(_type) || _hasStartEndLevel))
    {
        _parameter3 = (_parameter3 * newrange / oldrange + mindiff); // / divisor;
    }

    GetRangeParm(4, _type, min, max);
    if (min == MINVOID && (!IsStartEndLevelType(_type) || _hasStartEndLevel))
    {
        _parameter4 = (_parameter4 * newrange / oldrange + mindiff); // / divisor;
    }
}

void ValueCurve::ConvertChangedScale(float newmin, float newmax)
{
    if (newmin == _min && newmax == _max) return;

    float newrange = newmax - newmin;
    float oldrange = _max - _min;
    // Rescale a real-value parameter from the current [_min, _max] range
    // into [newmin, newmax]:
    //   new = (old - _min) * newrange / oldrange + newmin
    // The previous formula ((old * newrange / oldrange) + (newmin - _min))
    // was only correct when _min == 0, per the original author's comment.
    // Shrinking ranges (newrange < oldrange) are also valid — the rescale
    // is linear in both directions.

    float min, max;
    GetRangeParm(1, _type, min, max);
    if (min == MINVOID) {
        _parameter1 = (_parameter1 - _min) * newrange / oldrange + newmin;
    }

    GetRangeParm(2, _type, min, max);
    if (min == MINVOID) {
        _parameter2 = (_parameter2 - _min) * newrange / oldrange + newmin;
    }

    GetRangeParm(3, _type, min, max);
    if (min == MINVOID && (!IsStartEndLevelType(_type) || _hasStartEndLevel)) {
        _parameter3 = (_parameter3 - _min) * newrange / oldrange + newmin;
    }

    GetRangeParm(4, _type, min, max);
    if (min == MINVOID && (!IsStartEndLevelType(_type) || _hasStartEndLevel)) {
        _parameter4 = (_parameter4 - _min) * newrange / oldrange + newmin;
    }

    // Custom curve points: rescale y values the same way.
    if (_type == "Custom")
    {
        assert(_min != MINVOIDF);
        assert(_max != MAXVOIDF);
        for (auto& it : _values)
        {
            it.y = (it.y - _min) * newrange / oldrange + newmin;
        }
        if (_parameter1 == 1.0f) {
            _baseCustomValues = _values;
        } else {
            ReconstructBaseCustomValues();
        }
    }
}

void ValueCurve::RenderType()
{
    // dont render if we dont know our limits
    if (_min == MINVOIDF || _max == MAXVOIDF || _divisor == MAXVOID) return;

    float parameter1 = Normalise(1, _parameter1);
    float parameter2 = Normalise(2, _parameter2);
    float parameter3 = Normalise(3, _parameter3);
    float parameter4 = Normalise(4, _parameter4);

    if (_type != "Custom" && !(_type == "Random" && _hasPreloadedValues))
    {
        _values.clear();
    }
    if (_type == "Flat")
    {
        _values.push_back(vcSortablePoint(0.0f, parameter1 / 100.0, false));
        _values.push_back(vcSortablePoint(1.0f, parameter1 / 100.0, false));
    }
    else if (_type == "Ramp")
    {
        _values.push_back(vcSortablePoint(0.0f, parameter1 / 100.0, false));
        _values.push_back(vcSortablePoint(1.0f, parameter2 / 100.0, false));
    }
    else if (_type == "Ramp Up/Down")
    {
        _values.push_back(vcSortablePoint(0.0f, parameter1 / 100.0, false));
        _values.push_back(vcSortablePoint(0.5f, parameter2 / 100.0, false));
        _values.push_back(vcSortablePoint(1.0f, parameter3 / 100.0, false));
    }
    else if (_type == "Ramp Up/Down Hold")
    {
        _values.push_back(vcSortablePoint(0.0f, parameter1 / 100.0, false));
        _values.push_back(vcSortablePoint(0.5f - ((0.5f * parameter3) / 100.0), parameter2 / 100.0, false));
        _values.push_back(vcSortablePoint(0.5f + ((0.5f * parameter3) / 100.0), parameter2 / 100.0, false));
        _values.push_back(vcSortablePoint(1.0f, parameter1 / 100.0, false));
    }
    else if (_type == "Saw Tooth")
    {
        int count = _parameter3;
        if (count < 1)
        {
            count = 1;
        }
        float per = 1.0f / count;
        _values.push_back(vcSortablePoint(0.0f, parameter1 / 100.0, false));
        for (int i = 0; i < count; i++)
        {
            _values.push_back(vcSortablePoint(i * per + per / 2.0f, parameter2 / 100.0, false));
            _values.push_back(vcSortablePoint((i + 1) * per, parameter1 / 100.0, false));
        }
    }
    else if (_type == "Music")
    {
        // ???
    }
    else if (_type == "Inverted Music")
    {
        // ???
    }
    else if (_type == "Music Trigger Fade")
    {
        // ???
    }
    else if (_type == "Timing Track Toggle") {
    }
    else if (_type == "Timing Track Fade Fixed") {
    }
    else if (_type == "Timing Track Fade Proportional") {
    }
    else if (_type == "Square")
    {
        int count = _parameter3;
        if (count < 1)
        {
            count = 1;
        }
        float per = 1.0f / (2 * count);
        bool low = true;

        for (int i = 0; i < 2 * count; i++)
        {
            float f1 = (float)i * per - 0.0001f;
            float f2 = (float)i * per;
            if (vcSortablePoint::Normalise(f1) != vcSortablePoint::Normalise(f2))
            {
                f1 = (float)i * per;
                f2 = (float)i * per + 0.0001f;
            }
            if (low)
            {
                if (i != 0)
                {
                    _values.push_back(vcSortablePoint(f1, (float)parameter2 / 100.0, false));
                }
                _values.push_back(vcSortablePoint(f2, (float)parameter1 / 100.0, false));
            }
            else
            {
                _values.push_back(vcSortablePoint(f1, (float)parameter1 / 100.0, false));
                _values.push_back(vcSortablePoint(f2, (float)parameter2 / 100.0, false));
            }
            low = !low;
        }
        _values.push_back(vcSortablePoint(1.0f, parameter2 / 100.0, false));
    }
    else if (_type == "Parabolic Down")
    {
        int a = _parameter1;
        if (_parameter1 == 0)
        {
            a = 1;
        }
        // y = a(x-h)^2 + bx + k
        // h = 0.5
        // k = 0.0
        for (double i = 0.0; i <= 1.01; i += 0.05)
        {
            if (i > 1.0) i = 1.0;
            float y = a * (i - 0.5f) * (i - 0.5f) + parameter2 / 100.0;
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    wrapped = true;
                    y -= 1.0f;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            float fy = Safe01(y);
            if (_hasStartEndLevel) {
                float sn = parameter3 / 100.0f;
                float en = parameter4 / 100.0f;
                fy = Safe01(sn + fy * (en - sn));
            }
            _values.push_back(vcSortablePoint(i, fy, wrapped));
        }
    }
    else if (_type == "Parabolic Up")
    {
        int a = -1 * _parameter1;
        if (_parameter1 == 0)
        {
            a = -1;
        }
        // y = -1 * a(x-h)^2 + bx + k
        // h = 0.5
        // k = c
        for (double i = 0.0; i <= 1.01; i += 0.05)
        {
            if (i > 1.0) i = 1.0;
            float y = a * (i - 0.5f) * (i - 0.5f) + parameter2 / 100.0;
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    wrapped = true;
                    y -= 1.0f;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            float fy = Safe01(y);
            if (_hasStartEndLevel) {
                float sn = parameter3 / 100.0f;
                float en = parameter4 / 100.0f;
                fy = Safe01(sn + fy * (en - sn));
            }
            _values.push_back(vcSortablePoint(i, fy, wrapped));
        }
    }
    else if (_type == "Logarithmic Up")
    {
        // p1 rate
        float a = parameter1 / 25.0f;
        if (_parameter1 == 0)
        {
            a = 0.04f;
        }
        // y = log(ax - 1);
        for (double i = 0.0; i <= 1.01; i += 0.05)
        {
            if (i > 1.0) i = 1.0;
            float y = (parameter2 - 50.0) / 50.0 + log(a + a*i) + 1.0f;
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    wrapped = true;
                    y -= 1.0f;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            float fy = Safe01(y);
            if (_hasStartEndLevel) {
                float sn = parameter3 / 100.0f;
                float en = parameter4 / 100.0f;
                fy = Safe01(sn + fy * (en - sn));
            }
            _values.push_back(vcSortablePoint(i, fy, wrapped));
        }
    }
    else if (_type == "Logarithmic Down")
    {
        // p1 rate
        float a = parameter1 / 10.0f;
        if (_parameter1 == 0)
        {
            a = 0.1f;
        }
        // y = 1.0+ -2^(ax-1.0);
        for (double i = 0.0; i <= 1.01; i += 0.05)
        {
            if (i > 1.0) i = 1.0;
            float y = (parameter2 - 50.0) / 50.0 + 1.5f + -1 * exp2(a * i - 1.0f);
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    wrapped = true;
                    y -= 1.0f;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            float fy = Safe01(y);
            if (_hasStartEndLevel) {
                float sn = parameter3 / 100.0f;
                float en = parameter4 / 100.0f;
                fy = Safe01(sn + fy * (en - sn));
            }
            _values.push_back(vcSortablePoint(i, fy, wrapped));
        }
    }
    else if (_type == "Exponential Up")
    {
        // p1 rate
        float a = parameter1 / 10.0f;
        if (_parameter1 == 0)
        {
            a = 0.1f;
        }
        // y = 1.0+ -2^(ax-1.0);
        for (double i = 0.0; i <= 1.01; i += 0.05)
        {
            if (i > 1.0) i = 1.0;
            float y = (parameter2 - 50.0) / 50.0 + (exp(a*i) - 1.0) / (exp(a) - 1.0);
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    wrapped = true;
                    y -= 1.0f;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            float fy = Safe01(y);
            if (_hasStartEndLevel) {
                float sn = parameter3 / 100.0f;
                float en = parameter4 / 100.0f;
                fy = Safe01(sn + fy * (en - sn));
            }
            _values.push_back(vcSortablePoint(i, fy, wrapped));
        }
    }
    else if (_type == "Exponential Down")
    {
        // p1 rate
        float a = parameter1 / 10.0f;
        if (_parameter1 == 0)
        {
            a = 0.1f;
        }
        // y = 1.0+ -2^(ax-1.0);
        for (double i = 0.0; i <= 1.01; i += 0.05)
        {
            if (i > 1.0) i = 1.0;
            float y = (parameter2 - 50.0) / 50.0 + 1.0 - (exp(a*i) - 1.0) / (exp(a) - 1.0);
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    wrapped = true;
                    y -= 1.0f;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            float fy = Safe01(y);
            if (_hasStartEndLevel) {
                float sn = parameter3 / 100.0f;
                float en = parameter4 / 100.0f;
                fy = Safe01(sn + fy * (en - sn));
            }
            _values.push_back(vcSortablePoint(i, fy, wrapped));
        }
    }
    else if (_type == "Sine")
    {
        // p1 - offset in cycle
        // p2 - maxy
        // p3 - cycles
        // one cycle = 2* PI
        static const double pi2 = 6.283185307;
        float maxx = pi2 * std::max(parameter3 / 10.0f, 0.1f);
        for (double i = 0.0; i <= 1.01; i += 0.025)
        {
            if (i > 1.0) i = 1.0;
            float r = i * maxx + ((parameter1 * pi2) / 100.0f);
            float y = (parameter4 - 50.0) / 50.0 + (sin(r) * (std::max(parameter2, 1.0f) / 200.0f)) + 0.5f;
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    wrapped = true;
                    y -= 1.0f;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            _values.push_back(vcSortablePoint(i, Safe01(y), wrapped));
        }
    }
    else if (_type == "Decaying Sine")
    {
        // p1 - offset in cycle
        // p2 - maxy
        // p3 - cycles
        // one cycle = 2* PI
        static const double pi2 = 6.283185307;
        float maxx = pi2 * std::max((float)_parameter3 / 10.0f, 0.1f);
        for (double i = 0.0; i <= 1.01; i += 0.025)
        {
            if (i > 1.0) i = 1.0;

            float r = i * maxx + (((float)_parameter1 * pi2) / 100.0f);
            float exponent = exp(-0.1 * i * maxx);
            float y = ((float)_parameter4 - 50.0) / 50.0 + (exponent * cos(r) * (std::max((float)_parameter2, 1.0f) / 200.0f)) + 0.5f;
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    wrapped = true;
                    y -= 1.0f;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            _values.push_back(vcSortablePoint(i, Safe01(y), wrapped));
        }
    }
    else if (_type == "Random")
    {
        if (!_hasPreloadedValues)
        {
            // p1 - minimum
            // p2 - maximum
            // p3 - points
            float min = parameter1 / 100.0;
            float max = parameter2 / 100.0;
            int points = std::round(Denormalise(3, parameter3));

            // Deterministic stream seeded from the curve's identity — shapes
            // drawn from rand() made renders differ run to run.
            uint64_t rngSeed = 0xCBF29CE484222325ULL;
            auto seedMix = [&rngSeed](const void* d, size_t n) {
                const uint8_t* p = static_cast<const uint8_t*>(d);
                for (size_t i = 0; i < n; i++) {
                    rngSeed ^= p[i];
                    rngSeed *= 0x100000001B3ULL;
                }
            };
            seedMix(_id.data(), _id.size());
            seedMix(&_parameter1, sizeof(_parameter1));
            seedMix(&_parameter2, sizeof(_parameter2));
            seedMix(&_parameter3, sizeof(_parameter3));
            auto next01 = [&rngSeed]() {
                rngSeed += 0x9E3779B97F4A7C15ULL;
                uint64_t z = rngSeed;
                z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
                z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
                z ^= z >> 31;
                return (z >> 11) * (1.0 / 9007199254740992.0);
            };

            if (points == 1)
            {
                float value = next01() * (max - min) + min;
                _values.push_back(vcSortablePoint(0.0f, value, false));
                _values.push_back(vcSortablePoint(1.0f, value, false));
            }
            else
            {
                float value = next01() * (max - min) + min;
                _values.push_back(vcSortablePoint(0.0f, value, false));
                value = next01() * (max - min) + min;
                _values.push_back(vcSortablePoint(1.0f, value, false));

                for (int i = 2; i < points; i++)
                {
                    float x = vcSortablePoint::Normalise(next01());
                    while (IsSetPoint(x))
                    {
                        x = vcSortablePoint::Normalise(next01());
                    }
                    value = next01() * (max - min) + min;
                    _values.push_back(vcSortablePoint(x, value, false));
                }
            }
        }
    }
    else if (_type == "Abs Sine")
    {
        // p1 - offset in cycle
        // p2 - maxy
        // p3 - cycles
        // one cycle = 2* PI
        static const double pi2 = 6.283185307;
        float maxx = pi2 * std::max(parameter3 / 10.0f, 0.1f);
        for (double i = 0.0; i <= 1.01; i += 0.025)
        {
            if (i > 1.0) i = 1.0;
            float r = i * maxx + ((parameter1 * pi2) / 100.0f);
            float y = (parameter4 - 50.0) / 50.0 + (std::abs(sin(r) * (std::max(parameter2, 1.0f) / 100.0f)));
            bool wrapped = false;
            if (_wrap)
            {
                while (y > 1.0f)
                {
                    y -= 1.0f;
                    wrapped = true;
                }
                while (y < 0.0f)
                {
                    wrapped = true;
                    y += 1.0f;
                }
            }
            _values.push_back(vcSortablePoint(i, Safe01(y), wrapped));
        }
    }
    else if (_type == "Custom")
    {
        if (_parameter1 < 1.0f) {
            _parameter1 = 1.0f;
        } else if (_parameter1 > 10.0f) {
            _parameter1 = 10.0f;
        }
        int cycles = std::round(_parameter1);
        if (cycles < 1) cycles = 1;
        if (cycles > 10) cycles = 10;

        if (cycles == 1) {
            if (_baseCustomValues.empty() && !_values.empty()) {
                _baseCustomValues = _values;
            } else if (!_baseCustomValues.empty()) {
                _values = _baseCustomValues;
            }
        } else {
            if (_baseCustomValues.empty() && !_values.empty()) {
                _baseCustomValues = _values;
            }
            _values.clear();
            for (int i = 0; i < cycles; ++i) {
                for (const auto& pt : _baseCustomValues) {
                    float newX = (pt.x + i) / (float)cycles;
                    _values.push_back(vcSortablePoint(newX, pt.y, pt.wrapped));
                }
            }
            _values.sort();
        }
    }
    _values.sort();
}

ValueCurve::ValueCurve(const std::string& id, float min, float max, const std::string type, float parameter1, float parameter2, float parameter3, float parameter4, bool wrap, float divisor, const std::string& timingTrack, const std::string& filterLabelText, bool isFilterLabelRegex)
{
    _type = type;
    _id = id;
    _min = min;
    _max = max;
    _wrap = wrap;
    _realValues = true;
    _divisor = divisor;
    _timingTrack = timingTrack;
    _filterLabelText = filterLabelText;
    _isFilterLabelRegex = isFilterLabelRegex;
    assert(_divisor == 1 || _divisor == 10 || _divisor == 100);
    _timeOffset = 0;
    _parameter1 = SafeParameter(1, parameter1);
    _parameter2 = SafeParameter(2, parameter2);
    _parameter3 = SafeParameter(3, parameter3);
    _parameter4 = SafeParameter(4, parameter4);
    _active = false;
    RenderType();
}

void ValueCurve::ClearCachedOffsets()
{
    _cachedTimingTrack.clear();
    _cachedStartMS = -1;
    _cachedEndMS = -1;
    _cachedOffsets.clear();
}

void ValueCurve::SetDefault(float min, float max, int divisor)
{
    ClearCachedOffsets();
    _type = "Flat";
    _baseCustomValues.clear();
    if (min != MINVOIDF)
    {
        _min = min;
    }
    if (max != MAXVOIDF)
    {
        _max = max;
    }
    _timingTrack = "";
    _audioTrackName = "";
    _filterLabelText = "";
    _isFilterLabelRegex = false;
    _parameter1 = 0;
    _parameter2 = 0;
    _parameter3 = 0;
    _parameter4 = 0;
    _timeOffset = 0;
    _active = false;
    _wrap = false;
    _realValues = true;
    _hasStartEndLevel = false;
    if (divisor != MAXVOID)
    {
        _divisor = divisor;
    }
    assert(_divisor == 1 || _divisor == 10 || _divisor == 100);

    RenderType();
}

ValueCurve::ValueCurve(const std::string& s)
{
    _min = MINVOIDF;
    _max = MAXVOIDF;
    _divisor = 1;
    _timingTrack = "";
    _audioTrackName = "";
    _filterLabelText = "";
    _isFilterLabelRegex = false;
    SetDefault();
    Deserialise(s);
}

namespace {
std::string EscapePipe(std::string s) {
    Replace(s, "|", "&#124;");
    return s;
}

std::string UnescapePipe(std::string s) {
    Replace(s, "&#124;", "|");
    return s;
}
}

void ValueCurve::Deserialise(const std::string& s, bool holdminmax)
{
    ClearCachedOffsets();
    if (s == "")
    {
        SetDefault(0, 100);
        _active = false;
    }
    else if (s.find('|') == std::string::npos)
    {
        SetDefault(0, 100);
        _active = false;
        _id = s;
    }
    else
    {
        _realValues = false;
        _active = true;
        _values.clear();
        _baseCustomValues.clear();
        _hasPreloadedValues = false;
        _hasStartEndLevel = false;
        _type = "Flat";
        _parameter1 = 0.0f;
        _parameter2 = 0.0f;
        _parameter3 = 0.0f;
        _parameter4 = 0.0f;
        _timeOffset = 0;
        _wrap = false;
        _timingTrack = "";
        _filterLabelText = "";
        _isFilterLabelRegex = false;

        float oldmin = _min;
        float oldmax = _max;

        std::string parse = s;
        while (!parse.empty()) {
            size_t idx = parse.find('|');
            std::string vs = (idx != std::string::npos) ? parse.substr(0, idx) : parse;
            if (idx != std::string::npos) {
                parse.erase(0, idx + 1);
            } else {
                parse.clear();
            }
            idx = vs.find('=');
            if (idx != std::string::npos) {
                SetSerialisedValue(vs.substr(0, idx), vs.substr(idx + 1));
            }
        }

        // if we are asked to hold min max then we are just going to use the ones we deserialised and assume parms are all ok
        // this is generally only done when loading an xvc file ... particularly an old one
        if (!holdminmax)
        {
            // This converts curves from the 0-100 to the real scale
            if (_active && !_realValues)
            {
                if (_min == 0 && _max == 100 && _divisor == 1)
                {
                    // no rescaling needed
                    _realValues = true;
                }
                else if (oldmin != MINVOIDF)
                {
                    if (_min != 0 || _max != 100)
                    {
                        // use the scale in the file if it wasnt 0-100
                        FixChangedScale(_min, _max, _divisor);
                    }
                    else
                    {
                        if (oldmin != 0 || oldmax != 100 || _divisor != 1)
                        {
                            // otherwise use the scale of this VC ... this is not great ... if the VC range has been expanded then
                            // it isnt going to convert correctly

                            // this is actually checking for something 2018.23 or newer
                            // this should be updated every release by 1 until we decide to change a slider range for the first time
                            // at that point we are going to need to force people to go back to a version after 2017.24 but before the
                            // first version with the change
                            if (!::IsVersionOlder("2018.46", xlights_version_string))
                            {
                                static std::string warnedfile = "";

                                std::string seqName = __sequenceElements ? __sequenceElements->GetRenderContext()->GetShowDirectory() : "";
                                if (!seqName.empty() && warnedfile != seqName)
                                {
                                    warnedfile = seqName;
                                    DisplayWarning("Sequence contains value curves that cannot be converted automatically. Please open and save this sequence in v2018.23 before proceeding.");
                                }
                            }
                            FixChangedScale(oldmin, oldmax, _divisor);
                        }
                    }
                    _realValues = true;
                }
            }

            // This converts curves to the new scale when a parameters range has been expanded ... but only if it was already real values
            if (_active && _realValues && ((oldmin != MINVOIDF && oldmin != _min) || (oldmax != MAXVOIDF && oldmax != _max)))
            {
                ConvertChangedScale(oldmin, oldmax);
            }

            if (oldmin != MINVOIDF) _min = oldmin;
            if (oldmax != MAXVOIDF) _max = oldmax;
        }

        if (_type == "Custom")
        {
            ReconstructBaseCustomValues();
        }

        RenderType();
    }
}

std::string ValueCurve::Serialise()
{
    std::string res = "";

    if (IsActive())
    {
        assert(_min != MINVOIDF);
        assert(_max != MAXVOIDF);

        res += "Active=TRUE|";
        res += "Id=" + _id + "|";
        if (_type != "Flat")
        {
            res += "Type=" + _type + "|";
        }
        res += "Min=" + fmtVC(_min) + "|";
        res += "Max=" + fmtVC(_max) + "|";
        if (_timingTrack != "") {
            res += "TT=" + EscapePipe(_timingTrack) + "|";
        }
        if (_audioTrackName != "") {
            res += "AT=" + EscapePipe(_audioTrackName) + "|";
        }
        if (_filterLabelText != "") {
            res += "FT=" + EscapePipe(_filterLabelText) + "|";
        }
        if (_isFilterLabelRegex) {
            res += "FLR=Y|";
        }
        if (_parameter1 != 0)
        {
            res += "P1=" + fmtVC(_parameter1) + "|";
        }
        if (_parameter2 != 0)
        {
            res += "P2=" + fmtVC(_parameter2) + "|";
        }
        if (_hasStartEndLevel)
        {
            res += "SE=Y|";
            res += "P3=" + fmtVC(_parameter3) + "|";
            res += "P4=" + fmtVC(_parameter4) + "|";
        }
        else
        {
            if (_parameter3 != 0)
            {
                res += "P3=" + fmtVC(_parameter3) + "|";
            }
            if (_parameter4 != 0)
            {
                res += "P4=" + fmtVC(_parameter4) + "|";
            }
        }
        if (_timeOffset != 0)
        {
            res += "TO=" + std::to_string(_timeOffset) + "|";
        }
        if (_wrap)
        {
            res += "WRAP=TRUE|";
        }
        if (_realValues)
        {
            res += "RV=TRUE|";
        }
        if (_type == "Custom")
        {
            RemoveExcessCustomPoints();
            res += "Values=";
            for (auto it = _values.begin(); it != _values.end(); ++it)
            {
                res += fmtVC(it->x) + ":" + fmtVC(it->y);
                if (std::next(it) != _values.end())
                {
                    res += ";";
                }
            }
            res += "|";
        }
        else if (_type == "Random")
        {
            // Persist the generated random values so they survive deserialization
            // without being re-randomized on every frame
            res += "Values=";
            for (auto it = _values.begin(); it != _values.end(); ++it)
            {
                res += fmtVC(it->x) + ":" + fmtVC(it->y);
                if (std::next(it) != _values.end())
                {
                    res += ";";
                }
            }
            res += "|";
        }
    }
    else
    {
        res += "Active=FALSE|";
    }
    return res;
}

void ValueCurve::LoadXVC(const std::string& fn)
{
    if (!FileExists(fn)) {
        DisplayError("Failure loading value curve file " + fn + ".");
        return;
    }
    pugi::xml_document doc;
    pugi::xml_parse_result result = doc.load_file(fn.c_str());

    if (result)
    {
        pugi::xml_node root = doc.document_element();

        if (root && std::string_view(root.name()) == "valuecurve")
        {
            std::string data = root.attribute("data").as_string();

            // Add any valuecurve version conversion logic here
            // Source version will be the program version that created the custom model

            Deserialise(data, true);

            if (GetId() == "ID_VALUECURVE_XVC")
            {
                // this should already have the 0-100 scale
            }
            else
            {
                // need to fudge it
                float min = GetMin();
                float max = GetMax();
                SetLimits(0, 100);
                FixChangedScale(min, max, 1);
            }

            SetActive(true);
            if (_type == "Custom")
            {
                ReconstructBaseCustomValues();
            }
        }
        else
        {
            DisplayError("Failure loading value curve file " + fn + ".");
        }
    }
    else
    {
        DisplayError("Failure loading value curve file " + fn + ".");
    }
}

void ValueCurve::SaveXVC(const std::string& filename)
{
    spdlog::info("Saving to xvc file {}.", filename);

    std::ofstream f(filename);
    if (!f.is_open())
    {
        DisplayError("Unable to create file " + filename + ". " + strerror(errno) + "\n");
        return;
    }

    bool active = IsActive();
    std::string id = GetId();
    if (id == "") SetId("Dummy");
    SetActive(true);

    f << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<valuecurve \n";
    ValueCurve vc(Serialise());
    vc.SetId("ID_VALUECURVE_XVC");
    vc.SetLimits(0, 100);
    vc.UnFixChangedScale(GetMin(), GetMax());
    f << "data=\"" << vc.Serialise() << "\" ";
    f << "SourceVersion=\"" << xlights_version_string << "\" ";
    f << " >\n";
    f << "</valuecurve>";
    f.close();
    SetActive(active);
    SetId(id);
}

void ValueCurve::SetSerialisedValue(const std::string &k, const std::string &s)
{
    if (k == "Id") {
        _id = s;
    } else if (k == "Active") {
        if (s == "FALSE") {
            _active = false;
        } else {
            // it should already be true
            assert(_active == true);
        }
    } else if (k == "Type") {
        _type = s;
    }
    else if (k == "TT") {
        _timingTrack = UnescapePipe(s);
    } else if (k == "AT") {
        _audioTrackName = UnescapePipe(s);
    } else if (k == "FT") {
        _filterLabelText = UnescapePipe(s);
    } else if (k == "FLR") {
        _isFilterLabelRegex = (s == "Y");
    } else if (k == "Min") {
        _min = std::strtof(s.c_str(), nullptr);
    } else if (k == "Max") {
        _max = std::strtof(s.c_str(), nullptr);
    } else if (k == "P1") {
        _parameter1 = std::strtof(s.c_str(), nullptr);
    } else if (k == "TO") {
        _timeOffset = std::strtol(s.c_str(), nullptr, 10);
    } else if (k == "WRAP") {
        _wrap = true;
    } else if (k == "RV") {
        _realValues = true;
    } else if (k == "P2") {
        _parameter2 = std::strtof(s.c_str(), nullptr);
    } else if (k == "SE") {
        _hasStartEndLevel = true;
    } else if (k == "P3") {
        _parameter3 = std::strtof(s.c_str(), nullptr);
    } else if (k == "P4") {
        _parameter4 = std::strtof(s.c_str(), nullptr);
    } else if (k == "Values") {
        std::string parse = s;
        while (!parse.empty()) {
            size_t idx = parse.find(';');
            std::string vs = (idx != std::string::npos) ? parse.substr(0, idx) : parse;
            if (idx != std::string::npos) {
                parse.erase(0, idx + 1);
            } else {
                parse.clear();
            }
            idx = vs.find(':');
            if (idx != std::string::npos) {
                float x = std::strtof(vs.substr(0, idx).c_str(), nullptr);
                float y = std::strtof(vs.substr(idx + 1).c_str(), nullptr);

                _values.push_back(vcSortablePoint(x, y, false));
            }
        }
        if (!_values.empty()) {
            _hasPreloadedValues = true;
        }
    }

    _values.sort();
}

void ValueCurve::SetType(std::string type)
{
    _hasPreloadedValues = false;
    if (type != "Custom" && _type != type) {
        _baseCustomValues.clear();
    }
    _type = type;
    RenderType();
}

void ValueCurve::ChangeType(const std::string& type)
{
    if (type == _type) return;

    SetType(type);
    _hasStartEndLevel = IsStartEndLevelType(type);
    if (!type.starts_with("Timing Track")) SetTimingTrack("");
    if (type != "Music" && type != "Inverted Music" && type != "Music Trigger Fade") SetAudioTrack("");

    // In percent of each parameter's range, the same values as ValueCurveDialog::OnChoice1Select.
    struct Start {
        const char* type;
        float percent[4];
    };
    static const Start starts[] = {
        { "Ramp Up/Down", { 0, 100, 0, 0 } },
        { "Ramp Up/Down Hold", { 0, 100, 80, 0 } },
        { "Saw Tooth", { 0, 100, 2, 0 } },
        { "Square", { 0, 100, 1, 0 } },
        { "Parabolic Down", { 4, 0, 0, 100 } },
        { "Parabolic Up", { 4, 100, 0, 100 } },
        { "Logarithmic Up", { 4, 100, 0, 100 } },
        { "Logarithmic Down", { 15, 50, 0, 100 } },
        { "Exponential Up", { 100, 50, 0, 100 } },
        { "Exponential Down", { 100, 50, 0, 100 } },
        { "Sine", { 75, 100, 10, 50 } },
        { "Abs Sine", { 0, 100, 10, 50 } },
        { "Decaying Sine", { 75, 100, 10, 50 } },
        { "Random", { 0, 100, 5, 0 } },
        { "Custom", { 0, 0, 0, 0 } },
        { "Music", { 0, 100, 50, 0 } },
        { "Inverted Music", { 0, 100, 50, 0 } },
        { "Music Trigger Fade", { 0, 100, 50, 10 } },
        { "Timing Track Toggle", { 0, 100, 0, 0 } },
        { "Timing Track Fade Fixed", { 0, 100, 0, 0 } },
        { "Timing Track Fade Proportional", { 0, 100, 0, 0 } },
    };
    const auto start = std::find_if(std::begin(starts), std::end(starts), [&type](const Start& s) { return type == s.type; });
    if (start != std::end(starts)) {
        SetParameter1(Denormalise(1, start->percent[0]));
        SetParameter2(Denormalise(2, start->percent[1]));
        SetParameter3(Denormalise(3, start->percent[2]));
        SetParameter4(Denormalise(4, start->percent[3]));
    } else {
        SetParameter1(_parameter1);
        SetParameter2(0);
        SetParameter3(0);
        SetParameter4(0);
    }

    if (type == "Ramp") {
        SetParameter2(GetParameter1_100() < 50 ? _max : _min);
    } else if (type == "Timing Track Fade Fixed") {
        SetParameter3(10);
    } else if (type == "Timing Track Fade Proportional") {
        SetParameter3(50);
    } else if (type == "Custom" && _values.empty()) {
        SetValueAt(0.0f, 0.5f);
        SetValueAt(1.0f, 0.5f);
    }
}

float ValueCurve::GetScaledValue(float offset) const
{
    assert(_min != MINVOIDF);
    assert(_max != MAXVOIDF);
    return (_min + (_max - _min) * offset) / _divisor;
}

float ValueCurve::GetOutputValueAt(float offset, long startMS, long endMS)
{
    assert(_min != MINVOIDF);
    assert(_max != MAXVOIDF);
    return _min + (_max - _min) * GetValueAt(offset, startMS, endMS);
}

float ValueCurve::GetOutputValueAtDivided(float offset, long startMS, long endMS)
{
    assert(_min != MINVOIDF);
    assert(_max != MAXVOIDF);
    return (_min + (_max - _min) * GetValueAt(offset, startMS, endMS)) / _divisor;
}

float ValueCurve::GetMaxValueDivided()
{
    // Sample on the VC_X_POINTS grid that curve points are normalised to, so a
    // point-based curve's peak is hit exactly rather than interpolated past.
    const int samples = (int)VC_X_POINTS;
    float max = GetOutputValueAtDivided(0.0f, 0, 5000);
    for (int i = 1; i <= samples; ++i) {
        max = std::max(max, GetOutputValueAtDivided((float)i / samples, 0, 5000));
    }
    return max;
}

float ValueCurve::ApplyGain(float value, int gain) const
{
    float v = (100.0 + gain) * value / 100.0;
    if (v > 1.0) v = 1.0;
    return v;
}

int ValueCurve::GetPriorTimingMark(const std::string& timingTrack, int time, bool startsOnly, const std::string& filterLabelText, bool isFilterLabelRegex) {
    auto te = __sequenceElements->GetTimingElement(timingTrack);
    if (te != nullptr) {
        auto el = te->GetEffectLayer(0);
        if (el != nullptr) {
            if (startsOnly) {
                auto e = el->GetEffectBeforeTime(time, filterLabelText, isFilterLabelRegex);
                if (e != nullptr) {
                    return e->GetStartTimeMS();
                }
            }
            else {
                auto e = el->GetEffectBeforeTime(time, filterLabelText, isFilterLabelRegex);
                if (e != nullptr) {
                    if (e->GetEndTimeMS() < time) {
                        return e->GetEndTimeMS();
                    }
                    else {
                        return e->GetStartTimeMS();
                    }
                }
            }
        }
    }

    return -1;
}

int ValueCurve::GetSubsequentTimingMark(const std::string& timingTrack, int time, bool startsOnly, const std::string& filterLabelText, bool isFilterLabelRegex) {
    auto te = __sequenceElements->GetTimingElement(timingTrack);
    if (te != nullptr) {
        auto el = te->GetEffectLayer(0);
        if (el != nullptr) {
            if (startsOnly) {
                auto e = el->GetEffectAfterTime(time, filterLabelText, isFilterLabelRegex);
                if (e != nullptr) {
                    return e->GetStartTimeMS();
                }
            }
            else {
                auto e = el->GetEffectAtTime(time, filterLabelText, isFilterLabelRegex);
                if (e != nullptr) {
                    return e->GetEndTimeMS();
                }
                else {
                    auto e = el->GetEffectAfterTime(time, filterLabelText, isFilterLabelRegex);
                    if (e != nullptr) {
                        return e->GetStartTimeMS();
                    }
                }
            }
        }
    }
    return -1;
}

std::vector<double> ValueCurve::GetTimingMarkOffsets(long startMS, long endMS) const {
    std::vector<double> offsets;
    if (_timingTrack.empty()) {
        return offsets;
    }
    if (__sequenceElements == nullptr) {
        return offsets;
    }
    auto te = __sequenceElements->GetTimingElement(_timingTrack);
    if (te == nullptr) {
        return offsets;
    }
    auto el = te->GetEffectLayer(0);
    if (el == nullptr) {
        return offsets;
    }

    offsets.push_back(0.0);
    for (int i = 0; i < el->GetEffectCount(); ++i) {
        Effect* e = el->GetEffect(i);
        long tStart = e->GetStartTimeMS();
        long tEnd = e->GetEndTimeMS();
        if (tStart > startMS && tStart < endMS) {
            offsets.push_back((double)(tStart - startMS) / (endMS - startMS));
        }
        if (tEnd > startMS && tEnd < endMS) {
            offsets.push_back((double)(tEnd - startMS) / (endMS - startMS));
        }
    }
    offsets.push_back(1.0);

    std::sort(offsets.begin(), offsets.end());
    offsets.erase(std::unique(offsets.begin(), offsets.end(), [](double a, double b) {
        return std::abs(a - b) < 1e-5;
    }), offsets.end());

    return offsets;
}

std::vector<double> ValueCurve::GetTimingMarkOffsetsCached(long startMS, long endMS) {
    if (_cachedTimingTrack != _timingTrack || _cachedStartMS != startMS || _cachedEndMS != endMS) {
        _cachedOffsets = GetTimingMarkOffsets(startMS, endMS);
        _cachedTimingTrack = _timingTrack;
        _cachedStartMS = startMS;
        _cachedEndMS = endMS;
    }
    return _cachedOffsets;
}

std::vector<double> ValueCurve::GetResampledOffsets(long startMS, long endMS, int cycles) {
    if (cycles < 1) cycles = 1;
    if (cycles > 10) cycles = 10;
    std::vector<double> offsets = GetTimingMarkOffsetsCached(startMS, endMS);
    std::vector<double> resampled(cycles + 1, 0.0);
    resampled[cycles] = 1.0;
    if (offsets.size() < 2) {
        for (int i = 1; i < cycles; ++i) {
            resampled[i] = (double)i / cycles;
        }
        return resampled;
    }
    for (int i = 1; i < cycles; ++i) {
        double target = (double)i / cycles;
        auto it = std::lower_bound(offsets.begin(), offsets.end(), target);
        double val = 0.0;
        if (it == offsets.end()) {
            val = offsets.back();
        } else if (it == offsets.begin()) {
            val = offsets.front();
        } else {
            double val1 = *it;
            double val2 = *(it - 1);
            if (std::abs(val1 - target) < std::abs(val2 - target)) {
                val = val1;
            } else {
                val = val2;
            }
        }
        resampled[i] = std::max(resampled[i - 1], std::min(1.0, val));
    }
    return resampled;
}

float ValueCurve::GetValueAt(float offset, long startMS, long endMS)
{
    float res = 0.0f;

    // Resolve which audio manager to use for this curve
    AudioManager* _am = _audioTrackName.empty() ? __audioManager : GetAltAudio(_audioTrackName);

    // "Music Trigger Fade" is the one type that lazily populates _values inside
    // GetValueAt (it needs the audio manager, unavailable at setup). That
    // push_back - and the point interpolation that reads _values later in this
    // same call - is a data race when GetValueAt runs concurrently on the same
    // curve (e.g. the parallel gap-fill in PixelBufferClass::GetMixedColor, or
    // any effect that evaluates a value curve inside its own parallel_for).
    // Serialize this type; held for the whole call so populate + read are
    // consistent. Other types either set res directly or read a _values list
    // that was populated serially in RenderType(), so they need no lock.
    std::unique_lock<std::mutex> mtfLock;
    if (_type == "Music Trigger Fade") {
        static std::mutex mtfMutex;
        mtfLock = std::unique_lock<std::mutex>(mtfMutex);
    }

    // If we are music trigger fade and we dont have values ... calculate them on the fly
    if (_type == "Music Trigger Fade") {
        // Just generate what we need on the fly
        if (_am != nullptr && _values.size() == 0) {
            float min = (GetParameter1() - _min) / (_max - _min);
            float max = (GetParameter2() - _min) / (_max - _min);
            int frameMS = _am->GetFrameInterval();
            int fadeFrames = GetParameter4();
            float yperFrame = (max - min) / fadeFrames;
            float perPoint = vcSortablePoint::perPoint();
            int msperPoint = perPoint * (endMS - startMS);
            if (msperPoint < frameMS) msperPoint = frameMS;
            if (yperFrame <= 0) yperFrame = 0.0001f;

            // build what is esentially a sawtooth curve which peaks when audio exceeds the level or drops when it doesnt.
            // this could hpothetically create 2 points per frame

            float runningy = min;

            // this just ensures the curve is complete
            _values.push_back(vcSortablePoint(0, min, _wrap));

            for (long time = startMS; time < endMS; time += msperPoint) {

                float x = vcSortablePoint::Normalise((float)(time - startMS) / (float)(endMS - startMS));
                float prex = vcSortablePoint::Normalise((float)(time - startMS - msperPoint) / (float)(endMS - startMS));

                // find the maximum of any intervening frames
                float f = 0.0;
                for (long ms = time; ms < time + msperPoint; ms += frameMS) {
                    auto pf = _am->GetFrameData("", ms + frameMS);
                    if (pf != nullptr) {
                        if (pf->max > f) {
                            f = pf->max;
                        }
                    }
                }

                if (f * 100.0 > GetParameter3()) {
                    if (time == startMS) {
                        runningy = max;
                        _values.back().y = runningy;
                    }
                    else if (runningy != max) {
                        _values.push_back(vcSortablePoint(x, runningy, _wrap));
                        runningy = max;
                        _values.push_back(vcSortablePoint(x, runningy, _wrap));
                    }
                }
                else {
                    if (runningy <= min) {
                        // do nothing
                        runningy = min;
                    }
                    else {
                        if (runningy == max) {
                            if (_values.back().x < prex || _values.back().y != runningy) {
                                _values.push_back(vcSortablePoint(prex, runningy, _wrap));
                            }
                        }
                        runningy -= yperFrame;
                        if (runningy <= min) {
                            runningy = min;
                            _values.push_back(vcSortablePoint(x, runningy, _wrap));
                        }
                    }
                }
            }
            // this just ensures the curve is complete
            _values.push_back(vcSortablePoint(1.0, runningy, _wrap));
        }
    }

    if (_type == "Timing Track Toggle") {
        float min = (GetParameter1() - _min) / (_max - _min);
        float max = (GetParameter2() - _min) / (_max - _min);
        bool up = false;
        long time = (float)startMS + offset * (endMS - startMS);
        int next = GetSubsequentTimingMark(_timingTrack, startMS - 1, true, _filterLabelText, _isFilterLabelRegex);
        if (next != -1) {
            while (next != -1 && next <= time) {
                up = !up;
                next = GetSubsequentTimingMark(_timingTrack, next + 1, false, _filterLabelText, _isFilterLabelRegex);
            }
        }

        if (up) {
            res = max;
        }
        else {
            res = min;
        }
    }
    else if (_type == "Timing Track Fade Fixed") {
        float min = (GetParameter1() - _min) / (_max - _min);
        float max = (GetParameter2() - _min) / (_max - _min);
        long time = (float)startMS + offset * (endMS - startMS);
        int prior = GetPriorTimingMark(_timingTrack, time + 1, true, _filterLabelText, _isFilterLabelRegex);
        if (prior == -1) {
            res = min;
        }
        else {
            int frame = (time - prior) / __sequenceElements->GetFrameMS();
            int fadeFrames = GetParameter3();
            if (frame < fadeFrames) {
                res = min + (max - min) * (((float)fadeFrames - (float)frame) / (float)fadeFrames);
            }
            else {
                res = min;
            }
        }
    }
    else if (_type == "Timing Track Fade Proportional") {
        float min = (GetParameter1() - _min) / (_max - _min);
        float max = (GetParameter2() - _min) / (_max - _min);
        long time = (float)startMS + offset * (endMS - startMS);
        int prior = GetPriorTimingMark(_timingTrack, time + 1, true, _filterLabelText, _isFilterLabelRegex);
        if (prior == -1) {
            res = min;
        }
        else {
            int next = GetSubsequentTimingMark(_timingTrack, time + 1, false, _filterLabelText, _isFilterLabelRegex);
            if (next == -1) {
                res = min;
            }
            else {
                int frame = (time - prior) / __sequenceElements->GetFrameMS();
                int fadeFrames = (((next - prior) / __sequenceElements->GetFrameMS()) * GetParameter3()) / 100;
                if (frame < fadeFrames) {
                    res = min + (max - min) * (((float)fadeFrames - (float)frame) / (float)fadeFrames);
                }
                else {
                    res = min;
                }
            }
        }
    }
    else if (_type == "Music" || _type == "Inverted Music") {
        if (_am != nullptr) {
            long time = (float)startMS + offset * (endMS - startMS);
            float f = 0.0;
            auto pf = _am->GetFrameData("", time);
            if (pf != nullptr) {
                f = ApplyGain(pf->max, GetParameter3());
                if (_type == "Inverted Music") {
                    f = 1.0 - f;
                }
            }

            float min = (GetParameter1() - _min) / (_max - _min);
            float max = (GetParameter2() - _min) / (_max - _min);
            res = min + f * (max - min);
        }
    }
    else {
        if (_values.size() < 2) return 1.0f;
        if (!_active) return 1.0f;

        if (offset < 0.0f) offset = 0.0;
        if (offset > 1.0f) offset = 1.0;

        float alignedOffset = offset;
        if (_type == "Custom" && _parameter1 > 1.0f && !_timingTrack.empty()) {
            int cycles = std::round(_parameter1);
            if (cycles < 1) cycles = 1;
            if (cycles > 10) cycles = 10;
            if (cycles > 1) {
                std::vector<double> resampledOffsets = GetResampledOffsets(startMS, endMS, cycles);
                if (resampledOffsets.size() > 1) {
                    int j = 0;
                    auto it = std::upper_bound(resampledOffsets.begin(), resampledOffsets.end(), (double)offset);
                    if (it == resampledOffsets.end()) {
                        j = (int)resampledOffsets.size() - 2;
                    } else {
                        j = std::distance(resampledOffsets.begin(), it) - 1;
                        if (j < 0) j = 0;
                    }
                    double o_j = resampledOffsets[j];
                    double o_j1 = resampledOffsets[j+1];
                    double frac = 0.0;
                    if (o_j1 > o_j) {
                        frac = (offset - o_j) / (o_j1 - o_j);
                    }
                    alignedOffset = (j + frac) / (float)cycles;
                    if (alignedOffset > 1.0f) alignedOffset = 1.0f;
                }
            }
        }

        float queryOffset = alignedOffset + (float)_timeOffset / 100;
        if (queryOffset > 1.0) queryOffset -= 1.0;
        if (queryOffset < 0.0) queryOffset = 0.0;

        vcSortablePoint last = _values.front();
        auto it = _values.begin();
        ++it;

        while (it != _values.end() && it->x < queryOffset) {
            last = *it;
            ++it;
        }

        if (it == _values.end()) {
            res = _values.back().y;
        }
        else if (it->x == last.x) {
            // this should not be possible
            res = it->y;
        }
        else {
            if (it->x == queryOffset) {
                res = it->y;
            }
            else if (it->IsWrapped() != last.IsWrapped()) {
                res = it->y;
            }
            else {
                res = last.y + (it->y - last.y) * (queryOffset - last.x) / (it->x - last.x);
            }
        }
    }

    if (res < 0.0f) {
        res = 0.0f;
    }
    if (res > 1.0f) {
        res = 1.0f;
    }

    return res;
}

bool ValueCurve::IsSetPoint(float offset)
{
    auto it = _values.begin();
    while (it != _values.end() && *it <= offset)
    {
        if (*it == offset)
        {
            return true;
        }
        ++it;
    }

    return false;
}

void ValueCurve::DeletePoint(float offset)
{
    if (GetPointCount() > 2)
    {
        auto it = _values.begin();
        while (it != _values.end() && *it <= offset)
        {
            if (*it == offset)
            {
                _values.remove(*it);
                break;
            }
            ++it;
        }
    }

    if (_type == "Custom" && _parameter1 == 1.0f) {
        _baseCustomValues = _values;
    }
}

void ValueCurve::RemoveExcessCustomPoints()
{
    if (_values.size() < 3)
        return;
    // go through list and remove middle points where 3 in a row have the same value
    auto it1 = _values.begin();
    auto it2 = it1;
    ++it2;
    auto it3 = it2;
    ++it3;

    while (it1 != _values.end() && it2 != _values.end() && it3 != _values.end())
    {
        if (it1->y == it2->y && it2->y == it3->y)
        {
            _values.erase(it2);
            it2 = it1;
            ++it2;
            it3 = it2;
            ++it3;
        }
        else
        {
            ++it1;
            ++it2;
            ++it3;
        }
    }
}

void ValueCurve::SetValueAt(float offset, float value, bool force)
{
    auto it = _values.begin();
    while (it != _values.end() && *it <= offset)
    {
        if (*it == offset && !force)
        {
            _values.remove(*it);
            break;
        }
        ++it;
    }
    _values.push_back(vcSortablePoint(offset, value, false));
    _values.sort();

    if (_type == "Custom" && _parameter1 == 1.0f) {
        _baseCustomValues = _values;
    }
}

void ValueCurve::SetWrap(bool wrap)
{
    _wrap = wrap;

    if (!_wrap)
    {
        for (auto it = _values.begin(); it != _values.end(); ++it)
        {
            it->ClearWrap();
        }
    }

    RenderType();
}

float ValueCurve::GetParameter1_100() const
{
    float range = _max - _min;
    return (GetParameter1() - _min) * 100 / range;
}

float ValueCurve::FindMinPointLessThan(float point) const
{
    float res = 0.0;

    for (const auto& it : _values)
    {
        if (it.x < point)
        {
            res = it.x + (1.0 / VC_X_POINTS);
        }
    }

    return vcSortablePoint::Normalise(res);
}

float ValueCurve::FindMaxPointGreaterThan(float point) const
{
    float res = 1.0;

    for (const auto& it : _values)
    {
        if (it.x > point)
        {
            res = it.x - (1.0 / VC_X_POINTS);
            break;
        }
    }

    return vcSortablePoint::Normalise(res);
}

bool ValueCurve::NearCustomPoint(float x, float y) const
{
    for (const auto& it : _values) {
        if (it.IsNear(x, y)) {
            return true;
        }
    }

    return false;
}

float ValueCurve::GetPointAt(float x) const
{
    for (const auto& it : _values) {
        if (it.x == x)
            return it.y;
    }

    return 0.0;
}

void ValueCurve::SetPointAt(float x, float y)
{
    for (auto& it : _values) {
        if (it.x == x) {
            it.y = y;
            break;
        }
    }

    if (_type == "Custom" && _parameter1 == 1.0f) {
        _baseCustomValues = _values;
    }
}

void ValueCurve::ScaleAndOffsetValues(float scale, int offset)
{
    if (offset == 0 && abs(scale - 1.0) < 0.0001) {
        return;
    }
    
    auto ScaleVal = [&](float val, float range) -> float {
        const float valScaled = val * range;
        float newVal = (valScaled * (scale * _divisor)) + (offset * _divisor);
        newVal = std::min(newVal, _max);
        newVal = std::max(newVal, _min);
        return newVal / range;
    };

    std::vector<int> parametersToScale;
    if (_type == "Custom") {
        // custom values are 0-1, so we need to scale them
        float range = _max - _min;
        if (std::abs(range) <= std::numeric_limits<float>::epsilon()) {
            assert(false); // shouldn't be zero
            return;
        }
        for (auto& it : _values) {
            it.y = ScaleVal(it.y, range);
        }
        if (_parameter1 == 1.0f) {
            _baseCustomValues = _values;
        } else {
            ReconstructBaseCustomValues();
        }
    } else if (_type == "Flat") {
        parametersToScale.push_back(1);
    } else if (_type == "Ramp" || _type == "Ramp Up/Down Hold" || _type == "Saw Tooth" || _type == "Square" || _type == "Random" || _type == "Music" || _type == "Inverted Music" || 
               _type == "Music Trigger Fade" || _type == "Timing Track Toggle" || _type == "Timing Track Fade Fixed" || _type == "Timing Track Fade Proportional") {
        parametersToScale.push_back(1);
        parametersToScale.push_back(2);
    } else if (_type == "Ramp Up/Down") {
        parametersToScale.push_back(1);
        parametersToScale.push_back(2);
        parametersToScale.push_back(3);
    } else if (_type == "Parabolic Down" || _type == "Parabolic Up" || _type == "Logarithmic Up" || _type == "Logarithmic Down" || _type == "Exponential Up" || _type == "Exponential Down") {
        parametersToScale.push_back(2);
    } else if (_type == "Sine" || _type == "Abs Sine" || _type == "Decaying Sine") {
        parametersToScale.push_back(4);
    } else {
        parametersToScale.push_back(1);
        parametersToScale.push_back(2);
        parametersToScale.push_back(3);
        parametersToScale.push_back(4);
    }
    //_parameter1 are min to max
    for (int param : parametersToScale) {
        switch (param) {
        case 1:
            _parameter1 = ScaleVal(_parameter1, 1.0F);
            break;
        case 2:
            _parameter2 = ScaleVal(_parameter2, 1.0F);
            break;
        case 3:
            _parameter3 = ScaleVal(_parameter3, 1.0F);
            break;
        case 4:
            _parameter4 = ScaleVal(_parameter4, 1.0F);
            break;
        }
    }    
}

void ValueCurve::ReconstructBaseCustomValues() {
    _baseCustomValues.clear();
    int totalPoints = _values.size();
    float cycles = _parameter1;
    if (cycles < 1.0f) cycles = 1.0f;
    if (cycles > 10.0f) cycles = 10.0f;
    int c = std::round(cycles);
    if (c < 1) c = 1;
    if (c > 10) c = 10;

    if (c == 1 || totalPoints == 0) {
        _baseCustomValues = _values;
    } else {
        int N = totalPoints / c;
        if (N < 2) N = 2; // custom curves always have at least 2 points (0.0 and 1.0)
        
        int count = 0;
        for (const auto& pt : _values) {
            if (count >= N) break;
            float newX = pt.x * c;
            if (newX > 1.0f) newX = 1.0f;
            _baseCustomValues.push_back(vcSortablePoint(newX, pt.y, pt.wrapped));
            count++;
        }
        _baseCustomValues.sort();
    }
}
