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

#include "EffectLayer.h"
#include "Element.h"
#include "EffectSymbolManager.h"
#include "SequenceFaces.h"
#include "SequenceMedia.h"
#include "SongStructureManager.h"
namespace pugi { class xml_node; class xml_document; }
#include <array>
#include <functional>
#include <vector>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <string>
#include <mutex>
#include "UndoManager.h"

class SequenceFile;
class SequenceViewManager;
class CommandExecutor;

#define CURRENT_VIEW -1
#define MASTER_VIEW 0

class Row_Information_Struct
{
public:
    Element *element;
    int Index;
    int RowNumber;
    bool Collapsed;
    int colorIndex;
    int layerIndex;
    int strandIndex = -1;
    int nodeIndex = -1;
    std::string displayName;
    std::string layerName;
    bool submodel = false;
    int nestDepth = 0;
};

struct EffectRange
{
    double StartTime;
    double EndTime;
    EffectLayer* Layer;
    int Row;
};

struct EventPlayEffectArgs
{
    Element* element;
    Effect* effect;
    bool renderEffect;
};

class EffectLayer;
class RenderContext;
class EffectManager;

class SequenceElements : public ChangeListener
{
public:
    SequenceElements(RenderContext *ctx);
    virtual ~SequenceElements();
    bool LoadSequencerFile(SequenceFile& xml_file, pugi::xml_document& doc, const std::string& ShowDir, bool importing = false);
    void Clear();
    void PrepareViews(SequenceFile& xml_file);
    Element* AddElement(const std::string &name, const std::string &type, bool visible, bool collapsed, bool active, bool selected, bool renderDisabled);
    Element* AddElement(int index, const std::string &name, const std::string &type, bool visible, bool collapsed, bool active, bool selected, bool renderDisabled);
    Element* GetElement(const std::string &name) const;
    // All of them: a submodel can have the same full name as a strand of its model.
    std::vector<Element*> GetElementsByFullName(const std::string& name) const;
    // Same scope as GetElement(name): master-view elements plus the
    // submodels/strands of model elements.
    Element* GetElementFromUid(SeqObjectId uid) const;
    // Checks that every element, layer and effect in the sequence has a
    // non-zero id and that no id is held twice. On failure `problem` (if
    // given) describes the first offender.
    bool ValidateUids(std::string* problem = nullptr) const;
    int GetElementIndex(const std::string &name, int view = MASTER_VIEW);
    Element* GetElement(size_t index, int view = MASTER_VIEW) const;
    TimingElement* GetTimingElement(int n);
    TimingElement* GetTimingElement(const std::string& name);
    size_t GetElementCount(int view = MASTER_VIEW) const;
    Row_Information_Struct* GetVisibleRowInformation(size_t index);
    Row_Information_Struct* GetVisibleRowInformationFromRow(int row_number);
    size_t GetVisibleRowInformationSize();
    Row_Information_Struct* GetRowInformation(size_t index);
    Row_Information_Struct* GetRowInformationFromRow(int row_number);
    std::string UniqueElementName(const std::string& basename) const;
    int GetRowInformationSize();
    int GetMaxModelsDisplayed();
    int GetFirstVisibleModelRow();
    Effect* SelectEffectUsingDescription(std::string description);
    Effect* SelectEffectUsingElementLayerTime(std::string element, int layer, int time);
    std::list<std::string> GetAllEffectDescriptions();
    std::list<std::string> GetUniqueEffectPropertyValues(const std::string& id);
    std::list<std::string> GetAllReferencedFiles();
    std::list<std::string> GetAllUsedEffectTypes() const;
    std::list<std::string> GetAllElementNamesWithEffects();
    std::list<std::string> GetAllElementNamesWithEffectsExtended(); // this also gets submodels and strands
    int GetElementLayerCount(std::string elementName, std::list<int>* layers = nullptr);
    std::list<Effect*> GetElementLayerEffects(std::string elementName, int layer);
    bool IsValidEffect(Effect* e) const;
    bool IsValidElement(Element* e) const;
    size_t GetHiddenTimingCount() const;
    void HideAllTimingTracks(bool hide);
    bool GetHideUnusedSubmodels() const { return mHideUnusedSubmodels; }
    void SetHideUnusedSubmodels(bool hide) { mHideUnusedSubmodels = hide; }
    // Display-only model-row filter (the sequencer's prop filter box). Kept
    // apart from Element visibility, which Display Elements owns and the
    // sequence saves. Rows are repopulated by the caller.
    void SetModelRowFilter(std::function<bool(const std::string&)> filter) { _modelRowFilter = std::move(filter); }
    bool HasModelRowFilter() const { return static_cast<bool>(_modelRowFilter); }

