#pragma once

#import <Foundation/Foundation.h>

@class XLSequenceDocument;

NS_ASSUME_NONNULL_BEGIN

// A single source-candidate row exposed to Swift — what the user picks
// from when assigning a destination row's mapping. Fields mirror the
// core C++ AvailableSource struct.
@interface XLImportAvailableSource : NSObject
@property (nonatomic, copy, readonly) NSString* displayName;
@property (nonatomic, copy, readonly) NSString* canonicalName;
@property (nonatomic, copy, readonly) NSString* modelType;
// Per-source timeline summary surfaced in the mapping list (the iPad analogue
// of the desktop per-row timeline column). `effectCount` is the number of
// source effects under this entry; `durationMs` is its last effect's end time.
// Both 0 for sources whose reader doesn't compute them (legacy channel-data
// formats).
@property (nonatomic, assign, readonly) NSInteger effectCount;
@property (nonatomic, assign, readonly) NSInteger durationMs;
@end

// A timing track from the source sequence that the user can choose
// to copy across. `alreadyExists` is true when the active sequence
// already has a timing element with the same name and existing
// effects — the SwiftUI view defaults `selected` to `!alreadyExists`
// to match desktop behaviour.
@interface XLImportTimingTrack : NSObject
@property (nonatomic, copy, readonly) NSString* name;
@property (nonatomic, assign, readonly) BOOL alreadyExists;
@property (nonatomic, assign, readonly) BOOL selected;
@end

// One destination tree row exposed to Swift. Mirrors the
// ImportMappingNode + BasicImportMappingNode core layout. Tree depth
// is at most three (model → strand/submodel → node) — Swift renders
// it via a List/OutlineGroup keyed on `nodeID`.
@interface XLImportMappingRow : NSObject
@property (nonatomic, assign, readonly) intptr_t nodeID;       // opaque pointer-as-int for stable identity
@property (nonatomic, copy, readonly) NSString* model;
@property (nonatomic, copy, readonly) NSString* strand;
@property (nonatomic, copy, readonly) NSString* node;
@property (nonatomic, copy, readonly) NSString* mapping;       // empty if unmapped
@property (nonatomic, copy, readonly) NSString* mappingModelType;
@property (nonatomic, copy, readonly) NSArray<NSString*>* stackedMappings; // extra merged sources (empty for the common case)
@property (nonatomic, assign, readonly) BOOL isGroup;
@property (nonatomic, assign, readonly) BOOL isSubmodel;
@property (nonatomic, assign, readonly) NSInteger effectCount;
@property (nonatomic, assign, readonly) BOOL isConverted;      // the moving head conversion fills this row; nothing to map
@property (nonatomic, copy, readonly) NSArray<XLImportMappingRow*>* children;
@end

// The moving heads of the source and of the layout, when the source moves its
// heads with DMX values (MovingHeadImport in src-core/import_export).
@interface XLMovingHeadScan : NSObject
@property (nonatomic, assign, readonly) BOOL canConvert;
// Set when canConvert is NO: why, in words for the user.
@property (nonatomic, copy, readonly) NSString* problem;
// The source came without its layout: ask for the file, then loadMovingHeadLayout.
@property (nonatomic, assign, readonly) BOOL needsLayout;
@property (nonatomic, copy, readonly) NSArray<NSString*>* sourceHeads; // left to right
@property (nonatomic, copy, readonly) NSArray<NSString*>* heads;       // left to right
@property (nonatomic, copy, readonly) NSArray<NSNumber*>* suggested;   // for each head, an index into sourceHeads
@property (nonatomic, copy, readonly) NSArray<NSString*>* notes;
@end

typedef NS_ENUM(NSInteger, XLMovingHeadFill) {
    XLMovingHeadFillSpread = 0,
    XLMovingHeadFillMirror,
    XLMovingHeadFillRepeat,
    XLMovingHeadFillEnds,
    XLMovingHeadFillCenter,
};

// Bridge for the iPad Import Effects flow. Holds:
//   - the source `.xsq` parsed once (available list + element map)
//   - the destination mapping tree (built from the user's current
//     loaded sequence's models)
//   - mutating ops the SwiftUI mapping view calls (assign / unassign,
//     auto-map, save hints, apply).
//
// Lifetime: created when the user taps Tools → Import Effects… and
// destroyed when the sheet is dismissed. The bridge holds a weak
// reference to the host `XLSequenceDocument` so it can read the
// active sequence and apply mappings against it when the user
// confirms.
@interface XLImportSession : NSObject

