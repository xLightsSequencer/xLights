/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "TendrilEffect.h"

#include "../render/Effect.h"
#include "../render/RenderBuffer.h"
#include "UtilClasses.h"
#include "media/AudioManager.h"

#include <cmath>
#include <algorithm>

#include "../../include/tendril-16.xpm"
#include "../../include/tendril-24.xpm"
#include "../../include/tendril-32.xpm"
#include "../../include/tendril-48.xpm"
#include "../../include/tendril-64.xpm"

// The spring/friction simulation feeds its float state back every frame, so it is sensitive to the
// last bit. Strict FP (no fast-math reassociation, no fused multiply-add) keeps it identical
// across compilers and CPUs.
#if defined(__GNUC__) && !defined(__clang__)
// GCC has no float_control. Release builds use -ffast-math, so turn it (and fused multiply-add) off here.
#pragma GCC optimize("no-fast-math", "fp-contract=off")
#else
#pragma float_control(precise, on)
#if defined(__clang__)
// MSVC does not know this pragma.
#pragma STDC FP_CONTRACT OFF
#endif
#endif

#define wrdebug(...)

TendrilNode::TendrilNode(float x_, float y_)
{
    x = x_;
    y = y_;
    vx = 0;
    vy = 0;
}

xlPoint TendrilNode::Point()
{
    return xlPoint(rint(x) ,rint(y));
}

ATendril::~ATendril()
{
    while (_nodes.size() != 0) {
        TendrilNode* p = _nodes.front();
        _nodes.pop_front();
        if (p != nullptr) {
            delete p;
        }
    }
}

ATendril::ATendril(RenderBuffer& buffer, float friction, int size, float dampening, float tension, float spring, const xlPoint& start)
{
    _size = 60;
    if (size > 0) {
        _size = size;
    }
    _dampening = 0.25f;
    if (dampening >= 0) {
        _dampening = dampening;
    }
    _tension = 0.98f;
    if (tension >= 0) {
        _tension = tension;
    }
    _spring = 0;
    if (spring >= 0) {
        _spring = spring;
    }
    _friction = 0.5f;
    if (friction >= 0) {
        _friction = friction + ((float)buffer.rand01()) * 0.01f - 0.005f;
    } else {
        _friction = _friction + ((float)buffer.rand01()) * 0.01f - 0.005f;
    }

    _nodes.clear();
    for (size_t i = 0; i < _size; ++i) {
        TendrilNode* node = new TendrilNode(start.x, start.y);
        if (node != nullptr) {
            _nodes.push_back(node);
        }
    }
}

void ATendril::Update(const xlPoint& target, int tunemovement, int width, int height)
{
    if (_lastWidth == -1)
        _lastWidth = width;
    if (_lastHeight == -1)
        _lastHeight = height;

    float spring = _spring;
    TendrilNode* node = _nodes.front();
    if (node != nullptr) {

        // if the buffer size has changed add/substract movement accordingly
        int xSign = width == _lastWidth ? 0 : (width - _lastWidth) / std::abs(width - _lastWidth);
        int ySign = height == _lastHeight ? 0 : (height - _lastHeight) / std::abs(height - _lastHeight);
        if (node->vx == 0) {
            node->vx += xSign * (float)(width - _lastWidth) * 2.0 * tunemovement / 20.0;
        } else {
            node->vx *= 1.0 + (float)(width - _lastWidth) * 2.0 * tunemovement / 20.0;
            if (node->vx == 0)
                node->vx = 0.01 * xSign;
        }
        if (node->vy == 0) {
            node->vy += ySign * (float)(height - _lastHeight) * 2.0 * tunemovement / 20.0;
        } else {
            node->vy *= 1.0 + (float)(height - _lastHeight) * 2.0 * tunemovement / 20.0;
            if (node->vy == 0)
                node->vy = 0.01 * ySign;
        }

        node->vx += (target.x - node->x) * spring;
        node->vy += (target.y - node->y) * spring;

        TendrilNode* prev = nullptr;
        for (const auto& ci : _nodes) {
            node = ci;
            if (prev != nullptr) {
                node->vx += (prev->x - node->x) * spring;
                node->vy += (prev->y - node->y) * spring;
                node->vx += prev->vx * _dampening;
                node->vy += prev->vy * _dampening;
            }
            node->vx *= _friction;
            node->vy *= _friction;
            node->x += node->vx;
            node->y += node->vy;
            if (node->x < -1 * width) {
                node->x = -1 * width;
            }
            if (node->x > 2 * width) {
                node->x = 2 * width;
            }
            if (node->y < -1 * height) {
                node->y = -1 * height;
            }
            if (node->y > 2 * height) {
                node->y = 2 * height;
            }
            prev = node;
            spring *= _tension;
        }
    }
    _lastWidth = width;
    _lastHeight = height;
}

