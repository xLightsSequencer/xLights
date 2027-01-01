/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "RenderCache.h"
#include "SequenceElements.h"
#include "RenderBuffer.h"
#include "models/Model.h"

#include <log.h>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <spdlog/fmt/fmt.h>
#include <functional>
#include <future>
#include <thread>
#include "xLightsVersion.h"
#include "UtilFunctions.h"
#include "utils/TraceLog.h"
#include "utils/ExternalHooks.h"

#ifdef __APPLE__
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>
#define USE_MMAP_RENDERCACHE
#endif

#pragma region RenderCache

namespace fs = std::filesystem;

// The range-for form of recursive_directory_iterator advances with the throwing
// operator++, so a damaged folder (e.g. Windows error 1392 on a OneDrive show
// folder) escapes as an uncaught filesystem_error. Step with increment(ec).
static void ForEachRegularFile(const std::string& folder, const std::function<void(const fs::directory_entry&)>& fn)
{
    std::error_code ec;
    fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
    for (; !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code fec;
        if (it->is_regular_file(fec)) {
            fn(*it);
        }
    }
    if (ec) {
        spdlog::get("render")->warn("Render cache folder scan of {} stopped early: {}", folder, ec.message());
    }
}

static void RenderCacheLoadThreadEntry(RenderCache* cache, std::promise<void> locked)
{
    std::unique_lock<std::mutex> lock(cache->GetLoadMutex());
    locked.set_value();

    

    spdlog::get("render")->debug("Loading cache.");

    std::string cacheFolder = cache->GetCacheFolder();
    std::vector<std::string> files;
    std::error_code ec;
    if (fs::exists(cacheFolder, ec)) {
        ForEachRegularFile(cacheFolder, [&files](const fs::directory_entry& entry) {
            // skip AppleDouble "._" sidecars that non-APFS volumes grow next to each file
            if (entry.path().extension() == ".cache" && !entry.path().filename().string().starts_with("._")) {
                files.push_back(entry.path().string());
            }
        });
    }

    for (const auto& it : files) {
        // allow up to 3 times physical memory
        // This means the render cache will be swapped out ... but I think that is still better than re-rendering
        // Abandon loading render cache if we use too much memory
        if (IsExcessiveMemoryUsage(3.0)) {
            spdlog::get("render")->warn("Render cache loading abandoned due to too much memory use.");
            break;
        }

        auto rci = new RenderCacheItem(cache, it);
        if (!rci->IsPurged()) {
            cache->AddCacheItem(rci);
        } else {
            delete rci;
            spdlog::get("render")->warn("Failed to load cache item {}.", (const char*)it.c_str());
        }
    }

    spdlog::get("render")->debug("Cache contained {} files.", (int)files.size());
    TraceLog::ClearTraceMessages();
}

RenderCache::RenderCache()
{
	_cacheFolder = "";
}

RenderCache::~RenderCache()
{
    Close();
    // Close() keeps these: a render in GetItem may still be using one.
    for (auto& a : _cache) {
        delete a.second;
    }
    _cache.clear();

    EnforceMaximumSize();
}

void RenderCache::SetMaximumSizeMB(size_t mb)
{
    _maximumSizeMB = mb;
    EnforceMaximumSize();
}

void RenderCache::EnforceMaximumSize()
{
    // zero means no limit
    if (_maximumSizeMB == 0)
        return;

    if (_baseCache.empty())
        return;

    std::error_code ec;
    if (!fs::exists(_baseCache, ec))
        return;

    // Calculate total size of cache directory
    uintmax_t total = 0;
    ForEachRegularFile(_baseCache, [&total](const fs::directory_entry& entry) {
        std::error_code sec;
        uintmax_t const size = entry.file_size(sec);
        if (!sec) {
            total += size;
        }
    });
    if (total / 1024 / 1024 < _maximumSizeMB)
        return;

    // get the size and last written date of all render cache entries
    struct CacheEntry {
        uintmax_t size = 0;
        std::string name;
        fs::file_time_type modified;

        bool operator<(const CacheEntry& ce) const
        {
            return modified < ce.modified;
        }
    };

    std::list<CacheEntry> entries;

    ForEachRegularFile(_baseCache, [&](const fs::directory_entry& entry) {
        if (entry.path().extension() == ".cache") {
            std::error_code sec;
            CacheEntry ce;
            ce.name = entry.path().string();
            ce.size = entry.file_size(sec);
            if (sec) {
                return;
            }
            ce.modified = entry.last_write_time(sec);
            if (sec) {
                return;
            }

            if (ce.size / 1024 / 1024 > _maximumSizeMB / 2) {
                // we always delete anything larger than half the maximum as these are essentially making the cache useless
                fs::remove(ce.name, sec);
                total -= std::min(total, ce.size);
            } else {
                entries.push_back(ce);
            }
        }
    });

    entries.sort();

    while (total / 1024 / 1024 > _maximumSizeMB && entries.size() > 0) {
        if (fs::exists(entries.front().name, ec)) {
            fs::remove(entries.front().name, ec);
            total -= std::min(total, entries.front().size);
        }
        entries.pop_front();
    }
}

void RenderCache::LoadCache()
{
    // the thread self deletes so we dont need to track it
    if (IsEnabled())
    {
        if (_loadThread.joinable()) {
            _loadThread.join();
        }
        std::promise<void> locked;
        std::future<void> isLocked = locked.get_future();
        _loadThread = std::thread(RenderCacheLoadThreadEntry, this, std::move(locked));
        // GetItem waits for the load on the mutex. Without this a render that starts at once
        // gets there first and renders what the cache has.
        isLocked.wait();
    }
}

