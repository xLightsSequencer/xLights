 /***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#ifdef _DEBUG
//#define VISUALSTUDIO_MEMORYLEAKDETECTION
#endif

//(*AppHeaders
#include "xLightsMain.h"
#include "render/HeadlessRenderContext.h"
#include "render/TextDrawingContext.h"
#include "graphics/wxTextDrawingContext.h"
#include "graphics/GLContextManager.h"
#include "effects/OpenGLShaders.h"
#include "render/FSEQFile.h"
#include "render/GPURenderUtils.h"
#include "media/VideoReader.h"
#include <wx/config.h>

#ifdef __APPLE__
void SetHeadlessNoDock(); // ExternalHooksMacOSUI.mm — demote to background (no Dock/focus)
#endif
#include <wx/time.h>
#include <wx/image.h>
//*)
#include <wx/fontmap.h>

#include <wx/stdpaths.h>
#include <wx/cmdline.h>
#include <wx/debugrpt.h>
#include <wx/version.h>
#include <wx/dirdlg.h>
#include <wx/display.h>
#include <wx/filename.h>
#include <wx/config.h>
#include <wx/slider.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/renderer.h>
#include <algorithm>
#include <chrono>

#include <stdlib.h>     /* srand */
#include <time.h>       /* time */
#include <thread>
#include <chrono>
#include <iomanip>
#include "utils/ThreadUtils.h"
#include <curl/curl.h>

#include "xLightsApp.h"
#include "xLightsVersion.h"
#include "UtilFunctions.h"
#include "graphics/xlGraphicsCapability.h"
#include "shared/utils/xlDisplayInfo.h"
#include "shared/utils/wxUtilities.h"
#include "settings/XLightsConfigAdapter.h"
#include "utils/TraceLog.h"
#include "utils/ExternalHooks.h"
#include "effects/ShaderEffect.h"  // --shadertranslate spike
#include "effects/SPIRVShaderEffect.h" // ShaderBuildStats::Dump for --headless
#ifdef __APPLE__
#include "effects/metal/MetalShaderTranslator.h"
#endif
#include <fstream>
#include <sstream>
#include "shared/utils/BitmapCache.h"
#include "utils/CurlManager.h"
#include "utils/LogFormat.h"
#include "render/SequencePackage.h"
#include "utils/AppCallbacks.h"
#ifdef __APPLE__
#include "osxUtils/XLMetricKit.h"
#endif
#include <SpecialOptions.h>

#ifndef __WXMSW__
#include "automation/automation.h"
#endif

#include <log.h>
#include "spdlog/sinks/rotating_file_sink.h"
#include "spdlog/sinks/stdout_color_sinks.h"
#include "spdlog/common.h"

#ifdef LINUX
#include <GL/glut.h>
#endif

#if defined(_MSC_VER) && !defined(XLIGHTS_CMAKE_BUILD)
// Taken from wx/version.h, as wx's own MSVC auto-link does, so the library
// names follow whichever wxWidgets the dependency bundle ships.
#define WXWIDGETS_VERSION wxSTRINGIZE(wxMAJOR_VERSION) wxSTRINGIZE(wxMINOR_VERSION)
#ifdef _DEBUG
    #pragma comment(lib, "wxbase" WXWIDGETS_VERSION "ud.lib")
    #pragma comment(lib, "wxbase" WXWIDGETS_VERSION "ud_net.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "ud_core.lib")
    #pragma comment(lib, "wxscintillad.lib")
    #pragma comment(lib, "wxregexud.lib")
    #pragma comment(lib, "wxbase" WXWIDGETS_VERSION "ud_xml.lib")
    #pragma comment(lib, "wxtiffd.lib")
    #pragma comment(lib, "wxjpegd.lib")
    #pragma comment(lib, "wxpngd.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "ud_aui.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "ud_gl.lib")
    #pragma comment(lib, "wxzlibd.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "ud_qa.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "ud_html.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "ud_propgrid.lib")
    #pragma comment(lib, "wxexpatd.lib")
    #pragma comment(lib, "msvcprtd.lib")
    #pragma comment(lib, "liquidfund.lib")
    #pragma comment(lib, "libzstdd_static_VS.lib")
    #pragma comment(lib, "xlsxwriterd.lib")
    #pragma comment(lib, "wxwebpd.lib")
#else
    #pragma comment(lib, "wxbase" WXWIDGETS_VERSION "u.lib")
    #pragma comment(lib, "wxbase" WXWIDGETS_VERSION "u_net.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "u_core.lib")
    #pragma comment(lib, "wxscintilla.lib")
    #pragma comment(lib, "wxregexu.lib")
    #pragma comment(lib, "wxbase" WXWIDGETS_VERSION "u_xml.lib")
    #pragma comment(lib, "wxtiff.lib")
    #pragma comment(lib, "wxjpeg.lib")
    #pragma comment(lib, "wxpng.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "u_aui.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "u_gl.lib")
    #pragma comment(lib, "wxzlib.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "u_qa.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "u_html.lib")
    #pragma comment(lib, "wxmsw" WXWIDGETS_VERSION "u_propgrid.lib")
    #pragma comment(lib, "wxexpat.lib")
    #pragma comment(lib, "msvcprt.lib")
    #pragma comment(lib, "liquidfun.lib")
    #pragma comment(lib, "libzstd_static_VS.lib")
    #pragma comment(lib, "xlsxwriter.lib")
    #pragma comment(lib, "wxwebp.lib")
#endif
#pragma comment(lib, "libcurl.lib")
#pragma comment(lib, "z.lib")
#pragma comment(lib, "minizip.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "WS2_32.Lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "Rpcrt4.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "odbc32.lib")
#pragma comment(lib, "odbccp32.lib")
#pragma comment(lib, "kernel32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "winspool.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "ImageHlp.Lib")
#pragma comment(lib, "avcodec.lib")
#pragma comment(lib, "avdevice.lib")
#pragma comment(lib, "avfilter.lib")
#pragma comment(lib, "avformat.lib")
#pragma comment(lib, "avutil.lib")
#pragma comment(lib, "swresample.lib")
#pragma comment(lib, "SDL2.lib")
#pragma comment(lib, "swscale.lib")
#pragma comment(lib, "z.lib")
#pragma comment(lib, "lua.lib")
//#pragma comment(lib, "libwebp.lib")
//#pragma comment(lib, "libwebpdecoder.lib")
//#pragma comment(lib, "libwebpdemux.lib")
#endif

xLightsFrame* xLightsApp::__frame = nullptr;

#ifdef __WXOSX__
// Resolve the .app bundle path of the currently-running xLights process by
// walking up from the executable. Returns empty if the layout doesn't match
// the expected `<Bundle>.app/Contents/MacOS/<exe>` shape (e.g. unbundled dev
// run). Callers must check for empty before using the result.
wxString GetRunningAppBundlePath() {
    wxString exePath = wxStandardPaths::Get().GetExecutablePath();
    wxFileName fn(exePath);
    if (fn.GetDirCount() < 2) {
        spdlog::warn("Cannot resolve .app bundle: executable path too shallow: {}",
                     exePath.ToStdString());
        return wxEmptyString;
    }
    fn.RemoveLastDir(); // strip MacOS
    fn.RemoveLastDir(); // strip Contents
    wxString candidate = fn.GetPath();
    if (!candidate.EndsWith(".app")) {
        spdlog::warn("Cannot resolve .app bundle from executable path '{}' (got '{}')",
                     exePath.ToStdString(), candidate.ToStdString());
        return wxEmptyString;
    }
    return candidate;
}

// Spawn a new xLights instance using `open -n -a <bundle> [--args <file>]`.
// Uses the argv form of wxExecute to avoid shell quoting / escaping issues
// for paths containing spaces, quotes, or other shell metacharacters.
// Returns false if the bundle path cannot be resolved.
bool SpawnNewXLightsInstance(const wxString& fileToOpen) {
    wxString bundle = GetRunningAppBundlePath();
    if (bundle.IsEmpty()) {
        return false;
    }
    // Keep backing storage alive for the duration of the wxExecute call.
    std::string sOpen = "/usr/bin/open";
    std::string sN = "-n";
    std::string sA = "-a";
    std::string sBundle(bundle.ToUTF8().data());
    std::string sArgs = "--args";
    std::string sFile(fileToOpen.ToUTF8().data());

    long pid = 0;
    if (fileToOpen.IsEmpty()) {
        char* argv[] = { sOpen.data(), sN.data(), sA.data(), sBundle.data(), nullptr };
        spdlog::info("Spawning new xLights instance: open -n -a '{}'", sBundle);
        pid = wxExecute(argv, wxEXEC_ASYNC);
    } else {
        char* argv[] = { sOpen.data(), sN.data(), sA.data(), sBundle.data(),
                         sArgs.data(), sFile.data(), nullptr };
        spdlog::info("Spawning new xLights instance: open -n -a '{}' --args '{}'",
                     sBundle, sFile);
        pid = wxExecute(argv, wxEXEC_ASYNC);
    }
    // wxExecute async returns 0 on launch failure; non-zero is the child PID.
    if (pid == 0) {
        spdlog::warn("wxExecute failed to launch new xLights instance for '{}'",
                     sFile.empty() ? sBundle : sFile);
        return false;
    }
    return true;
}
#endif

void InitialiseLogging(bool fromMain)
{
    static bool loggingInitialised = false;

    if (!loggingInitialised) {
        // Stash the exe directory so SpecialOptions can find special.options
        // next to the binary even before the show folder is chosen.
        SpecialOptions::StashExeDir(
            wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath().ToStdString());

        std::string const logFilePath = GetLogFilePath().string();


        // wxStandardPaths::Get().Get()

        auto rotating_file_sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(logFilePath, 1024 * 1024 * 20, 10);

        auto file_logger = std::make_shared<spdlog::logger>("xLights", rotating_file_sink);

        // Set up the default logger before calling SpecialOptions::GetOption,
        // which may use spdlog internally
        loggingInitialised = true;
        spdlog::initialize_logger(file_logger);
        spdlog::set_default_logger(file_logger);
        spdlog::set_formatter(MakeLogFormatter("%Y-%m-%d %H:%M:%S.%e [%n %l] %v"));
        spdlog::flush_on(spdlog::level::info);

        auto render_logger = std::make_shared<spdlog::logger>("render", rotating_file_sink);
        auto curl_logger = std::make_shared<spdlog::logger>("curl", rotating_file_sink);
        auto opengl_logger = std::make_shared<spdlog::logger>("opengl", rotating_file_sink);
        auto job_logger = std::make_shared<spdlog::logger>("job", rotating_file_sink);
        auto work_logger = std::make_shared<spdlog::logger>("work", rotating_file_sink);
        render_logger->set_level(spdlog::level::from_str(SpecialOptions::GetOption("render_logger", "warn")));
        curl_logger->set_level(spdlog::level::from_str(SpecialOptions::GetOption("curl_logger", "info")));
        opengl_logger->set_level(spdlog::level::from_str(SpecialOptions::GetOption("opengl_logger", "info")));
        job_logger->set_level(spdlog::level::from_str(SpecialOptions::GetOption("job_logger", "info")));
        work_logger->set_level(spdlog::level::from_str(SpecialOptions::GetOption("work_logger", "info")));
        spdlog::register_logger(render_logger);
        spdlog::register_logger(curl_logger);
        spdlog::register_logger(opengl_logger);
        spdlog::register_logger(job_logger);
        spdlog::register_logger(work_logger);
		spdlog::flush_every(std::chrono::seconds(5));

        // wxOperatingSystemId os = wxGetOsVersion();
        // std::string osStr = DecodeOS(os);
        // std::string initFileName;

        wxDateTime now = wxDateTime::Now();
        int millis = wxGetUTCTimeMillis().GetLo() % 1000;
        wxString ts = wxString::Format("%04d-%02d-%02d_%02d-%02d-%02d-%03d", now.GetYear(), now.GetMonth() + 1, now.GetDay(), now.GetHour(), now.GetMinute(), now.GetSecond(), millis);
        // spdlog::info("Start Time: {}.", ts);

        spdlog::info("Start Time: {}.", ts.ToStdString());
        spdlog::info("Current working directory {}.", wxGetCwd().ToStdString());
    }
}

