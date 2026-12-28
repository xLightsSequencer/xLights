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

#include <wx/dnd.h>

//(*Headers(ModelGroupPanel)
#include <wx/bmpbuttn.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/clrpicker.h>
#include <wx/collpane.h>
#include <wx/listctrl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
//*)

#include <functional>
#include <string>

#include "shared/utils/wxFilterQuery.h"

class Model;
class ModelGroup;
class ModelManager;
class LayoutPanel;

wxDECLARE_EVENT(EVT_MGDROP, wxCommandEvent);

class MGTextDropTarget : public wxTextDropTarget
{
public:
    MGTextDropTarget(wxWindow *owner, wxListCtrl* list, wxString type) { _owner = owner; _list = list; _type = type; };

    virtual bool OnDropText(wxCoord x, wxCoord y, const wxString& data) override;
    virtual wxDragResult OnDragOver(wxCoord x, wxCoord y, wxDragResult def) override;

    wxWindow *_owner;
    wxListCtrl* _list;
    wxString _type;
};

class ModelGroupPanel : public wxPanel
{
	int _lastFirstSelectedModelIndex = -1;
	int _lastFirstSelectedModelInGroupIndex = -1;

	int GetModelsVisibleInList(wxListCtrl* list);

public:

	ModelGroupPanel(wxWindow* parent, ModelManager& Models, LayoutPanel* xl, wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize);
	virtual ~ModelGroupPanel();

	void UpdatePanel(const std::string& group);
	void ValidateWindow();
	void AddPreviewChoice(const std::string& name);
	void RemovePreviewChoice(const std::string& name);
	void RenamePreviewChoice(const std::string& oldName, const std::string& newName);
	std::string GetGroupName() const { return mGroup; }

	//(*Declarations(ModelGroupPanel)
	wxBitmapButton* ButtonAddModel;
	wxBitmapButton* ButtonMoveDown;
	wxBitmapButton* ButtonMoveUp;
	wxBitmapButton* ButtonRemoveModel;
	wxButton* ButtonAliases;
	wxButton* ButtonClearFilter;
	wxCheckBox* CheckBox_ShowInactiveModels;
	wxCheckBox* CheckBox_ShowModelGroups;
	wxCheckBox* CheckBox_ShowOnlyModelsInCurrentView;
	wxCheckBox* CheckBox_ShowSubmodels;
	wxChoice* ChoiceModelLayoutType;
	wxChoice* ChoicePreviews;
	wxChoice* Choice_DefaultCamera;
	wxCollapsiblePane* CollapsiblePaneSettings;
	wxColourPickerCtrl* ColourPickerCtrl_ModelGroupTagColour;
	wxFlexGridSizer* Panel_Sizer;
	wxListCtrl* ListBoxAddToModelGroup;
	wxListCtrl* ListBoxModelsInGroup;
	wxSpinCtrl* SizeSpinCtrl;
	wxSpinCtrl* SpinCtrl_XCentreOffset;
	wxSpinCtrl* SpinCtrl_YCentreOffset;
	wxStaticText* GridSizeLabel;
	wxStaticText* StaticText10;
	wxStaticText* StaticText11;
	wxStaticText* StaticText12;
	wxStaticText* StaticText1;
	wxStaticText* StaticText2;
	wxStaticText* StaticText3;
	wxStaticText* StaticText5;
	wxStaticText* StaticText7;
	wxStaticText* StaticText9;
	wxTextCtrl* TextCtrl_Filter;
	wxTextCtrl* TextCtrl_ModelGroupName;
	//*)

protected:

	//(*Identifiers(ModelGroupPanel)
	static const wxWindowID ID_STATICTEXT5;
	static const wxWindowID ID_TEXTCTRL_GROUPNAME;
	static const wxWindowID ID_CHOICE1;
	static const wxWindowID ID_STATICTEXT12;
	static const wxWindowID ID_CHOICE2;
	static const wxWindowID ID_STATICTEXT4;
	static const wxWindowID ID_COLLAPSIBLEPANESETTINGS;
	static const wxWindowID ID_SPINCTRL1;
	static const wxWindowID ID_CHOICE_PREVIEWS;
	static const wxWindowID ID_STATICTEXT7;
	static const wxWindowID ID_STATICTEXT10;
	static const wxWindowID ID_SPINCTRL2;
	static const wxWindowID ID_STATICTEXT11;
	static const wxWindowID ID_SPINCTRL3;
	static const wxWindowID ID_COLOURPICKERCTRL_MG_TAGCOLOUR;
	static const wxWindowID ID_BUTTON2;
	static const wxWindowID ID_CHECKBOX1;
	static const wxWindowID ID_CHECKBOX3;
	static const wxWindowID ID_CHECKBOX2;
	static const wxWindowID ID_CHECKBOX4;
	static const wxWindowID ID_STATICTEXT3;
	static const wxWindowID ID_STATICTEXT2;
	static const wxWindowID ID_STATICTEXT9;
	static const wxWindowID ID_TEXTCTRL1;
	static const wxWindowID ID_BUTTON1;
	static const wxWindowID ID_LISTCTRL1;
	static const wxWindowID ID_BITMAPBUTTON4;
	static const wxWindowID ID_BITMAPBUTTON3;
	static const wxWindowID ID_BITMAPBUTTON1;
	static const wxWindowID ID_BITMAPBUTTON2;
	static const wxWindowID ID_STATICTEXT1;
	static const wxWindowID ID_LISTCTRL2;
	//*)

