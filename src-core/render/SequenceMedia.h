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

#include "../utils/xlImage.h"
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>


class AnimatedImage;
class ImageLoadJob;
class MediaCacheEntry;
class JobPool;
namespace pugi { class xml_node; }

/**
 * MediaType - Identifies the type of media cached in SequenceMedia
 */
enum class MediaType {
    Image,
    SVG,
    Shader,
    TextFile,
    BinaryFile,
    Video,
    Audio
};

struct ResolvedMediaPath {
    // What to store back into the effect's settings (relative where possible,
    // for portability) and what to actually open. They differ whenever the
    // stored path is relative or had to be re-resolved against the current
    // show/media folders.
    std::string settingsPath;
    std::string loadPath;
};

// The document content of one media entry: what the sequence file stores for
// it, independent of anything loaded or derived from it. Embedded entries
// carry their bytes (base64, exactly as the .xsq stores them) or, for a frame
// series, one base64 PNG per frame. Others are a reference to a file, named
// by the key itself (the path as stored in effect settings); the bytes stay on
// disk and each machine resolves the key against its own show folders.
struct MediaEntryState {
    struct Frame {
        int timeMS = 0;
        std::shared_ptr<const std::string> data;
    };

    std::string key;
    MediaType type = MediaType::Image;
    std::string subtype; // binary files only (e.g. "glediator")
    bool embedded = false;
    // Shared so copies (undo history, serialized logs) don't duplicate a
    // multi-megabyte payload. Embedded entries only.
    std::shared_ptr<const std::string> data;
    std::vector<Frame> frames;

    bool HasPayload() const { return (data && !data->empty()) || !frames.empty(); }
    // Same bytes (or frames) and the same type/flag; the key is not compared.
    bool SameContent(const MediaEntryState& o) const;
    bool operator==(const MediaEntryState& o) const { return key == o.key && SameContent(o); }

    static bool IsEmbeddableType(MediaType t);
    static const char* TypeName(MediaType t);
    static bool TypeFromName(const std::string& name, MediaType& out);

    // Embedded-state builders. Return an empty optional when there is nothing
    // to embed (unreadable file, image that won't encode, no frames).
    static std::optional<MediaEntryState> EmbeddedBytes(const std::string& key, MediaType type, const std::vector<uint8_t>& bytes);
    static std::optional<MediaEntryState> EmbeddedFromFile(const std::string& key, MediaType type, const std::string& sourcePath);
    static std::optional<MediaEntryState> EmbeddedImage(const std::string& key, const xlImage& image);
    static std::optional<MediaEntryState> EmbeddedFrames(const std::string& key, const std::vector<xlImage>& frames, int frameTimeMs);
    static MediaEntryState FileReference(const std::string& key, MediaType type, const std::string& subtype = "");
};

/**
 * MediaCacheEntry - Base class for all cached media entries
 *
 * Provides common path management, embedding, usage tracking, and serialization.
 */
class MediaCacheEntry
{
public:
    MediaCacheEntry(MediaType type);
    MediaCacheEntry(MediaType type, const std::string& filePath);
    MediaCacheEntry(MediaType type, const std::string& path, const std::string& base64Data);
    virtual ~MediaCacheEntry();

    MediaType GetType() const { return _type; }
    const std::string& GetFilePath() const { return _filePath; }
    void SetFilePath(const std::string& path) { _filePath = path; }
    const std::string& GetEmbeddedData() const { return _embeddedData; }
    bool IsEmbedded() const { return _isEmbedded; }
    virtual bool IsEmbeddable() const { return true; }

    void MarkIsUsed(bool used = true) { _used = used; }
    bool IsUsed() const { return _used; }

    // Referenced by sequence metadata (e.g. sequence-level face definitions)
    // rather than an effect's settings - the render pipeline never marks these
    // used, but the data must be retained across unused-media cleanup. The
    // flag is deliberately never recomputed within a session: deleting or
    // repointing the referencing metadata leaves the entry pinned until the
    // next load (conservative - the data may be wanted again), when the marks
    // are rebuilt from the current definitions.
    void SetUsedByMetadata(bool used = true) { _usedByMetadata = used; }
    bool IsUsedByMetadata() const { return _usedByMetadata; }

    // Free decoded/derived data (frames, scaled caches, previews) while
    // keeping the entry and any embedded source data; reloads lazily on next
    // access. Used under memory pressure where erasing an embedded entry
    // would lose document content.
    virtual void UnloadCachedData() { ClearPreview(); }

