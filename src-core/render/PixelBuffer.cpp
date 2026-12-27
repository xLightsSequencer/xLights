/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <algorithm>
#include <unordered_map>
#include <typeinfo>

#include "media/AudioManager.h"
#include "DimmingCurve.h"
#include "PixelBuffer.h"
#include "ValueCurveConsts.h"
#include "UtilClasses.h"
#include "models/DMX/DmxChannelNode.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "models/SingleLineModel.h"
#include <log.h>
#include "utils/FloatChecks.h"
#include "utils/xlPoint.h"
#include <cassert>
#include <cstdlib>

#include "DissolveTransitionPattern.h"
#include "GPURenderUtils.h"
#include "effects/ispc/ISPCComputeUtilities.h"
#include "Parallel.h"
#include "RenderProfile.h"
#include "UtilFunctions.h"
#include <cmath>
#include <random>

// This is needed for visual studio
#ifdef _MSC_VER
#define M_PI_2 1.57079632679489661923
#endif

static void ComputeSubBuffer(const std::string& subBuffer, std::vector<NodeBaseClassPtr>& newNodes,
                             int& bufferWi, int& bufferHi,
                             int& buffOffsetX, int& buffOffsetY,
                             float progress, long startMS, long endMS);

namespace {
    bool nonMaskTransition(const std::string& transitionType);

    // A one-frame effect starts and ends on the same period; its progress is 0, not 0/0.
    float EffectProgress(const RenderBuffer& buffer, int EffectPeriod, int& effStartPer) {
        int effEndPer;
        buffer.GetEffectPeriods(effStartPer, effEndPer);
        float offset = 0.0f;
        if (effEndPer != effStartPer) {
            offset = ((float)EffectPeriod - (float)effStartPer) / ((float)effEndPer - (float)effStartPer);
        }
        return std::min(offset, 1.0f);
    }

    template<class T>
    T CLAMP(const T& lo, const T& val, const T& hi) {
        return std::min(hi, std::max(lo, val));
    }

    float SmoothStep(float edge0, float edge1, float x) {
        // Degenerate range: x/0 is inf/NaN, which -ffast-math is free to treat as anything.
        // Define it as the step IEEE arithmetic gives (1 at and above the edge, 0 below).
        if (!(edge1 > edge0)) {
            return x >= edge0 ? 1.0f : 0.0f;
        }
        float t = CLAMP((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    struct ColorBuffer {
        ColorBuffer(const xlColorVector& i_cv, int i_w, int i_h) :
            cv(i_cv), w(i_w), h(i_h) {
        }
        ColorBuffer(xlColor* i_cv, int count, int i_w, int i_h) :
            cv(i_cv, &i_cv[count]), w(i_w), h(i_h) {
        }

        xlColor GetPixel(int x, int y) const {
            return (x >= 0 && x < w && y >= 0 && y < h) ? cv[y * w + x] : xlBLACK;
        }
        xlColorVector cv;
        const int w;
        const int h;
    };

    xlColor tex2D(const ColorBuffer& cb, float s, float t) {
        s = CLAMP(0.f, s, 1.f);
        t = CLAMP(0.f, t, 1.f);

        int x = int(s * (cb.w - 1));
        int y = int(t * (cb.h - 1));

        return cb.GetPixel(x, y);
    }

    xlColor tex2D(const RenderBuffer& rb, float s, float t) {
        s = CLAMP(0.f, s, 1.f);
        t = CLAMP(0.f, t, 1.f);

        int x = int(s * (rb.BufferWi - 1));
        int y = int(t * (rb.BufferHt - 1));

        return rb.GetPixel(x, y);
    }

    struct Vec2D {
        Vec2D(float i_x = 0.f, float i_y = 0.f) :
            x(i_x), y(i_y) {
        }

        Vec2D operator+(const Vec2D& p) const {
            return Vec2D(x + p.x, y + p.y);
        }
        Vec2D operator-(const Vec2D& p) const {
            return Vec2D(x - p.x, y - p.y);
        }
        float operator^(const Vec2D& p) const {
            return x * p.y - y * p.x;
        }
        Vec2D operator*(const float& k) const {
            return Vec2D(x * k, y * k);
        }
        Vec2D operator*(const Vec2D& p) const {
            return Vec2D(x * p.x, y * p.y);
        }
        Vec2D operator/(const float& k) const {
            return *this * (1 / k);
        }
        Vec2D operator+=(const Vec2D& p) {
            return *this = *this + p;
        }
        Vec2D operator-=(const Vec2D& p) {
            return *this = *this - p;
        }
        Vec2D operator*=(const float& k) {
            return *this = *this * k;
        }
        Vec2D operator/=(const float& k) {
            return *this = *this / k;
        }
        Vec2D operator-() const {
            return Vec2D(-x, -y);
        }
        Vec2D Min(const Vec2D& p) const {
            return Vec2D(std::min(x, p.x), std::min(y, p.y));
        }
        Vec2D Max(const Vec2D& p) const {
            return Vec2D(std::max(x, p.x), std::max(y, p.y));
        }
        float Len2() const {
            return x * x + y * y;
        }
        float Len() const {
            return std::sqrt(Len2());
        }
        float Dist2(const Vec2D& p) const {
            return (*this - p).Len2();
        }
        float Dist(const Vec2D& p) const {
            return (*this - p).Len();
        }
        Vec2D Norm() const {
            return Len() > 0 ? *this / Len() : Vec2D(0, 0);
        }
        bool IsNormal() const {
            return fabs(Len2() - 1) < 1e-6;
        }
        Vec2D Rotate(const float& fAngle) const {
            float const cs = std::cos(fAngle);
            float const sn = std::sin(fAngle);
            return Vec2D(x * cs + y * sn, -x * sn + y * cs);
        }
        Vec2D RotateAbout(float angle, const Vec2D& pt) const {
            Vec2D p(*this - pt);
            p = p.Rotate(angle);
            return p + pt;
        }

        static Vec2D lerp(const Vec2D& a, const Vec2D& b, float progress) {
            float x = a.x + progress * (b.x - a.x);
            float y = a.y + progress * (b.y - a.y);
            return Vec2D(x, y);
        }
        float x, y;
    };

    xlColor tex2D(const ColorBuffer& cb, const Vec2D& st) {
        return tex2D(cb, st.x, st.y);
    }

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
    xlColor lerp(const xlColor& a, const xlColor& b, float progress) {
        float red = a.red + progress * (b.red - a.red);
        float green = a.green + progress * (b.green - a.green);
        float blue = a.blue + progress * (b.blue - a.blue);

        return xlColor(uint8_t(red), uint8_t(green), uint8_t(blue));
    }

    Vec2D operator+(float a, const Vec2D& b) {
        return Vec2D(a + b.x, a + b.y);
    }
    Vec2D operator-(float a, const Vec2D& b) {
        return Vec2D(a - b.x, a - b.y);
    }
    Vec2D operator*(float a, const Vec2D& b) {
        return Vec2D(a * b.x, a * b.y);
    }

    float dot(const Vec2D& a, const Vec2D& b) {
        return a.x * b.x + a.y * b.y;
    }

    float lerp(float a, float b, float progress) {
        return a + progress * (b - a);
    }

    xlColor operator+=(xlColor& lhs, const xlColor& rhs) {
        lhs.red += rhs.red;
        lhs.green += rhs.green;
        lhs.blue += rhs.blue;
        return lhs;
    }
#ifdef __clang__
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

    struct LinearInterpolater {
        double operator()(double t) const {
            return t;
        }
    };

    template<class T>
    double interpolate(double x, double loIn, double loOut, double hiIn, double hiOut, const T& interpolater) {
        return (loIn != hiIn)
                   ? (loOut + (hiOut - loOut) * interpolater((x - loIn) / (hiIn - loIn)))
                   : ((loOut + hiOut) / 2);
    }

    struct Vec3D {
        Vec3D(float i_x = 0.f, float i_y = 0.f, float i_z = 0.f) :
            x(i_x), y(i_y), z(i_z) {
        }
        Vec3D operator-() const {
            return Vec3D(-x, -y, -z);
        }
        Vec3D operator+(const Vec3D& p) const {
            return Vec3D(x + p.x, y + p.y, z + p.z);
        }
        Vec3D operator-(const Vec3D& p) const {
            return Vec3D(x - p.x, y - p.y, z - p.z);
        }

        float x, y, z;
    };
    Vec3D operator*(float a, const Vec3D& b) {
        return Vec3D(a * b.x, a * b.y, a * b.z);
    }

    float dot(const Vec3D& a, const Vec3D& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    // Pixel index -> [0,1] texture coordinate. A one-pixel dimension has no span to divide
    // by (0/0 is NaN, and what a NaN does downstream differs by CPU and compiler), so it maps to
    // the centre.
    inline float normCoord(int i, int n) {
        return n > 1 ? float(i) / float(n - 1) : 0.5f;
    }

    // Snap to a 1/1024 grid (a power of two, so exact) before taking a fractional part. A value that
    // is mathematically an integer (an edge pixel times a cell count, or an angle on the atan2
    // branch cut) otherwise lands one ulp either side of it, and modf then flips between 0 and
    // 0.99999 depending on the compiler, fast-math reciprocal rewrites, libm or SIMD width.
    inline float snapForFract(float v) {
        return std::nearbyint(v * 1024.f) / 1024.f;
    }

    // code for fold transition
    xlColor foldIn(const ColorBuffer& cb0, const RenderBuffer* rb1, float s, float t, float progress, bool isReverse) {
        const float CAMERA_DIST = 2.f;
        Vec3D ray(s * 2 - 1, t * 2 - 1, CAMERA_DIST);
        float phi = progress * PI; // rotation angle

        // rotated basis vectors
        Vec3D rx(RenderBuffer::cos(phi), 0., isReverse ? RenderBuffer::sin(phi) : -RenderBuffer::sin(phi));
        Vec3D ry(0., 1., 0.);
        Vec3D rz(-rx.z, 0., rx.x);

        // corner and direction vectors of "from" polygon
        Vec3D p0(-rx + Vec3D(0., -1., CAMERA_DIST));
        Vec3D u0(rx);
        Vec3D v0(ry);
        Vec3D n0(rz);

        // ray-plane intersection
        Vec3D a0((dot(p0, n0) / dot(ray, n0)) * ray);

        Vec2D uv0(dot(a0 - p0, u0) / 2., dot(a0 - p0, v0) / 2.);
        if (uv0.x >= 0. && uv0.x < 1. && uv0.y >= 0. && uv0.y < 1.) {
            if (rb1 == nullptr)
                return tex2D(cb0, 1 - uv0.x, uv0.y);

            if (progress < 0.5) {
                xlColor c = tex2D(*rb1, uv0.x, uv0.y);
                return (c != xlCLEAR) ? c : tex2D(cb0, 1 - uv0.x, uv0.y);
            }
            return tex2D(cb0, 1 - uv0.x, uv0.y);
        }
        return xlBLACK;
    }
    xlColor foldOut(const ColorBuffer& cb0, const RenderBuffer* rb1, float s, float t, float progress, bool isReverse) {
        const float CAMERA_DIST = 2.f;
        Vec3D ray(s * 2 - 1, t * 2 - 1, CAMERA_DIST);
        float phi = progress * PI; // rotation angle

        // rotated basis vectors
        Vec3D rx(RenderBuffer::cos(phi), 0., isReverse ? RenderBuffer::sin(phi) : -RenderBuffer::sin(phi));
        Vec3D ry(0., 1., 0.);
        Vec3D rz(-rx.z, 0., rx.x);

        // corner and direction vectors of "from" polygon
        Vec3D p0(-rx + Vec3D(0., -1., CAMERA_DIST));
        Vec3D u0(rx);
        Vec3D v0(ry);
        Vec3D n0(rz);

        // ray-plane intersection
        Vec3D a0((dot(p0, n0) / dot(ray, n0)) * ray);

        Vec2D uv0(dot(a0 - p0, u0) / 2., dot(a0 - p0, v0) / 2.);
        if (uv0.x >= 0. && uv0.x < 1. && uv0.y >= 0. && uv0.y < 1.) {
            if (rb1 == nullptr)
                return tex2D(cb0, uv0.x, uv0.y);

            if (progress < 0.5)
                return tex2D(*rb1, uv0.x, uv0.y);
            xlColor c = tex2D(cb0, 1 - uv0.x, uv0.y);
            return (c != xlCLEAR) ? c : tex2D(cb0, uv0.x, uv0.y);
        }
        return xlBLACK;
    }
    void foldIn(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress, bool isReverse) {
        if (progress < 0. || progress > 1.)
            return;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress, isReverse](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, foldIn(cb0, rb1, s, t, progress, isReverse));
                }
            },
            25);
    }
    void foldOut(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress, bool isReverse) {
        if (progress < 0. || progress > 1.)
            return;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress, isReverse](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, foldOut(cb0, rb1, s, t, progress, isReverse));
                }
            },
            25);
    }

    // code for dissolve transition
    xlColor dissolveTex(float s, float t) {
        const unsigned char* data = DissolveTransitonPattern;
        s = CLAMP(0.f, s, 1.f);
        t = CLAMP(0.f, t, 1.f);

        int x = int(s * (DissolvePatternWidth - 1));
        int y = int(t * (DissolvePatternHeight - 1));

        const unsigned char* val = data + y * DissolvePatternWidth + x;
        return xlColor(*val, *val, *val);
    }
    xlColor dissolveIn(const ColorBuffer& cb, float s, float t, float progress) {
        xlColor dissolveColor = dissolveTex(s, t);
        unsigned char byteProgress = (unsigned char)(255 * progress);
        return (dissolveColor.red <= byteProgress) ? tex2D(cb, s, t) : xlBLACK;
    }
    void dissolveIn(RenderBuffer& rb0, const ColorBuffer& cb0, float progress) {
        if (progress < 0. || progress > 1.)
            return;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, progress](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, dissolveIn(cb0, s, t, progress));
                }
            },
            25);
    }
    xlColor dissolveOut(const ColorBuffer& cb, float s, float t, float progress) {
        xlColor dissolveColor = dissolveTex(s, t);
        unsigned char byteProgress = (unsigned char)(255 * progress);
        return (dissolveColor.red > byteProgress) ? tex2D(cb, s, t) : xlBLACK;
    }
    void dissolveOut(RenderBuffer& rb0, const ColorBuffer& cb0, float progress) {
        if (progress < 0. || progress > 1.)
            return;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, progress](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, dissolveOut(cb0, s, t, progress));
                }
            },
            25);
    }

    // code for circular-swirl transition
    xlColor circularSwirl(const ColorBuffer& cb, const Vec2D& xy, float speed, float s, float t, float progress) {
        Vec2D uv(s, t);
        Vec2D dir(uv - xy);
        float len = dir.Len();

        float radius = (1.f - progress) * 0.70710678f;
        if (len < radius) {
            Vec2D rotated(dir.Rotate(-speed * len * progress * PI));
            Vec2D scaled(rotated * (1. - progress) + xy);

            Vec2D newUV(Vec2D::lerp(xy, scaled, 1. - progress));

            return tex2D(cb, newUV.x, newUV.y);
        }

        return xlBLACK;
    }
    void circularSwirl(RenderBuffer& rb0, const ColorBuffer& cb0, const Vec2D& xy, float speed, float progress) {
        if (progress < 0. || progress > 1.)
            return;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, xy, speed, progress](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, circularSwirl(cb0, xy, speed, s, t, progress));
                }
            },
            25);
    }

    // code for bowTie transition
    float check(const Vec2D& p1, const Vec2D& p2, const Vec2D& p3) {
        return (p1.x - p3.x) * (p2.y - p3.y) - (p2.x - p3.x) * (p1.y - p3.y);
    }
    bool pointInTriangle(const Vec2D& pt, const Vec2D& p1, const Vec2D& p2, const Vec2D& p3) {
        bool b1 = check(pt, p1, p2) < 0.0;
        bool b2 = check(pt, p2, p3) < 0.0;
        bool b3 = check(pt, p3, p1) < 0.0;
        return b1 == b2 && b2 == b3;
    }
    const double bowTieHeight = 0.5;
    xlColor bowTie_firstHalf(const ColorBuffer& cb, const RenderBuffer* rb1, const Vec2D& uv, float progress, float adjust) {
        if (uv.y < 0.5) {
            Vec2D botLeft(0., progress - bowTieHeight);
            Vec2D botRight(1., progress - bowTieHeight);
            Vec2D tip(adjust, progress);
            if (pointInTriangle(uv, botLeft, botRight, tip))
                return tex2D(cb, uv);
        } else {
            Vec2D topLeft(0., 1. - progress + bowTieHeight);
            Vec2D topRight(1., 1. - progress + bowTieHeight);
            Vec2D tip(adjust, 1. - progress);
            if (pointInTriangle(uv, topLeft, topRight, tip))
                return tex2D(cb, uv);
        }
        return (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, uv.x, uv.y);
    }
    xlColor bowTie_secondHalf(const ColorBuffer& cb, const RenderBuffer* rb1, const Vec2D& uv, float progress, float adjust) {
        if (uv.x > adjust) {
            Vec2D top(progress + bowTieHeight, 1.);
            Vec2D bot(progress + bowTieHeight, 0.);
            Vec2D tip(lerp(adjust, 1.0, 2.0 * (progress - 0.5)), 0.5);
            if (pointInTriangle(uv, top, bot, tip))
                return (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, uv.x, uv.y);
        } else {
            Vec2D top(1.0 - progress - bowTieHeight, 1.);
            Vec2D bot(1.0 - progress - bowTieHeight, 0.);
            Vec2D tip(lerp(adjust, 0.0, 2.0 * (progress - 0.5)), 0.5);
            if (pointInTriangle(uv, top, bot, tip))
                return (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, uv.x, uv.y);
        }
        return tex2D(cb, uv);
    }
    xlColor bowTie(const ColorBuffer& cb, const RenderBuffer* rb1, float s, float t, float progress, float adjust, bool isReversed) {
        Vec2D xy(s, t);
        if (isReversed)
            return (progress < 0.5) ? bowTie_secondHalf(cb, rb1, xy, 1. - progress, adjust) : bowTie_firstHalf(cb, rb1, xy, 1. - progress, adjust);
        else
            return (progress < 0.5) ? bowTie_firstHalf(cb, rb1, xy, progress, adjust) : bowTie_secondHalf(cb, rb1, xy, progress, adjust);
    }
    void bowTie(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress, int adjust, bool isReversed) {
        if (progress < 0. || progress > 1.)
            return;
        double bowTieAdjust = 0.01 * adjust;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress, bowTieAdjust, isReversed](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, bowTie(cb0, rb1, s, t, progress, bowTieAdjust, isReversed));
                }
            },
            25);
    }

    // code for zoom transition
    Vec2D zoom(const Vec2D& uv, float amount) {
        return ((uv - 0.5) * (1.0 - amount)) + 0.5;
    }
    xlColor zoomTransition(const ColorBuffer& cb, float s, float t, float progress) {
        return tex2D(cb, zoom(Vec2D(s, t), 1.f - progress));
    }
    void zoomTransition(RenderBuffer& rb0, const ColorBuffer& cb0, float progress) {
        if (progress < 0. || progress > 1.)
            return;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, progress](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, zoomTransition(cb0, s, t, progress));
                }
            },
            25);
    }

    // code for doorway transition
    const float reflection = 0.4f;
    const float perspective = 0.4f;
    const float depth = 3.f;
    const Vec2D boundMin(0.0, 0.0);
    const Vec2D boundMax(1.0, 1.0);
    bool inBounds(const Vec2D& p) {
        return (boundMin.x < p.x && boundMin.y < p.y) && (p.x < boundMax.x && p.y < boundMax.y);
    }
    Vec2D project(const Vec2D& p) {
        return p * Vec2D(1.0f, -1.2f) + Vec2D(0.0f, -0.02f);
    }
    xlColor bgColor(const Vec2D& p, Vec2D& pto, const ColorBuffer& cb) {
        xlColor c = xlBLACK;
        pto = project(pto);
        if (inBounds(pto)) {
            xlColor toColor = tex2D(cb, pto);
            c += lerp(xlBLACK, toColor, reflection * lerp(1.0, 0.0, pto.y));
        }
        return c;
    }
    xlColor doorway(const ColorBuffer& cb0, const RenderBuffer* rb1, float s, float t, float progress) {
        Vec2D pfr(-1.);
        Vec2D pto(-1.);
        Vec2D p(s, t);
        float middleSlit = 2.0f * fabs(p.x - 0.5) - progress;
        if (middleSlit > 0.0) {
            pfr = p + (p.x > 0.5 ? -1.0 : 1.0) * Vec2D(0.5 * progress, 0.0);
            float d = 1.0f / (1.0f + perspective * progress * (1.0f - middleSlit));
            pfr.y -= d / 2.;
            pfr.y *= d;
            pfr.y += d / 2.;
        }
        float size = lerp(1.0, depth, 1. - progress);
        pto = (p + Vec2D(-0.5, -0.5)) * Vec2D(size, size) + Vec2D(0.5, 0.5);

        if (inBounds(pfr)) // sliding left/right
            return (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, pfr.x, pfr.y);
        if (inBounds(pto)) // zooming in
            return tex2D(cb0, pto);
        // reflection part
        return bgColor(p, pto, cb0);
    }
    void doorway(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress) {
        if (progress < 0. || progress > 1.)
            return;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, doorway(cb0, rb1, s, t, progress));
                }
            },
            25);
    }

    // code for blobs transition
    const float blobsSmoothness = 0.01f;
    const float blobsSeed = 12.9898f;

    float blobsRandom(const Vec2D& co) {
        float a = blobsSeed;
        float b = 78.233f;
        float c = 43758.5453f;
        float dt = dot(co, Vec2D(a, b));
        float sn = dt - 3.14f * floorf(dt / 3.14f);

        float intpart;
        return std::modf(sin(sn) * c, &intpart);
    }

    float blobsNoise(const Vec2D& st) {
        Vec2D i, f;
        f.x = std::modf(st.x, &i.x);
        f.y = std::modf(st.y, &i.y);

        // Four corners in 2D of a tile
        float a = blobsRandom(i);
        float b = blobsRandom(i + Vec2D(1.0, 0.0));
        float c = blobsRandom(i + Vec2D(0.0, 1.0));
        float d = blobsRandom(i + Vec2D(1.0, 1.0));

        // Cubic Hermine Curve.  Same as SmoothStep()
        Vec2D u(f * f * (3.0 - 2.0 * f));

        // Mix 4 coorners porcentages
        return lerp(a, b, u.x) +
               (c - a) * u.y * (1.0 - u.x) +
               (d - b) * u.x * u.y;
    }
    xlColor blobs(const ColorBuffer& cb0, const RenderBuffer* rb1, float s, float t, float progress, float scale, float smoothness) {
        xlColor fromColor((rb1 == nullptr) ? xlBLACK : tex2D(*rb1, s, t));
        xlColor toColor(tex2D(cb0, s, t));
        float n = blobsNoise(scale * Vec2D(s, t));

        float p = lerp(-smoothness, 1.f - smoothness, (float)progress);
        float lo = p - smoothness;
        float hi = p + smoothness;

        float q = SmoothStep(lo, hi, n);

        return lerp(fromColor, toColor, 1.f - q);
    }
    void blobs(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress, int adjust, int blur = 0) {
        if (progress < 0. || progress > 1.)
            return;
        double scale = interpolate(double(adjust), 0., 4., 100., 14., LinearInterpolater());
        float smoothness = blobsSmoothness + (blur / 25.0f) * 0.49f;
        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress, scale, smoothness](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, blobs(cb0, rb1, s, t, progress, scale, smoothness));
                }
            },
            25);
    }

    // code for pinwheel transition
    xlColor pinwheelTransition(const ColorBuffer& cb0, const RenderBuffer* rb1, float s, float t, float progress, float wheelAdjust) {
        float x = s - 0.5f;
        float y = t - 0.5f;
        if (t < 0.5) // this seems needed due to differences between GLSL and C++ versions of atan2()
        {
            y = -y;
            x = -x;
        }
        float arcTangent = std::atan2(y, x);
        float dummy;
        float turns = snapForFract(arcTangent / (float)M_PI * wheelAdjust);
        float toProgress = std::modf(turns, &dummy);
        return (toProgress > progress) ? (tex2D(cb0, s, t)) : ((rb1 == nullptr) ? xlBLACK : tex2D(*rb1, s, t));
    }
    void pinwheelTransition(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress, int wheelAdjust) {
        if (progress < 0. || progress > 1.)
            return;
        double adjust = std::floor(interpolate(wheelAdjust, 0., 3.0, 100., 10.0, LinearInterpolater()));

        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress, adjust](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, pinwheelTransition(cb0, rb1, s, t, progress, adjust));
                }
            },
            25);
    }

    // code for star transition
    xlColor starTransition(const ColorBuffer& cb, const RenderBuffer* rb1, float s, float t, float progress, int numSegments, bool shouldReverse) {
        Vec2D xy(s, t);

        float angle = std::atan2(xy.y - 0.5, xy.x - 0.5) - 0.5 * PI;
        float radius = (cos(numSegments * angle) + 4.0f) / 4.0f;
        float difference = Vec2D(xy - Vec2D(0.5, 0.5)).Len();

        if (shouldReverse) {
            if (difference > radius * progress)
                return tex2D(cb, xy);
            else
                return (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, xy.x, xy.y);
        } else {
            if (difference > radius * progress)
                return (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, xy.x, xy.y);
            else
                return tex2D(cb, xy);
        }
    }
    void starTransition(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress, int adjustValue, bool shouldReverse) {
        if (progress < 0. || progress > 1.)
            return;

        // want to default to a 6-point star at 50%
        int numSegments = (adjustValue == 0) ? 1 : (1 + adjustValue / 10);
        if (shouldReverse)
            progress = 1. - progress;

        // for this transition, we fudge the progress a bit b/c not much happens at the end
        progress = interpolate(progress, 0.0, 0.0, 1.0, 0.85, LinearInterpolater());

        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress, numSegments, shouldReverse](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, starTransition(cb0, rb1, s, t, progress, numSegments, shouldReverse));
                }
            },
            25);
    }

    // code for swap transition
    namespace SwapTransitionCode {
        double reflection = 0.4f;

        const Vec2D boundMin(0.0, 0.0);
        const Vec2D boundMax(1.0, 1.0);
        bool lessThan(const Vec2D& lhs, const Vec2D& rhs) {
            return lhs.x < rhs.x && lhs.y < rhs.y;
        }
        bool inBounds_for_swap(const Vec2D& p) {
            return lessThan(boundMin, p) && lessThan(p, boundMax);
        }
        Vec2D project_for_swap(const Vec2D& p) {
            return p * Vec2D(1.0f, -1.2f) + Vec2D(0.0f, -0.02f);
        }
        xlColor bgColor(const Vec2D& p, const Vec2D& pfr, const Vec2D& pto, const ColorBuffer& toBuffer, const RenderBuffer* fromBuffer) {
            xlColor c = xlBLACK;

            Vec2D projectedPFR(project_for_swap(pfr));
            if (inBounds_for_swap(projectedPFR)) {
                c += lerp(xlBLACK, (fromBuffer == nullptr) ? xlBLACK : tex2D(*fromBuffer, projectedPFR.x, projectedPFR.y), reflection * lerp(1.0, 0.0, projectedPFR.y));
            }

            Vec2D projectedPTO(project_for_swap(pto));
            if (inBounds_for_swap(projectedPTO)) {
                c += lerp(xlBLACK, tex2D(toBuffer, projectedPTO), reflection * lerp(1.0, 0.0, projectedPTO.y));
            }
            return c;
        }
    }
    xlColor swapTransition(const ColorBuffer& cb, const RenderBuffer* rb1, float s, float t, float progress) {
        float size = lerp(1.0, depth, progress);
        float persp = perspective * progress;

        Vec2D pto(-1.0, -1.0);
        Vec2D pfr((Vec2D(s, t) + Vec2D(-0.0, -0.5)) * Vec2D(size / (1.0 - perspective * progress), size / (1.0 - size * persp * s)) + Vec2D(0.0, 0.5));

        size = lerp(1.0, depth, 1. - progress);
        persp = perspective * (1. - progress);
        pto = (Vec2D(s, t) + Vec2D(-1.0, -0.5)) * Vec2D(size / (1.0 - perspective * (1.0 - progress)), size / (1.0 - size * persp * (0.5 - s))) + Vec2D(1.0, 0.5);

        if (progress < 0.5) {
            if (SwapTransitionCode::inBounds_for_swap(pfr))
                return (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, pfr.x, pfr.y);
            if (SwapTransitionCode::inBounds_for_swap(pto))
                return tex2D(cb, pto);
        }

        if (SwapTransitionCode::inBounds_for_swap(pto))
            return tex2D(cb, pto);
        if (SwapTransitionCode::inBounds_for_swap(pfr))
            return (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, pfr.x, pfr.y);
        return SwapTransitionCode::bgColor(Vec2D(s, t), pfr, pto, cb, rb1);
    }

    void swapTransition(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress) {
        if (progress < 0. || progress > 1.)
            return;

        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, swapTransition(cb0, rb1, s, t, progress));
                }
            },
            25);
    }

    // code for shatter transition
    namespace ShatterTransitionCode {
        // procedural white noise
        Vec2D hash2(const Vec2D& p) {
            double a = dot(p, Vec2D(127.1f, 311.7f));
            double b = dot(p, Vec2D(269.5f, 183.3f));
            Vec2D c(RenderBuffer::sin(a), RenderBuffer::sin(b));
            Vec2D d(4958.5453f * c);
            double dummy1, dummy2;
            return Vec2D(std::modf(d.x, &dummy1), std::modf(d.y, &dummy2));
        }

        Vec2D voronoi(const Vec2D& x) {
            Vec2D n;
            Vec2D f(std::modf(x.x, &n.x), std::modf(x.y, &n.y));
            Vec2D mc;
            double md = 8.0;
            for (int j = -1; j <= 1; ++j) {
                for (int i = -1; i <= 1; ++i) {
                    Vec2D g(i, j);
                    Vec2D o(hash2(n + g));
                    Vec2D r(g + o - f);
                    double d = dot(r, r);
                    if (d < md) {
                        md = d;
                        mc = x + r;
                    }
                }
            }
            return mc;
        }
    }

    xlColor shatterTransition(const ColorBuffer& cb, const RenderBuffer* rb1, float s, float t, float progress) {
        float num = 8.f;

        Vec2D texCentered(Vec2D(s, t) - Vec2D(0.5, 0.5));
        float ang = std::atan2(texCentered.y, texCentered.x);
        float a = progress * 8;
        float originalLength = (-1. + std::sqrt(1. + 4. * a * texCentered.Len())) / (2. * a);
        if (a == 0.)
            originalLength = texCentered.Len();

        Vec2D originalLocation(Vec2D(0.5, 0.5) + originalLength * Vec2D(RenderBuffer::cos(ang), RenderBuffer::sin(ang)));
        // Vec2D ol( texCentered / (progress + 1. ) + Vec2D( 0.5, 0.5 ) );
        Vec2D originalShard(ShatterTransitionCode::voronoi(num * originalLocation));
        Vec2D originalCenter(originalShard.x / num, originalShard.y / num);
        float ca = std::atan2(originalCenter.y - 0.5, originalCenter.x - 0.5);
        float originalCenterLength = Vec2D(originalCenter - Vec2D(0.5, 0.5)).Len();
        float currentCenterLength = originalCenterLength + originalCenterLength * originalCenterLength * a;
        Vec2D currentCenter(Vec2D(0.5, 0.5) + currentCenterLength * Vec2D(RenderBuffer::cos(ca), RenderBuffer::sin(ca)));
        Vec2D c4((Vec2D(s, t) - currentCenter) / (1. + 0.6 * progress) + originalCenter);
        Vec2D currentShard(ShatterTransitionCode::voronoi(num * c4));

        float transition = 1.f;
        if (originalShard.Dist(currentShard) < 0.0001)
            transition = SmoothStep(0.70f, 1.0f, progress);

        xlColor toColor = tex2D(cb, c4);
        xlColor fromColor = (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, s, t);
        return lerp(toColor, fromColor, transition);
    }

    void shatterTransition(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress) {
        if (progress < 0. || progress > 1.)
            return;

        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, shatterTransition(cb0, rb1, s, t, progress));
                }
            },
            25);
    }

    // code for circles transition
    xlColor circlesTransition(const ColorBuffer& cb, const RenderBuffer* rb1, float s, float t, float progress, float n) {
        const int NumCircles = 3;

        float dummy1, dummy2;
        Vec2D cell(std::modf(snapForFract(s * n), &dummy1), std::modf(snapForFract(t * n), &dummy2));

        float m = 0.f;

        float alphaPerCircle = 1.f / float(NumCircles) + 0.01f;
        for (int i = 0; i < NumCircles; ++i) {
            float delay = i * /*0.3*/ 0.5f / (NumCircles - 1);
            float p = std::max(0.f, progress - delay);
            m += alphaPerCircle * (1.f - SmoothStep(p * 1.40, p * 1.45, Vec2D(cell - Vec2D(0.5, 0.5)).Len()));
        }

        m = std::min(1.f, m);
        return lerp(tex2D(cb, s, t), (rb1 == nullptr) ? xlBLACK : tex2D(*rb1, s, t), m);
    }

    void circlesTransition(RenderBuffer& rb0, const ColorBuffer& cb0, const RenderBuffer* rb1, float progress, int adjustValue) {
        if (progress < 0. || progress > 1.)
            return;
        double n = std::floor(interpolate(double(adjustValue), 0., 2., 100., 8., LinearInterpolater()));

        parallel_for(
            0, rb0.BufferHt, [&rb0, &cb0, &rb1, progress, n](int y) {
                float t = normCoord(y, rb0.BufferHt);
                for (int x = 0; x < rb0.BufferWi; ++x) {
                    float s = normCoord(x, rb0.BufferWi);
                    rb0.SetPixel(x, y, circlesTransition(cb0, rb1, s, t, progress, n));
                }
            },
            25);
    }
}

