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

#include "globals.h"
#include "string_utils.h"

#include <chrono>
#include <ctime>
#include <spdlog/fmt/fmt.h>
#include <string>
#include <algorithm>
#include <map>
#include <limits>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <list>
#include <vector>

#define AMPS_PER_PIXEL (0.055f)

inline std::string FormatTime(uint32_t ms) {
    return fmt::format("{}:{:02}.{:03}", ms / 60000, (ms % 60000) / 1000, ms % 1000);
}
inline std::string FormatTimeHMS(uint32_t ms) {
    return fmt::format("{:02}:{:02}:{:02}.{:03}", ms / 3600000, (ms % 3600000) / 60000, (ms % 60000) / 1000, ms % 1000);
}
#define FORMATTIME(ms) FormatTime(static_cast<uint32_t>(ms)).c_str()
#define FORMATTIME_H_M_S(ms) FormatTimeHMS(static_cast<uint32_t>(ms)).c_str()

// Monotonic millisecond timestamp for timing comparisons (replaces wxGetUTCTimeMillis)
inline int64_t GetCurrentTimeMillis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

inline uint32_t fnv1a(const std::string& str) {
    uint32_t hash = 2166136261u;
    for (char c : str) {
        hash ^= static_cast<uint8_t>(c);
        hash *= 16777619u;
    }
    return hash;
}

inline std::string FormatTimestamp() {
    auto now = std::chrono::system_clock::now();
    auto tt = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    char buf[64];
    if (strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm) == 0) {
        buf[0] = '\0';
    }
    return buf;
}

inline std::string MakeControllerTimestampKey(const std::string& prefix, const std::string& ctrlName, const std::string& showDir) {
    std::string showPart = "default";
    if (!showDir.empty()) {
        auto normPath = std::filesystem::path(showDir).lexically_normal();
        std::string bname = normPath.filename().string();
        if (bname.empty() || bname == "/") bname = "root";
        showPart = bname + "_" + fmt::format("{:08x}", fnv1a(showDir));
    }
    std::string key = prefix + "/" + showPart + "/" + ctrlName;
    for (auto& c : key) {
        if (c == ':' || c == '/' || c == '\\' || c == '.' || c == ' ') c = '_';
    }
    return key;
}

#define INTROUNDUPDIV(a, b) (((a) + (b) - 1) / (b))
#define UNUSED(x) (void)(x)
constexpr double PI = 3.141592653589793238463;

namespace pugi {
    class xml_node;
}

// XML utility: find (or optionally create) a child node matching tag/attr/value
pugi::xml_node FindXmlNode(pugi::xml_node parent, const std::string& tag, const std::string& attr, const std::string& value, bool create = false);

// Consolidated set of wx-free utility functions
std::string Ordinal(int i);
std::string DecodeMidi(int midi);

bool IsEmailValid(const std::string& email);
bool IsVersionOlder(const std::string &compare, const std::string &version);
std::string JSONSafe(const std::string& s);
std::string UnXmlSafe(const std::string &s);
std::string XmlSafe(const std::string& s);
bool IsXmlSafe(const std::string& s);
std::string RemoveUnsafeXmlChars(const std::string& s);
std::string EscapeCSV(const std::string& s);
std::string EscapeRegex(const std::string& s);
inline bool isOdd(int n) { return n % 2 != 0; }
bool DoesXmlNodeExist(const pugi::xml_node &parent, const std::string& path);
std::string GetXmlNodeContent(const pugi::xml_node &parent, const std::string& path, const std::string& def = "");
std::string GetXmlNodeAttribute(const pugi::xml_node &parent, const std::string& path, const std::string& attribute, const std::string& def = "");
std::vector<std::string> GetXmlNodeListContent(const pugi::xml_node &parent, const std::string& path, const std::string& listNodeName);
void SetXmlNodeAttribute(pugi::xml_node &node, const std::string& property, const std::string& value);
int GetxFadePort(int xfp);
// Opens the chosen port, or if that fails the other one of A (1) and B (2). Returns the one that is open, or 0.
int OpenxFadePort(int chosen, const std::function<bool(int xfp)>& open);

inline long roundTo4(long i) {
    long remainder = i % 4;
    if (remainder == 0) {
        return i;
    }
    return i + 4 - remainder;
}
inline int roundTo16(int i) {
    int remainder = i % 16;
    if (remainder == 0) {
        return i;
    }
    return i + 16 - remainder;
}