    void Embed() { if (IsEmbeddable()) _isEmbedded.store(true); }
    void Extract() { _isEmbedded.store(false); }
    bool SaveToFile(const std::string& path) const;

    virtual void Load() = 0;
    bool isLoaded() const { return _loadingDone; }
    virtual bool IsOk() const { return _loadingDone; }
    // The last load found the file online-only and not downloaded yet, so it was not read; a later load retries.
    bool IsAwaitingDownload() const { return _awaitingDownload; }

    // Check if the on-disk file has changed since last load; reload if so.
    virtual void ReloadIfChanged();

    virtual bool LoadFromXml(const pugi::xml_node& node) = 0;
    virtual void SaveToXml(pugi::xml_node& parent) const = 0;

    // Preview frame cache - generates scaled frames for panel previews
    virtual void GeneratePreview(int maxWidth, int maxHeight);
    bool HasPreview() const { std::scoped_lock lock(_cacheMutex); return !_previewFrames.empty(); }
    size_t GetPreviewFrameCount() const { std::scoped_lock lock(_cacheMutex); return _previewFrames.size(); }
    std::shared_ptr<xlImage> GetPreviewFrame(size_t index) const;
    long GetPreviewFrameTime(size_t index) const;
    void ClearPreview();
    void SetPreviewFrames(std::vector<std::shared_ptr<xlImage>>&& frames, int frameTimeMs);

protected:
    // Read a file from disk into _embeddedData as base64
    void LoadRawFromFile(const std::string& filepath);

    // Timestamp helpers for auto-reload of external files
    void RecordFileTimestamp();
    bool HasFileChanged() const;

    MediaType _type;
    std::string _filePath;
    std::string _resolvedPath;      // where _filePath was found on disk (FixFile-resolved); empty until loaded
    std::string _embeddedData;      // Base64 encoded data
    std::atomic_bool _used;
    std::atomic_bool _usedByMetadata{false};
    std::atomic_bool _loadingDone{false};
    std::atomic_bool _isEmbedded{false};
    std::atomic_bool _awaitingDownload{false};
    std::filesystem::file_time_type _fileTimestamp{}; // mtime when loaded from disk
    mutable std::recursive_mutex _cacheMutex;

    // Preview frame cache
    std::vector<std::shared_ptr<xlImage>> _previewFrames;
    std::vector<long> _previewFrameTimes;  // ms per frame
    int _previewWidth = 0;
    int _previewHeight = 0;
};

/**
 * ScaledImageCacheKey - Key for scaled image cache
 */
struct ScaledImageCacheKey {
    int frameNumber;
    int width;
    int height;
    bool suppressGIFBackground;

    bool operator<(const ScaledImageCacheKey& other) const {
        if (frameNumber != other.frameNumber) return frameNumber < other.frameNumber;
        if (width != other.width) return width < other.width;
        if (height != other.height) return height < other.height;
        return suppressGIFBackground < other.suppressGIFBackground;
    }
};

/**
 * ImageCacheEntry - Represents a cached image with its metadata
 */
class ImageCacheEntry : public MediaCacheEntry
{
public:
    ImageCacheEntry();
    ImageCacheEntry(const std::string &filePath);
    ImageCacheEntry(const std::string &path, const std::string &base64Data);
    ImageCacheEntry(const std::string &path, const std::vector<xlImage> &images, int ft, const std::string &base64Data = "");
    ~ImageCacheEntry() override;

    // Image-specific accessors
    // Frame-series entries (foo-1.png..foo-N.png, SuperStar scene animations)
    // have no single source file, so _embeddedData stays empty — but their
    // frames serialize as <Frame> nodes, making them embeddable too.
    bool IsEmbeddable() const override { return !_embeddedData.empty() || _framesEmbeddable; }
    int GetImageCount() const { return _imageCount; }

    int GetImageWidth() const { return _imageWidth; }
    int GetImageHeight() const { return _imageHeight; }

    // Serialization
    bool LoadFromXml(const pugi::xml_node& node) override;
    void SaveToXml(pugi::xml_node& parent) const override;

    // Legacy embed/extract names (delegate to base)
    void EmbedImage() { Embed(); }
    void ExtractImage() { Extract(); }