void ATendril::Draw(RenderBuffer& buffer, xlColor colour, int thickness)
{
    if (_nodes.size() < 3) return;

    // Evaluate a quadratic Bezier at parameter t
    auto bezier = [](float t, float p0, float p1, float p2) -> float {
        float mt = 1.0f - t;
        return mt * mt * p0 + 2.0f * mt * t * p1 + t * t * p2;
    };

    float radius = thickness * 0.5f;

    // Draw a quadratic Bezier segment by stamping AA circles along the curve.
    // This naturally handles joins and tight turns with consistent width.
    // skipFirst: avoid double-stamping shared endpoints between chained segments
    auto drawSegment = [&](float x0, float y0, float cx, float cy, float x1, float y1, bool skipFirst) {
        int steps = std::max(4, (int)(std::max(std::abs(x1 - x0), std::abs(y1 - y0)) * 2 + 1));
        int start = skipFirst ? 1 : 0;
        float px = x0, py = y0;
        for (int i = start; i <= steps; ++i) {
            float t = (float)i / steps;
            float nx = bezier(t, x0, cx, x1);
            float ny = bezier(t, y0, cy, y1);
            if (thickness <= 1) {
                if (i > 0) {
                    buffer.DrawAALine(px, py, nx, ny, colour);
                }
            } else {
                buffer.DrawAACircle(nx, ny, radius, colour);
            }
            px = nx;
            py = ny;
        }
    };

    float x0 = _nodes.front()->x;
    float y0 = _nodes.front()->y;

    auto ci = _nodes.begin();
    ++ci; // move to second node

    auto ci_second_last = _nodes.end();
    --ci_second_last;
    --ci_second_last;

    bool first = true;
    for (; ci != ci_second_last; ++ci) {
        TendrilNode* a = *ci;
        auto cinext = ci;
        ++cinext;
        TendrilNode* b = *cinext;
        float ex = (a->x + b->x) * 0.5f;
        float ey = (a->y + b->y) * 0.5f;
        drawSegment(x0, y0, a->x, a->y, ex, ey, !first);
        first = false;
        x0 = ex;
        y0 = ey;
    }

    TendrilNode* a = *ci;
    TendrilNode* b = *(++ci);
    drawSegment(x0, y0, a->x, a->y, b->x, b->y, true);
}

xlPoint ATendril::LastLocation()
{
    TendrilNode* last = _nodes.back();
    if (last != nullptr) {
        return last->Point();
    }
    return xlPoint(0, 0);
}

Tendril::~Tendril()
{
    while (_tendrils.size() != 0) {
        ATendril* p = _tendrils.front();
        _tendrils.pop_front();
        if (p != nullptr) {
            delete p;
        }
    }
}

