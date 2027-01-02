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

#include "wx/window.h"
#include <pugixml.hpp>
#include "render/SequenceElements.h"
#include "wx/wx.h"
#include "Color.h"

#include <vector>

#define HORIZONTAL_PADDING          10
#define PIXELS_PER_MAJOR_HASH       100
#define DEFAULT_ROW_HEADING_HEIGHT  RowHeading::rowHeadingSize
#define DEFAULT_ROW_HEADING_MARGIN  FromDIP(16)

wxDECLARE_EVENT(EVT_ROW_HEADINGS_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_SHOW_DISPLAY_ELEMENTS, wxCommandEvent);
class MainSequencer;

class RowHeading : public wxWindow
{
public:
    //RowHeading(wxScrolledWindow* parent);
    RowHeading(MainSequencer* parent, wxWindowID id, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize,
               long style = 0, const wxString &name = wxPanelNameStr);
    virtual ~RowHeading();
    
    void SetSequenceElements(SequenceElements* elements);
    void SetSelectedRow(int row_number);
    int GetSelectedRow() const { return mSelectedRow; }
    void ScrollBy(int by);
    int getWidth() const;
    int getHeight() const;
    int GetMaxRows();
    void SetCanPaste(bool value) { mCanPaste = value; }
    void ToggleExpand(Element * element);
    void SelectTiming(int timing);
    
    void SetShowGroupEffectIndicator(bool b) { groupEffectIndicator = b; }
    // false when a visible row has gained or lost its effect mark or its red name since the last paint
    bool AreRowMarksDrawn() const;

    static int rowHeadingSize;
    // The line between the timing rows and the models, drawn here and in the grid
    static xlColor TimingDividerColor() { return { 128, 128, 128 }; }

    // Keeps the row number of the selected heading valid
    void TimingRowsChanged(const SequenceElements::TimingRowsChange& change);
    
protected:
private:
    DECLARE_EVENT_TABLE()

    // What render() shows of a visible row that an edit can change without changing the rows
    struct RowMarks {
        bool hasEffects = false;
        bool renderDisabled = false;
        bool operator==(const RowMarks&) const = default;
    };
    std::vector<RowMarks> GetRowMarks() const;

    void render(wxPaintEvent& event);
    void mouseLeftDown(wxMouseEvent& event);
    void mouseLeftUp(wxMouseEvent& event);
    void mouseEnter(wxMouseEvent& event);
    void mouseLeave(wxMouseEvent& event);
    void mouseMove(wxMouseEvent& event);
    void mouseWheelMoved(wxMouseEvent& event);
    void OnLostMouseCapture(wxMouseCaptureLostEvent& event);
    void ProcessTooltip(wxMouseEvent& event);
    void rightClick(wxMouseEvent& event);
    void leftDoubleClick(wxMouseEvent &event);
    void OnScrollTimer(wxTimerEvent& event);
    void ComputeRowDragTarget(int cursorY);
    bool IsDraggingTimingRow() const;
    bool CanMoveTimingDivider() const;
    bool IsOnTimingDivider(int y) const;
    void EndDividerDrag();
    void OnLayerPopup(wxCommandEvent& event);
    std::vector<std::string> ParseTags(const wxString& tagString);
    void DrawHeading(wxPaintDC* dc, pugi::xml_node model, int width, int row);
    bool HitTestCollapseExpand(int row, int x, bool* IsCollapsed);
    bool HitTestTimingActive(int row, int x, bool* IsActive);
    void BreakdownTimingPhrases(TimingElement* element);
    void BreakdownTimingWords(TimingElement* element);
    std::string mBreakdownLanguage;
    xlColor GetHeaderColor(Row_Information_Struct* info, int dragRow) const;
    bool ExpandElementIfEffects(Element* e);
    bool ModelInView(const std::string& model, int view) const;
    void SetWidth(int w);
    void LoadWidth();
    void DrawRowIcon(wxDC& dc, const wxBitmapBundle& icon, int startY);
    wxString GetRowLabel(const Row_Information_Struct* rowInfo) const;
    wxString GetRowName(const Row_Information_Struct* rowInfo) const;
    wxString GetTopRowLabel(wxDC& dc, const Row_Information_Struct* rowInfo, int width) const;
    int SpaceRightOfLabel(wxDC& dc, const Row_Information_Struct* rowInfo, const Model* m) const;
    void RefreshSelectedEffectPanelIfOnElement(Element* element) const;
    
    wxBitmapBundle papagayo_icon;
    wxBitmapBundle papagayox_icon;
    wxBitmapBundle fppCommand_icon;
    wxBitmapBundle fppEffect_icon;
    wxBitmapBundle model_group_icon;
    