    int GetTotalNumberOfModelRows();
    void SetMaxRowsDisplayed(int maxRows);
    int GetMaxRowsDisplayed() const { return mMaxRowsDisplayed; }
    void SetVisibilityForAllModels(bool visibility, int view = MASTER_VIEW);
    void MoveSequenceElement(int index, int dest, int view);
    void MoveElementUp(const std::string &name, int view);
    void MoveElementDown(const std::string &name, int view);
    int SetFirstVisibleModelRow(int row);
    // The row in the visible row information of an index in the row information. A model row
    // scrolled off the top gets a number below -1, which keeps its place among the model rows.
    int GetVisibleRow(int row) const;
    // Call after scrolling: where a row that was at visibleRow is now. by is what SetFirstVisibleModelRow returned.
    int ScrollVisibleRow(int visibleRow, int by) const;
    // The opposite of GetVisibleRow: the index in the row information
    int GetRowFromVisibleRow(int visibleRow) const;
    // What a row shows, to find it again after the row information was rebuilt
    struct RowId {
        SeqObjectId layer;
        std::vector<SeqObjectId> parents; // the elements it is nested under, such as an expanded group
    };
    std::vector<RowId> GetRowIds(int firstRow, int lastRow) const;
    // The index of the first of these rows, -1 if they are not all shown one after the other
    int FindRows(const std::vector<RowId>& ids) const;
    void SetCurrentView(int view);
    void AddMissingModelsToSequence(const std::string &models, bool visible = true);
    int GetCurrentView() const { return mCurrentView; }
    void SetTimingVisibility(const std::string& name);
    void PopulateView(const std::string &models, int view);
    void AddView(const std::string &viewName);
    void RemoveView(int view_index);
    void AddViewToTimings(const std::vector<std::string>& timings, const std::string& name);
    void AddTimingToAllViews(const std::string& timing);
    void AddTimingToView(const std::string& timing, const std::string& name);
    void AddTimingToCurrentView(const std::string& timing);
    int GetIndexOfModelFromModelIndex(int modelIndex);
    int GetElementIndexOfTimingFromListIndex(int timingIndex);
    int GetViewCount();
    void RenameModelInViews(const std::string& old_name, const std::string& new_name);
    // Tag position storage (timeline bookmarks, -1 = unset). The index reaches
    // here straight off the sequence file, so both accessors have to hold the
    // range themselves - a file written with more tags than we store used to
    // run off the end of the array.
    static constexpr int TagCount = 10;
    int GetTagPosition(int tag) const { return (tag >= 0 && tag < TagCount) ? _tagPositions[tag] : -1; }
    void SetTagPosition(int tag, int position) {
        XL_SEQ_MUTATION("SequenceElements::SetTagPosition");
        if (tag >= 0 && tag < TagCount) {
            _tagPositions[tag] = position;
        }
    }
    void ClearTags() {
        XL_SEQ_MUTATION("SequenceElements::ClearTags");
        _tagPositions.fill(-1);
    }

    // Also drops the model from every view definition unless told not to.
    void DeleteElement(const std::string &name, bool removeFromViewDefinitions = true);
    void DeleteElementFromView(const std::string &name, int view);
    void DeleteTimingFromView(const std::string &name, int view);
    void DeleteTimingsFromView(int view);

    void PopulateRowInformation();
    void PopulateVisibleRowInformation();

    void SetSequenceEnd(int ms);
    int GetSequenceEnd() const;
    int GetMaxEffectEndTimeMS() const;
    // Selected Ranges
    size_t GetSelectedRangeCount();
    EffectRange* GetSelectedRange(int index);
    void AddSelectedRange(EffectRange* range);
    void DeleteSelectedRange(int index);
    void ClearSelectedRanges();

    int GetSelectedTimingRow();