Tendril::Tendril(RenderBuffer& buffer, float friction, int trails, int size, float dampening, float tension, float springbase, float springincr, const xlPoint& start)
{
    float sb = 0.45f;
    if (springbase >= 0) {
        sb = springbase;
    }
    float si = 0.025f;
    if (springincr >= 0) {
        si = springincr;
    }
    int t = 10;
    if (trails > 0) {
        t = trails;
    }

    _tendrils.clear();
    for (int i = 0; i < t; i++) {
        float aspring = sb + si * ((float)i / (float)t);
        ATendril* at = new ATendril(buffer, friction, size, dampening, tension, aspring, start);
        if (at != nullptr) {
            _tendrils.push_back(at);
        }
    }
}

void Tendril::UpdateRandomMove(RenderBuffer& buffer, int tunemovement, int width, int height)
{
    if (tunemovement < 1) {
        tunemovement = 1;
    }

    int minx = -1 * width / 4;
    int miny = -1 * height / 4;
    int maxx = width + width / 4;
    int maxy = height + height / 4;
    int minmovex = -1 * width * 2 * tunemovement / 20;
    int minmovey = -1 * height * 2 * tunemovement / 20;
    int maxmovex = width * 2 * tunemovement / 20;
    int maxmovey = height * 2 * tunemovement / 20;

    ATendril* t = _tendrils.front();
    if (t != nullptr) {
        xlPoint current = t->LastLocation();

        int realminmovex = minmovex;
        if (minmovex < 0) {
            realminmovex = -1 * std::min(current.x, minmovex * -1);
        }
        int realmaxmovex = maxmovex;
        if (maxmovex > 0) {
            realmaxmovex = std::min(maxx - current.x, maxmovex);
        }
        int realminmovey = minmovey;
        if (minmovey < 0) {
            realminmovey = -1 * std::min(current.y, minmovey * -1);
        }
        int realmaxmovey = maxmovey;
        if (maxmovey > 0) {
            realmaxmovey = std::min(maxy - current.y, maxmovey);
        }

        int xmove = -1 * realminmovex + realmaxmovex;
        int ymove = -1 * realminmovey + realmaxmovey;
        int x = 0;
        if (xmove > 0) {
            x = buffer.randInt(0, xmove - 1) + realminmovex;
        }
        int y = 0;
        if (ymove > 0) {
            y = buffer.randInt(0, ymove - 1) + realminmovey;
        }

        current.x = current.x + x;
        current.y = current.y + y;

        if (current.x < minx) {
            current.x = minx;
        }
        if (current.x > maxx) {
            current.x = maxx;
        }
        if (current.y < miny) {
            current.y = miny;
        }
        if (current.y > maxy) {
            current.y = maxy;
        }
        Update(current, tunemovement, width, height);
    }
}

void Tendril::Update(const xlPoint& target, int tunemovement, size_t width, size_t height)
{
    for (const auto& ci : _tendrils) {
        ci->Update(target, tunemovement, width, height);
    }
}

void Tendril::Update(int x, int y, int tunemovement, size_t width, size_t height)
{
    xlPoint pt(x,y);
    Update(pt, tunemovement, width, height);
}

void Tendril::Draw(RenderBuffer& buffer, xlColor colour, int thickness)
{
    for (const auto& ci : _tendrils) {
        ci->Draw(buffer, colour, thickness);
    }
}

// Fallback defaults (used until OnMetadataLoaded replaces them with Tendril.json values).
std::string TendrilEffect::sMovementDefault = "Circle";
int TendrilEffect::sTuneMovementDefault = 10;
int TendrilEffect::sTuneMovementMin = 0;
int TendrilEffect::sTuneMovementMax = 20;
int TendrilEffect::sThicknessDefault = 3;
int TendrilEffect::sThicknessMin = 1;
int TendrilEffect::sThicknessMax = 20;
int TendrilEffect::sFrictionDefault = 10;
int TendrilEffect::sDampeningDefault = 10;
int TendrilEffect::sTensionDefault = 20;
int TendrilEffect::sTrailsDefault = 1;
int TendrilEffect::sLengthDefault = 60;
int TendrilEffect::sSpeedDefault = 10;
int TendrilEffect::sXOffsetDefault = 0;
int TendrilEffect::sXOffsetMin = -100;
int TendrilEffect::sXOffsetMax = 100;
int TendrilEffect::sYOffsetDefault = 0;
int TendrilEffect::sYOffsetMin = -100;
int TendrilEffect::sYOffsetMax = 100;
int TendrilEffect::sManualXDefault = 0;
int TendrilEffect::sManualXMin = 0;
int TendrilEffect::sManualXMax = 100;
int TendrilEffect::sManualYDefault = 0;
int TendrilEffect::sManualYMin = 0;
int TendrilEffect::sManualYMax = 100;