void RenderCache::AddCacheItem(RenderCacheItem* rci)
{
    if (rci != nullptr) {
        spdlog::get("render")->info("RenderCache item added " + rci->Description());
        PerEffectCache *cache = GetPerEffectCache(rci->EffectName());
        std::unique_lock<std::shared_mutex> lock(cache->lock);
        cache->cache.push_back(rci);
    }
}

void RenderCache::SetSequence(const std::string& path, const std::string& sequenceFile)
{
    Close();

    if (path != "") {
        _baseCache = path + GetPathSeparator() + "RenderCache";
        EnforceMaximumSize();
    }

    if (!IsEnabled())
    {
        if (sequenceFile != "")
        {
            _cacheFolder = path + GetPathSeparator() + "RenderCache" + GetPathSeparator() + sequenceFile + "_RENDER_CACHE";
            std::error_code ec;
            if (fs::exists(_cacheFolder, ec))
            {
                spdlog::get("render")->debug("Render cache disabled so removing folder {}.", _cacheFolder);
                fs::remove_all(_cacheFolder, ec);
            }
        }
        return;
    }

    if (sequenceFile != "")
    {
        _cacheFolder = path + GetPathSeparator() + "RenderCache" + GetPathSeparator() + sequenceFile + "_RENDER_CACHE";

        std::error_code ec;
        if (!fs::exists(_cacheFolder, ec))
        {
            std::string common = path + GetPathSeparator() + "RenderCache";
            if (!fs::exists(common, ec))
            {
                spdlog::get("render")->debug("Creating render cache folder {}.", common);
                fs::create_directory(common, ec);
            }

            spdlog::get("render")->debug("Creating render cache folder {}.", _cacheFolder);
            fs::create_directory(_cacheFolder, ec);
        }
        else
        {
            spdlog::get("render")->debug("Opening render cache folder {}.", _cacheFolder);
        }

#ifdef USE_MMAP_RENDERCACHE
        // A mapped page that can't be read back (network share dropped, file
        // changed server-side) faults the reader rather than returning an
        // error, so only map cache files that live on a local volume.
        struct statfs sfs;
        _useMMap = statfs(_cacheFolder.c_str(), &sfs) == 0 && (sfs.f_flags & MNT_LOCAL) != 0;
        if (!_useMMap) {
            spdlog::get("render")->info("Render cache folder {} is not on a local volume, not memory mapping cache files.", _cacheFolder);
        }
#endif
        LoadCache();
    }
}

void RenderCache::RemoveItem(RenderCacheItem *item) {
    PerEffectCache *c = GetPerEffectCache(item->EffectName());
    std::unique_lock<std::shared_mutex> lock(c->lock);
    auto &l = c->cache;
    for (auto it = l.begin(); it != l.end(); ++it) {
        if (item == *it) {
            spdlog::get("render")->info("RenderCache item removed " + (*it)->Description());
            l.erase(it);
            break;
        }
    }
    delete item;
}

static constexpr const char* SIGNATURE_FILE = "signature.txt";

void RenderCache::AttachSequence(const std::string& path, const std::string& key, const std::string& signature)
{
    _storageLogged = false;
    // The hash keeps sequences with the same name in different folders apart.
    const std::string name = fmt::format("{}_{:08x}", fs::path(key).stem().string(), fnv1a(key));
    const fs::path folder = fs::path(path) / "RenderCache" / (name + "_RENDER_CACHE");

    bool same = false;
    if (IsEnabled()) {
        std::ifstream in(folder / SIGNATURE_FILE, std::ios::binary);
        same = in && std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()) == signature;
        if (!same) {
            in.close();
            std::error_code ec;
            fs::remove_all(folder, ec);
        }
    }
    SetSequence(path, name);
    if (!same) {
        SetSignature(signature);
    }
}

void RenderCache::SetSignature(const std::string& signature)
{
    if (!IsEnabled() || _cacheFolder == "") return;
    std::ofstream(fs::path(_cacheFolder) / SIGNATURE_FILE, std::ios::binary) << signature;
}

void RenderCache::DetachSequence(SequenceElements* sequenceElements)
{
    if (_cacheFolder == "") return;
    CleanupCache(sequenceElements);
    SetSequence("", "");
    EnforceMaximumSize();
}

bool RenderCache::Reserve(size_t held, size_t bytes)
{
    constexpr size_t MAX = 4LL * 1024LL * 1024LL * 1024LL;
    if (bytes > MAX) return false;

    const bool limited = _maximumUnsaved != 0;
    if (limited) {
        // EnforceMaximumSize deletes a file over half of the maximum anyway
        const size_t maximum = _maximumSizeMB * 1024 * 1024;
        if (maximum != 0 && (held + bytes > maximum / 2 || _collected + bytes > maximum)) return false;
        std::error_code ec;
        const auto space = fs::space(_cacheFolder, ec);
        if (ec || space.available < _minimumFree + bytes) {
            if (!_storageLogged.exchange(true)) {
                spdlog::get("render")->warn("Render cache: not enough free storage, so nothing more is cached for this sequence.");
            }
            return false;
        }
    }
    if (_unsaved.fetch_add(bytes) + bytes > _maximumUnsaved && limited) {
        _unsaved -= bytes;
        return false;
    }
    _collected += bytes;
    return true;
}

