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

#include <pugixml.hpp>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/dialog.h>
#include <wx/filepicker.h>
#include <wx/grid.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <wx/timer.h>
#include <wx/wx.h>
#include <wx/grid.h>
#include <wx/renderer.h>
#include <wx/filepicker.h>
#include "shared/utils/wxModelGridCellRenderer.h"
#include "UtilClasses.h"
#include "utils/ModelEditorHelpers.h"
#include "shared/utils/wxUtilities.h"

class Model;
class DrawGrid;
class DrawGridEvent;
class wxModelGridCellRenderer;
class OutputManager;

class NodeSelectGrid: public wxDialog
{
	void SetGridSizeForFont(const wxFont& font);
    void StartOutputToLights();
    bool StopOutputToLights();

    using NodeCell = ModelEditors::NodeCell;
    // Null when the cell is empty
    NodeCell* FindCell(int row, int col);
    void ShowSelected(const NodeCell& cell);
    void SelectNode(bool select, NodeCell& cell, bool addRemove = false);

	public:

		NodeSelectGrid(bool multiline, const wxString &title, Model *m, const std::vector<wxString> &rows, OutputManager* om, wxWindow* parent,wxWindowID id=wxID_ANY);
        NodeSelectGrid(bool multiline, const wxString &title, Model *m, const wxString &row, OutputManager* om, wxWindow* parent, wxWindowID id = wxID_ANY);

		virtual ~NodeSelectGrid();

		DrawGrid* GridNodes;
		ImageFilePickerCtrl* FilePickerCtrl1;
		wxButton* ButtonInvertSelect;
		wxButton* ButtonLoadModel;
		wxButton* ButtonNodeSelectCancel;
		wxButton* ButtonNodeSelectOK;
		wxButton* ButtonSelectAll;
		wxButton* ButtonSelectNone;
		wxButton* ButtonZoomMinus;
		wxButton* ButtonZoomPlus;
		wxCheckBox* CheckBox_OrderedSelection;
		wxCheckBox* CheckBox_OutputToLights;
		wxCheckBox* CheckBox_ShowImage;
		wxSlider* SliderImgBrightness;
		wxStaticText* StaticText_Help;
		wxStaticText* StaticText_NothingSelected;
		wxTextCtrl* TextCtrl_Nodes;

        static const long NODESELECT_CUT;
        static const long NODESELECT_COPY;
		static const long NODESELECT_PASTE;
		static const long NODESELECT_FIND;

        std::vector<wxString> GetRowData();
        wxString GetNodeList(const bool sort = true);

	protected:

        static const long ID_TIMER1;

	    wxTimer timer1;
        OutputManager* _outputManager = nullptr;
        std::vector<uint32_t> _selected;
        // The cells with a node, column by column from the top. The grid of a big model is nearly
        // empty, and going through all of it takes too long to do at each click.
        std::vector<NodeCell> _cells;
        wxImage* bkg_image = nullptr;
        wxModelGridCellRenderer* renderer = nullptr;
        bool bkgrd_active = true;

	private:

		void OnButtonSelectAllClick(wxCommandEvent& event);
		void OnButtonSelectNoneClick(wxCommandEvent& event);
		void OnButtonNodeSelectOKClick(wxCommandEvent& event);
		void OnButtonNodeSelectCancelClick(wxCommandEvent& event);
		void OnGridNodesCellLeftDClick(wxGridEvent& event);
		void OnGridNodesCellRightDClick(wxGridEvent& event);
		void OnButtonLoadModelClick(wxCommandEvent& event);
		void OnGridNodesCellRightClick(wxGridEvent& event);
		void OnSliderImgBrightnessChanged(wxCommandEvent& event);
		void OnButtonZoomPlusClick(wxCommandEvent& event);
		void OnButtonZoomMinusClick(wxCommandEvent& event);
		void OnCheckBox_ShowImageClick(wxCommandEvent& event);
		void OnFilePickerCtrl1FileChanged(wxFileDirPickerEvent& event);
		void OnGridNodesCellSelect(wxGridRangeSelectEvent& event);
		void OnCheckBox_OrderedSelectionClick(wxCommandEvent& event);
		void OnTextCtrl_NodesText(wxCommandEvent& event);
		void OnButtonInvertSelectClick(wxCommandEvent& event);
		void OnCheckBox_OutputToLightsClick(wxCommandEvent& event);

		void OnResize(wxSizeEvent& event);
        void OnTimer1Trigger(wxTimerEvent& event);

        void OnCut(wxCommandEvent& event);
        void OnCopy(wxCommandEvent& event);
        void OnPaste(wxCommandEvent& event);
        void OnGridPopup(wxCommandEvent& event);

        void CutOrCopyToClipboard(bool isCut);
        void UpdateBackground();
        void Paste();

        void LoadGrid(const std::vector<wxString>& rows);
        void ValidateWindow() const;
        std::vector<int> DecodeNodeList(const std::vector<wxString> &rows) const;
        void ImportModel(const std::string &filename);
        void ImportModelXML(pugi::xml_node xmlData);
		void UpdateSelectedFromText();
		void UpdateTextFromGrid();
		void AddNode(int col, int row);
		void RemoveNode(int col, int row);
		void OnTextCtrl_NodesLoseFocus(wxFocusEvent& event);
		void ExpandTypedNodes();
		void OnKeyDown(wxKeyEvent& event);

		void SaveSettings();
		void GetMinMaxNode(long& min, long& max);
		void Find();

        Model *model = nullptr;

        wxColour selectColor;
        wxColour unselectColor;
        wxColour selectBackColor;
        wxColour unselectBackColor;
};
