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

#include "wx/wx.h"
#include "wx/window.h"

#include <functional>
#include <vector>

#include "render/SongStructureManager.h"

class SequenceElements;
struct SongStructureRegion;

#define HORIZONTAL_PADDING      10
#define PIXELS_PER_MAJOR_HASH   100

#define ZOOM_OUT        0
#define ZOOM_IN         1

#define SCROLL_RIGHT    0
#define SCROLL_LEFT     1

enum class EFFECT_SCREEN_MODE {
    SCREEN_L_R_OFF,
    SCREEN_L_ON,
    SCREEN_R_ON,
    SCREEN_L_R_ON,
    SCREEN_L_R_ACROSS,
};

wxDECLARE_EVENT(EVT_TIME_LINE_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_CHANGED, wxCommandEvent);

class SequenceElements;

class TimeLine : public wxWindow
{
public:
    TimeLine(wxPanel* parent, wxWindowID id, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize,
        long style = 0, const wxString &name = wxPanelNameStr);
    virtual ~TimeLine();
    void Initialize();

    void SetStartTimeMS(int time);
    float GetStartTimeMS() const;

    bool SetPlayMarkerMS(int ms);
    int GetPlayMarker() const;

    void SetZoomMarkerMS(int ms);

    void SetSelectedPositionStart(int pos, bool reset_end = true);
    void SetSelectedPositionStartMS(int time);
    void SetSelectedPositionEnd(int pos);
    void SetSelectedPositionEndMS(int time);
    int GetSelectedPositionStart() const { return mSelectedPlayMarkerStart; }
    int GetSelectedPositionEnd() const { return mSelectedPlayMarkerEnd; }
    int GetSelectedPositionStartMS() const { return mSelectedPlayMarkerStartMS; }
    int GetSelectedPositionEndMS() const { return mSelectedPlayMarkerEndMS; }
    void LatchSelectedPositions();
    void SetMousePositionMS(int ms);
    int GetMousePosition() const { return mMousePosition; }
    void SavePosition();
    void RestorePosition();
    void SetTimelinePosition(int pos);

    void ResetMarkers(int ms);
    void RecalcEndTime();

    void SetStartPixelOffset(int startPixel);
    int GetStartPixelOffset();

    void SetTimeFrequency(int frequency);
    int GetTimeFrequency() const;
    int GetFrameMS() const { return 1000.0 / mFrequency; }

    void SetTimeLength(int ms);
    int GetTimeLength() const;

    void SetZoomLevel(int level);
    int GetZoomLevel() const;
    bool IsFitZoom() const { return mInFitZoom; }
    void SetFitZoom();

    int GetZoomLevelValue() const;
    int GetMaxZoomLevel();
    void ZoomIn();
    void ZoomOut();
    void ZoomSelection();
    int GetTotalViewableTimeMS(int zoom);

    int TimePerMajorTickInMS();
    int TimePerMajorTickInMS(int zoom);
    int PixelsPerMajorTick() const
    {
        return PIXELS_PER_MAJOR_HASH;
    };
    void GetViewableTimeRange(int &StartTime, int &EndTime);

    void GetPositionsFromTimeRange(int startTimeMS, int endTimeMS, EFFECT_SCREEN_MODE &screenMode, int &x1, int &x2, int& x3, int& x4);
    int GetPositionFromTimeMS(int timeMS);

    void SetSequenceEnd(int ms);
    int GetSequenceEnd() const { return mSequenceEndMarkerMS; }

    int GetTimeMSfromPosition(int position);
    int GetAbsoluteTimeMSfromPosition(int position);
    int GetRawTimeMSfromPosition(int position);
    void SetShowAlternateTimingFormat(bool mode) {mShowAlternateTimingFormat = mode;}

    static int RoundToMultipleOfPeriod(int number, double period);

    struct TIME_LINE_CHANGED_ARGS
    {
        int zoomLevel;
        int startPixel;
    };

    void PlayStarted();       // signal the start of play so timeline can adjust marks
    void PlayStopped();       // signal play stop so timeline can adjust marks
    void SetPlayRangeStartMS(int ms); // start line of the range being played, -1 for none
    int GetNewStartTimeMS() const;  // return the time where to begin playing
    int GetNewEndTimeMS() const;    // return the time where to end playing
    int GetCurrentPlayMarkerMS() const { return mCurrentPlayMarkerMS; };
    void GoToTag(int tag);
    void GoToPriorTag();
    void GoToNextTag();
    int GetPriorTag(int pos);
    int GetNextTag(int pos);
    int GetTagPosition(int tag);
    void SetTagPosition(int tag, int position , bool flag = true );
    void ClearTags();
    int GetTagCount();

    // Sync tag positions with SequenceElements (core data store)
    void SyncTagsFrom(const SequenceElements& elements);
    void SyncTagsTo(SequenceElements& elements) const;
    void SetSequenceElements(SequenceElements* elements) { _sequenceElements = elements; }