bool RenderCache::IsEffectOkForCaching(const SettingsMap& settings) const
{
    if (!IsEnabled()) return false;

    // Keys are the prefix-stripped render-copy names (CopySettingsMap drops the
    // 2-char prefix): T_CHECKBOX_Canvas -> CHECKBOX_Canvas,
    // B_CHECKBOX_OverlayBkg -> CHECKBOX_OverlayBkg, X_Effect_Locked ->
    // Effect_Locked.  Direct lookups instead of scanning every setting.

    // "Locked Only" mode caches only effects the user explicitly locked
    // (X_Effect_Locked -> Effect_Locked, stored as "True").
    if (_mode == RenderCacheMode::LockedOnly && !settings.GetBool("Effect_Locked", false)) {
        return false;
    }
    // can't cache canvas effects
    if (settings.GetBool("CHECKBOX_Canvas", false)) {
        return false;
    }
    // can't cache persistent / overlay-background effects
    if (settings.GetBool("CHECKBOX_OverlayBkg", false)) {
        return false;
    }

    // allow up to 3 times physical memory
    // This means the render cache will be swapped out ... but I think that is still better than re-rendering
    if (IsExcessiveMemoryUsage(3.0)) {
        spdlog::get("render")->error("RenderCache::IsEffectOkForCaching failed memory available test. This is a bad sign. Rendering will be really slow.");
        return false;
    }

    return true;
}

RenderCache::PerEffectCache* RenderCache::GetPerEffectCache(const std::string &s) {
    std::unique_lock<std::recursive_mutex> lock(_cacheLock);
    PerEffectCache *r = _cache[s];
    if (r == nullptr) {
        r = new PerEffectCache();
        _cache[s] = r;
    }
    return r;
}

RenderCacheItem* RenderCache::GetItem(Effect* effect, const SettingsMap& settings, RenderBuffer* buffer)
{
    if (!IsEnabled()) return nullptr;
    if (_cacheFolder == "") return nullptr;

    if (!IsEffectOkForCaching(settings)) return nullptr;

    {
        // wait for the cache to finish loading
        std::unique_lock<std::mutex> lock(_loadMutex);
    }

    if (_testHook) _testHook(TestPoint::BeforeCacheLock);
    PerEffectCache *cache = GetPerEffectCache(effect->GetEffectName());
    std::shared_lock<std::shared_mutex> lock(cache->lock);
    auto &l = cache->cache;
    for (auto it = l.begin(); it != l.end(); ++it) {
        if ((*it)->IsMatch(effect, buffer)) {
            //release the readlock
            lock.unlock();
            if (_testHook) _testHook(TestPoint::MatchUnlocked);

            //grab the write lock
            std::unique_lock<std::shared_mutex> ulock(cache->lock);
            // Neither lock was held for a moment: a purge may have deleted the
            // match, and a new item may sit at its address. Match again.
            auto again = std::find_if(l.begin(), l.end(), [&](RenderCacheItem* i) { return i->IsMatch(effect, buffer); });
            if (again == l.end()) {
                break;
            }
            RenderCacheItem* item = *again;
            l.erase(again);
            spdlog::get("render")->info("RenderCache GetItem found an existing render cache item for effect {} on model {} on layer {} at start time {}ms.",
                effect->GetEffectName(),
                buffer->GetModelName(),
                effect->GetParentEffectLayer()->GetLayerNumber(),
                effect->GetStartTimeMS());

            if (item != nullptr)
                item->Touch();

            return item;
        }
    }
    if (lock.owns_lock()) {
        lock.unlock();
    }

    // A loaded item for the same file holds other settings. The new one will replace the file, which
    // that item may have mapped, and would delete when it is cleaned up.
    const std::string file = RenderCacheItem::FileName(effect);
    std::list<RenderCacheItem*> replaced;
    {
        std::unique_lock<std::shared_mutex> ulock(cache->lock);
        for (auto it = l.begin(); it != l.end();) {
            auto item = it++;
            if ((*item)->IsFile(file)) replaced.splice(replaced.end(), l, item);
        }
    }
    for (auto* item : replaced) {
        item->Delete();
    }

    spdlog::get("render")->info("RenderCache GetItem created a new render cache item for effect {} on model {} on layer {} at start time {}ms.",
        effect->GetEffectName(),
        buffer->GetModelName(),
        effect->GetParentEffectLayer()->GetLayerNumber(),
        effect->GetStartTimeMS());

    return new RenderCacheItem(this, effect, buffer);
}

void RenderCache::Close()
{
    if (_cacheFolder == "") return;

    spdlog::get("render")->debug("Closing render cache folder {}.", _cacheFolder);

    // wait for the cache load thread to finish
    if (_loadThread.joinable()) {
        _loadThread.join();
    }

    spdlog::get("render")->debug("    Got lock.");

    Purge(nullptr, false);
    _cacheFolder = "";
    // The now-empty per-effect caches stay until the destructor: GetItem uses
    // one after GetPerEffectCache has released _cacheLock.
    spdlog::get("render")->debug("    Closed.");
}

static bool doOnEffectsInternal(Element *em, std::function<bool(Effect*)>& func) {
    for (int l = 0; l < (int)em->GetEffectLayerCount(); l++) {
        EffectLayer* el = em->GetEffectLayer(l);
        for (int e = 0; e < (int)el->GetEffectCount(); e++) {
            Effect *eff = el->GetEffect(e);
            if (func(eff)) {
                return true;
            }
        }
    }
    if (em->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
        ModelElement *me = (ModelElement*)em;
        for (int x = 0; x < me->GetSubModelAndStrandCount(); x++) {
            if (doOnEffectsInternal(me->GetSubModel(x), func)) {
                return true;
            }
        }
    } else if (em->GetType() == ElementType::ELEMENT_TYPE_STRAND) {
        StrandElement *se = (StrandElement*)em;
        for (int x = 0; x < se->GetNodeLayerCount(); x++) {
            NodeLayer* el = se->GetNodeLayer(x);
            for (int e = 0; e < el->GetEffectCount(); e++) {
                Effect *eff = el->GetEffect(e);
                if (func(eff)) {
                    return true;
                }
            }
        }
    }
    return false;
}