inline double rand01()
{
    return (double)rand() / (double)RAND_MAX;
}

// checks if two floating point numbers are equal
template<class Ty>
    requires std::is_floating_point_v<Ty>
[[nodiscard]] constexpr bool
fp_equal(Ty a, Ty b, const Ty eps = std::numeric_limits<Ty>::epsilon()) {
    return std::abs(a - b) <= (std::min(abs(a), std::abs(b)) * eps);
}

int intRand(const int& min, const int& max);
int ExtractInt(std::string& s);
int ExtractTrailingInt(const std::string& s);
int NumberAwareStringCompare(const std::string &a, const std::string &b);
inline int NumberAwareStringCompareRev(const std::string &a, const std::string &b) { return NumberAwareStringCompare(b, a); }
inline bool stdlistNumberAwareStringCompare(const std::string& a, const std::string& b) { return NumberAwareStringCompare(a, b) == -1; }

static inline double toRadians(float degrees)
{
    return 2.0 * M_PI * double(degrees) / 360.0;
}

static inline double toDegrees(double radians) {
    return (radians / (2 * M_PI)) * 360.0;
}

inline const std::string& GetPathSeparator() {
    static const std::string sep(1, std::filesystem::path::preferred_separator);
    return sep;
}

bool IsExcessiveMemoryUsage(double physicalMultiplier = 0.95);

void CheckMemoryUsage(const std::string& reason, bool onchangeOnly = false);
uint64_t GetPhysicalMemorySizeMB();

// Physical memory currently available to allocate, in MB, or 0 when the
// platform won't say. Every platform reports this one - wxGetFreeMemory does
// not (it returns -1 on macOS), which left the crash banner's memory picture
// half-present.
uint64_t GetFreeMemorySizeMB();

// This process's current memory footprint in MB, or 0 if the platform won't
// tell us. macOS reports phys_footprint (what Activity Monitor shows and what
// jetsam kills on), Windows the private working set, Linux RSS.
uint64_t GetProcessMemoryUsageMB();

// The ceiling the OS will kill this process at, in MB, or 0 when there isn't
// one below installed RAM. iOS/iPadOS impose a per-app dirty-memory limit well
// under the device's RAM, so anything budgeting against physical memory is far
// too generous there; on desktop this normally returns 0 and callers fall back
// to physical memory.
uint64_t GetProcessMemoryLimitMB();

// CPU brand string ("Apple M2 Pro", "AMD Ryzen 7 7640HS", ...), empty if the
// platform won't tell us.
std::string GetCPUBrand();
// Logical (SMT) and physical core counts; 0 when undeterminable. The render
// pool is sized off these, so crash reports need them to reproduce.
int GetLogicalCoreCount();
int GetPhysicalCoreCount();

// One entry per GPU adapter the OS has bound, asked of the platform directly
// rather than of a graphics context: on Windows the GL banner degrades to
// "GDI Generic" precisely on the machines whose adapter we most need named,
// and it is only written once a context exists - which is the thing that fails
// there.
//
// Each entry is `key=value` fields joined by " | ", never a positional string:
// the trailing parenthetical used to mean a memory class on macOS, a kernel
// driver on Linux and nothing at all on Windows, so a reader had to guess from
// content. `name` and `memory` are emitted by every platform that knows them;
// anything else (pci, driver, unified, class) is platform detail under its own
// key. Values never contain " | ".
std::vector<std::string> GetGPUDescriptions();

// The startup machine-configuration banner. DumpConfig() builds the bulk of it,
// but the graphics backend is only known once a context has been created, which
// is later than that, so the GL and Vulkan bring-up paths append their own
// lines. Reading is thread safe against those appends - the crash handler pulls
// the text at an arbitrary point.
void AppendMachineConfig(const std::string& line);
std::string GetMachineConfigText();

// Memory and handle use right now, as indented "  Key: value" lines for a crash
// report or a log line. The banner above is taken at startup, so on its own it
// says nothing about the state a long session crashed in.
std::string DescribeProcessState();

bool IsxLights();
void SetIsxLights(bool val);
std::string ReverseCSV(const std::string& csv);
void DumpBinary(uint8_t* buffer, size_t read);
bool IsFloat(const std::string& number);
int GetExifOrientation(const std::string& filename);