PixelBufferClass::PixelBufferClass(RenderContext* ctx) :
    renderContext(ctx) {
    frameTimeInMs = 50;
    model = nullptr;
    numLayers = 0;
    zbModel = nullptr;
    ssModel = nullptr;
}

PixelBufferClass::~PixelBufferClass() {
    if (ssModel != nullptr) {
        delete ssModel;
    }
    if (zbModel != nullptr) {
        delete zbModel;
    }
    for (int x = 0; x < numLayers; x++) {
        delete layers[x];
    }
    if (gpuRenderData) {
        GPURenderUtils::cleanUp(this);
    }
}

// XL_VALIDATE_NODES=1 diagnostic, paired with the one in
// Model::InitRenderBufferNodes. Off by default - IsModelValid walks the model
// set. Zero cost when unset.
static const bool xldbgValidateNodeModels = (getenv("XL_VALIDATE_NODES") != nullptr);

void PixelBufferClass::reset(int nlayers, int timing, bool isNode) {
    InvalidateOutputMap();
    // Callers are required to AbortRender before changing/deleting the
    // model this buffer points at, so model should always be non-null
    // here. Crash reports show otherwise (top mac/iPad crash); guard
    // and log so the buffer is left empty rather than dereferencing
    // a null model in InitRenderBufferNodes below.
    if (model == nullptr) {
        if (auto l = spdlog::get("render")) {
            l->error("PixelBufferClass::reset called with null model ({} layers, modelName='{}') — likely a missing AbortRender before a model change.",
                     nlayers, modelName);
        }
        for (int x = 0; x < numLayers; x++) {
            delete layers[x];
        }
        layers.clear();
        numLayers = 0;
        return;
    }
    for (int x = 0; x < numLayers; x++) {
        delete layers[x];
    }
    layers.clear();
    frameTimeInMs = timing;

    numLayers = nlayers;
    layers.resize(nlayers);

    for (int x = 0; x < numLayers; x++) {
        layers[x] = new LayerInfo(renderContext, this, model);
        layers[x]->idle = CanReleaseLayer(x);
        layers[x]->built = !layers[x]->idle;
        layers[x]->buffer.SetLayerIndex(x);
        layers[x]->buffer.SetFrameTimeInMs(frameTimeInMs);
        if (x == (numLayers - 1)) {
            // for the model "blend" layer, use the "Single Line" style so none of the nodes will overlap with others
            // in the renderbuff which can occur if the group defaults to per-preview or similar
            model->InitRenderBufferNodes("Single Line", "2D", "None", layers[x]->buffer.Nodes, layers[x]->BufferWi, layers[x]->BufferHt, layers[x]->stagger);
            layers[x]->bufferType = "Single Line";
        } else {
            if (layers[x]->built) {
                model->InitRenderBufferNodes("Default", "2D", "None", layers[x]->buffer.Nodes, layers[x]->BufferWi, layers[x]->BufferHt, layers[x]->stagger);
            }
            layers[x]->bufferType = "Default";
        }
        // A DMX model's Default buffer need not be its raw channels (a light
        // bar's is its cells), so ask the model rather than keep the
        // constructor's guess from the display type.
        layers[x]->buffer.dmx_buffer = model->IsDmxBufferStyle(layers[x]->bufferType);
        layers[x]->camera = "2D";
        layers[x]->renderingDisabled = false;
        layers[x]->bufferTransform = "None";
        layers[x]->outTransitionType = "Fade";
        layers[x]->inTransitionType = "Fade";
        layers[x]->subBuffer.clear();
        layers[x]->isChromaKey = false;
        layers[x]->chromaSensitivity = 1;
        layers[x]->freezeAfterFrame = 99999;
        layers[x]->suppressUntil = 0;
        layers[x]->chromaKeyColour = xlBLACK;
        layers[x]->sparklesColour = xlWHITE;
        layers[x]->brightnessValueCurve.clear();
        layers[x]->hueAdjustValueCurve.clear();
        layers[x]->saturationAdjustValueCurve.clear();
        layers[x]->valueAdjustValueCurve.clear();
        layers[x]->blurValueCurve.clear();
        layers[x]->sparklesValueCurve.clear();
        layers[x]->rotationValueCurve.clear();
        layers[x]->xrotationValueCurve.clear();
        layers[x]->yrotationValueCurve.clear();
        layers[x]->zoomValueCurve.clear();
        layers[x]->rotationsValueCurve.clear();
        layers[x]->pivotpointxValueCurve.clear();
        layers[x]->pivotpointyValueCurve.clear();
        layers[x]->xpivotValueCurve.clear();
        layers[x]->ypivotValueCurve.clear();
        layers[x]->BufferOffsetX = 0;
        layers[x]->BufferOffsetY = 0;
        layers[x]->stagger = 0;
        layers[x]->brightnessLevel = false;
        if (x == 0) {
            const Model* last = nullptr;
            std::vector<uint32_t> blocked;
            for (const auto& n : layers[0]->buffer.Nodes) {
                if (n != nullptr && n->model != nullptr && n->model != last) {
                    last = n->model;
                    last->GetPixelBlockedChannels(blocked);
                    if (!blocked.empty()) {
                        break;
                    }
                }
            }
            hasBlockedChannels = !blocked.empty();
        }
        if (layers[x]->built) {
            layers[x]->buffer.InitBuffer(layers[x]->BufferHt, layers[x]->BufferWi, layers[x]->bufferTransform, isNode);
            GPURenderUtils::setupRenderBuffer(this, &layers[x]->buffer, x);
        }
    }

    anyDimmingCurve = false;
    if (numLayers > 0) {
        // XL_VALIDATE_NODES=1: same check InitRenderBufferNodes makes, at the
        // other end. Which of the two fires says whether a bad node model was
        // cloned in or appeared after the buffer was built.
        const Model* lastChecked = nullptr;
        for (const auto& n : layers[0]->buffer.Nodes) {
            if (n == nullptr || n->model == nullptr) {
                continue;
            }
            if (xldbgValidateNodeModels && model != nullptr && n->model != lastChecked) {
                lastChecked = n->model; // memoize either way - one line per distinct pointer
                if (!model->GetModelManager().IsModelValid(n->model)) {
                    spdlog::critical("PixelBufferClass::reset node model is not owned by the manager on '{}': model={} ActChan={}.",
                                     modelName, (const void*)n->model, n->ActChan);
                }
            }
            if (!anyDimmingCurve && n->model->GetDimmingCurve() != nullptr) {
                anyDimmingCurve = true;
                if (!xldbgValidateNodeModels) {
                    break;
                }
            }
        }
    }
}

bool PixelBufferClass::CanReleaseLayer(int layer) const {
    if (!deferIdleLayers || layer <= 0 || layer >= numLayers - 1) {
        return false;
    }
    const LayerInfo* inf = layers[layer];
    return inf->shallowModelBuffers.empty() && inf->deepModelBuffers.empty() &&
           !(inf->keepGpuPixels && inf->buffer.pixels != inf->buffer.pixelVector.data()) &&
           (inf->buffer.gpuRenderData == nullptr || GPURenderUtils::FreesPromptly());
}

// Builds a released layer as it would be had it stayed built while idle.
void PixelBufferClass::BuildLayer(int layer) {
    LayerInfo* inf = layers[layer];
    if (inf->built) {
        return;
    }
    inf->built = true;
    const bool perModel = StartsWith(inf->bufferType, "Per Model");
    const std::string style = perModel ? std::string("Single Line") : inf->bufferType;
    model->InitRenderBufferNodes(style, inf->camera, inf->bufferTransform, inf->buffer.Nodes, inf->BufferWi, inf->BufferHt, inf->stagger,
                                 perModel && EndsWith(inf->bufferType, "Deep"));
    inf->BufferOffsetX = 0;
    inf->BufferOffsetY = 0;
    ComputeSubBuffer(inf->subBuffer, inf->buffer.Nodes,
                     inf->BufferWi, inf->BufferHt,
                     inf->BufferOffsetX, inf->BufferOffsetY,
                     0, inf->buffer.GetStartTimeMS(), inf->buffer.GetEndTimeMS());
    inf->buffer.dmx_buffer = model->IsDmxBufferStyle(style);
    inf->buffer.InitBuffer(inf->BufferHt, inf->BufferWi, inf->bufferTransform);
    GPURenderUtils::setupRenderBuffer(this, &inf->buffer, layer);
    // New pixels are opaque black, cleared ones transparent.
    if (inf->clearOnBuild) {
        inf->buffer.Clear();
    }
}

void PixelBufferClass::ReleaseLayerStorage(int layer) {
    LayerInfo* inf = layers[layer];
    inf->readWhileIdle = false;
    if (!inf->built) {
        return;
    }
    // A transition on the layer above may still be reading these pixels.
    GPURenderUtils::waitForRenderCompletion(&layers[layer - 1]->buffer);
    GPURenderUtils::waitForRenderCompletion(&inf->buffer);
    const uint64_t before = GetLayerMemoryBytes(layer);
    inf->buffer.ReleaseStorage(releaseTempPixels);
    // The mask can be in the GPU memory just freed.
    std::vector<uint8_t>().swap(inf->maskVector);
    inf->mask = nullptr;
    inf->maskSize = 0;
    inf->maskMaxSize = 0;
    decltype(inf->zeroLoadRanges)().swap(inf->zeroLoadRanges);
    decltype(inf->zeroLoadCurves)().swap(inf->zeroLoadCurves);
    const uint64_t after = GetLayerMemoryBytes(layer);
    inf->releasedBytes = before > after ? before - after : 0;
    inf->markWritten();
    inf->clearOnBuild = true;
    inf->built = false;
}

uint64_t PixelBufferClass::GetReleasedLayerMemoryBytes(int layer) const {
    const LayerInfo* inf = layers[layer];
    return inf != nullptr && !inf->built ? inf->releasedBytes : 0;
}

void PixelBufferClass::ParkLayer(int layer) {
    if (CanReleaseLayer(layer) && layers[layer]->built) {
        ReleaseLayerStorage(layer);
        layers[layer]->idle = false;
    }
}

void PixelBufferClass::ReleaseIdleLayer(int layer, bool evenIfRead) {
    if (!CanReleaseLayer(layer) || !layers[layer]->built) {
        return;
    }
    if (layers[layer]->readWhileIdle && !evenIfRead) {
        layers[layer]->readWhileIdle = false;
        return;
    }
    layers[layer]->hold = false;
    SetLayerSettings(layer, SettingsMap(), false);
}

void PixelBufferClass::InitPerModelBuffers(const ModelGroup& model, int layer, int timing) {
    BuildLayer(layer);
    for (const auto& it : model.ActiveModels()) {
        Model* m = it;
        assert(m != nullptr);
        if (m == nullptr) {
            spdlog::warn("InitPerModelBuffers: skipping null model in group '{}' (stale ActiveModels() entry).", model.GetFullName());
            continue;
        }
        RenderBuffer* buf = new RenderBuffer(renderContext, this, m);
        buf->SetLayerIndex(layer);
        buf->SetFrameTimeInMs(timing);
        m->InitGroupMemberNodes("Default", "2D", "None", buf->Nodes, buf->BufferWi, buf->BufferHt, 0);
        if (m->GetGroupHeadCount() > 0) {
            buf->dmx_buffer = false;
        }
        buf->InitBuffer(buf->BufferHt, buf->BufferWi, "None");
        GPURenderUtils::setupRenderBuffer(this, buf, layer);
        buf->perModelIndex = layers[layer]->shallowModelBuffers.size();
        layers[layer]->shallowModelBuffers.push_back(std::unique_ptr<RenderBuffer>(buf));
    }
}

void PixelBufferClass::InitPerModelBuffersDeep(const ModelGroup& model, int layer, int timing) {
    BuildLayer(layer);
    for (const auto& it : model.GetFlatModels(false, true)) {
        Model* m = it;
        assert(m != nullptr);
        if (m == nullptr) {
            spdlog::warn("InitPerModelBuffersDeep: skipping null model in group '{}' (stale GetFlatModels() entry).", model.GetFullName());
            continue;
        }
        RenderBuffer* buf = new RenderBuffer(renderContext, this, m);
        buf->SetLayerIndex(layer);
        buf->SetFrameTimeInMs(timing);
        m->InitGroupMemberNodes("Default", "2D", "None", buf->Nodes, buf->BufferWi, buf->BufferHt, 0);
        if (m->GetGroupHeadCount() > 0) {
            buf->dmx_buffer = false;
        }
        buf->InitBuffer(buf->BufferHt, buf->BufferWi, "None");
        GPURenderUtils::setupRenderBuffer(this, buf, layer);
        buf->perModelIndex = layers[layer]->deepModelBuffers.size();
        layers[layer]->deepModelBuffers.push_back(std::unique_ptr<RenderBuffer>(buf));
    }
}

void PixelBufferClass::InitBuffer(const Model& pbc, int layers, int timing) {
    modelName = pbc.GetFullName();
    model = &pbc;
    reset(layers + 1, timing);
}

void PixelBufferClass::InitStrandBuffer(const Model& pbc, int strand, int timing, int layers) {
    if (ssModel == nullptr) {
        ssModel = new SingleLineModel(pbc.GetModelManager());
    }

    ssModel->Reset(pbc.GetStrandLength(strand), pbc, strand);
    model = ssModel;
    reset(layers + 1, timing);
}

void PixelBufferClass::InitNodeBuffer(const Model& pbc, int strand, int node, int timing) {
    modelName = pbc.GetFullName();
    if (ssModel == nullptr) {
        ssModel = new SingleLineModel(pbc.GetModelManager());
    }
    ssModel->Reset(1, pbc, strand, node);
    model = ssModel;
    reset(2, timing, true);
}

void PixelBufferClass::ReleaseIdleLayerResources(int layer, int keepEffectId) {
    if (layer < 0 || layer >= (int)layers.size() || layers[layer] == nullptr) {
        return;
    }
    layers[layer]->buffer.ReleaseIdleCaches(keepEffectId);
    if (layers[layer]->modelBuffers != nullptr) {
        for (auto& mb : *layers[layer]->modelBuffers) {
            mb->ReleaseIdleCaches(keepEffectId);
        }
    }
}

void PixelBufferClass::Clear(int which) {
    if (which != -1) {
        layers[which]->clear(); // just clear this one
    } else {
        for (auto& a : layers) {
            a->clear();
        }
    }
}

void PixelBufferClass::GetNodeChannelValues(size_t nodenum, unsigned char* buf) {
    FlushDeferredNodeColors();
    layers[0]->buffer.Nodes[nodenum]->GetForChannels(buf);
}
void PixelBufferClass::SetNodeChannelValues(size_t nodenum, const unsigned char* buf) {
    FlushDeferredNodeColors();
    layers[0]->markNodesWritten();
    layers[0]->buffer.Nodes[nodenum]->SetFromChannels(buf);
}
xlColor PixelBufferClass::GetNodeColor(size_t nodenum) const {
    FlushDeferredNodeColors();
    xlColor color;
    layers[0]->buffer.Nodes[nodenum]->GetColor(color);
    return color;
}
const xlColor &PixelBufferClass::GetNodeMaskColor(size_t nodenum) const {
    return layers[0]->buffer.Nodes[nodenum]->GetMaskColor();
}
uint32_t PixelBufferClass::NodeStartChannel(size_t nodenum) const {
    return layers[0]->buffer.Nodes.size() && nodenum < layers[0]->buffer.Nodes.size() ? layers[0]->buffer.Nodes[nodenum]->ActChan : 0;
}
uint32_t PixelBufferClass::GetNodeCount() const {
    return layers[0]->buffer.Nodes.size();
}
uint32_t PixelBufferClass::GetChanCountPerNode() const {
    uint32_t NodeCnt = GetNodeCount();
    if (NodeCnt == 0) {
        return 0;
    }
    return layers[0]->buffer.Nodes[0]->GetChanCount();
}

bool MixTypeHandlesAlpha(MixTypes mt) {
    return mt == MixTypes::Mix_Normal;
}

static std::map<std::string, MixTypes> MixTypesMap = {
    { "Effect 1", MixTypes::Mix_Effect1 },
    { "Effect 2", MixTypes::Mix_Effect2 },
    { "1 is Mask", MixTypes::Mix_Mask1 },
    { "2 is Mask", MixTypes::Mix_Mask2 },
    { "1 is Unmask", MixTypes::Mix_Unmask1 },
    { "2 is Unmask", MixTypes::Mix_Unmask2 },
    { "1 is True Unmask", MixTypes::Mix_TrueUnmask1 },
    { "2 is True Unmask", MixTypes::Mix_TrueUnmask2 },
    { "1 reveals 2", MixTypes::Mix_1_reveals_2 },
    { "2 reveals 1", MixTypes::Mix_2_reveals_1 },
    { "Shadow 1 on 2", MixTypes::Mix_Shadow_1on2 },
    { "Shadow 2 on 1", MixTypes::Mix_Shadow_2on1 },
    { "Layered", MixTypes::Mix_Layered },
    { "Normal", MixTypes::Mix_Normal },
    { "Highlight", MixTypes::Mix_Highlight },
    { "Highlight Vibrant", MixTypes::Mix_Highlight_Vibrant },
    { "Additive", MixTypes::Mix_Additive },
    { "Subtractive", MixTypes::Mix_Subtractive },
    { "Brightness", MixTypes::Mix_AsBrightness },
    { "Average", MixTypes::Mix_Average },
    { "Bottom-Top", MixTypes::Mix_BottomTop },
    { "Left-Right", MixTypes::Mix_LeftRight },
    { "Max", MixTypes::Mix_Max },
    { "Min", MixTypes::Mix_Min }
};

std::vector<std::string> PixelBufferClass::GetMixTypes() {
    std::vector<std::string> res;
    for (const auto& it : MixTypesMap) {
        res.push_back(it.first);
    }
    return res;
}

// convert MixName to MixType enum
void PixelBufferClass::SetMixType(int layer, const std::string& MixName) {
    auto it = MixTypesMap.find(MixName);
    if (it == MixTypesMap.end()) {
        layers[layer]->mixType = MixTypes::Mix_Effect1;
    } else {
        layers[layer]->mixType = it->second;
    }
    layers[layer]->buffer.SetAllowAlphaChannel(MixTypeHandlesAlpha(layers[layer]->mixType));
}

double ColourDistance(xlColor e1, xlColor e2) {
    long rmean = ((long)e1.red + (long)e2.red) / 2;
    long r = (long)e1.red - (long)e2.red;
    long g = (long)e1.green - (long)e2.green;
    long b = (long)e1.blue - (long)e2.blue;
    return sqrt((((512 + rmean) * r * r) >> 8) + 4 * g * g + (((767 - rmean) * b * b) >> 8));
}