    // Rows of timing tracks that are shown now. They come first in the row
    // information, so this is also the index of the first model row there.
    int GetNumberOfTimingRows() const;
    // How many rows the timing tracks may take: ALL_TIMING_ROWS, a third of
    // the rows that fit (AUTO_TIMING_ROWS) or a number, which leaves room for
    // some model rows. With more than that the timing rows scroll on their own.
    // The row information then holds the shown timing rows only, always with
    // the active track among them.
    static constexpr int ALL_TIMING_ROWS = -1;
    static constexpr int AUTO_TIMING_ROWS = 0;
    void SetTimingRowsDisplayed(int rows);
    int GetTimingRowsDisplayed() const { return mTimingRowsDisplayed; }
    // Folded: only the active timing track is shown, or the last one that was.
    void SetTimingRowsFolded(bool folded);
    bool GetTimingRowsFolded() const { return mTimingRowsFolded; }
    // Shown or not
    int GetTotalNumberOfTimingRows() const { return static_cast<int>(mAllTimingRows.size()); }
    int GetFirstVisibleTimingRow() const { return mFirstVisibleTimingRow; }
    // Returns by how many rows it scrolled
    int SetFirstVisibleTimingRow(int row);
    // Index among all timing rows of one of the shown ones, -1 for any other row
    int GetFullTimingRow(int row) const;
    // Scrolls as little as needed to show that layer of the track, and as many of its rows as fit
    void ShowTimingTrack(const Element* element, int layer = 0);
    // Like GetRowInformation, but with every timing row, shown or not
    int GetAllRowInformationSize() const;
    Row_Information_Struct* GetAllRowInformation(size_t index);
    // Which row a row number means after the shown timing rows changed
    struct TimingRowsChange {
        std::vector<int> timingRows; // the new number of each timing row shown before, -1 if it is not shown now
        int modelRows = 0;           // how far the model rows moved
        int modelScroll = 0;         // and by how many rows they scrolled along
        int firstModelRow = 0;       // the first model row shown now
        // An index in the row information
        int Row(int row) const;
        // A visible row as in GetVisibleRow, -1 for a timing row that is not shown now
        int VisibleRow(int row) const;
    };
    // Called whenever the shown timing rows change, for those who keep row numbers
    void SetTimingRowsChanged(std::function<void(const TimingRowsChange&)> changed) { _timingRowsChanged = std::move(changed); }
    // The row of the selected effect after that change. A timing mark stays selected while its
    // row is not shown, so it gets its row back when that is shown again.
    int GetSelectedRow(const TimingRowsChange& change, int row, const Effect* selected) const;
    int GetNumberOfTimingElements();
    int GetNumberOfActiveTimingEffects();
    bool ElementExists(const std::string &elementName, int view = MASTER_VIEW);
    void RenameTimingTrack(std::string oldname, std::string newname);
    bool TimingIsPartOfView(TimingElement* timing, int view) const;
    std::vector<std::string> GetTimingsInView(int view) const;
    std::string GetViewName(int view) const;

    void SetViewsManager(SequenceViewManager* viewsManager);
    // The view definitions were loaded again: selects the view with this name, with the models it has now.
    void ViewsReloaded(const std::string& selectedView);
    SequenceViewManager* GetViewsManager() const { return _viewsManager; }
    std::string GetViewModels(const std::string &viewName) const;

    void SortElements();
    void MoveElement(int index, int destinationIndex);

    void DeactivateAllTimingElements(bool allViews = false);
    void SetFrequency(double frequency);
    double GetFrequency();
    int GetFrameMS();
    int GetMinPeriod();

    std::vector<std::string> GetUsedColours(bool selectedOnly) const;
    int ReplaceColours(RenderContext* ctx, const std::string& from, const std::string& to, bool selectedOnly);
    int SelectEffectsInRowAndTimeRange(int startRow, int endRow, int startMS, int endMS);
    int SelectVisibleEffectsInRowAndTimeRange(int startRow, int endRow, int startMS, int endMS);
    int SelectEffectsInRowAndColumnRange(int startRow, int endRow, int startCol, int endCol);
    void SelectAllEffects();
    void SelectAllEffectsNoTiming();
    void SelectAllEffectsInRow(int row);
    void UnSelectAllEffects();
    void SelectAllElements();
    void UnSelectAllElements();

    EffectLayer* GetEffectLayer(const Row_Information_Struct *s) const;
    EffectLayer* GetEffectLayer(int row);
    EffectLayer* GetVisibleEffectLayer(int row);
    // For an index of GetAllRowInformation
    EffectLayer* GetAllRowsEffectLayer(int row);