// `document` is the active sequence being edited; the import targets
// its loaded models and elements.
- (instancetype)initWithDocument:(XLSequenceDocument*)document NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

// Parse a source `.xsq` (loose) at `path`. Builds the available list
// (every model/strand/node element in the source that has effects)
// AND the destination tree (every model in the active sequence).
// Returns a non-nil error on parse failure.
- (BOOL)loadSourceSequenceAtPath:(NSString*)path
                            error:(NSError**)error NS_SWIFT_NAME(loadSourceSequence(atPath:));

// Number of available source rows + number of destination roots —
// SwiftUI surfaces these as a quick "loaded N source elements,
// M destination models" header.
@property (nonatomic, readonly) NSInteger availableSourceCount;
@property (nonatomic, readonly) NSInteger destinationRootCount;
@property (nonatomic, readonly) NSInteger mappedDestinationCount;

// SwiftUI consumes these as a snapshot — call after every mutating op
// to refresh the displayed lists.
- (NSArray<XLImportAvailableSource*>*)availableSources;
- (NSArray<XLImportMappingRow*>*)destinationRows;
- (NSArray<XLImportTimingTrack*>*)timingTracks;

// Toggle whether a timing track from the source should be imported.
// `name` matches XLImportTimingTrack.name. Unknown names are ignored.
- (void)setTimingTrackImport:(NSString*)name enabled:(BOOL)enabled;

// NO where the moving head conversion takes care of the row.
- (BOOL)canMapSource:(NSString*)sourceDisplayName toRow:(intptr_t)nodeID NS_SWIFT_NAME(canMap(source:toRow:));

// Set / clear the mapping on a destination row. `nodeID` is the
// `intptr_t` from XLImportMappingRow.nodeID; `sourceDisplayName` is
// the source row's display string (or nil to clear).
- (void)setMappingForRow:(intptr_t)nodeID
            sourceDisplayName:(nullable NSString*)sourceDisplayName
                    modelType:(nullable NSString*)modelType;

// Append an additional source onto an already-mapped destination row — the
// "Add Additional" branch of the desktop merge/stack prompt (#6474). The
// primary `mapping` is kept; the extra source is replayed as appended layers
// (separator + layers) at apply time, like the desktop's `_isStackDuplicate`.
- (void)addStackedMappingForRow:(intptr_t)nodeID
              sourceDisplayName:(NSString*)sourceDisplayName
                      modelType:(nullable NSString*)modelType
    NS_SWIFT_NAME(addStackedMapping(forRow:sourceDisplayName:modelType:));

// Sort a destination model's submodel children alphabetically by name
// (#4636). `nodeID` must be a top-level model row; strands keep their
// order. No-op if the row isn't a root model. Returns YES if a re-sort
// happened.
- (BOOL)sortSubmodelsForRow:(intptr_t)nodeID
    NS_SWIFT_NAME(sortSubmodels(forRow:));

// Rebuild the destination mapping tree from the active sequence — used after
// the user edits display elements mid-import so newly-added models appear as
// targets. Mappings on rows that still exist are preserved by (model, strand,
// node) name; rows that vanished drop their mappings.
- (void)rebuildDestinationTree
    NS_SWIFT_NAME(rebuildDestinationTree());

// Run the desktop's Auto Map button: norm pass + aggressive pass +
// every regex hint in `<showdir>/maphints/*.xmaphint`.
- (void)runAutoMap;

// Run the "Auto Map Selected" variant — same passes but limited to
// the destination rows in `selectedNodeIDs` and / or the source rows
// in `selectedSourceDisplayNames`.
- (void)runAutoMapSelectedTargets:(NSArray<NSNumber*>*)selectedNodeIDs
                          sources:(NSArray<NSString*>*)selectedSourceDisplayNames;

// Desktop "AI Map": asks the MAPPING-capable AI service (e.g. Claude
// GenerateModelMapping) for target→source suggestions over the
// currently-unmapped destination rows, applying validated results
// like Auto Map. The network call runs on a utility queue; the
// completion fires on the main queue with the applied-mapping count
// or an error message.
- (void)runAIMapWithCompletion:(void (^)(NSInteger applied, NSString* _Nullable error))completion
    NS_SWIFT_NAME(runAIMap(completion:));

// Write the current mapping state out to a `.xmaphint` file. `path`
// must be writable. Returns NO on write failure.
- (BOOL)saveMapHintsToPath:(NSString*)path;

