/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ZipUtils.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

#include <minizip/unzip.h>

#include <spdlog/spdlog.h>

#include "utils/ExternalHooks.h"
#include "utils/FileUtils.h"
#include "utils/string_utils.h"

namespace {

// Read the archive's currently-open entry fully into a string. Assumes the
// caller has already positioned to the entry (GoToFirstFile / LocateFile).
std::optional<std::string> ReadCurrent(unzFile uf) {
    if (unzOpenCurrentFile(uf) != UNZ_OK) {
        return std::nullopt;
    }
    std::string out;
    char buf[16384];
    int read = 0;
    while ((read = unzReadCurrentFile(uf, buf, sizeof(buf))) > 0) {
        out.append(buf, (size_t)read);
    }
    // negative = read error mid-stream; closing reports a checksum mismatch.
    if (unzCloseCurrentFile(uf) != UNZ_OK || read < 0) {
        return std::nullopt;
    }
    return out;
}

std::optional<std::string> CurrentName(unzFile uf) {
    unz_file_info info;
    if (unzGetCurrentFileInfo(uf, &info, nullptr, 0, nullptr, 0, nullptr, 0) != UNZ_OK) {
        return std::nullopt;
    }
    std::string name(info.size_filename, '\0');
    if (unzGetCurrentFileInfo(uf, &info, name.data(), info.size_filename, nullptr, 0, nullptr, 0) != UNZ_OK) {
        return std::nullopt;
    }
    return name;
}

// The entry name as a path below the target folder, or empty when it would leave it.
std::string SafeRelativePath(const std::string& entryName) {
    // Names without the zip UTF-8 flag are CP437; used raw, an accented name
    // throws on Windows when it becomes a std::filesystem::path.
    std::string name = FileUtils::ToValidUTF8(entryName, FileUtils::LegacyEncoding::CP437);
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.empty() || name[0] == '/' || name.find(':') != std::string::npos || name.find('\0') != std::string::npos) {
        return "";
    }
    std::string path;
    for (auto part : Split(name, '/')) {
        if (part == "..") return "";
        if (part.empty() || part == ".") continue;
#ifdef _WIN32
        // Windows makes a folder without the spaces and dots at the end of its name, and then does not find it by the full name.
        part.erase(part.find_last_not_of(" .") + 1);
        if (part.empty()) return "";
#endif
        if (!path.empty()) path += "/";
        path += part;
    }
    return path;
}

// Archives made on macOS can hold names that Windows does not allow, such as "Icon\r".
bool IsNameAllowed([[maybe_unused]] const std::string& path) {
#ifdef _WIN32
    return std::none_of(path.begin(), path.end(), [](unsigned char c) { return c < 32 || strchr("<>\"|?*", c) != nullptr; });
#else
    return true;
#endif
}

bool WriteEntry(const std::filesystem::path& target, const std::string& content) {
    if (FileExists(target.string())) {
        std::ifstream in(target, std::ios::binary);
        std::string have(content.size(), '\0');
        in.read(have.data(), (std::streamsize)have.size());
        have.resize((size_t)in.gcount());
        if (!in.is_open() || in.bad() || have.size() == content.size() || !StartsWith(content, have)) {
            return true;
        }
        spdlog::warn("ZipUtils: '{}' is incomplete, extracting it again", target.string());
    }
    std::error_code ec;
    std::filesystem::create_directories(target.parent_path(), ec);
    // Renamed into place, so that a failed write never leaves a partial file.
    std::filesystem::path tmp = target;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out.write(content.data(), (std::streamsize)content.size());
    out.close();
    if (out) {
        std::filesystem::rename(tmp, target, ec);
        if (!ec) return true;
    }
    std::error_code rmEc;
    std::filesystem::remove(tmp, rmEc);
    return false;
}

} // namespace

namespace ZipUtils {

std::optional<std::string> ReadEntry(const std::string& zipPath, const std::string& entryName) {
    unzFile uf = unzOpen(zipPath.c_str());
    if (uf == nullptr) {
        spdlog::warn("ZipUtils: could not open archive '{}'", zipPath);
        return std::nullopt;
    }
    std::optional<std::string> result;
    // iCaseSensitivity 0 = OS default; matches how desktop located entries.
    if (unzLocateFile(uf, entryName.c_str(), 0) == UNZ_OK) {
        result = ReadCurrent(uf);
    }
    unzClose(uf);
    return result;
}

std::optional<std::string> ReadFirstEntry(const std::string& zipPath) {
    unzFile uf = unzOpen(zipPath.c_str());
    if (uf == nullptr) {
        spdlog::warn("ZipUtils: could not open archive '{}'", zipPath);
        return std::nullopt;
    }
    std::optional<std::string> result;
    if (unzGoToFirstFile(uf) == UNZ_OK) {
        result = ReadCurrent(uf);
    }
    unzClose(uf);
    return result;
}

std::vector<std::string> ListEntries(const std::string& zipPath) {
    std::vector<std::string> names;
    unzFile uf = unzOpen(zipPath.c_str());
    if (uf == nullptr) {
        return names;
    }
    int ret = unzGoToFirstFile(uf);
    while (ret == UNZ_OK) {
        if (auto name = CurrentName(uf)) {
            names.push_back(*name);
        }
        ret = unzGoToNextFile(uf);
    }
    unzClose(uf);
    return names;
}

std::optional<std::vector<std::string>> ExtractAll(const std::string& zipPath, const std::string& folder) {
    unzFile uf = unzOpen(zipPath.c_str());
    if (uf == nullptr) {
        spdlog::warn("ZipUtils: could not open archive '{}'", zipPath);
        return std::nullopt;
    }
    std::vector<std::string> files;
    bool ok = true;
    int ret = unzGoToFirstFile(uf);
    for (; ok && ret == UNZ_OK; ret = unzGoToNextFile(uf)) {
        const auto name = CurrentName(uf);
        if (!name) {
            ok = false;
            break;
        }
        if (name->empty() || name->back() == '/' || name->back() == '\\') {
            continue; // a folder, created when a file needs it
        }
        const std::string relative = SafeRelativePath(*name);
        if (relative.empty()) {
            spdlog::warn("ZipUtils: skipping entry with unsafe path '{}'", *name);
            continue;
        }
        if (!IsNameAllowed(relative)) {
            spdlog::warn("ZipUtils: skipping '{}', the system does not allow this name", *name);
            continue;
        }
        const std::filesystem::path target = (std::filesystem::path(folder) / relative).make_preferred();
        const auto content = ReadCurrent(uf);
        if (!content || !WriteEntry(target, *content)) {
            spdlog::error("ZipUtils: could not extract '{}' to '{}'", *name, target.string());
            ok = false;
            break;
        }
        files.push_back(target.string());
    }
    unzClose(uf);
    if (!ok || ret != UNZ_END_OF_LIST_OF_FILE) {
        return std::nullopt;
    }
    return files;
}

} // namespace ZipUtils