    virtual void IncrementChangeCount(Element *el);
    unsigned int GetChangeCount() const { return mChangeCount; }
    unsigned int GetMasterViewChangeCount() const { return mMasterViewChangeCount; }

    bool HasPapagayoTiming() const { return hasPapagayoTiming; }

    UndoManager& get_undo_mgr() { return undo_mgr; }
    // Applies SequenceCommands with validation, undo recording and observers.
    CommandExecutor& GetCommandExecutor() { return *_commandExecutor; }

    EffectSymbolManager& GetEffectSymbolManager() { return _effectSymbolManager; }
    const EffectSymbolManager& GetEffectSymbolManager() const { return _effectSymbolManager; }

    void AddRenderDependency(const std::string &layer, const std::string &model);
    bool GetElementsToRender(std::vector<Element *> &models);

    // A model's face definition was renamed - repoint Faces effects on that
    // model's element (including submodel/strand layers) so they follow the
    // rename. Returns the number of effects updated.
    int RenameModelFaceReferences(const std::string& modelName, const std::string& oldName, const std::string& newName);
    // Same for a model state named as a Faces effect's outline.
    int RenameModelStateOutlineReferences(const std::string& modelName, const std::string& oldName, const std::string& newName);

    bool SupportsModelBlending() const { return supportsModelBlending; }
    void SetSupportsModelBlending(bool b) { supportsModelBlending = b; }

    EffectManager &GetEffectManager();
    RenderContext *GetRenderContext() const { return renderContext; };
    // An edit of the document is under way: a command applying, an undo/redo
    // replay, a command batch, an edit capture (import) or a live preview.
    // Hosts must not start another edit, a merge or anything that yields to
    // the event loop while this is true.
    bool IsEditInProgress();
    // Deleted rows not freed yet (see FreeElementSafely).
    size_t GetElementsAwaitingDelete() const { return mElementsAwaitingDelete.size(); }
    // How long a deleted row is kept before it may be freed. Tests shorten it.
    void SetDeletedRowGraceMs(int64_t ms) { mDeletedRowGraceMs = ms; }

    // Color palettes from the loaded sequence
    const std::vector<std::string>& GetColorPalettes() const { return mColorPalettes; }

    // Media cache management
    SequenceMedia& GetSequenceMedia() { return mSequenceMedia; }
    const SequenceMedia& GetSequenceMedia() const { return mSequenceMedia; }

    // Every value held in any model/submodel/strand/node effect's settings or
    // palette - the set a media entry's stored path must appear in to count
    // as referenced. A text value that happens to equal a media path keeps
    // that entry alive, which is the safe direction for cleanup.
    std::unordered_set<std::string> GetEffectSettingValues() const;

    // Visits every effect layer of every model element, including submodel,
    // strand and node layers, with the owning model's name.
    void ForEachModelEffectLayer(const std::function<void(EffectLayer*, const std::string&)>& fn) const;

    // Forget every media entry that no effect or face definition references,
    // as one undoable step. Embedded payloads are dropped; files on disk are
    // untouched. Returns the number of entries removed.
    int RemoveUnreferencedMedia();

    // Strip the show/media folder prefix off a media entry's stored path and
    // repoint every reference at the relative form. Embedded bytes travel in
    // the document, so an absolute path just pins the sequence to one machine.
    // No-op (returns `path`) when the file is outside the show and media
    // folders, or when the relative key is already taken by another entry.
    // Runs as commands, so it is undoable.
    std::string MakeMediaPathRelative(const std::string& path);

    // Sequence-level face definitions (Matrix/image style only)
    SequenceFaces& GetSequenceFaces() { return mSequenceFaces; }
    const SequenceFaces& GetSequenceFaces() const { return mSequenceFaces; }

    // Song structure regions
    SongStructureManager& GetSongStructureManager() { return mSongStructure; }
    const SongStructureManager& GetSongStructureManager() const { return mSongStructure; }
protected:
private:
    int RenameFacesSetting(const std::string& modelName, const std::string& key, const std::string& oldName, const std::string& newName, const std::string& label);
    int LoadEffects(EffectLayer *layer,
        const std::string &type,
        const pugi::xml_node &effectLayerNode,
        const std::vector<std::string> & effectStrings,
        const std::vector<std::string> & colorPalettes,
        bool importing = false);
    static bool SortElementsByIndex(const Element *element1, const Element *element2)
    {
        return (element1->GetIndex() < element2->GetIndex());
    }
    void addTimingElement(TimingElement *elem, std::vector<Row_Information_Struct> &mRowInformation,
        int &rowIndex, int &timingColorIndex);