void ApplyLoggingSpecialOptions()
{
    auto applyLevel = [](const std::string& name, const std::string& option, const std::string& defaultLevel) {
        std::string level = SpecialOptions::GetOption(option, defaultLevel);
        spdlog::get(name)->set_level(spdlog::level::from_str(level));
        spdlog::info("Logger '{}' level set to '{}'", name, level);
    };
    applyLevel("xLights", "xLights_logger", "info");
    applyLevel("render", "render_logger", "warn");
    applyLevel("curl",   "curl_logger",   "info");
    applyLevel("opengl", "opengl_logger", "info");
    applyLevel("job",    "job_logger",    "info");
    applyLevel("work",   "work_logger",   "info");

    if (SpecialOptions::GetOption("console_logger", "false") != "true") return;

    static bool consoleApplied = false;
    if (consoleApplied) return;
    consoleApplied = true;

    auto stdout_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    stdout_sink->set_formatter(MakeLogFormatter());
    // Called from SetDir on the main thread before rendering is active, so
    // mutating sinks() here does not race with concurrent log calls.
    spdlog::apply_all([&](std::shared_ptr<spdlog::logger> logger) {
        logger->sinks().push_back(stdout_sink);
    });
}

std::string DecodeOS(wxOperatingSystemId o)
{
    switch (o)
    {
    case wxOS_UNKNOWN:
        return "Call get get operating system failed.";
    case wxOS_MAC_OS:
        return "Apple Mac OS 8 / 9 / X with Mac paths.";
    case wxOS_MAC_OSX_DARWIN:
        return "Apple OS X with Unix paths.";
    case wxOS_MAC:
        return "An Apple Mac of some type.";
    case wxOS_WINDOWS_NT:
        return "Windows NT family(XP / Vista / 7 / 8 / 10).";
    case wxOS_WINDOWS:
        return "A Windows system of some type.";
    case wxOS_UNIX_LINUX:
        return "Linux.";
    case wxOS_UNIX_FREEBSD:
        return "FreeBSD.";
    case wxOS_UNIX_OPENBSD:
        return "OpenBSD.";
    case wxOS_UNIX_NETBSD:
        return "NetBSD.";
    case wxOS_UNIX_SOLARIS:
        return "Solaris.";
    case wxOS_UNIX_AIX:
        return "AIX.";
    case wxOS_UNIX_HPUX:
        return "HP / UX.";
    case wxOS_UNIX:
        return "Some flavour of Unix.";
    default:
        break;
    }

    return "Unknown Operating System.";
}

// The banner is also kept verbatim so the crash handler can attach it directly.
// The log alone is not a reliable carrier: it rotates at 20MB, and a rotation
// (or a crash before this point on a fresh log) leaves the report with no record
// of the machine at all -- measured at ~6% of reports, with the rolled log
// almost never present to make up for it.
//
// The store lives in src-core (AppendMachineConfig) because the GL and Vulkan
// bring-up paths add to it after this has run, and one of those is core code.
std::string GetMachineConfigSummary()
{
    return GetMachineConfigText();
}

void DumpConfig()
{
    auto emit = [](const std::string& line) {
        AppendMachineConfig(line);
    };

    std::string versionStr = "Version: " + xlights_version_string;
    if (IsFromAppStore()) {
        versionStr += " - App Store";
    }
    emit(versionStr);
    emit("Build Date: " + xlights_build_date);
    emit("WX Version: " + std::string(wxString( wxVERSION_STRING).c_str()));

    emit("Machine configuration:");
    emit("  Total memory: " + std::to_string(GetPhysicalMemorySizeMB()) + " MB");
    // Same unit and shape as Total memory. wxGetFreeMemory reported raw bytes
    // with a trailing period, and returns -1 on macOS, so the line was both
    // differently scaled from the one above it and missing on a third of the
    // reports.
    if (uint64_t freeMB = GetFreeMemorySizeMB(); freeMB > 0) {
        emit("  Free Memory: " + std::to_string(freeMB) + " MB");
    }
    emit("  Current directory: " + std::string(wxGetCwd().c_str()));
    emit("  Machine name: " + std::string(wxGetHostName().c_str()));
    emit("  OS: " + std::string(wxGetOsDescription().c_str()));
    int verMaj = -1;
    int verMin = -1;
    wxOperatingSystemId o = wxGetOsVersion(&verMaj, &verMin);
    emit(fmt::format("  OS: {} {}.{}", (const char*)DecodeOS(o).c_str(), verMaj, verMin));
#ifdef USE_GLES
    emit("  Graphics backend: ANGLE (OpenGL ES / Direct3D)");
#endif
    if (wxIsPlatform64Bit())
    {
        emit("      64 bit");
    }
    else
    {
        emit("      NOT 64 bit");
    }
    if (wxIsPlatformLittleEndian())
    {
        emit("      Little Endian");
    }
    else
    {
        emit("      Big Endian");
    }
    emit(fmt::format("  CPU Arch: {}", wxGetCpuArchitectureName().ToStdString()));
    std::string cpuBrand = GetCPUBrand();
    if (!cpuBrand.empty()) {
        emit(fmt::format("  CPU: {}", cpuBrand));
    }
    emit(fmt::format("  CPU cores: physical={} logical={}", GetPhysicalCoreCount(), GetLogicalCoreCount()));
    // One line per adapter, each a set of key=value fields - see
    // GetGPUDescriptions(). A machine with two GPUs used to be one
    // semicolon-separated line whose per-adapter fields had to be split back
    // apart before anything could be read out of them.
    for (const std::string& gpu : GetGPUDescriptions()) {
        emit(fmt::format("  GPU: {}", gpu));
    }
    if (!xlGraphicsCapability::Instance().HasHardwareAdapter()) {
        // Kept as one greppable token, now under a key of its own rather than
        // appended to the end of the adapter line.
        emit("  GPU Status: NO HARDWARE GPU ADAPTER");
    }

    // Display geometry and scale: HiDPI scaling, a GL context landing on the
    // wrong GPU in a hybrid multi-monitor setup, and dialogs that do not fit a
    // small screen are all recurring crash/layout classes that cannot be
    // reproduced without knowing the screen the user was on.
    unsigned displayCount = wxDisplay::GetCount();
    // Refresh rate as well as geometry: a sequence asking for more frames per
    // second than the display can present cannot preview at its own rate, and
    // on macOS the playback timer is driven by CADisplayLink so it is hard
    // limited by exactly this number. Detail beyond a single rate (a variable
    // ProMotion panel) comes from GetDisplayRefreshInfo where it is available;
    // wxDisplay's own value is the fallback.
    std::vector<xlDisplayQuery> displayQuery;
    for (unsigned i = 0; i < displayCount; ++i) {
        wxRect g = wxDisplay(i).GetGeometry();
        displayQuery.push_back({ wxDisplay(i).GetName().ToStdString(),
                                 g.GetX(), g.GetY(), g.GetWidth(), g.GetHeight() });
    }
    std::vector<xlDisplayRefresh> refreshInfo = GetDisplayRefreshInfo(displayQuery);
    emit(fmt::format("  Displays: {}", displayCount));
    for (unsigned i = 0; i < displayCount; ++i) {
        wxDisplay d(i);
        wxRect g = d.GetGeometry();
        xlDisplayRefresh r = i < refreshInfo.size() ? refreshInfo[i] : xlDisplayRefresh();
        if (!r.known()) {
            r.rate = d.GetCurrentMode().GetRefresh();
        }
        // rate / rate_max / vrr as separate fields: the single string these
        // replace ("59Hz (up to 60Hz at this resolution)", "120Hz variable
        // 24-120Hz") repeated its own bounds, so reading the first number out
        // of it gave the wrong nominal rate on a variable-refresh panel.
        std::string refresh;
        if (r.rate > 0) {
            refresh = fmt::format(" rate={}", r.rate);
            if (r.rateMax > 0) {
                refresh += fmt::format(" rate_max={}", r.rateMax);
            }
        }
        if (r.vrrMin > 0 && r.vrrMax > 0) {
            refresh += fmt::format(" vrr={}-{}", r.vrrMin, r.vrrMax);
        } else if (r.vrrCapable) {
            refresh += " vrr=capable";
        }
        emit(fmt::format("    Display {}: {}x{} at {},{} scale {:.2f}{}{}",
                         i, g.GetWidth(), g.GetHeight(), g.GetX(), g.GetY(),
                         d.GetScaleFactor(), d.IsPrimary() ? " primary" : "", refresh));
    }
    std::string present = GetPresentCapabilityDescription();
    if (!present.empty()) {
        emit(fmt::format("  Present: {}", present));
    }

#ifdef LINUX
    wxLinuxDistributionInfo l = wxGetLinuxDistributionInfo();
    emit("  " + std::string(l.Id.c_str()) \
        + " " + std::string(l.Release.c_str()) \
        + " " + std::string(l.CodeName.c_str()) \
        + " " + std::string(l.Description.c_str()));
#endif

    // An RDP session gets the same GDI Generic OpenGL 1.1 as a machine with no
    // driver installed, but for a completely different reason and with a
    // different answer for the user.
    if (xlGraphicsCapability::Instance().IsRemoteSession()) {
        emit("  Session: Remote Desktop");
    }
}

#ifdef __APPLE__
#include <sys/stat.h>
#include <unistd.h>

static bool IsWritableDir(const std::string& dir) {
    std::string probe = dir;
    if (probe.empty() || probe.back() != '/') {
        probe += '/';
    }
    probe += "xl_tmpcheck_XXXXXX";
    int fd = mkstemp(probe.data());
    if (fd < 0) {
        return false;
    }
    close(fd);
    unlink(probe.c_str());
    return true;
}

// std::filesystem::temp_directory_path() and wx use TMPDIR, falling back to /tmp,
// which the sandbox denies writes to.  If TMPDIR is missing or unwritable, point
// it at the per-user temp dir (the container's tmp when sandboxed).
static void EnsureWritableTempDir() {
    const char* env = getenv("TMPDIR");
    std::string cur = env ? env : "";
    if (env != nullptr && IsWritableDir(cur)) {
        return;
    }
    std::vector<std::string> candidates;
    char userTmp[PATH_MAX];
    if (confstr(_CS_DARWIN_USER_TEMP_DIR, userTmp, sizeof(userTmp)) > 0) {
        candidates.emplace_back(userTmp);
    }
    if (const char* home = getenv("HOME")) {
        std::string homeTmp = std::string(home) + "/tmp/";
        mkdir(homeTmp.c_str(), 0700);
        candidates.push_back(homeTmp);
    }
    for (const auto& c : candidates) {
        if (IsWritableDir(c)) {
            spdlog::warn("TMPDIR '{}' is not writable, using {}", cur, c);
            setenv("TMPDIR", c.c_str(), 1);
            return;
        }
    }
    spdlog::error("TMPDIR '{}' is not writable and no writable fallback was found", cur);
}
#endif

#ifdef LINUX
    #include <X11/Xlib.h>
#endif // LINUX
//IMPLEMENT_APP(xLightsApp)
int main(int argc, char **argv)
{
    srand(time(nullptr));
    InitialiseLogging(true);
    // Dan/Chris ... if you get an exception here the most likely reason is the line
    // appender.A1.fileName= in the xlights.xxx.properties file
    // it seems to need to be a folder that exists ... ideally it would create it but it doesnt seem to
    // it needs to be:
    //     a folder the user can write to
    //     predictable ... as we want the HandleCrash function to be able to locate the file to include it in the crash
    spdlog::info("******* XLights main function executing.");

#ifdef __APPLE__
    EnsureWritableTempDir();
#endif

#ifdef LINUX
    XInitThreads();
    // Detect virtio-gpu (virgl) DRM device. Virgl's GLX implementation has rendering bugs
    // in VM environments (Parallels, QEMU/KVM) that cause multi-canvas GL apps to fail
    // after the first rendered frame. Mesa's software renderer (llvmpipe, activated via
    // LIBGL_ALWAYS_SOFTWARE=1) works correctly and is fast enough for xLights' 2D rendering.
    // VirtIO GPU: vendor 0x1af4 (Virtio), device 0x1050 (virtio-gpu)
    if (getenv("LIBGL_ALWAYS_SOFTWARE") == nullptr) {
        bool isVirtiogpu = false;
        for (int card = 0; card < 8 && !isVirtiogpu; card++) {
            char vendorPath[64];
            snprintf(vendorPath, sizeof(vendorPath), "/sys/class/drm/card%d/device/vendor", card);
            FILE* f = fopen(vendorPath, "r");
            if (f) {
                char vendor[16] = {};
                if (fgets(vendor, sizeof(vendor), f)) {
                    // VirtIO vendor ID is 0x1af4
                    isVirtiogpu = (strncmp(vendor, "0x1af4", 6) == 0);
                }
                fclose(f);
            }
        }
        if (isVirtiogpu) {
            setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
            spdlog::info("Linux: detected virtio-gpu (virgl), enabling Mesa software rendering");
        }
    }
    // GTK3 prefers the Wayland GDK backend when WAYLAND_DISPLAY is set, which causes
    // wxWidgets to use EGL for GL canvases. EGL surface creation fails in some virtual GPU
    // environments. Force the X11 GDK backend so wxWidgets uses GLX, unless the user has
    // already set GDK_BACKEND. XWayland is always available when DISPLAY is set.
    if (getenv("GDK_BACKEND") == nullptr && getenv("DISPLAY") != nullptr) {
        setenv("GDK_BACKEND", "x11", 1);
        spdlog::info("Linux: forcing GDK_BACKEND=x11 for GLX compatibility");
    }
#endif
    wxDISABLE_DEBUG_SUPPORT();

    curl_global_init(CURL_GLOBAL_DEFAULT);

    #ifndef __WXMSW__
    wxApp::CheckBuildOptions(WX_BUILD_OPTIONS_SIGNATURE, "program");
    wxString binName(argv[0]);

    if (binName.EndsWith("xlDo")) {
        //symlink xlDo to xLights
        return DoXLDoCommands(argc, argv);
    } else if (argc > 1) {
        std::string argv1 = &argv[1][1];
        if (argv1 == "xlDo") {
            return DoXLDoCommands(argc - 1, &argv[1]);
        }
    }
    #endif

    spdlog::info("Main: Starting wxWidgets ...");
    int rc =  wxEntry(argc, argv);
    spdlog::info("Main: wxWidgets exited with rc={}", rc);

    return rc;
}

