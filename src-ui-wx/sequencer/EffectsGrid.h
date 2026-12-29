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

#ifndef _glpane_
#define _glpane_
#endif

#include "wx/wx.h"
#include "wx/glcanvas.h"
#include "../graphics/xlGraphicsBase.h"
#include "Color.h"
#include "render/SequenceElements.h"
#include "TimeLine.h"
#include "render/EffectLayer.h"
#include "render/Effect.h"
#include "render/Element.h"
#include "sequencer/EffectTreeDialog.h"
#include "render/ValueCurve.h"
#include "RowHeading.h"

#include <functional>
#include <map>
#include <array>
#include <utility>

#define MINIMUM_EFFECT_WIDTH_FOR_SMALL_RECT 4

enum class ACTYPE { SELECT, ON, OFF, SHIMMER, TWINKLE, NILTYPEOVERRIDE };
enum class ACSTYLE { INTENSITY, RAMPUP, RAMPDOWN, RAMPUPDOWN, NILSTYLEOVERRIDE };
enum class ACMODE { FOREGROUND, BACKGROUND, MODENIL, NILMODEOVERRIDE};
enum class ACTOOL { FILL, CASCADE, TOOLNIL, NILTOOLOVERRIDE };

enum class HitLocation {
    NONE,
    LEFT_EDGE,
    LEFT_EDGE_DISCONNECT,
    LEFT,
    CENTER,
    RIGHT,
    RIGHT_EDGE_DISCONNECT,
    RIGHT_EDGE,
    FADE_IN_HANDLE,
    FADE_OUT_HANDLE
};

enum EFF_ALIGN_MODE {
    ALIGN_START_TIMES,
    ALIGN_END_TIMES,
    ALIGN_BOTH_TIMES,
    ALIGN_CENTERPOINTS,
    ALIGN_MATCH_DURATION,
    ALIGN_START_TIMES_SHIFT,
    ALIGN_END_TIMES_SHIFT
};

wxDECLARE_EVENT(EVT_ZOOM, wxCommandEvent);
wxDECLARE_EVENT(EVT_GSCROLL, wxCommandEvent);
wxDECLARE_EVENT(EVT_PLAY_MODEL_EFFECT, wxCommandEvent);
wxDECLARE_EVENT(EVT_EFFECT_DROPPED, wxCommandEvent);
wxDECLARE_EVENT(EVT_EFFECTFILE_DROPPED, wxCommandEvent);

struct EffectDropData;

class MainSequencer;
class PixelBufferClass;
class SequenceData;
class DataLayer;

// this is used to keep track of effect found which might be generating data on a node
typedef struct findDataEffect {
    Element* e = nullptr;
    EffectLayer* el = nullptr;
    NodeLayer* nl = nullptr;
    Effect* ef = nullptr;
    DataLayer* dl = nullptr;

    // helper functions
    int GetStrand() const;
    int GetNode() const;
    std::string GetTypeDescription() const;
    std::string GetName() const;
    std::string GetStrandSubmodel() const;
} findDataEffect;

class EffectsGrid : public GRAPHICS_BASE_CLASS
{

public:
	EffectsGrid(MainSequencer* parent, wxWindowID id, const wxPoint &pos=wxDefaultPosition,
                const wxSize &size=wxDefaultSize,long style=0, const wxString &name=wxPanelNameStr);

	virtual ~EffectsGrid();

    virtual bool drawingUsingLogicalSize() const {
        return true;
    }