    void ClearAllViews();
    std::vector<std::vector <Element*> > mAllViews;

    // A vector of all the visible elements that may not be on screen
    // because they all do not fit. The timing elements will always
    // be the first in this list, but only those that are shown (see
    // SetTimingRowsDisplayed).
    std::vector<Row_Information_Struct> mRowInformation;
    // The rows of every timing track in the view
    std::vector<Row_Information_Struct> mAllTimingRows;
    int GetTimingRowLimit() const;
    // Puts the timing rows to show at the start of mRowInformation
    void LayoutTimingRows();
    // After the limit or the fold changed
    void RelayoutTimingRows();
    // Tells _timingRowsChanged; firstModelRow is the first visible one before the change
    void NotifyTimingRowsChanged(int firstModelRow);
    // A vector of the visible elements that are in shown current window view
    // Scrolling up/down changes this vector. The timing elements will always
    // be the first in this list.
    std::vector<Row_Information_Struct> mVisibleRowInformation;

    std::vector<EffectRange> mSelectedRanges;
    int mSelectedTimingRow;
    SequenceViewManager* _viewsManager = nullptr;
    std::array<int, TagCount> _tagPositions{};
    RenderContext *renderContext = nullptr;
    struct DeletedRow {
        Element* element;
        int64_t freeAfterMs;
    };
    std::vector<DeletedRow> mElementsAwaitingDelete;
    int64_t mDeletedRowGraceMs = 60000;
    void FreeExpiredRows();
    bool StopRenderForRowChange();
    bool StopRenderBeforeAddingRow();
    void FreeElementSafely(Element* e, bool renderStopped);
    double mFrequency;
    int mTimingRowCount = 0;
    int mMaxRowsDisplayed = 0;
    int mCurrentView;
    bool hasPapagayoTiming;
    bool mHideUnusedSubmodels = false;
    std::function<bool(const std::string&)> _modelRowFilter;

    int mSequenceEndMS;
    bool supportsModelBlending;
    bool mCorrectNodeNames = false; // the file being loaded is from a version that saved wrong node names

    // mFirstVisibleModelRow=0 is first model row not the row in Row_Information struct.
    int mFirstVisibleModelRow;
    // Index in mAllTimingRows
    int mFirstVisibleTimingRow = 0;
    int mTimingRowsDisplayed = ALL_TIMING_ROWS;
    bool mTimingRowsFolded = false;
    SeqObjectId mFoldedTimingTrack = 0;
    std::function<void(const TimingRowsChange&)> _timingRowsChanged;
    // Element and layer of each shown timing row when _timingRowsChanged was last told
    std::vector<std::pair<SeqObjectId, int>> mNotifiedTimingRows;
    unsigned int mChangeCount;
    unsigned int mMasterViewChangeCount;
    UndoManager undo_mgr;
    std::unique_ptr<CommandExecutor> _commandExecutor;

    // GetElementFromUid index: uid -> {element, its top-level element}.
    // Rebuilt lazily after the master view's membership changes; a hit is
    // checked against the live elements and a miss falls back to a scan, so
    // ids or submodel rows that change behind its back can't make it lie.
    struct UidIndexEntry {
        Element* element = nullptr;
        Element* top = nullptr;
    };
    void InvalidateUidIndex() { _uidIndexValid = false; }
    void RebuildUidIndexLocked() const;
    Element* ScanForUid(SeqObjectId uid) const;
    mutable std::mutex _uidIndexLock;
    mutable std::unordered_map<SeqObjectId, UidIndexEntry> _uidIndex;
    mutable bool _uidIndexValid = false;

    std::map<std::string, std::set<std::string>> renderDependency;
    std::set<std::string> modelsToRender;
    std::mutex renderDepLock;
    
    std::vector<std::string> mColorPalettes;
    SequenceMedia mSequenceMedia;
    SequenceFaces mSequenceFaces;
    SongStructureManager mSongStructure;
    EffectSymbolManager _effectSymbolManager;
};

