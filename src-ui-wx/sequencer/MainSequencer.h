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

#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/panel.h>
#include <wx/scrolbar.h>
#include <wx/srchctrl.h>
#include "RowHeading.h"
#include "EffectsGrid.h"
#include "Waveform.h"
#include "app-shell/KeyBindings.h"

#if __has_include("osxUtils/TouchBars.h")
#include "osxUtils/TouchBars.h"
#endif

wxDECLARE_EVENT(EVT_HORIZ_SCROLL, wxCommandEvent);
wxDECLARE_EVENT(EVT_WINDOW_RESIZED, wxCommandEvent);
wxDECLARE_EVENT(EVT_TOGGLE_PLAY, wxCommandEvent);
wxDECLARE_EVENT(EVT_TIME_LINE_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_SEQUENCE_CHANGED, wxCommandEvent);
wxDECLARE_EVENT(EVT_SCROLL_RIGHT, wxCommandEvent);

class TimeDisplayControl;
class TimingFoldBar;

class MainSequencer: public wxPanel
{
	public:
        // Empties the prop filter box and drops its row filter, e.g. when a sequence opens.
        void ResetSeqFilter();

		MainSequencer(wxWindow* parent, bool smallWaveform, wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize);
		virtual ~MainSequencer();
		void SetSequenceElements(SequenceElements* elements);
        void UpdateEffectGridVerticalScrollBar();
        // The timing rows: how many are shown (see SequenceElements::SetTimingRowsDisplayed),
        // and whether they are folded away except for the active track.
        void SetTimingRowsDisplayed(int rows);
        void SetTimingRowsFolded(bool folded);
        void ScrollTimingRows(int by);
        void ShowTimingTrack(const Element* element, int layer = 0);
        void RefreshTimingFoldBar();
        bool UpdateTimeDisplay(int time_ms, const std::vector<float> &fps, bool render = true);
        void UpdateSelectedDisplay(int selected);
        bool GetSelectedEffectsData(wxString& copy_data, bool includeElementInfo = false, bool forPreset = false, bool relativeMode = false);
        bool GetACEffectsData(wxString& copy_data);
        void GetPresetData(wxString& copy_data, bool relativeMode = false);
        bool CopySelectedEffects();
        bool CopySelectedEffectsWithElementInfo();
        bool PasteByCellActive() const { return mPasteByCell; }
        void SetPasteByCell(bool state) { mPasteByCell = state; }
        void HorizontalScrollChanged( wxCommandEvent& event);
        void TagAllSelectedEffects();
        void UnTagAllEffects();
        Effect* GetSelectedEffect();
        void CancelRender();
        void ToggleRender(bool off);
        int GetSelectedEffectCount(const std::string effectName) const;
        bool AreAllSelectedEffectsOnTheSameElement() const;
        void ApplyEffectSettingToSelected(const std::string& effectName, const std::string id, const std::string value, ValueCurve* vc, const std::string& vcid);
        void ApplyCallbackToSelected(const std::string& effectName, const std::function<bool(Effect*)>& mutator);
        std::list<std::string> GetUniqueEffectPropertyValues(const std::string& id);
        void ApplyButtonPressToSelected(const std::string& effectName, const std::string id);
        void RemapSelectedDMXEffectValues(const std::vector<std::tuple<int, int, float, int, std::string>>& dmxmappings);
        void ConvertSelectedEffectsTo(const std::string& effectName);
        Effect* SelectEffectUsingDescription(std::string description);
        Effect* SelectEffectUsingElementLayerTime(std::string element, int layer, int time);
        std::list<std::string> GetAllEffectDescriptions();
        std::list<std::string> GetAllElementNamesWithEffects();
        int GetElementLayerCount(std::string elementName, std::list<int>* layers = nullptr);
        std::list<Effect*> GetElementLayerEffects(std::string elementName, int layer);
        void SetChanged();
        void UnselectAllEffects();
        void SelectEffect(Effect* ef);
        bool HandleSequencerKeyBinding(wxKeyEvent& event);
        void ScrollToRow(int row);
        // Expands the rows of all the effects and scrolls to the first one.
        void EnsureEffectsVisible(const std::vector<Effect*>& effects);
        void UpdateEffectGridHorizontalScrollBar();
        void SetEffectDuration(const std::string& effectType, const uint32_t durationMS);

        void Cut();
        void Copy();
        void Paste(bool row_paste = false, bool invertPasteAsLayers = false);

        void DoCopy(wxCommandEvent& event);
        void DoCut(wxCommandEvent& event);
        void DoPaste(wxCommandEvent& event);
        void DoUndo(wxCommandEvent& event);
        void DoRedo(wxCommandEvent& event);
        // Every undo/redo entry point: clears selections that may point at
        // what the step removes, replays it and refreshes the grid and rows.
        bool UndoOrRedo(bool redo); // whether a step was replayed