    // Public Methods
    void SetStartPixelOffset(int offset);
    void SetSequenceElements(SequenceElements* elements);
    void SetTimeline(TimeLine* timeline);
    bool DragOver(int x, int y);
    void OnDrop(int x, int y);
    void OnDropFiles(int x, int y, const wxArrayString& files);
    bool IsDroppingBetweenTimingMarks() const;
    void ForceRefresh();
    void SetTimingClickPlayMode(bool mode) {mTimingPlayOnDClick = mode;}
    void SetEffectIconBackground(bool mode) {mGridIconBackgrounds = mode;}
    void SetEffectNodeValues(bool mode) {mGridNodeValues = mode;}
    void MoveSelectedEffectUp(bool shift);
    void MoveSelectedEffectDown(bool shift);
    void MoveSelectedEffectLeft(bool shift, bool control, bool alt);
    void MoveSelectedEffectRight(bool shift, bool control, bool alt);
    void SetEffectStatusText(Effect* eff) const;
    void InsertEffectLayerAbove();
    void InsertEffectLayerBelow();
    void ToggleExpandElement(RowHeading* rowHeading);
    void PlayLoopedEffect(Effect* eff, bool loop);

    void DeleteSelectedEffects();
    void FillRegionFromTimingMarks();
    void SetEffectsDescription();
    void ResetEffect();
    void SetEffectsTiming();
    void ProcessDroppedEffect(Effect* effect);
    void DropEffectAt(int row, const std::string& effectName, const std::string& effectSettings, const std::string& effectVersion, int startTime, int endTime, bool takePanelPalette = false);
    void GenerateAIImageForPhrase(Effect* phraseEffect);
    void CutModelEffects(int row_number, bool allLayers);
    void CopyModelEffects(int row_number, bool allLayers, bool incSubModels = false);
    void CopyModelEffectsToModels(int row_number);
    void PasteModelEffects(int row_number, bool allLayers);
    void PasteModelEffectsWithLayers(int row_number);
    void PasteModelEffectsWithSubModelLayers(int row_number);
    void PasteModelEffectsWithSubModelLayers(ModelElement* me, Element* clickedElement = nullptr);
    Effect* GetSelectedEffect() const;
    // Loads the effect that the box being dragged has picked. GetSelectedEffect returns null until then.
    void FinishMarquee();
    int GetSelectedEffectCount(const std::string& effectName) const;
    bool AreAllSelectedEffectsOnTheSameElement() const;
    void ApplyEffectSettingToSelected(const std::string& effectName, const std::string id, const std::string value, ValueCurve* vc, const std::string& vcid);
    void ApplyCallbackToSelected(const std::string& effectName, const std::function<bool(Effect*)>& mutator);
    void ApplyButtonPressToSelected(const std::string& effectName, const std::string id);
    void RemapSelectedDMXEffectValues(const std::vector<std::tuple<int, int, float, int, std::string>>& dmxmappings);
    void ConvertSelectedEffectsTo(const std::string& effectName);
    void DuplicateSelectedEffects();
    void DuplicateSelectedTimingToTrack();
    void CreateTimingFromSelectedEffects();
    bool IsTopModelVisible();
    bool IsMouseOverTiming(int y);

    bool HandleACKey(wxChar key, bool shift = false);
    bool IsACActive();
    void MakeRowVisible(int row);
    void MakeColVisible(int col);
    std::string TruncateEffectSettings(SettingsMap settings, std::string name, int originalStartMS, int originalEndMS, int startMS, int endMS);
    bool DoACDraw(bool keyboard = false, ACTYPE typeOverride = ACTYPE::NILTYPEOVERRIDE, ACSTYLE styleOverride = ACSTYLE::NILSTYLEOVERRIDE, ACTOOL toolOverride = ACTOOL::NILTOOLOVERRIDE, ACMODE modeOverride = ACMODE::NILMODEOVERRIDE);

    void AlignSelectedEffects(EFF_ALIGN_MODE align_mode);
    void AlignSelectedEffectsToTimingMark();
    void CloseGap();