static bool doOnEffects(Element *em, std::function<bool(Effect*)>&& f) {
    std::function<bool(Effect*)> func = f;
    return doOnEffectsInternal(em, func);
}

static void purgeCache(Element *em, bool del) {
    doOnEffects(em, [del] (Effect* e) {
        e->PurgeCache(del);
        return false;
    });
}

static bool findMatch(Element *em, RenderCacheItem* item) {
    return doOnEffects(em, [item] (Effect* e) {
        // IsMatch reads the effect's settings. A render holds this lock while it
        // waits for the cache's, which our caller holds, so don't wait for it:
        // keep the item when the effect is busy.
        auto settingsLock = e->TryLockSettings();
        if (!settingsLock.owns_lock()) {
            return true;
        }
        return item->IsMatch(e, nullptr);
    });
}

void RenderCache::CleanupCache(SequenceElements* sequenceElements)
{
    

    spdlog::get("render")->debug("Cleaning up the cache.");

    // clean up cache
    // Because effects are removed from the cache then if you go from cache enabled to cache disabled this wont actually
    // clean out all the cache items ... as we dont know about them.
    int deleted = 0;
    std::unique_lock<std::recursive_mutex> lock(_cacheLock);
    for (auto &l : _cache) {
        if (l.second != nullptr) {
            std::list<RenderCacheItem*> unused;
            std::unique_lock<std::shared_mutex> ulock(l.second->lock);
            auto it = l.second->cache.begin();
            while (it != l.second->cache.end()) {
                bool found = false;

                for (int i = 0; i < (int)sequenceElements->GetElementCount() && !found; i++) {
                    Element* em = sequenceElements->GetElement(i);
                    found = findMatch(em, *it);
                }

                auto item = it++;
                if (!found) {
                    unused.splice(unused.end(), l.second->cache, item);
                }
            }
            // Delete() takes this lock. The items are off the list, so GetItem can't
            // hand them out meanwhile.
            ulock.unlock();
            for (auto* item : unused) {
                item->Delete();
                deleted++;
            }
        }
    }
    spdlog::get("render")->debug("    Cleaned up {} items in the cache.", deleted);
    // A render holds the effect's lock when it asks for this one.
    lock.unlock();

    for (int i = 0; i < (int)sequenceElements->GetElementCount(); ++i) {
        Element* em = sequenceElements->GetElement(i);
        purgeCache(em, false);
    }

    spdlog::get("render")->debug("    Cache purge done.");
}

void RenderCache::SetRenderCacheFolder(const std::string& path)
{
    _baseCache = path + GetPathSeparator() + "RenderCache";
    EnforceMaximumSize();
}

void RenderCache::Purge(SequenceElements* sequenceElements, bool dodelete)
{
    

    if (dodelete && _cacheFolder != "")
    {
        spdlog::get("render")->debug("Purging render cache folder {}.", (const char *)_cacheFolder.c_str());
    }
    if (dodelete) {
        // The files that are still to be loaded have to go too.
        std::unique_lock<std::mutex> loaded(_loadMutex);
    }

    std::unique_lock<std::recursive_mutex> lock(_cacheLock);
    for (auto &it : _cache) {
        if (it.second != nullptr) {
            auto& l = it.second;
            std::unique_lock<std::shared_mutex> ulock(l->lock);
            if (dodelete) {
                // Delete() takes this lock. The items are off the list, so GetItem
                // can't hand them out meanwhile.
                std::list<RenderCacheItem*> items;
                items.swap(l->cache);
                ulock.unlock();
                for (auto* item : items) {
                    if (_testHook) _testHook(TestPoint::PurgeDeleting);
                    item->Delete();
                }
            } else {
                while (l->cache.size() > 0) {
                    auto frnt = l->cache.front();
                    frnt->Save();
                    delete frnt;
                    l->cache.pop_front();
                }
            }
        }
    }
    // A render holds the effect's lock when it asks for this one.
    lock.unlock();

    if (sequenceElements) {
        for (int i = 0; i < (int)sequenceElements->GetElementCount(); i++) {
            Element* em = sequenceElements->GetElement(i);
            purgeCache(em, dodelete);
        }
    }
}
bool RenderCache::UseMMap() const {
#ifdef USE_MMAP_RENDERCACHE
    return _useMMap;
#else
    return false;
#endif
}


#pragma endregion RenderCache

#pragma region RenderCacheItem
RenderCacheItem::~RenderCacheItem()
{
    PurgeFrames();
}

void RenderCacheItem::PurgeFrames()
{
    _purged = true;
    _purgedInRender = _renderCache->CurrentRender();
    _renderCache->Release(_unsaved, _collected);
    _unsaved = 0;
    _collected = 0;
    for (auto& it : _frames) {
        for (int x = it.second.size() - 1; x >= 0; --x) {
            if (it.second[x] != nullptr) {
                if (!_mmap) {
                    free(it.second[x]);
                }
                it.second[x] = nullptr;
            }
        }
    }
#ifdef USE_MMAP_RENDERCACHE
    if (_mmap) {
        munmap(_mmap, _mmapSize);
        _mmap = nullptr;
        _mmapSize = 0;
    }
#endif
}