// IE-3: load a specific `.xmaphint` file and apply its regex hints to
// the destination tree — the same `MatchRegex` AutoMapper pass that the
// show-dir scan runs in `runAutoMap`, but for one user-picked file.
// Returns the number of hint entries applied (0 if none / load failed).
// (The legacy `.xmap` / `.xjmap` formats are wx-bound and would need a
// new core MappingIO module — tracked separately, not here.)
- (int)loadMapHintsFromPath:(NSString*)path
    NS_SWIFT_NAME(loadMapHints(fromPath:));

// Clear every destination mapping (the "Overwrite" branch of the multi-file
// load-hints prompt). The AutoMapper regex pass that `loadMapHints` runs only
// fills *unmapped* rows, so callers that want hints to win over the existing
// mapping call this first.
- (void)clearAllMappings
    NS_SWIFT_NAME(clearAllMappings());

// IE-12: add each mapped source model name as an alias on its
// destination model so future imports auto-map without re-mapping.
// Mirrors the desktop "Update Aliases". `Model::AddAlias` is idempotent
// (dedups / lowercases / rejects self-name), so this can be called
// repeatedly. Marks affected models dirty so `saveLayoutChanges`
// persists the aliases. Returns the number of aliases added.
- (int)updateModelAliasesFromMapping
    NS_SWIFT_NAME(updateModelAliasesFromMapping());

// Does the loaded source carry an `xlights_rgbeffects.xml` (and so possibly
// model face definitions)? Only true for an `.xsq` / package source; every
// other reader reports NO. Gates the import-faces-into-the-sequence toggle,
// mirroring the desktop dialog hiding its checkbox for non-xLights imports.
- (BOOL)sourceHasRGBEffects;

// nil unless the source has moving heads to convert, or something in the way
// that the user can change.
- (nullable XLMovingHeadScan*)movingHeads;
// Scan again with the source's xlights_rgbeffects.xml. Returns nil, or what is wrong.
- (nullable NSString*)loadMovingHeadLayoutAtPath:(NSString*)path NS_SWIFT_NAME(loadMovingHeadLayout(atPath:));
// For each head, the source head it follows with this pattern; nil when it doesn't suit the number of heads.
- (nullable NSArray<NSNumber*>*)movingHeadMappingForFill:(XLMovingHeadFill)fill NS_SWIFT_NAME(movingHeadMapping(for:));
// What the pattern does, for the user.
- (NSString*)movingHeadNoteForFill:(XLMovingHeadFill)fill NS_SWIFT_NAME(movingHeadNote(for:));
// In these, mapping has an index into sourceHeads for each head, or -1 for none.
- (NSArray<NSString*>*)movingHeadStopsForMapping:(NSArray<NSNumber*>*)mapping NS_SWIFT_NAME(movingHeadStops(for:));
- (NSArray<NSString*>*)movingHeadWarningsForMapping:(NSArray<NSNumber*>*)mapping NS_SWIFT_NAME(movingHeadWarnings(for:));
// Which row all the moves would go on, or why there is none.
- (NSString*)movingHeadRowNoteForMapping:(NSArray<NSNumber*>*)mapping NS_SWIFT_NAME(movingHeadRowNote(for:));
// Convert with the next apply. An empty mapping turns it off.
- (void)setMovingHeadMapping:(NSArray<NSNumber*>*)mapping oneRow:(BOOL)oneRow waits:(BOOL)waits
    NS_SWIFT_NAME(setMovingHeads(mapping:oneRow:waits:));
// What the last apply did with the moving heads; empty when it converted none.
- (NSArray<NSString*>*)movingHeadSummary;
- (NSArray<NSString*>*)movingHeadNotes;

// Apply the current mappings to the host document's sequence. Runs
// EffectMapper for each mapped row, registers undo on the document,
// triggers a grid reload. `eraseExisting`, `lock`,
// `convertRenderStyle`, and `importFacesToSequence` are the
// import-options-sheet toggles (`convertRenderStyle` maps to the
// `convertRender` arg of `MapXLightsEffects` — converts per-model render
// style on import; `importFacesToSequence` drives
// `SequencePackage::SetImportFacesToSequence`, storing a source model's
// Matrix face definition in this sequence with its images embedded instead
// of adding it to the mapped layout model). Returns NO if no mappings exist
// or the source sequence wasn't loaded.
- (BOOL)applyImportWithEraseExisting:(BOOL)eraseExisting
                                lock:(BOOL)lock
                  convertRenderStyle:(BOOL)convertRenderStyle
               importFacesToSequence:(BOOL)importFacesToSequence
                                error:(NSError**)error;