        void SetLargeWaveform();
        void SetSmallWaveform();
        void SetShowAlternateTimingMark(bool b);
        int GetActiveAudioTrackIndex() const { return PanelWaveForm ? PanelWaveForm->GetActiveAudioTrackIndex() : 0; }

        void TouchButtonEvent(wxCommandEvent &event);
        void ToggleHousePreview();
        void ToggleModelPreview();
        void ToggleVideoPreview();
        void TouchPlayControl(const std::string &event);

    //(*Declarations(MainSequencer)
    EffectsGrid* PanelEffectGrid;
    RowHeading* PanelRowHeadings;
    TimeLine* PanelTimeLine;
    Waveform* PanelWaveForm;
    wxCheckBox* CheckBox_SuspendRender;
    wxBitmapButton* BitmapButton_ViewSearch;
    wxChoice* ViewChoice;
    wxStaticText* ViewLabel;
    wxScrollBar* ScrollBarEffectsHorizontal;
    wxScrollBar* ScrollBarEffectsVertical;
    //*)

        KeyBindingMap keyBindings;
        TimeDisplayControl *timeDisplay;

#ifdef __XLIGHTS_HAS_TOUCHBARS__
        void SetupTouchBar(EffectManager &m, ColorPanelTouchBar *colorTouchBar);
        xlTouchBarSupport touchBarSupport;
        std::unique_ptr<EffectGridTouchBar> effectGridTouchbar;
#endif
	protected:

		//(*Identifiers(MainSequencer)
		static const wxWindowID ID_BITMAPBUTTON_VIEW_SEARCH;
		static const wxWindowID ID_CHOICE_VIEW_CHOICE;
		static const wxWindowID ID_PANEL1;
		static const wxWindowID ID_PANEL3;
		static const wxWindowID ID_PANEL6;
		static const wxWindowID ID_PANEL2;
		static const wxWindowID ID_SCROLLBAR_EFFECTS_VERTICAL;
		static const wxWindowID ID_CHECKBOX1;
		static const wxWindowID ID_SCROLLBAR_EFFECT_GRID_HORZ;
		//*)
    static const wxWindowID ID_TEXTCTRL_SEQ_FILTER;

	private:

		//(*Handlers(MainSequencer)
		void OnBitmapButton_ViewSearchClick(wxCommandEvent& event);
		void OnScrollBarEffectGridHorzScroll(wxScrollEvent& event);
		void OnScrollBarEffectsVerticalScrollChanged(wxScrollEvent& event);
		void OnChar(wxKeyEvent& event);
		void OnKeyDown(wxKeyEvent& event);
		void OnCharHook(wxKeyEvent& event);
		void OnScrollBarEffectsHorizontalScrollLineUp(wxScrollEvent& event);
		void OnScrollBarEffectsHorizontalScrollLineDown(wxScrollEvent& event);
		void OnCheckBox_SuspendRenderClick(wxCommandEvent& event);
		//*)
		DECLARE_EVENT_TABLE()

        void mouseWheelMoved(wxMouseEvent& event);
        void TimeLineSelectionChanged(wxCommandEvent& event);
        void InsertTimingMarkFromRange();
        void SplitTimingMark();
        void DivideTimingTrack(int divisor);
        void SetHandlers(wxWindow *);

        void ScrollRight( wxCommandEvent& event);
        void TimelineChanged( wxCommandEvent& event);
        void SequenceChanged( wxCommandEvent& event);

        void SavePosition();
        void RestorePosition();

        wxWindow *mParent;
        SequenceElements* mSequenceElements = nullptr;
        wxSearchCtrl* _seqFilterCtrl = nullptr;
        wxScrollBar* _timingScrollBar = nullptr; // beside the timing rows, above ScrollBarEffectsVertical
        wxSizer* _verticalScrollBars = nullptr;
        TimingFoldBar* _timingFoldBar = nullptr;
        void OnTimingScrollBar(wxScrollEvent& event);

        void ShowSeqFilterPanel(bool show);
        void CloseSeqFilterPanel(const std::string& scrollToModel);
        void ApplySeqFilter(const wxString& filter);
        int FindFirstModelRow(const std::string& model) const;
        // The top row before filtering: its model, and the row within that model.
        std::string _seqFilterReturnModel;
        int _seqFilterReturnOffset = 0;
        void OnSeqFilterText(wxCommandEvent& event);
        void OnSeqFilterCancel(wxCommandEvent& event);
        void OnSeqFilterEnter(wxCommandEvent& event);
        bool mCanUndo;
        bool mPasteByCell;
        std::string _savedTopModel;
        bool mShowAlternateTimingFormat = false;
};