TendrilEffect::TendrilEffect(int id) : RenderableEffect(id, "Tendril", tendril_16, tendril_24, tendril_32, tendril_48, tendril_64)
{
}

TendrilEffect::~TendrilEffect()
{
}

void TendrilEffect::OnMetadataLoaded()
{
    sMovementDefault = GetStringDefault("Tendril_Movement", sMovementDefault);
    sTuneMovementDefault = GetIntDefault("Tendril_TuneMovement", sTuneMovementDefault);
    sTuneMovementMin = (int)GetMinFromMetadata("Tendril_TuneMovement", sTuneMovementMin);
    sTuneMovementMax = (int)GetMaxFromMetadata("Tendril_TuneMovement", sTuneMovementMax);
    sThicknessDefault = GetIntDefault("Tendril_Thickness", sThicknessDefault);
    sThicknessMin = (int)GetMinFromMetadata("Tendril_Thickness", sThicknessMin);
    sThicknessMax = (int)GetMaxFromMetadata("Tendril_Thickness", sThicknessMax);
    sFrictionDefault = GetIntDefault("Tendril_Friction", sFrictionDefault);
    sDampeningDefault = GetIntDefault("Tendril_Dampening", sDampeningDefault);
    sTensionDefault = GetIntDefault("Tendril_Tension", sTensionDefault);
    sTrailsDefault = GetIntDefault("Tendril_Trails", sTrailsDefault);
    sLengthDefault = GetIntDefault("Tendril_Length", sLengthDefault);
    sSpeedDefault = GetIntDefault("Tendril_Speed", sSpeedDefault);
    sXOffsetDefault = GetIntDefault("Tendril_XOffset", sXOffsetDefault);
    sXOffsetMin = (int)GetMinFromMetadata("Tendril_XOffset", sXOffsetMin);
    sXOffsetMax = (int)GetMaxFromMetadata("Tendril_XOffset", sXOffsetMax);
    sYOffsetDefault = GetIntDefault("Tendril_YOffset", sYOffsetDefault);
    sYOffsetMin = (int)GetMinFromMetadata("Tendril_YOffset", sYOffsetMin);
    sYOffsetMax = (int)GetMaxFromMetadata("Tendril_YOffset", sYOffsetMax);
    sManualXDefault = GetIntDefault("Tendril_ManualX", sManualXDefault);
    sManualXMin = (int)GetMinFromMetadata("Tendril_ManualX", sManualXMin);
    sManualXMax = (int)GetMaxFromMetadata("Tendril_ManualX", sManualXMax);
    sManualYDefault = GetIntDefault("Tendril_ManualY", sManualYDefault);
    sManualYMin = (int)GetMinFromMetadata("Tendril_ManualY", sManualYMin);
    sManualYMax = (int)GetMaxFromMetadata("Tendril_ManualY", sManualYMax);
}

