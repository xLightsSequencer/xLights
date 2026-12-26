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

// ZipUtils — small wx-free minizip wrapper for reading entries out of a
// zip archive into memory or a folder. Consolidates the raw minizip usage
// that otherwise gets hand-rolled per call site (SequencePackage, FPP, and
// the LSP timing importer). Read-only for now; extend as needed.

#include <optional>
#include <string>
#include <vector>

namespace ZipUtils {

// Read a single archive entry into memory. `ReadEntry` matches `entryName`
// (default OS case sensitivity); `ReadFirstEntry` returns the first entry.
// Returns std::nullopt if the archive can't be opened or the entry isn't
// found / can't be read. Never throws.
std::optional<std::string> ReadEntry(const std::string& zipPath, const std::string& entryName);
std::optional<std::string> ReadFirstEntry(const std::string& zipPath);

// List every entry name in the archive (empty vector on open failure).
std::vector<std::string> ListEntries(const std::string& zipPath);

// Extract every file into `folder`, creating it and the subfolders. Returns the
// paths in archive order, or std::nullopt when a file can't be read or written.
// Entries that would land outside `folder` (absolute, ".."), names the system
// does not allow, and the "__MACOSX" and "._" files of macOS are left out. On Windows, spaces and dots at
// the end of a file or folder name are dropped, as Windows itself does.
// A file that is already there is kept, unless it holds only the beginning of
// the entry: that is what an interrupted extraction leaves behind.
std::optional<std::vector<std::string>> ExtractAll(const std::string& zipPath, const std::string& folder);

// The same, into a folder of its own below `parent`: `name`, or `name`-2, ...
// when that one holds different files, such as those of another archive or an
// older version of this one. Extracting the same archive again reuses its folder.
std::optional<std::vector<std::string>> ExtractToOwnFolder(const std::string& zipPath, const std::string& parent, const std::string& name);

} // namespace ZipUtils