    //void MoveToLeft(int numberOfPixels);
    //void MoveToRight(int numberOfPixels);
    void RaiseChangeTimeline();
    void CheckNeedToScrollToPlayStart(bool paused = false);
    void EnsureTimeVisible(int startMS, int endMS);
    const static int ZoomLevelValues[];

    static const long ID_ZOOMSEL;
    static const long ID_RESETZOOM;

private:
    DECLARE_EVENT_TABLE()
    void mouseLeftDown(wxMouseEvent& event);
    void mouseRightDown(wxMouseEvent& event);
    void mouseLeftUp(wxMouseEvent& event);
    void mouseMoved(wxMouseEvent& event);
    void OnPopup(wxCommandEvent& event);
    void OnLostMouseCapture(wxMouseCaptureLostEvent& event);
    void OnResize(wxSizeEvent& event);
    void triggerPlay();
    void DrawTag(wxDC& dc, int tag, int position, int y_bottom);
    void RaiseSequenceChange() const;
    void ApplyZoomLevel(int level);
    bool mIsInitialized;
    int mStartTimeMS;
    int mEndTimeMS;
    int mEndPos;
    int _savedPosition;
    int _tagPositions[10];
    SequenceElements* _sequenceElements = nullptr;
    int _rightClickPosition;

    int mStartPixelOffset;
    int mFrequency;
    int mZoomLevel;
    int mMaxZoomLevel;
    int mTimeLength;
    int mCurrentPlayMarkerStart;
    int mCurrentPlayMarkerEnd;
    int mSelectedPlayMarkerStart;
    int mSelectedPlayMarkerEnd;
    int mCurrentPlayMarker;
    int mCurrentPlayMarkerStartMS;
    int mCurrentPlayMarkerEndMS;
    int mSelectedPlayMarkerStartMS;
    int mSelectedPlayMarkerEndMS;
    int mCurrentPlayMarkerMS;
    int mSequenceEndMarker;
    int mSequenceEndMarkerMS;
    int mZoomMarkerMS;
    int mMousePositionMS;
    int mMousePosition;
    bool m_dragging;
    int mMouseDownX = 0;
    bool timeline_initiated_play;
    bool mShowAlternateTimingFormat;
    bool mInFitZoom = false;
    double mFitTimePerMajorTickMS = 0.0;

    void Paint(wxPaintEvent& event);
    void render(wxDC& dc);
    float GetFirstTimeLabelFromPixelOffset(int offset) const;
    int GetPixelOffsetFromStartTime();
    int GetMaxViewableTimeMS();
    int GetTotalViewableTimeMS();
    int GetPositionFromSelection(int position);
    void DrawTriangleMarkerFacingLeft(wxDC& dc, int& play_start_mark, const int& tri_size, int& height);
    void DrawTriangleMarkerFacingRight(wxDC& dc, int& play_start_mark, const int& tri_size, int& height);
    void DrawRectangle(wxDC& dc, int x1, int y1, int x2, int y2);
    void RecalcMarkerPositions();

    // Song structure drawing and interaction
    wxColour GetSongStructureBandColor(const SongStructureRegion& region) const;
    void DrawCollabBands(wxDC& dc, int w);
    void DrawSongStructureBands(wxDC& dc, int w, int h);
    void DrawSongStructureRegions(wxDC& dc, int w, int h);
    void DrawSongStructureBoundaries(wxDC& dc, int w, int h);
    void OnSongStructurePopup(wxCommandEvent& event);
    void CopyEffectsToRegion(int sourceRegionIdx, int targetRegionIdx);
    void ApplyPaletteToRegion(int regionIdx);
    int HitTestBoundary(int x);

    wxPanel* mParent;

    // Song structure interaction state
    bool mDraggingBoundary = false;
    int mDragBoundaryTimeMS = -1;
    std::vector<SongStructureView> mDragSongViews; // before the drag started
    void FinishBoundaryDrag();
    // One undoable song structure edit.
    void EditSongStructure(const std::function<void(SongStructureManager&)>& edit);
    // The tag marks drawn here mirror the sequence's tags, which commands
    // (undo, other peers) change too.
    void PullTags();

    static const long ID_SONG_ADD_BOUNDARY;
    static const long ID_SONG_DELETE_BOUNDARY;
    static const long ID_SONG_EDIT_REGION;
    static const long ID_SONG_CLEAR_STRUCTURE;
    static const long ID_SONG_COPY_EFFECTS_BASE;
    static const long ID_SONG_APPLY_PALETTE;
    static const long ID_SONG_EXPORT_REGION;
    static const long ID_SONG_EXPORT_ALL_REGIONS;

    // Song structure view management
    static const long ID_SONG_VIEW_BASE;  // +index for switching (reserve 50)
    static const long ID_SONG_VIEW_NEW;
    static const long ID_SONG_VIEW_DUPLICATE;
    static const long ID_SONG_VIEW_RENAME;
    static const long ID_SONG_VIEW_DELETE;
};

class TimelineChangeArguments
{
public:
    TimelineChangeArguments(int zoomLevel, int startPixelOffset, int currentTime);
    virtual ~TimelineChangeArguments();
    int ZoomLevel;
    int StartPixelOffset;
    int CurrentTimeMS;

};