#ifdef _MSC_VER
IMPLEMENT_APP(xLightsApp);
#else
wxIMPLEMENT_APP_NO_MAIN(xLightsApp);
#endif

#ifndef __WXMSW__
namespace {

// Windows' native trackbar/combobox controls turn mouse-wheel scrolling into
// value changes on their own; macOS/Linux's native controls don't, so this
// reimplements it at the event-filter level instead of touching every one of
// the ~68 call sites that construct a slider or dropdown.
//
// Two guards keep this from hijacking a scroll meant for the scrolled panel
// the control lives in - without them, scrolling a panel of effect settings
// silently edits whichever slider happens to slide under the pointer:
//
//  - the control must be "armed": clicked on, or holding the keyboard focus,
//    since the last click elsewhere. Hovering alone never changes a value.
//  - the first wheel event of a gesture decides whether that gesture belongs
//    to the control under the pointer or to the scrollable parent, and the
//    decision holds until scrolling stops. A control that slides under the
//    pointer mid-scroll therefore can't steal a scroll already in flight.
//
// Trackpad/Magic Mouse slides deliver many small-rotation wheel events rather
// than one per physical notch (wx's Cocoa backend fixes GetWheelDelta() at 10
// and reports the actual scroll distance as GetWheelRotation()), so fractional
// rotation is accumulated over the gesture and only converted into a step once
// it crosses a full notch - otherwise a slow slide would fire far more steps
// than the gesture visually covered.
constexpr int WHEEL_GESTURE_GAP_MS = 250;

// Raw pointers held for identity comparison only, never dereferenced; both are
// forgotten when the control they name is destroyed (see ForgetWindow).
wxWindow* s_armedControl = nullptr;
wxWindow* s_wheelGestureOwner = nullptr;
std::chrono::steady_clock::time_point s_lastWheelTime{};
int s_wheelAccumulator = 0;

int AccumulateWheelSteps(const wxMouseEvent& event)
{
    int delta = event.GetWheelDelta();
    if (delta == 0) {
        return 0;
    }
    s_wheelAccumulator += event.GetWheelRotation();
    int steps = s_wheelAccumulator / delta;
    s_wheelAccumulator -= steps * delta;
    return steps;
}

// The wxSlider/wxChoice/wxComboBox at or above `w`, or null if there is none.
wxWindow* FindWheelTarget(wxWindow* w)
{
    for (; w != nullptr && !w->IsTopLevel(); w = w->GetParent()) {
        if (wxDynamicCast(w, wxSlider) || wxDynamicCast(w, wxChoice) || wxDynamicCast(w, wxComboBox)) {
            return w;
        }
    }
    return nullptr;
}

bool IsArmed(wxWindow* control)
{
    if (control == s_armedControl) {
        return true;
    }
    // macOS native sliders and popup buttons don't become the first responder
    // when clicked, so the click is tracked separately above; GTK does focus
    // them, and on either platform a tabbed-to control is a deliberate target.
    return FindWheelTarget(wxWindow::FindFocus()) == control;
}

void ForgetWindow(const wxObject* obj)
{
    if (obj == static_cast<const wxObject*>(s_armedControl)) {
        s_armedControl = nullptr;
    }
    if (obj == static_cast<const wxObject*>(s_wheelGestureOwner)) {
        s_wheelGestureOwner = nullptr;
    }
}

// Steps a wxChoice's or wxComboBox's selection by `steps`, clamped to the
// list bounds (no wrap-around), and fires the same selection-changed event
// each control's existing handlers already listen for.
template <typename TCtrl>
bool StepSelectionControl(TCtrl* ctrl, int steps, wxEventType eventType)
{
    int count = (int)ctrl->GetCount();
    if (count == 0) {
        return false;
    }
    int current = ctrl->GetSelection();
    if (current == wxNOT_FOUND) {
        return false;
    }
    int next = std::clamp(current - steps, 0, count - 1);
    if (next == current) {
        return false;
    }
    ctrl->SetSelection(next);
    wxCommandEvent changeEvent(eventType, ctrl->GetId());
    changeEvent.SetEventObject(ctrl);
    changeEvent.SetInt(next);
    changeEvent.SetString(ctrl->GetString(next));
    ctrl->GetEventHandler()->ProcessEvent(changeEvent);
    return true;
}

// Steps a wxSlider's value by `steps` line-sizes, clamped to [min, max], and
// fires the same wxEVT_SLIDER command event each control's existing handlers
// (e.g. BulkEditSlider::OnSlider_SliderUpdated) already listen for.
bool StepSlider(wxSlider* slider, int steps)
{
    int newValue = slider->GetValue() + steps * slider->GetLineSize();
    newValue = std::clamp(newValue, slider->GetMin(), slider->GetMax());
    if (newValue == slider->GetValue()) {
        return false;
    }
    slider->SetValue(newValue);
    wxCommandEvent changeEvent(wxEVT_COMMAND_SLIDER_UPDATED, slider->GetId());
    changeEvent.SetEventObject(slider);
    changeEvent.SetInt(newValue);
    slider->GetEventHandler()->ProcessEvent(changeEvent);
    return true;
}

// Applies the wheel event to the armed wxSlider/wxChoice/wxComboBox under the
// cursor. Returns wxEventFilter::Event_Skip if the gesture belongs to anything
// else (so a scrolled parent still gets it), or Event_Processed if it was
// consumed by the control.
int FilterMouseWheel(wxMouseEvent& event)
{
    if (event.GetWheelAxis() != wxMOUSE_WHEEL_VERTICAL || event.GetWheelRotation() == 0) {
        return wxEventFilter::Event_Skip;
    }

    wxWindow* target = FindWheelTarget(wxDynamicCast(event.GetEventObject(), wxWindow));
    if (target != nullptr && (!target->IsEnabled() || !IsArmed(target))) {
        target = nullptr;
    }

    const auto now = std::chrono::steady_clock::now();
    if (now - s_lastWheelTime > std::chrono::milliseconds(WHEEL_GESTURE_GAP_MS)) {
        s_wheelGestureOwner = target;
        s_wheelAccumulator = 0;
    }
    s_lastWheelTime = now;

    if (target == nullptr || target != s_wheelGestureOwner) {
        return wxEventFilter::Event_Skip;
    }

    int steps = AccumulateWheelSteps(event);
    if (steps == 0) {
        // A trackpad/Magic Mouse slide that hasn't crossed a full notch yet -
        // still "handled" so the event doesn't fall through to anything else
        // (e.g. a scrollable parent panel) while the gesture is in progress.
        return wxEventFilter::Event_Processed;
    }

    bool changed = false;
    if (auto* slider = wxDynamicCast(target, wxSlider)) {
        changed = StepSlider(slider, steps);
    } else if (auto* combo = wxDynamicCast(target, wxComboBox)) {
        changed = StepSelectionControl(combo, steps, wxEVT_COMMAND_COMBOBOX_SELECTED);
    } else if (auto* choice = wxDynamicCast(target, wxChoice)) {
        changed = StepSelectionControl(choice, steps, wxEVT_COMMAND_CHOICE_SELECTED);
    }
    (void)changed;
    return wxEventFilter::Event_Processed;
}

} // anonymous namespace
#endif // !__WXMSW__

int xLightsApp::FilterEvent(wxEvent& event)
{
#ifndef __WXMSW__
    const wxEventType type = event.GetEventType();
    if (type == wxEVT_MOUSEWHEEL) {
        int result = FilterMouseWheel(static_cast<wxMouseEvent&>(event));
        if (result != Event_Skip) {
            return result;
        }
    } else if (type == wxEVT_LEFT_DOWN) {
        // Arm the clicked control - and disarm whatever was armed before - so
        // the wheel only ever reaches a control that was deliberately picked.
        s_armedControl = FindWheelTarget(wxDynamicCast(event.GetEventObject(), wxWindow));
    } else if (type == wxEVT_DESTROY) {
        ForgetWindow(event.GetEventObject());
    }
#endif
    return xLightsAppBaseClass::FilterEvent(event);
}

xLightsApp::xLightsApp() :
    xLightsAppBaseClass("xLights")
{
}

wxString xLightsFrame::GetThreadStatusReport() {
    return jobPool.GetThreadStatus();
}
void xLightsFrame::PushTraceContext() {
    TraceLog::PushTraceContext();
}
void xLightsFrame::PopTraceContext() {
    TraceLog::PopTraceContext();
}

void xLightsFrame::AddTraceMessage(const std::string &trc) {
    TraceLog::AddTraceMessage(trc);
}

void xLightsFrame::ClearTraceMessages() {
    TraceLog::ClearTraceMessages();
}