    int GetEffectRow(Effect* ef);
    int GetLayerRow(const EffectLayer* layer) const; // -1 if it has no row now
    // Keeps the row numbers this window holds on to valid
    void TimingRowsChanged(const SequenceElements::TimingRowsChange& change);
    // Paste of a brand new effect (shortcut, command palette), not of a copy.
    // keepNamedState leaves alone settings that already name an outline state.
    Effect* PasteNewEffect(const wxString &data, const wxString &pasteDataVer, bool keepNamedState = false);
    // Fills a just created Faces effect with its face's outline state. Never
    // call this for copies of existing effects.
    void ApplyFaceStateOutline(Effect* effect);
    // The settings for an effect being moved onto another row.
    std::string SettingsForMovedEffect(Effect* effect, EffectLayer* destination) const;
    Effect* OldPaste(const wxString &data, const wxString &pasteDataVer);
    Effect* Paste(const wxString &data, const wxString &pasteDataVer, bool row_paste = false, bool layerMode = false);
    Effect* PasteImpl(const wxString &data, const wxString &pasteDataVer, bool row_paste, bool layerMode);
    int GetStartColumn() { return mRangeStartCol < mRangeEndCol ? mRangeStartCol : mRangeEndCol; }
    int GetStartRow() { return mRangeStartRow < mRangeEndRow ? mRangeStartRow : mRangeEndRow; }
    int GetEndColumn() { return mRangeStartCol < mRangeEndCol ? mRangeEndCol : mRangeStartCol; }
    int GetEndRow() { return mRangeStartRow < mRangeEndRow ? mRangeEndRow : mRangeStartRow; }
    int GetMSFromColumn(int col) const;
    Element* GetActiveTimingElement() const;
    void RaiseSelectedEffectChanged(Effect* effect, bool isNew, bool updateUI = true, bool async = false) const;
    void LockEffects(bool lock);    
    void DisableRenderEffects(bool disable);

    bool EnDisableSelectedModel(int iOverrideState);
    void EnDisableSelectedModelWithRefresh(int iOverrideState = -1);

    bool EnDisableRenderEffects(int iOverrideState);
    void EnDisableRenderEffectsWithRefresh(int iOverrideState = -1);

    bool EnDisableSelectedModelOrEffects(int iOverrideState);
    void EnDisableSelectedModelOrEffectsWithRefresh(int iOverrideState = -1);

    int GetDropRow() const { 
        if (mDragDropping) return mDropRow; 
        return -1;
    }

    void SetRenderDataSources(xLightsFrame *xl, const SequenceData *data) {
        seqData = data;
        xlights = xl;
    }

    void ClearSelection();
    void HorizontalScrolled();

    static EffectLayer* FindOpenLayer(Element* elem, int startTimeMS, int endTimeMS);

    void sendRenderEvent(const std::string &model, int start, int end, bool clear = true);
    void sendRenderDirtyEvent();
    void UnselectEffect(bool force = false);
    void SelectEffect(Effect* ef);
    void ScrollBy(int by);
    // Runs rebuild, which filters the row list, and keeps the selection on the rows it was on.
    // Rows that are no longer shown are deselected until a later call shows them again.
    void RebuildRows(const std::function<void()>& rebuild);
    void ForgetFilteredSelection() { mFilteredSelection = {}; }
    void Draw();
    void UpdateMousePosition(int time) const;
    void CancelMouseOperations();
    // Returns false when no effects are being dragged to another place.
    bool CancelEffectMove();

    int GetDropStartMS() const
    {
        return mDropStartTimeMS;
    }
    bool CanDropEffect() const;
    SequenceElements* GetSequenceElements() const
    {
        return mSequenceElements;
    }

protected:
    bool m_wheel_down = false;
    int mPanGrabTimeMS = 0;
    int mPanGrabRow = 0;

private:
    Effect* GetEffectAtRowAndTime(int row, int ms,int &index, HitLocation &selectionType, int y = -1);
    int GetClippedPositionFromTimeMS(int ms) const;
    void PrepareEffectFiles(Effect* effect);