    bool IsOk() const override {
        return !_frameImages.empty() && _frameImages[0]->IsOk();
    }

    std::shared_ptr<xlImage> GetFrame(int x, bool suppressGIFBackground);
    int GetFrameForTime(int ms, bool loop);
    bool IsFrameBasedAnimation() const { return _frameBasedAnimation; }
    // SVG sources rasterize on demand: GetScaledImage draws the vector at the
    // requested size instead of resampling frame 0
    bool IsVector() const { return !_svgSource.empty(); }

    std::shared_ptr<xlImage> GetScaledImage(int frameNumber, int width, int height, bool bgSuppressed);

    void ClearScaledImageCache();

    void GeneratePreview(int maxWidth, int maxHeight) override;

    void Load() override;
    void ReloadIfChanged() override;
    void UnloadCachedData() override;

    // Pre-cache a base64 PNG string for frame i to avoid re-encoding on save.
    void SetFrameData(std::vector<std::string> data) { _frameData = std::move(data); }
    // The frames an embedded frame series saves as <Frame> nodes: {ms, base64 PNG}.
    std::vector<std::pair<int, std::string>> GetFrameSeries() const;

    // Set animation loaders (called once during app init). xlImage gets the WebP one too,
    // for the pictures of models and view objects.
    static void SetWebPLoader(AnimationLoaderFunc loader) {
        SetWebPImageLoader(loader);
        _webpLoader = std::move(loader);
    }

private:
    void LoadFromFile(const std::string& filepath);
    void LoadFromData(const std::string& base64Data);
    void storeAnimated(AnimatedImageData result);
    void loadAnimated(const std::vector<uint8_t> &data, const AnimationLoaderFunc &loader);
    void loadImage(const std::vector<uint8_t> &data);
    void loadSVG(const std::vector<uint8_t> &data);
    void LoadDeferredFrames();
    int GetExifOrientation(const uint8_t* data, size_t len);

    mutable std::vector<std::string> _frameData; // Base64 encoded PNG per frame (multi-frame embedded, cached to avoid re-encode)
    // <Frame> nodes were read but not yet decoded; _frameData holds them.
    bool _deferredFrames = false;
    int _imageCount = 0;                // Number of frames in image (1 for static, >1 for animated)
    bool _frameBasedAnimation = true;
    bool _framesEmbeddable = false;     // Frames exist only in memory and can be saved as <Frame> nodes

    std::vector<long> _frameTimes;
    std::vector<std::shared_ptr<xlImage>> _frameImages;
    std::vector<std::shared_ptr<xlImage>> _frameImagesNoBG;
    int _imageWidth = 0;
    int _imageHeight = 0;
    long _totalTime = 0;

    std::shared_ptr<xlImage> invalidImage;

    std::string _svgSource;

    // Scaled image cache
    mutable std::map<ScaledImageCacheKey, std::shared_ptr<xlImage>> _scaledImageCache;

    static AnimationLoaderFunc _webpLoader;
};

/**
 * TextMediaCacheEntry - Cached text file content (for TextEffect text-from-file)
 */
class TextMediaCacheEntry : public MediaCacheEntry
{
public:
    TextMediaCacheEntry();
    TextMediaCacheEntry(const std::string& filePath);
    TextMediaCacheEntry(const std::string& path, const std::string& base64Data);

    const std::string& GetContent() const { return _content; }

    void Load() override;
    bool LoadFromXml(const pugi::xml_node& node) override;
    void SaveToXml(pugi::xml_node& parent) const override;

private:
    std::string _content;
};

/**
 * SVGMediaCacheEntry - Cached SVG file content
 */
class SVGMediaCacheEntry : public MediaCacheEntry
{
public:
    SVGMediaCacheEntry();
    SVGMediaCacheEntry(const std::string& filePath);
    SVGMediaCacheEntry(const std::string& path, const std::string& base64Data);

    const std::string& GetSVGContent() const { return _svgContent; }

    // Generate a thumbnail by rasterizing the SVG at the given max dimensions
    std::shared_ptr<xlImage> GetThumbnail(int maxWidth, int maxHeight);

    void GeneratePreview(int maxWidth, int maxHeight) override;

    void Load() override;
    void ReloadIfChanged() override;
    bool LoadFromXml(const pugi::xml_node& node) override;
    void SaveToXml(pugi::xml_node& parent) const override;

private:
    std::string _svgContent;
    std::shared_ptr<xlImage> _thumbnail;
    int _thumbW = 0, _thumbH = 0;
};

