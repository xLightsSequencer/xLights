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

#include <atomic>
#include <functional>
#include <string>
#include <list>
#include <map>
#include <vector>
#include <mutex>
#include <shared_mutex>
#include <thread>


class Effect;
class RenderCache;
class SequenceElements;
class RenderBuffer;
class SettingsMap;

// Render-cache mode.  Replaces the old free-form std::string _enabled so the
// hot-path eligibility check compares an enum instead of doing string compares.
enum class RenderCacheMode { Disabled, LockedOnly, Enabled };

class RenderCacheItem
{
    RenderCache* _renderCache = nullptr;
    std::string _cacheFile;
    std::string _effectName;
    std::map<std::string, std::string> _properties;
    std::map<std::string, std::vector<uint8_t *>> _frames;
    std::map<std::string, long> _frameSize;
    bool _purged = false;
    bool _dirty = false;
    bool _sawEndFrame = false;
    static std::string GetModelName(RenderBuffer* buffer);

    
    uint8_t *_mmap = nullptr;
    size_t _mmapSize = 0;
    size_t _firstFrameOffset = 0;
    size_t _unsaved = 0;
    size_t _collected = 0;
    unsigned int _purgedInRender = 0;

    void unmmap();
    void remmap();

public:
    RenderCacheItem(RenderCache* renderCache, const std::string& file);
    RenderCacheItem(RenderCache* renderCache, Effect* effect, RenderBuffer* buffer);
    virtual ~RenderCacheItem();
    bool GetFrame(RenderBuffer* buffer);
    void AddFrame(RenderBuffer* buffer);
    void PurgeFrames();
    bool IsPurged() const { return _purged; }
    // Its frames were dropped in an earlier render. Not in the same one: the frames before are missing.
    bool CanRetry() const;
    bool IsMatch(Effect* effect, RenderBuffer* buffer);
    static std::string FileName(Effect* effect);
    bool IsFile(const std::string& name) const;
    void Delete();
    void Save();
    void Touch() const;
    bool IsDone(RenderBuffer* buffer) const;
    const std::string& Description() const { return _cacheFile; }
    const std::string& EffectName() const { return _effectName; }
};

class RenderCache
{
    class PerEffectCache {
    public:
        PerEffectCache() {}
        ~PerEffectCache() {}
        std::list<RenderCacheItem*> cache;
        std::shared_mutex lock;
    };
    
    std::recursive_mutex  _cacheLock;
	std::string _cacheFolder;
	std::map<std::string, PerEffectCache*> _cache;
    RenderCacheMode _mode = RenderCacheMode::Enabled;
    std::mutex _loadMutex;
    std::thread _loadThread;
    size_t _maximumSizeMB = 0;
    std::string _baseCache = "";
    bool _useMMap = false;
    size_t _maximumUnsaved = 0;
    size_t _minimumFree = 0;
    std::atomic<unsigned int> _render{ 0 };
    std::atomic<bool> _storageLogged{ false };
    std::atomic<size_t> _unsaved{ 0 };
    std::atomic<size_t> _collected{ 0 };

    void Close();
    void LoadCache();
    
    PerEffectCache* GetPerEffectCache(const std::string &s);
    void EnforceMaximumSize();

    public:
		RenderCache();
		virtual ~RenderCache();
        inline bool IsEnabled() const { return _mode != RenderCacheMode::Disabled; }
        void SetRenderCacheFolder(const std::string& path);
        void SetSequence(const std::string& path, const std::string& sequenceFile);
        // For a host without a render cache folder setting: caches the sequence in a folder of its
        // own under path. key names the sequence. What is in the folder is deleted unless signature
        // is the same as last time.
        void AttachSequence(const std::string& path, const std::string& key, const std::string& signature);
        // For what changes while the sequence is open.
        void SetSignature(const std::string& signature);
        // Call before the effects are deleted: one that still holds its item deletes the cache file.
        void DetachSequence(SequenceElements* sequenceElements);
		RenderCacheItem* GetItem(Effect* effect, const SettingsMap& settings, RenderBuffer* buffer);
        void RemoveItem(RenderCacheItem *item);
        std::string GetCacheFolder() const { return _cacheFolder; }
        void CleanupCache(SequenceElements* sequenceElements);
        void Purge(SequenceElements* sequenceElements, bool dodelete);
        // Accepts the preference string ("Disabled" | "Locked Only" |
        // "Enabled"; "Locked Effects Only" is the legacy spelling).  Anything
        // unrecognised maps to Enabled, matching the prior default.
        void Enable(const std::string& enabled) {
            if (enabled == "Disabled") {
                _mode = RenderCacheMode::Disabled;
            } else if (enabled == "Locked Only" || enabled == "Locked Effects Only") {
                _mode = RenderCacheMode::LockedOnly;
            } else {
                _mode = RenderCacheMode::Enabled;
            }
        }
        std::mutex& GetLoadMutex() { return _loadMutex; }
        void AddCacheItem(RenderCacheItem* rci);
        // Thread-safe: reads the per-render SettingsMap copy (prefix-stripped
        // keys), not the live Effect, so it can run without the effect's
        // settingsLock.
        bool IsEffectOkForCaching(const SettingsMap& settings) const;
        bool UseMMap() const;
        void SetMaximumSizeMB(size_t mb);
        // For a host short of memory and storage. Bytes of frames that may wait in memory for their
        // file, and bytes of storage to leave free. New files then also stay under the maximum
        // size; older ones are only trimmed when a sequence opens or closes. 0 is no limits.
        void SetLimits(size_t maximumUnsaved, size_t minimumFree) { _maximumUnsaved = maximumUnsaved; _minimumFree = minimumFree; }
        void StartRender() { ++_render; }
        unsigned int CurrentRender() const { return _render; }
        // An item asks before it collects frames; held is what it has already.
        bool Reserve(size_t held, size_t bytes);
        void Release(size_t unsaved, size_t collected) { _unsaved -= unsaved; _collected -= collected; }

        // Tests only: called at these points so a test can run a purge exactly
        // where a race would land. Unset in the apps.
        enum class TestPoint { MatchUnlocked, BeforeCacheLock, PurgeDeleting };
        std::function<void(TestPoint)> _testHook;
};
