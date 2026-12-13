#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 **************************************************************/


#if defined(__APPLE__)
#if __has_include("ExternalHooksApple.h")
#include "osxUtils/ExternalHooksApple.h"
#endif
#elif defined(_WIN32)
#if __has_include("ExternalHooksMSW.h")
#include "mswUtils/ExternalHooksMSW.h"
#endif
#else
#if __has_include("ExternalHooksLinux.h")
#include "linuxUtils/ExternalHooksLinux.h"
#endif
#endif

#ifndef __XL_EXTERNAL_HOOKS__

#include <filesystem>
#include <functional>
#include <string>
#include <list>

#define EnableSleepModes()
#define DisableSleepModes()
#define SetThreadQOS(a)

inline bool ObtainAccessToURL(const std::string &path, bool enforceWritable = false) { return true; }
inline bool IsFromAppStore() { return false; }

inline bool FileExists(const std::string &s, bool waitForDownload = true) {
    // Building the path from a narrow string throws on Windows when it holds a
    // character the ANSI code page can't map (e.g. a mangled U+FFFD in a media name).
    try {
        std::error_code ec;
        return std::filesystem::exists(std::filesystem::path(s), ec);
    } catch (const std::exception&) {
        return false;
    }
}
inline bool FileIsLocal(const std::string &s) { return true; }
inline void MarkNewFileRevision(const std::string &path, int retainMax = 15) {}
inline std::list<std::string> GetFileRevisions(const std::string &path) { return std::list<std::string>(); }
inline std::string GetURLForRevision(const std::string &path, const std::string &rev) { return path; }
inline bool CoordinatedFileReplace(const std::string& path, const std::function<bool(const std::string& target, const std::string& tempDir)>& body) { return body(path, std::string()); }
inline bool ReplaceFileKeepingAttributes(const std::string&, const std::string&, std::string& error) { error = "not supported"; return false; }

#endif

#include <string>
#include <vector>

// Starts downloading any of `paths` that are online-only cloud files (iCloud
// Drive, Dropbox and other File Provider folders) and waits for them. Returns
// false when a download stalls: it never starts within `startTimeoutMs`, it
// reports an error, or it is still not local after `maxWaitMs`. Missing and
// ordinary local files count as local.
#if defined(__APPLE__)
bool WaitForCloudDownloads(const std::vector<std::string>& paths, int startTimeoutMs, int maxWaitMs);
#else
inline bool WaitForCloudDownloads(const std::vector<std::string>&, int, int) { return true; }
#endif
