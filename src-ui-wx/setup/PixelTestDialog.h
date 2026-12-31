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

// Need to do these manually due to issues with wxSmith and wxTreeListCtrl
#include <wx/treelist.h>
#include <wx/treectrl.h>
#include <wx/filename.h>
#include <wx/srchctrl.h>

//(*Headers(PixelTestDialog)
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/radiobut.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/timer.h>
//*)

#include <glm/glm.hpp>

#include <list>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "shared/utils/xLightsTimer.h"
#include "shared/utils/wxFilterQuery.h"
#include "models/ModelManager.h"
#include "outputs/ChannelTracker.h"
#include "outputs/OutputManager.h"
#include "outputs/TestPatternEngine.h"

class ModelGroup;
class xLightsFrame;

class ModelTestItem;
class ModelGroupTestItem;
class Model;
class ModelPreview;

class PixelTestDialog: public wxDialog
{
	public:

		PixelTestDialog(xLightsFrame* parent, OutputManager* outputManager, wxFileName networkFile, ModelManager* modelManager, wxWindowID id=wxID_ANY);
		virtual ~PixelTestDialog();
		wxTreeListCtrl* TreeListCtrl_Outputs = nullptr;
		wxTreeListCtrl* TreeListCtrl_ModelGroups = nullptr;
		wxTreeListCtrl* TreeListCtrl_Models = nullptr;
        wxTreeListCtrl* TreeListCtrl_Controllers = nullptr;
        // Live name-filter search boxes, one per tree tab (created manually,
        // outside wxSmith). Typing rebuilds the matching tree filtered to the
        // items whose name (or a descendant's) matches.
        wxSearchCtrl* SearchCtrl_Outputs = nullptr;
        wxSearchCtrl* SearchCtrl_ModelGroups = nullptr;
        wxSearchCtrl* SearchCtrl_Models = nullptr;
        wxSearchCtrl* SearchCtrl_Controllers = nullptr;
        // The "Pick on Model" tab uses a dropdown, not a tree; this box filters the
        // dropdown's entries against the full model list below.
        wxSearchCtrl* SearchCtrl_VisualModel = nullptr;
        std::vector<std::string> _visualModelNames;
        wxTimer _filterDebounceTimer;
        wxTreeListCtrl* _pendingFilterTree = nullptr;
        wxFileName _networkFile;
		ModelManager* _modelManager = nullptr;
		bool _cascading = false;
        ModelTestItem* _lastModel = nullptr;
        // Channel lookups for the output/colour paths. Owned here, not by the
        // Models tree, because its filter frees the tree's items.
        std::vector<std::unique_ptr<ModelTestItem>> _models;
        ChannelTracker _channelTracker;
        std::set<std::string> _uploadedControllers;
        ModelPreview* _modelPreview = nullptr;
        ModelPreview* _rightPreview = nullptr;
        wxCheckBox* CheckBox_NodeNumbers = nullptr;
        bool _showNodeNumbers = true;
        std::set<std::string> _largeModelsWithNumbers;
        std::string _rightPreviewModel;
        bool _previewRefreshPending = false;

        // Pattern maths lives in core so the iPad test surface shares it.
        xltest::TestPatternEngine _testEngine;
        int _twinkleRatio = 0;
		int _chaseGrouping = 0;
		bool _chaseWholeSelection = false;
		bool _checkChannelList = false;
		int _lastNotebookSelection = -1;
		xltest::TestFunction _lastTestFunction = xltest::TestFunction::OFF;
		wxDateTime _starttime;
        wxTreeListItem _rcItem;
        wxTreeListCtrl* _rcTree = nullptr;
        bool m_creating_bound_rect = false;
        int m_bound_start_x = 0;
        int m_bound_start_y = 0;
        int m_bound_end_x = 0;
        int m_bound_end_y = 0;
        int mPointSize = 1;