class ShaderConfig;
class SequenceElements;

/**
 * ShaderMediaCacheEntry - Cached shader source (.fs files)
 */
class ShaderMediaCacheEntry : public MediaCacheEntry
{
public:
    ShaderMediaCacheEntry();
    ShaderMediaCacheEntry(const std::string& filePath);
    ShaderMediaCacheEntry(const std::string& path, const std::string& base64Data);
    ~ShaderMediaCacheEntry() override;

    const std::string& GetShaderSource() const { return _shaderSource; }

    // Get or create the parsed ShaderConfig. Caches the result.
    // sequenceElements is needed for timing track enumeration.
    ShaderConfig* GetShaderConfig(SequenceElements* sequenceElements);

    void Load() override;
    void ReloadIfChanged() override;
    bool LoadFromXml(const pugi::xml_node& node) override;
    void SaveToXml(pugi::xml_node& parent) const override;

private:
    std::string _shaderSource;
    ShaderConfig* _shaderConfig = nullptr;
};

/**
 * BinaryMediaCacheEntry - Cached binary file data (Glediator files, etc.)
 */
class BinaryMediaCacheEntry : public MediaCacheEntry
{
public:
    BinaryMediaCacheEntry();
    BinaryMediaCacheEntry(const std::string& filePath, const std::string& subtype = "");
    BinaryMediaCacheEntry(const std::string& path, const std::string& base64Data, const std::string& subtype);

    // Binary files (Glediator, etc.) cannot be embedded — readers open files directly from disk
    bool IsEmbeddable() const override { return false; }

    const std::vector<uint8_t>& GetData() const { return _data; }
    const std::string& GetSubtype() const { return _subtype; }

    void Load() override;
    bool LoadFromXml(const pugi::xml_node& node) override;
    void SaveToXml(pugi::xml_node& parent) const override;

private:
    std::vector<uint8_t> _data;
    std::string _subtype;  // e.g., "glediator"
};

/**
 * VideoMediaCacheEntry - Path-only entry for video files (too large to embed)
 */
class VideoMediaCacheEntry : public MediaCacheEntry
{
public:
    VideoMediaCacheEntry();
    VideoMediaCacheEntry(const std::string& filePath);

    bool IsEmbeddable() const override { return false; }
    bool IsOk() const override;

    // Returns the resolved absolute path for VideoReader to open
    const std::string& GetResolvedPath() const { return _resolvedPath; }

    // Generate a thumbnail from the first frame of the video
    std::shared_ptr<xlImage> GetThumbnail(int maxWidth, int maxHeight);

    void GeneratePreview(int maxWidth, int maxHeight) override;

    // Total duration in milliseconds. Lazily probed on first call
    // (via `VideoReader::GetVideoLength`) and cached for the entry's
    // lifetime — subsequent calls are free. Returns 0 when the file
    // can't be opened.
    int GetDurationMS();

    // Width and height of the video itself, read on the first call and kept.
    // 0, 0 when the file can't be opened.
    std::pair<int, int> GetNativeSize();

    void Load() override;
    bool LoadFromXml(const pugi::xml_node& node) override;
    void SaveToXml(pugi::xml_node& parent) const override;

private:
    std::shared_ptr<xlImage> _thumbnail;
    int _thumbW = 0, _thumbH = 0;
    // -1 sentinel: not yet probed. 0: probed and failed. >0: duration.
    std::atomic<int> _durationMS{-1};
    std::optional<std::pair<int, int>> _nativeSize;
};

/**
 * AudioMediaCacheEntry - Path-only entry for audio files (too large to embed)
 *
 * Audio files are never embedded in the sequence — they are always referenced
 * by path. Loading the actual audio data is handled separately by AudioManager
 * in SequenceFile; this entry exists purely for inventory and file management
 * purposes within the media panel.
 */
class AudioMediaCacheEntry : public MediaCacheEntry
{
public:
    AudioMediaCacheEntry();
    explicit AudioMediaCacheEntry(const std::string& filePath);

    bool IsEmbeddable() const override { return false; }

    void Load() override;
    bool LoadFromXml(const pugi::xml_node& node) override;
    void SaveToXml(pugi::xml_node& parent) const override;
};

