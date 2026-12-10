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
#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>

#include "../../utils/ExternalHooks.h"
#include "../../utils/FileUtils.h"
#include "../../utils/nanosvg_xl.h"
#include "../../utils/xlImage.h"

namespace DmxGoboImages {

static constexpr const char* kPrefix = "builtin:";
static constexpr float kPi = 3.14159265358979f;

const std::vector<std::string>& BuiltinNames()
{
    static const std::vector<std::string> names = { "Open", "Dots", "Star", "Breakup", "Spiral", "Lines", "Triangle", "Ring", "Flower", "Bubbles" };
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
    std::string resolved;
    std::filesystem::file_time_type modified;
    std::chrono::steady_clock::time_point checked;
};
static std::mutex s_lock;
static std::map<std::string, CacheEntry> s_cache;
static std::chrono::milliseconds s_recheck{ 2000 };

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
    // Files are looked at again every few seconds rather than every frame: a
    // re-import can rewrite the file and a cloud file may still be downloading.
    // A file already found is only stat'ed (no lookup, nothing downloaded); it
    // is looked up again when the show folder changes or the file goes.
    const auto now = std::chrono::steady_clock::now();
    const std::string showDir = FileUtils::GetFixFileShowDir();
    if (it != s_cache.end() && it->second.showDir == showDir) {
        CacheEntry& e = it->second;
        if (now - e.checked < s_recheck) {
            return e.img;
        }
        if (e.img) {
            e.checked = now;
            std::error_code ec;
            auto modified = std::filesystem::last_write_time(e.resolved, ec);
            if (!ec) {
                // a file caught half written keeps the old picture until it reads
                if (modified != e.modified) {
                    if (auto img = LoadFileMask(e.resolved)) {
                        e.img = img;
                        e.modified = modified;
                    }
                }
                return e.img;
            }
        }
    }
    CacheEntry entry;
    entry.checked = now;
    entry.resolved = FileUtils::FixFile("", image);
    // FixFile adopts a show folder when none is set yet, so read it after
    entry.showDir = FileUtils::GetFixFileShowDir();
    if (!entry.resolved.empty()) {
        ObtainAccessToURL(entry.resolved);
        if (FileExists(entry.resolved)) {
            std::error_code ec;
            entry.modified = std::filesystem::last_write_time(entry.resolved, ec);
            entry.img = LoadFileMask(entry.resolved);
        }
    }
    auto& slot = s_cache[image];
    slot = std::move(entry);
    return slot.img;
}

void SetRecheckInterval(std::chrono::milliseconds interval)
{
    std::lock_guard<std::mutex> lock(s_lock);
    s_recheck = interval;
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

void ClearCache()
{
    std::lock_guard<std::mutex> lock(s_lock);
    s_cache.clear();
}

} // namespace DmxGoboImages