// Parse a LOR S5 `.loredit` source at `path` using the wx-free core
// LOREdit reader (the same reader the desktop's ImportS5 uses). Builds
// the available source list (props with effects + per-node/strand
// channels) and the importable timing tracks, then reuses the shared
// destination tree + AutoMapper / MapHints mapping flow. Returns a
// non-nil error on parse failure. Discovery, mapping, AND the effect-synthesis
// apply path (the iPad analogue of desktop MapS5*) are all wired.
- (BOOL)loadLOREditSourceAtPath:(NSString*)path
                          error:(NSError**)error NS_SWIFT_NAME(loadLOREditSource(atPath:));

// Load a Vixen 3 `.tim` file as an EFFECT-import source (IE-25 — the iPad
// analogue of desktop xLightsFrame::ImportVixen3). Parses the .tim + sibling
// SystemConfig.xml via the wx-free core Vixen3 reader and populates the shared
// available/destination tree; apply replays through core MapVixen3*. Returns a
// non-nil error if SystemConfig.xml is missing or the file can't be parsed.
// (Distinct from the timing-only `.tim` path in XLSequenceDocument used by the
// Settings → Timings tab.)
- (BOOL)loadVixen3SourceAtPath:(NSString*)path
                         error:(NSError**)error NS_SWIFT_NAME(loadVixen3Source(atPath:));

// Load a Light-O-Rama Music `.lms` or Animation `.las` file as an EFFECT-import
// source (the iPad analogue of desktop xLightsFrame::ImportLMS — both extensions
// share one XML schema and reader). Parses the document with the wx-free core
// LORMusic reader and populates the shared available/destination tree; apply
// synthesizes On / Color Wash / Twinkle effects (and per-pixel CCR fan-out)
// onto the mapped layers. Returns a non-nil error on parse failure.
- (BOOL)loadLMSSourceAtPath:(NSString*)path
                      error:(NSError**)error NS_SWIFT_NAME(loadLMSSource(atPath:));

// Load a LOR Pixel Editor `.lpe` file as an EFFECT-import source (the iPad
// analogue of desktop xLightsFrame::ImportLPE). Parses the document with the
// wx-free core LORPixelEditor reader and populates the shared
// available/destination tree; apply synthesizes the translated pixel effects
// (per LPE left/right side + layer) onto the mapped layers. Returns a non-nil
// error on parse failure.
- (BOOL)loadLPESourceAtPath:(NSString*)path
                      error:(NSError**)error NS_SWIFT_NAME(loadLPESource(atPath:));

// Load an HLS `.hlsIdata` file as an EFFECT-import source (the iPad analogue of
// desktop xLightsFrame::ImportHLS). Parses the document with the wx-free core
// HLSFile reader and populates the shared available/destination tree; apply
// decodes each mapped channel's per-frame colour stream into On / Color Wash
// effects (with per-pixel CCR strand fan-out). Returns a non-nil error on parse
// failure.
- (BOOL)loadHLSSourceAtPath:(NSString*)path
                      error:(NSError**)error NS_SWIFT_NAME(loadHLSSource(atPath:));

// Load a Vixen 2.x `.vix` file as an EFFECT-import source (the iPad analogue of
// desktop xLightsFrame::ImportVix). Parses the document with the wx-free core
// Vixen2File reader — including the optional sibling `<name>.pro` profile and
// the base64 `<EventValues>` stream — and populates the shared
// available/destination tree; apply decodes each mapped channel's per-frame
// intensity stream into On / Color Wash effects. Returns a non-nil error on
// parse failure (e.g. no channels / no event data resolved).
- (BOOL)loadVixen2SourceAtPath:(NSString*)path
                         error:(NSError**)error NS_SWIFT_NAME(loadVixen2Source(atPath:));

// IE-7 — source-sequence metadata for pre-import warnings. Only meaningful for
// an `.xsq` / package source (nil / 0 / empty for `.loredit` / `.tim`).
// `sourceFrequency` is frames-per-second. `sourceMissingMedia` is only
// populated after the media walk that runs during apply, so query it
// post-apply (it is empty at discovery time).
- (nullable NSString*)sourceVersion;
- (NSInteger)sourceFrequency;
- (NSInteger)targetFrequency;
- (NSArray<NSString*>*)sourceMissingMedia;

@end

NS_ASSUME_NONNULL_END