    int mSelectedRow = -1; // a visible row, see SequenceElements::GetVisibleRow
    SequenceElements* mSequenceElements = nullptr;
    bool mCanPaste = false;
    const int _minRowHeadingWidth = 158; // in DIPs, like _rowHeadingWidth
    int _rowHeadingWidth = _minRowHeadingWidth;
    bool _dragging = false;
    bool _rowDragging = false;
    int _rowDragSourceIdx = -1;
    int _rowDragTargetBefore = -1;
    int _rowDragIndicatorY = -1;
    bool _dividerDragging = false;
    int _dividerStartY = 0;
    int _dividerStartRows = 0;    // shown
    int _dividerStartSetting = 0; // see GetTimingRowsDisplayed
    wxPoint _rowDragStart;
    int _lastDragY = 0;
    int _scrollDir = 0;
    wxTimer _scrollTimer;
    bool groupEffectIndicator = true;
    std::vector<RowMarks> mDrawnMarks; // as of the last paint

    
    static const long ID_ROW_MNU_INSERT_LAYER_ABOVE;
    static const long ID_ROW_MNU_INSERT_LAYER_BELOW;
    static const long ID_ROW_MNU_INSERT_LAYERS_BELOW;
    static const long ID_ROW_MNU_DELETE_LAYER;
    static const long ID_ROW_MNU_DELETE_LAYERS;
    static const long ID_ROW_MNU_DELETE_UNUSEDLAYERS;
    static const long ID_ROW_MNU_LAYER;
    static const long ID_ROW_MNU_PLAY_MODEL;
    static const long ID_ROW_MNU_EXPORT_MODEL;
    static const long ID_ROW_MNU_EXPORT_RENDERED_MODEL;
    static const long ID_ROW_MNU_EXPORT_MODEL_SELECTED_EFFECTS;
    static const long ID_ROW_MNU_EXPORT_RENDERED_MODEL_SELECTED_EFFECTS;
    static const long ID_ROW_MNU_EDIT_DISPLAY_ELEMENTS;
    static const long ID_ROW_MNU_TOGGLE_STRANDS;
    static const long ID_ROW_MNU_SHOW_EFFECTS;
    static const long ID_ROW_MNU_COLLAPSEALLMODELS;
    static const long ID_ROW_MNU_COLLAPSEALLLAYERS;
    static const long ID_ROW_MNU_TOGGLE_NODES;
    static const long ID_ROW_MNU_CONVERT_TO_EFFECTS;
    static const long ID_ROW_MNU_CREATE_TIMING_FROM_EFFECTS;
    static const long ID_ROW_MNU_PROMOTE_EFFECTS;
    static const long ID_ROW_MNU_CUT_ROW;
    static const long ID_ROW_MNU_CUT_MODEL;
    static const long ID_ROW_MNU_COPY_ROW;
    static const long ID_ROW_MNU_COPY_MODEL;
    static const long ID_ROW_MNU_COPY_MODEL_INCL_SUBMODELS;
    static const long ID_ROW_MNU_COPY_MODEL_TO_MODELS;
    static const long ID_ROW_MNU_PASTE_ROW;
    static const long ID_ROW_MNU_PASTE_MODEL;
    static const long ID_ROW_MNU_RENDERENABLE_ALL;
    static const long ID_ROW_MNU_RENDERENABLE_MODEL;
    static const long ID_ROW_MNU_RENDERDISABLE_MODEL;
    static const long ID_ROW_MNU_DELETE_ROW_EFFECTS;
    static const long ID_ROW_MNU_DELETE_MODEL_EFFECTS;
    static const long ID_ROW_MNU_DELETE_MODEL_SUBMODEL_EFFECTS;
    static const long ID_ROW_MNU_DELETE_MODEL_STRAND_EFFECTS;
    static const long ID_ROW_MNU_DELETE_MODEL_NODE_EFFECTS;
    static const long ID_ROW_MNU_SELECT_ROW_EFFECTS;
    static const long ID_ROW_MNU_SELECT_MODEL_EFFECTS;
    static const long ID_ROW_MNU_SELECT_MODEL_EFFECTS_INCL_SUBMODELS;
    static const long ID_ROW_MNU_SELECT_TIMING_EFFECTS;
    static const long ID_ROW_MNU_ADD_TIMING_TRACK_ALL_VIEWS;
    static const long ID_ROW_MNU_MODEL_CONVERTTOPERMODEL;
    static const long ID_ROW_MNU_ROW_CONVERTTOPERMODEL;
    
    static const long ID_ROW_MNU_ADD_TIMING_TRACK;
    static const long ID_ROW_MNU_RENAME_TIMING_TRACK;
    static const long ID_ROW_MNU_DELETE_TIMING_TRACK;
    static const long ID_ROW_MNU_IMPORT_TIMING_TRACK;
    static const long ID_ROW_MNU_IMPORT_NOTES;
    static const long ID_ROW_MNU_EXPORT_TIMING_TRACK;
    static const long ID_ROW_MNU_UNFIX_TIMING_TRACK;
    static const long ID_ROW_MNU_IMPORT_LYRICS;
    static const long ID_ROW_MNU_SEARCH_LYRICS_ONLINE;
    static const long ID_ROW_MNU_AI_LYRICS;
    static const long ID_ROW_MNU_BREAKDOWN_TIMING_PHRASES;
    static const long ID_ROW_MNU_BREAKDOWN_TIMING_WORDS;
    static const long ID_ROW_MNU_REMOVE_TIMING_WORDS;
    static const long ID_ROW_MNU_REMOVE_TIMING_PHONEMES;
    static const long ID_ROW_MNU_REMOVE_TIMING_WORDS_PHONEMES;
    static const long ID_ROW_MNU_SHOWALLTIMING;
    static const long ID_ROW_MNU_HIDEALLTIMING;
    static const long ID_ROW_MNU_FOLDTIMING;
    static const long ID_ROW_MNU_GENERATE_SUBDIVIDED_TRACKS;
    static const long ID_ROW_MNU_GENERATE_FROM_ONSETS;
    static const long ID_ROW_MNU_GENERATE_FROM_TEMPO;
    static const long ID_ROW_MNU_GENERATE_FROM_CHORDS;
    static const long ID_ROW_MNU_CREATE_SONG_REGIONS;

    static const long ID_ROW_MNU_SETLAYERNAME;
    static const long ID_ROW_MNU_HIDE_UNUSED_SUBMODELS;
    static const long ID_ROW_MNU_SHOW_ALL_SUBMODELS;
};
