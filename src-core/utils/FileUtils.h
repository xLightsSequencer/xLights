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

#include <string>
#include <list>
#include <optional>

namespace FileUtils
{
	// File path resolution — resolves missing/moved files by searching show dir, media dirs, etc.
	std::string FixFile(const std::string& showDir, const std::string& file);
	void SetFixFileShowDir(const std::string& showDir);
	std::string GetFixFileShowDir();
	void SetFixFileDirectories(const std::list<std::string>& dirs);
	std::string MakeRelativeFile(const std::string& file);

	// MakeRelativeFile, falling back to the path as given when it is not under
	// the show or a media directory. This is the form file paths are stored in.
	std::string MakeRelativeFileOrOriginal(const std::string& file);

	// Memoized FileExists(file, false) for load-time path fixing. adjustSettings
	// runs per effect INSTANCE, and on macOS every FileExists on an iCloud-synced
	// path is a synchronous file-provider round trip — a sequence with thousands
	// of Pictures instances referencing a few hundred distinct files paid seconds
	// re-answering the same question. Only valid where nothing creates files
	// while it is in use: the memo is dropped by ClearNonExistentFiles() (each
	// sequence load and each adjust pass) and whenever the show/media directories
	// change. Never waits for an iCloud download — callers here only decide how
	// to rewrite a path, they do not read the file.
	bool CachedFileExists(const std::string& file);

	// True when the file is a cloud-sync placeholder whose data is not on disk:
	// OneDrive Files On-Demand and other Windows cloud-filter providers, or an
	// online-only iCloud/Dropbox/... file on Apple. Reading any byte of such a
	// file blocks while the provider downloads the whole file, so callers that
	// only want to list or describe files should check this first and avoid
	// opening them (and, on Apple, avoid FileExists, which waits for the
	// download). Never triggers a download. Always false on Linux.
	bool IsCloudPlaceholder(const std::string& path);

	// FileExists for code that only lists or describes files: a cloud-only
	// file counts as existing, and nothing is downloaded or waited for (on
	// Apple, FileExists waits for a cloud-only file to download).
	bool FileExistsNoDownload(const std::string& path);

	// Filename component of a path, splitting on both '/' and '\'
	std::string GetFilenameFromPath(const std::string& path);

	// True for a path that is absolute or rooted under *either* platform's rules
	// — POSIX "/...", Windows "\...", "H:\..." or UNC "\\server\...". Show files
	// move between Windows/macOS/Linux, so std::filesystem::path::is_absolute()
	// alone (which only understands the host's form) is not enough to tell a
	// portable show-relative path from a foreign absolute one.
	bool IsAbsoluteOrRootedPath(const std::string& path);

	// Windows runs xLights with a UTF-8 ANSI code page, so building a
	// std::filesystem::path from bytes that are not valid UTF-8 throws. Old
	// sequences can carry Windows-1252 bytes (e.g. a smart quote in a media
	// name) and zip entries without the UTF-8 flag are CP437. Returns s
	// unchanged when it is valid UTF-8; otherwise each byte that is not part of
	// a valid UTF-8 sequence is decoded with the given legacy code page.
	enum class LegacyEncoding { CP1252, CP437 };
	bool IsValidUTF8(const std::string& s);
	std::string ToValidUTF8(const std::string& s, LegacyEncoding enc = LegacyEncoding::CP1252);
	void AppendUTF8(std::string& out, char32_t cp);

	void ClearNonExistentFiles();

	// While one of these is alive, FixFile lists each directory it searches once
	// and only probes names the listing contains. Each probe for a missing file can
	// be a round trip to a server, as on a network share opened on an iPad. The
	// listings are shared by every thread, not only the one that opened the scope,
	// so a parallel load's workers use them too. Only for bulk loads during which
	// nothing adds files to the show or media directories; while no scope is open,
	// every lookup sees the disk as it is now. Scopes nest and may overlap across
	// threads.
	class BulkLookupScope
	{
	public:
		BulkLookupScope();
		~BulkLookupScope();
		BulkLookupScope(const BulkLookupScope&) = delete;
		BulkLookupScope& operator=(const BulkLookupScope&) = delete;
	};
	bool IsFileInShowDir(const std::string& showDir, const std::string& filename);
	std::string FixEffectFileParameter(const std::string& paramname, const std::string& paramvalue, const std::string& showDir);
	bool DeleteDirectory(std::string directory);

	std::string GetResourcesDir();
    // name as the name of one folder on any system: other characters than letters,
    // digits, space, '-', '_' and '.' become '_'. "model" when nothing is left.
    std::string SanitizeFolderName(const std::string& name);

    void SetResourcesDir(const std::string& dir);

    // Resolves the effectmetadata directory from GetResourcesDir() (plus
    // dev-build fallback locations). Returns "" if GetResourcesDir() is unset
    // or no candidate exists; the empty result is not cached, so it retries
    // once the resources dir has been established.
    std::string GetEffectMetadataDirectory();

    // Returns the file's last-write-time as Unix epoch seconds
    std::optional<long long> GetFileModTimeTicks(const std::string& path);
    bool NeedsBaseFileUpdate(const std::string& path, const std::string& syncedTicks, const std::string& mergeDescription);
};