void PixelBufferClass::mixColors(int x, int y, xlColor& fg, xlColor& bg, int layerNum) {
    static const int n = 0; // increase to change the curve of the crossfade

    LayerInfo* layer = layers[layerNum];
    const xlColor unfaded = fg; // Average fades the layer's weight, not its colour
    if (!layer->buffer.allowAlpha && layer->fadeFactor != 1.0) {
        // need to fade the first here as we're not mixing anything
        HSVValue hsv0 = fg.asHSV();
        hsv0.value *= layer->fadeFactor;
        fg = hsv0;
    }

    // Apply ChromaKey if it is enabled
    if (layer->isChromaKey) {
        xlColor c(fg);
        if (c.alpha < 255) {
            c.red = (int)(c.red * c.alpha) / 255;
            c.green = (int)(c.green * c.alpha) / 255;
            c.blue = (int)(c.blue * c.alpha) / 255;
            c.alpha = 255;
        }
        if (ColourDistance(c, layer->chromaKeyColour) < layer->chromaSensitivity * 402 / 255) {
            return;
        }
    }

    float effectMixThreshold = layer->outputEffectMixThreshold;
    switch (layer->mixType) {
    case MixTypes::Mix_Normal:
        fg.alpha = fg.alpha * layer->fadeFactor * (1.0 - effectMixThreshold);
        bg.AlphaBlendForgroundOnto(fg);
        break;
    case MixTypes::Mix_Effect1:
    case MixTypes::Mix_Effect2: {
        double emt, emtNot;
        if (!layer->effectMixVaries) {
            emt = effectMixThreshold;
            if ((emt > 0.000001) && (emt < 0.99999)) {
                emtNot = 1 - effectMixThreshold;
                // make cross-fade linear
                emt = cos((M_PI / 4) * (pow(2 * emt - 1, 2 * n + 1) + 1));
                emtNot = cos((M_PI / 4) * (pow(2 * emtNot - 1, 2 * n + 1) + 1));
            } else {
                emtNot = effectMixThreshold;
                emt = 1 - effectMixThreshold;
            }
        } else {
            emt = effectMixThreshold;
            emtNot = 1 - effectMixThreshold;
        }

        if (layer->mixType == MixTypes::Mix_Effect2) {
            fg.Set(fg.Red() * (emtNot), fg.Green() * (emtNot), fg.Blue() * (emtNot));
            bg.Set(bg.Red() * (emt), bg.Green() * (emt), bg.Blue() * (emt));
        } else {
            fg.Set(fg.Red() * (emt), fg.Green() * (emt), fg.Blue() * (emt));
            bg.Set(bg.Red() * (emtNot), bg.Green() * (emtNot), bg.Blue() * (emtNot));
        }
        bg.Set(fg.Red() + bg.Red(), fg.Green() + bg.Green(), fg.Blue() + bg.Blue());
        break;
    }
    case MixTypes::Mix_Mask1: {
        // first masks second
        HSVValue hsv0 = fg.asHSV();
        if (hsv0.value > effectMixThreshold) {
            bg.Set(0, 0, 0);
        }
        break;
    }
    case MixTypes::Mix_Mask2: {
        // second masks first
        HSVValue hsv1 = bg.asHSV();
        if (hsv1.value <= effectMixThreshold) {
            bg = fg;
        } else {
            bg.Set(0, 0, 0);
        }
        break;
    }
    case MixTypes::Mix_Unmask1: {
        // first unmasks second
        HSVValue hsv0 = fg.asHSV();
        if (hsv0.value > effectMixThreshold) {
            HSVValue hsv1 = bg.asHSV();
            hsv1.value = hsv0.value;
            bg = hsv1;
        } else {
            bg.Set(0, 0, 0);
        }
        break;
    }
    case MixTypes::Mix_TrueUnmask1: {
        // first unmasks second
        HSVValue hsv0 = fg.asHSV();
        if (hsv0.value <= effectMixThreshold) {
            bg.Set(0, 0, 0);
        }
        break;
    }
    case MixTypes::Mix_Unmask2: {
        // second unmasks first
        HSVValue hsv1 = bg.asHSV();
        if (hsv1.value > effectMixThreshold) {
            HSVValue hsv0 = fg.asHSV();
            // if effect 2 is non black
            hsv0.value = hsv1.value;
            bg = hsv0;
        } else {
            bg.Set(0, 0, 0);
        }
        break;
    }
    case MixTypes::Mix_TrueUnmask2: {
        // second unmasks first
        HSVValue hsv1 = bg.asHSV();
        if (hsv1.value > effectMixThreshold) {
            // if effect 2 is non black
            bg = fg;
        } else {
            bg.Set(0, 0, 0);
        }
        break;
    }
    case MixTypes::Mix_Shadow_1on2: {
        // Effect 1 shadows onto effect 2
        HSVValue hsv0 = fg.asHSV();
        HSVValue hsv1 = bg.asHSV();
        //   if (hsv0.value > effectMixThreshold[layer]) {
        // if effect 1 is non black
        //  to shadow we will shift the hue on the primary layer using the hue and brightness from the
        //  other layer
        if (hsv0.value > 0.0)
            hsv1.hue = hsv1.hue + (hsv0.value * (hsv1.hue - hsv0.hue)) / 5.0;
        // hsv1.value = hsv0.value;
        // hsv1.saturation = hsv0.saturation;
        bg = hsv1;
        //   }
        break;
    }
    case MixTypes::Mix_Shadow_2on1: {
        // Effect 2 shadows onto effect 1
        HSVValue hsv0 = fg.asHSV();
        HSVValue hsv1 = bg.asHSV();
        // if effect 1 is non black
        if (hsv1.value > 0.0) {
            hsv0.hue = hsv0.hue + (hsv1.value * (hsv0.hue - hsv1.hue)) / 2.0;
        }
        bg = hsv0;
        break;
    }
    case MixTypes::Mix_Layered: {
        HSVValue hsv1 = bg.asHSV();
        if (hsv1.value <= effectMixThreshold) {
            bg = fg;
        }
        break;
    }
    case MixTypes::Mix_Average:
        // only average when both colors are non-black
        if (bg == xlBLACK || bg.alpha == 0) {
            bg = fg;
        } else if (unfaded != xlBLACK && unfaded.alpha != 0) {
            // a layer drawn with its own alpha channel is not faded
            if (layer->buffer.allowAlpha || layer->fadeFactor == 1.0) {
                bg.Set((fg.Red() + bg.Red()) / 2, (fg.Green() + bg.Green()) / 2, (fg.Blue() + bg.Blue()) / 2, (fg.alpha + bg.alpha) / 2);
            } else {
                const float w = 0.5f * (float)layer->fadeFactor;
                auto mix = [w](int f, int b) { return (uint8_t)(b + (f - b) * w + 0.5f); };
                bg.Set(mix(unfaded.red, bg.red), mix(unfaded.green, bg.green), mix(unfaded.blue, bg.blue), mix(unfaded.alpha, bg.alpha));
            }
        }
        break;
    case MixTypes::Mix_BottomTop:
        bg = y < layer->BufferHt / 2 ? fg : bg;
        break;
    case MixTypes::Mix_LeftRight:
        bg = x < layer->BufferWi / 2 ? fg : bg;
        break;
    case MixTypes::Mix_1_reveals_2: {
        HSVValue hsv0 = fg.asHSV();
        bg = hsv0.value > effectMixThreshold ? fg : bg; // if effect 1 is non black
        break;
    }
    case MixTypes::Mix_2_reveals_1: {
        HSVValue hsv1 = bg.asHSV();
        bg = hsv1.value > effectMixThreshold ? bg : fg; // if effect 2 is non black
        break;
    }
    case MixTypes::Mix_Highlight: {
        bool effect1HasColor = (fg.red > 0 || fg.green > 0 || fg.blue > 0);
        bool effect2HasColor = (bg.red > 0 || bg.green > 0 || bg.blue > 0);
        HSVValue hsv1 = bg.asHSV();

        if (effect1HasColor && (effect2HasColor || hsv1.value > effectMixThreshold)) {
            bg = fg;
        }
    } break;
    case MixTypes::Mix_Highlight_Vibrant: {
        HSVValue hsv1 = bg.asHSV();
        if (hsv1.value > effectMixThreshold) {
            int r = fg.red + bg.red;
            int g = fg.green + bg.green;
            int b = fg.blue + bg.blue;

            if (r > 255)
                r = 255;
            if (g > 255)
                g = 255;
            if (b > 255)
                b = 255;

            bg.Set(r, g, b);
        }
    } break;
    case MixTypes::Mix_Additive: {
        int r = fg.red + bg.red;
        int g = fg.green + bg.green;
        int b = fg.blue + bg.blue;
        if (r > 255)
            r = 255;
        if (g > 255)
            g = 255;
        if (b > 255)
            b = 255;
        bg.Set(r, g, b);
    } break;
    case MixTypes::Mix_Subtractive: {
        int r = bg.red - fg.red;
        int g = bg.green - fg.green;
        int b = bg.blue - fg.blue;
        if (r < 0)
            r = 0;
        if (g < 0)
            g = 0;
        if (b < 0)
            b = 0;
        bg.Set(r, g, b);
    } break;

    case MixTypes::Mix_Min: {
        float alpha = (float)fg.alpha / 255.0;
        int r = std::min(fg.red, bg.red) * alpha;
        int g = std::min(fg.green, bg.green) * alpha;
        int b = std::min(fg.blue, bg.blue) * alpha;
        bg.Set(r, g, b);
    } break;
    case MixTypes::Mix_Max: {
        float alpha = (float)fg.alpha / 255.0;
        int r = std::max(fg.red, bg.red) * alpha;
        int g = std::max(fg.green, bg.green) * alpha;
        int b = std::max(fg.blue, bg.blue) * alpha;
        bg.Set(r, g, b);
    } break;
    case MixTypes::Mix_AsBrightness: {
        float alpha = (float)fg.alpha / 255.0;
        int r = fg.red * bg.red / 255 * alpha;
        int g = fg.green * bg.green / 255 * alpha;
        int b = fg.blue * bg.blue / 255 * alpha;
        bg.Set(r, g, b);
    } break;
    case MixTypes::Mix_LAST: // sentinel/count terminator, never a real mix type
        break;
    }
}

void PixelBufferClass::PrepareMixedColorParams(const std::vector<bool>& validLayers, int EffectPeriod) {
    for (int layer = numLayers - 1; layer >= 0; layer--) {
        if (validLayers[layer]) {
            layers[layer]->calculateColorAdjust(EffectPeriod, layers[layer]->mixedColorAdjust);
            layers[layer]->mixedColorAdjustPeriod = EffectPeriod;
        }
    }
}

void PixelBufferClass::FillCanvasGaps(int layer, const std::vector<bool>& validLayers, int EffectPeriod) {
    layers[layer]->markWritten();
    RenderBuffer& rb = layers[layer]->buffer;
    PrepareMixedColorParams(validLayers, EffectPeriod);
    const auto& runs = rb.GetUncoveredPixelRuns();
    if (runs.empty()) {
        return;
    }
    size_t gapPixels = 0;
    for (const auto& r : runs) {
        gapPixels += r.len;
    }
    // at least ~256 pixels per task, so a few scattered gaps stay on this thread
    const int minStep = (int)std::max((size_t)1, (runs.size() * 256 + gapPixels - 1) / gapPixels);
    const int w = rb.BufferWi;
    parallel_for(0, (int)runs.size(), [&](int i) {
        const RenderBuffer::PixelRun& r = runs[i];
        const int y = (int)(r.start / w);
        const int x0 = (int)(r.start % w);
        xlColor c;
        for (int x = x0; x < x0 + (int)r.len; ++x) {
            GetMixedColor(x, y, c, validLayers, EffectPeriod);
            rb.SetPixel(x, y, c);
        }
    }, minStep);
}

bool PixelBufferClass::CanvasPreloadWritesWholeLayer(int layer) const {
    return !layers[layer]->buffer.dmx_buffer && layers[layer]->modelBuffers == nullptr;
}

bool PixelBufferClass::CanvasPreloadFillsOnlyLayer(int layer, const std::vector<bool>& validLayers) const {
    // Per Model buffers also get a copy. The node count sizes the backends'
    // accumulators, so a layer that differs in it from layer 0 is left alone.
    return layers[layer]->modelBuffers == nullptr && layers[layer]->buffer.Nodes.size() == layers[0]->buffer.Nodes.size() &&
           std::find(validLayers.begin(), validLayers.end(), true) == validLayers.end();
}

void PixelBufferClass::GetMixedColor(int lx, int ly, xlColor& c, const std::vector<bool>& validLayers, int EffectPeriod) {
    

    int cnt = 0;
    c = xlBLACK;
    xlColor color;

    for (int layer = numLayers - 1; layer >= 0; layer--) {
        if (validLayers[layer]) {
            auto thelayer = layers[layer];

            int x = lx - thelayer->BufferOffsetX;
            int y = ly - thelayer->BufferOffsetY;

            // TEMPORARY - THIS SHOULD BE REMOVED BUT I WANT TO SEE WHAT IS CAUSING SOME RANDOM CRASHES - KW - 2017.7
            if (thelayer == nullptr) {
                spdlog::critical("PixelBufferClass::GetMixedColor thelayer is nullptr ... this is going to crash.");
            }

            if (x >= thelayer->BufferWi || y >= thelayer->BufferHt || x < 0 || y < 0) {
                // out of bounds
            } else {
                if (thelayer->isMasked(x, y) || x < 0 || y < 0 || x >= thelayer->BufferWi || y >= thelayer->BufferHt) {
                    color.Set(0, 0, 0, 0);
                } else {
                    thelayer->buffer.GetPixel(x, y, color);
                }

                LayerInfo::ColorAdjust localAdjust;
                const LayerInfo::ColorAdjust* adjust = &thelayer->mixedColorAdjust;
                if (thelayer->mixedColorAdjustPeriod != EffectPeriod) {
                    // no PrepareMixedColorParams for this period - fall back to a
                    // local copy so concurrent callers don't write the layer
                    thelayer->calculateColorAdjust(EffectPeriod, localAdjust);
                    adjust = &localAdjust;
                }
                const float ha = adjust->hueAdjust;
                const float sa = adjust->saturationAdjust;
                const float va = adjust->valueAdjust;

                // adjust for HSV adjustments
                if (adjust->needsHSVAdjust) {
                    HSVValue hsv = color.asHSV();

                    if (ha != 0) {
                        hsv.hue += ha;
                        if (hsv.hue < 0) {
                            hsv.hue += 1.0;
                        } else if (hsv.hue > 1) {
                            hsv.hue -= 1.0;
                        }
                    }

                    if (sa != 0) {
                        hsv.saturation += sa;
                        if (hsv.saturation < 0) {
                            hsv.saturation = 0.0;
                        } else if (hsv.saturation > 1) {
                            hsv.saturation = 1.0;
                        }
                    }

                    if (va != 0) {
                        hsv.value += va;
                        if (hsv.value < 0) {
                            hsv.value = 0.0;
                        } else if (hsv.value > 1) {
                            hsv.value = 1.0;
                        }
                    }

                    unsigned char alpha = color.Alpha();
                    color = hsv;
                    color.alpha = alpha;
                }

                const int b = adjust->brightnessAdjust;
                if (thelayer->contrast != 0) {
                    // contrast is not 0, can handle brightness change at same time
                    HSVValue hsv = color.asHSV();
                    hsv.value = hsv.value * ((float)b / 100.0f);

                    // Apply Contrast
                    if (hsv.value < 0.5f) {
                        // reduce brightness when below 0.5 in the V value or increase if > 0.5
                        hsv.value = hsv.value - (hsv.value * ((float)thelayer->contrast / 100.0f));
                    } else {
                        hsv.value = hsv.value + (hsv.value * ((float)thelayer->contrast / 100.0f));
                    }

                    if (hsv.value < 0.0)
                        hsv.value = 0.0;
                    if (hsv.value > 1.0)
                        hsv.value = 1.0;
                    unsigned char alpha = color.Alpha();
                    color = hsv;
                    color.alpha = alpha;
                } else if (b != 100) {
                    // just brightness
                    float ba = b;
                    ba /= 100.0f;
                    float f = color.red * ba;
                    color.red = std::min((int)f, 255);
                    f = color.green * ba;
                    color.green = std::min((int)f, 255);
                    f = color.blue * ba;
                    color.blue = std::min((int)f, 255);
                }

                if (cnt > 0) {
                    mixColors(x, y, color, c, layer);
                } else if (thelayer->fadeFactor != 1.0) {
                    // need to fade the first here as we're not mixing anything
                    HSVValue hsv = color.asHSV();
                    hsv.value *= thelayer->fadeFactor;
                    if (color.alpha != 255) {
                        hsv.value *= color.alpha;
                        hsv.value /= 255.0f;
                    }
                    c = hsv;
                } else {
                    c.AlphaBlendForgroundOnto(color);
                }

                cnt++;
            }
        }
    }
}

// http://blog.ivank.net/fastest-gaussian-blur.html
static void boxesForGauss(int d, int n, std::vector<float>& boxes) // standard deviation, number of boxes
{
    // Only d = 2..15 is tabulated below. A larger radius reaches here from a blur
    // value curve or a migrated legacy EffectBlur setting (neither is clamped, and
    // there is no UI slider bounding SLIDER_Blur), and would leave boxes empty for
    // the back() below.
    if (d > 15) {
        d = 15;
    }
    switch (d) {
    case 2:
    case 3:
        boxes.push_back(1.0);
        break;
    case 4:
    case 5:
    case 6:
        boxes.push_back(3.0);
        break;
    case 7:
    case 8:
    case 9:
        boxes.push_back(5.0);
        break;
    case 10:
    case 11:
    case 12:
        boxes.push_back(7.0);
        break;
    case 13:
    case 14:
    case 15:
        boxes.push_back(9.0);
        break;
    default:
        break;
    }
    float b = boxes.back();
    switch (d) {
    case 2:
    case 4:
    case 5:
    case 7:
    case 8:
    case 10:
    case 11:
    case 13:
    case 14:
        boxes.push_back(b);
        break;
    default:
        boxes.push_back(b + 2.0);
        break;
    }
    switch (d) {
    case 4:
    case 7:
    case 10:
    case 13:
        boxes.push_back(b);
        break;
    default:
        boxes.push_back(b + 2.0);
    }
}

#define RED(a, b) a[(b) * 4]
#define GREEN(a, b) a[(b) * 4 + 1]
#define BLUE(a, b) a[(b) * 4 + 2]
#define ALPHA(a, b) a[(b) * 4 + 3]
static inline void SET(std::vector<float>& ar, int idx, float r, float g, float b, float a) {
    idx *= 4;
    ar[idx++] = r;
    ar[idx++] = g;
    ar[idx++] = b;
    ar[idx] = a;
}

static void boxBlurH_4(const std::vector<float>& scl, std::vector<float>& tcl, int w, int h, float r) {
    float iarr = 1.0f / (r + r + 1.0f);
    for (int i = 0; i < h; i++) {
        int ti = i * w;
        int li = ti;
        int ri = ti + r;
        int maxri = ti + w - 1;
        int fvIdx = ti;
        int lvIdx = ti + w - 1;

        float valr = (r + 1.0) * RED(scl, fvIdx);
        float valg = (r + 1.0) * GREEN(scl, fvIdx);
        float valb = (r + 1.0) * BLUE(scl, fvIdx);
        float vala = (r + 1.0) * ALPHA(scl, fvIdx);

        float fvRed = RED(scl, fvIdx);
        float fvGreen = GREEN(scl, fvIdx);
        float fvBlue = BLUE(scl, fvIdx);
        float fvAlpha = ALPHA(scl, fvIdx);
        float lvRed = RED(scl, lvIdx);
        float lvGreen = GREEN(scl, lvIdx);
        float lvBlue = BLUE(scl, lvIdx);
        float lvAlpha = ALPHA(scl, lvIdx);

        for (int j = 0; j < r; j++) {
            int idx = j < w ? ti + j : lvIdx;
            valr += RED(scl, idx);
            valg += GREEN(scl, idx);
            valb += BLUE(scl, idx);
            vala += ALPHA(scl, idx);
        }
        for (int j = 0; j <= r; j++) {
            int idx = ri <= maxri ? ri++ : lvIdx;
            valr += RED(scl, idx) - fvRed;
            valg += GREEN(scl, idx) - fvGreen;
            valb += BLUE(scl, idx) - fvBlue;
            vala += ALPHA(scl, idx) - fvAlpha;

            if (ti <= maxri) {
                SET(tcl, ti, valr * iarr, valg * iarr, valb * iarr, vala * iarr);
                ti++;
            }
        }
        for (int j = r + 1; j < w - r; j++) {
            int c = ri <= maxri ? ri++ : lvIdx;
            int c2 = li <= maxri ? li++ : lvIdx;
            valr += RED(scl, c) - RED(scl, c2);
            valg += GREEN(scl, c) - GREEN(scl, c2);
            valb += BLUE(scl, c) - BLUE(scl, c2);
            vala += ALPHA(scl, c) - ALPHA(scl, c2);
            if (ti <= maxri) {
                SET(tcl, ti, valr * iarr, valg * iarr, valb * iarr, vala * iarr);
                ti++;
            }
        }

        for (int j = w - r; j < w; j++) {
            int c2 = li <= maxri ? li++ : lvIdx;
            valr += lvRed - RED(scl, c2);
            valg += lvGreen - GREEN(scl, c2);
            valb += lvBlue - BLUE(scl, c2);
            vala += lvAlpha - ALPHA(scl, c2);
            if (ti <= maxri) {
                SET(tcl, ti, valr * iarr, valg * iarr, valb * iarr, vala * iarr);
                ti++;
            }
        }
    }
}

static void boxBlurT_4(const std::vector<float>& scl, std::vector<float>& tcl, int w, int h, float r) {
    float iarr = 1.0f / (r + r + 1.0f);
    for (int i = 0; i < w; i++) {
        int ti = i;
        int li = ti;
        int ri = ti + r * w;

        int maxri = ti + w * (h - 1);

        int fvIdx = ti;
        int lvIdx = ti + w * (h - 1);

        float fvRed = RED(scl, fvIdx);
        float fvGreen = GREEN(scl, fvIdx);
        float fvBlue = BLUE(scl, fvIdx);
        float fvAlpha = ALPHA(scl, fvIdx);
        float lvRed = RED(scl, lvIdx);
        float lvGreen = GREEN(scl, lvIdx);
        float lvBlue = BLUE(scl, lvIdx);
        float lvAlpha = ALPHA(scl, lvIdx);

        float valr = (r + 1) * fvRed;
        float valg = (r + 1) * fvGreen;
        float valb = (r + 1) * fvBlue;
        float vala = (r + 1) * fvAlpha;

        for (int j = 0; j < r; j++) {
            int idx = j < w ? ti + j * w : lvIdx;
            valr += RED(scl, idx);
            valg += GREEN(scl, idx);
            valb += BLUE(scl, idx);
            vala += ALPHA(scl, idx);
        }
        for (int j = 0; j <= r; j++) {
            int idx = ri <= maxri ? ri : lvIdx;
            valr += RED(scl, idx) - fvRed;
            valg += GREEN(scl, idx) - fvGreen;
            valb += BLUE(scl, idx) - fvBlue;
            vala += ALPHA(scl, idx) - fvAlpha;
            if (ti <= maxri) {
                SET(tcl, ti, valr * iarr, valg * iarr, valb * iarr, vala * iarr);
            }
            ri += w;
            ti += w;
        }
        for (int j = r + 1; j < h - r; j++) {
            int c = ri <= maxri ? ri : lvIdx;
            int c2 = li <= maxri ? li : lvIdx;
            valr += RED(scl, c) - RED(scl, c2);
            valg += GREEN(scl, c) - GREEN(scl, c2);
            valb += BLUE(scl, c) - BLUE(scl, c2);
            vala += ALPHA(scl, c) - ALPHA(scl, c2);
            if (ti <= maxri) {
                SET(tcl, ti, valr * iarr, valg * iarr, valb * iarr, vala * iarr);
            }
            li += w;
            ri += w;
            ti += w;
        }
        for (int j = h - r; j < h; j++) {
            int c2 = li <= maxri ? li : lvIdx;
            valr += lvRed - RED(scl, c2);
            valg += lvGreen - GREEN(scl, c2);
            valb += lvBlue - BLUE(scl, c2);
            vala += lvAlpha - ALPHA(scl, c2);
            if (ti <= maxri) {
                SET(tcl, ti, valr * iarr, valg * iarr, valb * iarr, vala * iarr);
            }
            li += w;
            ti += w;
        }
    }
}

static void boxBlur_4(std::vector<float>& scl, std::vector<float>& tcl, int w, int h, float r, int size) {
    tcl = scl;
    // memcpy(tcl, scl, sizeof(float)*4*size);
    boxBlurH_4(tcl, scl, w, h, r);
    boxBlurT_4(scl, tcl, w, h, r);
}

static void gaussBlur_4(std::vector<float>& scl, std::vector<float>& tcl, int w, int h, int r, int size) {
    std::vector<float> bxs;
    boxesForGauss(r - 1, 3, bxs);
    boxBlur_4(scl, tcl, w, h, (bxs[0] - 1) / 2, size);
    boxBlur_4(tcl, scl, w, h, (bxs[1] - 1) / 2, size);
    boxBlur_4(scl, tcl, w, h, (bxs[2] - 1) / 2, size);
}

static inline int roundInt(float r) {
    int tmp = static_cast<int>(r);
    tmp += (r - tmp >= .5) - (r - tmp <= -.5);
    return tmp;
}

// Box blur with a (2 * d + 1) square window whose taps weigh innerWeight per
// axis, except the two end taps, which weigh 1. Taps outside the buffer are
// dropped. The weights are separable, so each row sums its columns first and then
// those sums across; the only rounding is one truncating divide at the end, which
// keeps the result identical to summing the whole window (and to the GPU kernels).
static void smallBoxBlur(const xlColor* src, xlColor* dst, int w, int h, int d, int innerWeight) {
    static_assert(sizeof(xlColor) == 4);
    auto tapWeight = [d, innerWeight](int offset) { return (uint32_t)(std::abs(offset) < d ? innerWeight : 1); };
    auto weightSum = [&](int pos, int size) {
        uint32_t sum = 0;
        for (int i = std::max(0, pos - d); i <= std::min(size - 1, pos + d); ++i) {
            sum += tapWeight(i - pos);
        }
        return sum;
    };

    static thread_local std::vector<uint32_t> columnSums;
    columnSums.resize((size_t)w * 4);
    uint32_t* const cols = columnSums.data();

    // Every pixel in [x0, x1) has its whole window inside the row.
    const int x0 = std::min(d, w);
    const int x1 = std::max(x0, w - d);

    for (int y = 0; y < h; ++y) {
        std::fill(columnSums.begin(), columnSums.end(), 0u);
        for (int j = std::max(0, y - d); j <= std::min(h - 1, y + d); ++j) {
            const uint32_t weight = tapWeight(j - y);
            const uint8_t* row = reinterpret_cast<const uint8_t*>(src + (size_t)j * w);
            for (int i = 0; i < w * 4; ++i) {
                cols[i] += weight * row[i];
            }
        }
        const uint32_t rowWeight = weightSum(y, h);
        uint8_t* out = reinterpret_cast<uint8_t*>(dst + (size_t)y * w);

        auto edgePixel = [&](int x) {
            uint32_t sum[4] = { 0, 0, 0, 0 };
            for (int i = std::max(0, x - d); i <= std::min(w - 1, x + d); ++i) {
                const uint32_t weight = tapWeight(i - x);
                for (int c = 0; c < 4; ++c) {
                    sum[c] += weight * cols[i * 4 + c];
                }
            }
            const uint32_t total = weightSum(x, w) * rowWeight;
            for (int c = 0; c < 4; ++c) {
                out[x * 4 + c] = (uint8_t)(sum[c] / total);
            }
        };
        for (int x = 0; x < x0; ++x) {
            edgePixel(x);
        }
        for (int x = x1; x < w; ++x) {
            edgePixel(x);
        }

        // Multiplying by the rounded-up reciprocal equals the integer divide for
        // every sum up to 255 * total while 255 * total * total < 2^32.
        const uint32_t total = (uint32_t)(innerWeight * (2 * d - 1) + 2) * rowWeight;
        const bool useReciprocal = total < 4096;
        const uint64_t reciprocal = (1ULL << 32) / total + 1;
        if (d == 1 && useReciprocal) {
            // Blur 2 and 3, written so that it vectorises.
            for (int i = x0 * 4; i < x1 * 4; ++i) {
                const uint32_t sum = cols[i - 4] + (uint32_t)innerWeight * cols[i] + cols[i + 4];
                out[i] = (uint8_t)((sum * reciprocal) >> 32);
            }
            continue;
        }
        for (int x = x0; x < x1; ++x) {
            uint32_t sum[4];
            for (int c = 0; c < 4; ++c) {
                sum[c] = cols[(x - d) * 4 + c] + cols[(x + d) * 4 + c];
            }
            for (int i = x - d + 1; i < x + d; ++i) {
                for (int c = 0; c < 4; ++c) {
                    sum[c] += (uint32_t)innerWeight * cols[i * 4 + c];
                }
            }
            for (int c = 0; c < 4; ++c) {
                out[x * 4 + c] = (uint8_t)(useReciprocal ? (sum[c] * reciprocal) >> 32 : sum[c] / total);
            }
        }
    }
}