/**
 * SequenceMedia - Manages all media caching for a sequence
 *
 * Provides unified access to images, SVGs, shaders, text files, binary files,
 * and videos referenced by effects. Supports embedding media directly in the
 * xsq file for portability. All file resolution goes through FileUtils::FixFile() so
 * effects don't need access to xLightsFrame::CurrentDir.
 */
class SequenceMedia
{
public:
    SequenceMedia();
    ~SequenceMedia();

    // === Image-specific API (existing, unchanged) ===
    std::shared_ptr<ImageCacheEntry> GetImage(const std::string& filepath);
    ResolvedMediaPath ResolveImagePath(const std::string& filepath) const;
    static ResolvedMediaPath ResolveFilePath(const std::string& filepath);
    bool HasImage(const std::string& filepath) const;
    // True when `filepath` is not cached and does not resolve to a file on
    // disk. The miss is remembered and the first one for a path is logged.
    // A miss is otherwise never cached, so callers on the per-frame render path
    // re-ran the FixFile probe - a filesystem walk that reaches iCloud's
    // FileProvider over XPC on Apple platforms - for every frame, multiplied by
    // each frame-parallel clone's fresh effect cache.
    bool IsImageMissing(const std::string& filepath);
    // Drop the remembered misses so the next probe re-checks the filesystem.
    void ClearMissingImages();
    // Create the cache entry without decoding (GetImage loads eagerly)
    void RegisterImage(const std::string& filepath);
    void QueueImageLoad(const std::string& filepath, const std::string& loadPath, JobPool& pool);
    // Queue every cached-but-undecoded image (i.e. the embedded ones, which no
    // effect's loadFiles reaches) so they decode on the pool like the rest.
    void QueueUnloadedImages(JobPool& pool);
    void WaitForImageLoads();
    // Flag/query an entry as referenced by sequence metadata (see
    // MediaCacheEntry::SetUsedByMetadata); no-op when the path isn't cached
    void MarkUsedByMetadata(const std::string& filepath, bool used = true);
    bool IsUsedByMetadata(const std::string& filepath) const;
    void AddAnimatedImage(const std::string& filepath, int msFrameTime);
    void RemoveImage(const std::string& filepath);
    void EmbedImage(const std::string& filepath);
    void EmbedAllImages();
    void AddEmbeddedImage(const std::string& name, const xlImage& image);
    void AddEmbeddedImage(const std::string& name, const std::string& imageData);
    void AddEmbeddedImage(const std::string& name, const std::vector<xlImage>& frames, int frameTimeMs);
    // Embed an image directly from a file on disk, keyed by `name` (which need
    // not equal `sourceFilePath` - used by import to embed under the path the
    // definition references while reading the bytes from an extracted/resolved
    // physical file). Preserves the original file bytes/format. No-op if `name`
    // is already cached or the file can't be read.
    void AddEmbeddedImageFromFile(const std::string& name, const std::string& sourceFilePath);
    void ExtractImage(const std::string& filepath);
    void ExtractAllImages();
    bool ExtractImageToFile(const std::string& oldPath, const std::string& newPath);
    bool RenameImage(const std::string& oldPath, const std::string& newPath);
    size_t GetImageCount() const { return _imageCache.size(); }
    std::vector<std::string> GetImagePaths() const;

    std::vector<std::pair<std::string, std::string>> GetImageRelocations() const;
    void RecordRelocation(const std::string& from, const std::string& to);
    void ClearRelocations();

    std::vector<std::string> GetShaderPaths() const;

    // === Type-specific retrieval (create-on-first-access, resolve via FileUtils::FixFile) ===
    std::shared_ptr<TextMediaCacheEntry> GetTextFile(const std::string& filepath);
    std::shared_ptr<SVGMediaCacheEntry> GetSVG(const std::string& filepath);
    std::shared_ptr<ShaderMediaCacheEntry> GetShader(const std::string& filepath);
    std::shared_ptr<BinaryMediaCacheEntry> GetBinaryFile(const std::string& filepath, const std::string& subtype = "");
    std::shared_ptr<VideoMediaCacheEntry> GetVideo(const std::string& filepath);
    std::shared_ptr<AudioMediaCacheEntry> GetAudio(const std::string& filepath);