		//(*Declarations(PixelTestDialog)
		wxButton* Button_Load;
		wxButton* Button_Save;
		wxCheckBox* CheckBox_OutputToLights;
		wxCheckBox* CheckBox_SuppressUnusedOutputs;
		wxCheckBox* CheckBox_Tag50th;
		wxChoice* Choice_VisualModel;
		wxFlexGridSizer* FlexGridSizer_Controllers;
		wxFlexGridSizer* FlexGridSizer_ModelGroups;
		wxFlexGridSizer* FlexGridSizer_Models;
		wxFlexGridSizer* FlexGridSizer_Outputs;
		wxFlexGridSizer* FlexGridSizer_VisualModelSizer;
		wxNotebook* Notebook1;
		wxNotebook* Notebook2;
		wxPanel* Panel1;
		wxPanel* Panel2;
		wxScrolledWindow* PanelController;
		wxScrolledWindow* PanelRGB;
		wxScrolledWindow* PanelRGBCycle;
		wxScrolledWindow* PanelStandard;
		wxPanel* Panel_Controllers;
		wxPanel* Panel_Model;
		wxPanel* Panel_ModelGroups;
		wxPanel* Panel_Models;
		wxPanel* Panel_Outputs;
		wxPanel* Panel_VisualModel;
		wxRadioButton* RadioButton_Controller_CyclePorts;
		wxRadioButton* RadioButton_Controller_Off;
		wxRadioButton* RadioButton_Controller_PixelCount;
		wxRadioButton* RadioButton_RGBCycle_ABC;
		wxRadioButton* RadioButton_RGBCycle_ABCAll;
		wxRadioButton* RadioButton_RGBCycle_ABCAllNone;
		wxRadioButton* RadioButton_RGBCycle_MixedColors;
		wxRadioButton* RadioButton_RGBCycle_Off;
		wxRadioButton* RadioButton_RGBCycle_RGBW;
		wxRadioButton* RadioButton_RGB_Alternate;
		wxRadioButton* RadioButton_RGB_Background;
		wxRadioButton* RadioButton_RGB_Chase13;
		wxRadioButton* RadioButton_RGB_Chase14;
		wxRadioButton* RadioButton_RGB_Chase15;
		wxRadioButton* RadioButton_RGB_Chase;
		wxRadioButton* RadioButton_RGB_Off;
		wxRadioButton* RadioButton_RGB_Shimmer;
		wxRadioButton* RadioButton_RGB_Twinkle10;
		wxRadioButton* RadioButton_RGB_Twinkle25;
		wxRadioButton* RadioButton_RGB_Twinkle50;
		wxRadioButton* RadioButton_RGB_Twinkle5;
		wxRadioButton* RadioButton_Standard_Alternate;
		wxRadioButton* RadioButton_Standard_Background;
		wxRadioButton* RadioButton_Standard_Chase13;
		wxRadioButton* RadioButton_Standard_Chase14;
		wxRadioButton* RadioButton_Standard_Chase15;
		wxRadioButton* RadioButton_Standard_Chase;
		wxRadioButton* RadioButton_Standard_Off;
		wxRadioButton* RadioButton_Standard_Shimmer;
		wxRadioButton* RadioButton_Standard_Twinkle10;
		wxRadioButton* RadioButton_Standard_Twinkle25;
		wxRadioButton* RadioButton_Standard_Twinkle50;
		wxRadioButton* RadioButton_Standard_Twinkle5;
		wxSlider* Slider_RGB_BG_B;
		wxSlider* Slider_RGB_BG_G;
		wxSlider* Slider_RGB_BG_R;
		wxSlider* Slider_RGB_H_B;
		wxSlider* Slider_RGB_H_G;
		wxSlider* Slider_RGB_H_R;
		wxSlider* Slider_Speed;
		wxSlider* Slider_Standard_Background;
		wxSlider* Slider_Standard_Highlight;
		wxSplitterWindow* SplitterWindow1;
		wxStaticText* StaticText1;
		wxStaticText* StaticText2;
		wxStaticText* StaticText3;
		wxStaticText* StaticText4;
		wxStaticText* StaticText5;
		wxStaticText* StaticText6;
		wxStaticText* StaticText7;
		wxStaticText* StaticText8;
		wxStaticText* StatusBar1;
		xLightsTimer Timer1;
		//*)

	protected:

		OutputManager* _outputManager = nullptr;
		static const long ID_TREELISTCTRL_Outputs;
		static const long ID_TREELISTCTRL_ModelGroups;
		static const long ID_TREELISTCTRL_Models;
        static const long ID_TREELISTCTRL_Controllers;
        static const long ID_MNU_TEST_SELECTALL;
        static const long ID_MNU_TEST_DESELECTALL;
        static const long ID_MNU_SELECTHIGH;
		static const long ID_MNU_DESELECTHIGH;
        static const long ID_MNU_TEST_SELECTN;
        static const long ID_MNU_TEST_DESELECTN;
        static const long ID_MNU_TEST_NUMBER;
        static const long ID_FILTER_DEBOUNCE;