	static const long ID_MNU_CLEARALL;
	static const long ID_MNU_COPY;
	static const long ID_MNU_SORTBYNAME;
    static const long ID_MNU_SORTBYLOCATION;

private:
	LayoutPanel* layoutPanel = nullptr;
	ModelManager& mModels;
	std::string mGroup;
	bool _dragRowModel = false;
	bool _dragRowNonModel = false;
	// SaveGroupChanges() -> LayoutPanel::ModelGroupUpdated() -> SelectModelInTree()
	// re-enters UpdatePanel(), which programmatically Set*()s several controls
	// (size/offset spin, layout choice, colour picker, camera choice) whose
	// change handlers call SaveGroupChanges() again; on MSW some of those
	// native controls fire their change notification even for a programmatic
	// Set*(), so without this guard that is unbounded recursion.
	bool _savingGroupChanges = false;

	//(*Handlers(ModelGroupPanel)
	void OnButtonAddToModelGroupClick(wxCommandEvent& event);
	void OnButtonRemoveFromModelGroupClick(wxCommandEvent& event);
	void OnButtonUpClick(wxCommandEvent& event);
	void OnButtonDownClick(wxCommandEvent& event);
	void OnChoiceModelLayoutTypeSelect(wxCommandEvent& event);
	void OnChoicePreviewsSelect(wxCommandEvent& event);
	void OnSizeSpinCtrlChange(wxSpinEvent& event);
	void OnListBoxAddToModelGroupBeginDrag(wxListEvent& event);
	void OnListBoxAddToModelGroupItemSelect(wxListEvent& event);
	void OnListBoxModelsInGroupBeginDrag(wxListEvent& event);
	void OnListBoxModelsInGroupItemSelect(wxListEvent& event);
	void OnCheckBox_ShowSubmodelsClick(wxCommandEvent& event);
	void OnListBoxAddToModelGroupItemActivated(wxListEvent& event);
	void OnListBoxModelsInGroupItemActivated(wxListEvent& event);
	void OnCheckBox_ShowModelGroupsClick(wxCommandEvent& event);
	void OnListBoxModelsInGroupItemDeselect(wxListEvent& event);
	void OnListBoxAddToModelGroupItemDeselect(wxListEvent& event);
	void OnSpinCtrl_XCentreOffsetChange(wxSpinEvent& event);
	void OnSpinCtrl_YCentreOffsetChange(wxSpinEvent& event);
	void OnListBoxModelsInGroupItemRClick(wxListEvent& event);
	void OnButtonClearFilterClick(wxCommandEvent& event);
	void OnTextCtrl_FilterText(wxCommandEvent& event);
	void OnCheckBox_ShowInactiveModelsClick(wxCommandEvent& event);
	void OnCheckBox_ShowOnlyModelsInCurrentViewClick(wxCommandEvent& event);
	void OnColourPickerCtrl_ModelGroupTagColourColourChanged(wxColourPickerEvent& event);
	void OnChoice_DefaultCameraSelect(wxCommandEvent& event);
	void OnButtonAliasesClick(wxCommandEvent& event);
	void OnTextCtrl_ModelGroupNameEnter(wxCommandEvent& event);
	void OnCollapsiblePaneSettingsChanged(wxCollapsiblePaneEvent& event);
	//*)

	DECLARE_EVENT_TABLE()

	void OnDrop(wxCommandEvent& event);
	bool IsItemSelected(wxListCtrl* ctrl, int item);
	int GetSelectedModelCount();
	void OnPopup(wxCommandEvent& event);

	FilterDelay _filterDelay{ [this] { RefillAvailableModels(); } };
	void FillAvailableModels(ModelGroup* g);
	void RefillAvailableModels();
	bool MayChangePreview(const Model* member);
	void SaveGroupSetting(const std::function<void(ModelGroup*)>& change);
	std::string WildcardToRegex(const std::string& wildcard);
	ModelGroup* StopRenderToEdit();
	void SaveGroupChanges();
	void SaveCentreOffset();
	void AddSelectedModels(int index);
	void RemoveSelectedModels();
	void MoveSelectedModelsTo(int indexTo);
	void ClearSelections(wxListCtrl* listCtrl, long stateMask);
	int GetFirstSelectedModel(wxListCtrl* list);
	void ResizeColumn(wxListCtrl* list);
	void SortModelsByName();
    void SortModelsByLocation();
	void CopyModelList();
	wxArrayString getGroupList();
    void OnSpinCtrlTextEnter(wxCommandEvent& evt);
    void OnTextCtrl_ModelGroupNameKillFocus(wxFocusEvent& event);
    void CommitModelGroupNameEdit();
};