void PixelBufferClass::Blur(LayerInfo* layer, float offset) {
    int b;
    if (layer->BlurValueCurve.IsActive()) {
        b = (int)layer->BlurValueCurve.GetOutputValueAt(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
    } else {
        b = layer->blur;
    }

    if (layer->BufferWi == 1 && layer->BufferHt == 1) {
        return;
    }
    if (b < 2) {
        return;
    }
    if (b > 2 && layer->BufferWi > 6 && layer->BufferHt > 6) {
        if (!GPURenderUtils::Blur(&layer->buffer, b)) {
            GPURenderUtils::waitForRenderCompletion(&layer->buffer);
            int os = std::max((int)layer->buffer.pixelVector.size(), layer->BufferWi * layer->BufferHt);
            int pixCount = layer->buffer.pixelVector.size();
            std::vector<float> input;
            input.resize(os * 4);
            std::vector<float> tmp;
            tmp.resize(os * 4);
            // float * input = new float[pixCount * 4];
            // float * tmp = new float[pixCount * 4];
            for (int x = 0; x < pixCount; x++) {
                const xlColor& c = layer->buffer.pixels[x];
                input[x * 4] = c.red;
                input[x * 4 + 1] = c.green;
                input[x * 4 + 2] = c.blue;
                input[x * 4 + 3] = c.alpha;
            }
            gaussBlur_4(input, tmp, layer->BufferWi, layer->BufferHt, b, pixCount);

            for (int x = 0; x < pixCount; x++) {
                layer->buffer.pixels[x].Set(roundInt(tmp[x * 4]),
                                            roundInt(tmp[x * 4 + 1]),
                                            roundInt(tmp[x * 4 + 2]),
                                            roundInt(tmp[x * 4 + 3]));
            }
        }
    } else {
        // small blur
        // An even blur spans b + 1 taps and gives the two end taps half weight,
        // so that the window stays centred and the image does not move.
        const int d = b / 2;
        const int innerWeight = (b % 2 == 0) ? 2 : 1;
        // If the buffer is already on the GPU (effects rendered there), do the box
        // blur on the GPU too so the whole chain stays in one command queue and we
        // avoid the block/download/CPU-blur/upload bounce. The GPU kernel is
        // bit-identical to the CPU loop below (integer weighted window sum).
        // Returns false (-> CPU path) when the buffer is CPU-resident or GPU is
        // unavailable.
        if (GPURenderUtils::BoxBlur(&layer->buffer, d, innerWeight)) {
            return;
        }
        GPURenderUtils::waitForRenderCompletion(&layer->buffer);
        layer->buffer.SnapshotTransformScratch();
        RenderBuffer& rb = layer->buffer;
        const int W = layer->BufferWi;
        const int H = layer->BufferHt;
        if (!rb.dmx_buffer && W > 0 && H > 0 && rb.BufferWi == W && rb.BufferHt == H &&
            rb.transformScratch.size() >= (size_t)W * (size_t)H && rb.pixelVector.size() >= (size_t)W * (size_t)H) {
            // Same result as the loop below, without a bounds check and a full
            // window sum per pixel.
            smallBoxBlur(rb.transformScratch.data(), rb.pixels, W, H, d, innerWeight);
            return;
        }
        for (int x = 0; x < layer->BufferWi; x++) {
            for (int y = 0; y < layer->BufferHt; y++) {
                int r = 0;
                int g = 0;
                int b2 = 0;
                int a = 0;
                int sm = 0;
                for (int i = x - d; i <= x + d; i++) {
                    if (i >= 0 && i < layer->BufferWi) {
                        for (int j = y - d; j <= y + d; j++) {
                            if (j >= 0 && j < layer->BufferHt) {
                                const xlColor& c = layer->buffer.GetTransformScratchPixel(i, j);
                                const int wt = (std::abs(i - x) < d ? innerWeight : 1) * (std::abs(j - y) < d ? innerWeight : 1);
                                r += wt * c.red;
                                g += wt * c.green;
                                b2 += wt * c.blue;
                                a += wt * c.alpha;
                                sm += wt;
                            }
                        }
                    }
                }
                if (sm == 0) {
                    sm = 1;
                }
                layer->buffer.SetPixel(x, y, xlColor(r / sm, g / sm, b2 / sm, a / sm));
            }
        }
    }
}

void PixelBufferClass::SetPalette(int layer, xlColorVector& newcolors, xlColorCurveVector& newcc) {
    RenderBuffer& buf = layers[layer]->buffer;
    buf.SetPalette(newcolors, newcc);
    if (layers[layer]->modelBuffers) {
        for (auto& it : *(layers[layer]->modelBuffers)) {
            it->SetPalette(newcolors, newcc);
        }
    }
}

static const std::string CHOICE_LayerMethod("CHOICE_LayerMethod");
static const std::string SLIDER_EffectLayerMix("SLIDER_EffectLayerMix");
static const std::string CHECKBOX_LayerMorph("CHECKBOX_LayerMorph");
static const std::string CHECKBOX_Canvas("CHECKBOX_Canvas");
static const std::string CHOICE_DMXChannels("CHOICE_DMXChannels");
static const std::string TEXTCTRL_Fadein("TEXTCTRL_Fadein");
static const std::string TEXTCTRL_Fadeout("TEXTCTRL_Fadeout");
static const std::string SLIDER_Blur("SLIDER_Blur");
static const std::string SLIDER_Zoom("SLIDER_Zoom");
static const std::string SLIDER_Rotation("SLIDER_Rotation");
static const std::string SLIDER_XRotation("SLIDER_XRotation");
static const std::string SLIDER_YRotation("SLIDER_YRotation");
static const std::string SLIDER_Rotations("SLIDER_Rotations");
static const std::string SLIDER_ZoomQuality("SLIDER_ZoomQuality");
static const std::string CHOICE_RZ_RotationOrder("CHOICE_RZ_RotationOrder");
static const std::string SLIDER_PivotPointX("SLIDER_PivotPointX");
static const std::string SLIDER_PivotPointY("SLIDER_PivotPointY");
static const std::string SLIDER_XPivot("SLIDER_XPivot");
static const std::string SLIDER_YPivot("SLIDER_YPivot");
static const std::string X_Effect_RenderDisabled("Effect_RenderDisabled");

static const std::string CHECKBOX_OverlayBkg("CHECKBOX_OverlayBkg");
static const std::string CHOICE_BufferStyle("CHOICE_BufferStyle");
static const std::string SPINCTRL_BufferStagger("SPINCTRL_BufferStagger");
static const std::string CHOICE_PerPreviewCamera("CHOICE_PerPreviewCamera");
static const std::string CHOICE_BufferTransform("CHOICE_BufferTransform");
static const std::string CUSTOM_SubBuffer("CUSTOM_SubBuffer");
static const std::string VALUECURVE_Blur("VALUECURVE_Blur");
static const std::string VALUECURVE_Sparkles("VALUECURVE_SparkleFrequency");
static const std::string VALUECURVE_Brightness("VALUECURVE_Brightness");
static const std::string VALUECURVE_HueAdjust("VALUECURVE_Color_HueAdjust");
static const std::string VALUECURVE_SaturationAdjust("VALUECURVE_Color_SaturationAdjust");
static const std::string VALUECURVE_ValueAdjust("VALUECURVE_Color_ValueAdjust");
static const std::string VALUECURVE_Zoom("VALUECURVE_Zoom");
static const std::string VALUECURVE_Rotation("VALUECURVE_Rotation");
static const std::string VALUECURVE_XRotation("VALUECURVE_XRotation");
static const std::string VALUECURVE_YRotation("VALUECURVE_YRotation");
static const std::string VALUECURVE_Rotations("VALUECURVE_Rotations");
static const std::string VALUECURVE_PivotPointX("VALUECURVE_PivotPointX");
static const std::string VALUECURVE_PivotPointY("VALUECURVE_PivotPointY");
static const std::string VALUECURVE_XPivot("VALUECURVE_XPivot");
static const std::string VALUECURVE_YPivot("VALUECURVE_YPivot");
static const std::string STR_DEFAULT("Default");
static const std::string STR_EMPTY("");

static const std::string SPINCTRL_FreezeEffectAtFrame("SPINCTRL_FreezeEffectAtFrame");
static const std::string SPINCTRL_SuppressEffectUntil("SPINCTRL_SuppressEffectUntil");
static const std::string SLIDER_ChromaSensitivity("SLIDER_ChromaSensitivity");
static const std::string CHECKBOX_Chroma("CHECKBOX_Chroma");
static const std::string COLOURPICKERCTRL_ChromaColour("COLOURPICKERCTRL_ChromaColour");
static const std::string COLOURPICKERCTRL_SparklesColour("COLOURPICKERCTRL_SparklesColour");
static const std::string CHECKBOX_BrightnessLevel("CHECKBOXBRIGHTNESSLEVEL");
static const std::string SLIDER_SparkleFrequency("SLIDER_SparkleFrequency");
static const std::string CHECKBOX_MusicSparkles("CHECKBOX_MusicSparkles");
static const std::string SLIDER_Brightness("SLIDER_Brightness");
static const std::string SLIDER_HueAdjust("SLIDER_Color_HueAdjust");
static const std::string SLIDER_SaturationAdjust("SLIDER_Color_SaturationAdjust");
static const std::string SLIDER_ValueAdjust("SLIDER_Color_ValueAdjust");
static const std::string SLIDER_Contrast("SLIDER_Contrast");
static const std::string STR_NORMAL("Normal");
static const std::string STR_NONE("None");
static const std::string STR_FADE("Fade");
static const std::string STR_FOLD("Fold");
static const std::string STR_DISSOLVE("Dissolve");
static const std::string STR_CIRCULAR_SWIRL("Circular Swirl");
static const std::string STR_BOW_TIE("Bow Tie");
static const std::string STR_ZOOM("Zoom");
static const std::string STR_DOORWAY("Doorway");
static const std::string STR_BLOBS("Blobs");
static const std::string STR_PINWHEEL("Pinwheel");
static const std::string STR_STAR("Star");
static const std::string STR_SWAP("Swap");
static const std::string STR_SHATTER("Shatter");
static const std::string STR_CIRCLES("Circles");

static const std::string CHOICE_In_Transition_Type("CHOICE_In_Transition_Type");
static const std::string CHOICE_Out_Transition_Type("CHOICE_Out_Transition_Type");
static const std::string SLIDER_In_Transition_Adjust("SLIDER_In_Transition_Adjust");
static const std::string SLIDER_Out_Transition_Adjust("SLIDER_Out_Transition_Adjust");
static const std::string CHECKBOX_In_Transition_Reverse("CHECKBOX_In_Transition_Reverse");
static const std::string CHECKBOX_Out_Transition_Reverse("CHECKBOX_Out_Transition_Reverse");
static const std::string SLIDER_In_Transition_Blur("SLIDER_In_Transition_Blur");
static const std::string SLIDER_Out_Transition_Blur("SLIDER_Out_Transition_Blur");

void ComputeValueCurve(const std::string& valueCurve, ValueCurve& theValueCurve, int divisor = 1) {
    if (valueCurve == STR_EMPTY) {
        theValueCurve.SetDefault();
        return;
    }

    theValueCurve.SetDivisor(divisor);
    theValueCurve.Deserialise(valueCurve);
}

void SubBufferSpec::Parse(const std::string& subBuffer) {
    static constexpr int MINS[6] = { SB_LEFT_BOTTOM_MIN, SB_LEFT_BOTTOM_MIN, SB_RIGHT_TOP_MIN, SB_RIGHT_TOP_MIN, SB_CENTRE_MIN, SB_CENTRE_MIN };
    static constexpr int MAXS[6] = { SB_LEFT_BOTTOM_MAX, SB_LEFT_BOTTOM_MAX, SB_RIGHT_TOP_MAX, SB_RIGHT_TOP_MAX, SB_CENTRE_MAX, SB_CENTRE_MAX };
    static constexpr float DEFAULTS[6] = { 0.0f, 0.0f, 100.0f, 100.0f, 0.0f, 0.0f };

    parsed = true;
    for (int i = 0; i < 6; i++) {
        hasCurve[i] = false;
        statics[i] = DEFAULTS[i];
        curves[i] = ValueCurve();
    }
    if (subBuffer.empty()) {
        return;
    }

    std::string sb = subBuffer;
    Replace(sb, "Max", "yyz");

    auto v = Split(sb, 'x');

    for (int i = 0; i < 6 && (size_t)i < v.size(); i++) {
        if (Contains(v[i], "Active=TRUE")) {
            Replace(v[i], "yyz", "Max");
            curves[i] = ValueCurve(v[i]);
            curves[i].SetLimits(MINS[i], MAXS[i]);
            hasCurve[i] = true;
        } else {
            statics[i] = std::strtod(v[i].c_str(), nullptr);
        }
    }
}

SubBufferRect SubBufferSpec::ComputeRect(float progress, long startMS, long endMS, int bufferWi, int bufferHi) {
    float x = hasCurve[4] ? curves[4].GetOutputValueAt(progress, startMS, endMS) : statics[4];
    float y = hasCurve[5] ? curves[5].GetOutputValueAt(progress, startMS, endMS) : statics[5];

    float x1 = hasCurve[0] ? curves[0].GetOutputValueAt(progress, startMS, endMS) : statics[0];
    x1 += x;
    float y1 = hasCurve[1] ? curves[1].GetOutputValueAt(progress, startMS, endMS) : statics[1];
    y1 += y;
    float x2 = hasCurve[2] ? curves[2].GetOutputValueAt(progress, startMS, endMS) : statics[2];
    x2 += x;
    float y2 = hasCurve[3] ? curves[3].GetOutputValueAt(progress, startMS, endMS) : statics[3];
    y2 += y;

    if (x1 > x2)
        std::swap(x1, x2);
    if (y1 > y2)
        std::swap(y1, y2);

    x1 *= (float)bufferWi;
    x2 *= (float)bufferWi;
    y1 *= (float)bufferHi;
    y2 *= (float)bufferHi;
    x1 /= 100.0;
    x2 /= 100.0;
    y1 /= 100.0;
    y2 /= 100.0;

    SubBufferRect rect;
    rect.x1 = std::round(x1);
    rect.x2 = std::round(x2);
    rect.y1 = std::round(y1);
    rect.y2 = std::round(y2);
    return rect;
}

static void ApplySubBufferRect(const SubBufferRect& rect, std::vector<NodeBaseClassPtr>& newNodes,
                               int& bufferWi, int& bufferHi,
                               int& buffOffsetX, int& buffOffsetY) {
    bufferWi = rect.x2 - rect.x1;
    bufferHi = rect.y2 - rect.y1;
    if (bufferWi < 1)
        bufferWi = 1;
    if (bufferHi < 1)
        bufferHi = 1;
    for (size_t x = 0; x < newNodes.size(); x++) {
        for (auto& it2 : newNodes[x]->Coords) {
            it2.bufX -= rect.x1;
            it2.bufY -= rect.y1;
        }
    }
    buffOffsetX = rect.x1;
    buffOffsetY = rect.y1;
}

static void ComputeSubBuffer(const std::string& subBuffer, std::vector<NodeBaseClassPtr>& newNodes,
                      int& bufferWi, int& bufferHi,
                      int& buffOffsetX, int& buffOffsetY,
                      float progress, long startMS, long endMS) {
    if (subBuffer.empty()) {
        return;
    }
    SubBufferSpec spec;
    spec.Parse(subBuffer);
    SubBufferRect rect = spec.ComputeRect(progress, startMS, endMS, bufferWi, bufferHi);
    ApplySubBufferRect(rect, newNodes, bufferWi, bufferHi, buffOffsetX, buffOffsetY);
}

namespace {
    ValueCurve valueCurveFromSettingsMap(const SettingsMap& settingsMap, const std::string& name) {
        ValueCurve vc;
        std::string vn = "VALUECURVE_" + name;
        if (settingsMap.Contains(vn)) {
            std::string serializedVC(settingsMap.Get(vn, ""));

            vc.SetDivisor(1);
            vc.SetLimits(0, 100);
            vc.Deserialise(serializedVC);
        }
        return vc;
    }
}

void PixelBufferClass::SetLayerSettings(int layer, const SettingsMap& settingsMap, bool layerEnabled) {
    LayerInfo* inf = layers[layer];
    inf->idle = !layerEnabled && settingsMap.empty() && CanReleaseLayer(layer) && !(inf->hold && inf->built);
    if (inf->idle) {
        ReleaseLayerStorage(layer);
    }
    inf->markWritten(); // can rebuild the nodes and reallocate the pixels

    // Any settings change can rebuild the layer's nodes (and re-apply the
    // sub-buffer at progress 0), so the variable sub-buffer cache no longer
    // describes the node state.
    inf->subBufferSpec.Invalidate();
    inf->subBufferRectValid = false;

    inf->persistent = settingsMap.GetBool(CHECKBOX_OverlayBkg);
    inf->maskSize = 0;

    inf->renderingDisabled = !layerEnabled || settingsMap.Contains(X_Effect_RenderDisabled);
    inf->fadeInSteps = (int)(settingsMap.GetFloat(TEXTCTRL_Fadein, 0.0f) * 1000.0f) / frameTimeInMs;
    inf->fadeOutSteps = (int)(settingsMap.GetFloat(TEXTCTRL_Fadeout, 0.0f) * 1000.0f) / frameTimeInMs;

    inf->inTransitionType = settingsMap.Get(CHOICE_In_Transition_Type, STR_FADE);
    inf->outTransitionType = settingsMap.Get(CHOICE_Out_Transition_Type, STR_FADE);
    inf->inTransitionAdjust = settingsMap.GetInt(SLIDER_In_Transition_Adjust, 50);
    inf->outTransitionAdjust = settingsMap.GetInt(SLIDER_Out_Transition_Adjust, 50);
    inf->InTransitionAdjustValueCurve = valueCurveFromSettingsMap(settingsMap, "In_Transition_Adjust");
    inf->OutTransitionAdjustValueCurve = valueCurveFromSettingsMap(settingsMap, "Out_Transition_Adjust");
    inf->inTransitionReverse = settingsMap.GetBool(CHECKBOX_In_Transition_Reverse);
    inf->outTransitionReverse = settingsMap.GetBool(CHECKBOX_Out_Transition_Reverse);
    inf->inTransitionBlur = settingsMap.GetInt(SLIDER_In_Transition_Blur, 0);
    inf->outTransitionBlur = settingsMap.GetInt(SLIDER_Out_Transition_Blur, 0);

    inf->blur = settingsMap.GetInt(SLIDER_Blur, 1);
    inf->rotation = settingsMap.GetInt(SLIDER_Rotation, 0);
    inf->xrotation = settingsMap.GetInt(SLIDER_XRotation, 0);
    inf->yrotation = settingsMap.GetInt(SLIDER_YRotation, 0);
    inf->rotations = (float)settingsMap.GetInt(SLIDER_Rotations, 0) / 10.0f;
    inf->zoom = (float)settingsMap.GetInt(SLIDER_Zoom, 10) / 10.0f;
    inf->zoomquality = settingsMap.GetInt(SLIDER_ZoomQuality, 1);
    inf->rotationorder = settingsMap.Get(CHOICE_RZ_RotationOrder, "X-Y-Z");
    inf->pivotpointx = settingsMap.GetInt(SLIDER_PivotPointX, 50);
    inf->pivotpointy = settingsMap.GetInt(SLIDER_PivotPointY, 50);
    inf->xpivot = settingsMap.GetInt(SLIDER_XPivot, 50);
    inf->ypivot = settingsMap.GetInt(SLIDER_YPivot, 50);
    inf->sparkle_count = settingsMap.GetInt(SLIDER_SparkleFrequency, 0);
    inf->use_music_sparkle_count = settingsMap.GetBool(CHECKBOX_MusicSparkles, false);
    inf->brightnessLevel = settingsMap.GetBool(CHECKBOX_BrightnessLevel, false);

    inf->isChromaKey = settingsMap.GetBool(CHECKBOX_Chroma, false);
    inf->chromaSensitivity = settingsMap.GetInt(SLIDER_ChromaSensitivity, 1);
    inf->freezeAfterFrame = settingsMap.GetInt(SPINCTRL_FreezeEffectAtFrame, 999999);
    inf->suppressUntil = settingsMap.GetInt(SPINCTRL_SuppressEffectUntil, 0);
    inf->chromaKeyColour.SetFromString(settingsMap.Get(COLOURPICKERCTRL_ChromaColour, STR_EMPTY));
    inf->sparklesColour.SetFromString(settingsMap.Get(COLOURPICKERCTRL_SparklesColour, "#FFFFFF"));
    inf->brightness = settingsMap.GetInt(SLIDER_Brightness, 100);
    inf->hueadjust = settingsMap.GetInt(SLIDER_HueAdjust, 0);
    inf->saturationadjust = settingsMap.GetInt(SLIDER_SaturationAdjust, 0);
    inf->valueadjust = settingsMap.GetInt(SLIDER_ValueAdjust, 0);
    inf->contrast = settingsMap.GetInt(SLIDER_Contrast, 0);

    SetMixType(layer, settingsMap.Get(CHOICE_LayerMethod, STR_NORMAL));

    inf->effectMixThreshold = (float)settingsMap.GetInt(SLIDER_EffectLayerMix, 0) / 100.0;
    inf->effectMixVaries = settingsMap.GetBool(CHECKBOX_LayerMorph);
    inf->canvas = settingsMap.GetBool(CHECKBOX_Canvas, false);
    {
        const std::string& channels = settingsMap.Get(CHOICE_DMXChannels, STR_EMPTY);
        inf->dmxChannels = channels == "Output Only" ? 1 : channels == "Lights Only" ? 2 : 0;
    }
    inf->mixedColorAdjustPeriod = -1;

    // camera and stagger are set with the rest of the layout below: they are
    // what the layout change test compares against.
    inf->type = settingsMap.Get(CHOICE_BufferStyle, STR_DEFAULT);
    inf->transform = settingsMap.Get(CHOICE_BufferTransform, STR_NONE);

    std::string type = settingsMap.Get(CHOICE_BufferStyle, STR_DEFAULT);
    int stagger = settingsMap.GetInt(SPINCTRL_BufferStagger, 0);
    const std::string& camera = settingsMap.Get(CHOICE_PerPreviewCamera, "2D");
    const std::string& transform = settingsMap.Get(CHOICE_BufferTransform, STR_NONE);
    const std::string& subBuffer = settingsMap.Get(CUSTOM_SubBuffer, STR_EMPTY);
    const std::string& blurValueCurve = settingsMap.Get(VALUECURVE_Blur, STR_EMPTY);
    const std::string& sparklesValueCurve = settingsMap.Get(VALUECURVE_Sparkles, STR_EMPTY);
    const std::string& brightnessValueCurve = settingsMap.Get(VALUECURVE_Brightness, STR_EMPTY);
    const std::string& hueAdjustValueCurve = settingsMap.Get(VALUECURVE_HueAdjust, STR_EMPTY);
    const std::string& saturationAdjustValueCurve = settingsMap.Get(VALUECURVE_SaturationAdjust, STR_EMPTY);
    const std::string& valueAdjustValueCurve = settingsMap.Get(VALUECURVE_ValueAdjust, STR_EMPTY);
    const std::string& rotationValueCurve = settingsMap.Get(VALUECURVE_Rotation, STR_EMPTY);
    const std::string& xrotationValueCurve = settingsMap.Get(VALUECURVE_XRotation, STR_EMPTY);
    const std::string& yrotationValueCurve = settingsMap.Get(VALUECURVE_YRotation, STR_EMPTY);
    const std::string& zoomValueCurve = settingsMap.Get(VALUECURVE_Zoom, STR_EMPTY);
    const std::string& rotationsValueCurve = settingsMap.Get(VALUECURVE_Rotations, STR_EMPTY);
    const std::string& pivotpointxValueCurve = settingsMap.Get(VALUECURVE_PivotPointX, STR_EMPTY);
    const std::string& pivotpointyValueCurve = settingsMap.Get(VALUECURVE_PivotPointY, STR_EMPTY);
    const std::string& xpivotValueCurve = settingsMap.Get(VALUECURVE_XPivot, STR_EMPTY);
    const std::string& ypivotValueCurve = settingsMap.Get(VALUECURVE_YPivot, STR_EMPTY);

    // If the effect uses "Default" style on a group whose defaultBufferStyle is a Per Model variant,
    // resolve now so the Per Model detection below fires correctly (the resolution inside
    // InitRenderBufferNodes is too late — Per Model needs separate buffer allocation here first).
    if (type == "Default") {
        const ModelGroup* mg = dynamic_cast<const ModelGroup*>(model);
        if (mg != nullptr) {
            const std::string& dbs = mg->GetDefaultBufferStyle();
            if (dbs.compare(0, 9, "Per Model") == 0) {
                type = dbs;
            }
        }
    }

    const bool layoutChanged =
        inf->bufferType != type ||
        inf->camera != camera ||
        inf->bufferTransform != transform ||
        inf->subBuffer != subBuffer ||
        inf->stagger != stagger ||
        inf->blurValueCurve != blurValueCurve ||
        inf->sparklesValueCurve != sparklesValueCurve ||
        inf->zoomValueCurve != zoomValueCurve ||
        inf->rotationValueCurve != rotationValueCurve ||
        inf->xrotationValueCurve != xrotationValueCurve ||
        inf->yrotationValueCurve != yrotationValueCurve ||
        inf->rotationsValueCurve != rotationsValueCurve ||
        inf->pivotpointxValueCurve != pivotpointxValueCurve ||
        inf->pivotpointyValueCurve != pivotpointyValueCurve ||
        inf->xpivotValueCurve != xpivotValueCurve ||
        inf->ypivotValueCurve != ypivotValueCurve ||
        inf->brightnessValueCurve != brightnessValueCurve ||
        inf->hueAdjustValueCurve != hueAdjustValueCurve ||
        inf->saturationAdjustValueCurve != saturationAdjustValueCurve ||
        inf->valueAdjustValueCurve != valueAdjustValueCurve;

    // The layout below replaces a released layer's old one. That one matters
    // only to an effect that can start without a clear, through the pixels that
    // were cleared at its size.
    const bool freshLayout = !inf->idle && !inf->built && layoutChanged && !inf->persistent && inf->freezeAfterFrame >= 999999;
    if (freshLayout) {
        inf->built = true;
    } else if (!inf->idle) {
        BuildLayer(layer);
    }

    if (layoutChanged) {
        // This function is useful for testing issues where PixelBufferClass::MergeBuffersForLayer asserts
        // if (model->GetDisplayAs() == DisplayAsType::ModelGroup)
        //{
        //    dynamic_cast<const ModelGroup*>(model)->TestNodeInit();
        //}

        int origNodeCount = inf->buffer.Nodes.size();
        if (layer == 0) {
            InvalidateOutputMap();
        }
        inf->buffer.Nodes.clear();

        // If we are a 'Per Model Default' render buffer then we need to ensure we create a full set of pixels
        // so we change the type of the render buffer but just for model initialisation
        // 2019-02-22 This was "Horizontal Per Model" but it causes DMX Model issues ...
        // so I have changed it to "Single Line". In theory both should create all the nodes
        auto tt = type;
        bool go_deep = false;
        if (model->Name() == "PRESET_Matrix_XYZZY") {
            // for presets we just turn it into the non-per model style
            if (StartsWith(type, "Per Model")) {
                type = type.substr(10);
                if (EndsWith(type, "Deep")) {
                    type = type.substr(0, type.length() - 5);
                }
            }
        } else {
            if (StartsWith(type, "Per Model")) {
                tt = "Single Line";
                if (type.compare(type.length() - 4, 4, "Deep") == 0) {
                    go_deep = true;
                }
            }
        }

        inf->BufferOffsetX = 0;
        inf->BufferOffsetY = 0;
        if (!inf->idle) {
            model->InitRenderBufferNodes(tt, camera, transform, inf->buffer.Nodes, inf->BufferWi, inf->BufferHt, stagger, go_deep);
        }
        if (origNodeCount != 0 && (size_t)origNodeCount != inf->buffer.Nodes.size()) {
            inf->buffer.Nodes.clear();
            model->InitRenderBufferNodes(tt, camera, transform, inf->buffer.Nodes, inf->BufferWi, inf->BufferHt, stagger, go_deep);
        }
        inf->buffer.dmx_buffer = model->IsDmxBufferStyle(tt);

        ComputeSubBuffer(subBuffer, inf->buffer.Nodes,
                         inf->BufferWi, inf->BufferHt,
                         inf->BufferOffsetX, inf->BufferOffsetY,
                         0, inf->buffer.GetStartTimeMS(), inf->buffer.GetEndTimeMS());

        ComputeValueCurve(brightnessValueCurve, inf->BrightnessValueCurve);
        ComputeValueCurve(hueAdjustValueCurve, inf->HueAdjustValueCurve);
        ComputeValueCurve(saturationAdjustValueCurve, inf->SaturationAdjustValueCurve);
        ComputeValueCurve(valueAdjustValueCurve, inf->ValueAdjustValueCurve);
        ComputeValueCurve(blurValueCurve, inf->BlurValueCurve);
        ComputeValueCurve(sparklesValueCurve, inf->SparklesValueCurve);
        ComputeValueCurve(rotationValueCurve, inf->RotationValueCurve);
        ComputeValueCurve(xrotationValueCurve, inf->XRotationValueCurve);
        ComputeValueCurve(yrotationValueCurve, inf->YRotationValueCurve);
        ComputeValueCurve(zoomValueCurve, inf->ZoomValueCurve, 10);
        ComputeValueCurve(rotationsValueCurve, inf->RotationsValueCurve, 10);
        ComputeValueCurve(pivotpointxValueCurve, inf->PivotPointXValueCurve);
        ComputeValueCurve(pivotpointyValueCurve, inf->PivotPointYValueCurve);
        ComputeValueCurve(xpivotValueCurve, inf->XPivotValueCurve);
        ComputeValueCurve(ypivotValueCurve, inf->YPivotValueCurve);
        inf->bufferType = type;
        inf->camera = camera;
        inf->bufferTransform = transform;
        inf->subBuffer = subBuffer;
        inf->blurValueCurve = blurValueCurve;
        inf->sparklesValueCurve = sparklesValueCurve;
        inf->brightnessValueCurve = brightnessValueCurve;
        inf->hueAdjustValueCurve = hueAdjustValueCurve;
        inf->saturationAdjustValueCurve = saturationAdjustValueCurve;
        inf->valueAdjustValueCurve = valueAdjustValueCurve;
        inf->zoomValueCurve = zoomValueCurve;
        inf->rotationValueCurve = rotationValueCurve;
        inf->xrotationValueCurve = xrotationValueCurve;
        inf->yrotationValueCurve = yrotationValueCurve;
        inf->rotationsValueCurve = rotationsValueCurve;
        inf->pivotpointxValueCurve = pivotpointxValueCurve;
        inf->pivotpointyValueCurve = pivotpointyValueCurve;
        inf->xpivotValueCurve = xpivotValueCurve;
        inf->ypivotValueCurve = ypivotValueCurve;
        inf->stagger = stagger;

        // we create the buffer oversized to prevent issues
        if (!inf->idle) {
            inf->buffer.InitBuffer(inf->BufferHt, inf->BufferWi, inf->bufferTransform);
            GPURenderUtils::setupRenderBuffer(this, &inf->buffer, layer);
            if (freshLayout && inf->clearOnBuild) {
                inf->buffer.Clear();
            }
        }

        if (type.compare(0, 9, "Per Model") == 0 && model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            if (type.compare(type.length() - 4, 4, "Deep") == 0) {
                inf->modelBuffers = &inf->deepModelBuffers;
                const ModelGroup* gp = dynamic_cast<const ModelGroup*>(model);
                if (gp != nullptr) {
                    std::list<Model*> flat_models = gp->GetFlatModels(false, true);
                    std::list<Model*>::iterator it_m = flat_models.begin();
                    for (const auto& it : inf->deepModelBuffers) {
                        std::string ntype = "Default"; // type.substr(10, type.length() - 10);
                        int bw, bh;
                        it->Nodes.clear();
                        (*it_m)->InitGroupMemberNodes(ntype, camera, transform, it->Nodes, bw, bh, 0);
                        if ((*it_m)->GetGroupHeadCount() > 0) {
                            it->dmx_buffer = false;
                        }
                        if (bw == 0)
                            bw = 1; // zero sized buffers are a problem
                        if (bh == 0)
                            bh = 1;
                        it->InitBuffer(bh, bw, transform);
                        it->SetAllowAlphaChannel(inf->buffer.allowAlpha);
                        GPURenderUtils::setupRenderBuffer(this, it.get(), layer);
                        ++it_m;
                    }
                }
            } else {
                inf->modelBuffers = &inf->shallowModelBuffers;
                const ModelGroup* gp = dynamic_cast<const ModelGroup*>(model);
                if (gp != nullptr) {
                    int cnt = 0;
                    for (const auto& it : inf->shallowModelBuffers) {
                        int bw = 0, bh = 0;
                        it->Nodes.clear();
                        if ((size_t)cnt < gp->ActiveModels().size()) {
                            Model *m = gp->ActiveModels()[cnt];
                            if (m) {
                                m->InitGroupMemberNodes(type, camera, transform, it->Nodes, bw, bh, 0);
                                if (m->GetGroupHeadCount() > 0) {
                                    it->dmx_buffer = false;
                                }
                            }
                        }
                        if (bw == 0)
                            bw = 1; // zero sized buffers are a problem
                        if (bh == 0)
                            bh = 1;
                        it->InitBuffer(bh, bw, transform);
                        it->SetAllowAlphaChannel(inf->buffer.allowAlpha);
                        GPURenderUtils::setupRenderBuffer(this, it.get(), layer);
                        ++cnt;
                    }
                }
            }
            BuildPerModelCopyMap(inf);
        } else {
            inf->modelBuffers = nullptr;
            inf->perModelMap.clear();
        }
    }
}

void PixelBufferClass::SetLayerSource(int layer, LayerSource source) {
    LayerInfo* inf = layers[layer];
    if (hasBlockedChannels && source == LayerSource::Machine && inf->source != LayerSource::Machine && inf->built) {
        // A persistent or frozen effect starts from the pixels in the layer.
        // What a pixel effect left on a blocked channel must not become the
        // DMX or SFX effect's.
        RenderBuffer& rb = inf->buffer;
        GPURenderUtils::waitForRenderCompletion(&rb);
        for (const uint32_t x : rb.blockedNodeIndices) {
            for (const auto& c : rb.Nodes[x]->Coords) {
                const size_t p = (size_t)c.bufY * rb.BufferWi + c.bufX;
                if (c.bufX >= 0 && c.bufX < rb.BufferWi && c.bufY >= 0 && c.bufY < rb.BufferHt && p < rb.GetPixelCount()) {
                    xlColor& px = rb.pixels[p];
                    px.red = px.green = px.blue = 0;
                }
            }
        }
        inf->markWritten();
    }
    inf->source = source;
}

bool PixelBufferClass::IsPersistent(int layer) {
    return layers[layer]->persistent;
}
bool PixelBufferClass::IsRenderingDisabled(int layer) const {
    return layers[layer]->renderingDisabled;
}
int PixelBufferClass::GetFreezeFrame(int layer) {
    return layers[layer]->freezeAfterFrame;
}

int PixelBufferClass::GetSuppressUntil(int layer) {
    return layers[layer]->suppressUntil;
}

RenderBuffer& PixelBufferClass::BufferForLayer(int layer, int idx) {
    if (idx >= 0 && layers[layer]->modelBuffers && (size_t)idx < layers[layer]->modelBuffers->size()) {
        return *(*layers[layer]->modelBuffers)[idx];
    }
    return layers[layer]->buffer;
}

uint32_t PixelBufferClass::BufferCountForLayer(int layer) {
    if (layers[layer]->modelBuffers) {
        return layers[layer]->modelBuffers->size();
    }
    return 1;
}

namespace {
    // Mirrors RenderBuffer::GetPixel/SetPixel bounds handling: out of range reads
    // return the buffer's "no pixel" colour and out of range writes are dropped.
    inline int32_t FlatPixelIndex(const NodeBaseClass::CoordStruct& coord, int wi, int ht, int pixelCount) {
        if (coord.bufX >= 0 && coord.bufX < wi && coord.bufY >= 0 && coord.bufY < ht) {
            const int64_t idx = (int64_t)coord.bufY * wi + coord.bufX;
            if (idx < pixelCount) {
                return (int32_t)idx;
            }
        }
        return -1;
    }
}

void PixelBufferClass::BuildPerModelCopyMap(LayerInfo* inf) {
    LayerInfo::PerModelCopyMap& map = inf->perModelMap;
    map.clear();

    if (inf->modelBuffers == nullptr) {
        return;
    }

    RenderBuffer& gb = inf->buffer;
    if (gb.dmx_buffer) {
        // group SetPixel() would take the DMX translation path, not a plain store
        return;
    }

    const size_t groupNodes = gb.Nodes.size();
    size_t totalModelNodes = 0;
    for (const auto& mb : *(inf->modelBuffers)) {
        totalModelNodes += mb->Nodes.size();
    }
    if (totalModelNodes > groupNodes) {
        // node count mismatch - leave it to the scalar path, which reports it
        return;
    }

    const int gw = gb.BufferWi;
    const int gh = gb.BufferHt;
    const int gpixels = (int)gb.GetPixelCount();

    // which model last wrote each group cell, so two models targeting the same
    // cell (order dependent) can be spotted while the map is being built
    std::vector<int32_t> groupCellOwner(std::max(gpixels, 0), -1);

    map.models.resize(inf->modelBuffers->size());

    size_t nc = 0;
    int mi = 0;
    for (const auto& mbp : *(inf->modelBuffers)) {
        RenderBuffer* mb = mbp.get();
        auto& ops = map.models[mi];
        ops.nodeStart = nc;
        ops.nodeCount = mb->Nodes.size();
        ops.wi = mb->BufferWi;
        ops.ht = mb->BufferHt;
        ops.dmx = mb->dmx_buffer;

        const int mw = mb->BufferWi;
        const int mh = mb->BufferHt;
        const int mpixels = (int)mb->GetPixelCount();

        ops.unmerge.reserve(ops.nodeCount);
        ops.merge.reserve(ops.nodeCount);

        for (const auto& mbnode : mb->Nodes) {
            const auto& gnode = gb.Nodes[nc];
            if (gnode->Coords.empty() || mbnode->Coords.empty()) {
                map.clear();
                return;
            }

            const int32_t gsrc = FlatPixelIndex(gnode->Coords[0], gw, gh, gpixels);
            const int32_t msrc = FlatPixelIndex(mbnode->Coords[0], mw, mh, mpixels);

            for (const auto& coord : mbnode->Coords) {
                const int32_t dst = FlatPixelIndex(coord, mw, mh, mpixels);
                if (dst >= 0) {
                    ops.unmerge.push_back({ dst, gsrc });
                }
            }
            for (const auto& coord : gnode->Coords) {
                const int32_t dst = FlatPixelIndex(coord, gw, gh, gpixels);
                if (dst >= 0) {
                    if (groupCellOwner[dst] >= 0 && groupCellOwner[dst] != mi) {
                        map.groupOverlap = true;
                    }
                    groupCellOwner[dst] = mi;
                    ops.merge.push_back({ dst, msrc });
                }
            }
            ++nc;
        }
        ++mi;
    }

    map.builtFor = inf->modelBuffers;
    map.groupNodeCount = groupNodes;
    map.groupWi = gw;
    map.groupHt = gh;
    map.valid = true;
}

bool PixelBufferClass::PerModelCopyMapUsable(const LayerInfo* inf) const {
    const LayerInfo::PerModelCopyMap& map = inf->perModelMap;
    if (!map.valid || inf->modelBuffers == nullptr || map.builtFor != inf->modelBuffers) {
        return false;
    }
    if (map.models.size() != inf->modelBuffers->size()) {
        return false;
    }
    const RenderBuffer& gb = inf->buffer;
    if (map.groupWi != gb.BufferWi || map.groupHt != gb.BufferHt || map.groupNodeCount != gb.Nodes.size()) {
        return false;
    }
    for (size_t i = 0; i < map.models.size(); ++i) {
        const RenderBuffer* mb = (*inf->modelBuffers)[i].get();
        if (map.models[i].wi != mb->BufferWi || map.models[i].ht != mb->BufferHt || map.models[i].nodeCount != mb->Nodes.size()) {
            return false;
        }
    }
    return true;
}

void PixelBufferClass::UnMergeBuffersForLayer(int layer) {
    LayerInfo* inf = layers[layer];
    if (inf->modelBuffers == nullptr) {
        return;
    }
    inf->markWritten();

    GPURenderUtils::waitForRenderCompletion(&inf->buffer);

    if (!PerModelCopyMapUsable(inf)) {
        UnMergeBuffersForLayerScalar(layer);
        return;
    }

    RenderBuffer& gb = inf->buffer;
    const xlColor* gpixels = gb.GetPixels();
    const xlColor groupOutOfRange = gb.allowAlpha ? xlCLEAR : xlBLACK;
    auto& modelBuffers = *(inf->modelBuffers);
    const auto& map = inf->perModelMap;

    // each model writes only its own buffer, so this is safe to fan out
    // regardless of how the models overlap in the group buffer
    parallel_for(0, (int)modelBuffers.size(), [&](int m) {
        RenderBuffer* mb = modelBuffers[m].get();
        const auto& ops = map.models[m];
        if (ops.dmx) {
            // DMX model SetPixel() spreads the colour across the fixture's channels
            xlColor color;
            size_t nc = ops.nodeStart;
            for (const auto& mbnode : mb->Nodes) {
                const auto& gcoord = gb.Nodes[nc]->Coords[0];
                gb.GetPixel(gcoord.bufX, gcoord.bufY, color);
                for (const auto& coord : mbnode->Coords) {
                    mb->SetPixel(coord.bufX, coord.bufY, color);
                }
                ++nc;
            }
            return;
        }
        xlColor* mpixels = mb->GetPixels();
        for (const auto& op : ops.unmerge) {
            mpixels[op.dst] = op.src >= 0 ? gpixels[op.src] : groupOutOfRange;
        }
    }, 1);
}

void PixelBufferClass::MergeBuffersForLayer(int layer) {
    LayerInfo* inf = layers[layer];
    if (inf->modelBuffers == nullptr) {
        return;
    }
    inf->markWritten();

    auto& modelBuffers = *(inf->modelBuffers);
    for (auto& modelBuffer : modelBuffers) {
        GPURenderUtils::commitRenderBuffer(modelBuffer.get());
    }
    for (auto& modelBuffer : modelBuffers) {
        GPURenderUtils::waitForRenderCompletion(modelBuffer.get());
    }

    if (!PerModelCopyMapUsable(inf)) {
        MergeBuffersForLayerScalar(layer);
        return;
    }

    xlColor* gpixels = inf->buffer.GetPixels();
    const auto& map = inf->perModelMap;

    auto mergeModel = [&](int m) {
        RenderBuffer* mb = modelBuffers[m].get();
        const xlColor* mpixels = mb->GetPixels();
        const xlColor modelOutOfRange = mb->allowAlpha ? xlCLEAR : xlBLACK;
        for (const auto& op : map.models[m].merge) {
            gpixels[op.dst] = op.src >= 0 ? mpixels[op.src] : modelOutOfRange;
        }
    };

    if (map.groupOverlap) {
        // models share group cells: the result depends on model order
        for (int m = 0; m < (int)modelBuffers.size(); ++m) {
            mergeModel(m);
        }
    } else {
        parallel_for(0, (int)modelBuffers.size(), [&mergeModel](int m) { mergeModel(m); }, 1);
    }
}

void PixelBufferClass::UnMergeBuffersForLayerScalar(int layer) {

    if (layers[layer]->modelBuffers) {
        layers[layer]->markWritten();
        // get all the data
        xlColor color;
        int nc = 0;

        for (const auto& modelBuffer : *(layers[layer]->modelBuffers)) {
            for (const auto& mbnode : modelBuffer->Nodes) {
                if ((size_t)nc < layers[layer]->buffer.Nodes.size()) {
                    auto& node = layers[layer]->buffer.Nodes[nc];
                    layers[layer]->buffer.GetPixel(node->Coords[0].bufX, node->Coords[0].bufY, color);
                    for (const auto& coord : mbnode->Coords) {
                        modelBuffer->SetPixel(coord.bufX, coord.bufY, color);
                    }
                    nc++;
                } else {
                    // Where this happens it is usually a sign that there is a bug in one of our models where it creates a different number of nodes depending on the render buffer size
                    // To find the cause uncomment the model group function TestNodeInit and the call in PixelBuffer::SetLayerSettings

                    if (layers[layer]->buffer.curPeriod == layers[layer]->buffer.curEffStartPer) {
                        spdlog::warn("PixelBufferClass::UnMergeBuffersForLayer({}) Model '{}' Mismatch in number of nodes across layers.", layer, (const char*)modelName.c_str());
                        for (int i = 0; i < GetLayerCount(); i++) {
                            spdlog::warn("    Layer {} node count {} buffer '{}'", i, (int)layers[i]->buffer.Nodes.size(), (const char*)layers[i]->bufferType.c_str());
                        }
                        int mbnodes = 0;
                        for (const auto& mb : *(layers[layer]->modelBuffers)) {
                            mbnodes += mb->Nodes.size();
                        }
                        assert(false);
                    }
                }
            }
        }
    }
}
void PixelBufferClass::MergeBuffersForLayerScalar(int layer) {

    if (layers[layer]->modelBuffers) {
        layers[layer]->markWritten();
        // get all the data
        xlColor color;
        int nc = 0;
        for (const auto& modelBuffer : *(layers[layer]->modelBuffers)) {
            for (const auto& node : modelBuffer->Nodes) {
                if ((size_t)nc < layers[layer]->buffer.Nodes.size()) {
                    modelBuffer->GetPixel(node->Coords[0].bufX, node->Coords[0].bufY, color);
                    for (const auto& coord : layers[layer]->buffer.Nodes[nc]->Coords) {
                        layers[layer]->buffer.SetPixel(coord.bufX, coord.bufY, color);
                    }
                    nc++;
                } else {
                    // Where this happens it is usually a sign that there is a bug in one of our models where it creates a different number of nodes depending on the render buffer size
                    // To find the cause uncomment the model group function TestNodeInit and the call in PixelBuffer::SetLayerSettings

                    if (layers[layer]->buffer.curPeriod == layers[layer]->buffer.curEffStartPer) {
                        spdlog::warn("PixelBufferClass::MergeBuffersForLayer({}) Model '{}' Mismatch in number of nodes across layers.", layer, (const char*)modelName.c_str());
                        for (int i = 0; i < GetLayerCount(); i++) {
                            spdlog::warn("    Layer {} node count {} buffer '{}'", i, (int)layers[i]->buffer.Nodes.size(), (const char*)layers[i]->bufferType.c_str());
                        }
                        int mbnodes = 0;
                        for (const auto& mb : *(layers[layer]->modelBuffers)) {
                            mbnodes += mb->Nodes.size();
                        }
                        assert(false);
                    }
                }
            }
        }
    }
}

void PixelBufferClass::SetLayer(int layer, int period, bool resetState) {
    layers[layer]->buffer.SetState(period, resetState);
    if (layers[layer]->modelBuffers) {
        for (auto it = layers[layer]->modelBuffers->begin(); it != layers[layer]->modelBuffers->end(); ++it) {
            (*it)->SetState(period, resetState);
        }
    }
}

void PixelBufferClass::SetTimes(int layer, int startTime, int endTime) {
    layers[layer]->buffer.SetEffectDuration(startTime, endTime);
    if (layers[layer]->modelBuffers) {
        for (const auto& it : *(layers[layer]->modelBuffers)) {
            it->SetEffectDuration(startTime, endTime);
        }
    }
}

static inline bool IsInRange(const std::vector<bool>& restrictRange, size_t start) {
    if (restrictRange.empty()) {
        return true;
    }
    if (start >= restrictRange.size()) {
        return false;
    }
    return restrictRange[start];
}

// A node whose channels run past the end of the caller's buffer: stage the whole
// node into a scratch buffer and copy back only the bytes that fit.  The node's
// own accessors always move GetChanCount() bytes, so this is the only way to
// honour the numChannels bound without dropping the in-range part.
static void WriteClampedNode(NodeBaseClass& n, unsigned char* fdata, size_t start, unsigned int numChannels) {
    const uint32_t cnt = n.GetChanCount();
    uint8_t tmp[128] = { 0 };
    if (cnt > sizeof(tmp)) {
        return;
    }
    n.GetForChannels(tmp);
    memcpy(&fdata[start], tmp, (size_t)numChannels - start);
}

static void ReadClampedNode(NodeBaseClass& n, const unsigned char* fdata, size_t start, unsigned int numChannels) {
    const uint32_t cnt = n.GetChanCount();
    uint8_t tmp[128] = { 0 };
    if (cnt > sizeof(tmp)) {
        return;
    }
    memcpy(tmp, &fdata[start], (size_t)numChannels - start);
    n.SetFromChannels(tmp);
}

static std::atomic<uint64_t> s_nextRestrictionId{ 1 };

ChannelRestriction::ChannelRestriction(std::vector<bool> bits) :
    _bits(std::move(bits)), _id(_bits.empty() ? 0 : s_nextRestrictionId.fetch_add(1, std::memory_order_relaxed)) {
}

ChannelRestriction::ChannelRestriction(ChannelRestriction&& o) noexcept :
    _bits(std::move(o._bits)), _id(o._id) {
    o._bits.clear();
    o._id = 0;
}

ChannelRestriction& ChannelRestriction::operator=(ChannelRestriction&& o) noexcept {
    if (this != &o) {
        _bits = std::move(o._bits);
        _id = o._id;
        o._bits.clear();
        o._id = 0;
    }
    return *this;
}

// Output map (see DeferNodeColors in PixelBuffer.h), built once per node
// vector.  Every node keeps its place in node order, so the output is written
// in exactly the order the node-by-node path wrote it.
bool PixelBufferClass::BuildOutputMap() {
    const auto& nodes = layers[0]->buffer.Nodes;
    if (outMapBuilt) {
        if (outMapNodes == nodes.size()) {
            return outMapOk;
        }
        // Every site that rebuilds the nodes should have dropped the map; one
        // that didn't is caught here when the count changed, rather than
        // writing the new nodes through the old map.
        InvalidateOutputMap();
    }
    outMapBuilt = true;
    outMapOk = false;
    // Recorded even when the build fails, so a failed map is not rebuilt on every call.
    outMapNodes = nodes.size();
    outMapRangeValid = false;
    outMapSegs.clear();
    outMapCurves.clear();
    outMapSegInRange.clear();
    std::unordered_map<const Model*, uint16_t> curveIndex;
    const std::type_info& baseTI = typeid(NodeBaseClass);
    const Model* lastModel = nullptr;
    uint16_t lastSlot = 0;
    for (size_t i = 0; i < nodes.size(); ++i) {
        const auto& n = nodes[i];
        if (n == nullptr) {
            if (!outMapSegs.empty() && outMapSegs.back().kind == 2 && outMapSegs.back().count < UINT32_MAX) {
                ++outMapSegs.back().count;
            } else {
                OutMapSeg& sg = outMapSegs.emplace_back();
                sg.count = 1;
                sg.kind = 2;
            }
            continue;
        }
        if (n->model != lastModel || outMapCurves.empty()) {
            auto it = curveIndex.find(n->model);
            if (it == curveIndex.end()) {
                if (outMapCurves.size() >= 0xFFFF) {
                    outMapSegs.clear();
                    outMapCurves.clear();
                    return false;
                }
                it = curveIndex.emplace(n->model, (uint16_t)outMapCurves.size()).first;
                outMapCurves.emplace_back();
                outMapCurves.back().model = n->model;
            }
            lastModel = n->model;
            lastSlot = it->second;
        }
        const uint8_t* off = n->GetChannelOffsets();
        const NodeBaseClass& node = *n;
        const std::type_info& ti = typeid(node);
        if (!((&ti == &baseTI || ti == baseTI) && n->GetChanCount() == 3 && off[0] < 3 && off[1] < 3 && off[2] < 3)) {
            OutMapSeg& sg = outMapSegs.emplace_back();
            sg.count = 1;
            sg.chan = n->ActChan;
            sg.curve = lastSlot;
            sg.kind = 1;
            continue;
        }
        // A node extends the previous run only when its three channels follow
        // straight on (above the run's last node, or below it for a run going
        // down) and the offsets are a permutation: then every node of the run
        // writes its own three channels and nothing else, so the run can be
        // written in one pass.
        const bool permutation = off[0] != off[1] && off[0] != off[2] && off[1] != off[2];
        if (permutation && !outMapSegs.empty()) {
            OutMapSeg& prev = outMapSegs.back();
            if (prev.kind == 0 && prev.curve == lastSlot && prev.count < UINT32_MAX / 3 &&
                prev.off[0] == off[0] && prev.off[1] == off[1] && prev.off[2] == off[2]) {
                const uint64_t span = 3 * (uint64_t)prev.count;
                const bool up = (prev.count == 1 || !prev.rev) && (uint64_t)prev.chan + span == n->ActChan;
                const bool down = (prev.count == 1 || prev.rev) && (uint64_t)n->ActChan + span == prev.chan;
                if (up || down) {
                    prev.rev = down ? 1 : 0;
                    ++prev.count;
                    continue;
                }
            }
        }
        OutMapSeg& sg = outMapSegs.emplace_back();
        sg.count = 1;
        sg.chan = n->ActChan;
        sg.curve = lastSlot;
        sg.off[0] = off[0];
        sg.off[1] = off[1];
        sg.off[2] = off[2];
        sg.kind = 0;
    }
    outMapOk = true;
    return true;
}

void PixelBufferClass::InvalidateOutputMap() {
    outMapBuilt = false;
    outMapOk = false;
    outMapNodes = 0;
    outMapSegs.clear();
    outMapCurves.clear();
    outMapRangeValid = false;
    outMapRangeId = 0;
    outMapSegInRange.clear();
    deferredState = 0;
    deferredColors = nullptr;
    deferredCount = 0;
}

bool PixelBufferClass::DeferNodeColors(const xlColor* colors, size_t count) {
    // A channel blend leaves channel values, not colours, for its channel
    // nodes (SetFromChannels), which the map can't write. Nor can it leave out
    // single nodes.
    if (BlendsChannelValues() || !undrivenNodes.empty() || layers.empty() || layers[0] == nullptr || colors == nullptr ||
        count != layers[0]->buffer.Nodes.size() || !BuildOutputMap()) {
        deferredState = 0;
        deferredColors = nullptr;
        deferredCount = 0;
        return false;
    }
    deferredColors = colors;
    deferredCount = count;
    deferredState = 1;
    return true;
}

// The dimming step GetColors' node-by-node path applies to a node, in place.
void PixelBufferClass::ApplyNodeDimmingCurve(NodeBaseClass& n) const {
    if (!anyDimmingCurve || n.model == nullptr) {
        return;
    }
    DimmingCurve* curve = n.model->GetDimmingCurve();
    if (curve == nullptr) {
        return;
    }
    if (n.GetChanCount() == 1) {
        uint8_t buf[3] = { 0, 0, 0 };
        n.GetForChannels(buf);
        xlColor color(buf[0], buf[0], buf[0]);
        curve->apply(color);
        n.SetColor(color);
    } else {
        xlColor color;
        n.GetColor(color);
        curve->apply(color);
        n.SetColor(color);
    }
}

// Bring the layer-0 nodes to the state the node-by-node path left them in.
void PixelBufferClass::FlushDeferredNodeColors() const {
    if (deferredState == 0) {
        return;
    }
    layers[0]->markNodesWritten();
    const auto& nodes = layers[0]->buffer.Nodes;
    const size_t n = std::min({ nodes.size(), deferredCount, outMapNodes });
    for (size_t i = 0; i < n; ++i) {
        if (nodes[i] == nullptr) {
            continue;
        }
        nodes[i]->SetColor(deferredColors[i]);
        // GetColors dimmed only the nodes it wrote: inside the frame and in range.
        const uint32_t start = nodes[i]->ActChan;
        if (deferredState == 2 && start < deferredNumChannels &&
            (deferredRestrict == nullptr || IsInRange(*deferredRestrict, start))) {
            ApplyNodeDimmingCurve(*nodes[i]);
        }
    }
    deferredState = 0;
    deferredColors = nullptr;
    deferredCount = 0;
}

void PixelBufferClass::SyncDeferredNodeColorsForDebug() const {
    if (deferredState != 1) {
        FlushDeferredNodeColors();
        return;
    }
    // Undimmed, as the old path left the nodes between the blend and GetColors.
    layers[0]->markNodesWritten();
    const auto& nodes = layers[0]->buffer.Nodes;
    const size_t n = std::min(nodes.size(), deferredCount);
    for (size_t i = 0; i < n; ++i) {
        if (nodes[i] != nullptr) {
            nodes[i]->SetColor(deferredColors[i]);
        }
    }
}

// A run of plain RGB nodes whose channels all lie inside the frame and the
// restriction: node k's three channels are d[Step * k + o0/o1/o2].
template <int Curve, int Step>
static inline void WriteOutputRun(unsigned char* __restrict d, const xlColor* colors, uint32_t count, uint8_t o0, uint8_t o1, uint8_t o2,
                                  const uint8_t* lr, const uint8_t* lg, const uint8_t* lb, const DimmingCurve* curve) {
    for (uint32_t k = 0; k < count; ++k, d += Step) {
        xlColor c = colors[k];
        if constexpr (Curve == 1) {
            c.red = lr[c.red];
            c.green = lg[c.green];
            c.blue = lb[c.blue];
        } else if constexpr (Curve == 2) {
            curve->apply(c);
        }
        d[o0] = c.red;
        d[o1] = c.green;
        d[o2] = c.blue;
    }
}

// The start channel of node k of a kind-0 segment.
static inline size_t OutMapNodeChan(uint32_t chan, bool rev, uint32_t k) {
    return rev ? (size_t)chan - 3 * (size_t)k : (size_t)chan + 3 * (size_t)k;
}

void PixelBufferClass::WriteDeferredColors(unsigned char* fdata, const ChannelRestriction& restriction, unsigned int numChannels) {
    const auto& nodes = layers[0]->buffer.Nodes;
    const std::vector<bool>& restrictRange = restriction.bits();
    if (!outMapRangeValid || outMapRangeId != restriction.id()) {
        outMapRangeValid = true;
        outMapRangeId = restriction.id();
        // Every node's own start channel decides whether it is written, so a
        // segment is in range only if all of them are.
        outMapSegInRange.assign(outMapSegs.size(), 1);
        for (size_t s = 0; s < outMapSegs.size(); ++s) {
            const OutMapSeg& sg = outMapSegs[s];
            if (sg.kind == 2) {
                continue;
            }
            for (uint32_t k = 0; k < sg.count; ++k) {
                if (!IsInRange(restrictRange, OutMapNodeChan(sg.chan, sg.rev, k))) {
                    outMapSegInRange[s] = 0;
                    break;
                }
            }
        }
    }
    // Each model's curve tables, rebuilt every call: a few hundred bytes per
    // model, and an edited curve can come back at the address of the old one,
    // so the curve pointer can't tell whether cached tables are still right.
    for (auto& mc : outMapCurves) {
        const DimmingCurve* curve = (anyDimmingCurve && mc.model != nullptr) ? mc.model->GetDimmingCurve() : nullptr;
        mc.curve = curve;
        mc.tables = curve != nullptr && curve->GetChannelTables(mc.r, mc.g, mc.b);
    }
    const xlColor* colors = deferredColors;
    // The output frame never overlaps the colour array, the map or the
    // tables; saying so lets the compiler keep them in registers.
    unsigned char* __restrict fd = fdata;
    const OutMapSeg* segs = outMapSegs.data();
    const uint8_t* segInRange = outMapSegInRange.data();
    const OutMapCurve* curves = outMapCurves.data();
    const size_t n = std::min({ outMapNodes, deferredCount, nodes.size() });
    size_t i = 0;
    for (size_t s = 0; s < outMapSegs.size() && i < n; ++s) {
        const OutMapSeg& sg = segs[s];
        const uint32_t count = (uint32_t)std::min((size_t)sg.count, n - i);
        if (sg.kind == 2) {
            i += count;
            continue;
        }
        if (sg.kind == 1) {
            // Not a plain RGB node: its own conversions, exactly as before.
            NodeBaseClass& node = *nodes[i];
            node.SetColor(colors[i]);
            const size_t start = node.ActChan;
            ++i;
            if (start >= numChannels || !(segInRange[s] || IsInRange(restrictRange, start))) {
                continue;
            }
            ApplyNodeDimmingCurve(node);
            if (start + node.GetChanCount() > numChannels) {
                WriteClampedNode(node, fd, start, numChannels);
            } else {
                node.GetForChannels(&fd[start]);
            }
            continue;
        }
        const OutMapCurve& mc = curves[sg.curve];
        const int curveKind = mc.tables ? 1 : (mc.curve != nullptr ? 2 : 0);
        // A run going down ends highest at its first node.
        const size_t top = sg.rev ? (size_t)sg.chan + 3 : (size_t)sg.chan + 3 * (size_t)count;
        if (segInRange[s] && top <= numChannels) {
            unsigned char* d = fd + sg.chan;
            if (sg.rev) {
                if (curveKind == 1) {
                    WriteOutputRun<1, -3>(d, colors + i, count, sg.off[0], sg.off[1], sg.off[2], mc.r, mc.g, mc.b, nullptr);
                } else if (curveKind == 2) {
                    WriteOutputRun<2, -3>(d, colors + i, count, sg.off[0], sg.off[1], sg.off[2], nullptr, nullptr, nullptr, mc.curve);
                } else {
                    WriteOutputRun<0, -3>(d, colors + i, count, sg.off[0], sg.off[1], sg.off[2], nullptr, nullptr, nullptr, nullptr);
                }
            } else if (curveKind == 1) {
                WriteOutputRun<1, 3>(d, colors + i, count, sg.off[0], sg.off[1], sg.off[2], mc.r, mc.g, mc.b, nullptr);
            } else if (curveKind == 2) {
                WriteOutputRun<2, 3>(d, colors + i, count, sg.off[0], sg.off[1], sg.off[2], nullptr, nullptr, nullptr, mc.curve);
            } else {
                WriteOutputRun<0, 3>(d, colors + i, count, sg.off[0], sg.off[1], sg.off[2], nullptr, nullptr, nullptr, nullptr);
            }
            i += count;
            continue;
        }
        // Part of the run is outside the restriction or the frame: node by node.
        for (uint32_t k = 0; k < count; ++k, ++i) {
            const size_t start = OutMapNodeChan(sg.chan, sg.rev, k);
            if (start >= numChannels || !(segInRange[s] || IsInRange(restrictRange, start))) {
                continue;
            }
            xlColor c = colors[i];
            if (curveKind == 1) {
                c.red = mc.r[c.red];
                c.green = mc.g[c.green];
                c.blue = mc.b[c.blue];
            } else if (curveKind == 2) {
                mc.curve->apply(c);
            }
            if (start + 3 > numChannels) {
                // Same clamp as the node path (WriteClampedNode): never spill into the next frame.
                nodes[i]->SetColor(c);
                WriteClampedNode(*nodes[i], fd, start, numChannels);
                continue;
            }
            unsigned char* d = fd + start;
            d[sg.off[0]] = c.red;
            d[sg.off[1]] = c.green;
            d[sg.off[2]] = c.blue;
        }
    }
    deferredNumChannels = numChannels;
    deferredRestrict = restrictRange.empty() ? nullptr : &restrictRange;
    deferredState = 2;
}

// GetColors for a buffer with nodes that no layer drives: all but those.
void PixelBufferClass::WriteDrivenNodes(unsigned char* fdata, const std::vector<bool>& restrictRange, unsigned int numChannels) {
    const auto& nodes = layers[0]->buffer.Nodes;
    auto skip = undrivenNodes.begin();
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (skip != undrivenNodes.end() && *skip == i) {
            ++skip;
            continue;
        }
        if (nodes[i] == nullptr) {
            continue;
        }
        NodeBaseClass& n = *nodes[i];
        const size_t start = n.ActChan;
        if (start >= numChannels || !IsInRange(restrictRange, start)) {
            continue;
        }
        ApplyNodeDimmingCurve(n);
        if (start + n.GetChanCount() > numChannels) {
            WriteClampedNode(n, fdata, start, numChannels);
        } else {
            n.GetForChannels(&fdata[start]);
        }
    }
}