std::string RenderCacheItem::GetModelName(RenderBuffer* buffer)
{
    if (buffer == nullptr) {
        return "";
    } else {
        std::string mname = buffer->GetModelName();
        Replace(mname, "/", "_");
        Replace(mname, "\\", "_");
        Replace(mname, ":", "_");
        Replace(mname, "?", "_");
        Replace(mname, "*", "_");
        Replace(mname, "$", "_");
        return mname;
    }
}

// Node layers have no layer number.
static std::string LayerName(Effect* effect)
{
    EffectLayer* layer = effect->GetParentEffectLayer();
    if (auto* node = dynamic_cast<NodeLayer*>(layer)) {
        if (auto* strand = dynamic_cast<StrandElement*>(layer->GetParentElement())) {
            return fmt::format("node{}", strand->GetNodeNumber(node));
        }
    }
    return std::to_string(layer->GetLayerNumber());
}

std::string RenderCacheItem::FileName(Effect* effect)
{
    std::string elname = effect->GetParentEffectLayer()->GetParentElement()->GetFullName();
    Replace(elname, "/", "_");
    Replace(elname, "\\", "_");
    Replace(elname, ":", "_");
    Replace(elname, "?", "_");
    Replace(elname, "*", "_");
    Replace(elname, "$", "_");
    return fmt::format("{}_{}_{}_{}.cache",
            effect->GetEffectName(), elname,
            LayerName(effect),
            effect->GetStartTimeMS());
}

bool RenderCacheItem::CanRetry() const
{
    return _purged && _purgedInRender != _renderCache->CurrentRender();
}

bool RenderCacheItem::IsFile(const std::string& name) const
{
    return fs::path(_cacheFile).filename() == fs::path(name);
}

RenderCacheItem::RenderCacheItem(RenderCache* renderCache, Effect* effect, RenderBuffer* buffer) : _renderCache(renderCache)
{
    _mmap = nullptr;
    _mmapSize = 0;
    _purged = false;
    _dirty = true;
    std::string mname = GetModelName(buffer);
    assert(mname != "");
    _frameSize[mname] = sizeof(xlColor) * buffer->GetPixelCount();
    _effectName = effect->GetEffectName();
    _cacheFile = renderCache->GetCacheFolder() + GetPathSeparator() + FileName(effect);
    _properties["Effect"] = effect->GetEffectName();
    _properties["Element"] = effect->GetParentEffectLayer()->GetParentElement()->GetFullName();
    _properties["EffectLayer"] = LayerName(effect);
    _properties["StartMS"] = std::to_string(effect->GetStartTimeMS());
    _properties["EndMS"] = std::to_string(effect->GetEndTimeMS());
    _properties["Frames"] = std::to_string(buffer->curEffEndPer - buffer->curEffStartPer + 1);
    _properties["Models"] = "-1";
    for (const auto& it : effect->GetSettings())
    {
        _properties[it.first] = it.second;
    }
    for (const auto& it : effect->GetPaletteMap())
    {
        _properties[it.first] = it.second;
    }
}

bool RenderCacheItem::IsMatch(Effect* effect, RenderBuffer* buffer)
{
    if (_purged) return false;

    // items loaded from disk may be missing keys if the file was damaged
    for (const char* key : { "StartMS", "EndMS", "Frames", "EffectLayer", "Element", "Effect" }) {
        if (_properties.find(key) == _properties.end()) return false;
    }

    if (std::atoi(_properties.at("StartMS").c_str()) != effect->GetStartTimeMS()) return false;

    EffectLayer* el = effect->GetParentEffectLayer();
    if (_properties.at("EffectLayer") != LayerName(effect)) return false;

    Element* e = el->GetParentElement();
    if (_properties.at("Element") != e->GetFullName()) return false;

    int start_ms = std::atoi(_properties.at("StartMS").c_str());
    int end_ms = std::atoi(_properties.at("EndMS").c_str());
    int frame_count = std::atoi(_properties.at("Frames").c_str());
    if (frame_count < 1) frame_count = 1;
    long duration_ms = end_ms - start_ms;
    long fps = (duration_ms * 1000) / (frame_count * 1000);

    if (buffer != nullptr)
    {
        int seqFPS = buffer->frameTimeInMs;
        if (seqFPS != fps) {
            spdlog::get("render")->info("RenderCache no match because FPS {} doesn't match expected {}", fps, seqFPS);
            return false;
        }
        std::string mname = GetModelName(buffer);
        auto fsIt = _frameSize.find(mname);
        if (fsIt == _frameSize.end() || (size_t)fsIt->second != sizeof(xlColor) * buffer->GetPixelCount()) return false;
    }

    if (std::atoi(_properties.at("EndMS").c_str()) != effect->GetEndTimeMS()) return false;
    if (_properties.at("Effect") != effect->GetEffectName()) return false;

    // We only log failures from here on because they should be relatively rare

    // 8 is the number of predefined tags
    if (_properties.size() - 7 != effect->GetSettings().size() + effect->GetPaletteMap().size())
    {
        spdlog::get("render")->debug("RenderCache no match because number of properties is different.");
        return false;
    }

    for (const auto& it : effect->GetSettings())
    {
        if (_properties.find(it.first) == _properties.end()) {
            spdlog::get("render")->debug("RenderCache no match because proprerty not present: " + it.first);
            return false;
        }
        else
        {
            if (_properties.at(it.first) != it.second)
            {
                spdlog::get("render")->debug("RenderCache no match because proprerty different: " + it.first);
                return false;
            }
        }
    }

    for (const auto& it : effect->GetPaletteMap())
    {
        if (_properties.find(it.first) == _properties.end()) {
            spdlog::get("render")->debug("RenderCache no match because pallette map not present: " + it.first);
            return false;
        }
        else
        {
            if (_properties.at(it.first) != it.second)
            {
                spdlog::get("render")->debug("RenderCache no match because pallette map different: " + it.first);
                return false;
            }
        }
    }

    return true;
}

