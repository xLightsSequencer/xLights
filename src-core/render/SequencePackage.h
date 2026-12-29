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

#include <filesystem>
#include <functional>
#include <pugixml.hpp>

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "render/Element.h"
#include "render/Effect.h"

class Model;
class ModelManager;
class ViewObjectManager;
class SequenceMedia;

/// Options controlling what a `SequencePackage::Pack()` run includes.
/// `excludeAudio` drops the sequence's audio track from the zip;
/// `excludeVideos` drops every video the SequenceMedia walk would
/// otherwise include. Both default false. (Previously there was an
/// "exclude presets" option on desktop; that option stripped the
/// `<effects>` node from rgbeffects, but presets are stored under a
/// different element now so the strip was a no-op. "Exclude Videos"
/// is the replacement since videos routinely carry copyright.)
struct SequencePackOptions {
    bool excludeAudio  = false;
    bool excludeVideos = false;
};

enum class MediaTargetDir
{
    FACES_DIR,
    GLEDIATORS_DIR,
    IMAGES_DIR,
    SHADERS_DIR,
    VIDEOS_DIR,
};

using ProgressCallback = std::function<bool(int pct)>;

class SeqPkgImportOptions {
    public:
        SeqPkgImportOptions();
        virtual ~SeqPkgImportOptions();
        void SetImportActive(bool active);
        bool IsImportActive() const;
        void SetDir(MediaTargetDir dirType, const std::string& dirPath, bool saveAsDefault = false);
        std::string GetDir(MediaTargetDir dirType);
        void RestoreDefaults();
    private:
        bool _importActive = true;
        std::map<MediaTargetDir, std::string> _mediaDirs;
        std::map<MediaTargetDir, std::string> _defaultDirs;
};

class SequencePackage {
    public:
        SequencePackage(const std::filesystem::path& zipFile, const std::string& showDir, const std::string& seqXmlFileName, ModelManager* models);
        virtual ~SequencePackage();
        void Extract();
        void FindRGBEffectsFile();
        bool IsValid() const;
        bool IsPkg();
        bool HasMedia() const;
        bool HasRGBEffects() const;
        bool HasMissingMedia() const;
        bool ModelsChanged() const;
        void SetLeaveFiles(bool leave) {
         _leaveFiles = leave;
        }
        std::string GetTempShowFolder() const;
        SeqPkgImportOptions* GetImportOptions();
        const std::filesystem::path& GetXsqFile();
        // The archive the user actually opened (a .xsqz/.zip). Only meaningful
        // when IsPkg(); GetXsqFile() is a temp-extracted path in that case.
        const std::filesystem::path& GetPkgFile() const { return _pkgFile; }
        pugi::xml_document& GetRgbEffectsFile();
        std::string GetTempDir() const;

        // Pack the current temp directory back into a `.xsqz` at
        // `targetXsqz`, overwriting atomically (writes to a sibling
        // `.tmp`, then renames). Returns true on success. Used by the
        // iPad flow when the user opens a `.xsqz` from Files, edits,
        // and saves — the desktop has its own "Package Sequence"
        // dialog that doesn't go through here.
        bool Repack(const std::filesystem::path& targetXsqz);

        // Pack a self-contained `.xsqz` for the current in-memory
        // sequence + supporting managers. Walks SequenceMedia,
        // every model/view-object's `GetFileReferences()`, and
        // Matrix face images. `xlights_rgbeffects.xml` and
        // `xlights_networks.xml` are derived from `showDir` — no
        // need to pass them. `audioPath` + `altAudioPaths` are
        // gated by `excludeAudio`; `extraFiles` is for caller-
        // specific adjuncts (house background image, `.iseq`
        // data-layer sources).
        //
        // Per-file failures are collected into `outWarnings` as
        // human-readable strings; the package is still produced.
        // Only catastrophic failures (missing `.xsq` / rgbeffects,
        // zipOpen, XML parse, final rename) return false.
        // Atomic write via sibling `.tmp` + rename.
        static bool Pack(const std::filesystem::path& outputXsqz,
                         const std::string& showDir,
                         const std::string& sequenceXsqPath,
                         const std::string& audioPath,
                         const std::vector<std::string>& altAudioPaths,
                         const std::vector<std::string>& extraFiles,
                         SequenceMedia& media,
                         ModelManager& models,
                         ViewObjectManager& viewObjects,
                         SequenceElements& seqElements,
                         const SequencePackOptions& options,
                         std::vector<std::string>* outWarnings = nullptr,
                         ProgressCallback progress = nullptr);