// Deliberately serial, like the post-blend node write-back in
// MetalComputeUtilities.  Fanning the per-node copy out to the parallel pool
// looks like it should pay on a big model, but it does not: the copy is a
// handful of bytes per node, while a parallel_for costs a job heap-alloc, the
// global pool queue lock and a condvar round-trip.  It runs for every model of
// every frame, and every render job in the show contends for that one shared
// pool.  Measured on a 65-sequence show: the fan-out was 76% of the whole
// output stage (369s -> 88s) and 41% of the process's system time.  A threshold
// sweep was monotonic all the way to "never parallelise" - no model size beat
// serial.  Being serial also makes the duplicated-channel case (two nodes
// sharing an output channel, e.g. a group listing a nested group plus that
// group's members) correct by construction - last node wins, rather than
// whichever thread got there last.
void PixelBufferClass::GetColors(unsigned char* fdata, const ChannelRestriction& restriction, unsigned int numChannels) {
    const std::vector<bool>& restrictRange = restriction.bits();
    if (layers[0] != nullptr) { // I dont like this ... it should never be null
        layers[0]->markNodesWritten(); // the dimming curve is applied to the nodes in place
        if (deferredState == 1) {
            WriteDeferredColors(fdata, restriction, numChannels);
            return;
        }
        FlushDeferredNodeColors();
        if (!undrivenNodes.empty()) {
            WriteDrivenNodes(fdata, restrictRange, numChannels);
            return;
        }
        if (!anyDimmingCurve) {
            // Fast path: no model on this buffer has a dimming curve, so
            // skip the per-node GetDimmingCurve()/apply() block entirely.
            // Nodes of exactly NodeBaseClass (the dominant type - plain RGB
            // pixels) get the base GetForChannels inlined instead of the
            // per-node indirect call; buffers are homogeneous so the type
            // check is a perfectly-predicted branch.
            const std::type_info& baseTI = typeid(NodeBaseClass);
            for (auto& n : layers[0]->buffer.Nodes) {
                if (n == nullptr) continue;
                size_t start = n->ActChan;
                // Mirror SetColors: never write past fdata. A stale ActChan
                // (model node count changed / seqData reallocated under a
                // live render job) would otherwise overrun the channel
                // buffer in GetForChannels (crash sig 62b47aa9b8).
                if (start >= numChannels) continue;
                if (IsInRange(restrictRange, start)) {
                    auto& node = *n;
                    if (start + n->GetChanCount() > numChannels) {
                        // A model configured past the last defined channel would
                        // otherwise have its tail bytes land in the NEXT frame -
                        // seqData frames are exactly adjacent, so a 1-byte overrun
                        // is frame+1 channel 0, racing that frame's real writer.
                        WriteClampedNode(*n, fdata, start, numChannels);
                    } else if (typeid(node) == baseTI) {
                        n->GetForChannelsBase(&fdata[start]);
                    } else {
                        n->GetForChannels(&fdata[start]);
                    }
                }
            }
        } else {
            for (auto& n : layers[0]->buffer.Nodes) {
                if (n == nullptr) continue;
                size_t start = n->ActChan;
                if (start >= numChannels) continue;
                if (IsInRange(restrictRange, start)) {
                    if (n->model != nullptr) { // nor this
                        DimmingCurve* curve = n->model->GetDimmingCurve();
                        if (curve != nullptr) {
                            if (n->GetChanCount() == 1) {
                                uint8_t buf[3] = { 0, 0, 0 };
                                n->GetForChannels(buf);
                                xlColor color(buf[0], buf[0], buf[0]);
                                curve->apply(color);

                                n->SetColor(color);
                            } else {
                                xlColor color;
                                n->GetColor(color);
                                curve->apply(color);
                                n->SetColor(color);
                            }
                        }
                    }
                    if (start + n->GetChanCount() > numChannels) {
                        WriteClampedNode(*n, fdata, start, numChannels);
                    } else {
                        n->GetForChannels(&fdata[start]);
                    }
                }
            }
        }
    }
}

