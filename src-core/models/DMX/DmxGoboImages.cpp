/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DmxGoboImages.h"

#include <algorithm>
#include <cctype>
#include <vector>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>

#include "../../utils/ExternalHooks.h"
#include "../../utils/FileUtils.h"
#include "../../utils/nanosvg_xl.h"
#include "../../utils/xlImage.h"
#include "../../render/RenderContext.h"

namespace DmxGoboImages {

static constexpr const char* kPrefix = "builtin:";
static constexpr float kPi = 3.14159265358979f;

const std::vector<std::string>& BuiltinNames()
{
    // new shapes go on the end: GDTF import hands them out in this order
    static const std::vector<std::string> names = { "Open", "Dots", "Star", "Breakup", "Spiral", "Lines", "Triangle", "Ring", "Flower", "Bubbles",
                                                    "Vortex", "Rays", "Tunnel", "Cross", "Trefoil", "Water", "Wave", "Flames", "Reducer" };
    return names;
}

std::string BuiltinKey(const std::string& name)
{
    return std::string(kPrefix) + name;
}

std::string BuiltinName(const std::string& image)
{
    if (image.rfind(kPrefix, 0) != 0) {
        return "";
    }
    return image.substr(std::char_traits<char>::length(kPrefix));
}

bool IsOpen(const std::string& image)
{
    return image.empty() || BuiltinName(image) == "Open";
}

// Deterministic pseudo random in [0, 1) for the breakup and bubble layouts.
static float Hash01(int i)
{
    uint32_t v = (uint32_t)i * 2654435761U + 0x9e3779b9U;
    v ^= v >> 15;
    v *= 0x2c1b3c6dU;
    v ^= v >> 12;
    return (float)(v & 0xFFFFFF) / (float)0x1000000;
}

// Whether the point (x, y) in [-1, 1] lets light through.
static std::function<bool(float, float)> ShapeFor(const std::string& name)
{
    auto polar = [](float x, float y, float& r, float& a) {
        r = std::sqrt(x * x + y * y);
        a = std::atan2(y, x);
    };
    if (name == "Dots") {
        return [](float x, float y) {
            if (x * x + y * y < 0.17f * 0.17f) return true;
            for (int i = 0; i < 6; ++i) {
                float a = 2.0f * kPi * i / 6.0f;
                float dx = x - 0.6f * std::cos(a), dy = y - 0.6f * std::sin(a);
                if (dx * dx + dy * dy < 0.17f * 0.17f) return true;
            }
            return false;
        };
    }
    if (name == "Star") {
        return [polar](float x, float y) {
            float r, a;
            polar(x, y, r, a);
            // five points: radius swings between 0.38 and 0.95 every 72 degrees
            float seg = 2.0f * kPi / 5.0f;
            float t = std::fmod(a + kPi / 2.0f + 4.0f * kPi, seg) / seg; // 0..1 across a point
            float edge = 0.38f + (0.95f - 0.38f) * (1.0f - std::abs(2.0f * t - 1.0f));
            return r < edge;
        };
    }
    if (name == "Breakup") {
        return [](float x, float y) {
            for (int i = 0; i < 16; ++i) {
                float cx = Hash01(i * 3) * 1.6f - 0.8f;
                float cy = Hash01(i * 3 + 1) * 1.6f - 0.8f;
                float rr = 0.08f + Hash01(i * 3 + 2) * 0.16f;
                float dx = x - cx, dy = y - cy;
                if (dx * dx + dy * dy < rr * rr) return true;
            }
            return false;
        };
    }
    if (name == "Spiral") {
        return [polar](float x, float y) {
            float r, a;
            polar(x, y, r, a);
            float t = a / (2.0f * kPi) * 3.0f + r * 1.5f;
            return t - std::floor(t) < 0.42f;
        };
    }
    if (name == "Lines") {
        return [](float x, float) {
            float t = (x + 1.0f) * 2.5f;
            return std::abs(t - std::floor(t) - 0.5f) < 0.22f;
        };
    }
    if (name == "Triangle") {
        return [](float x, float y) {
            // equilateral triangle, circumradius 0.85, point up
            const float r = 0.85f;
            for (int i = 0; i < 3; ++i) {
                float a = kPi / 2.0f + 2.0f * kPi * i / 3.0f + kPi; // edge normal
                if (x * std::cos(a) + y * std::sin(a) > r * 0.5f) return false;
            }
            return true;
        };
    }
    if (name == "Ring") {
        return [](float x, float y) {
            float r = std::sqrt(x * x + y * y);
            return r > 0.55f && r < 0.85f;
        };
    }
    if (name == "Flower") {
        return [polar](float x, float y) {
            float r, a;
            polar(x, y, r, a);
            return r < 0.3f + 0.6f * std::abs(std::cos(3.0f * a));
        };
    }
    if (name == "Bubbles") {
        return [](float x, float y) {
            for (int i = 0; i < 12; ++i) {
                float cx = Hash01(i * 5 + 7) * 1.5f - 0.75f;
                float cy = Hash01(i * 5 + 8) * 1.5f - 0.75f;
                float rr = 0.1f + Hash01(i * 5 + 9) * 0.12f;
                float d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
                if (d < rr && d > rr * 0.6f) return true;
            }
            return false;
        };
    }
    if (name == "Vortex") {
        return [polar](float x, float y) {
            // six arms curling out from an open hub
            float r, a;
            polar(x, y, r, a);
            float t = (a + 2.4f * r) * 6.0f / (2.0f * kPi);
            return r < 0.12f || t - std::floor(t) < 0.36f;
        };
    }
    if (name == "Rays") {
        return [polar](float x, float y) {
            // a sun: a disc with twelve rays that taper outwards
            float r, a;
            polar(x, y, r, a);
            float t = a * 12.0f / (2.0f * kPi);
            return r < 0.22f || std::abs(t - std::floor(t) - 0.5f) < 0.2f * (1.25f - 0.6f * r);
        };
    }
    if (name == "Tunnel") {
        return [](float x, float y) {
            float t = std::sqrt(x * x + y * y) * 4.5f;
            return t - std::floor(t) < 0.45f;
        };
    }
    if (name == "Cross") {
        return [](float x, float y) {
            return (std::abs(x) < 0.17f && std::abs(y) < 0.82f) || (std::abs(y) < 0.17f && std::abs(x) < 0.82f);
        };
    }
    if (name == "Trefoil") {
        return [](float x, float y) {
            if (x * x + y * y < 0.15f * 0.15f) return true;
            for (int i = 0; i < 3; ++i) {
                float a = kPi / 2.0f + 2.0f * kPi * i / 3.0f;
                float dx = x - 0.45f * std::cos(a), dy = y - 0.45f * std::sin(a);
                if (dx * dx + dy * dy < 0.33f * 0.33f) return true;
            }
            return false;
        };
    }
    if (name == "Water") {
        return [](float x, float y) {
            // rippled glass: overlapping bent waves
            float v = std::sin(x * 7.0f + 1.3f * std::sin(y * 5.0f)) + std::sin(y * 8.0f + 1.2f * std::sin(x * 6.0f)) + std::sin((x + y) * 5.0f + 0.7f);
            return v > 0.35f;
        };
    }
    if (name == "Wave") {
        return [](float x, float y) {
            float t = (y + 0.14f * std::sin(x * 7.0f)) * 3.0f;
            return std::abs(t - std::floor(t) - 0.5f) < 0.22f;
        };
    }
    if (name == "Flames") {
        return [](float x, float y) {
            // tongues rising from the bottom, each its own height
            float k = (x + 1.0f) * 3.5f;
            int tongue = (int)std::floor(k);
            float height = 0.9f + 0.9f * Hash01(tongue + 40);
            float up = (y + 1.0f) / height;
            // each tongue licks sideways as it rises
            float across = k - tongue - 0.5f + 0.18f * up * std::sin(up * 5.0f + 6.0f * Hash01(tongue + 60));
            return up < 1.0f && std::abs(across) < 0.48f * std::pow(1.0f - up, 0.6f);
        };
    }
    if (name == "Reducer") {
        return [](float x, float y) {
            return x * x + y * y < 0.35f * 0.35f;
        };
    }
    return nullptr;
}

std::shared_ptr<xlImage> MakeBuiltin(const std::string& name)
{
    auto shape = ShapeFor(name);
    if (!shape) {
        return nullptr;
    }
    auto img = std::make_shared<xlImage>(BUILTIN_SIZE, BUILTIN_SIZE);
    const int ss = 3; // supersampling per axis for smooth edges
    for (int py = 0; py < BUILTIN_SIZE; ++py) {
        for (int px = 0; px < BUILTIN_SIZE; ++px) {
            int hit = 0;
            for (int sy = 0; sy < ss; ++sy) {
                for (int sx = 0; sx < ss; ++sx) {
                    float x = ((px + (sx + 0.5f) / ss) / BUILTIN_SIZE) * 2.0f - 1.0f;
                    float y = 1.0f - ((py + (sy + 0.5f) / ss) / BUILTIN_SIZE) * 2.0f;
                    // the gobo sits in a round aperture
                    if (x * x + y * y <= 1.0f && shape(x, y)) {
                        ++hit;
                    }
                }
            }
            img->SetRGBA(px, py, 255, 255, 255, (uint8_t)(hit * 255 / (ss * ss)));
        }
    }
    return img;
}

// An SVG drawn into a square, keeping its aspect and centred; outside the
// drawing is transparent (no light).
static std::shared_ptr<xlImage> RasterizeSvgFile(const std::string& path)
{
    NSVGimage* svg = nsvgParseFromFile(path.c_str(), "px", 96);
    if (svg == nullptr) {
        return nullptr;
    }
    if (svg->width <= 0 || svg->height <= 0) {
        nsvgDelete(svg);
        return nullptr;
    }
    constexpr int SIZE = 256;
    const float scale = (float)SIZE / std::max(svg->width, svg->height);
    const float tx = ((float)SIZE - svg->width * scale) / 2.0f;
    const float ty = ((float)SIZE - svg->height * scale) / 2.0f;
    auto img = std::make_shared<xlImage>(SIZE, SIZE);
    std::vector<uint8_t> buf((size_t)SIZE * SIZE * 4, 0);
    NSVGrasterizer* rast = nsvgCreateRasterizer();
    nsvgRasterize(rast, svg, tx, ty, scale, buf.data(), SIZE, SIZE, SIZE * 4);
    nsvgDeleteRasterizer(rast);
    nsvgDelete(svg);
    std::copy(buf.begin(), buf.end(), img->GetData());
    return img;
}

static std::shared_ptr<xlImage> LoadFileMask(const std::string& resolved)
{
    std::string ext = resolved.size() > 4 ? resolved.substr(resolved.size() - 4) : "";
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    std::shared_ptr<xlImage> img;
    if (ext == ".svg") {
        img = RasterizeSvgFile(resolved);
        if (img == nullptr) {
            return nullptr;
        }
    } else {
        img = std::make_shared<xlImage>();
        if (!img->LoadFromFile(resolved) || !img->IsOk()) {
            return nullptr;
        }
    }
    // brightness times alpha is how much light gets through
    uint8_t* d = img->GetData();
    const size_t n = (size_t)img->GetWidth() * img->GetHeight();
    for (size_t i = 0; i < n; ++i) {
        uint8_t* p = d + i * 4;
        int lum = (p[0] * 299 + p[1] * 587 + p[2] * 114) / 1000;
        p[3] = (uint8_t)(lum * p[3] / 255);
        p[0] = p[1] = p[2] = 255;
    }
    return img;
}

struct CacheEntry {
    std::shared_ptr<const xlImage> img;
    std::string showDir;
};
static std::mutex s_lock;
static std::map<std::string, CacheEntry> s_cache;

std::shared_ptr<const xlImage> Get(const std::string& image)
{
    if (IsOpen(image)) {
        return nullptr;
    }
    std::lock_guard<std::mutex> lock(s_lock);
    std::string builtin = BuiltinName(image);
    auto it = s_cache.find(image);
    if (!builtin.empty()) {
        if (it == s_cache.end()) {
            it = s_cache.emplace(image, CacheEntry{ MakeBuiltin(builtin) }).first;
        }
        return it->second.img;
    }
    // a relative path names a different file in another show
    if (it != s_cache.end() && it->second.showDir == FileUtils::GetFixFileShowDir()) {
        return it->second.img;
    }
    CacheEntry entry;
    std::string resolved = FileUtils::FixFile("", image);
    // FixFile adopts a show folder when none is set yet, so read it after
    entry.showDir = FileUtils::GetFixFileShowDir();
    if (!resolved.empty()) {
        ObtainAccessToURL(resolved);
        if (FileExists(resolved)) {
            entry.img = LoadFileMask(resolved);
        }
    }
    auto& slot = s_cache[image];
    slot = std::move(entry);
    return slot.img;
}

float SampleAlpha(const xlImage& image, float u, float v)
{
    if (!image.IsOk() || u < 0.0f || v < 0.0f || u >= 1.0f || v >= 1.0f) {
        return 0.0f;
    }
    int x = std::clamp((int)(u * image.GetWidth()), 0, image.GetWidth() - 1);
    int y = std::clamp((int)(v * image.GetHeight()), 0, image.GetHeight() - 1);
    return image.GetAlpha(x, y) / 255.0f;
}

std::string ImportFile(RenderContext& ctx, const std::string& file)
{
    if (file.empty() || !BuiltinName(file).empty() || !std::filesystem::path(file).is_absolute()) {
        return file;
    }
    ObtainAccessToURL(file);
    if (ctx.IsInShowOrMediaFolder(file) || !FileExists(file)) {
        return file;
    }
    return ctx.MoveToShowFolder(file, std::string(1, std::filesystem::path::preferred_separator) + "gobos");
}

void ClearCache()
{
    std::lock_guard<std::mutex> lock(s_lock);
    s_cache.clear();
}

} // namespace DmxGoboImages