    void DrawFadeHints(Effect* e, int x1, int y1, int x2, int y2, xlVertexColorAccumulator *backgrounds) const;
    void CreateEffectForFile(int x, int y, const std::string& effectName, const std::string& filename);
    void render(wxPaintEvent& evt);
    void magnify(wxMouseEvent& event);
    void mouseMoved(wxMouseEvent& event);
    void mouseDown(wxMouseEvent& event);
    void mouseWheelMoved(wxMouseEvent& event);
    void mouseReleased(wxMouseEvent& event);
    void rightClick(wxMouseEvent& event);
    void mouseLeftDClick(wxMouseEvent& event);
    void mouseLeftWindow(wxMouseEvent& event);
    void mouseMiddleDown(wxMouseEvent& event);
    void mouseMiddleUp(wxMouseEvent& event);
    void OnLostMouseCapture(wxMouseCaptureLostEvent& event);
    void OnKillFocus(wxFocusEvent& event);

    void CreateEffectIconTextures(xlGraphicsContext *ctx);
    void SetRCToolTip();

    void DrawLines(xlGraphicsContext *ctx) const;
    void DrawSelectedCells(xlGraphicsContext *ctx);
    int DrawEffectBackground(const Row_Information_Struct* ri, const Model* m, const Effect *effect,
                             int x1, int y1, int x2, int y2,
                             xlVertexColorAccumulator *backgrounds) const;

    void DrawTimingEffects(int row);
    void DrawHiddenTimingLines();
    void DrawTimingDivider(xlGraphicsContext* ctx) const;
    void DrawEffects(xlGraphicsContext *ctx);
    void DrawSongStructureOverlays(xlGraphicsContext *ctx);
    void DrawCollabOverlay(xlGraphicsContext *ctx);
    void DrawAgentPresence(xlGraphicsContext *ctx);
    void DrawPlayMarker(xlGraphicsContext *ctx) const;
    void AddTimingLines(const EffectLayer* layer, int colorIndex, int top);
    bool AdjustDropLocations(int x, EffectLayer* el);
    void Resize(int position, bool offset, bool control);
    void RunMouseOverHitTests(int rowIndex, int x,int y);
    void UpdateTimePosition(int time) const;
    void UpdateZoomPosition(int time) const;
    void EstablishSelectionRectangle();
    void UpdateSelectionRectangle();
    void RestoreAdditiveDragBaseSelection();
    void DropMarquee();
    void FinishMarqueeOnIdle();
    void OnMarqueeIdle(wxIdleEvent& event);
    int SelectEffectsInCellRange();
    void UpdateSelectedEffects();
    Effect* FindFirstSelectedEffect() const;
    void ShowSelectedEffect(Effect* effect);
    void RaiseSelectedRowChanged(Element* element);
    void CheckForPartialCell(int x_pos);
    void RaiseEffectDropped(int x, int y) const;
    void RaisePlayModelEffect(Element* element, Effect* effect,bool renderEffect) const;