// Every byte of fdata over the [start, end) runs is zero. ORs 256-byte blocks
// so a run that is not zero stops early.
static bool ChannelRangesAllZero(const unsigned char* fdata, const std::vector<std::pair<uint32_t, uint32_t>>& ranges) {
    for (const auto& r : ranges) {
        const unsigned char* p = fdata + r.first;
        size_t len = r.second - r.first;
        while (len >= 256) {
            uint64_t acc = 0;
            for (int i = 0; i < 32; ++i) {
                uint64_t w;
                memcpy(&w, p + i * 8, sizeof(w));
                acc |= w;
            }
            if (acc != 0) {
                return false;
            }
            p += 256;
            len -= 256;
        }
        unsigned char acc = 0;
        for (size_t i = 0; i < len; ++i) {
            acc |= p[i];
        }
        if (acc != 0) {
            return false;
        }
    }
    return true;
}

// A zero load gives each node black every time; on a buffer with dimming
// curves the pixel is black after its model's curve. One entry per model of
// the input map's plain runs, and one per run of other nodes of one model (a
// model can repeat; checking it twice is harmless), so recording costs nothing
// per node. Interleaved models give too many runs to re-check cheaply: such a
// load is not marked.
static constexpr size_t MAX_ZERO_LOAD_CURVES = 4096;

// The curves give what they gave at the zero load: re-runs each model's
// current curve on the recorded colours. A replaced or edited curve that maps
// them differently forces a full load.
template <typename Curves>
static bool ZeroLoadCurvesUnchanged(const Curves& curves) {
    for (const auto& c : curves) {
        xlColor v = c.in;
        DimmingCurve* curve = c.model->GetDimmingCurve();
        if (curve != nullptr) {
            curve->reverse(v);
        }
        if (v.red != c.out.red || v.green != c.out.green || v.blue != c.out.blue || v.alpha != c.out.alpha) {
            return false;
        }
    }
    return true;
}

static void SortAndMergeRanges(std::vector<std::pair<uint32_t, uint32_t>>& ranges) {
    std::sort(ranges.begin(), ranges.end());
    size_t out = 0;
    for (size_t i = 1; i < ranges.size(); ++i) {
        if (ranges[i].first <= ranges[out].second) {
            ranges[out].second = std::max(ranges[out].second, ranges[i].second);
        } else {
            ranges[++out] = ranges[i];
        }
    }
    if (!ranges.empty()) {
        ranges.resize(out + 1);
    }
}

// SetColors for one node, as the node-by-node path does it. False if the node
// starts past the frame and loads nothing. Otherwise `in` is the colour of the
// node's channels, which the node keeps, and `color` what its pixels got: with
// `curves`, `in` through the node's model's dimming curve reversed.
static inline bool LoadInputNode(NodeBaseClass& node, const unsigned char* fdata, unsigned int numChannels, RenderBuffer& rb,
                                 xlColor* px, int wi, int ht, size_t pixCnt, bool dmx, const std::type_info& baseTI, bool curves,
                                 xlColor& in, xlColor& color) {
    size_t start = node.ActChan;
    if (start >= numChannels) return false;

    if (start + node.GetChanCount() > numChannels) {
        // Reading past the frame would pull the NEXT frame's leading
        // channels into this node (see WriteClampedNode).
        ReadClampedNode(node, fdata, start, numChannels);
        node.GetColor(in);
    } else if (typeid(node) == baseTI) {
        node.SetFromChannelsBase(&fdata[start]);
        node.GetColorBase(in);
    } else {
        node.SetFromChannels(&fdata[start]);
        node.GetColor(in);
    }
    color = in;
    if (curves && node.model != nullptr) {
        const DimmingCurve* curve = node.model->GetDimmingCurve();
        if (curve != nullptr) {
            curve->reverse(color);
        }
    }

    if (!dmx) {
        for (const auto& a : node.Coords) {
            if (a.bufX >= 0 && a.bufX < wi && a.bufY >= 0 && a.bufY < ht && (size_t)(a.bufY * wi + a.bufX) < pixCnt) {
                px[a.bufY * wi + a.bufX] = color;
            }
        }
    } else {
        for (const auto& a : node.Coords) {
            rb.SetPixel(a.bufX, a.bufY, color, false, false, true);
        }
    }
    return true;
}

// Runs of plain RGB nodes (exact NodeBaseClass, three channels, every colour
// read from one of them, so nothing of the node's old colour survives a load)
// whose channels and pixels both advance in step, as a matrix's do on the
// Single Line blend layer. Every other node gets a run of its own kind. A plain
// run holds nodes of one model, so it has at most one dimming curve.
void PixelBufferClass::BuildInputMap(RenderBuffer& rb) {
    auto& map = rb.inputMap;
    map.clear();
    rb.inputCurves.clear();
    std::unordered_map<const Model*, uint32_t> curveIndex;
    const Model* lastModel = nullptr;
    uint32_t lastCurve = 0;
    const auto& nodes = rb.Nodes;
    const int wi = rb.BufferWi;
    const int ht = rb.BufferHt;
    const size_t pixCnt = rb.GetPixelCount();
    const std::type_info& baseTI = typeid(NodeBaseClass);
    for (size_t i = 0; i < nodes.size(); ++i) {
        NodeBaseClass* n = nodes[i].get();
        const uint8_t* off = nullptr;
        size_t pixel = 0;
        bool plain = false;
        if (n != nullptr && typeid(*n) == baseTI && n->GetChanCount() == 3) {
            off = n->GetChannelOffsets();
            if (off[0] < 3 && off[1] < 3 && off[2] < 3) {
                // Several coords are fine as long as they all land on one
                // pixel: the node path writes the same colour there each time.
                bool any = false;
                plain = true;
                for (const auto& a : n->Coords) {
                    if (a.bufX >= 0 && a.bufX < wi && a.bufY >= 0 && a.bufY < ht && (size_t)(a.bufY * wi + a.bufX) < pixCnt) {
                        const size_t p = (size_t)(a.bufY * wi + a.bufX);
                        if (any && p != pixel) {
                            plain = false;
                            break;
                        }
                        pixel = p;
                        any = true;
                    }
                }
                plain = plain && any;
            }
        }
        if (plain) {
            if (rb.inputCurves.empty() || n->model != lastModel) {
                auto it = curveIndex.find(n->model);
                if (it == curveIndex.end()) {
                    it = curveIndex.emplace(n->model, (uint32_t)rb.inputCurves.size()).first;
                    rb.inputCurves.emplace_back();
                    rb.inputCurves.back().node = (uint32_t)i;
                }
                lastModel = n->model;
                lastCurve = it->second;
            }
            ++rb.inputCurves[lastCurve].nodes;
            if (!map.empty()) {
                auto& r = map.back();
                if (r.plain && r.curve == lastCurve && (uint64_t)r.chan + 3ull * r.count == n->ActChan && (uint64_t)r.pixel + r.count == pixel &&
                    r.off[0] == off[0] && r.off[1] == off[1] && r.off[2] == off[2]) {
                    ++r.count;
                    continue;
                }
            }
            RenderBuffer::InputRun r;
            r.node = (uint32_t)i;
            r.count = 1;
            r.chan = n->ActChan;
            r.pixel = (uint32_t)pixel;
            r.curve = lastCurve;
            r.off[0] = off[0];
            r.off[1] = off[1];
            r.off[2] = off[2];
            r.plain = true;
            map.push_back(r);
        } else {
            if (!map.empty() && !map.back().plain) {
                ++map.back().count;
                continue;
            }
            RenderBuffer::InputRun r;
            r.node = (uint32_t)i;
            r.count = 1;
            map.push_back(r);
        }
    }
    rb.inputMapBuilt = true;
    rb.inputMapNodes = nodes.size();
    rb.inputMapWi = wi;
    rb.inputMapHt = ht;
    rb.inputMapPixels = pixCnt;
}

// Whether the blend after a load of this layer may read the loaded colour of a
// plain RGB node. It only reads those of channel nodes (ToChannelValues), and
// it picks them by the other layers: a layer of raw channel values makes a
// channel of any node, and so could a layer 0 whose nodes are in another order.
bool PixelBufferClass::BlendMayReadPlainNodes(int layer) const {
    if (layers[0]->buffer.channelNodeIndices != layers[layer]->buffer.channelNodeIndices) {
        return true;
    }
    for (const LayerInfo* l : layers) {
        if (l->bufferType == Model::SFX_CHANNELS_BUFFER_STYLE) {
            return true;
        }
    }
    return false;
}

// Serial for the same reason as GetColors above.
//
// A load is a pure overwrite: each node in the frame takes its channel bytes
// and writes the colour they give to its own pixels, in node order (a run of
// plain nodes writes only the pixels, see RenderBuffer::Nodes). Loading
// the same bytes into a layer that still holds the previous load (nothing has
// written it since; see LayerInfo::Content) writes identical values, so when
// the last load and this one both read all zeros (or the caller says this one
// would) the reload is skipped. Only the channels the nodes read are checked: a
// group's span also covers gap channels other rows own, which this row is not
// ordered against.
bool PixelBufferClass::SetColors(int layer, const unsigned char* fdata, unsigned int numChannels, bool inputIsZero) {
    if ((size_t)layer >= layers.size())
        return false;
    // Set on both paths: the next CalcOutput blends channel nodes against it.
    channelDataLayer = layer;
    BuildLayer(layer);
    LayerInfo* inf = layers[layer];
    const bool plainNodesRead = BlendMayReadPlainNodes(layer);
    if (inf->content == LayerInfo::Content::ZeroLoad && inf->zeroLoadNumChannels == numChannels &&
        (inf->zeroLoadPlainNodes || !plainNodesRead) &&
        (inputIsZero || ChannelRangesAllZero(fdata, inf->zeroLoadRanges)) && ZeroLoadCurvesUnchanged(inf->zeroLoadCurves)) {
        setColorsZeroSkips.fetch_add(1, std::memory_order_relaxed);
        return true;
    }
    inf->markWritten();

    RenderBuffer& rb = inf->buffer;
    // GPU work still in flight on this layer (an effect rendered into it on a
    // frame where it was not the blend layer) must land before the load, not
    // after it: a later skip would otherwise keep those pixels. Nothing but an
    // effect render, which drops the mark, queues GPU work on it after this.
    GPURenderUtils::waitForRenderCompletion(&rb);
    // Hoisted per-coord store: SetPixel(x, y, color, wrap=false, useAlpha=false,
    // dmx_ignore=true) reduces to exactly this bounds-checked assignment, so
    // inline it and skip the call + dead branches per coord.
    xlColor* px = rb.GetPixels();
    const int wi = rb.BufferWi;
    const int ht = rb.BufferHt;
    const size_t pixCnt = rb.GetPixelCount();
    const bool dmx = rb.IsDmxBuffer();
    const std::type_info& baseTI = typeid(NodeBaseClass);
    // Whether any model of the buffer has a dimming curve, so the per-node
    // GetDimmingCurve() lookups can be skipped when none does.
    const bool curves = anyDimmingCurve;
    const auto& nodes = rb.Nodes;

    // What a zero-load mark needs, recorded as the load goes: the channels
    // the nodes read and, with curves, what each model's curve made of them.
    auto& ranges = inf->zeroLoadRanges;
    auto& zeroCurves = inf->zeroLoadCurves;
    ranges.clear();
    zeroCurves.clear();
    bool sorted = true;
    // Cleared by a node colour a zero load cannot give: still load, never mark.
    bool curvesOk = true;
    const Model* lastCurveModel = nullptr;
    auto addRange = [&](uint32_t start, uint32_t end) {
        if (!ranges.empty() && start >= ranges.back().first && start <= ranges.back().second) {
            if (end > ranges.back().second) {
                ranges.back().second = end;
            }
        } else if (!ranges.empty() && start < ranges.back().first && end >= ranges.back().first) {
            // Nodes in descending channel order (a reversed submodel) grow
            // the run downward rather than adding one range per node.
            ranges.back().first = (uint32_t)start;
            if (end > ranges.back().second) {
                ranges.back().second = end;
            }
            if (ranges.size() > 1 && start <= ranges[ranges.size() - 2].second) {
                sorted = false;
            }
        } else {
            if (!ranges.empty() && start < ranges.back().first) {
                sorted = false;
            }
            ranges.emplace_back(start, end);
        }
    };
    auto loadNode = [&](NodeBaseClass& n) {
        xlColor in;
        xlColor color;
        if (!LoadInputNode(n, fdata, numChannels, rb, px, wi, ht, pixCnt, dmx, baseTI, curves, in, color)) {
            return;
        }
        addRange((uint32_t)n.ActChan, (uint32_t)std::min<size_t>((size_t)n.ActChan + n.GetChanCount(), numChannels));
        // Zero channels give black on every node type, so a colour that is
        // not black means this load cannot be marked: stop recording.
        if (curves && curvesOk && n.model != nullptr) {
            if (in.red != 0 || in.green != 0 || in.blue != 0) {
                curvesOk = false;
            } else if (n.model != lastCurveModel) {
                lastCurveModel = n.model;
                if (zeroCurves.size() < MAX_ZERO_LOAD_CURVES) {
                    zeroCurves.push_back({ n.model, in, color });
                } else {
                    curvesOk = false;
                }
            }
        }
    };

    // Layer 0 is the output layer; a load into it (an inherited Duplicate on a
    // one-layer row) keeps the node path.
    const bool mapped = layer != 0 && !dmx;
    if (mapped) {
        // The map only holds values derived from the nodes, so anything
        // that no longer matches it rebuilds it, and each run is checked
        // against the buffer before it is written.
        if (!rb.inputMapBuilt || rb.inputMapNodes != nodes.size() || rb.inputMapWi != wi || rb.inputMapHt != ht || rb.inputMapPixels != pixCnt) {
            BuildInputMap(rb);
        }
        // Each model's reversed curve as tables, rebuilt every call: an edited
        // curve can come back at the address of the old one, so nothing about
        // the curve may be kept from one call to the next. A table set costs
        // up to ~0.5 us (a composite curve) and saves ~3 ns a node over
        // reverse(), so a model with fewer plain nodes than this reverses
        // node by node instead; both give the same bytes.
        constexpr uint32_t minTableNodes = 128;
        size_t tableCount = 0;
        for (auto& ic : rb.inputCurves) {
            ic.table = UINT32_MAX;
            if (!curves || ic.nodes < minTableNodes || ic.node >= nodes.size()) {
                continue;
            }
            const NodeBaseClass* n = nodes[ic.node].get();
            const DimmingCurve* curve = (n != nullptr && n->model != nullptr) ? n->model->GetDimmingCurve() : nullptr;
            if (curve == nullptr) {
                continue;
            }
            if (rb.inputCurveTables.size() < (tableCount + 1) * 768) {
                rb.inputCurveTables.resize((tableCount + 1) * 768);
            }
            uint8_t* t = rb.inputCurveTables.data() + tableCount * 768;
            if (curve->GetReverseChannelTables(t, t + 256, t + 512)) {
                ic.table = (uint32_t)tableCount++;
            }
        }
        const size_t curveCount = rb.inputCurves.size();
        for (const auto& r : rb.inputMap) {
            const size_t first = std::min((size_t)r.node, nodes.size());
            const size_t end = std::min((size_t)r.node + r.count, nodes.size());
            if (r.plain && end == (size_t)r.node + r.count && (size_t)r.pixel + r.count <= pixCnt) {
                if (r.chan >= numChannels) {
                    continue;
                }
                if ((size_t)r.chan + 3 * (size_t)r.count <= numChannels) {
                    const unsigned char* s = fdata + r.chan;
                    xlColor* p = px + r.pixel;
                    const NodeBaseClassPtr* np = nodes.data() + r.node;
                    const uint8_t o0 = r.off[0];
                    const uint8_t o1 = r.off[1];
                    const uint8_t o2 = r.off[2];
                    const uint32_t table = r.curve < curveCount ? rb.inputCurves[r.curve].table : UINT32_MAX;
                    // A run holds nodes of one model, so its first node's model has its curve.
                    const NodeBaseClass* n0 = np[0].get();
                    const DimmingCurve* curve = (table == UINT32_MAX && curves && n0 != nullptr && n0->model != nullptr) ? n0->model->GetDimmingCurve() : nullptr;
                    if (table != UINT32_MAX) {
                        const uint8_t* lr = rb.inputCurveTables.data() + (size_t)table * 768;
                        const uint8_t* lg = lr + 256;
                        const uint8_t* lb = lr + 512;
                        for (uint32_t k = 0; k < r.count; ++k, s += 3) {
                            const xlColor c(s[o0], s[o1], s[o2]);
                            p[k] = xlColor(lr[c.red], lg[c.green], lb[c.blue]);
                        }
                    } else if (curve != nullptr) {
                        for (uint32_t k = 0; k < r.count; ++k, s += 3) {
                            xlColor color(s[o0], s[o1], s[o2]);
                            curve->reverse(color);
                            p[k] = color;
                        }
                    } else {
                        for (uint32_t k = 0; k < r.count; ++k, s += 3) {
                            p[k] = xlColor(s[o0], s[o1], s[o2]);
                        }
                    }
                    if (plainNodesRead) {
                        // As the node path does: the node gets the colour of
                        // its channels, only the pixel gets it through the curve.
                        s = fdata + r.chan;
                        for (uint32_t k = 0; k < r.count; ++k, s += 3) {
                            if (np[k] != nullptr) {
                                np[k]->NodeBaseClass::SetColor(xlColor(s[o0], s[o1], s[o2]));
                            }
                        }
                    }
                    // Node k read chan + 3k to chan + 3k + 2: one range for the run.
                    addRange(r.chan, r.chan + 3 * r.count);
                    continue;
                }
            }
            // Not plain, or the frame ends inside the run.
            for (size_t i = first; i < end; ++i) {
                if (nodes[i] != nullptr) {
                    loadNode(*nodes[i]);
                }
            }
        }
    } else {
        for (const auto& n : nodes) {
            if (n == nullptr) continue;
            loadNode(*n);
        }
    }

    if (!curvesOk || !ChannelRangesAllZero(fdata, ranges)) {
        return false;
    }
    if (mapped && curves) {
        // The plain runs' nodes read only their three channels, now known to
        // be zero, so each gave black; their models' entries come from the
        // map, here rather than in the run loops, so a load that is not
        // marked spends nothing on them.
        const xlColor black(0, 0, 0);
        for (const auto& ic : rb.inputCurves) {
            const NodeBaseClass* n = ic.node < nodes.size() ? nodes[ic.node].get() : nullptr;
            if (n == nullptr || n->model == nullptr) {
                continue;
            }
            if (zeroCurves.size() >= MAX_ZERO_LOAD_CURVES) {
                return false;
            }
            xlColor out = black;
            const DimmingCurve* curve = n->model->GetDimmingCurve();
            if (curve != nullptr) {
                curve->reverse(out);
            }
            zeroCurves.push_back({ n->model, black, out });
        }
    }
    if (!sorted) {
        SortAndMergeRanges(ranges);
    }
    inf->zeroLoadNumChannels = numChannels;
    inf->zeroLoadPlainNodes = plainNodesRead || !mapped;
    inf->content = LayerInfo::Content::ZeroLoad;
    return false;
}

// The values the rotations derive from the settings for one buffer size. The
// GPU kernels take them from here rather than recomputing them, so both sides
// map every source pixel to the same destination.
static void PrepareRotoZoom(GPURenderUtils::RotoZoomSettings& settings, int width, int height) {
    static const float PI_2 = 6.283185307f;
    settings.xsine = sin((settings.xrotation + 90) * M_PI / 180);
    settings.xpivotPx = settings.xpivot * width / 100;
    settings.ysine = sin((settings.yrotation + 90) * M_PI / 180);
    settings.ypivotPx = settings.ypivot * height / 100;
    float angle = PI_2 * -settings.zrotation;
    settings.zcos = cos(-angle);
    settings.zsin = sin(-angle);
    settings.zxoff = (settings.pivotpointx * width) / 100.0;
    settings.zyoff = (settings.pivotpointy * height) / 100.0;
    int q = settings.zoomquality;
    settings.zinc = 1.0 / (float)q;
}