#ifdef __WXOSX__
static void DoMacOpenFile(xLightsFrame* frame, const wxString& showDir, const wxString& fileName) {
    if (fileName.EndsWith("xsqz") || fileName.EndsWith("zip")) {

        // If a sequence is already loaded in this instance, spawn a separate
        // xLights process for the package instead of replacing the current
        // show. Matches the Windows behavior where double-clicking an xsqz
        // launches a fresh instance with the package as its show folder.
        // Falls back to in-place handling if we can't resolve the bundle
        // (e.g. running unbundled).
        if (frame->IsSequenceLoaded() && SpawnNewXLightsInstance(fileName)) {
            return;
        }

        SequencePackage xsqPkg(std::filesystem::path(fileName.ToStdString()),
                               frame->GetShowDirectory(), frame->GetSeqXmlFileName().ToStdString(), &frame->AllModels);

        if (xsqPkg.IsPkg()) {
            xsqPkg.Extract();
            xsqPkg.SetLeaveFiles(true);

            // find the sequence file
            const auto& xsqFile = xsqPkg.GetXsqFile();

            // temporarily set the show folder
            frame->SetReadOnlyMode(false);
            xLightsApp::showDir = xsqPkg.GetTempShowFolder();
            frame->SetDir(xLightsApp::showDir, false);

            // save the folder and we will remove it when we shutdown
            if (!xLightsApp::cleanupDir.empty()) {
                wxDir::Remove(xLightsApp::cleanupDir, wxPATH_RMDIR_RECURSIVE);
            }
            xLightsApp::cleanupDir = xsqPkg.GetTempDir();

            // tell xlights not to allow saving ... at least as much as possible
            frame->SetReadOnlyMode(true);

            // open the sequence
            const wxString file = wxString(xsqFile.string());
            frame->OpenSequence(file, nullptr);
        } else {
            spdlog::debug("Zip file did not contain sequence.");
        }
    } else {
        if (showDir != "" && showDir != frame->showDirectory) {
            wxString nsd = showDir;
            if (!ObtainAccessToURL(nsd)) {
                wxDirDialog dlg(frame, "Select Show Directory", nsd,  wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
                if (dlg.ShowModal() == wxID_OK) {
                    nsd = dlg.GetPath();
                }
                if (!ObtainAccessToURL(nsd)) {
                    return;
                }
            }
            frame->SetDir(nsd, false);
        }
        frame->OpenSequence(fileName, nullptr);
    }
}

// Finder can hand us several files back to back (two sequences double-clicked
// together, or a second one while the first is still opening), so more than one
// of these handlers can be queued at once. Every path below pumps the event
// queue - SetDir runs CloseSequence's "save changes?" prompt, the show-folder
// picker and the package progress are modal - and that pump dispatches the next
// queued handler *inside* the unfinished one, so OpenSequence/LoadSequencer ran
// against a show and AUI pane set the outer open was still tearing down. Run
// them strictly one at a time instead: a request that arrives mid-open is parked
// and drained once the outer one returns, never nested inside it.
static bool sMacOpenInProgress = false;
static std::vector<std::pair<wxString, wxString>> sDeferredMacOpens;

static void DispatchMacOpenFile(xLightsFrame* frame, const wxString& showDir, const wxString& fileName) {
    if (frame->IsSequenceBusy()) {
        spdlog::info("       MacOpenFiles deferred, {} is in progress: {}", frame->SequenceBusyReason(), fileName.ToStdString());
        frame->RunWhenSequenceNotBusy([frame, showDir, fileName] {
            DispatchMacOpenFile(frame, showDir, fileName);
        });
        return;
    }
    if (sMacOpenInProgress) {
        sDeferredMacOpens.emplace_back(showDir, fileName);
        spdlog::info("       MacOpenFiles deferred, an open is already in progress: {}", fileName.ToStdString());
        return;
    }
    // Scoped, so an escaping exception can't leave the flag set - that would
    // silently stop every later Finder open for the rest of the session.
    struct InProgress {
        InProgress() { sMacOpenInProgress = true; }
        ~InProgress() { sMacOpenInProgress = false; sDeferredMacOpens.clear(); }
    } guard;

    DoMacOpenFile(frame, showDir, fileName);
    while (!sDeferredMacOpens.empty()) {
        auto next = sDeferredMacOpens.front();
        sDeferredMacOpens.erase(sDeferredMacOpens.begin());
        DoMacOpenFile(frame, next.first, next.second);
    }
}

void xLightsApp::MacOpenFiles(const wxArrayString &fileNames) {
    if (fileNames.empty()) {
        return;
    }
    wxString fileName = fileNames[0];
    spdlog::info("******* MacOpenFiles: {}", fileName.ToStdString());
    ObtainAccessToURL(fileName);

    wxString showDir = wxPathOnly(fileName);
    while (showDir != "" && !FileExists(showDir + "/" + "xlights_rgbeffects.xml")) {
        auto old = showDir;
        showDir = wxPathOnly(showDir);
        if (showDir == old) showDir = "";
    }

    if (__frame) {
        xLightsFrame* frame = __frame;
        frame->CallAfter([showDir, fileName, frame] {
            DispatchMacOpenFile(frame, showDir, fileName);
        });
    } else {
        spdlog::info("       No xLightsFrame");
    }
}
#endif

// --headless has no xLightsFrame/top-level window at all, so whatever the
// desktop's normal startup does to keep wx's font mapper from ever popping
// its "unknown encoding" dialog never runs. Without a human to click Yes/No,
// that dialog blocks the process forever — observed hanging for hours on
// real show sequences with an unusual Text/Shape font encoding. Forcing
// interactive=false makes wx fall back silently (that encoding's text may
// not render pixel-perfect) instead of blocking headless runs.
// Can OpenGL actually render a shader here?  Exactly the test ShaderEffect
// makes before it gives up and fills solid colour, asked up front so headless
// can react to the answer instead of producing a bad render.  Must be called
// after GLContextManager::Initialize; the queries need a current context, which
// is why they run through ExecuteOnGLThread (safe even when GL init failed -
// that is the case this exists to detect).
static bool HeadlessOpenGLCanRenderShaders() {
    if (getenv("XL_HEADLESS_NO_GL") != nullptr) {
        return false;
    }
    bool ok = false;
    GLContextManager::Instance().ExecuteOnGLThread([&]() {
        ok = OpenGLShaders::HasFramebufferObjects() && OpenGLShaders::HasShaderSupport();
    });
    return ok;
}

class HeadlessNonInteractiveFontMapper : public wxFontMapper {
public:
    bool GetAltForEncoding(wxFontEncoding encoding, wxNativeEncodingInfo* info,
                           const wxString& facename = wxEmptyString,
                           bool /*interactive*/ = true) override {
        return wxFontMapper::GetAltForEncoding(encoding, info, facename, false);
    }
    wxFontEncoding CharsetToEncoding(const wxString& charset,
                                     bool /*interactive*/ = true) override {
        return wxFontMapper::CharsetToEncoding(charset, false);
    }
};

#ifdef __WXMSW__
// xLights links as a SubSystem=Windows binary, so a shell that launches it is
// handed no stdout/stderr: --headless's per-sequence "Updated in" lines,
// --fseqcmp's report and the XL_RENDER_PROFILE / XL_GPU_STATS dumps all go
// nowhere, which silently makes the render diagnostics Windows-blind. Attach to
// the launching console instead (there is none under Explorer, so this is a
// no-op for normal GUI starts) and bind only the streams the caller has not
// already redirected, so `xLights --headless > out.txt` still gets its file.
static void AttachParentConsole()
{
    // Sample the handles first: AttachConsole fills in any that are unset, so
    // afterwards there is no way to tell "the caller redirected me" from "the
    // console just became my stdout" - and rebinding a redirected stream to
    // CONOUT$ would throw away the caller's file.
    auto preset = [](DWORD which) {
        HANDLE h = GetStdHandle(which);
        return h != nullptr && h != INVALID_HANDLE_VALUE;
    };
    const bool hadOut = preset(STD_OUTPUT_HANDLE);
    const bool hadErr = preset(STD_ERROR_HANDLE);
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        return;
    }
    // The CRT bound stdout/stderr at startup, before the console existed, so a
    // stream we now own needs reopening even though GetStdHandle looks healthy.
    FILE* f = nullptr;
    if (!hadOut) {
        freopen_s(&f, "CONOUT$", "w", stdout);
    }
    if (!hadErr) {
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
}
#endif

#ifdef __WXOSX__
// The generic wxListCtrl and wxTreeCtrl always write the selected row in black while they do not
// have the focus. In dark mode the row behind it is dark grey, so draw it in light grey.
class xlSelectionRenderer : public wxDelegateRendererNative
{
public:
    xlSelectionRenderer() :
        wxDelegateRendererNative(wxRendererNative::GetDefault())
    {
    }

    void DrawItemSelectionRect(wxWindow* win, wxDC& dc, const wxRect& rect, int flags = 0) override
    {
        if (!IsDarkMode() || (flags & wxCONTROL_SELECTED) == 0 || (flags & wxCONTROL_FOCUSED) != 0) {
            wxDelegateRendererNative::DrawItemSelectionRect(win, dc, rect, flags);
            return;
        }
        wxDCBrushChanger brush(dc, wxBrush(wxColour(170, 170, 170)));
        wxDCPenChanger pen(dc, *wxTRANSPARENT_PEN);
        dc.DrawRectangle(rect);
    }
};
#endif

bool xLightsApp::OnInit()
{
#ifdef __WXOSX__
    // The first Get() makes the default renderer and would throw ours away if it came after Set().
    wxRendererNative::Get();
    wxRendererNative::Set(new xlSelectionRenderer());
#endif
#ifdef __WXMSW__
    AttachParentConsole();
#endif
    // Detected straight from argv rather than from wxCmdLineParser because a
    // parse failure has to be reported before the parser can tell us the mode.
    bool headlessArg = false;
    for (int i = 1; i < argc; ++i) {
        const wxString a(argv[i]);
        if (a == "--headless" || a == "-hl") {
            headlessArg = true;
            break;
        }
    }

#ifdef __APPLE__
    // A headless render must not pop a Dock icon or steal focus. The app bundle
    // launches as a foreground (Regular) app, so demote to a background app as
    // early as possible — before the rest of startup — when --headless is on the
    // command line. (Re-asserted in the --headless branch below.)
    if (headlessArg) {
        SetHeadlessNoDock();
    }
#endif
    SetMainThreadId();
    InitialiseLogging(false);

    AppCallbacks::SetPostToMainThread([](std::function<void()> fn) {
        wxTheApp->CallAfter(std::move(fn));
    });
    AppCallbacks::SetHandleUnhandledException([] {
        wxTheApp->OnUnhandledException();
    });
    AppCallbacks::SetSetupThreadCrashHandler([] {
        xlCrashHandler::SetupCrashHandlerForNonWxThread();
    });

#ifdef __APPLE__
    // MetricKit (macOS 12+): payloads land in {logfile parent}/Diagnostics/
    // and AddDebugFilesToReport sweeps them into the next crash zip.
    StartMetricKitCollection(
        (GetLogFilePath().parent_path() / "Diagnostics").string());
#endif

    spdlog::info("******* OnInit: XLights started.");
#ifdef __WXGTK__
    // On Linux (GTK), wxWidgets 3.3 defaults to EGL for GL canvases (even on X11).
    // EGL surface creation fails in virtual GPU environments (virgl/Parallels, QEMU).
    // Force GLX, which works reliably over XWayland and native X11. GTK is forced to
    // the X11 backend via GDK_BACKEND=x11 in main() so wxWidgets won't override this
    // back to EGL for Wayland sessions.
    wxGLCanvasUnix::PreferGLX();
#endif
#if wxUSE_GLCANVAS_EGL
    // this is only needed if using the EGL canvas as it's necessary to initialize the
    // GL attributes and pixel formats.  Likely a bug in the EGL implementation,
    // but not really sure.   In anycase, it's not needed on any of our "normal"
    // platforms.  It's only needed if building on an EGL based Linux distribution.
    wxGLApp::OnInit();
#endif

    wxTheApp->SetAppName("xLights");
    SetIsxLights(true);
    GetResourcesDirectory(); // bootstrap GetResourcesDir() with wx-dependent path lookup
    InitializeXLightsConfig();
    DumpConfig();

    // Point VAMP_PATH at the per-user plugin dir + standard location before any
    // Vamp plugin is loaded (xLights doesn't bundle the GPL/AGPL plugin pack).
    ConfigureVampPath();

#ifdef __WXMSW__
    if (!IsSuppressDarkMode()) {
        MSWEnableDarkMode();
    }
#endif

    // Stash the remembered show folder so show-folder special.options is applied
    // before the frame is constructed. InitialiseLogging() only knew the exe folder;
    // this re-applies logger levels now that the show folder is known.
    {
        wxString lastDir;
        if (GetXLightsConfig()->Read("LastDir", &lastDir) && !lastDir.IsEmpty()) {
            SpecialOptions::StashShowDir(lastDir.ToStdString());
            SpecialOptions::GetOption("", ""); // reset cache to pick up show folder
            ApplyLoggingSpecialOptions();
        }
    }

    int id = (int)wxThread::GetCurrentId();
    spdlog::info("Main thread id: 0x{:x} or {}", id, id);

#ifdef _MSC_VER
	_CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_DEBUG);
	_CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_DEBUG);
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_DEBUG);
#ifdef VISUALSTUDIO_MEMORYLEAKDETECTION
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_CHECK_ALWAYS_DF | _CRTDBG_LEAK_CHECK_DF);
#endif
#endif

//check for options on command line: -DJ
//TODO: maybe use wxCmdLineParser instead?
//do this before instantiating xLightsFrame so it can use info gathered here
    wxString info;

    static const wxCmdLineEntryDesc cmdLineDesc [] =
    {
        { wxCMD_LINE_SWITCH, "h", "help", "displays help on the command line parameters", wxCMD_LINE_VAL_NONE, wxCMD_LINE_OPTION_HELP },
        { wxCMD_LINE_SWITCH, "r", "render", "render files and exit"},
        { wxCMD_LINE_SWITCH, "hl", "headless", "render sequence(s) to fseq with no window and exit" },
        { wxCMD_LINE_SWITCH, "fc", "fseqcmp", "compare two .fseq files channel-for-channel and exit (0=identical)" },
        { wxCMD_LINE_SWITCH, "fh", "fseqhash", "print a stable content hash of each .fseq (per-model with -s) and exit; ignores the header's per-run uniqueId" },
        { wxCMD_LINE_SWITCH, "st", "shadertranslate", "assemble every .fs shader in the show dir to GLSL (spike) and exit" },
        { wxCMD_LINE_SWITCH, "cs", "checksequence", "run check sequence and exit" },
        { wxCMD_LINE_OPTION, "m", "media", "specify media directory"},
        { wxCMD_LINE_OPTION, "s", "show", "specify show directory" },
        { wxCMD_LINE_SWITCH, "q", "quiet", "log command line notices (show directory, files loaded) instead of showing them in a dialog" },
        { wxCMD_LINE_OPTION, "od", "outputdir", "output dir for rendered fseq files (-r / --headless); default: show's configured fseq folder" },
        { wxCMD_LINE_SWITCH, "w", "wipe", "wipe settings clean" },
        { wxCMD_LINE_SWITCH, "o", "on", "turn on output to lights" },
        { wxCMD_LINE_SWITCH, "a", "aport", "turn on xFade A port" },
        { wxCMD_LINE_SWITCH, "b", "bport", "turn on xFade B port" },
#ifdef __LINUX__
        { wxCMD_LINE_SWITCH, "x", "xschedule", "run xschedule" },
        { wxCMD_LINE_SWITCH, "xs", "xsmsdaemon", "run xsmsdaemon" },
        { wxCMD_LINE_SWITCH, "c", "xcapture", "run xcapture" },
        { wxCMD_LINE_SWITCH, "f", "xfade", "run xfade" },
        { wxCMD_LINE_SWITCH, "n", "xscanner", "run xscanner" },
#endif
        { wxCMD_LINE_PARAM, "", "", "sequence file", wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_PARAM_MULTIPLE},
        { wxCMD_LINE_NONE }
    };