    std::set<EffectLayer *> GetLayersWithSelectedEffects() const;
    bool MultipleEffectsSelected() const;
    bool GetSelectedEffectsTimeRange(int& startMS, int& endMS) const;
    std::list<Effect*> GetSelectedEffects() const;
    bool PapagayoEffectsSelected() const;
    bool AtLeastOneEffectSelected() const;
    void ResizeSingleEffectMS(int time);
    void ResizeSingleEffect(int position);
    void ResizeMoveMultipleEffectsMS(int time, bool offset);
    void ResizeMoveMultipleEffects(int position, bool offset);
    void ResizeMoveMultipleEffectsByTime(int delta, bool force);
    void ButtUpResizeMoveMultipleEffects(bool right);
    void StretchMultipleEffectsByTime(int delta);
    void ButtUpStretchMultipleEffects(bool right);
    void GetRangeOfMovementForSelectedEffects(int &toLeft, int &toRight) const;
    void MoveAllSelectedEffects(int deltaMS, bool offset) const;
    void ResetEffectMoveDragState();
    // Edge drags and nudges change effects live; the executor records the
    // net result as one step when the gesture ends.
    void BeginLivePreview();
    void EndLivePreview();
    int SnapCursorToTimingMark(int timeMS, int x) const;
    void UpdateEffectMoveDragState(int x, int y, bool snapToTiming, bool altDown, bool shiftDown);
    void OnScrollTimer(wxTimerEvent& event);
    void ApplyEffectMoveDrag();
    void DrawEffectMoveDragOverlay(xlGraphicsContext* ctx);
    void StretchAllSelectedEffects(int deltaMS, bool offset) const;
    int GetRow(int y) const;
    int GetDragStartTimeMS() const;
    void OnGridPopup(wxCommandEvent& event);
    Effect* FillRandomEffects();
    bool OneCellSelected();
    bool ScrollToDropRow();
    Effect* ACDraw(ACTYPE type, ACSTYLE style, ACMODE mode, int intensity, int a, int b, int startMS, int endMS, int startRow, int endRow);
    void ACCascade(int startMS, int endMS, int startCol, int endCol, int startRow, int endRow);
    void ACFill(ACTYPE type, int startMS, int endMS, int startRow, int endRow);
    Effect* CreateACEffect(EffectLayer* el, ACTYPE type, int startMS, int endMS, int startBrightness, int midBrightness, int endBrightness, bool select);
    Effect* CreateACEffect(EffectLayer* el, std::string name, std::string settings, int startMS, int endMS, bool select, std::string pal = "");
    Effect* CreatePartialACEffect(EffectLayer* el, ACTYPE type, int startMS, int endMS, int partialStart, int partialEnd, int startBrightness, int midBrightness, int endBrightness, bool select);
    void TruncateEffect(EffectLayer* el, Effect* eff, int startMS, int endMS);
    int GetEffectBrightnessAt(std::string effName, SettingsMap settings, float pos, long startMS, long endMS);
    Effect* DuplicateAndTruncateEffect(EffectLayer* el, SettingsMap settings, std::string palette, std::string name, int originalStartMS, int originalEndMS, int startMS, int endMS, int offsetMS = 0);
    void TruncateBrightnessValueCurve(ValueCurve& vc, double startPos, double endPos, int startMS, int endMS, int originalLength);
    uint32_t FindChannel(Element* element, int strandIndex, int nodeIndex, uint8_t& channelsPerNode) const;
    void FindEffectsForData(uint32_t channel, uint8_t chans, uint32_t _findDataMS) const;
    void Find();
    void FindNext();
    void FindPrevious();
    void Replace();
    void AddShimmer();
    void RemoveShimmer();

    // Effect Symbol methods
    void CreateSymbolFromEffect();
    void UnlinkEffectFromSymbol();
    void LinkEffectToSymbol(int symbolIndex);

    SequenceElements* mSequenceElements = nullptr;
    bool mIsDrawing = false;
    bool mGridIconBackgrounds;
    bool mTimingPlayOnDClick;
    bool mGridNodeValues = true;
    bool _doubleClick = false;

    int mStartPixelOffset;

    wxWindow* mParent;
    TimeLine* mTimeline;

    int mSelectedRow; // index into the full row list, not the visible rows; -1 for none
    Effect* mSelectedEffect;
    std::string mBreakdownLanguage;
    unsigned int mSelectedEffectCheckedChangeCount = 0;

    xlVertexAccumulator *lines = nullptr;
    xlVertexAccumulator *selectedLinesFixed = nullptr;
    xlVertexAccumulator *selectedLinesLocked = nullptr;
    xlVertexAccumulator *timingEffLines = nullptr;
    xlVertexAccumulator *selectedLines = nullptr;
    xlVertexAccumulator *selectFocusLines = nullptr;
    xlVertexAccumulator *selectFocusLinesLocked = nullptr;
    xlVertexAccumulator *selectFocusLinesDisabled = nullptr;
    xlVertexAccumulator *selectedLinesDisabled = nullptr;
    xlVertexAccumulator *linesDisabled = nullptr;
    xlVertexAccumulator *linesLocked = nullptr;
    xlVertexColorAccumulator *timingLines = nullptr;
    xlVertexColorAccumulator *backgrounds = nullptr;
    xlVertexColorAccumulator *selectedBoxes = nullptr;

