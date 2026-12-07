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
#include "../render/RenderBuffer.h"
#include <array>
#include <cmath>
#include <memory>

static const int MAX_RGB_BALLS = 20;

// MSVC /fp:fast fuses sin/cos of one angle into a less precise sincos, which moves edge pixels;
// keep this precise so Windows matches clang and gcc.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma float_control(precise, on, push)
#endif
class RgbBalls
{
public:
    float _x;
    float _y;
    float _dx;
    float _dy;
    float _radius;
    float _t;
    float dir;
    float _angle;
    float _spd;
    int _colorindex;

    void Reset(float x, float y, float speed, float angle, float radius, int colorindex)
    {
        _angle = angle;
        _spd = speed;
        _x = x;
        _y = y;
        _dx = speed * cos(angle);
        _dy = speed * sin(angle);
        _radius = radius;
        _colorindex = colorindex;
        _t = (float)M_PI / 6.0;
        dir = 1.0f;
    }
    void updatePositionArc(int x, int y, int r)
    {
        _x = x + r * cos(_t);
        _y = y + r * sin(_t);
        _t += dir * (M_PI / 9.0);
        dir *= _t < M_PI / 6.0 || _t > (2 * M_PI) / 3 ? -1.0 : 1.0;
    }
    void updatePosition(float incr, int width, int height)
    {
        _x += _dx * incr;
        _x = _x > width ? 0 : _x;
        _x = _x < 0 ? width : _x;
        _y += _dy * incr;
        _y = _y > height ? 0 : _y;
        _y = _y < 0 ? height : _y;
    }

    void Bounce(int width, int height)
    {
        if (_x - _radius <= 0) {
            _dx = fabs(_dx);
            if (_dx < 0.2f) _dx = 0.2f;
        }
        if (_x + _radius >= width) {
            _dx = -fabs(_dx);
            if (_dx > -0.2f) _dx = -0.2f;
        }
        if (_y - _radius <= 0) {
            _dy = fabs(_dy);
            if (_dy < 0.2f) _dy = 0.2f;
        }
        if (_y + _radius >= height) {
            _dy = -fabs(_dy);
            if (_dy > -0.2f) _dy = -0.2f;
        }
    }
};
#if defined(_MSC_VER) && !defined(__clang__)
#pragma float_control(pop)
#endif

class MetaBall : public RgbBalls
{
public:
    float Equation(float x, float y) const
    {
        if ((x == _x) && (y == _y)) return 1;
        return (_radius / (sqrt(pow(x - _x, 2) + pow(y - _y, 2))));
    }
};

class CirclesRenderCache : public EffectRenderCache {
public:
    CirclesRenderCache() : metaType(false), numBalls(0) {
        balls = new RgbBalls[MAX_RGB_BALLS];
        metaballs = new MetaBall[MAX_RGB_BALLS];
    };
    virtual ~CirclesRenderCache() {
        delete [] balls;
        delete [] metaballs;
    };
    bool metaType;
    int numBalls;
    RgbBalls *balls;
    MetaBall *metaballs;
};

// Tier-2 immutable per-frame draw snapshot, produced by AdvanceState AFTER the
// ball simulation has been advanced for the frame (init, position integration,
// bounce).  The draw is a pure, RNG-free function of this state, so the serial
// and frame-parallel draw passes are byte-identical.  Only the Snapshottable
// (non-radial) modes produce one; radial / radial-3D are Pure (no snapshot).
struct CirclesFrameState : public EffectFrameState {
    std::array<RgbBalls, MAX_RGB_BALLS> balls;
    std::array<MetaBall, MAX_RGB_BALLS> metaballs;
    int numBalls = 0;
    bool metaType = false;
};

class CirclesEffect : public RenderableEffect
{
public:
    CirclesEffect(int id);
    virtual ~CirclesEffect();
    virtual void Render(Effect* effect, const SettingsMap& settings, RenderBuffer& buffer) override;
    // Tier-2: advance the ball simulation serially, then draw purely from the
    // returned snapshot (nullptr for the Pure radial modes - see GetFrameParallelism).
    virtual std::unique_ptr<EffectFrameState> AdvanceState(Effect* effect, const SettingsMap& settings, RenderBuffer& buffer) override;
    virtual FrameParallelism GetFrameParallelism(const SettingsMap& settings) const override;
    virtual bool needToAdjustSettings(const std::string& version) override;
    virtual void adjustSettings(const std::string& version, Effect* effect, bool removeDefaults = true) override;
    virtual bool AppropriateOnNodes() const override
    {
        return false;
    }

    static int sCountDefault;
    static int sCountMin;
    static int sCountMax;
    static int sSizeDefault;
    static int sSizeMin;
    static int sSizeMax;
    static int sSpeedDefault;
    static int sSpeedMin;
    static int sSpeedMax;
    static int sXCDefault;
    static int sYCDefault;
    static int sPosMin;
    static int sPosMax;
    static bool sBounceDefault;
    static bool sRadialDefault;
    static bool sPlasmaDefault;
    static bool sRadial3DDefault;
    static bool sBubblesDefault;
    static bool sLinearFadeDefault;

protected:
    virtual void OnMetadataLoaded() override;

    // Update ball positions in cache (without drawing). Returns the cache.
    // After this call, cache->balls or cache->metaballs have updated positions.
    CirclesRenderCache* UpdateCacheState(Effect* effect, const SettingsMap& SettingsMap, RenderBuffer& buffer);

    // Draw a frame's post-advance ball snapshot: ISPC fast path or CPU fallback.
    void RenderFromState(const SettingsMap& SettingsMap, RenderBuffer& buffer, const CirclesFrameState& fs);

    // CPU fallback rasteriser for a frame's ball snapshot.
    void RenderPixels(const SettingsMap& SettingsMap, RenderBuffer& buffer, const CirclesFrameState& fs,
                      bool plasma, bool fade, bool bubbles, bool bounce);

    void RenderMetaBalls(RenderBuffer& buffer, int numBalls, const MetaBall* metaballs);
    void RenderRadial(RenderBuffer& buffer, int start_x, int start_y, int radius,
                      int colorCnt, int number, bool radial_3D,
                      const int effectState);
    void RenderCirclesUpdate(RenderBuffer& buffer, int number, RgbBalls* effObjs, int circleSpeed);
};