    // === Cross-type queries ===
    bool HasMedia(const std::string& filepath) const;
    void RemoveMedia(const std::string& filepath);
    // Re-key a cache entry across any media type. Only touches the
    // in-memory cache — callers are responsible for any on-disk
    // move + walking effect settings to rewrite references. No-op
    // if `oldPath` isn't found or `newPath` already exists.
    // Returns true on successful rename.
    bool RenameMedia(const std::string& oldPath, const std::string& newPath);
    // Reload a non-embedded entry from disk (erases and re-creates the cache entry)
    bool ReloadMedia(const std::string& filepath);
    // Force-insert a fresh entry at `filepath` with `resolvedPath` as its physical
    // file path. Unlike GetXxx(), this always creates a new entry at `filepath` and
    // never returns an existing entry that happens to share the same resolved path.
    // Also removes any other cache entry whose resolved path equals `resolvedPath`
    // to prevent the duplicate-path check from suppressing future GetXxx() calls.
    // Use this after a re-select or bulk-find where the exact replacement file is known.
    void ForceRefreshEntry(const std::string& filepath, const std::string& resolvedPath, MediaType type);
    size_t GetMediaCount() const;
    std::vector<std::pair<std::string, MediaType>> GetAllMediaPaths() const;
    // Returns {isEmbedded, isEmbeddable} for any media path across all caches
    std::pair<bool, bool> GetMediaEmbedState(const std::string& filepath) const;
    // Moves when the content behind a path already in use may have changed, so frames drawn with it are old.
    uint64_t GetContentGeneration() const { return _contentGeneration; }
    // Stays the same across runs while the embedded media does.
    size_t GetEmbeddedContentHash() const;
    // Copy `src`'s embedded entry for `filepath` (image, text, SVG or shader)
    // into this cache, keeping it embedded. Returns true when `src` holds
    // `filepath` embedded; an entry already cached here is left untouched.
    bool CopyEmbeddedMedia(const SequenceMedia& src, const std::string& filepath);
    // Key of the embedded entry `filepath` refers to - exact, else matched by
    // resolved path. Empty when there is none.
    std::string FindEmbeddedKey(const std::string& filepath) const;

    // === Document-level entry access (used by the media commands) ===
    // The stored content of the entry at exactly `key`; empty when none.
    std::optional<MediaEntryState> GetEntryState(const std::string& key) const;
    // Every embedded entry by key, held so a later look can tell which
    // embedded entries were added, replaced or removed meanwhile.
    std::map<std::string, std::shared_ptr<const MediaCacheEntry>> GetEmbeddedEntries() const;
    // The stored content of `entry`, held under `key`.
    static MediaEntryState StateOf(const std::string& key, const MediaCacheEntry& entry);
    // The entry at `key` as it would be once embedded: its current bytes
    // (loading them from disk if not yet loaded), embedded=true. Empty when
    // there is no such entry, its type can't be embedded or it has no bytes.
    std::optional<MediaEntryState> GetEmbeddableState(const std::string& key);
    // The entry at `key` re-read from its file on disk, embedded=true.
    std::optional<MediaEntryState> ReadEmbeddableStateFromDisk(const std::string& key) const;
    // True when `key` resolves to a file on disk.
    static bool ExistsOnDisk(const std::string& key);
    // Write the embedded bytes of `key` to `path`. Not a document change.
    bool WriteEmbeddedToFile(const std::string& key, const std::string& path) const;
    // Make the entry at state.key hold `state`: creates it, replaces its
    // content or type, embeds or extracts it. Usage marks are kept. A file
    // reference is (re)loaded from disk; when the file isn't there and the
    // entry already holds the same media embedded, the bytes stay in memory
    // (marked not embedded) so nothing goes blank. `contentChanged` reports
    // whether what renders from the entry may have changed (false for a pure
    // embed/extract flag flip). Returns false, changing nothing, for an
    // embedded state of a type that can't be embedded.
    bool PutEntry(const MediaEntryState& state, bool* contentChanged = nullptr);

    // === Generalized embed/extract ===
    void EmbedMedia(const std::string& filepath);
    void EmbedAllMedia();
    void ExtractMedia(const std::string& filepath);
    void ExtractAllMedia();
    // Text, SVG, shader and binary entries only. Re-reads an embedded entry
    // from its file on disk and keeps it embedded. Returns false, leaving the
    // entry as it was, when it isn't embedded or the file can't be read.
    bool ReembedMediaFromDisk(const std::string& filepath);
    // Text, SVG, shader and binary entries only. Makes an embedded entry
    // external; when its file isn't on disk the embedded data is first written
    // to `destPath`. The entry is then re-read from disk so later edits to the
    // file are picked up. Returns false, leaving it embedded, if the write fails.
    bool ExtractMediaToDisk(const std::string& filepath, const std::string& destPath);