void RenderCacheItem::Delete()
{
    
    if (!_purged && FileExists(_cacheFile)) {
        std::error_code ec;
        if (!fs::remove(_cacheFile, ec)) {
            spdlog::get("render")->warn("Unable to remove cache file " + _cacheFile);
        } else {
            spdlog::get("render")->info("RenderCache removed file " + _cacheFile);
        }
    }
    PurgeFrames();
    _renderCache->RemoveItem(this);
}

void RenderCacheItem::AddFrame(RenderBuffer* buffer)
{
    
    if (buffer == nullptr) {
        spdlog::get("render")->error("RenderCacheItem::AddFrame was passed a null buffer");
        return;
    }
    
    if (buffer->GetPixelCount() == 0) {
        spdlog::get("render")->error("RenderCacheItem::AddFrame was passed a buffer with no pixels in it");
        return;
    }

    if (_purged) {
        return;
    }
    if (_mmap) {
        // need to undo the mmap so we can append frames
        unmmap();
    }
    // allow up to 3 times physical memory
    // This means the render cache will be swapped out ... but I think that is still better than re-rendering
    if (IsExcessiveMemoryUsage(3.0)) {
        spdlog::get("render")->error("RenderCacheItem::AddFrame failed memory available test. This is a bad sign. Rendering will be really slow.");
        PurgeFrames();
        return;
    }

    int frame = buffer->curPeriod - buffer->curEffStartPer;

    std::string mname = GetModelName(buffer);
    if (_frameSize.find(mname) == _frameSize.end()) {
        _frameSize[mname] = sizeof(xlColor) * buffer->GetPixelCount();
    } else {
        if ((size_t)_frameSize[mname] != sizeof(xlColor) * buffer->GetPixelCount()) {
            // the buffer size has changed ... we dont support this.
            spdlog::get("render")->warn("RenderCacheItem::AddFrame buffer size changed ... we dont support this.");
            PurgeFrames();
            return;
        }
    }

    if (_frames.find(mname) == _frames.end()) {
        size_t totFramesSize = buffer->curEffEndPer - buffer->curEffStartPer + 1;
        totFramesSize *= _frameSize[mname];
        if (!_renderCache->Reserve(_collected, totFramesSize)) {
            PurgeFrames();
            return;
        }
        _unsaved += totFramesSize;
        _collected += totFramesSize;
        std::vector<unsigned char *> n;
        _frames[mname] = n;
    }

    if ((size_t)frame >= _frames.at(mname).size()) {
        int maxframe = std::max(frame+1,buffer->curEffEndPer - buffer->curEffStartPer + 1);
        _frames.at(mname).resize(maxframe);
    }

    unsigned char* frameBuffer = (unsigned char *)malloc(_frameSize.at(mname));
    if (frameBuffer == nullptr) {
        spdlog::get("render")->warn("RenderCacheItem::AddFrame failed to allocate frameBuffer of {} bytes.", (size_t)_frameSize.at(mname));
        // Only the first failures: once memory is gone every frame of every row lands here.
        static std::atomic<int> described{ 0 };
        if (described.fetch_add(1) < 3) {
            spdlog::get("render")->warn("Process state at the failed allocation:\n{}", DescribeProcessState());
        }
        PurgeFrames();
        assert(false);
        return;
    }
    memcpy(frameBuffer, buffer->GetPixels(), _frameSize.at(mname));

    if (_frames.at(mname)[frame] != nullptr) {
        free(_frames.at(mname)[frame]);
        _frames.at(mname)[frame] = nullptr;
    }

    _frames.at(mname)[frame] = frameBuffer;
    _dirty = true;

    // Frames can arrive out of order (frame-parallel windows render a chunk
    // concurrently), so the end-of-effect frame is not necessarily the last
    // one added. Latch its arrival and (re)attempt the save on later adds —
    // Save() itself verifies every frame is present before writing.
    if (buffer->curPeriod == buffer->curEffEndPer) {
        _sawEndFrame = true;
    }
    if (_sawEndFrame) {
        // if multi models in this cache then only call save when none of them have null pointers at the end
        for (const auto& itm : _frames) {
            if (itm.second.size() == 0 || itm.second.back() == nullptr) {
                //spdlog::get("render")->warn("RenderCacheItem::AddFrame save abandoned due to null frame.");
                return;
            }
        }
        Save();
    }
}

bool RenderCacheItem::GetFrame(RenderBuffer* buffer)
{
    if (_purged || buffer == nullptr) return false;

    std::string mname = GetModelName(buffer);
    if (_frameSize.find(mname) == _frameSize.end()) {
        spdlog::get("render")->info("RenderCache::GetFrame on model " + mname + " failed due to number of frames difference.");
        return false;
    }

    auto framesIt = _frames.find(mname);
    if (framesIt == _frames.end()) {
        return false;
    }
    auto const& modelFrames = framesIt->second;
    if ((size_t)_frameSize.at(mname) != (sizeof(xlColor) * buffer->GetPixelCount())) {
        spdlog::get("render")->info("RenderCache::GetFrame on model " + mname + " failed due to frame size difference.");
        return false;
    }

    int frame = buffer->curPeriod - buffer->curEffStartPer;
    if (frame >= 0 && (size_t)frame < modelFrames.size() && modelFrames[frame]) {
        // its in memory ... read it from there
        unsigned char* pc = modelFrames[frame];
        if (buffer->GetPixels() != nullptr) {
            memcpy(static_cast<void*>(buffer->GetPixels()), pc, _frameSize.at(mname));
            return true;
        }
    }
    return false;
}