// Add option to run xutils via xlights on linux (for AppImage usage)
#ifdef __LINUX__
       int run_xsmsdaemon = FALSE;
       int run_xschedule = FALSE;
       int run_xcapture = FALSE;
       int run_xfade = FALSE;
       int run_xscanner = FALSE;
       wxFileName f(wxStandardPaths::Get().GetExecutablePath());
       wxString appPath(f.GetPath());
       wxString cmdlineC(appPath + wxT("/xCapture"));
       wxString cmdlineS(appPath + wxT("/xSchedule"));
       wxString cmdlineF(appPath + wxT("/xFade"));
       wxString cmdlineM(appPath + wxT("/xSMSDaemon"));
       wxString cmdlineN(appPath + wxT("/xScanner"));
        for (int i=1; i< argc;i++) {
            if ((strncmp(argv[i].c_str(), "-xs", 3) == 0 && argv[i].size() == 3)|| strncmp(argv[i].c_str(), "-xsmsdaemon", 11) == 0) {
                run_xsmsdaemon = TRUE;
            } else if ((strncmp(argv[i].c_str(), "-x", 2) == 0 && argv[i].size() == 2) || strncmp(argv[i].c_str(), "-xschedule", 10) == 0) {
                run_xschedule = TRUE;
            } else if ((strncmp(argv[i].c_str(), "-c", 2) == 0 && argv[i].size() == 2) || strncmp(argv[i].c_str(), "-xcapture", 9) == 0) {
                run_xcapture = TRUE;
            } else if ((strncmp(argv[i].c_str(), "-f", 2) == 0 && argv[i].size() == 2) || strncmp(argv[i].c_str(), "-xfade", 6) == 0) {
                run_xfade = TRUE;
            } else if ((strncmp(argv[i].c_str(), "-n", 2) == 0 && argv[i].size() == 2) || strncmp(argv[i].c_str(), "-xscanner", 9) == 0) {
                run_xscanner = TRUE;
            } else {
                cmdlineS += wxT(" ");
                cmdlineS += wxString::FromUTF8(argv[i]);
                cmdlineC += wxT(" ");
                cmdlineC += wxString::FromUTF8(argv[i]);
                cmdlineF += wxT(" ");
                cmdlineF += wxString::FromUTF8(argv[i]);
                cmdlineM += wxT(" ");
                cmdlineM += wxString::FromUTF8(argv[i]);
                cmdlineN += wxT(" ");
                cmdlineN += wxString::FromUTF8(argv[i]);
            }
        }
        if (run_xschedule) {
            wxExecute(cmdlineS, wxEXEC_BLOCK,NULL,NULL);
            exit(0);
        } else if (run_xcapture) {
            wxExecute(cmdlineC, wxEXEC_BLOCK,NULL,NULL);
            exit(0);
        } else if (run_xfade) {
            wxExecute(cmdlineF, wxEXEC_BLOCK,NULL,NULL);
            exit(0);
        } else if (run_xsmsdaemon) {
            wxExecute(cmdlineM, wxEXEC_BLOCK,NULL,NULL);
            exit(0);
        } else if (run_xscanner) {
            wxExecute(cmdlineN, wxEXEC_BLOCK,NULL,NULL);
            exit(0);
        }
       // Set App Name for when running via appimage
       SetAppName(wxT("xLights"));