		//(*Identifiers(PixelTestDialog)
		static const long ID_BUTTON_Load;
		static const long ID_BUTTON_Save;
		static const long ID_PANEL3;
		static const long ID_PANEL6;
		static const long ID_PANEL7;
		static const long ID_STATICTEXT8;
		static const long ID_CHOICE1;
		static const long ID_PANEL11;
		static const long ID_PANEL5;
		static const long ID_PANEL4;
		static const long ID_NOTEBOOK1;
		static const long ID_PANEL1;
		static const long ID_CHECKBOX_OutputToLights;
		static const long ID_CHECKBOX1;
		static const long ID_STATICTEXT2;
		static const long ID_RADIOBUTTON_Standard_Off;
		static const long ID_RADIOBUTTON_Standard_Chase;
		static const long ID_RADIOBUTTON_Standard_Chase13;
		static const long ID_RADIOBUTTON_Standard_Chase14;
		static const long ID_RADIOBUTTON_Standard_Chase15;
		static const long ID_RADIOBUTTON_Standard_Alternate;
		static const long ID_RADIOBUTTON_Standard_Twinke5;
		static const long ID_RADIOBUTTON_Standard_Twinkle10;
		static const long ID_RADIOBUTTON_Standard_Twinkle25;
		static const long ID_RADIOBUTTON_Standard_Twinkle50;
		static const long ID_RADIOBUTTON_Standard_Shimmer;
		static const long ID_RADIOBUTTON_Standard_Background;
		static const long ID_STATICTEXT3;
		static const long ID_SLIDER_Standard_Background;
		static const long ID_STATICTEXT4;
		static const long ID_SLIDER_Standard_Highlight;
		static const long ID_PANEL8;
		static const long ID_STATICTEXT5;
		static const long ID_RADIOBUTTON_RGB_Off;
		static const long ID_RADIOBUTTON_RGB_Chase;
		static const long ID_RADIOBUTTON_RGB_Chase13;
		static const long ID_RADIOBUTTON_RGB_Chase14;
		static const long ID_RADIOBUTTON_RGB_Chase15;
		static const long ID_RADIOBUTTON_RGB_Alternate;
		static const long ID_RADIOBUTTON_RGB_Twinkle5;
		static const long ID_RADIOBUTTON_RGB_Twinkle10;
		static const long ID_RADIOBUTTON_RGB_Twinkle25;
		static const long ID_RADIOBUTTON_RGB_Twinkle50;
		static const long ID_RADIOBUTTON_RGB_Shimmer;
		static const long ID_RADIOBUTTON_RGB_Background;
		static const long ID_SLIDER1;
		static const long ID_SLIDER2;
		static const long ID_SLIDER3;
		static const long ID_SLIDER4;
		static const long ID_SLIDER5;
		static const long ID_SLIDER6;
		static const long ID_PANEL9;
		static const long ID_STATICTEXT6;
		static const long ID_RADIOBUTTON_RGBCycle_Off;
		static const long ID_RADIOBUTTON_RGBCycle_ABC;
		static const long ID_RADIOBUTTON_RGBCycle_ABCAll;
		static const long ID_RADIOBUTTON_RGBCycle_ABCAllNone;
		static const long ID_RADIOBUTTON_RGBCycle_MixedColors;
		static const long ID_RADIOBUTTON_RGBCycle_RGBW;
		static const long ID_CHECKBOX2;
		static const long ID_PANEL10;
		static const long ID_STATICTEXT9;
		static const long ID_RADIOBUTTON_CONTROLLER_OFF;
		static const long ID_RADIOBUTTON_CONTROLLER_CYCLEPORTS;
		static const long ID_RADIOBUTTON_CONTROLLER_PIXELCOUNT;
		static const long ID_PANEL12;
		static const long ID_NOTEBOOK2;
		static const long ID_STATICTEXT1;
		static const long ID_SLIDER_Speed;
		static const long ID_PANEL2;
		static const long ID_SPLITTERWINDOW1;
		static const long ID_STATICTEXT7;
		static const long ID_TIMER1;
		//*)

	private:

		//(*Handlers(PixelTestDialog)
		void OnButton_LoadClick(wxCommandEvent& event);
		void OnButton_SaveClick(wxCommandEvent& event);
		void OnTimer1Trigger(wxTimerEvent& event);
		void OnCheckBox_OutputToLightsClick(wxCommandEvent& event);
		void OnClose(wxCloseEvent& event);
		void OnCheckBox_SuppressUnusedOutputsClick(wxCommandEvent& event);
		void OnNotebook1PageChanged(wxNotebookEvent& event);
		void OnCheckBox_Tag50thClick(wxCommandEvent& event);
		void OnChoice_VisualModelSelect(wxCommandEvent& event);
		//*)

		void OnTreeListCtrlCheckboxtoggled(wxTreeListEvent& event);
        void OnTreeListCtrlItemActivated(wxTreeListEvent& event);
        void OnContextMenu(wxTreeListEvent& event);
        void OnListPopup(wxCommandEvent& event);
        void OnTreeListCtrlItemSelected(wxTreeListEvent& event);
        void OnTreeListCtrlItemExpanding(wxTreeListEvent& event);

		void PopulateOutputTree(OutputManager* outputManager);
		void PopulateModelGroupTree(ModelManager* modelManager);
		void PopulateModelTree(ModelManager* modelManager);
		void BuildModelLookup(ModelManager* modelManager);