    // === Query helpers ===
    std::vector<std::string> GetVideoFilePaths() const;

    // What the reader a render uses says about a video file: length in
    // milliseconds (0 when the file can't be read) and native size.
    struct VideoReaderInfo {
        int lengthMS = 0;
        int width = 0;
        int height = 0;
    };
    VideoReaderInfo GetVideoReaderInfo(const std::string& resolvedPath);

    // Opening that reader is slow. While one of these lives, each file is
    // opened once, also one that can't be read. Keep it no longer than one pass
    // over the effects: the answer changes with the decoder chosen in
    // Preferences, and when a file is unlocked or downloaded, neither of which
    // shows in the file's time or size.
    class KeepVideoReaderInfo {
    public:
        explicit KeepVideoReaderInfo(SequenceMedia& media);
        ~KeepVideoReaderInfo();
        KeepVideoReaderInfo(const KeepVideoReaderInfo&) = delete;
        KeepVideoReaderInfo& operator=(const KeepVideoReaderInfo&) = delete;

    private:
        SequenceMedia& _media;
        bool _outermost = false;
    };

    // === Lifecycle ===
    void Clear();
    void MarkAllUnused();
    void RemoveUnusedMedia();

    // Memory-pressure helpers. `PurgePreviewCaches` drops every
    // entry's preview-frame strip (the thumbnail arrays built for
    // the media picker / effect panels) and, for image entries,
    // the unbounded `_scaledImageCache`. Entries themselves stay —
    // only the render-time / UI-time derivatives are freed. Cheap
    // to call; previews rebuild on next access.
    void PurgePreviewCaches();

    // === Serialization ===
    bool LoadFromXml(const pugi::xml_node& node);
    void SaveToXml(pugi::xml_node& parent) const;

private:
    friend class ImageLoadJob;
    void LoadQueuedImage(const std::string& filepath);
    // Helper to resolve relative paths via FileUtils::FixFile
    static std::string ResolvePath(const std::string& filepath);
    // ResolvePath, retried after dropping FixFile's memo of missing files
    static std::string ResolveOnDisk(const std::string& filepath);
    void RegisterImage(const std::string& filepath, const std::string& loadPath);
    // Exact-key lookup across every cache. Caller holds _cacheMutex.
    std::shared_ptr<MediaCacheEntry> FindEntryLocked(const std::string& key) const;
    // Erase `key` from every cache. Caller holds _cacheMutex.
    void EraseEntryLocked(const std::string& key);

    std::vector<std::pair<std::string, std::string>> _pendingRelocations;

    // Per-type caches
    std::map<std::string, std::shared_ptr<ImageCacheEntry>> _imageCache;
    std::map<std::string, std::shared_ptr<ImageCacheEntry>> _imageResolvedCache;
    // Removes an image from _imageCache and every _imageResolvedCache alias of it,
    // so a later GetImage can't hand the dropped entry back. Caller holds _cacheMutex.
    void EraseImageLocked(const std::string& filepath);
    std::map<std::string, std::shared_ptr<TextMediaCacheEntry>> _textCache;
    std::map<std::string, std::shared_ptr<SVGMediaCacheEntry>> _svgCache;
    std::map<std::string, std::shared_ptr<ShaderMediaCacheEntry>> _shaderCache;
    std::map<std::string, std::shared_ptr<BinaryMediaCacheEntry>> _binaryCache;
    std::map<std::string, std::shared_ptr<VideoMediaCacheEntry>> _videoCache;
    std::map<std::string, std::shared_ptr<AudioMediaCacheEntry>> _audioCache;

    // Paths IsImageMissing() has already resolved and found nothing for.
    std::set<std::string> _missingImages;
    std::atomic<uint64_t> _contentGeneration{ 0 };

    // By resolved path. Set only while a KeepVideoReaderInfo lives.
    std::optional<std::map<std::string, VideoReaderInfo>> _videoReaderInfo;

    mutable std::recursive_mutex _cacheMutex;
    std::mutex _imageLoadMutex;
    std::condition_variable _imageLoadComplete;
    std::set<std::string> _queuedImageLoads;
    size_t _pendingImageLoads = 0;
};