#endif

    int ab = 0;
    std::string readOnlyZipFile = "";

    wxCmdLineParser parser(cmdLineDesc, argc, argv);
    switch (parser.Parse()) {
    case -1:
        // help was given
        return false;
    case 0:
        if (parser.Found("w"))
        {
            spdlog::info("-w: Wiping settings");
            info += _("Wiping settings\n");
            WipeSettings();
        }
        if (parser.Found("s", &showDir)) {
            spdlog::info("-s: Show directory set to {}.", (const char*)showDir.c_str());
            wxString lastDir;
            GetXLightsConfig()->Read("LastDir", &lastDir);
            if (lastDir != showDir) {
                info += _("Setting show directory to ") + showDir + "\n";
                // re-apply logging with the command-line show dir overriding LastDir
                SpecialOptions::StashShowDir(showDir.ToStdString());
                SpecialOptions::GetOption("", "");
                ApplyLoggingSpecialOptions();
            }
        }

        if (parser.Found("a")) {
            spdlog::info("-a: A port enabled.");
            ab = 1;
        } else if (parser.Found("b")) {
            spdlog::info("-b: B port enabled.");
            ab = 2;
        }

        if (parser.Found("m", &mediaDir)) {
            spdlog::info("-m: Media directory set to {}.", (const char*)mediaDir.c_str());
            info += _("Setting media directory to ") + mediaDir + "\n";
        } else if (!showDir.IsNull()) {
            mediaDir = showDir;
        }
        // Expand any glob patterns (containing '*' or '?') in the positional
        // parameters. On macOS/Linux the shell usually expands these before we
        // ever see them, but quoted patterns - and Windows, whose shells don't
        // glob - arrive here literally. This lets "xLights --headless *.xsq" (or
        // a quoted "*.xsq") render every matching sequence in one run. Mirrors
        // the -r glob handling. Scoped in braces so the switch's other case
        // labels can jump past the paramFiles construction.
        {
        wxArrayString paramFiles;
        for (size_t x = 0; x < parser.GetParamCount(); x++) {
            wxString param = parser.GetParam(x);
            if (param.Contains("*") || param.Contains("?")) {
                wxFileName patternFn(param);
                wxString patternDir = patternFn.GetPath();
                if (patternDir.IsEmpty()) {
                    patternDir = wxGetCwd();
                }
                // Glob runs before the show dir's sandbox access is obtained, so
                // wxDir enumeration would otherwise fail on macOS. Activate the
                // security-scoped bookmark for the pattern dir first.
                ObtainAccessToURL(patternDir.ToStdString(), false);
                wxArrayString matches;
                GetAllFilesInDir(patternDir, matches, patternFn.GetFullName());
                if (matches.IsEmpty()) {
                    spdlog::warn("No files matched command line pattern: {}.", (const char*)param.c_str());
                    info += _("No files matched pattern ") + param + "\n";
                } else {
                    matches.Sort();
                    for (const auto& m : matches) {
                        paramFiles.push_back(m);
                    }
                }
            } else {
                paramFiles.push_back(param);
            }
        }
        for (size_t x = 0; x < paramFiles.GetCount(); x++) {
            wxString sequenceFile = paramFiles[x];
            if (sequenceFile.Lower().EndsWith(".zip") || sequenceFile.Lower().EndsWith(".xsqz")) {
                spdlog::info("Sequence zip file passed on command line: {}.", (const char*)sequenceFile.c_str());
                info += _("Loading read only sequence ") + sequenceFile + "\n";
                readOnlyZipFile = sequenceFile;
			} else {
                if (sequenceFiles.Count() == 0) {
                    spdlog::info("Sequence file passed on command line: {}.", (const char*)sequenceFile.c_str());
                    info += _("Loading sequence ") + sequenceFile + "\n";
                }
                if (showDir.IsNull()) {
                    showDir = wxPathOnly(sequenceFile);
                    while (showDir != "" && !FileExists(showDir + "/" + "xlights_rgbeffects.xml")) {
                        wxString old = showDir;
                        showDir = wxPathOnly(showDir);
                        if (showDir == old)
                            showDir = "";
                    }
                }
                sequenceFiles.push_back(sequenceFile);
            }
        }
        } // end paramFiles scope

        if (readOnlyZipFile != "" && sequenceFiles.Count() > 0) {
            // illegal combination of files
            info += _("Illegal combination of files. Load of zip file will take priority.\n");
            sequenceFiles.Clear();
        }

        if (!parser.Found("cs") && !parser.Found("r") && !parser.Found("o") && !parser.Found("hl") && !parser.Found("fc") && !parser.Found("fh") && !parser.Found("st") && !info.empty() && readOnlyZipFile == "")
        {
            if (parser.Found("q")) {
                spdlog::info("Command line notices (dialog suppressed by -q):\n{}", (const char*)info.c_str());
            } else {
                wxMessageBox(info, "Information", wxICON_INFORMATION | wxOK); // pre-frame: callback not yet registered
            }
        }
        break;
    default:
        // Same trap as the font mapper dialog above: --headless has no window and
        // no human to click OK, so a modal here blocks the process forever rather
        // than failing. Log and exit non-zero so scripts and CI see the error.
        if (headlessArg) {
            spdlog::error("--headless: unrecognized command line parameters");
        } else {
            wxMessageBox(_("Unrecognized command line parameters"), "Error", wxICON_ERROR | wxOK); // pre-frame: callback not yet registered
        }
        return false;
    }

    bool renderOnlyMode = false;
    if (readOnlyZipFile == "" &&  parser.Found("r")) {
        spdlog::info("-r: Render mode is ON");
        renderOnlyMode = true;
    }

    wxFileName xsqFile;

    // opening a zip file with hopefully a packaged sequence in it and then disabling all saving
    if (readOnlyZipFile != "") {
        // this is not allowed
        renderOnlyMode = false;

        SequencePackage xsqPkg(std::filesystem::path(readOnlyZipFile), "", "", nullptr);

        if (xsqPkg.IsPkg()) {
            xsqPkg.Extract();
            xsqPkg.SetLeaveFiles(true);

            // find the sequence file
            xsqFile = wxFileName(xsqPkg.GetXsqFile().string());

            // temporarily set the show folder
            showDir = xsqPkg.GetTempShowFolder();

            spdlog::info("xsqz IsPkg={} IsValid={} tempShowFolder='{}' tempDir='{}' xsqFile='{}'",
                xsqPkg.IsPkg(), xsqPkg.IsValid(),
                showDir.ToStdString(),
                xsqPkg.GetTempDir(),
                xsqFile.GetFullPath().ToStdString());

            // if the package includes xlights_rgbeffects.xml, point the frame constructor
            // at the extracted show folder so it loads it directly (avoids a second SetDir)
            if (!showDir.IsEmpty()) {
                xLightsApp::showDir = showDir;
            }

            // save the temp dir root so it gets cleaned up on shutdown
            cleanupDir = xsqPkg.GetTempDir();

        } else {
            spdlog::debug("Zip file did not contain sequence.");
            readOnlyZipFile = "";
        }
    }

    // ---- shader-translation spike: run every .fs in the show dir through the
    // real ParseShaderFromSource/ShaderConfig assembly and dump the resulting
    // GLSL to <showdir>/_xlate/<name>.frag, so an external glslang+SPIRV-Cross
    // pass can measure how much of the corpus translates to SPIR-V/MSL. No window.
    if (parser.Found("st")) {
        std::string dir = showDir.ToStdString();
        ObtainAccessToURL(dir, true);
        std::string outDir = dir + "/_xlate";
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        wxArrayString files;
        GetAllFilesInDir(showDir, files, "*.fs");
        files.Sort();
        int total = 0, assembled = 0, parseFail = 0, nativeOk = 0, nativeFail = 0;
        for (const auto& fpath : files) {
            total++;
            std::ifstream in(fpath.ToStdString(), std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            const std::string src = ss.str();
            const std::string base = wxFileName(fpath).GetName().ToStdString();
            ShaderConfig* cfg = ShaderEffect::ParseShaderFromSource(fpath.ToStdString(), src, nullptr);
            if (cfg == nullptr) {
                parseFail++;
                printf("PARSEFAIL\t%s\n", base.c_str());
                continue;
            }
            std::ofstream out(outDir + "/" + base + ".frag", std::ios::binary);
            out << cfg->GetCode();
            out.close();
            assembled++;
#ifdef __APPLE__
            std::string terr;
            if (ShaderTranslate::ValidateRenderPipeline(ShaderEffect::GetNativeVertexShaderSource(), cfg->GetCode(), terr)) {
                nativeOk++;
            } else {
                nativeFail++;
                printf("NATIVEFAIL\t%s\t%s\n", base.c_str(), terr.substr(0, 160).c_str());
            }
#endif
            delete cfg;
        }
        printf("shadertranslate: %d .fs found, %d assembled -> %s, %d parse-fail\n",
               total, assembled, outDir.c_str(), parseFail);
        printf("native VS+FS -> MTLRenderPipelineState: %d ok, %d fail (of %d assembled)\n",
               nativeOk, nativeFail, assembled);
        std::exit(0);
    }

    // ---- fseq content hash: a stable fingerprint of what a render produced,
    // for golden manifests. Hashes the decoded full-width channel data (robust
    // to sparse vs non-sparse layout) plus frame count / step time, and never
    // the header's per-run uniqueId, so identical renders hash identically.
    // With -s, also prints one hash per non-group model's channel range so a
    // mismatch names the model. Exit 0 = every file hashed, 2 = bad args/open.
    if (parser.Found("fh")) {
#ifdef __APPLE__
        SetHeadlessNoDock();
#endif
        if (sequenceFiles.IsEmpty()) {
            printf("--fseqhash requires at least one .fseq file argument\n");
            std::exit(2);
        }
        std::unique_ptr<HeadlessRenderContext> hashShow;
        if (!showDir.IsEmpty()) {
            ObtainAccessToURL(showDir.ToStdString(), false);
            auto c = std::make_unique<HeadlessRenderContext>();
            std::list<std::string> mf;
            if (c->LoadShowFolder(showDir.ToStdString(), mf)) {
                hashShow = std::move(c);
            } else {
                printf("--fseqhash: could not load show '%s'; per-model hashes skipped\n", showDir.ToStdString().c_str());
            }
        }
        constexpr uint64_t FNV_OFFSET = 1469598103934665603ULL;
        constexpr uint64_t FNV_PRIME = 1099511628211ULL;
        // FNV-1a over 8-byte lanes (little-endian load) so a big show hashes in
        // seconds; the tail falls back to bytes. Not cryptographic - it only
        // has to notice change.
        auto fnv = [&](uint64_t h, const uint8_t* d, size_t n) {
            size_t i = 0;
            for (; i + 8 <= n; i += 8) {
                uint64_t w;
                memcpy(&w, d + i, 8);
                h = (h ^ w) * FNV_PRIME;
                h ^= h >> 29;
            }
            for (; i < n; ++i) {
                h = (h ^ d[i]) * FNV_PRIME;
            }
            return h;
        };
        auto fnvU64 = [&](uint64_t h, uint64_t v) {
            uint8_t b[8];
            for (int i = 0; i < 8; ++i) b[i] = (uint8_t)(v >> (8 * i));
            return fnv(h, b, 8);
        };
        int rc = 0;
        for (const auto& wxp : sequenceFiles) {
            const std::string path = wxp.ToStdString();
            ObtainAccessToURL(path, false);
            std::unique_ptr<FSEQFile> f(FSEQFile::openFSEQFile(path));
            if (!f) {
                printf("--fseqhash: could not open %s\n", path.c_str());
                rc = 2;
                continue;
            }
            f->setReadPattern(FSEQFile::ReadPattern::Bulk);
            const uint32_t maxCh = (uint32_t)f->getMaxChannel();
            const uint64_t frames = f->getNumFrames();
            std::vector<std::pair<uint32_t, uint32_t>> rng{ { 0, maxCh } };
            f->prepareRead(rng);

            struct MR { std::string name; uint32_t first; uint32_t last; uint64_t h; };
            std::vector<MR> models;
            if (hashShow) {
                for (auto it = hashShow->AllModels.begin(); it != hashShow->AllModels.end(); ++it) {
                    Model* m = it->second;
                    if (m == nullptr || m->GetDisplayAs() == DisplayAsType::ModelGroup) continue;
                    const uint32_t first = m->GetFirstChannel();
                    const uint32_t cc = m->GetChanCount();
                    if (cc == 0 || first >= maxCh) continue;
                    models.push_back({ it->first, first, (uint32_t)std::min<uint64_t>((uint64_t)first + cc, maxCh), FNV_OFFSET });
                }
            }
            uint64_t h = fnvU64(fnvU64(fnvU64(FNV_OFFSET, frames), maxCh), (uint64_t)f->getStepTime());
            std::vector<uint8_t> buf(maxCh, 0);
            for (uint64_t fr = 0; fr < frames; ++fr) {
                std::fill(buf.begin(), buf.end(), 0);
                FSEQFile::FrameData* d = f->getFrame((uint32_t)fr);
                if (d == nullptr || !d->readFrame(buf.data(), maxCh)) f->noteReadFailed();
                delete d;
                h = fnv(h, buf.data(), maxCh);
                for (auto& m : models) {
                    m.h = fnv(m.h, buf.data() + m.first, m.last - m.first);
                }
            }
            if (f->readFailed()) {
                printf("--fseqhash: some frames of %s could not be read\n", path.c_str());
                rc = 2;
                continue;
            }
            std::string base = path;
            const size_t slash = base.find_last_of("/\\");
            if (slash != std::string::npos) base = base.substr(slash + 1);
            printf("%s  frames=%llu channels=%u step=%d  %016llx\n", base.c_str(),
                   (unsigned long long)frames, maxCh, f->getStepTime(), (unsigned long long)h);
            std::sort(models.begin(), models.end(), [](const MR& a, const MR& b) { return a.name < b.name; });
            for (const auto& m : models) {
                printf("  model %s  %016llx\n", m.name.c_str(), (unsigned long long)m.h);
            }
        }
        fflush(stdout);
        std::exit(rc);
    }

    // ---- fseq comparison utility: decode two .fseq files to full-width
    // per-channel frames (robust to sparse vs non-sparse layout) and report
    // any differing channel samples. Used to prove headless renders match the
    // desktop render. No window.
    if (parser.Found("fc")) {
#ifdef __APPLE__
        // Run as a background app: no Dock icon, no focus stealing, so a
        // background render doesn't disrupt the desktop.
        SetHeadlessNoDock();
#endif
        if (sequenceFiles.GetCount() != 2) {
            printf("--fseqcmp requires exactly two .fseq file arguments (got %u)\n",
                   (unsigned)sequenceFiles.GetCount());
            std::exit(2);
        }
        const std::string pa = sequenceFiles[0].ToStdString();
        const std::string pb = sequenceFiles[1].ToStdString();
        // Restore security-scoped access (sandboxed builds) before the raw
        // fopen inside openFSEQFile.
        ObtainAccessToURL(pa, false);
        ObtainAccessToURL(pb, false);
        std::unique_ptr<FSEQFile> fa(FSEQFile::openFSEQFile(pa));
        std::unique_ptr<FSEQFile> fb(FSEQFile::openFSEQFile(pb));
        if (!fa || !fb) {
            printf("--fseqcmp: could not open %s\n", (!fa ? pa.c_str() : pb.c_str()));
            std::exit(2);
        }
        // both files are walked front to back, frame for frame
        fa->setReadPattern(FSEQFile::ReadPattern::Bulk);
        fb->setReadPattern(FSEQFile::ReadPattern::Bulk);
        const uint32_t maxCh = std::max((uint32_t)fa->getMaxChannel(), (uint32_t)fb->getMaxChannel());
        const uint32_t frames = (uint32_t)std::min(fa->getNumFrames(), fb->getNumFrames());
        printf("A %s: %llu frames, maxCh %u, step %d\n", pa.c_str(),
               (unsigned long long)fa->getNumFrames(), (unsigned)fa->getMaxChannel(), fa->getStepTime());
        printf("B %s: %llu frames, maxCh %u, step %d\n", pb.c_str(),
               (unsigned long long)fb->getNumFrames(), (unsigned)fb->getMaxChannel(), fb->getStepTime());
        std::vector<std::pair<uint32_t, uint32_t>> rng{ { 0, maxCh } };
        fa->prepareRead(rng);
        fb->prepareRead(rng);
        std::vector<uint8_t> ba(maxCh, 0), bb(maxCh, 0);
        std::vector<uint32_t> chDiffFrames(maxCh, 0); // per-channel: # frames that differ
        std::vector<uint8_t> chMaxDiff(maxCh, 0);     // per-channel: max |A-B|
        uint64_t diffSamples = 0, diff1 = 0, diffSmall = 0, diffBig = 0;
        int maxAbsDiff = 0;
        long firstFrame = -1;
        uint32_t firstCh = 0;
        // Optional: dump A vs B for one channel across frames (env, 1-based).
        const char* dumpEnv = getenv("XL_FSEQCMP_DUMPCH");
        const uint32_t dumpCh = dumpEnv ? (uint32_t)strtoul(dumpEnv, nullptr, 10) : 0;
        // Optional frame window "first[-last]" (inclusive) for the channel dump
        // and the PNG dump. Without it the channel dump keeps its historical
        // first-80-frames behaviour, which cannot reach a divergence that starts
        // thousands of frames in.
        uint32_t rangeFirst = 0;
        uint32_t rangeLast = 0;
        bool haveRange = false;
        if (const char* re = getenv("XL_FSEQCMP_RANGE")) {
            char* endp = nullptr;
            rangeFirst = (uint32_t)strtoul(re, &endp, 10);
            rangeLast = rangeFirst;
            if (endp != nullptr && *endp == '-') {
                rangeLast = (uint32_t)strtoul(endp + 1, nullptr, 10);
            }
            if (rangeLast < rangeFirst) {
                std::swap(rangeFirst, rangeLast);
            }
            haveRange = true;
        }
        // Optional: rasterise one model's render buffer to PNG for each frame in
        // XL_FSEQCMP_RANGE, as an A | B | amplified-diff strip. Numbers localize
        // a divergence to a channel; a picture shows its shape (a rotation
        // blowing up, a row off by one, one hot pixel), which is usually the
        // faster route to the mechanism.
        const char* pngModelEnv = getenv("XL_FSEQCMP_PNG");
        const std::string pngModel = pngModelEnv != nullptr ? pngModelEnv : "";
        const char* pngDirEnv = getenv("XL_FSEQCMP_PNGDIR");
        const std::string pngDir = pngDirEnv != nullptr ? pngDirEnv : ".";
        // Frames held back for the PNG pass. Bounded so a careless range cannot
        // balloon into gigabytes on a 190k-channel show.
        constexpr size_t MAX_PNG_FRAMES = 64;
        std::vector<std::pair<uint32_t, std::pair<std::vector<uint8_t>, std::vector<uint8_t>>>> pngFrames;
        // Optional: report the differing FRAME ranges (env) - the temporal
        // shape localizes window/state bugs the way per-model localizes rows.
        const bool dumpFrames = getenv("XL_FSEQCMP_FRAMES") != nullptr;
        std::vector<uint32_t> frameDiffs;
        if (dumpFrames) frameDiffs.assign(frames, 0);
        std::vector<std::pair<uint8_t, uint8_t>> series;
        if (dumpCh != 0 && dumpCh <= maxCh) series.reserve(frames);
        for (uint32_t fr = 0; fr < frames; ++fr) {
            std::fill(ba.begin(), ba.end(), 0);
            std::fill(bb.begin(), bb.end(), 0);
            FSEQFile::FrameData* da = fa->getFrame(fr);
            FSEQFile::FrameData* db = fb->getFrame(fr);
            if (da == nullptr || !da->readFrame(ba.data(), maxCh)) fa->noteReadFailed();
            if (db == nullptr || !db->readFrame(bb.data(), maxCh)) fb->noteReadFailed();
            delete da;
            delete db;
            for (uint32_t c = 0; c < maxCh; ++c) {
                if (ba[c] != bb[c]) {
                    ++diffSamples;
                    int d = std::abs((int)ba[c] - (int)bb[c]);
                    if (d > maxAbsDiff) maxAbsDiff = d;
                    if (d == 1) ++diff1;
                    else if (d <= 4) ++diffSmall;
                    else ++diffBig;
                    if (firstFrame < 0) { firstFrame = (long)fr; firstCh = c; }
                    ++chDiffFrames[c];
                    if (d > chMaxDiff[c]) chMaxDiff[c] = (uint8_t)std::min(d, 255);
                    if (dumpFrames) ++frameDiffs[fr];
                }
            }
            if (dumpCh != 0 && dumpCh <= maxCh) series.emplace_back(ba[dumpCh - 1], bb[dumpCh - 1]);
            if (!pngModel.empty() && haveRange && fr >= rangeFirst && fr <= rangeLast &&
                pngFrames.size() < MAX_PNG_FRAMES) {
                pngFrames.emplace_back(fr, std::make_pair(ba, bb));
            }
        }
        if (fa->readFailed() || fb->readFailed()) {
            for (const auto* f : { fa.get(), fb.get() }) {
                if (f->readFailed()) printf("--fseqcmp: some frames of %s could not be read\n", f->getFilename().c_str());
            }
            fflush(stdout);
            std::exit(2);
        }
        // Loaded at most once and shared by the PNG dump and the per-model
        // channel mapping below - LoadShowFolder is seconds, not free.
        std::unique_ptr<HeadlessRenderContext> showCtx;
        bool showLoadFailed = false;
        auto getShow = [&]() -> HeadlessRenderContext* {
            if (showCtx) {
                return showCtx.get();
            }
            if (showLoadFailed || showDir.IsEmpty()) {
                return nullptr;
            }
            ObtainAccessToURL(showDir.ToStdString(), false);
            auto c = std::make_unique<HeadlessRenderContext>();
            std::list<std::string> mf;
            if (!c->LoadShowFolder(showDir.ToStdString(), mf)) {
                showLoadFailed = true;
                return nullptr;
            }
            showCtx = std::move(c);
            return showCtx.get();
        };

        if (dumpFrames && diffSamples > 0) {
            printf("\ndiffering frame ranges (frame:samples):\n");
            long rs = -1; uint64_t rsum = 0;
            for (uint32_t fr = 0; fr <= frames; ++fr) {
                bool d = fr < frames && frameDiffs[fr] > 0;
                if (d) { if (rs < 0) { rs = fr; rsum = 0; } rsum += frameDiffs[fr]; }
                else if (rs >= 0) { printf("  %ld-%u  (%llu samples)\n", rs, fr - 1, (unsigned long long)rsum); rs = -1; }
            }
        }
        if (dumpCh != 0 && !series.empty()) {
            const uint32_t dfirst = haveRange ? rangeFirst : 0;
            const uint32_t dlast = haveRange ? rangeLast : 79;
            printf("\nchannel %u  A vs B (frames %u-%u; * = differ):\n", dumpCh, dfirst,
                   (uint32_t)std::min<uint64_t>(dlast, series.size() - 1));
            for (uint32_t fr = dfirst; fr < series.size() && fr <= dlast; ++fr) {
                printf("  fr %5u  A=%3u  B=%3u  %s\n", fr, series[fr].first, series[fr].second,
                       series[fr].first != series[fr].second ? "*" : "");
            }
        }

        if (!pngModel.empty()) {
            if (!haveRange) {
                printf("\nXL_FSEQCMP_PNG needs XL_FSEQCMP_RANGE=<first>[-<last>] to pick frames\n");
            } else if (showDir.IsEmpty()) {
                printf("\nXL_FSEQCMP_PNG needs -s <showdir> to resolve the model's buffer\n");
            } else {
                HeadlessRenderContext* ctx = getShow();
                Model* m = ctx != nullptr ? ctx->AllModels[pngModel] : nullptr;
                if (m == nullptr) {
                    printf("\nXL_FSEQCMP_PNG: model '%s' not found in %s\n", pngModel.c_str(),
                           showDir.ToStdString().c_str());
                } else {
                    wxInitAllImageHandlers();
                    ObtainAccessToURL(pngDir, true);
                    std::vector<NodeBaseClassPtr> nodes;
                    int bw = 0;
                    int bh = 0;
                    m->InitRenderBufferNodes("Default", "2D", "None", nodes, bw, bh, 0);
                    if (bw <= 0 || bh <= 0 || nodes.empty()) {
                        printf("\nXL_FSEQCMP_PNG: model '%s' has no usable render buffer\n", pngModel.c_str());
                    } else {
                        // Buffer Y is bottom-up; images are top-down.
                        auto plot = [&](const std::vector<uint8_t>& buf, wxImage& img) {
                            img.Create(bw, bh);
                            for (const auto& n : nodes) {
                                const uint32_t ac = n->ActChan;
                                const uint32_t cc = n->GetChanCount();
                                if (cc == 0 || ac >= maxCh) {
                                    continue;
                                }
                                auto at = [&](uint32_t k) -> uint8_t {
                                    const uint32_t i = ac + k;
                                    return (k < cc && i < maxCh) ? buf[i] : 0;
                                };
                                const uint8_t r = at(0);
                                const uint8_t g = cc > 1 ? at(1) : r;
                                const uint8_t b = cc > 2 ? at(2) : r;
                                for (const auto& c : n->Coords) {
                                    if (c.bufX < 0 || c.bufX >= bw || c.bufY < 0 || c.bufY >= bh) {
                                        continue;
                                    }
                                    img.SetRGB(c.bufX, bh - 1 - c.bufY, r, g, b);
                                }
                            }
                        };
                        // Scale small buffers up so single pixels are visible.
                        const int scale = std::max(1, 320 / std::max(bw, bh));
                        const int gap = 2;
                        std::string safe = pngModel;
                        for (char& ch : safe) {
                            if (!isalnum((unsigned char)ch)) {
                                ch = '_';
                            }
                        }
                        int written = 0;
                        for (const auto& f : pngFrames) {
                            wxImage ia;
                            wxImage ib;
                            plot(f.second.first, ia);
                            plot(f.second.second, ib);
                            // Amplified |A-B|: any nonzero delta floors at 64 so a
                            // one-step difference is still visible next to a 255.
                            wxImage id(bw, bh);
                            for (int y = 0; y < bh; ++y) {
                                for (int x = 0; x < bw; ++x) {
                                    unsigned char d[3];
                                    for (int k = 0; k < 3; ++k) {
                                        const int va = k == 0 ? ia.GetRed(x, y) : (k == 1 ? ia.GetGreen(x, y) : ia.GetBlue(x, y));
                                        const int vb = k == 0 ? ib.GetRed(x, y) : (k == 1 ? ib.GetGreen(x, y) : ib.GetBlue(x, y));
                                        const int diff = std::abs(va - vb);
                                        d[k] = (unsigned char)(diff == 0 ? 0 : std::max(64, std::min(255, diff * 4)));
                                    }
                                    id.SetRGB(x, y, d[0], d[1], d[2]);
                                }
                            }
                            wxImage strip(bw * 3 + gap * 2, bh);
                            strip.Paste(ia, 0, 0);
                            strip.Paste(ib, bw + gap, 0);
                            strip.Paste(id, (bw + gap) * 2, 0);
                            if (scale > 1) {
                                strip.Rescale(strip.GetWidth() * scale, strip.GetHeight() * scale,
                                              wxIMAGE_QUALITY_NEAREST);
                            }
                            const std::string path = pngDir + "/" + safe + "_fr" + std::to_string(f.first) + ".png";
                            if (strip.SaveFile(path, wxBITMAP_TYPE_PNG)) {
                                ++written;
                            } else {
                                printf("  failed to write %s\n", path.c_str());
                            }
                        }
                        printf("\nXL_FSEQCMP_PNG: wrote %d strip(s) [A | B | diff] for '%s' (%dx%d buffer) to %s\n",
                               written, pngModel.c_str(), bw, bh, pngDir.c_str());
                        if (pngFrames.size() >= MAX_PNG_FRAMES) {
                            printf("  (capped at %u frames; narrow XL_FSEQCMP_RANGE for more)\n",
                                   (unsigned)MAX_PNG_FRAMES);
                        }
                    }
                }
            }
        }
        if (diffSamples == 0) {
            printf("IDENTICAL: %u frames x %u channels match exactly\n", frames, maxCh);
        } else {
            const uint64_t total = (uint64_t)frames * maxCh;
            printf("DIFFER: %llu / %llu samples (%.2f%%); first at frame %ld channel %u\n",
                   (unsigned long long)diffSamples, (unsigned long long)total,
                   100.0 * (double)diffSamples / (double)total, firstFrame, firstCh);
            printf("  magnitude: maxAbsDiff=%d  |  d==1: %llu  d<=4: %llu  d>4: %llu\n",
                   maxAbsDiff, (unsigned long long)diff1,
                   (unsigned long long)diffSmall, (unsigned long long)diffBig);

            uint32_t diffChans = 0;
            for (uint32_t c = 0; c < maxCh; ++c) if (chDiffFrames[c]) ++diffChans;
            printf("  channels touched: %u / %u\n", diffChans, maxCh);

            // Map differing channels back to models (needs the show for channel
            // assignment). maxΔ>4 tends to be video (independent decode); ≤4 is
            // GPU-context float noise from shaders/Metal. Group rows overlap real
            // models so they're skipped (each channel belongs to one top-model).
            if (!showDir.IsEmpty()) {
                HeadlessRenderContext* mapCtxPtr = getShow();
                if (mapCtxPtr != nullptr) {
                    HeadlessRenderContext& mapCtx = *mapCtxPtr;
                    struct MS { std::string name; uint32_t s1; uint32_t e1; uint64_t dch; int mx; };
                    std::vector<MS> ms;
                    // Track union of channels owned by some model. Buffer/overlay
                    // models (ImportBuffer, HiddenRight, ...) can share channels, so
                    // per-model dch sums may exceed the distinct channel count.
                    std::vector<bool> owned(maxCh, false);
                    for (auto it = mapCtx.AllModels.begin(); it != mapCtx.AllModels.end(); ++it) {
                        Model* m = it->second;
                        if (m == nullptr || m->GetDisplayAs() == DisplayAsType::ModelGroup) continue;
                        const uint32_t f = m->GetFirstChannel();      // 0-based
                        const uint32_t cc = m->GetChanCount();
                        if (cc == 0) continue;
                        const uint32_t last = (uint32_t)std::min((uint64_t)f + cc, (uint64_t)maxCh);
                        uint64_t dch = 0;
                        int mx = 0;
                        for (uint32_t c = f; c < last; ++c) {
                            if (chDiffFrames[c]) { ++dch; if (chMaxDiff[c] > mx) mx = chMaxDiff[c]; owned[c] = true; }
                        }
                        if (dch > 0) { ms.push_back({ it->first, f + 1, f + cc, dch, mx }); }
                    }
                    std::sort(ms.begin(), ms.end(), [](const MS& a, const MS& b) {
                        if (a.mx != b.mx) return a.mx > b.mx;
                        return a.dch > b.dch;
                    });
                    printf("\nPer-model differences (worst first):\n");
                    printf("  %-5s  %-13s  %-19s  %s\n", "maxD", "diffCh/totCh", "channels(1-based)", "model");
                    for (auto& e : ms) {
                        char chc[48];
                        snprintf(chc, sizeof(chc), "%u-%u", e.s1, e.e1);
                        char dcc[32];
                        snprintf(dcc, sizeof(dcc), "%llu/%llu",
                                 (unsigned long long)e.dch, (unsigned long long)(e.e1 - e.s1 + 1));
                        printf("  %-5d  %-13s  %-19s  %s\n", e.mx, dcc, chc, e.name.c_str());
                    }
                    uint64_t leftover = 0;
                    for (uint32_t c = 0; c < maxCh; ++c) if (chDiffFrames[c] && !owned[c]) ++leftover;
                    if (leftover > 0) {
                        printf("  (%llu differing channels not owned by any model)\n",
                               (unsigned long long)leftover);
                    }
                } else {
                    printf("  (could not load show '%s' for model mapping)\n", showDir.ToStdString().c_str());
                }
            } else {
                printf("  (pass -s <showdir> to map differing channels to model names)\n");
            }

            // Frame-offset probe: shift A by k frames and see if the diff drops.
            // A sharp minimum at k!=0 = a systematic frame offset (a real bug);
            // min at 0 = the content genuinely differs per frame (video/shader).
            printf("\nframe-offset probe (subsampled mean |Δ| per frame):\n");
            {
                const uint32_t step = std::max<uint32_t>(1, frames / 200);
                std::vector<uint8_t> sa(maxCh, 0), sb(maxCh, 0);
                int bestShift = 0;
                double bestAvg = -1;
                for (int shift = -3; shift <= 3; ++shift) {
                    double sum = 0;
                    uint32_t n = 0;
                    for (uint32_t fr = 0; fr < frames; fr += step) {
                        const long fa2 = (long)fr + shift;
                        if (fa2 < 0 || fa2 >= (long)frames) continue;
                        std::fill(sa.begin(), sa.end(), 0);
                        std::fill(sb.begin(), sb.end(), 0);
                        FSEQFile::FrameData* da2 = fa->getFrame((uint32_t)fa2);
                        FSEQFile::FrameData* db2 = fb->getFrame(fr);
                        if (da2) { da2->readFrame(sa.data(), maxCh); delete da2; }
                        if (db2) { db2->readFrame(sb.data(), maxCh); delete db2; }
                        uint64_t s = 0;
                        for (uint32_t c = 0; c < maxCh; ++c) s += std::abs((int)sa[c] - (int)sb[c]);
                        sum += (double)s;
                        ++n;
                    }
                    const double avg = n ? sum / n : 0;
                    printf("  A shift %+d: %.0f%s\n", shift, avg, shift == 0 ? "   (aligned)" : "");
                    if (bestAvg < 0 || avg < bestAvg) { bestAvg = avg; bestShift = shift; }
                }
                if (bestShift != 0) {
                    printf("  --> min at shift %+d: looks like a %d-frame offset between the renders\n",
                           bestShift, bestShift);
                } else {
                    printf("  --> min at shift 0: content genuinely differs per frame (not an offset)\n");
                }
            }
        }
        std::exit(diffSamples == 0 ? 0 : 1);
    }

    // ---- Headless render: no window at all. Load the show + sequence(s),
    // render to fseq, and exit. Proof that xLightsShowContext carries a full
    // render without an xLightsFrame. See HeadlessRenderContext / AGENTS.md.
    if (parser.Found("hl")) {
        if (showDir.IsEmpty() || sequenceFiles.IsEmpty()) {
            spdlog::error("--headless requires a show directory (-s <dir>) and at least one sequence file");
            return false;
        }
#ifdef __APPLE__
        // Run as a background app: no Dock icon, no focus stealing, so a
        // background render doesn't disrupt the desktop.
        SetHeadlessNoDock();
#endif
        wxInitAllImageHandlers();
        // No window means no human to click through wx's "unknown encoding"
        // font dialog; force it to fail silently instead of blocking forever.
        wxFontMapperBase::Set(new HeadlessNonInteractiveFontMapper());
        // Initialize the offscreen GL context manager so ShaderEffect renders
        // (it has no CPU fallback — without this it fills solid colour). On
        // macOS this is self-contained CGL: no window, no worker thread, no
        // event loop. Empty params match the desktop frame (USE_GLES is off on
        // desktop). Metal-compute + GPURenderUtils self-initialize via static
        // ctors, so nothing else is needed for GPU-accelerated effects.
        if (getenv("XL_HEADLESS_NO_GL") == nullptr) {
            GLContextManager::InitParams glParams;
            GLContextManager::Instance().Initialize(glParams);
        } else {
            spdlog::warn("--headless: XL_HEADLESS_NO_GL set — skipping GL init (shaders will fall back to solid colour)");
        }
        // Text/Shape effects need a backend; same choice the GUI makes.
        RegisterPlatformTextDrawingContext();

        // Video decode backend: mirror the desktop's hardware-accel preference.
        // The flag defaults false, so without this headless picks FFmpeg while the
        // desktop picks AVFoundation (macOS) for the same file — different decoders
        // yield different frames and a large fseq divergence on video effects.
        {
            auto* cfg = GetXLightsConfig();
#ifdef __APPLE__
            bool hwVideo = true;
            cfg->Read("xLightsVideoReaderAccelerated", &hwVideo, true);
            if (getenv("XL_HEADLESS_NO_HWVIDEO") != nullptr) {
                hwVideo = false;
                spdlog::warn("--headless: XL_HEADLESS_NO_HWVIDEO set — hardware video decode disabled");
            }
            VideoReader::SetHardwareAcceleratedVideo(hwVideo);
            VideoReader::InitHWAcceleration();
#else
            bool hwVideo = true;
            int hwRenderer = 0;
            cfg->Read("xLightsVideoReaderAccelerated", &hwVideo, true);
            cfg->Read("xLightsVideoReaderRenderer", &hwRenderer, 0);
            if (getenv("XL_HEADLESS_NO_HWVIDEO") != nullptr) {
                hwVideo = false;
                spdlog::warn("--headless: XL_HEADLESS_NO_HWVIDEO set — hardware video decode disabled");
            }
            VideoReader::SetHardwareAcceleratedVideo(hwVideo);
            VideoReader::SetHardwareRenderType(hwRenderer);
#endif
        }

        // GPU compute: mirror the desktop's preference (xLightsMain.cpp reads
        // xLightsGPURendering into GPURenderUtils::SetEnabled). XL_NO_GPU_COMPUTE=1
        // overrides for CPU-only A/B determinism testing.
        {
            bool gpuRendering = true;
            GetXLightsConfig()->Read("xLightsGPURendering", &gpuRendering, true);
            if (getenv("XL_NO_GPU_COMPUTE") != nullptr) {
                gpuRendering = false;
                spdlog::warn("--headless: XL_NO_GPU_COMPUTE set — GPU compute disabled");
            } else if (!gpuRendering && !HeadlessOpenGLCanRenderShaders()) {
                // The Shader effect is the one effect with no CPU implementation:
                // its renderers are OpenGL and the GPU (Metal/Vulkan) path, and
                // nothing else.  With neither, it fills solid cyan - a silently
                // wrong render rather than a slow one.  A headless box commonly
                // has no usable GL (no display, or a server with software Mesa),
                // so honouring the stored preference there would quietly ruin any
                // sequence using a shader.  Turn it back on and say so.  The
                // explicit XL_NO_GPU_COMPUTE above is NOT overridden - that one
                // is a deliberate CPU-only A/B knob and must stay authoritative.
                gpuRendering = true;
                spdlog::warn("--headless: GPU rendering is disabled in preferences but OpenGL is unavailable; "
                             "enabling it so Shader effects render (they have no CPU implementation)");
            }
            GPURenderUtils::SetEnabled(gpuRendering);
        }

        std::list<std::string> mediaFolders;
        if (!mediaDir.IsEmpty() && mediaDir != showDir) {
            mediaFolders.push_back(mediaDir.ToStdString());
        }

        bool allOk = true;
        {
            // Scoped so the context (render engine + job pool) tears down cleanly
            // before we exit the process.
            HeadlessRenderContext ctx;
            if (!ctx.LoadShowFolder(showDir.ToStdString(), mediaFolders)) {
                spdlog::error("--headless: failed to load show folder {}", showDir.ToStdString());
                std::exit(2);
            }

            // Where the fseqs go: --outputdir if given, else the show's configured
            // fseq folder (ctx read it from xlights_rgbeffects.xml, defaulting to
            // the show dir) — matching desktop -r instead of writing next to the
            // .xsq. Authorize it for the macOS sandbox before writing.
            wxString outputDir;
            parser.Found("od", &outputDir);
            const wxString outDir = outputDir.IsEmpty() ? wxString(ctx.GetFseqDirectory()) : outputDir;
            if (!outDir.IsEmpty()) {
                ObtainAccessToURL(outDir.ToStdString(), true);
            }

            for (const auto& seq : sequenceFiles) {
                const std::string seqPath = seq.ToStdString();
                spdlog::info("--headless: rendering {}", seqPath);
                const auto seqStart = std::chrono::steady_clock::now();
                if (!ctx.OpenSequence(seqPath)) { allOk = false; continue; }
                if (!ctx.RenderAndWait()) {
                    allOk = false;
                    if (const std::string problem = !ctx.StorageProblem().empty() ? ctx.StorageProblem() : ctx.CanvasProblem(); !problem.empty()) {
                        fprintf(stderr, "%s: not rendered, its fseq was left as it was. %s\n", seqPath.c_str(), problem.c_str());
                        (void)ctx.CloseSequence(); // already counted as failed; the next OpenSequence closes again and checks
                        continue;
                    }
                    if (ctx.RenderStopped()) {
                        fprintf(stderr, "%s: the render did not finish, so its fseq was left as it was\n", seqPath.c_str());
                        (void)ctx.CloseSequence();
                        continue;
                    }
                    fprintf(stderr, "%s: the render did not complete, so its fseq may be missing models\n", seqPath.c_str());
                }
                wxFileName outFn(seq);
                outFn.SetExt("fseq");
                if (!outDir.IsEmpty()) outFn.SetPath(outDir);
                const std::string outPath = outFn.GetFullPath().ToStdString();
                if (ctx.WriteFseq(outPath)) {
                    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - seqStart).count();
                    // Match the desktop batch-render timing line (TabSequence.cpp)
                    // and flush so per-file progress is visible during a batch.
                    printf("%s     Updated in %7.3f seconds\n", outPath.c_str(), elapsed);
                    fflush(stdout);
                    spdlog::info("--headless: wrote {} in {:.3f} seconds", outPath, elapsed);
                } else {
                    allOk = false;
                }
                if (!ctx.CloseSequence()) allOk = false;
            }
        }
        spdlog::info("--headless: done ({})", allOk ? "success" : "with errors");
        // Dump explicitly: on the GL shader path some earlier static teardown
        // keeps the stats destructor from running under std::exit.
        ShaderBuildStats::Dump();
        // No window, no event loop — exit with a status a script/agent can check.
        std::exit(allOk ? 0 : 1);
    }

    // Launches from scripts or at show time have nobody to answer a startup prompt.
    const bool unattended = parser.Found("cs") || parser.Found("o") || parser.Found("q") || parser.Found("r");

    //(*AppInitialize
    bool wxsOK = true;
    wxInitAllImageHandlers();
    BitmapCache::SetupArtProvider();
    if (wxsOK)
    {
    	xLightsFrame* Frame = new xLightsFrame(nullptr, ab, -1, renderOnlyMode, unattended, parser.Found("cs"));
        if (Frame->CurrentDir == "") {
            spdlog::info("Show directory not set");
        }
    	Frame->Show();
    	SetTopWindow(Frame);
    }
    //*)

    xLightsFrame* const topFrame = (xLightsFrame*)GetTopWindow();
    __frame = topFrame;

    if (renderOnlyMode) {
        wxString outputDir;
        if (parser.Found("od", &outputDir) && !outputDir.IsEmpty()) {
            // Applied at the top of OpenRenderAndSaveSequencesF, after the show
            // (and its configured fseqDir) has finished loading.
            topFrame->SetCommandLineFseqDir(outputDir.ToStdString());
        }
        topFrame->CallAfter(&xLightsFrame::OpenRenderAndSaveSequencesF, sequenceFiles, xLightsFrame::RENDER_EXIT_ON_DONE);
    }

    if (readOnlyZipFile != "") {
        spdlog::info("xsqz: CurrentDir='{}' after construction", topFrame->CurrentDir.ToStdString());

        // tell xlights not to allow saving ... at least as much as possible
        topFrame->SetReadOnlyMode(true);

        // open the sequence
        const wxString file = xsqFile.GetFullPath();
        topFrame->CallAfter(&xLightsFrame::OpenSequence, file);
    }

    if (parser.Found("cs")) {
        spdlog::info("-v: Check sequence mode is ON");
        topFrame->CallAfter(&xLightsFrame::OpenAndCheckSequence, sequenceFiles, true);
    }

    if (parser.Found("o")) {
        spdlog::info("-o: Turning on output to lights");
        // Turn on output to lights - ignore if another xLights/xSchedule is already outputting
        topFrame->EnableOutputs(true);
    }

    #ifdef LINUX
        glutInit(&(wxApp::argc), wxApp::argv);
    #endif

    spdlog::info("XLightsApp OnInit Done.");

    return wxsOK;
}

int xLightsApp::OnRun()
{
    const int rc = wxApp::OnRun();
    return rc != 0 ? rc : exitCode;
}

void xLightsApp::WipeSettings()
{
    spdlog::info("Wiping settings.");
    WipeXLightsConfig();
}

bool xLightsApp::ProcessIdle() {
    uint64_t now = wxGetLocalTimeMillis().GetValue();
    bool b = CurlManager::INSTANCE.processCurls();
    if (now > _nextIdleTime) {
        _nextIdleTime = now + 100;
        return wxApp::ProcessIdle() | b;
    }
    return b;
}

//global flags from command line:
wxString xLightsApp::mediaDir;
wxString xLightsApp::showDir;
wxString xLightsApp::cleanupDir;
wxArrayString xLightsApp::sequenceFiles;
int xLightsApp::exitCode = 0;