        std::string FixAndImportMedia(Effect* mappedEffect, EffectLayer *target);
        void ImportFaceInfo(Effect* mappedEffect, EffectLayer *target, const std::string& faceName);
        // When set, a source model's Matrix (image) face definition is imported
        // into the target sequence's SequenceFaces store (images embedded in the
        // .xsq) instead of onto the mapped target model in the layout. Applies to
        // both packages and plain .xsq imports. Node/Coro (non-Matrix) faces are
        // unaffected and continue through the legacy layout path.
        void SetImportFacesToSequence(bool b) { _importFacesToSequence = b; }
        // Off: a Faces effect never adds its face definition to a layout model
        // (a change to the layout, outside the sequence's undo).
        void SetImportFacesToLayout(bool b) { _importFacesToLayout = b; }
        bool IsImportFacesToSequence() const { return _importFacesToSequence; }
        // Faces for this target go into the sequence: the option is set, or the
        // target model comes from the base show folder (its local copy is
        // replaced by the base one on load, so a face added to it is lost).
        bool ImportsFacesToSequence(EffectLayer* target) const;
        // A prop with faces of its own, none of them pictures (singing bulbs,
        // node ranges), keeps them: no picture face is brought in for it.
        static bool KeepsOwnFaces(const Model* model);
        // The face an effect imported onto a prop that keeps its own faces names:
        // the one the renderer falls back to when the prop has no faceName, so
        // that a picture face of that name in the sequence is not used instead.
        static std::string OwnFaceFor(const Model* model, const std::string& faceName);
        // Import the source model's Matrix face definition named faceName ("Default"
        // or empty resolves to the model's first Matrix face) into the target
        // sequence, embedding each referenced image. Returns true when a Matrix
        // definition was found and imported (or was already present on the target).
        bool ImportModelFaceToSequence(Effect* mappedEffect, EffectLayer *target, const std::string& faceName);
        // Returns true when the definition resolved at the sequence level in
        // the source (imported or already present) - callers then skip the
        // model-level ImportFaceInfo path.
        bool ImportSequenceFaceInfo(Effect* mappedEffect, EffectLayer *target, const std::string& faceName);
        // Does the source rgbeffects define a face on srcModelName? Empty
        // faceName = any face. Model definitions win over sequence-level
        // ones, so importers must defer when this is true. Returns false
        // when no source rgbeffects is available (best effort).
        bool SourceModelHasFace(const std::string& srcModelName, const std::string& faceName);
        std::filesystem::path CopyMediaToTarget(const std::string& targetFolder, const std::filesystem::path& mediaToCopy);
        std::filesystem::path FindAndCopyAudio(const std::filesystem::path& targetDir);
        // Returns pairs of (shortname, copied_path) for alt tracks found in the package.
        // Entries with an empty path indicate tracks referenced in the XSQ but not bundled.
        std::vector<std::pair<std::string, std::string>> FindAndCopyAltAudioTracks(const std::filesystem::path& targetDir);
        std::list<std::string> GetMissingMedia();
        // Video files referenced by the effects an import added, as stored in
        // their settings, so the host can offer to convert unsupported formats
        // during the import rather than on the next sequence load.
        void AddImportedVideo(const std::string& path) { if (!path.empty()) _importedVideos.insert(path); }
        const std::set<std::string>& GetImportedVideos() const { return _importedVideos; }
        // Delete the files this import copied into the show that a video
        // conversion has since replaced (`convertedFiles`: source -> target, as
        // seqmedia::VideoConversionResult reports it). Files that were already
        // in the show before the import are never touched.
        void RemoveConvertedCopies(const std::map<std::string, std::string>& convertedFiles);

        void SetSequenceElements(SequenceElements *se) { sequenceElements = se; };
        void SetProgressCallback(ProgressCallback cb) { _progressCb = std::move(cb); }
    private:
        bool IsTargetFromBase(EffectLayer* target) const;

        std::string     _showDirectory;
        std::string     _seqXmlFileName;
        ModelManager*   _modelManager;
        bool            _xsqOnly = true;
        bool            _hasRGBEffects{false};
        std::filesystem::path _xsqFile;
        std::string     _xsqName;
        std::filesystem::path _pkgFile;
        std::filesystem::path _tempDir;
        pugi::xml_document _rgbEffects;
        std::filesystem::path _xlNetworks;
        std::filesystem::path _xlEffects;
        std::filesystem::path _pkgRoot;
        bool _leaveFiles = false;
        std::list<std::string> _missingMedia;
        std::set<std::string> _importedVideos;
        std::set<std::filesystem::path> _copiedMedia; // files CopyMediaToTarget created
        std::map<std::string, std::filesystem::path> _media;
        bool _modelsChanged = false;
        bool _importFacesToSequence = false;
        bool _importFacesToLayout = true;
        SeqPkgImportOptions _importOptions;
        SequenceElements *sequenceElements;
        ProgressCallback _progressCb;

        void InitDefaultImportOptions();
        // Plain `.xsq` imports have no zip manifest to enumerate the way
        // Extract() does for a `.xsqz` package. Walk the source show
        // directory instead so FixAndImportMedia() has the same
        // by-filename lookup available, letting Video/Shader/Glediator/
        // SVG references resolve and copy across show folders.
        void IndexSourceMediaFiles(const std::filesystem::path& sourceDir);
};