void PixelBufferClass::RotateX(RenderBuffer& buffer, GPURenderUtils::RotoZoomSettings& settings) {
    // Now do the rotation around a point on the x axis

    float xrotation = settings.xrotation;
    if (xrotation != 0 && xrotation != 360) {
        GPURenderUtils::waitForRenderCompletion(&buffer);
        buffer.SnapshotTransformScratch();
        buffer.Clear();

        float sine = settings.xsine;
        float pivot = settings.xpivotPx;

        for (int x = pivot; x < buffer.BufferWi; ++x) {
            float tox = sine * (x - pivot) + pivot;
            for (int y = 0; y < buffer.BufferHt; ++y) {
                buffer.SetPixel(tox, y, buffer.GetTransformScratchPixel(x, y));
            }
        }

        for (int x = pivot - 1; x >= 0; --x) {
            float tox = -1 * sine * (pivot - x) + pivot;
            for (int y = 0; y < buffer.BufferHt; ++y) {
                buffer.SetPixel(tox, y, buffer.GetTransformScratchPixel(x, y));
            }
        }
    }
}

void PixelBufferClass::RotateY(RenderBuffer& buffer, GPURenderUtils::RotoZoomSettings& settings) {
    // Now do the rotation around a point on the y axis
    float yrotation = settings.yrotation;
    if (yrotation != 0 && yrotation != 360) {
        GPURenderUtils::waitForRenderCompletion(&buffer);

        buffer.SnapshotTransformScratch();
        buffer.Clear();

        float sine = settings.ysine;
        float pivot = settings.ypivotPx;

        for (int y = pivot; y < buffer.BufferHt; ++y) {
            float toy = sine * (y - pivot) + pivot;
            for (int x = 0; x < buffer.BufferWi; ++x) {
                buffer.SetPixel(x, toy, buffer.GetTransformScratchPixel(x, y));
            }
        }

        for (int y = pivot - 1; y >= 0; --y) {
            float toy = -1 * sine * (pivot - y) + pivot;
            for (int x = 0; x < buffer.BufferWi; ++x) {
                buffer.SetPixel(x, toy, buffer.GetTransformScratchPixel(x, y));
            }
        }
    }
}

void PixelBufferClass::RotateZAndZoom(RenderBuffer& buffer, GPURenderUtils::RotoZoomSettings& settings) {
    // Do the Z axis rotate and zoom first
    float zoom = settings.zoom;
    float rotation = settings.zrotation;

    if (rotation != 0.0 || zoom != 1.0) {
        GPURenderUtils::waitForRenderCompletion(&buffer);

        xlColor c;
        buffer.SnapshotTransformScratch();
        int q = settings.zoomquality;
        float inc = settings.zinc;
        float xoff = settings.zxoff;
        float yoff = settings.zyoff;
        float anglecos = settings.zcos;
        float anglesin = settings.zsin;

        buffer.Clear();
        for (int x = 0; x < buffer.BufferWi; x++) {
            for (int i = 0; i < q; i++) {
                for (int y = 0; y < buffer.BufferHt; y++) {
                    buffer.GetTransformScratchPixel(x, y, c);
                    for (int j = 0; j < q; j++) {
                        float xx = (float)x + ((float)i * inc) - xoff;
                        float yy = (float)y + ((float)j * inc) - yoff;
                        float u = xoff + anglecos * xx * zoom + anglesin * yy * zoom;
                        if (u >= 0 && u < buffer.BufferWi) {
                            float v = yoff + -anglesin * xx * zoom + anglecos * yy * zoom;

                            if (v >= 0 && v < buffer.BufferHt) {
                                buffer.SetPixel(u, v, c);
                            }
                        }
                    }
                }
            }
        }
    }
}