void RenderCacheItem::Touch() const
{
    std::error_code ec;
    fs::last_write_time(_cacheFile, fs::file_time_type::clock::now(), ec);
}

void RenderCacheItem::Save()
{
    if (_purged) return;
    if (!_dirty) return;
    
    if (_mmap) {
        return;
    }

    
    //spdlog::get("render")->debug("Saving render cache file {}.", (const char *)_cacheFile.c_str());

    char zero = 0x00;

    // check all the data is there
    for (const auto& itm : _frames) {
        for (const auto& it : itm.second) {
            // we are missing data
            //assert(false);
            if (it == nullptr) return;
        }
    }

    FILE* fp = std::fopen(_cacheFile.c_str(), "wb");

    if (fp != nullptr) {
        _properties["Models"] = std::to_string((int)_frames.size());
        // write the header fields
        for (const auto& it : _properties) {
            std::fwrite(it.first.c_str(), 1, it.first.size(), fp);
            std::fwrite(&zero, 1, 1, fp);
            std::fwrite(it.second.c_str(), 1, it.second.size(), fp);
            std::fwrite(&zero, 1, 1, fp);
        }

        std::fwrite("RC_HEADEREND", 1, 12, fp);
        std::fwrite(&zero, 1, 1, fp);

        for (const auto& it : _frames) {
            std::fwrite(it.first.c_str(), 1, it.first.size(), fp);
            std::fwrite(&zero, 1, 1, fp);
            std::string numFrames = std::to_string((int)it.second.size());
            std::fwrite(numFrames.c_str(), 1, numFrames.size(), fp);
            std::fwrite(&zero, 1, 1, fp);
            std::string fsize = std::to_string(_frameSize.at(it.first));
            std::fwrite(fsize.c_str(), 1, fsize.size(), fp);
            std::fwrite(&zero, 1, 1, fp);
        }
        _firstFrameOffset = std::ftell(fp);

        // write the frames
        for (const auto& itm : _frames) {
            for (const auto& it : itm.second) {
                assert(it != nullptr);
                if (it != nullptr) {
                    std::fwrite(it, 1, _frameSize.at(itm.first), fp);
                }
            }
        }

        std::fclose(fp);

        remmap();
    } else {
        spdlog::get("render")->warn("    Failed to create file.");
    }
}

bool RenderCacheItem::IsDone(RenderBuffer* buffer) const
{
    if (_purged || buffer == nullptr) return false;
    int frame = buffer->curPeriod - buffer->curEffStartPer;
    std::string mname = GetModelName(buffer);
    auto it = _frames.find(mname);
    if (it == _frames.end()) return false;
    auto const& modelFrames = it->second;
    if (frame < 0 || (size_t)frame >= modelFrames.size()) return false;
    return modelFrames[frame] != nullptr;
}