    xlVertexTextureAccumulator *texts = nullptr;
    xlTexture *fontTexture = nullptr;
    int curFontSize = 0;
    int curTextOffset = 0; // moves the timing labels down in rows lower than their font

    std::array<float[2], EffectManager::eff_LASTEFFECT> effectIconLocations;
    xlTexture *effectIconTexture;
    xlVertexTextureAccumulator *effectIcons;

    int mResizingMode;
    int mStartResizeTimeMS;
    double mStartFadeInSec;
    double mStartFadeOutSec;
    bool mResizing;
    bool mLivePreview = false;
    bool mDragging;
    bool mDragThresholdExceeded;
    bool mMouseOperationsCancelled;
    bool mIgnoreNextRelease = false;
    bool mDragAddToSelection = false;
    std::vector<std::pair<Effect*, int>> mAdditiveDragBaseSelection;
    unsigned int mAdditiveDragBaseChangeCount = 0;
    bool mMarqueeActive = false;       // a marquee drag has cleared the panels
    bool mMarqueeIdleBound = false;    // waiting for a dialog to close before loading the panels
    Effect* mMarqueePrimary = nullptr; // what the panels will show when the drag ends; may be stale
    int mDragStartRow;
    int mDragStartX;
    int mDragStartTimeMS = 0; // lasso anchor in time so it survives horizontal scroll/zoom
    int mDragStartY;
    int mDragEndX;
    int mDragEndY;
    float magSinceLast;

    EffectLayer* mEffectLayer = nullptr;
    int mResizeEffectIndex = -1;
    Effect* _rightClickEffect = nullptr;

    // Drag And Drop
    bool mDragDropping;
    int mDropStartX;
    int mDropEndX;
    int mDropRow = -1; // a visible row, see SequenceElements::GetVisibleRow
    int mHeadingDropRow = -1; // the drop row that the row headings show
    unsigned int mHeadingChangeCount = 0; // when the row headings were last compared
    int mDropStartTimeMS;
    int mRightClickStartTimeMS;
    int mDropEndTimeMS;

    // Ghost drag-to-move state
    struct EffectMoveSnapshot {
        Effect* effect;
        EffectLayer* origLayer;
        int origStartTimeMS;
        int origEndTimeMS;
        int origVisibleRow; // moves along when the models scroll
        bool hasCollision = false;
    };
    bool mEffectMoveDragging = false;
    bool mEffectMoveDragThresholdExceeded = false;
    bool mEffectMoveDragGroup = false;
    int mEffectMoveDragStartX = 0;
    int mEffectMoveDragStartY = 0;
    int mEffectMoveAnchorRow = 0;
    int mEffectMoveClickOffsetMS = 0;
    Effect* mEffectMoveAnchorEffect = nullptr;
    int mEffectMoveTargetRow = 0;
    int mEffectMoveTargetDeltaMS = 0;
    bool mEffectMoveHasCollision = false;
    bool mEffectMoveCopyMode = false;
    bool mEffectMoveLockTime = false;
    std::vector<EffectMoveSnapshot> mEffectMoveSnapshots;
    int mScrollDir = 0;
    int mHScrollDir = 0;
    int mLastDragX = 0;
    int mLastDragY = 0;
    bool mLastDragSnap = false;
    bool mLastDragAlt = false;
    bool mLastDragShift = false;
    wxTimer mScrollTimer;

    bool mCellRangeSelected;
    bool mPartialCellSelected;
    bool _pastingNewEffect = false;
    bool _keepNamedState = false;
    int mRangeStartCol;
    int mRangeEndCol;
    int mRangeStartRow;
    int mRangeEndRow;
    int mRangeCursorRow;
    int mRangeCursorCol;