        // Name-filter support. RebuildTree tears down and repopulates a tree
        // (selections live in _channelTracker so they survive), then prunes to
        // the current filter and reveals nested matches.
        void AddTreeFilter(wxPanel* panel, wxFlexGridSizer* sizer, wxSearchCtrl*& ctrl, wxTreeListCtrl* tree);
        wxSearchCtrl* FilterCtrlForTree(wxTreeListCtrl* tree) const;
        void RebuildTree(wxTreeListCtrl* tree);
        bool PruneTree(wxTreeListCtrl* tree, const wxTreeListItem& item, const wxFilterQuery& filterQuery);
        void ExpandFiltered(wxTreeListCtrl* tree, const wxTreeListItem& item);
        void ApplyVisualModelFilter();
        void PopulateVisualModelTree(ModelManager* modelManager);
        void PopulateControllerTree(OutputManager* outputManager, ModelManager* modelManager);
        void SelectVisualModel(const std::string& model);
        void AddChannel(wxTreeListCtrl* tree, wxTreeListItem parent, long absoluteChannel, long relativeChannel, char colour);
        void AddNode(wxTreeListCtrl* tree, wxTreeListItem parent, ModelTestItem* model, long node);
        char GetChannelColour(long ch);
        void AddModelGroup(wxTreeListItem parent, Model* m);
        void AddModelGroup(wxTreeListItem parent, ModelGroupTestItem* m);

		void OnPreviewLeftUp(wxMouseEvent& event);
        void OnPreviewMouseLeave(wxMouseEvent& event);
        void OnPreviewLeftDown(wxMouseEvent& event);
        void OnPreviewLeftDClick(wxMouseEvent& event);
        void OnPreviewMouseMove(wxMouseEvent& event);

        void CreateRightPreview();
        void RenderPreview(ModelPreview* preview);
        Model* PreviewModel(ModelPreview* preview);
        bool IsNodeLit(Model* m, int node);
        void LightModelFromTracker(Model* m);
        void RefreshVisiblePreview();
        ModelPreview* VisiblePreview();
        Model* VisiblePreviewModel();
        bool ShowNodeNumbersFor(Model* m) const;
        void SyncNodeNumbersCheckbox();
        void ChannelsChanged();
        void SetRightPreviewModel(const std::string& name);
        void UpdateRightPreviewVisibility();
        void GetMouseLocation(ModelPreview* preview, int x, int y, glm::vec3& ray_origin, glm::vec3& ray_direction);
        void SelectAllInBoundingRect(ModelPreview* preview, bool shiftdwn);

        bool AreChannelsAvailable(Model* model);
        bool AreChannelsAvailable(ModelGroup* model);
        void EnsureControllerUploaded(long absoluteChannel);
        void EnsureCheckedControllersUploaded();

		void CascadeSelected(wxTreeListCtrl* tree, const wxTreeListItem& item, wxCheckBoxState state);
        void DumpSelected();

		// Detach the two parent-owns-child relationships (ModelTestItem's
		// submodels on the Models tab, ModelGroupTestItem's members on the
		// Model Groups tab) in this subtree so the tree becomes the sole owner
		// and DeleteItem/DeleteAllItems frees every TestItemBase exactly once.
		void ReleaseDualOwnership(wxTreeListCtrl* tree, const wxTreeListItem& item);
		void TeardownTree(wxTreeListCtrl* tree);
		std::list<std::string> GetModelsOnChannels(int start, int end);
		std::string ModelNameForTreeItem(wxTreeListCtrl* tree, wxTreeListItem item);
		void Clear(wxTreeListCtrl* tree, wxTreeListItem& item);
		std::vector<uint32_t> GetCheckedItems();
		std::vector<uint32_t> GetCheckedItems(char col);
		void OnTimer(long curtime);
		xltest::TestParameters BuildTestParameters(int notebookSelection);
		void TestButtonsOff();
		void RollUpAll(wxTreeListCtrl* tree, wxTreeListItem start);
		void DeactivateNotClickableModels(wxTreeListCtrl* tree);
        void SetTreeTooltip(wxTreeListCtrl* tree, wxTreeListItem& item);
		wxTreeListItem AddController(wxTreeListItem root, Controller* controller);
		void AddOutput(wxTreeListItem root, Output* output);
		std::string SerialiseSettings();
        void DeserialiseSettings(const std::string& settings);
        xltest::TestFunction GetTestFunction(int notebookSelection);
        void SetCheckBoxItemFromTracker(wxTreeListCtrl* tree, wxTreeListItem item, wxCheckBoxState parentState);
        void SetSuspend(bool suspend);

		DECLARE_EVENT_TABLE()
};