void TendrilEffect::Render(Effect* effect, const SettingsMap& SettingsMap, RenderBuffer& buffer)
{
    float oset = buffer.GetEffectTimeIntervalPosition();
    Render(buffer,
           SettingsMap.Get("CHOICE_Tendril_Movement", sMovementDefault),
           GetValueCurveInt("Tendril_TuneMovement", sTuneMovementDefault, SettingsMap, oset, sTuneMovementMin, sTuneMovementMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()),
           SettingsMap.GetInt("TEXTCTRL_Tendril_Speed", sSpeedDefault),
           GetValueCurveInt("Tendril_Thickness", sThicknessDefault, SettingsMap, oset, sThicknessMin, sThicknessMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()),
           SettingsMap.GetFloat("TEXTCTRL_Tendril_Friction", sFrictionDefault) / 20 * 0.2 + 0.4,   // 0.4->0.6 but on screen 0-20: def 0.5
           SettingsMap.GetFloat("TEXTCTRL_Tendril_Dampening", sDampeningDefault) / 20 * 0.5,        // 0->0.5 but on screen 0-20: def 0.25
           SettingsMap.GetFloat("TEXTCTRL_Tendril_Tension", sTensionDefault) / 39 * 0.039 + 0.96, // 0.960->0.999 but on screen 0->39: def 0.980
           SettingsMap.GetInt("TEXTCTRL_Tendril_Trails", sTrailsDefault),
           SettingsMap.GetInt("TEXTCTRL_Tendril_Length", sLengthDefault),
           GetValueCurveInt("Tendril_XOffset", sXOffsetDefault, SettingsMap, oset, sXOffsetMin, sXOffsetMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()),
           GetValueCurveInt("Tendril_YOffset", sYOffsetDefault, SettingsMap, oset, sYOffsetMin, sYOffsetMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()),
           GetValueCurveInt("Tendril_ManualX", sManualXDefault, SettingsMap, oset, sManualXMin, sManualXMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()),
           GetValueCurveInt("Tendril_ManualY", sManualYDefault, SettingsMap, oset, sManualYMin, sManualYMax, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
}

class TendrilRenderCache : public EffectRenderCache
{
public:
    TendrilRenderCache()
    {
        _tendril = nullptr;
    };
    virtual ~TendrilRenderCache()
    {
        if (_tendril != nullptr) {
            delete _tendril;
            _tendril = nullptr;
        }
    };

    int _mv1;
    int _mv2;
    int _mv3;
    int _mv4;
    Tendril* _tendril;
};

int TendrilEffect::EncodeMovement(std::string movement)
{
    if (movement == "Random") {
        return 1;
    } else if (movement == "Square") {
        return 2;
    } else if (movement == "Circle") {
        return 3;
    } else if (movement == "Horizontal Zig Zag") {
        return 4;
    } else if (movement == "Vertical Zig Zag") {
        return 5;
    } else if (movement == "Music Line") {
        return 6;
    } else if (movement == "Music Circle") {
        return 7;
    } else if (movement == "Vert. Zig Zag Return") {
        return 8;
    } else if (movement == "Horiz. Zig Zag Return") {
        return 9;
    } else if (movement == "Manual") {
        return 10;
    }

    return 1;
}

void TendrilEffect::Render(RenderBuffer& buffer, const std::string& movement,
                           int tunemovement, int movementSpeed, int thickness,
                           float friction, float dampening,
                           float tension, int trails, int length, int xoffset, int yoffset, int manualx, int manualy)
{
    float oset = buffer.GetEffectTimeIntervalPosition();

    if (friction < 0.4f) {
        friction = 0.4f;
    }
    if (friction > 0.6f) {
        friction = 0.6f;
    }
    if (dampening < 0.0f) {
        dampening = 0.0f;
    }
    if (dampening > 0.5f) {
        dampening = 0.5f;
    }
    if (tension < 0.96f) {
        tension = 0.96f;
    }
    if (tension > 0.999f) {
        tension = 0.999f;
    }
    TendrilRenderCache* cache = (TendrilRenderCache*)buffer.infoCache[id];
    if (cache == nullptr) {
        cache = new TendrilRenderCache();
        buffer.infoCache[id] = cache;
    }

    int& _mv1 = cache->_mv1;
    int& _mv2 = cache->_mv2;
    int& _mv3 = cache->_mv3;
    int& _mv4 = cache->_mv4;
    Tendril*& _tendril = cache->_tendril;
    xlColor colour;
    buffer.GetMultiColorBlend(oset, false, colour);

    int nMovement = EncodeMovement(movement);

    int truexoffset = xoffset * buffer.BufferWi / 100;
    int trueyoffset = yoffset * buffer.BufferHt / 100;

    if (_tendril == nullptr || buffer.needToInit) {
        buffer.needToInit = false;
        xlPoint startmiddle(buffer.BufferWi / 2 + truexoffset / 2, buffer.BufferHt / 2 + trueyoffset / 2);
        xlPoint startmiddlebottom(buffer.BufferWi / 2 + truexoffset / 2, 0 + trueyoffset);
        xlPoint startbottomleft(0 + truexoffset, 0 + trueyoffset);
        xlPoint startmiddleleft(0 + truexoffset, buffer.BufferHt / 2 + trueyoffset / 2);

        if (_tendril != nullptr) {
            delete _tendril;
            _tendril = nullptr;
        }

        switch (nMovement) {
        case 1:
            // random
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startmiddle);
            break;
        case 2:
            // corners
            _mv1 = 0 + truexoffset; // current x
            _mv2 = 0 + trueyoffset; // current y
            _mv3 = 0;               // corner
            _mv4 = tunemovement;    // movement amount
            if (_mv4 == 0) {
                _mv4 = 1;
            }
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startbottomleft);
            break;
        case 3:
            // circles
            _mv1 = 0;                                              // radians
            _mv2 = std::min(buffer.BufferWi, buffer.BufferHt) / 2; // radius
            _mv3 = tunemovement * 3;
            if (_mv3 == 0) {
                _mv3 = 1;
            }
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startmiddle);
            break;
        case 4:
            // horizontal zig zag
            _mv1 = 0 + trueyoffset; // current y
            _mv2 = (double)tunemovement * 1.5;
            if (_mv2 == 0) {
                _mv2 = 1;
            }
            _mv3 = 1; // direction
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startmiddlebottom);
            break;
        case 5:
            // vertical zig zag
            _mv1 = 0 + truexoffset; // current x
            _mv2 = (double)tunemovement * 1.5;
            _mv3 = 1; // direction
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startmiddleleft);
            break;
        case 6:
            // line movement based on music
            _mv1 = 0 + truexoffset; // current x
            _mv3 = tunemovement;    // direction
            if (_mv3 < 1) {
                _mv3 = 1;
            }
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startbottomleft);
            break;
        case 7:
            // circle movement based on music
            _mv1 = 0;                                              // radians
            _mv2 = std::min(buffer.BufferWi, buffer.BufferHt) / 2; // max radius
            _mv3 = tunemovement * 3;
            if (_mv3 < 1) {
                _mv3 = 1;
            }
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startmiddle);
            break;
        case 9:
            // horizontal zig zag return
            _mv1 = 0; // current y
            _mv2 = (double)tunemovement * 1.5;
            if (_mv2 == 0) {
                _mv2 = 1;
            }
            _mv3 = 1; // direction
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startmiddlebottom);
            break;
        case 8:
            // vertical zig zag return
            _mv1 = 0; // current x
            _mv2 = (double)tunemovement * 1.5;
            _mv3 = 1; // direction
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, startmiddleleft);
            break;
        case 10:
            _tendril = new Tendril(buffer, friction, trails, length, dampening, tension, -1, -1, xlPoint(manualx * buffer.BufferWi / 100, manualy * buffer.BufferHt / 100));
            break;
        }
    }

    // these are sensitive to the current buffer size
    switch (nMovement) {
    case 3:
        // circles
        _mv2 = std::min(buffer.BufferWi, buffer.BufferHt) / 2; // radius
        break;
    case 7:
        // circle movement based on music
        _mv2 = std::min(buffer.BufferWi, buffer.BufferHt) / 2; // max radius
        break;
    }

    const double PI = 3.141592653589793238463;
    int speed = 10 - movementSpeed;
    if (speed <= 0 || buffer.curPeriod % speed == 0) {
        switch (nMovement) {
        case 1:
            // random
            if (_tendril != nullptr) {
                _tendril->UpdateRandomMove(buffer, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
            break;
        case 2:
            // corners
            _mv4 = tunemovement; // movement amount
            switch (_mv3) {
            case 0:
                if (_mv4 == 0)
                    _mv4 = 1;
                _mv1 += std::max(buffer.BufferWi / _mv4, 1);
                if (_mv1 >= buffer.BufferWi + truexoffset - buffer.BufferWi / _mv4) {
                    _mv3++;
                }
                break;
            case 1:
                if (_mv4 == 0)
                    _mv4 = 1;
                _mv2 += std::max(buffer.BufferHt / _mv4, 1);
                if (_mv2 >= buffer.BufferHt + trueyoffset - buffer.BufferHt / _mv4) {
                    _mv3++;
                }
                break;
            case 2:
                if (_mv4 == 0)
                    _mv4 = 1;
                _mv1 -= std::max(buffer.BufferWi / _mv4, 1);
                if (_mv1 <= truexoffset + buffer.BufferWi / _mv4) {
                    _mv3++;
                }
                break;
            case 3:
                if (_mv4 == 0)
                    _mv4 = 1;
                _mv2 -= std::max(buffer.BufferHt / _mv4, 1);
                if (_mv2 <= trueyoffset + buffer.BufferHt / _mv4) {
                    _mv3 = 0;
                }
                break;
            }
            if (_tendril != nullptr) {
                _tendril->Update(_mv1, _mv2, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
            break;
        case 3: {
            // circles
            _mv3 = tunemovement * 3;
            _mv1 = _mv1 + _mv3;
            if (_mv3 > 360) {
                _mv3 = 0;
            }
            int x = sin((double)_mv1 / 360.0 * PI * 2.0) * (double)_mv2 + (double)buffer.BufferWi / 2.0 + truexoffset / 2;
            int y = cos((double)_mv1 / 360.0 * PI * 2.0) * (double)_mv2 + (double)buffer.BufferHt / 2.0 + trueyoffset / 2;
            if (_tendril != nullptr) {
                _tendril->Update(x, y, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
        } break;
        case 4: {
            // horizontal zig zag
            _mv2 = (double)tunemovement * 1.5;
            if (_mv2 == 0) {
                _mv2 = 1;
            }
            _mv1 = _mv1 + _mv3;
            int x = truexoffset + sin(std::max((double)buffer.BufferHt / (double)_mv2, 0.5) * PI * (double)_mv1 / (double)buffer.BufferHt) * (double)buffer.BufferWi / 2.0 + (double)buffer.BufferWi / 2.0;
            if (_mv1 >= trueyoffset + buffer.BufferHt || _mv1 <= 0 + trueyoffset) {
                _mv3 = _mv3 * -1;
            }
            if (_mv3 < 0) {
                x = buffer.BufferWi + truexoffset + truexoffset - x;
            }
            if (_tendril != nullptr) {
                _tendril->Update(x, _mv1, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
        } break;
        case 5: {
            // vertical zig zag
            _mv2 = (double)tunemovement * 1.5;
            _mv1 = _mv1 + _mv3;
            int y = trueyoffset + sin(std::max((double)buffer.BufferWi / (double)_mv2, 0.5) * PI * (double)_mv1 / (double)buffer.BufferWi) * (double)buffer.BufferHt / 2.0 + (double)buffer.BufferHt / 2.0;
            if (_mv1 >= truexoffset + buffer.BufferWi || _mv1 <= 0 + truexoffset) {
                _mv3 = _mv3 * -1;
            }
            if (_mv3 < 0) {
                y = buffer.BufferHt + trueyoffset + trueyoffset - y;
            }
            if (_tendril != nullptr) {
                _tendril->Update(_mv1, y, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
        } break;
        case 6: {
            // line movement based on music
            float f = 0.1f;
            if (buffer.GetMedia() != nullptr) {
                auto p = buffer.GetMedia()->GetFrameData(buffer.curPeriod, "");
                if (p != nullptr) {
                    f = p->max;
                }
            }

            _mv1 = _mv1 + _mv3;
            if ((_mv1 < 0 + truexoffset && _mv3 < 0) || (_mv1 > buffer.BufferWi + truexoffset && _mv3 > 0)) {
                _mv3 = _mv3 * -1;
            }

            if (_tendril != nullptr) {
                _tendril->Update(_mv1, trueyoffset + buffer.BufferHt * f, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
        } break;
        case 7: {
            // circle movement based on music
            _mv3 = tunemovement * 3;
            if (_mv3 < 1) {
                _mv3 = 1;
            }
            float f = 0.1f;
            if (buffer.GetMedia() != nullptr) {
                auto p = buffer.GetMedia()->GetFrameData(buffer.curPeriod, "");
                if (p != nullptr) {
                    f = p->max;
                }
            }

            _mv1 = _mv1 + _mv3;
            if (_mv3 > 360) {
                _mv3 = 0;
            }
            int x = sin((double)_mv1 / 360.0 * PI * 2.0) * (double)_mv2 * f * 2 + (double)buffer.BufferWi / 2.0 + truexoffset / 2;
            int y = cos((double)_mv1 / 360.0 * PI * 2.0) * (double)_mv2 * f * 2 + (double)buffer.BufferHt / 2.0 + trueyoffset / 2;
            if (_tendril != nullptr) {
                _tendril->Update(x, y, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
        } break;
        case 9: {
            // vert zig zag return
            _mv2 = (double)tunemovement * 1.5;
            if (_mv2 == 0) {
                _mv2 = 1;
            }
            _mv1 = _mv1 + _mv3;
            int x = buffer.BufferWi / 2 + truexoffset / 2;
            if (_mv3 > 0) {
                x = truexoffset + sin(std::max((double)buffer.BufferHt / (double)_mv2, 0.5) * PI * (double)_mv1 / (double)buffer.BufferHt) * (double)buffer.BufferWi / 2.0 + (double)buffer.BufferWi / 2.0;
            }
            if (_mv1 >= buffer.BufferHt || _mv1 <= 0) {
                _mv3 = _mv3 * -1;
            }
            if (_tendril != nullptr) {
                _tendril->Update(x, _mv1 + trueyoffset, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
        } break;
        case 8: {
            // horizontal zig zag return
            _mv2 = (double)tunemovement * 1.5;
            _mv1 = _mv1 + _mv3;
            int y = buffer.BufferHt / 2 + trueyoffset / 2;
            if (_mv3 > 0) {
                y = trueyoffset + sin(std::max((double)buffer.BufferWi / (double)_mv2, 0.5) * PI * (double)_mv1 / (double)buffer.BufferWi) * (double)buffer.BufferHt / 2.0 + (double)buffer.BufferHt / 2.0;
            }
            if (_mv1 >= buffer.BufferWi || _mv1 <= 0) {
                _mv3 = _mv3 * -1;
            }
            if (_tendril != nullptr) {
                _tendril->Update(_mv1 + truexoffset, y, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
        } break;
        case 10: {
            // manual
            if (_tendril != nullptr) {
                _tendril->Update(manualx * buffer.BufferWi / 100 + truexoffset, manualy * buffer.BufferHt / 100 + trueyoffset, tunemovement, buffer.BufferWi, buffer.BufferHt);
            }
        } break;
        }
    }

    if (_tendril != nullptr) {
        _tendril->Draw(buffer, colour, thickness);
    }
}