    struct FilteredRows {
        std::vector<SequenceElements::RowId> ids;
        bool hidden = false; // by the last RebuildRows
    };
    // What was selected before the row filter hid some of it. Filled only while the rows are filtered.
    struct FilteredSelection {
        FilteredRows heading;
        FilteredRows dropRow;
        bool partialCell = false;
        FilteredRows range;
        bool cellRange = false;
        int rangeTop = -1; // the rows below count from the time it was at this one
        int rangeStartRow = -1;
        int rangeEndRow = -1;
        int rangeCursorRow = -1;
        int rangeStartCol = -1;
        int rangeEndCol = -1;
        int rangeCursorCol = -1;
        int dragStartRow = 0;
        int dragStartX = -1;
    };
    FilteredSelection mFilteredSelection;

    std::string mSearchText;
    int mLastFoundEffectIndex;
    int mSearchRow;

    static const long ID_GRID_MNU_CUT;
    static const long ID_GRID_MNU_COPY;
    static const long ID_GRID_MNU_PASTE;
    static const long ID_GRID_MNU_DELETE;
    static const long ID_GRID_MNU_FIND;
    static const long ID_GRID_MNU_FIND_NEXT;
    static const long ID_GRID_MNU_FIND_PREVIOUS;
    static const long ID_GRID_MNU_REPLACE;
    static const long ID_GRID_MNU_ADD_SHIMMER;
    static const long ID_GRID_MNU_REMOVE_SHIMMER;
    static const long ID_GRID_MNU_RANDOM_EFFECTS;
    static const long ID_GRID_MNU_DESCRIPTION;
    static const long ID_GRID_MNU_RESETEFFECT;
    static const long ID_GRID_MNU_LOCK;
    static const long ID_GRID_MNU_UNLOCK;
    static const long ID_GRID_MNU_RENDERDISABLE;
    static const long ID_GRID_MNU_RENDERENABLE;
    static const long ID_GRID_MNU_FINDEFFECTFORDATA;
    static const long ID_GRID_MNU_TIMING;
    static const long ID_GRID_MNU_UNDO;
    static const long ID_GRID_MNU_REDO;
    static const long ID_GRID_MNU_PRESETS;
    static const long ID_GRID_MNU_BREAKDOWN_PHRASE;
    static const long ID_GRID_MNU_BREAKDOWN_PHRASES;
    static const long ID_GRID_MNU_AI_IMAGE_PHRASE;
    static const long ID_GRID_MNU_AUTOLABEL;
    static const long ID_GRID_MNU_HALVETIMINGS;
    static const long ID_GRID_MNU_BREAKDOWN_WORD;
    static const long ID_GRID_MNU_BREAKDOWN_WORDS;
    static const long ID_GRID_MNU_DUPLICATE_TO_TIMING_TRACK;
    static const long ID_GRID_MNU_ALIGN_START_TIMES;
    static const long ID_GRID_MNU_ALIGN_END_TIMES;
    static const long ID_GRID_MNU_ALIGN_BOTH_TIMES;
    static const long ID_GRID_MNU_ALIGN_CENTERPOINTS;
    static const long ID_GRID_MNU_ALIGN_MATCH_DURATION;
    static const long ID_GRID_MNU_ALIGN_START_TIMES_SHIFT;
    static const long ID_GRID_MNU_ALIGN_END_TIMES_SHIFT;
    static const long ID_GRID_MNU_ALIGN_TO_TIMING_MARK;
    static const long ID_GRID_MNU_CLOSE_GAP;
    static const long ID_GRID_MNU_SPLIT_EFFECT;
    static const long ID_GRID_MNU_DUPLICATE_EFFECT;
    static const long ID_GRID_MNU_CREATE_TIMING_FROM_EFFECT;
    static const long ID_GRID_MNU_FILL_REGION;
    static const long ID_GRID_MNU_CREATE_SYMBOL;
    static const long ID_GRID_MNU_UNLINK_SYMBOL;
    static const long ID_GRID_MNU_LINK_SYMBOL_BASE;
    EventPlayEffectArgs* playArgs = nullptr;

    const SequenceData *seqData = nullptr;
    xLightsFrame *xlights = nullptr;
    Row_Information_Struct* _findDataRI = nullptr;
    uint32_t _findDataMS = 0xFFFFFFFF;

	DECLARE_EVENT_TABLE()
};