RenderCacheItem::RenderCacheItem(RenderCache* renderCache, const std::string& filename) : _renderCache(renderCache)
{
    

    _mmap = nullptr;
    _mmapSize = 0;
    _cacheFile = filename;
    fs::path fnPath(_cacheFile);
    _effectName = fnPath.stem().string();
    int idx = _effectName.find('_');
    _effectName = _effectName.substr(0, idx);
    _purged = false;
    _dirty = false;

    FILE* fp = std::fopen(_cacheFile.c_str(), "rb");

    if (fp != nullptr) {
        auto rejectCorrupt = [&](const char* reason) {
            spdlog::get("render")->warn("Cache file {} appears corrupt: {}.", filename, reason);
            _frames.clear();
            _frameSize.clear();
            _purged = true;
            std::fclose(fp);
        };

        std::error_code sec;
        uintmax_t const fileSize = fs::file_size(_cacheFile, sec);
        if (sec) {
            rejectCorrupt("cannot read file size");
            return;
        }

        char headerBuffer[8192];
        memset(headerBuffer, 0x00, sizeof(headerBuffer));
        // leave the last byte as a terminator so a damaged header can't run strlen off the buffer
        size_t const headerRead = std::fread(headerBuffer, 1, sizeof(headerBuffer) - 1, fp);
        const char* const headerEnd = headerBuffer + headerRead;

        const char* ps = headerBuffer;
        auto nextString = [&ps, headerEnd](std::string& out) {
            if (ps >= headerEnd) {
                return false;
            }
            out = ps;
            ps += out.size() + 1;
            return true;
        };

        std::string key;
        bool headerEndFound = false;
        while (nextString(key)) {
            if (key == "RC_HEADEREND") {
                headerEndFound = true;
                break;
            }
            std::string value;
            if (key.empty() || !nextString(value)) {
                break;
            }
            _properties[key] = value;
        }
        if (!headerEndFound) {
            rejectCorrupt("bad header");
            return;
        }

        long const models = std::strtol(_properties["Models"].c_str(), nullptr, 10);
        if (models < 0) {
            rejectCorrupt("bad model count");
            return;
        }

        uintmax_t frameBytes = 0;
        for (long i = 0; i < models; i++) {
            std::string model;
            std::string frames;
            std::string frameSize;
            if (!nextString(model) || !nextString(frames) || !nextString(frameSize)) {
                rejectCorrupt("truncated model list");
                return;
            }
            long const frameCount = std::strtol(frames.c_str(), nullptr, 10);
            long const fsz = std::strtol(frameSize.c_str(), nullptr, 10);
            // bound each model by the file size before multiplying so garbage counts can't overflow or
            // request a huge allocation
            if (frameCount < 0 || fsz <= 0 || (uintmax_t)fsz > fileSize || (frameCount > 0 && (uintmax_t)frameCount > fileSize / (uintmax_t)fsz)) {
                rejectCorrupt("bad frame dimensions");
                return;
            }
            frameBytes += (uintmax_t)frameCount * (uintmax_t)fsz;
            if (frameBytes > fileSize) {
                rejectCorrupt("frame data larger than file");
                return;
            }

            _frames[model].resize(frameCount);
            _frameSize[model] = fsz;
        }

        _firstFrameOffset = ps - headerBuffer;
        if (_firstFrameOffset + frameBytes > fileSize) {
            rejectCorrupt("file is truncated");
            return;
        }
#ifdef USE_MMAP_RENDERCACHE
        if (renderCache->UseMMap()) {
            struct stat st;
            fstat(fileno(fp), &st);
            _mmapSize = st.st_size;
            _mmap = (uint8_t*)mmap(nullptr, _mmapSize, PROT_READ, MAP_PRIVATE, fileno(fp), 0);

            if (_mmap == MAP_FAILED) {
                _mmap = nullptr;
                _mmapSize = 0;
            } else {
                // validate that the file is large enough for all frame data
                size_t expectedSize = _firstFrameOffset;
                for (auto& itm : _frames) {
                    expectedSize += itm.second.size() * _frameSize.at(itm.first);
                }
                if (_mmapSize < expectedSize) {
                    spdlog::get("render")->warn("Cache file {} is truncated (expected {} bytes, got {}). Skipping mmap.",
                        filename, expectedSize, _mmapSize);
                    munmap(_mmap, _mmapSize);
                    _mmap = nullptr;
                    _mmapSize = 0;
                    // fall through to fread path
                } else {
                    size_t cur = _firstFrameOffset;
                    for (auto& itm : _frames) {
                        for (int i = 0; i < (int)itm.second.size(); i++) {
                            itm.second[i] = &_mmap[cur];
                            cur += _frameSize.at(itm.first);
                        }
                    }
                    std::fclose(fp);
                    return;
                }
            }
        }
#endif
        std::fseek(fp, _firstFrameOffset, SEEK_SET);
        for (auto& itm : _frames) {
            for (int i = 0; i < (int)itm.second.size(); i++) {
                uint8_t* frameBuffer = (uint8_t *)malloc(_frameSize.at(itm.first));

                if (frameBuffer == nullptr) {
                    std::fclose(fp);
                    PurgeFrames();
                    spdlog::get("render")->debug("Render Cache Item file {} fails due to memory allocation issue.", filename);
                    return;
                }

                std::fread(frameBuffer, 1, _frameSize.at(itm.first), fp);
                itm.second[i] = frameBuffer;
            }
        }
        std::fclose(fp);
    }
}

void RenderCacheItem::unmmap() {
#ifdef USE_MMAP_RENDERCACHE
    if (_mmap) {
        for (auto& it : _frames) {
            for (int x = it.second.size() - 1; x >= 0; --x) {
                if (it.second[x]) {
                    uint8_t* frameBuffer = (uint8_t *)malloc(_frameSize.at(it.first));
                    memcpy(frameBuffer, it.second[x], _frameSize.at(it.first));
                    it.second[x] = frameBuffer;
                }
            }
        }
        munmap(_mmap, _mmapSize);
        _mmap = nullptr;
        _mmapSize = 0;
    }
#endif
}
void RenderCacheItem::remmap() {
#ifdef USE_MMAP_RENDERCACHE
    if (_mmap) return;
    if (!_renderCache->UseMMap()) return;

    FILE* fp = std::fopen(_cacheFile.c_str(), "rb");
    if (fp != nullptr) {
        struct stat st;
        fstat(fileno(fp), &st);
        _mmapSize = st.st_size;
        _mmap = (uint8_t*)mmap(nullptr, _mmapSize, PROT_READ, MAP_PRIVATE, fileno(fp), 0);
        std::fclose(fp);
        if (_mmap == MAP_FAILED) {
            _mmap = nullptr;
            _mmapSize = 0;
            return;
        }
        // validate file is large enough for all frame data
        size_t expectedSize = _firstFrameOffset;
        for (auto& itm : _frames) {
            expectedSize += itm.second.size() * _frameSize.at(itm.first);
        }
        if (_mmapSize < expectedSize) {
            munmap(_mmap, _mmapSize);
            _mmap = nullptr;
            _mmapSize = 0;
            return;
        }
        size_t cur = _firstFrameOffset;
        for (auto& itm : _frames) {
            for (int i = 0; i < (int)itm.second.size(); i++) {
                if (itm.second[i]) {
                    free(itm.second[i]);
                    itm.second[i] = nullptr;
                }
                itm.second[i] = &_mmap[cur];
                cur += _frameSize.at(itm.first);
            }
        }
        _renderCache->Release(_unsaved, 0);
        _unsaved = 0;
    }
#endif
}


#pragma endregion RenderCacheItem