void PixelBufferClass::RotoZoom(LayerInfo* layer, float offset) {
    // xl::isinf: std::isinf may fold to `false` under -ffinite-math-only
    // (Release -ffast-math); use the helper to keep the clamp working.
    if (xl::isinf(offset))
        offset = 1.0;

    GPURenderUtils::RotoZoomSettings settings;
    settings.offset = offset;
    settings.rotationorder = layer->rotationorder;

    settings.xrotation = layer->xrotation;
    if (layer->XRotationValueCurve.IsActive()) {
        settings.xrotation = layer->XRotationValueCurve.GetOutputValueAt(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
    }
    settings.xpivot = layer->xpivot;
    settings.ypivot = layer->ypivot;
    if (settings.xrotation != 0 && settings.xrotation != 360) {
        GPURenderUtils::waitForRenderCompletion(&layer->buffer);
        if (layer->XPivotValueCurve.IsActive()) {
            settings.xpivot = layer->XPivotValueCurve.GetOutputValueAt(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
        }
    }
    settings.yrotation = layer->yrotation;
    if (layer->YRotationValueCurve.IsActive()) {
        settings.yrotation = layer->YRotationValueCurve.GetOutputValueAt(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
    }
    if (settings.yrotation != 0 && settings.yrotation != 360) {
        if (layer->YPivotValueCurve.IsActive()) {
            settings.ypivot = layer->YPivotValueCurve.GetOutputValueAt(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
        }
    }

    settings.zoom = layer->zoom;
    if (layer->ZoomValueCurve.IsActive()) {
        settings.zoom = layer->ZoomValueCurve.GetOutputValueAtDivided(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
    }
    float rotations = layer->rotations;
    if (layer->RotationsValueCurve.IsActive()) {
        rotations = layer->RotationsValueCurve.GetOutputValueAtDivided(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
    }

    float rotationoffset = offset;
    float offsetperrotation = 1.0f;
    if (rotations > 0) {
        offsetperrotation = 1.0f / rotations;
    }
    while (rotationoffset > offsetperrotation) {
        rotationoffset -= offsetperrotation;
    }
    rotationoffset *= rotations;
    settings.zrotation = (float)layer->rotation / 100.0;
    if (rotations > 0) {
        if (layer->RotationValueCurve.IsActive()) {
            settings.zrotation = layer->RotationValueCurve.GetValueAt(rotationoffset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
        }
    }
    settings.zoomquality = layer->zoomquality;
    settings.pivotpointx = layer->pivotpointx;
    if (layer->PivotPointXValueCurve.IsActive()) {
        settings.pivotpointx = layer->PivotPointXValueCurve.GetOutputValueAt(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
    }
    settings.pivotpointy = layer->pivotpointy;
    if (layer->PivotPointYValueCurve.IsActive()) {
        settings.pivotpointy = layer->PivotPointYValueCurve.GetOutputValueAt(offset, layer->buffer.GetStartTimeMS(), layer->buffer.GetEndTimeMS());
    }
    bool willDoRZ = (settings.xrotation != 0 && settings.xrotation != 360);
    willDoRZ |= (settings.yrotation != 0 && settings.yrotation != 360);
    willDoRZ |= (settings.zrotation != 0.0 || settings.zoom != 1.0);

    if (willDoRZ) {
        PrepareRotoZoom(settings, layer->buffer.BufferWi, layer->buffer.BufferHt);
        if (!GPURenderUtils::RotoZoom(&layer->buffer, settings)) {
            for (auto& c : layer->rotationorder) {
                switch (c) {
                case 'X':
                    RotateX(layer->buffer, settings);
                    break;
                case 'Y':
                    RotateY(layer->buffer, settings);
                    break;
                case 'Z':
                    RotateZAndZoom(layer->buffer, settings);
                    break;
                }
            }
        }
    }
}

bool PixelBufferClass::IsVariableSubBuffer(int layer) const {
    const std::string& subBuffer = layers[layer]->subBuffer;
    return subBuffer.find("Active=TRUE") != std::string::npos;
}

MixTypes PixelBufferClass::GetMixType(int layer) const {
    return layers[layer]->mixType;
}

bool PixelBufferClass::IsCanvasMix(int layer) const {
    return layers[layer]->canvas;
}

void PixelBufferClass::PrepareVariableSubBuffer(int EffectPeriod, int layer) {
    if (!IsVariableSubBuffer(layer))
        return;

    // A rect change below rebuilds the layer's node coords, so any index map
    // built against them in SetLayerSettings no longer describes the buffer.
    // Invalidated unconditionally (not just on a rebuild): the map is only
    // rebuilt by SetLayerSettings, so a variable sub-buffer layer stays on the
    // scalar merge path for its whole effect - the same behaviour it had before
    // the rect cache existed.
    layers[layer]->perModelMap.invalidate();

    LayerInfo* inf = layers[layer];

    int effStartPer;
    float offset = EffectProgress(inf->buffer, EffectPeriod, effStartPer);

    if (!inf->subBufferSpec.IsParsed()) {
        inf->subBufferSpec.Parse(inf->subBuffer);
    }

    // The node mapping only depends on the sub-buffer through the quantized
    // rect. A slow sweep resolves to the same cells for many frames in a row,
    // so the nodes it already holds are exactly what the rebuild would produce.
    if (inf->subBufferRectValid &&
        inf->subBufferSpec.ComputeRect(offset, inf->buffer.GetStartTimeMS(), inf->buffer.GetEndTimeMS(), inf->fullBufferWi, inf->fullBufferHt) == inf->subBufferRect) {
        return;
    }

    // Only a rebuild writes the layer: the cached-rect return above leaves
    // its nodes and pixels as they were, so an idle layer keeps its mark.
    inf->markWritten();

    RenderJobProfile* prof = tlsRenderProfile;
    if (prof != nullptr) {
        prof->subBufRebuilds++;
    }
    const std::string& type = inf->type;
    const std::string& camera = inf->camera;
    const std::string& transform = inf->transform;
    if (layer == 0) {
        InvalidateOutputMap();
    }
    {
        StageTimer st(prof != nullptr ? &prof->subBufNodesNs : nullptr);
        inf->buffer.Nodes.clear();
        inf->BufferOffsetX = 0;
        inf->BufferOffsetY = 0;
        // the same nodes SetLayerSettings built: a Per Model group's buffer is
        // its members' own nodes on a single line
        const bool perModel = StartsWith(type, "Per Model");
        model->InitRenderBufferNodes(perModel ? std::string("Single Line") : type, camera, transform, inf->buffer.Nodes, inf->BufferWi, inf->BufferHt, inf->stagger,
                                     perModel && EndsWith(type, "Deep"));
    }

    inf->fullBufferWi = inf->BufferWi;
    inf->fullBufferHt = inf->BufferHt;
    inf->subBufferRect = inf->subBufferSpec.ComputeRect(offset, inf->buffer.GetStartTimeMS(), inf->buffer.GetEndTimeMS(), inf->BufferWi, inf->BufferHt);
    inf->subBufferRectValid = true;
    ApplySubBufferRect(inf->subBufferRect, inf->buffer.Nodes, inf->BufferWi, inf->BufferHt,
                       inf->BufferOffsetX, inf->BufferOffsetY);

    inf->buffer.BufferWi = inf->BufferWi;
    inf->buffer.BufferHt = inf->BufferHt;

    if (inf->buffer.BufferWi == 0)
        inf->buffer.BufferWi = 1;
    if (inf->buffer.BufferHt == 0)
        inf->buffer.BufferHt = 1;

    {
        StageTimer st(prof != nullptr ? &prof->subBufInitNs : nullptr);
        inf->buffer.InitBuffer(inf->BufferHt, inf->BufferWi, transform);
    }
    StageTimer st(prof != nullptr ? &prof->subBufGpuNs : nullptr);
    GPURenderUtils::setupRenderBuffer(this, &inf->buffer, layer);
}

void PixelBufferClass::HandleLayerBlurZoom(int EffectPeriod, int layer) {
    layers[layer]->markWritten();
    if (IsRenderingDisabled(layer)) {
        return;
    }
    int effStartPer;
    float offset = EffectProgress(layers[layer]->buffer, EffectPeriod, effStartPer);

    if (layers[layer]->freezeAfterFrame > EffectPeriod - effStartPer) {
        // do gausian blur
        if (layers[layer]->BlurValueCurve.IsActive() || layers[layer]->blur > 1) {
            Blur(layers[layer], offset);
        }
        RotoZoom(layers[layer], offset);
    }
}
void PixelBufferClass::HandleLayerTransitions(int EffectPeriod, int ii, int effectLayers) {
    layers[ii]->markWritten();
    if (layers[ii]->use_music_sparkle_count &&
        layers[ii]->buffer.GetMedia() != nullptr) {
        float f = 0.0;
        auto pf = layers[ii]->buffer.GetMedia()->GetFrameData(layers[ii]->buffer.curPeriod, "");
        if (pf != nullptr) {
            f = pf->max;
        }
        layers[ii]->music_sparkle_count_factor = f;
    } else {
        layers[ii]->use_music_sparkle_count = false;
    }

    double fadeInFactor = 1, fadeOutFactor = 1;
    layers[ii]->fadeFactor = 1.0;
    layers[ii]->inMaskFactor = 1.0;
    layers[ii]->outMaskFactor = 1.0;
    if (layers[ii]->fadeInSteps > 0 || layers[ii]->fadeOutSteps > 0) {
        int effStartPer, effEndPer;
        layers[ii]->buffer.GetEffectPeriods(effStartPer, effEndPer);
        bool isFirstFrame = (effStartPer == EffectPeriod);

        if (EffectPeriod < (effStartPer) + layers[ii]->fadeInSteps && layers[ii]->fadeInSteps != 0) {
            int curStep = EffectPeriod - effStartPer + 1;
            fadeInFactor = (double)curStep / (double)layers[ii]->fadeInSteps;
        }
        if (EffectPeriod > (effEndPer)-layers[ii]->fadeOutSteps && layers[ii]->fadeOutSteps != 0) {
            int curStep = EffectPeriod - (effEndPer - layers[ii]->fadeOutSteps);
            fadeOutFactor = 1 - (double)curStep / (double)layers[ii]->fadeOutSteps;
        }
        // calc fades
        if (STR_FADE == layers[ii]->inTransitionType) {
            if (fadeInFactor < 1) {
                layers[ii]->fadeFactor = fadeInFactor;
            }
        } else {
            layers[ii]->inMaskFactor = fadeInFactor;
        }
        if (STR_FADE == layers[ii]->outTransitionType) {
            if (fadeOutFactor < 1) {
                if (STR_FADE == layers[ii]->inTransitionType && fadeInFactor < 1)
                    layers[ii]->fadeFactor = (fadeInFactor + fadeOutFactor) / 2.0;
                else
                    layers[ii]->fadeFactor = fadeOutFactor;
            }
        } else {
            layers[ii]->outMaskFactor = fadeOutFactor;
        }
        // this is where it gets tricky, since calculateMask() handles both in and out transitions...
        // The layer below, if it is one of this frame's effect layers. The
        // layer past them is the model-blending input, which OutputFrame
        // loads after this runs; a submodel's buffer can hold more layers.
        RenderBuffer* prevRB = nullptr;
        if (ii + 1 < effectLayers && ii + 1 < numLayers) {
            prevRB = &layers[ii + 1]->buffer;
            if (layers[ii + 1]->idle &&
                ((layers[ii]->inMaskFactor < 1.0 && nonMaskTransition(layers[ii]->inTransitionType)) ||
                 (layers[ii]->outMaskFactor < 1.0 && nonMaskTransition(layers[ii]->outTransitionType)))) {
                BuildLayer(ii + 1);
                layers[ii + 1]->readWhileIdle = true;
            }
            // These transitions show the pixels below as this layer's own.
            if (hasBlockedChannels && layers[ii]->source == LayerSource::Machine && layers[ii + 1]->source == LayerSource::Pixels) {
                prevRB = nullptr;
            }
        }
        if (!GPURenderUtils::Transitions(this, ii, prevRB)) {
            layers[ii]->renderTransitions(isFirstFrame, prevRB);
        }
    } else {
        layers[ii]->maskSize = 0;
    }
    layers[ii]->calculateNodeOutputParams(EffectPeriod);

    if (ii != 0) {
        // All rendering is encoded, commit it so the GPU can start
        // But not on layer 0 as we'll use that command queue for blending as
        // well so we won't commit it yet
        GPURenderUtils::commitRenderBuffer(&layers[ii]->buffer);
    }
}

bool PixelBufferClass::SetUpBlockedBlend(int EffectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels, int dataLayer) {
    LayerInfo* save = layers[saveLayer];
    const bool canvas = saveToPixels && save->source != LayerSource::Machine;
    if (canvas) {
        save->blockedCeilingPeriod = -1;
    }
    const auto& blocked = save->buffer.blockedNodeIndices;
    if (blocked.empty()) {
        return false;
    }
    bool pixels = false;   // some layer must not raise them
    bool machines = false; // some layer can have them on
    for (size_t l = 0; l < validLayers.size() && l < layers.size(); ++l) {
        if (!validLayers[l]) {
            continue;
        }
        if ((int)l == dataLayer || layers[l]->source == LayerSource::Machine) {
            machines = true;
        } else {
            pixels = true;
            machines = machines || layers[l]->blockedCeilingPeriod == EffectPeriod;
        }
    }
    blockedDataLayer = dataLayer;
    if (canvas) {
        if (!machines) {
            return false; // no ceiling is one of 0
        }
        save->blockedCeiling.assign(blocked.size(), 0);
        save->blockedCeilingPeriod = EffectPeriod;
        blockedBlend = BlockedBlend::Record;
        return true;
    }
    if (!pixels) {
        return false;
    }
    if (!saveToPixels && !channelMixed) {
        // Nodes that ignore the colour (Per Head, groups) are safe as they are.
        const bool raw = std::any_of(blocked.begin(), blocked.end(), [&](uint32_t x) {
            const auto* n = dynamic_cast<const DmxChannelNode*>(save->buffer.Nodes[x].get());
            return n == nullptr || (n->GetKind() != DmxChannelNode::Kind::Zero && n->GetKind() != DmxChannelNode::Kind::Constant);
        });
        if (!raw) {
            return false;
        }
    }
    blockedBlend = BlockedBlend::Limit;
    return true;
}

uint8_t PixelBufferClass::BlockedLimit(int layer, size_t idx, uint32_t node, int EffectPeriod, bool saveToPixels) const {
    const LayerInfo* inf = layers[layer];
    if (layer == blockedDataLayer) {
        if (!saveToPixels || node >= inf->buffer.Nodes.size()) {
            return 255;
        }
        // A head's channels can share a pixel here, but not a node.
        const NodeBaseClass& n = *inf->buffer.Nodes[node];
        xlColor c;
        n.GetColor(c);
        const DimmingCurve* curve = n.model != nullptr ? n.model->GetDimmingCurve() : nullptr;
        if (curve != nullptr) {
            curve->reverse(c);
        }
        return std::max(c.red, std::max(c.green, c.blue));
    }
    if (inf->source == LayerSource::Machine) {
        return 255;
    }
    return inf->blockedCeilingPeriod == EffectPeriod && idx < inf->blockedCeiling.size() ? inf->blockedCeiling[idx] : 0;
}

void PixelBufferClass::CalcOutput(int EffectPeriod, const std::vector<bool>& validLayers, int saveLayer, bool saveToPixels ) {
    if (saveToPixels) {
        layers[saveLayer]->markWritten();
    } else {
        layers[saveLayer]->markNodesWritten();
    }
    if (saveLayer == 0) {
        // This blend rewrites every layer-0 node (or defers again), so the
        // previous frame's deferred colours are superseded, not needed.
        deferredState = 0;
        deferredColors = nullptr;
    } else if (!saveToPixels) {
        // Deferred layer-0 colours point into the backend's blend scratch,
        // which this blend overwrites: settle them into the nodes first.
        FlushDeferredNodeColors();
    }
    // A canvas pre-load of another layer often leaves that memory alone, and
    // the flush costs a pass over every node: a blend that does write it
    // flushes first.

    // layer calculation and map to output
    int countValid = 0;
    bool hasSparkles = false;
    for (int ii = (numLayers - 1); ii >= 0; --ii) {
        if (!validLayers[ii]) {
            continue;
        }
        ++countValid;
        
        if (!hasSparkles &&
            (layers[ii]->use_music_sparkle_count ||
             layers[ii]->sparkle_count > 0 ||
             layers[ii]->outputSparkleCount > 0)) {
            hasSparkles = true;
        }
    }

    if (hasSparkles && sparklesVector.size() < layers[0]->buffer.Nodes.size()) {
        // initialize the sparkle info
        size_t sz = sparklesVector.size();
        size_t nc = layers[0]->buffer.Nodes.size();
        sparklesVector.resize(nc);
        while (sz < nc) {
            // Deterministic per-node sparkle phase (was global rand(), which
            // made sparkle placement non-reproducible and mode-dependent).
            // hashModelStable is keyed ONLY on (model, node) - NOT the current
            // effect - so this lazy init gives the same phase no matter which
            // frame/effect first triggers it. That matters because the serial
            // main buffer and the frame-parallel clones initialize on different
            // frames; an effect-dependent seed (hashRandomStable) would diverge.
            sparklesVector[sz] = layers[0]->buffer.hashModelStable((uint32_t)sz) % 10000;
            sz++;
        }
        sparkles = &sparklesVector[0];
    }
    // XL_NO_GPU_BLEND=1 forces the ISPC layer-blend path (Metal effects still
    // run) — determinism diagnostic to isolate the GPU blend chain.
    static const bool noGpuBlend = (getenv("XL_NO_GPU_BLEND") != nullptr);
    // A layer holding the model's existing channel values (model blending)
    // can't share a pixel among a head's channels, so channel nodes blend in
    // channel terms: each layer's colour is turned into the channel's value
    // first and the result is written to the channel as is. Only the CPU
    // blend does that.
    const int dataLayer = channelDataLayer;
    channelDataLayer = -1;
    channelBlendLayer = (!saveToPixels && dataLayer >= 0 && (size_t)dataLayer < validLayers.size() && validLayers[dataLayer] &&
                         !layers[saveLayer]->buffer.channelNodeIndices.empty())
                            ? dataLayer
                            : -1;
    // A layer of raw channel values among layers of colours: the nodes any of
    // them makes a channel of blend in channel terms too.
    channelMixed = false;
    channelRawLayer.assign(layers.size(), false);
    if (!saveToPixels) {
        for (size_t l = 0; l < validLayers.size() && l < layers.size(); ++l) {
            if (validLayers[l] && (int)l != dataLayer && layers[l]->bufferType == Model::SFX_CHANNELS_BUFFER_STYLE) {
                channelRawLayer[l] = true;
                channelMixed = true;
            }
        }
    }
    if (channelMixed) {
        const size_t count = layers[saveLayer]->buffer.Nodes.size();
        std::vector<bool> isChannel(count, false);
        for (size_t l = 0; l < validLayers.size() && l < layers.size(); ++l) {
            if (!validLayers[l] || (int)l == dataLayer) {
                continue;
            }
            const auto& lb = layers[l]->buffer;
            for (const uint32_t x : lb.channelNodeIndices) {
                if (x < count) {
                    isChannel[x] = true;
                }
            }
            // A raw layer's nodes are channels whatever their class, where
            // they belong to a model that has heads.
            const Model* asked = nullptr;
            bool heads = false;
            for (size_t x = 0; channelRawLayer[l] && x < count && x < lb.Nodes.size(); ++x) {
                const Model* m = lb.Nodes[x]->model;
                if (m != asked) {
                    asked = m;
                    heads = m != nullptr && m->GetSfxHeadCount() > 0;
                }
                isChannel[x] = isChannel[x] || heads;
            }
        }
        channelMixedIdx.clear();
        for (size_t x = 0; x < count; ++x) {
            if (isChannel[x]) {
                channelMixedIdx.push_back((uint32_t)x);
            }
        }
    }
    // A layer set to drive only the output or only the lights leaves the
    // other channels of channel nodes to the layers below; the CPU blend
    // does that.
    channelFilter = false;
    undrivenNodes.clear();
    if (!layers[saveLayer]->buffer.channelNodeIndices.empty()) {
        bool drivesOutput = false;
        bool drivesLights = false;
        for (size_t l = 0; l < validLayers.size() && l < layers.size(); ++l) {
            if (!validLayers[l]) {
                continue;
            }
            const int filter = (int)l == dataLayer ? 0 : layers[l]->dmxChannels;
            channelFilter = channelFilter || filter != 0;
            drivesOutput = drivesOutput || filter != 2;
            drivesLights = drivesLights || filter != 1;
        }
        if (channelFilter && saveLayer == 0 && !saveToPixels && drivesOutput != drivesLights) {
            const auto& nodes = layers[0]->buffer.Nodes;
            for (const uint32_t x : layers[0]->buffer.channelNodeIndices) {
                if (static_cast<const DmxChannelNode*>(nodes[x].get())->IsLight() != drivesLights) {
                    undrivenNodes.push_back(x);
                }
            }
        }
    }
    // Pixel effects may not raise some channels of a fire machine; only the CPU
    // blend knows which layer a value came from.
    blockedBlend = BlockedBlend::Off;
    const bool blockedNodes = hasBlockedChannels && SetUpBlockedBlend(EffectPeriod, validLayers, saveLayer, saveToPixels, dataLayer);
    if (noGpuBlend || BlendsChannelValues() || channelFilter || blockedNodes || !GPURenderUtils::BlendLayers(this, EffectPeriod, validLayers, saveLayer, saveToPixels)) {
        for (int ii = (numLayers - 1); ii >= 0; --ii) {
            if (!validLayers[ii]) {
                continue;
            }
            GPURenderUtils::waitForRenderCompletion(&layers[ii]->buffer);
        }
        FlushDeferredNodeColors(); // they may point into blendDataBuffer
        ISPCComputeUtilities::INSTANCE.blendLayers(this, EffectPeriod, validLayers, saveLayer, saveToPixels);
    }
    channelBlendLayer = -1;
    channelFilter = false;
    channelMixed = false;
    blockedBlend = BlockedBlend::Off;
}

static int DecodeType(const std::string& type) {
    if (type == "Wipe") {
        return 1;
    } else if (type == "Clock") {
        return 2;
    } else if (type == "From Middle") {
        return 3;
    } else if (type == "Square Explode") {
        return 4;
    } else if (type == "Circle Explode") {
        return 5;
    } else if (type == "Blinds") {
        return 6;
    } else if (type == "Blend") {
        return 7;
    } else if (type == "Slide Checks") {
        return 8;
    } else if (type == "Slide Bars") {
        return 9;
    }

    return 0;
}
void PixelBufferClass::LayerInfo::clear() {
    markWritten();
    clearOnBuild = true;
    buffer.Clear();
    if (modelBuffers) {
        for (auto it = modelBuffers->begin(); it != modelBuffers->end(); ++it) {
            (*it)->Clear();
        }
    }
}

void PixelBufferClass::LayerInfo::createFromMiddleMask(bool out) {
    bool reverse = inTransitionReverse;
    float factor = inMaskFactor;
    int adjust = inTransitionAdjust;

    if (out) {
        reverse = outTransitionReverse;
        factor = outMaskFactor;
        adjust = outTransitionAdjust;
        if (OutTransitionAdjustValueCurve.IsActive())
            adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    } else {
        if (InTransitionAdjustValueCurve.IsActive())
            adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    }
    uint8_t m1 = 255;
    uint8_t m2 = 0;

    if (reverse) {
        factor = 1.0 - factor;
        m1 = 0;
        m2 = 255;
    }

    double w_2 = 0.5 * (float)buffer.BufferWi;
    double h_2 = 0.5 * (float)buffer.BufferHt;
    Vec2D p1(w_2, 0.0f);
    Vec2D p2(w_2, 500.0f); //  something sufficiently large so the rotations will work better

    double angle = interpolate(0.01 * adjust, 0.0, -M_PI_2, 1.0, M_PI_2, LinearInterpolater());
    p1 = p1.RotateAbout(angle, Vec2D(w_2, h_2));
    p2 = p2.RotateAbout(angle, Vec2D(w_2, h_2));

    double p1_p2_len = p2.Dist(p1);
    double y2_less_y1 = p2.y - p1.y;
    double x2_less_x1 = p2.x - p1.x;
    double offset = p2.x * p1.y - p2.y * p1.x;

    // find the distance from the line to the four corners and use the max for timing
    double distBR = std::abs(y2_less_y1 * (buffer.BufferWi - 1) - x2_less_x1 * 0 + offset) / p1_p2_len;
    double distUR = std::abs(y2_less_y1 * (buffer.BufferWi - 1) - x2_less_x1 * (buffer.BufferHt - 1) + offset) / p1_p2_len;
    double distBL = std::abs(y2_less_y1 * 0 - x2_less_x1 * 0 + offset) / p1_p2_len;
    double distUL = std::abs(y2_less_y1 * 0 - x2_less_x1 * (buffer.BufferHt - 1) + offset) / p1_p2_len;
    double len = std::max(std::max(distBR, distBL), std::max(distUR, distUL));
    double step = len * factor;

    for (int x = 0; x < BufferWi; ++x) {
        for (int y = 0; y < BufferHt; ++y) {
            double dist = std::abs(y2_less_y1 * x - x2_less_x1 * y + offset) / p1_p2_len;
            uint8_t c = (dist > step) ? m1 : m2;
            mask[x * BufferHt + y] = c;
        }
    }
}

void PixelBufferClass::LayerInfo::createCircleExplodeMask(bool out) {
    // distance from centre
    // sqrt((x - buffer.BufferWi / 2) ^ 2 + (y - buffer.BufferHt / 2) ^ 2);
    float maxradius = sqrt(((buffer.BufferWi / 2) * (buffer.BufferWi / 2)) + ((buffer.BufferHt / 2) * (buffer.BufferHt / 2)));

    bool reverse = inTransitionReverse;
    float factor = inMaskFactor;
    if (out) {
        reverse = !outTransitionReverse;
        factor = outMaskFactor;
    }

    uint8_t m1 = 255;
    uint8_t m2 = 0;

    if (reverse) {
        factor = 1.0 - factor;
        m1 = 0;
        m2 = 255;
    }

    float rad = maxradius * factor;

    for (int x = 0; x < BufferWi; x++) {
        for (int y = 0; y < BufferHt; y++) {
            float radius = sqrt((x - (BufferWi / 2)) * (x - (BufferWi / 2)) + (y - (BufferHt / 2)) * (y - (BufferHt / 2)));
            mask[x * BufferHt + y] = radius < rad ? m2 : m1;
        }
    }
}
void PixelBufferClass::LayerInfo::createSquareExplodeMask(bool out) {
    bool reverse = inTransitionReverse;
    float factor = inMaskFactor;
    if (out) {
        reverse = !outTransitionReverse;
        factor = outMaskFactor;
    }

    uint8_t m1 = 255;
    uint8_t m2 = 0;

    if (reverse) {
        factor = 1.0 - factor;
        m1 = 0;
        m2 = 255;
    }

    float xstep = ((float)BufferWi / 2.0) * (float)factor;
    float ystep = ((float)BufferHt / 2.0) * (float)factor;

    int x1 = BufferWi / 2 - xstep;
    int x2 = BufferWi / 2 + xstep;
    int y1 = BufferHt / 2 - ystep;
    int y2 = BufferHt / 2 + ystep;
    for (int x = 0; x < BufferWi; x++) {
        for (int y = 0; y < BufferHt; y++) {
            uint8_t c;
            if (x < x1 || x > x2 || y < y1 || y > y2) {
                c = m1;
            } else {
                c = m2;
            }
            mask[x * BufferHt + y] = c;
        }
    }
}

static bool isLeft(const xlPoint& a, const xlPoint& b, const xlPoint& test) {
    return ((b.x - a.x) * (test.y - a.y) - (b.y - a.y) * (test.x - a.x)) > 0;
}

void PixelBufferClass::LayerInfo::createWipeMask(bool out) {
    int adjust = inTransitionAdjust;
    float factor = inMaskFactor;
    if (InTransitionAdjustValueCurve.IsActive())
        adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    bool reverse = inTransitionReverse;
    if (out) {
        adjust = outTransitionAdjust;
        if (OutTransitionAdjustValueCurve.IsActive())
            adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
        reverse = outTransitionReverse;
        factor = outMaskFactor;
    }

    if (reverse) {
        adjust += 50;
        if (adjust >= 100) {
            adjust -= 100;
        }
    }

    float angle = 2.0 * M_PI * (float)adjust / 100.0;

    float slope = tan(angle);

    uint8_t m1 = 255;
    uint8_t m2 = 0;

    float curx = std::round(factor * ((float)BufferWi - 1.0));
    float cury = std::round(factor * ((float)BufferHt - 1.0));

    if (angle >= 0 && angle < M_PI_2) {
        curx = BufferWi - curx - 1;
        std::swap(m1, m2);
    } else if (angle >= M_PI_2 && angle < M_PI) {
        curx = BufferWi - curx - 1;
        cury = BufferHt - cury - 1;
    } else if (angle >= M_PI && angle < (M_PI + M_PI_2)) {
        cury = BufferHt - cury - 1;
    } else {
        std::swap(m1, m2);
    }
    float endx = curx == -1 ? -5 : -1;
    float endy = slope * (endx - curx) + cury;
    if (slope > 999) {
        // nearly vertical
        endx = curx;
        endy = cury - 10;
    } else if (slope < -999) {
        // nearly vertical
        endx = curx;
        endy = cury + 10;
    }
    xlPoint start(curx, cury);
    xlPoint end(endx, endy);

    // start bottom left 0, 0
    // y = slope * x + y'
    for (int x = 0; x < BufferWi; x++) {
        for (int y = 0; y < BufferHt; y++) {
            mask[x * BufferHt + y] = isLeft(start, end, xlPoint(x, y)) ? m1 : m2;
        }
    }
}

void PixelBufferClass::LayerInfo::createClockMask(bool out) {
    bool reverse = inTransitionReverse;
    float factor = inMaskFactor;
    int adjust = inTransitionAdjust;
    if (InTransitionAdjustValueCurve.IsActive())
        adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    uint8_t m1 = 255;
    uint8_t m2 = 0;
    if (out) {
        reverse = outTransitionReverse;
        factor = outMaskFactor;
        adjust = outTransitionAdjust;
        if (OutTransitionAdjustValueCurve.IsActive())
            adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    }

    float startradians = 2.0 * M_PI * (float)adjust / 100.0;
    float currentradians = 2.0 * M_PI * factor;
    if (reverse) {
        float tmp = startradians;
        startradians = startradians - currentradians;
        currentradians = tmp;
        if (startradians < 0) {
            startradians += 2.0f * (float)M_PI;
            currentradians += 2.0f * (float)M_PI;
        }
    } else {
        currentradians = startradians + currentradians;
    }

    for (int x = 0; x < BufferWi; x++) {
        for (int y = 0; y < BufferHt; y++) {
            float radianspixel;
            if (x - BufferWi / 2 == 0 && y - BufferHt / 2 == 0) {
                radianspixel = 0.0;
            } else {
                radianspixel = atan2(x - BufferWi / 2,
                                     y - BufferHt / 2);
            }
            if (radianspixel < 0) {
                radianspixel += 2.0f * (float)M_PI;
            }
            if (currentradians > 2.0f * (float)M_PI && radianspixel < startradians) {
                radianspixel += 2.0f * (float)M_PI;
            }

            bool s_lt_p = radianspixel > startradians;
            bool c_gt_p = radianspixel < currentradians;
            mask[x * BufferHt + y] = (s_lt_p && c_gt_p) ? m2 : m1;
        }
    }
}

void PixelBufferClass::LayerInfo::createBlindsMask(bool out) {
    bool reverse = inTransitionReverse;
    float factor = inMaskFactor;
    int adjust = inTransitionAdjust;
    if (InTransitionAdjustValueCurve.IsActive())
        adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    uint8_t m1 = 255;
    uint8_t m2 = 0;
    if (out) {
        reverse = outTransitionReverse;
        factor = outMaskFactor;
        adjust = outTransitionAdjust;
        if (OutTransitionAdjustValueCurve.IsActive())
            adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    }
    if (adjust == 0) {
        adjust = 1;
    }
    adjust = (buffer.BufferWi / 2) * adjust / 100;
    if (adjust == 0) {
        adjust = 1;
    }

    int per = buffer.BufferWi / adjust;
    if (per < 1) {
        per = 1;
    }
    int blinds = buffer.BufferWi / per;
    while (blinds * per < buffer.BufferWi) {
        blinds++;
    }
    int step = std::round(((float)per) * factor);
    int x = 0;
    while (x < BufferWi) {
        for (int z = 0; z < per && x < BufferWi; z++, x++) {
            int c = z < step ? m2 : m1;
            if (reverse) {
                c = (per - z - 1) < step ? m2 : m1;
            }
            for (int y = 0; y < BufferHt; y++) {
                mask[x * BufferHt + y] = c;
            }
        }
    }
}

void PixelBufferClass::LayerInfo::createBlendMask(bool out) {
    // bool reverse = inTransitionReverse;
    float factor = inMaskFactor;
    int adjust = inTransitionAdjust;
    if (InTransitionAdjustValueCurve.IsActive())
        adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    uint8_t m1 = 255;
    uint8_t m2 = 0;
    if (out) {
        // reverse = outTransitionReverse;
        factor = outMaskFactor;
        adjust = outTransitionAdjust;
        if (OutTransitionAdjustValueCurve.IsActive())
            adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    }

    std::minstd_rand rng(1234);

    int pixels = BufferWi * BufferHt;
    adjust = 10 * adjust / 100;
    if (adjust == 0) {
        adjust = 1;
    }
    int actualpixels = pixels / (adjust * adjust);
    if (actualpixels == 0)
        actualpixels = 1;
    float step = ((float)pixels / (adjust * adjust)) * factor;

    int xpixels = BufferWi / adjust;
    while (xpixels * adjust < BufferWi) {
        xpixels++;
    }
    int ypixels = BufferHt / adjust;
    while (ypixels * adjust < BufferHt) {
        ypixels++;
    }

    // set all the background first
    for (int x = 0; x < BufferWi; x++) {
        for (int y = 0; y < BufferHt; y++) {
            mask[x * BufferHt + y] = m1;
        }
    }

    for (int i = 0; i < step; i++) {
        int jy = rng() % actualpixels;
        int jx = rng() % actualpixels;

        int x = (jx % xpixels) * adjust;
        int y = (jy % ypixels) * adjust;
        if (mask[x * BufferHt + y] == m2) {
            // check if there is anything left to mask
            bool undone = false;
            for (int tx = 0; tx < std::min(xpixels, actualpixels) && undone == false; ++tx) {
                for (int ty = 0; ty < std::min(ypixels, actualpixels) && undone == false; ++ty) {
                    if (mask[tx * adjust * BufferHt + ty * adjust] == m1) {
                        undone = true;
                    }
                }
            }

            if (undone) {
                i--;
            } else {
                break;
            }
        } else {
            for (int k = 0; k < adjust; ++k) {
                if ((x + k) < BufferWi) {
                    for (int l = 0; l < adjust; l++) {
                        if ((y + l) < BufferHt) {
                            mask[(x + k) * BufferHt + y + l] = m2;
                        }
                    }
                }
            }
        }
    }
}

void PixelBufferClass::LayerInfo::createSlideChecksMask(bool out) {
    bool reverse = inTransitionReverse;
    float factor = inMaskFactor;
    int adjust = inTransitionAdjust;
    if (InTransitionAdjustValueCurve.IsActive())
        adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    uint8_t m1 = 255;
    uint8_t m2 = 0;
    if (out) {
        reverse = outTransitionReverse;
        factor = outMaskFactor;
        adjust = outTransitionAdjust;
        if (OutTransitionAdjustValueCurve.IsActive())
            adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    }

    if (adjust < 2) {
        adjust = 2;
    }
    adjust = (std::max(buffer.BufferWi / 2, buffer.BufferHt / 2)) * adjust / 100;
    if (adjust < 2) {
        adjust = 2;
    }
    int xper = buffer.BufferWi * 2 / adjust;
    if (xper < 1) {
        xper = 1;
    }
    int yper = buffer.BufferHt / adjust;
    if (yper < 1) {
        yper = 1;
    }
    float step = (((float)xper * 2.0) * factor);
    for (int x = 0; x < BufferWi; x++) {
        int xb = x / xper;
        int xp = (x - xb * xper) % xper;
        int xpos = x;
        if (reverse) {
            xpos = BufferWi - x - 1;
        }
        for (int y = 0; y < BufferHt; y++) {
            int yb = y / yper;
            if (yb % 2) {
                if (xp >= (xper / 2)) {
                    int xp2 = xp - xper / 2;
                    mask[xpos * BufferHt + y] = xp2 < step ? m2 : m1;
                } else {
                    int step2 = step - (xper / 2);
                    mask[xpos * BufferHt + y] = xp < step2 ? m2 : m1;
                }
            } else {
                mask[xpos * BufferHt + y] = xp < step ? m2 : m1;
            }
        }
    }
}
void PixelBufferClass::LayerInfo::createSlideBarsMask(bool out) {
    // bool reverse = inTransitionReverse;
    float factor = inMaskFactor;
    int adjust = inTransitionAdjust;
    if (InTransitionAdjustValueCurve.IsActive())
        adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    uint8_t m1 = 255;
    uint8_t m2 = 0;
    if (out) {
        // reverse = outTransitionReverse;
        factor = outMaskFactor;
        adjust = outTransitionAdjust;
        if (OutTransitionAdjustValueCurve.IsActive())
            adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(factor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
    }

    if (adjust == 0) {
        adjust = 1;
    }
    adjust = (BufferHt / 2) * adjust / 100;
    if (adjust == 0) {
        adjust = 1;
    }

    int per = BufferHt / adjust;
    if (per < 1) {
        per = 1;
    }
    int blinds = BufferHt / per;
    while (blinds * per < BufferHt) {
        blinds++;
    }

    float step = (float)BufferWi * factor;
    for (int y = 0; y < BufferHt; y++) {
        int blind = y / per;
        for (int x = 0; x < BufferWi; x++) {
            int xpos = x;
            if ((blind % 2 == 1) == out) {
                xpos = BufferWi - x - 1;
            }
            mask[xpos * BufferHt + y] = x <= step ? m2 : m1;
        }
    }
}

namespace {
    const std::vector<std::string> transitionNames = {
        STR_FOLD, STR_DISSOLVE, STR_CIRCULAR_SWIRL, STR_BOW_TIE, STR_ZOOM, STR_DOORWAY, STR_BLOBS, STR_PINWHEEL, STR_STAR, STR_SWAP, STR_SHATTER, STR_CIRCLES
    };
    bool nonMaskTransition(const std::string& transitionType) {
        return std::find(transitionNames.cbegin(), transitionNames.cend(), transitionType) != transitionNames.cend();
    }
}

void PixelBufferClass::LayerInfo::blurMaskToAlpha(int blurAmount) {
    if (blurAmount <= 0 || maskSize == 0) return;

    GPURenderUtils::waitForRenderCompletion(&buffer);

    int w = BufferWi;
    int h = BufferHt;
    int radius = blurAmount;

    // Convert the binary 0/255 mask to float (mask[x * h + y])
    std::vector<float> maskFloat(w * h);
    std::vector<float> tmp(w * h);
    for (int x = 0; x < w; x++) {
        for (int y = 0; y < h; y++) {
            maskFloat[x * h + y] = mask[x * h + y] / 255.0f;
        }
    }

    // Horizontal box blur pass
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            float sum = 0.0f;
            int count = 0;
            for (int dx = -radius; dx <= radius; dx++) {
                int nx = x + dx;
                if (nx >= 0 && nx < w) {
                    sum += maskFloat[nx * h + y];
                    count++;
                }
            }
            tmp[x * h + y] = count > 0 ? sum / count : 0.0f;
        }
    }

    // Vertical box blur pass
    for (int x = 0; x < w; x++) {
        for (int y = 0; y < h; y++) {
            float sum = 0.0f;
            int count = 0;
            for (int dy = -radius; dy <= radius; dy++) {
                int ny = y + dy;
                if (ny >= 0 && ny < h) {
                    sum += tmp[x * h + ny];
                    count++;
                }
            }
            maskFloat[x * h + y] = count > 0 ? sum / count : 0.0f;
        }
    }

    // Bake the blurred mask into pixel alpha (0=visible, 1=hidden).
    // Pixels near the wipe boundary get partial alpha, creating a soft edge.
    // Keep the binary mask for fully-hidden pixels so non-alpha-aware blend
    // modes still treat them as masked.
    constexpr float kFullyHiddenEps = 1e-6f;
    for (int x = 0; x < w; x++) {
        for (int y = 0; y < h; y++) {
            float alphaFactor = 1.0f - maskFloat[x * h + y];
            xlColor c;
            buffer.GetPixel(x, y, c);
            c.alpha = static_cast<uint8_t>(c.alpha * alphaFactor);
            buffer.SetPixel(x, y, c);

            mask[x * h + y] = (alphaFactor <= kFullyHiddenEps) ? 255 : 0;
        }
    }
}

void PixelBufferClass::LayerInfo::renderTransitions(bool isFirstFrame, RenderBuffer* prevRB) {
    bool hasMask = false;
    if (inMaskFactor < 1.0 || outMaskFactor < 1.0) {
        maskSize = BufferHt * BufferWi;
        if (maskSize > maskMaxSize) {
            maskMaxSize = maskSize;
            maskVector.resize(maskMaxSize);
            mask = &maskVector[0];
        }
        memset(mask, 0, maskSize);
    }
    if (inMaskFactor < 1.0) {
        if (nonMaskTransition(inTransitionType)) {
            GPURenderUtils::waitForRenderCompletion(&buffer);

            ColorBuffer cb(buffer.pixels, buffer.pixelVector.size(), buffer.BufferWi, buffer.BufferHt);

            if (inTransitionType == STR_FOLD) {
                GPURenderUtils::waitForRenderCompletion(prevRB);
                foldIn(buffer, cb, prevRB, inMaskFactor, inTransitionReverse);
            } else if (inTransitionType == STR_DISSOLVE) {
                dissolveIn(buffer, cb, inMaskFactor);
            } else if (inTransitionType == STR_CIRCULAR_SWIRL) {
                Vec2D xy(0.5, 0.5);
                double speed = interpolate(0.2, 0.0, 1.0, 40.0, 9.0, LinearInterpolater());
                circularSwirl(buffer, cb, xy, speed, 1.f - inMaskFactor);
            } else if (inTransitionType == STR_BOW_TIE) {
                int adjust = inTransitionAdjust;
                if (InTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(inMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                bowTie(buffer, cb, prevRB, inMaskFactor, adjust, inTransitionReverse);
            } else if (inTransitionType == STR_ZOOM) {
                zoomTransition(buffer, cb, inMaskFactor);
            } else if (inTransitionType == STR_DOORWAY) {
                GPURenderUtils::waitForRenderCompletion(prevRB);
                doorway(buffer, cb, prevRB, inMaskFactor);
            } else if (inTransitionType == STR_BLOBS) {
                int adjust = inTransitionAdjust;
                if (InTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(inMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                blobs(buffer, cb, prevRB, inMaskFactor, adjust, inTransitionBlur);
            } else if (inTransitionType == STR_PINWHEEL) {
                int adjust = inTransitionAdjust;
                if (InTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(inMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                pinwheelTransition(buffer, cb, prevRB, 1. - inMaskFactor, adjust);
            } else if (inTransitionType == STR_STAR) {
                int adjust = inTransitionAdjust;
                if (InTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(inMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                starTransition(buffer, cb, prevRB, inMaskFactor, adjust, inTransitionReverse);
            } else if (inTransitionType == STR_SWAP) {
                GPURenderUtils::waitForRenderCompletion(prevRB);
                swapTransition(buffer, cb, prevRB, inMaskFactor);
            } else if (inTransitionType == STR_SHATTER) {
                GPURenderUtils::waitForRenderCompletion(prevRB);
                shatterTransition(buffer, cb, prevRB, 1.f - inMaskFactor);
            } else if (inTransitionType == STR_CIRCLES) {
                int adjust = inTransitionAdjust;
                if (InTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(InTransitionAdjustValueCurve.GetOutputValueAt(inMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                circlesTransition(buffer, cb, prevRB, 1.f - inMaskFactor, adjust);
            }
        } else {
            calculateMask(inTransitionType, false, isFirstFrame);
            if (inTransitionBlur > 0) {
                blurMaskToAlpha(inTransitionBlur);
            }
        }
        hasMask = true;
    }
    if (outMaskFactor < 1.0) {
        if (nonMaskTransition(outTransitionType)) {
            GPURenderUtils::waitForRenderCompletion(&buffer);

            ColorBuffer cb(buffer.pixels, buffer.pixelVector.size(), buffer.BufferWi, buffer.BufferHt);
            if (outTransitionType == STR_FOLD) {
                GPURenderUtils::waitForRenderCompletion(prevRB);
                foldOut(buffer, cb, prevRB, outMaskFactor, outTransitionReverse);
            } else if (outTransitionType == STR_DISSOLVE) {
                dissolveOut(buffer, cb, 1.f - outMaskFactor);
            } else if (outTransitionType == STR_CIRCULAR_SWIRL) {
                Vec2D xy(0.5, 0.5);
                double speed = interpolate(0.2, 0.0, 1.0, 40.0, 9.0, LinearInterpolater());
                circularSwirl(buffer, cb, xy, speed, 1.f - outMaskFactor);
            } else if (outTransitionType == STR_BOW_TIE) {
                int adjust = outTransitionAdjust;
                if (OutTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(outMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                bowTie(buffer, cb, prevRB, outMaskFactor, adjust, outTransitionReverse);
            } else if (outTransitionType == STR_ZOOM) {
                zoomTransition(buffer, cb, outMaskFactor);
            } else if (outTransitionType == STR_DOORWAY) {
                GPURenderUtils::waitForRenderCompletion(prevRB);
                doorway(buffer, cb, prevRB, outMaskFactor);
            } else if (outTransitionType == STR_BLOBS) {
                int adjust = outTransitionAdjust;
                if (OutTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(outMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                blobs(buffer, cb, prevRB, outMaskFactor, adjust, outTransitionBlur);
            } else if (outTransitionType == STR_PINWHEEL) {
                int adjust = outTransitionAdjust;
                if (OutTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(outMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                pinwheelTransition(buffer, cb, prevRB, 1. - outMaskFactor, adjust);
            } else if (outTransitionType == STR_STAR) {
                int adjust = outTransitionAdjust;
                if (OutTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(outMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                starTransition(buffer, cb, prevRB, outMaskFactor, adjust, outTransitionReverse);
            } else if (outTransitionType == STR_SWAP) {
                GPURenderUtils::waitForRenderCompletion(prevRB);
                swapTransition(buffer, cb, prevRB, outMaskFactor);
            } else if (outTransitionType == STR_SHATTER) {
                GPURenderUtils::waitForRenderCompletion(prevRB);
                shatterTransition(buffer, cb, prevRB, 1.f - outMaskFactor);
            } else if (outTransitionType == STR_CIRCLES) {
                int adjust = outTransitionAdjust;
                if (OutTransitionAdjustValueCurve.IsActive())
                    adjust = static_cast<int>(OutTransitionAdjustValueCurve.GetOutputValueAt(outMaskFactor, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()));
                GPURenderUtils::waitForRenderCompletion(prevRB);
                circlesTransition(buffer, cb, prevRB, 1.f - outMaskFactor, adjust);
            }
        } else {
            calculateMask(outTransitionType, true, isFirstFrame);
            if (outTransitionBlur > 0) {
                blurMaskToAlpha(outTransitionBlur);
            }
        }
        hasMask = true;
    }
    if (!hasMask) {
        maskSize = 0;
    }
}

void PixelBufferClass::LayerInfo::calculateMask(const std::string& type, bool mode, bool isFirstFrame) {
    
    switch (DecodeType(type)) {
    case 1:
        createWipeMask(mode);
        break;
    case 2:
        createClockMask(mode);
        break;
    case 3:
        createFromMiddleMask(mode);
        break;
    case 4:
        createSquareExplodeMask(mode);
        break;
    case 5:
        createCircleExplodeMask(mode);
        break;
    case 6:
        createBlindsMask(mode);
        break;
    case 7:
        createBlendMask(mode);
        break;
    case 8:
        createSlideChecksMask(mode);
        break;
    case 9:
        createSlideBarsMask(mode);
        break;
    default:
        if (isFirstFrame) {
            spdlog::warn("Unrecognised transition type '{}'.", (const char*)type.c_str());
        }
        break;
    }
}

void PixelBufferClass::LayerInfo::calculateColorAdjust(int EffectPeriod, ColorAdjust& adjust) {
    int effStartPer;
    float offset = EffectProgress(buffer, EffectPeriod, effStartPer);

    if (HueAdjustValueCurve.IsActive()) {
        adjust.hueAdjust = HueAdjustValueCurve.GetOutputValueAt(offset, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()) / 100.0;
    } else {
        adjust.hueAdjust = (float)hueadjust / 100.0;
    }
    if (SaturationAdjustValueCurve.IsActive()) {
        adjust.saturationAdjust = SaturationAdjustValueCurve.GetOutputValueAt(offset, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()) / 100.0;
    } else {
        adjust.saturationAdjust = (float)saturationadjust / 100.0;
    }
    if (ValueAdjustValueCurve.IsActive()) {
        adjust.valueAdjust = ValueAdjustValueCurve.GetOutputValueAt(offset, buffer.GetStartTimeMS(), buffer.GetEndTimeMS()) / 100.0;
    } else {
        adjust.valueAdjust = (float)valueadjust / 100.0;
    }

    // adjust for HSV adjustments
    adjust.needsHSVAdjust = (adjust.hueAdjust != 0 || adjust.saturationAdjust != 0 || adjust.valueAdjust != 0);

    if (BrightnessValueCurve.IsActive()) {
        adjust.brightnessAdjust = (int)BrightnessValueCurve.GetOutputValueAt(offset, buffer.GetStartTimeMS(), buffer.GetEndTimeMS());
    } else {
        adjust.brightnessAdjust = brightness;
    }
}

void PixelBufferClass::LayerInfo::calculateNodeOutputParams(int EffectPeriod) {
    int effStartPer;
    float offset = EffectProgress(buffer, EffectPeriod, effStartPer);

    ColorAdjust adjust;
    calculateColorAdjust(EffectPeriod, adjust);
    outputHueAdjust = adjust.hueAdjust;
    outputSaturationAdjust = adjust.saturationAdjust;
    outputValueAdjust = adjust.valueAdjust;
    needsHSVAdjust = adjust.needsHSVAdjust;
    outputBrightnessAdjust = adjust.brightnessAdjust;

    outputSparkleCount = sparkle_count;
    if (SparklesValueCurve.IsActive()) {
        outputSparkleCount = (int)SparklesValueCurve.GetOutputValueAt(offset, buffer.GetStartTimeMS(), buffer.GetEndTimeMS());
    }
    if (use_music_sparkle_count) {
        outputSparkleCount = (int)(music_sparkle_count_factor * (float)outputSparkleCount);
    }

    outputEffectMixThreshold = effectMixThreshold;
    if (effectMixVaries) {
        // vary mix threshold gradually during effect interval -DJ
        outputEffectMixThreshold = buffer.GetEffectTimeIntervalPosition();
    }
    if (outputEffectMixThreshold < 0) {
        outputEffectMixThreshold = 0;
    }
}

bool PixelBufferClass::LayerInfo::isMasked(int x, int y) {
    int idx = x * BufferHt + y;
    if ((size_t)idx < maskSize) {
        return mask[idx] > 0;
    }
    return false;
}

int PixelBufferClass::GetLayerCount() const {
    return layers.size();
}

uint64_t PixelBufferClass::GetLayerMemoryBytes(int layer) const {
    const LayerInfo* l = layers[layer];
    if (l == nullptr) {
        return 0;
    }
    uint64_t b = l->buffer.GetApproxMemoryBytes();
    for (const auto& m : l->shallowModelBuffers) {
        b += m->GetApproxMemoryBytes();
    }
    for (const auto& m : l->deepModelBuffers) {
        b += m->GetApproxMemoryBytes();
    }
    return b;
}

uint64_t PixelBufferClass::GetApproxMemoryBytes() const {
    uint64_t b = 0;
    for (int l = 0; l < (int)layers.size(); ++l) {
        b += GetLayerMemoryBytes(l);
    }
    b += (uint64_t)outMapSegs.capacity() * sizeof(OutMapSeg)
         + (uint64_t)outMapCurves.capacity() * sizeof(OutMapCurve)
         + (uint64_t)outMapSegInRange.capacity();
    return b;
}
