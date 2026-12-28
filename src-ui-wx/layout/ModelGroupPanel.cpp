/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

 //(*InternalHeaders(ModelGroupPanel)
 #include <wx/bitmap.h>
 #include <wx/image.h>
 #include <wx/intl.h>
 #include <wx/string.h>
 //*)

#include <wx/artprov.h>
#include <wx/scrolwin.h>
#include <wx/time.h>
#include <cmath>

#include "layout/ModelGroupPanel.h"
#include "app-shell/Collaboration.h"
#include "models/ModelManager.h"
#include "models/ModelGroup.h"
#include "models/SubModel.h"
#include "layout/LayoutPanel.h"
#include "models/OutputModelManager.h"
#include "xLightsMain.h"
#include "xLightsApp.h"
#include "UtilFunctions.h"
#include "model/EditAliasesDialog.h"

#include <log.h>
#include "shared/utils/wxUtilities.h"

static wxColour GroupNameColour() {
    return IsDarkMode() ? wxColour(100, 100, 255) : *wxBLUE;
}

// This event is fired when a model is dropped between lists
wxDEFINE_EVENT(EVT_MGDROP, wxCommandEvent);

class MGDropSource : public wxDropSource
{
    ModelGroupPanel* _window;
    bool _nonModels;
    bool _models;

public:

    MGDropSource(ModelGroupPanel* window, bool models, bool nonModels) : wxDropSource(window)
    {
        _window = window;
        _nonModels = nonModels;
        _models = models;
    }

    virtual bool GiveFeedback(wxDragResult effect) override
    {
        wxPoint point = wxGetMousePosition();

        if (_models)
        {
            if (_window->ListBoxModelsInGroup->GetScreenRect().Contains(point) ||
                _window->ListBoxAddToModelGroup->GetScreenRect().Contains(point))
            {
                _window->SetCursor(wxCursor(wxCURSOR_HAND));
            }
            else
            {
                _window->SetCursor(wxCursor(wxCURSOR_NO_ENTRY));
            }
        }
        else if (_nonModels)
        {
            if (_window->ListBoxModelsInGroup->GetScreenRect().Contains(point))
            {
                _window->SetCursor(wxCursor(wxCURSOR_HAND));
            }
            else
            {
                _window->SetCursor(wxCursor(wxCURSOR_NO_ENTRY));
            }
        }
        else
        {
            return false;
        }

        return true;
    }
};

//(*IdInit(ModelGroupPanel)
const wxWindowID ModelGroupPanel::ID_STATICTEXT5 = wxNewId();
const wxWindowID ModelGroupPanel::ID_TEXTCTRL_GROUPNAME = wxNewId();
const wxWindowID ModelGroupPanel::ID_CHOICE1 = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT12 = wxNewId();
const wxWindowID ModelGroupPanel::ID_CHOICE2 = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT4 = wxNewId();
const wxWindowID ModelGroupPanel::ID_COLLAPSIBLEPANESETTINGS = wxNewId();
const wxWindowID ModelGroupPanel::ID_SPINCTRL1 = wxNewId();
const wxWindowID ModelGroupPanel::ID_CHOICE_PREVIEWS = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT7 = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT10 = wxNewId();
const wxWindowID ModelGroupPanel::ID_SPINCTRL2 = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT11 = wxNewId();
const wxWindowID ModelGroupPanel::ID_SPINCTRL3 = wxNewId();
const wxWindowID ModelGroupPanel::ID_COLOURPICKERCTRL_MG_TAGCOLOUR = wxNewId();
const wxWindowID ModelGroupPanel::ID_BUTTON2 = wxNewId();
const wxWindowID ModelGroupPanel::ID_CHECKBOX1 = wxNewId();
const wxWindowID ModelGroupPanel::ID_CHECKBOX3 = wxNewId();
const wxWindowID ModelGroupPanel::ID_CHECKBOX2 = wxNewId();
const wxWindowID ModelGroupPanel::ID_CHECKBOX4 = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT3 = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT2 = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT9 = wxNewId();
const wxWindowID ModelGroupPanel::ID_TEXTCTRL1 = wxNewId();
const wxWindowID ModelGroupPanel::ID_BUTTON1 = wxNewId();
const wxWindowID ModelGroupPanel::ID_LISTCTRL1 = wxNewId();
const wxWindowID ModelGroupPanel::ID_BITMAPBUTTON4 = wxNewId();
const wxWindowID ModelGroupPanel::ID_BITMAPBUTTON3 = wxNewId();
const wxWindowID ModelGroupPanel::ID_BITMAPBUTTON1 = wxNewId();
const wxWindowID ModelGroupPanel::ID_BITMAPBUTTON2 = wxNewId();
const wxWindowID ModelGroupPanel::ID_STATICTEXT1 = wxNewId();
const wxWindowID ModelGroupPanel::ID_LISTCTRL2 = wxNewId();
//*)

const long ModelGroupPanel::ID_MNU_CLEARALL = wxNewId();
const long ModelGroupPanel::ID_MNU_COPY = wxNewId();
const long ModelGroupPanel::ID_MNU_SORTBYNAME = wxNewId();
const long ModelGroupPanel::ID_MNU_SORTBYLOCATION = wxNewId();

BEGIN_EVENT_TABLE(ModelGroupPanel,wxPanel)
	//(*EventTable(ModelGroupPanel)
	//*)
    EVT_COMMAND(wxID_ANY, EVT_MGDROP, ModelGroupPanel::OnDrop)
END_EVENT_TABLE()

ModelGroupPanel::ModelGroupPanel(wxWindow* parent, ModelManager &Models, LayoutPanel* xl,wxWindowID id, const wxPoint& pos, const wxSize& size)
:   layoutPanel(xl), mModels(Models)
{
	//(*Initialize(ModelGroupPanel)
	wxFlexGridSizer* FlexGridSizer11;
	wxFlexGridSizer* FlexGridSizer12;
	wxFlexGridSizer* FlexGridSizer1;
	wxFlexGridSizer* FlexGridSizer2;
	wxFlexGridSizer* FlexGridSizer3;
	wxFlexGridSizer* FlexGridSizer4;
	wxFlexGridSizer* FlexGridSizer5;
	wxFlexGridSizer* FlexGridSizer6;
	wxFlexGridSizer* FlexGridSizer7;
	wxFlexGridSizer* FlexGridSizer8;
	wxFlexGridSizer* FlexGridSizer13;
	wxStaticText* StaticText4;
	wxStaticText* StaticText6;

	Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("wxID_ANY"));
	Panel_Sizer = new wxFlexGridSizer(0, 1, 0, 0);
	Panel_Sizer->AddGrowableCol(0);
	Panel_Sizer->AddGrowableRow(0);
	FlexGridSizer3 = new wxFlexGridSizer(0, 1, 0, 0);
	FlexGridSizer3->AddGrowableCol(0);
	FlexGridSizer3->AddGrowableRow(1);
	FlexGridSizer6 = new wxFlexGridSizer(0, 1, 0, 0);
	FlexGridSizer6->AddGrowableCol(0);
	FlexGridSizer7 = new wxFlexGridSizer(0, 3, 0, 0);
	FlexGridSizer7->AddGrowableCol(1);
	StaticText5 = new wxStaticText(this, ID_STATICTEXT5, _("Name:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT5"));
	FlexGridSizer7->Add(StaticText5, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
	TextCtrl_ModelGroupName = new wxTextCtrl(this, ID_TEXTCTRL_GROUPNAME, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER, wxDefaultValidator, _T("ID_TEXTCTRL_GROUPNAME"));
	FlexGridSizer7->Add(TextCtrl_ModelGroupName, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer5 = new wxFlexGridSizer(0, 3, 0, 0);
	ColourPickerCtrl_ModelGroupTagColour = new wxColourPickerCtrl(this, ID_COLOURPICKERCTRL_MG_TAGCOLOUR, wxColour(0,0,0), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_COLOURPICKERCTRL_MG_TAGCOLOUR"));
	ColourPickerCtrl_ModelGroupTagColour->SetToolTip(_("Tag Color"));
	FlexGridSizer5->Add(ColourPickerCtrl_ModelGroupTagColour, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
	ButtonAliases = new wxButton(this, ID_BUTTON2, _("Aliases"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON2"));
	FlexGridSizer5->Add(ButtonAliases, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	FlexGridSizer7->Add(FlexGridSizer5, 1, wxEXPAND, 0);
	FlexGridSizer6->Add(FlexGridSizer7, 1, wxALL|wxEXPAND, 0);
	CollapsiblePaneSettings = new wxCollapsiblePane(this, ID_COLLAPSIBLEPANESETTINGS, _("More Settings"), wxDefaultPosition, wxDefaultSize, wxCP_DEFAULT_STYLE, wxDefaultValidator, _T("ID_COLLAPSIBLEPANESETTINGS"));
	CollapsiblePaneSettings->Collapse(false);
	wxWindow* CollapsiblePaneSettingsPane = CollapsiblePaneSettings->GetPane();
	FlexGridSizer8 = new wxFlexGridSizer(0, 2, 0, 0);
	FlexGridSizer8->AddGrowableCol(1);
	StaticText4 = new wxStaticText(CollapsiblePaneSettingsPane, wxID_ANY, _("Default Layout Mode:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
	FlexGridSizer8->Add(StaticText4, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
	ChoiceModelLayoutType = new wxChoice(CollapsiblePaneSettingsPane, ID_CHOICE1, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE1"));
	ChoiceModelLayoutType->SetSelection( ChoiceModelLayoutType->Append(_("Grid as per preview")) );
	ChoiceModelLayoutType->Append(_("Minimal Grid"));
	ChoiceModelLayoutType->Append(_("Horizontal Stack"));
	ChoiceModelLayoutType->Append(_("Vertical Stack"));
	ChoiceModelLayoutType->Append(_("Horizontal Stack - Scaled"));
	ChoiceModelLayoutType->Append(_("Vertical Stack - Scaled"));
	ChoiceModelLayoutType->Append(_("Horizontal Per Model"));
	ChoiceModelLayoutType->Append(_("Vertical Per Model"));
	ChoiceModelLayoutType->Append(_("Horizontal Per Model/Strand"));
	ChoiceModelLayoutType->Append(_("Vertical Per Model/Strand"));
	ChoiceModelLayoutType->Append(_("Single Line"));
	ChoiceModelLayoutType->Append(_("Overlay - Centered"));
	ChoiceModelLayoutType->Append(_("Overlay - Scaled"));
	ChoiceModelLayoutType->Append(_("Single Line Model As A Pixel"));
	ChoiceModelLayoutType->Append(_("Default Model As A Pixel"));
	ChoiceModelLayoutType->Append(_("Per Model Default"));
	FlexGridSizer8->Add(ChoiceModelLayoutType, 1, wxALL|wxEXPAND, 2);
	StaticText12 = new wxStaticText(CollapsiblePaneSettingsPane, ID_STATICTEXT12, _("Default Camera:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT12"));
	FlexGridSizer8->Add(StaticText12, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
	Choice_DefaultCamera = new wxChoice(CollapsiblePaneSettingsPane, ID_CHOICE2, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE2"));
	FlexGridSizer8->Add(Choice_DefaultCamera, 1, wxALL|wxEXPAND, 5);
	GridSizeLabel = new wxStaticText(CollapsiblePaneSettingsPane, ID_STATICTEXT4, _("Max Grid Size:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT4"));
	FlexGridSizer8->Add(GridSizeLabel, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
	SizeSpinCtrl = new wxSpinCtrl(CollapsiblePaneSettingsPane, ID_SPINCTRL1, _T("400"), wxDefaultPosition, wxDefaultSize, 0, 10, 4000, 400, _T("ID_SPINCTRL1"));
	SizeSpinCtrl->SetValue(_T("400"));
	FlexGridSizer8->Add(SizeSpinCtrl, 1, wxALL|wxEXPAND, 2);
	StaticText6 = new wxStaticText(CollapsiblePaneSettingsPane, wxID_ANY, _("Preview:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
	FlexGridSizer8->Add(StaticText6, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
	ChoicePreviews = new wxChoice(CollapsiblePaneSettingsPane, ID_CHOICE_PREVIEWS, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_PREVIEWS"));
	FlexGridSizer8->Add(ChoicePreviews, 1, wxALL|wxEXPAND, 2);
	StaticText7 = new wxStaticText(CollapsiblePaneSettingsPane, ID_STATICTEXT7, _("Center Offset:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT7"));
	FlexGridSizer8->Add(StaticText7, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 2);
	FlexGridSizer4 = new wxFlexGridSizer(0, 4, 0, 0);
	StaticText10 = new wxStaticText(CollapsiblePaneSettingsPane, ID_STATICTEXT10, _("X"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT10"));
	FlexGridSizer4->Add(StaticText10, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	SpinCtrl_XCentreOffset = new wxSpinCtrl(CollapsiblePaneSettingsPane, ID_SPINCTRL2, _T("0"), wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER, -5000, 5000, 0, _T("ID_SPINCTRL2"));
	SpinCtrl_XCentreOffset->SetValue(_T("0"));
	FlexGridSizer4->Add(SpinCtrl_XCentreOffset, 1, wxALL|wxEXPAND, 2);
	StaticText11 = new wxStaticText(CollapsiblePaneSettingsPane, ID_STATICTEXT11, _("Y"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT11"));
	FlexGridSizer4->Add(StaticText11, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	SpinCtrl_YCentreOffset = new wxSpinCtrl(CollapsiblePaneSettingsPane, ID_SPINCTRL3, _T("0"), wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER, -5000, 5000, 0, _T("ID_SPINCTRL3"));
	SpinCtrl_YCentreOffset->SetValue(_T("0"));
	FlexGridSizer4->Add(SpinCtrl_YCentreOffset, 1, wxALL|wxEXPAND, 2);
	FlexGridSizer8->Add(FlexGridSizer4, 1, wxALL|wxEXPAND, 5);
	CollapsiblePaneSettingsPane->SetSizer(FlexGridSizer8);
	FlexGridSizer8->SetSizeHints(CollapsiblePaneSettingsPane);
	FlexGridSizer6->Add(CollapsiblePaneSettings, 1, wxALL|wxEXPAND, 0);
	FlexGridSizer13 = new wxFlexGridSizer(0, 2, 0, 0);
	CheckBox_ShowSubmodels = new wxCheckBox(this, ID_CHECKBOX1, _("Show SubModels to Add"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
	CheckBox_ShowSubmodels->SetValue(true);
	FlexGridSizer13->Add(CheckBox_ShowSubmodels, 1, wxALL|wxEXPAND, 2);
	CheckBox_ShowInactiveModels = new wxCheckBox(this, ID_CHECKBOX3, _("Show Inactive Models to Add"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX3"));
	CheckBox_ShowInactiveModels->SetValue(false);
	FlexGridSizer13->Add(CheckBox_ShowInactiveModels, 1, wxALL|wxEXPAND, 5);
	CheckBox_ShowModelGroups = new wxCheckBox(this, ID_CHECKBOX2, _("Show Model Groups to Add"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX2"));
	CheckBox_ShowModelGroups->SetValue(true);
	FlexGridSizer13->Add(CheckBox_ShowModelGroups, 1, wxALL|wxEXPAND, 2);
	CheckBox_ShowOnlyModelsInCurrentView = new wxCheckBox(this, ID_CHECKBOX4, _("Show Only Models In Current View"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX4"));
	CheckBox_ShowOnlyModelsInCurrentView->SetValue(true);
	FlexGridSizer13->Add(CheckBox_ShowOnlyModelsInCurrentView, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer6->Add(FlexGridSizer13, 1, wxALL|wxEXPAND, 0);
	FlexGridSizer3->Add(FlexGridSizer6, 1, wxALL|wxEXPAND, 0);
	FlexGridSizer12 = new wxFlexGridSizer(0, 3, 0, 0);
	FlexGridSizer12->AddGrowableCol(0);
	FlexGridSizer12->AddGrowableCol(2);
	FlexGridSizer12->AddGrowableRow(1);
	StaticText3 = new wxStaticText(this, ID_STATICTEXT3, _("Add to Group:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT3"));
	FlexGridSizer12->Add(StaticText3, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
	FlexGridSizer12->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
	StaticText2 = new wxStaticText(this, ID_STATICTEXT2, _("Models in Group:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT2"));
	FlexGridSizer12->Add(StaticText2, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 2);
	FlexGridSizer1 = new wxFlexGridSizer(0, 1, 0, 0);
	FlexGridSizer1->AddGrowableCol(0);
	FlexGridSizer1->AddGrowableRow(1);
	FlexGridSizer2 = new wxFlexGridSizer(0, 3, 0, 0);
	FlexGridSizer2->AddGrowableCol(1);
	StaticText9 = new wxStaticText(this, ID_STATICTEXT9, _("Filter:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT9"));
	FlexGridSizer2->Add(StaticText9, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 1);
	TextCtrl_Filter = new wxTextCtrl(this, ID_TEXTCTRL1, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_TEXTCTRL1"));
	TextCtrl_Filter->SetToolTip(_("Allows for basic regex values ^\?.*$"));
	FlexGridSizer2->Add(TextCtrl_Filter, 1, wxALL|wxEXPAND, 1);
	ButtonClearFilter = new wxButton(this, ID_BUTTON1, _("x"), wxDefaultPosition, wxSize(20,-1), 0, wxDefaultValidator, _T("ID_BUTTON1"));
	FlexGridSizer2->Add(ButtonClearFilter, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
	FlexGridSizer1->Add(FlexGridSizer2, 1, wxALL|wxEXPAND, 0);
	ListBoxAddToModelGroup = new wxListCtrl(this, ID_LISTCTRL1, wxDefaultPosition, wxDLG_UNIT(this,wxSize(65,-1)), wxLC_REPORT|wxLC_NO_HEADER|wxLC_SORT_ASCENDING, wxDefaultValidator, _T("ID_LISTCTRL1"));
	ListBoxAddToModelGroup->SetMinSize(wxSize(65,-1));
	FlexGridSizer1->Add(ListBoxAddToModelGroup, 1, wxALL|wxEXPAND, 0);
	FlexGridSizer12->Add(FlexGridSizer1, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer11 = new wxFlexGridSizer(0, 1, 0, 0);
	ButtonAddModel = new wxBitmapButton(this, ID_BITMAPBUTTON4, wxArtProvider::GetBitmapBundle("wxART_GO_FORWARD", wxART_BUTTON), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW, wxDefaultValidator, _T("ID_BITMAPBUTTON4"));
	FlexGridSizer11->Add(ButtonAddModel, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 3);
	ButtonRemoveModel = new wxBitmapButton(this, ID_BITMAPBUTTON3, wxArtProvider::GetBitmapBundle("wxART_GO_BACK", wxART_BUTTON), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW, wxDefaultValidator, _T("ID_BITMAPBUTTON3"));
	FlexGridSizer11->Add(ButtonRemoveModel, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 3);
	wxSize __SpacerSize_1 = wxDLG_UNIT(this,wxSize(-1,7));
	FlexGridSizer11->Add(__SpacerSize_1.GetWidth(),__SpacerSize_1.GetHeight(),1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ButtonMoveUp = new wxBitmapButton(this, ID_BITMAPBUTTON1, wxArtProvider::GetBitmapBundle("wxART_GO_UP", wxART_BUTTON), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW, wxDefaultValidator, _T("ID_BITMAPBUTTON1"));
	FlexGridSizer11->Add(ButtonMoveUp, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 3);
	ButtonMoveDown = new wxBitmapButton(this, ID_BITMAPBUTTON2, wxArtProvider::GetBitmapBundle("wxART_GO_DOWN", wxART_BUTTON), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW, wxDefaultValidator, _T("ID_BITMAPBUTTON2"));
	FlexGridSizer11->Add(ButtonMoveDown, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 3);
	StaticText1 = new wxStaticText(this, ID_STATICTEXT1, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
	FlexGridSizer11->Add(StaticText1, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	FlexGridSizer12->Add(FlexGridSizer11, 1, wxALL|wxALIGN_TOP|wxALIGN_CENTER_HORIZONTAL, 2);
	ListBoxModelsInGroup = new wxListCtrl(this, ID_LISTCTRL2, wxDefaultPosition, wxDLG_UNIT(this,wxSize(65,-1)), wxLC_REPORT|wxLC_NO_HEADER, wxDefaultValidator, _T("ID_LISTCTRL2"));
	ListBoxModelsInGroup->SetMinSize(wxSize(65,-1));
	FlexGridSizer12->Add(ListBoxModelsInGroup, 1, wxALL|wxEXPAND|wxFIXED_MINSIZE, 0);
	FlexGridSizer3->Add(FlexGridSizer12, 1, wxALL|wxEXPAND, 0);
	Panel_Sizer->Add(FlexGridSizer3, 0, wxEXPAND, 0);
	SetSizer(Panel_Sizer);

	Connect(ID_CHOICE1, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ModelGroupPanel::OnChoiceModelLayoutTypeSelect);
	Connect(ID_CHOICE2, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ModelGroupPanel::OnChoice_DefaultCameraSelect);
	Connect(ID_SPINCTRL1, wxEVT_COMMAND_SPINCTRL_UPDATED, (wxObjectEventFunction)&ModelGroupPanel::OnSizeSpinCtrlChange);
	Connect(ID_CHOICE_PREVIEWS, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&ModelGroupPanel::OnChoicePreviewsSelect);
	Connect(ID_SPINCTRL2, wxEVT_COMMAND_SPINCTRL_UPDATED, (wxObjectEventFunction)&ModelGroupPanel::OnSpinCtrl_XCentreOffsetChange);
	Connect(ID_SPINCTRL3, wxEVT_COMMAND_SPINCTRL_UPDATED, (wxObjectEventFunction)&ModelGroupPanel::OnSpinCtrl_YCentreOffsetChange);
	Connect(ID_COLOURPICKERCTRL_MG_TAGCOLOUR, wxEVT_COMMAND_COLOURPICKER_CHANGED, (wxObjectEventFunction)&ModelGroupPanel::OnColourPickerCtrl_ModelGroupTagColourColourChanged);
	Connect(ID_BUTTON2, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnButtonAliasesClick);
	Connect(ID_TEXTCTRL_GROUPNAME, wxEVT_COMMAND_TEXT_ENTER, (wxObjectEventFunction)&ModelGroupPanel::OnTextCtrl_ModelGroupNameEnter);
	Connect(ID_COLLAPSIBLEPANESETTINGS, wxEVT_COLLAPSIBLEPANE_CHANGED, (wxObjectEventFunction)&ModelGroupPanel::OnCollapsiblePaneSettingsChanged);
	Connect(ID_CHECKBOX1, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnCheckBox_ShowSubmodelsClick);
	Connect(ID_CHECKBOX3, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnCheckBox_ShowInactiveModelsClick);
	Connect(ID_CHECKBOX2, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnCheckBox_ShowModelGroupsClick);
	Connect(ID_CHECKBOX4, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnCheckBox_ShowOnlyModelsInCurrentViewClick);
	Connect(ID_TEXTCTRL1, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&ModelGroupPanel::OnTextCtrl_FilterText);
	Connect(ID_BUTTON1, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnButtonClearFilterClick);
	Connect(ID_LISTCTRL1, wxEVT_COMMAND_LIST_BEGIN_DRAG, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxAddToModelGroupBeginDrag);
	Connect(ID_LISTCTRL1, wxEVT_COMMAND_LIST_ITEM_SELECTED, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxAddToModelGroupItemSelect);
	Connect(ID_LISTCTRL1, wxEVT_COMMAND_LIST_ITEM_DESELECTED, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxAddToModelGroupItemDeselect);
	Connect(ID_LISTCTRL1, wxEVT_COMMAND_LIST_ITEM_ACTIVATED, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxAddToModelGroupItemActivated);
	Connect(ID_BITMAPBUTTON4, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnButtonAddToModelGroupClick);
	Connect(ID_BITMAPBUTTON3, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnButtonRemoveFromModelGroupClick);
	Connect(ID_BITMAPBUTTON1, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnButtonUpClick);
	Connect(ID_BITMAPBUTTON2, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ModelGroupPanel::OnButtonDownClick);
	Connect(ID_LISTCTRL2, wxEVT_COMMAND_LIST_BEGIN_DRAG, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxModelsInGroupBeginDrag);
	Connect(ID_LISTCTRL2, wxEVT_COMMAND_LIST_ITEM_SELECTED, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxModelsInGroupItemSelect);
	Connect(ID_LISTCTRL2, wxEVT_COMMAND_LIST_ITEM_DESELECTED, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxModelsInGroupItemDeselect);
	Connect(ID_LISTCTRL2, wxEVT_COMMAND_LIST_ITEM_ACTIVATED, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxModelsInGroupItemActivated);
	//*)

    // Without these the panel would need a horizontal scroll bar at the usual width of the pane.
    for (wxWindow* w : std::initializer_list<wxWindow*>{ TextCtrl_ModelGroupName, ChoiceModelLayoutType, Choice_DefaultCamera, SizeSpinCtrl, SpinCtrl_XCentreOffset, SpinCtrl_YCentreOffset, ChoicePreviews }) {
        w->SetMinSize(FromDIP(wxSize(60, -1)));
    }
    ButtonAliases->SetWindowStyleFlag(ButtonAliases->GetWindowStyleFlag() | wxBU_EXACTFIT);
    ButtonAliases->InvalidateBestSize();
    FlexGridSizer13->SetCols(1);
    for (auto* item : FlexGridSizer13->GetChildren()) {
        item->SetBorder(FromDIP(3));
    }
    // Replaces the wider minimum the generated code took from the full size choices.
    FlexGridSizer8->SetSizeHints(CollapsiblePaneSettingsPane);
    CollapsiblePaneSettings->InvalidateBestSize();

    TextCtrl_Filter->SetToolTip(wxFilterQuery::Hint());
    TextCtrl_Filter->SetWindowStyleFlag(TextCtrl_Filter->GetWindowStyleFlag() | wxTE_PROCESS_ENTER);
    TextCtrl_Filter->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) { RefillAvailableModels(); });

    ButtonClearFilter->SetMinSize(FromDIP(wxSize(20, -1)));
    ListBoxAddToModelGroup->SetMinSize(FromDIP(wxSize(65, -1)));

    // Overrides the wxSmith-generated Collapse(false) above with the user's
    // last-chosen state, remembered across sessions.
    CollapsiblePaneSettings->Collapse(!GetXLightsConfig()->ReadBool("ModelGroupSettingsPaneExpanded", true));

    Connect(ID_LISTCTRL2, wxEVT_CONTEXT_MENU, (wxObjectEventFunction)&ModelGroupPanel::OnListBoxModelsInGroupItemRClick);

    ChoicePreviews->Append("Default");
    ChoicePreviews->Append("All Previews");
    ChoicePreviews->Append("Unassigned");

    Choice_DefaultCamera->Append("2D");
    for (int i = 0; i < (int)xLightsApp::GetFrame()->viewpoint_mgr.GetNum3DCameras(); ++i) {
        Choice_DefaultCamera->Append(xLightsApp::GetFrame()->viewpoint_mgr.GetCamera3D(i)->GetName());
    }

    MGTextDropTarget *mdt = new MGTextDropTarget(this, ListBoxModelsInGroup, "ModelGroup");
    ListBoxModelsInGroup->SetDropTarget(mdt);

    mdt = new MGTextDropTarget(this, ListBoxAddToModelGroup, "NonModelGroup");
    ListBoxAddToModelGroup->SetDropTarget(mdt);

    // This section is to get the enter key working so it will latch the values in the spin controls
    // Problem is the event seems to only trigger if the wxTE_PROCESS_ENTER style is added to the control
    // but CodeBlocks does not appear to offer that flag for the wxSpinCtrl even though its in the documentation.
    // So if someone regenerates this file that manual change will get lost.
    Connect(ID_SPINCTRL2, wxEVT_TEXT_ENTER, (wxObjectEventFunction)&ModelGroupPanel::OnSpinCtrlTextEnter);
    Connect(ID_SPINCTRL3, wxEVT_TEXT_ENTER, (wxObjectEventFunction)&ModelGroupPanel::OnSpinCtrlTextEnter);

    // wxSmith has no event-list entry for kill-focus on wxTextCtrl, so this is connected
    // manually, like the spin ctrl ENTER handling above.
    Connect(ID_TEXTCTRL_GROUPNAME, wxEVT_KILL_FOCUS, (wxObjectEventFunction)&ModelGroupPanel::OnTextCtrl_ModelGroupNameKillFocus);

    _dragRowModel = false;
    _dragRowNonModel = false;

    // The colours of the names in the lists are chosen for light or dark mode when the lists are filled.
    Bind(wxEVT_SYS_COLOUR_CHANGED, [this](wxSysColourChangedEvent& event) {
        event.Skip();
        CallAfter([this]() {
            for (wxListCtrl* list : { ListBoxModelsInGroup, ListBoxAddToModelGroup }) {
                for (int i = 0; i < list->GetItemCount(); ++i) {
                    const std::string name = list->GetItemText(i).ToStdString();
                    Model* m = mModels[name];
                    if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                        list->SetItemTextColour(i, GroupNameColour());
                    } else if (m != nullptr && Contains(name, "/")) {
                        list->SetItemTextColour(i, OrangeOrDarkOrange());
                    }
                }
            }
        });
    });

    ValidateWindow();
}

ModelGroupPanel::~ModelGroupPanel()
{
	//(*Destroy(ModelGroupPanel)
	//*)
}

void ModelGroupPanel::AddPreviewChoice(const std::string& name)
{
    ChoicePreviews->Append(name);
}

void ModelGroupPanel::RemovePreviewChoice(const std::string& name)
{
    int i = ChoicePreviews->FindString(name, true);
    if (i != wxNOT_FOUND) {
        ChoicePreviews->Delete(i);
    }
}

void ModelGroupPanel::RenamePreviewChoice(const std::string& oldName, const std::string& newName)
{
    for (size_t i = 0; i < ChoicePreviews->GetCount(); i++) {
        if (ChoicePreviews->GetString(i) == oldName) {
            ChoicePreviews->SetString(i, newName);
            break;
        }
    }
}

bool canAddToGroup(ModelGroup *g, ModelManager &models, const std::string &model, std::list<std::string> &modelGroupsInGroup, std::list<std::string>& visitedGroups) {

    if (model == g->GetName()) {
        return false;
    }

    for (const auto& it : modelGroupsInGroup) {
        if (it == model) {
            return false;
        }

        Model *m = models[model];
        if (m != nullptr) {
            ModelGroup *grp = dynamic_cast<ModelGroup*>(m);
            if (grp != nullptr) {

                // If we have already visited this group dont look at it again
                for (auto& it3 : visitedGroups) {
                    if (it3 == grp->GetName())
                    {
                        return false;
                    }
                }
                visitedGroups.push_back(grp->GetName());

                for (auto& it2 : grp->ModelNames()) {
                    if (!canAddToGroup(g, models, it2, modelGroupsInGroup, visitedGroups)) {
                        return false;
                    }
                }
            }
        }
    }
    return true;
}

std::string ModelGroupPanel::WildcardToRegex(const std::string& wildcard) {
    std::string pattern;
    pattern.reserve(wildcard.size() + 4); // Account for potential .*
    bool startsWithCaret = !wildcard.empty() && wildcard[0] == '^';
    bool endsWithDollar = !wildcard.empty() && wildcard.back() == '$';

    size_t start = startsWithCaret ? 1 : 0;
    size_t end = endsWithDollar ? wildcard.size() - 1 : wildcard.size();
    for (size_t i = start; i < end; ++i) {
        char c = wildcard[i];
        if (c == '*' || c == '?') {
            pattern += (c == '*') ? ".*" : ".";
        } else {
            if (std::string(".^$+()[{\\|/").find(c) != std::string::npos) {
                pattern += '\\';
            }
            pattern += c;
        }
    }

    if (startsWithCaret) {
        pattern = "^" + pattern;
    } else {
        pattern = ".*" + pattern;
    }
    if (endsWithDollar) {
        pattern += "$";
    } else {
        pattern += ".*";
    }

    return pattern;
}

static void AppendModelRow(wxListCtrl* list, const std::string& name, const wxColour& colour)
{
    wxListItem row;
    row.SetId(list->GetItemCount());
    row.SetText(name);
    if (colour.IsOk()) {
        row.SetTextColour(colour);
    }
    list->InsertItem(row);
}

void ModelGroupPanel::FillAvailableModels(ModelGroup* g)
{
    _filterDelay.Stop();
    ListBoxAddToModelGroup->ClearAll();
    ListBoxAddToModelGroup->AppendColumn("Models");
    if (g == nullptr) {
        return;
    }

    const wxColour subModelColour = OrangeOrDarkOrange();
    const wxColour groupColour = GroupNameColour();
    ModelGroup::AddableModels which;
    which.groups = CheckBox_ShowModelGroups->GetValue();
    which.subModels = CheckBox_ShowSubmodels->GetValue();
    which.inactive = CheckBox_ShowInactiveModels->GetValue();
    if (CheckBox_ShowOnlyModelsInCurrentView->GetValue() && layoutPanel->GetCurrentLayoutGroup() != "All Models") {
        which.layoutGroup = layoutPanel->GetCurrentLayoutGroup();
    }

    wxString text = TextCtrl_Filter->GetValue().Trim();
    if (text.StartsWith("^") || text.EndsWith("$")) {
        text = "/" + WildcardToRegex(text.ToStdString()) + "/";
    }
    const wxFilterQuery filter(text);

    for (const Model* m : g->GetAddableModels(which)) {
        const std::string name = m->GetFullName();
        if (filter.Matches(name)) {
            const DisplayAsType type = m->GetDisplayAs();
            AppendModelRow(ListBoxAddToModelGroup, name, type == DisplayAsType::ModelGroup ? groupColour : type == DisplayAsType::SubModel ? subModelColour : wxNullColour);
        }
    }
}

// After a change to the filter or to one of the check boxes, which leave the rest of the panel as it is.
void ModelGroupPanel::RefillAvailableModels()
{
    const int top = ListBoxAddToModelGroup->GetTopItem();
    ListBoxAddToModelGroup->Freeze();
    FillAvailableModels(mGroup.empty() ? nullptr : dynamic_cast<ModelGroup*>(mModels[mGroup]));
    ResizeColumn(ListBoxAddToModelGroup);
    if (!ListBoxAddToModelGroup->IsEmpty()) {
        ListBoxAddToModelGroup->EnsureVisible(top > 0 && top < ListBoxAddToModelGroup->GetItemCount() ? top : 0);
    }
    ListBoxAddToModelGroup->Thaw();
    ListBoxAddToModelGroup->Refresh();
    ValidateWindow();
}

void ModelGroupPanel::UpdatePanel(const std::string& group)
{
    Choice_DefaultCamera->Clear();
    Choice_DefaultCamera->Append("2D");
    for (int i = 0; i < (int)xLightsApp::GetFrame()->viewpoint_mgr.GetNum3DCameras(); ++i) {
        Choice_DefaultCamera->Append(xLightsApp::GetFrame()->viewpoint_mgr.GetCamera3D(i)->GetName());
    }

    int spam = ListBoxAddToModelGroup->GetTopItem();
    int spig = ListBoxModelsInGroup->GetTopItem();

    if (spam < 0) spam = 0;
    if (spig < 0) spig = 0;

    if (_lastFirstSelectedModelIndex >= 0) {
        spam = _lastFirstSelectedModelIndex;
    }

    if (_lastFirstSelectedModelInGroupIndex >= 0) {
        spig = _lastFirstSelectedModelInGroupIndex;
    }

    if (group != mGroup) {
        spam = 0;
        spig = 0;
    }

    mGroup = group;
    TextCtrl_ModelGroupName->ChangeValue(group);
    ListBoxModelsInGroup->Freeze();
    ListBoxModelsInGroup->ClearAll();
    ListBoxModelsInGroup->AppendColumn("Models");

    ChoiceModelLayoutType->SetSelection(1);

    ModelGroup* g = group.empty() ? nullptr : dynamic_cast<ModelGroup*>(mModels[group]);
    ListBoxAddToModelGroup->Freeze();
    FillAvailableModels(g);

    if (g != nullptr)
    {
        const wxColour subModelColour = OrangeOrDarkOrange();
        const wxColour groupColour = GroupNameColour();
        for (const auto& it : g->ModelNames()) {
            const Model* m = mModels[it];
            wxColour colour;
            if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                colour = groupColour;
            } else if (m != nullptr && Contains(it, "/")) {
                colour = subModelColour;
            }
            AppendModelRow(ListBoxModelsInGroup, it, colour);
        }

        // Use getter methods instead of XML attributes
        std::string dc = g->GetDefaultCamera();
        Choice_DefaultCamera->SetStringSelection(dc);
        if (Choice_DefaultCamera->GetStringSelection() != dc) {
            Choice_DefaultCamera->SetStringSelection("2D");
        }

        wxString v = g->GetLayout();
        if (v == "grid") {
            ChoiceModelLayoutType->SetSelection(0);
        }
        else if (v == "minimalGrid") {
            ChoiceModelLayoutType->SetSelection(1);
        }
        else if (v == "horizontal") {
            ChoiceModelLayoutType->SetSelection(2);
        }
        else if (v == "vertical") {
            ChoiceModelLayoutType->SetSelection(3);
        }
        else if (v == "perModelDefault") {
            ChoiceModelLayoutType->SetSelection(ChoiceModelLayoutType->FindString(_("Per Model Default")));
        }
        else {
            int idx = ChoiceModelLayoutType->FindString(v);
            if (idx >= 0) {
                ChoiceModelLayoutType->SetSelection(idx);
            }
            else {
                ChoiceModelLayoutType->Append(v);
                ChoiceModelLayoutType->SetSelection(ChoiceModelLayoutType->GetCount() - 1);
            }
        }

        wxString preview = g->GetLayoutGroup();
        if (preview.empty()) preview = "Default";
        ChoicePreviews->SetSelection(0);
        for (size_t i = 0; i < ChoicePreviews->GetCount(); i++) {
            if (ChoicePreviews->GetString(i) == preview)
            {
                ChoicePreviews->SetSelection(i);
            }
        }
        SizeSpinCtrl->SetValue(g->GetGridSize());
        SpinCtrl_XCentreOffset->SetValue(static_cast<int>(std::lround(g->GetXCentreOffset())));
        SpinCtrl_YCentreOffset->SetValue(static_cast<int>(std::lround(g->GetYCentreOffset())));
        ColourPickerCtrl_ModelGroupTagColour->SetColour(xlColorToWxColour(g->GetTagColour()));
    }

    ResizeColumn(ListBoxModelsInGroup);
    ResizeColumn(ListBoxAddToModelGroup);

    // Restore scroll position and selection before Thaw() - otherwise the
    // list repaints once showing the just-rebuilt, unscrolled/unselected
    // state and then jumps to the right row a moment later, which is visible
    // as a flash on every edit.
    if (!ListBoxAddToModelGroup->IsEmpty()) {
        if (spam < ListBoxAddToModelGroup->GetItemCount()) {
            ListBoxAddToModelGroup->EnsureVisible(spam);
        } else {
            ListBoxAddToModelGroup->EnsureVisible(0);
        }
    }
    if (!ListBoxModelsInGroup->IsEmpty()) {
        if (spig < ListBoxModelsInGroup->GetItemCount()) {
            ListBoxModelsInGroup->EnsureVisible(spig);
        } else {
            ListBoxModelsInGroup->EnsureVisible(0);
        }
    }

    if (_lastFirstSelectedModelIndex >= ListBoxAddToModelGroup->GetItemCount()) {
        _lastFirstSelectedModelIndex = ListBoxAddToModelGroup->GetItemCount() - 1;
    }
    if (_lastFirstSelectedModelIndex >= 0 && _lastFirstSelectedModelIndex < ListBoxAddToModelGroup->GetItemCount()) {
        ListBoxAddToModelGroup->SetItemState(_lastFirstSelectedModelIndex, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        ListBoxAddToModelGroup->EnsureVisible(_lastFirstSelectedModelIndex);
    }

    if (_lastFirstSelectedModelInGroupIndex >= ListBoxModelsInGroup->GetItemCount()) {
        _lastFirstSelectedModelInGroupIndex = ListBoxModelsInGroup->GetItemCount() - 1;
    }
    if (_lastFirstSelectedModelInGroupIndex >= 0 && _lastFirstSelectedModelInGroupIndex < ListBoxModelsInGroup->GetItemCount()) {
        ListBoxModelsInGroup->SetItemState(_lastFirstSelectedModelInGroupIndex, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        ListBoxModelsInGroup->EnsureVisible(_lastFirstSelectedModelInGroupIndex);
    }

    _lastFirstSelectedModelIndex = -1;
    _lastFirstSelectedModelInGroupIndex = -1;

    ListBoxModelsInGroup->Thaw();
    ListBoxAddToModelGroup->Thaw();

    ListBoxAddToModelGroup->Refresh();
    ListBoxModelsInGroup->Refresh();

    // The settings area above the lists is only laid out/painted here, not by
    // whoever shows this panel (e.g. LayoutPanel::ShowPropGrid just toggles
    // visibility and Layout()s the OUTER AUI pane container). If the first
    // UpdatePanel() after this panel becomes visible skips this, the static
    // labels can sit un-painted until some unrelated event (a resize) forces
    // the OS to repaint the whole client area.
    Layout();
    Refresh();

    ValidateWindow();
}

void ModelGroupPanel::ResizeColumn(wxListCtrl* list)
{
    list->SetColumnWidth(0, wxLIST_AUTOSIZE);
    const int w = list->GetSize().GetWidth();
    if (list->GetColumnWidth(0) < w)
    {
        list->SetColumnWidth(0, w);
    }
}

void ModelGroupPanel::OnChoiceModelLayoutTypeSelect(wxCommandEvent& event)
{
    SaveGroupChanges();
    ValidateWindow();
}

void ModelGroupPanel::OnButtonAddToModelGroupClick(wxCommandEvent& event)
{
    int first = GetFirstSelectedModel(ListBoxAddToModelGroup);
    _lastFirstSelectedModelIndex = first;

    AddSelectedModels(-1);

    if (first >= ListBoxAddToModelGroup->GetItemCount())
    {
        first = ListBoxAddToModelGroup->GetItemCount() - 1;
    }

    if (first != -1)
    {
        ListBoxAddToModelGroup->SetItemState(first, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    }

    ValidateWindow();
}

int ModelGroupPanel::GetModelsVisibleInList(wxListCtrl* list)
{
    if (list->GetItemCount() == 0) return 0;

    wxRect rect;
    list->GetItemRect(0, rect);
    int itemSize = rect.GetHeight();

    return list->GetRect().GetHeight() / itemSize;
}

int ModelGroupPanel::GetFirstSelectedModel(wxListCtrl* list)
{
    for (int i = 0; i < (int)list->GetItemCount(); ++i)
    {
        if (IsItemSelected(list, i))
        {
            return i;
        }
    }

    return -1;
}

void ModelGroupPanel::OnButtonRemoveFromModelGroupClick(wxCommandEvent& event)
{
    int first = GetFirstSelectedModel(ListBoxModelsInGroup);

    _lastFirstSelectedModelInGroupIndex = first;

    RemoveSelectedModels();

    if (first >= ListBoxModelsInGroup->GetItemCount())
    {
        first = ListBoxModelsInGroup->GetItemCount() - 1;
    }

    if (first != -1)
    {
        ListBoxModelsInGroup->SetItemState(first, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    }

    ValidateWindow();
}

void ModelGroupPanel::OnButtonUpClick(wxCommandEvent& event)
{
    if (GetSelectedModelCount() == 0) return;

    int selected = -1;

    for (int i = 0; i < (int)ListBoxModelsInGroup->GetItemCount(); ++i)
    {
        if (selected == -1 && IsItemSelected(ListBoxModelsInGroup, i))
        {
            if (i == 0)
            {
                selected = i;
            }
            else
            {
                selected = i - 1;
            }
            break;
        }
    }
    // MoveSelectedModelsTo's own SaveGroupChanges() triggers a tree refresh that
    // reselects this group (see LayoutPanel::ModelGroupUpdated), which calls
    // UpdatePanel() again and uses this to restore the moved model's selection -
    // same pattern as OnButtonAddToModelGroupClick/OnButtonRemoveFromModelGroupClick.
    _lastFirstSelectedModelInGroupIndex = selected;
    MoveSelectedModelsTo(selected);
}

void ModelGroupPanel::OnButtonDownClick(wxCommandEvent& event)
{
    if (GetSelectedModelCount() == 0) return;

    int selected = -1;
    int unselected = -1;

    // find the first unselected index after the first selected index
    for (int i = 0; i < (int)ListBoxModelsInGroup->GetItemCount(); ++i)
    {
        if (selected == -1 && IsItemSelected(ListBoxModelsInGroup, i))
        {
            selected = i;
        }

        if (selected != -1 && unselected == -1 && !IsItemSelected(ListBoxModelsInGroup, i))
        {
            unselected = i + 1;
            break;
        }
    }

    // MoveSelectedModelsTo deletes the selected run before reinserting it, so
    // the items shift left by their own count before landing back at
    // indexTo - the first selected item's actual resting index is therefore
    // selected + 1, not unselected (which is indexTo itself, pre-shift).
    _lastFirstSelectedModelInGroupIndex = selected + 1;
    MoveSelectedModelsTo(unselected);
}

// Rebuilding the group's models/buffers while a render worker is reading them is
// a use-after-free. Waiting for the render handles events, so the panel can show
// another group afterwards: what its controls hold is then not for this one.
// Returns null if the group must not be changed.
ModelGroup* ModelGroupPanel::StopRenderToEdit()
{
    const std::string group = mGroup;
    if (!xLightsApp::GetFrame()->AbortRender() || mGroup != group) {
        return nullptr;
    }
    return dynamic_cast<ModelGroup*>(mModels[group]);
}

void ModelGroupPanel::SaveGroupChanges()
{
    // Re-entrancy guard: this ends up calling UpdatePanel() again (via
    // LayoutPanel::ModelGroupUpdated -> SelectModelInTree), which
    // programmatically Set*()s the very controls whose change handlers call
    // SaveGroupChanges(). If one of those fires its event on a programmatic
    // set (seen on MSW for some native controls), this would otherwise
    // recurse without bound.
    if (_savingGroupChanges) return;
    _savingGroupChanges = true;
    // Freeze this panel AND its ancestors up through LayoutPanel's private
    // "ModelGroupWindow"/"SettingsPaneContainer" (2 levels up - not nameable
    // here, both are private members of LayoutPanel), for the same round
    // trip: SaveGroupChanges -> LayoutPanel::ModelGroupUpdated ->
    // SelectModelInTree -> HandleSelectionChanged re-enters UpdatePanel(),
    // which Freezes/Thaws only ListBoxModelsInGroup/ListBoxAddToModelGroup.
    // This panel (model_grp_panel) is hosted inside LayoutPanel's
    // "ModelGroupWindow" wxScrolledWindow, itself a child of
    // "SettingsPaneContainer" - freezing only `this` suppresses repaint of
    // its own children but NOT of those two ancestors, and a wxScrolledWindow
    // is prone to repainting (erasing) its whole client area when a child's
    // layout/size changes, which is exactly what every sibling control resize
    // here does. That's what was still visible as the whole Group Settings
    // pane flashing blank on every up/down/add/remove even with `this`
    // frozen. Freeze() recurses to children, so freezing each ancestor also
    // covers everything already covered by freezing `this`.
    std::vector<wxWindow*> toFreeze;
    for (wxWindow* w = this; w != nullptr && !w->IsTopLevel() && toFreeze.size() < 3; w = w->GetParent()) {
        toFreeze.push_back(w);
    }
    for (auto* w : toFreeze) w->Freeze();
    struct ScopeGuard {
        std::vector<wxWindow*> windows;
        bool& flag;
        ~ScopeGuard() {
            flag = false;
            for (auto* w : windows) w->Thaw();
        }
    } guard{ toFreeze, _savingGroupChanges };

    ModelGroup* g = StopRenderToEdit();
    if (g == nullptr) {
        UpdatePanel(mGroup); // the lists already show the edit
        return;
    }

    // Build model list from UI and update via setter method
    std::vector<std::string> modelsInGroup;
    for (int i = 0; i < ListBoxModelsInGroup->GetItemCount(); i++) {
        modelsInGroup.push_back(ListBoxModelsInGroup->GetItemText(i, 0).ToStdString());
    }
    
    // Use setter method instead of XML manipulation
    g->SetModels(modelsInGroup);

    // Use setter methods instead of direct XML manipulation
    g->SetGridSize(SizeSpinCtrl->GetValue());
    
    if (ChoiceModelLayoutType->GetSelection() == 1) {
        // The spin controls are whole numbers; only take their value when it was changed
        // so that saving another group edit does not round away a fractional offset.
        if (SpinCtrl_XCentreOffset->GetValue() != std::lround(g->GetXCentreOffset())) {
            g->SetXCentreOffset(SpinCtrl_XCentreOffset->GetValue());
        }
        if (SpinCtrl_YCentreOffset->GetValue() != std::lround(g->GetYCentreOffset())) {
            g->SetYCentreOffset(SpinCtrl_YCentreOffset->GetValue());
        }
    } else {
        g->SetXCentreOffset(0);
        g->SetYCentreOffset(0);
    }
    
    g->SetDefaultCamera(Choice_DefaultCamera->GetStringSelection().ToStdString());
    
    std::string layoutStr;
    wxString selStr = ChoiceModelLayoutType->GetStringSelection();
    if (selStr == _("Per Model Default")) {
        layoutStr = "perModelDefault";
    } else {
        switch (ChoiceModelLayoutType->GetSelection()) {
        case 0:
            layoutStr = "grid";
            break;
        case 1:
            layoutStr = "minimalGrid";
            break;
        case 6:
            layoutStr = "horizontal";
            break;
        case 7:
            layoutStr = "vertical";
            break;
        default:
            layoutStr = selStr.ToStdString();
            break;
        }
    }
    g->SetLayout(layoutStr);
    
    g->SetTagColour(wxColourToXlColor(ColourPickerCtrl_ModelGroupTagColour->GetColour()));
    
    g->RebuildBuffers();
    layoutPanel->ModelGroupUpdated(g);
}

// For what neither the members nor their order depend on.
void ModelGroupPanel::SaveGroupSetting(const std::function<void(ModelGroup*)>& change)
{
    if (_savingGroupChanges) return; // as in SaveGroupChanges(): not for a control being set
    ModelGroup* g = StopRenderToEdit();
    if (g == nullptr) return;
    change(g);
    g->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW |
                   OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                   OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "ModelGroupPanel::SaveGroupSetting");
}

void ModelGroupPanel::SaveCentreOffset()
{
    SaveGroupSetting([this](ModelGroup* g) {
        g->SetCentreDefined(false);
        // As in SaveGroupChanges(): do not round away the fraction of the other one.
        if (SpinCtrl_XCentreOffset->GetValue() != std::lround(g->GetXCentreOffset())) {
            g->SetXCentreOffset(SpinCtrl_XCentreOffset->GetValue());
        }
        if (SpinCtrl_YCentreOffset->GetValue() != std::lround(g->GetYCentreOffset())) {
            g->SetYCentreOffset(SpinCtrl_YCentreOffset->GetValue());
        }
        g->RebuildBuffers();
    });
}

void ModelGroupPanel::OnChoicePreviewsSelect(wxCommandEvent& event)
{
    ModelGroup *g = (ModelGroup*)mModels[mGroup];
    std::string layout_group = std::string(ChoicePreviews->GetString(ChoicePreviews->GetCurrentSelection()).mb_str());
    mModels[mGroup]->SetLayoutGroup(layout_group);
    layoutPanel->ModelGroupUpdated(g);
}

void ModelGroupPanel::OnSizeSpinCtrlChange(wxSpinEvent& event)
{
    SaveGroupSetting([this](ModelGroup* g) {
        g->SetGridSize(SizeSpinCtrl->GetValue());
        g->RebuildBuffers();
    });
}

#pragma region Drag and Drop

wxDragResult MGTextDropTarget::OnDragOver(wxCoord x, wxCoord y, wxDragResult def)
{
    static int MINSCROLLDELAY = 10;
    static int STARTSCROLLDELAY = 300;
    static int scrollDelay = STARTSCROLLDELAY;
    static wxLongLong lastTime = wxGetUTCTimeMillis();

    if (wxGetUTCTimeMillis() - lastTime < scrollDelay)
    {
        // too soon to scroll again
    }
    else
    {
        if (_type == "ModelGroup" && _list->GetItemCount() > 0)
        {
            int flags = wxLIST_HITTEST_ONITEM;
            int lastItem = _list->HitTest(wxPoint(x, y), flags);

            for (int i = 0; i < _list->GetItemCount(); ++i)
            {
                if (i == lastItem)
                {
                    _list->SetItemState(i, wxLIST_STATE_DROPHILITED, wxLIST_STATE_DROPHILITED);
                }
                else
                {
                    _list->SetItemState(i, 0, wxLIST_STATE_DROPHILITED);
                }
            }

            wxRect rect;
            _list->GetItemRect(0, rect);
            int itemSize = rect.GetHeight();

            if (y < 2 * itemSize)
            {
                // scroll up
                if (_list->GetTopItem() > 0)
                {
                    lastTime = wxGetUTCTimeMillis();
                    _list->EnsureVisible(_list->GetTopItem() - 1);
                    scrollDelay = scrollDelay / 2;
                    if (scrollDelay < MINSCROLLDELAY) scrollDelay = MINSCROLLDELAY;
                }
            }
            else if (y > _list->GetRect().GetHeight() - itemSize)
            {
                // scroll down
                if (lastItem >= 0 && lastItem < _list->GetItemCount())
                {
                    int ev = lastItem + 1;
                    if (ev >= _list->GetItemCount())
                    {
                        ev = _list->GetItemCount() - 1;
                    }
                    if (ev >= 0)
                    {
                        _list->EnsureVisible(ev);
                    }
                    lastTime = wxGetUTCTimeMillis();
                    scrollDelay = scrollDelay / 2;
                    if (scrollDelay < MINSCROLLDELAY) scrollDelay = MINSCROLLDELAY;
                }
            }
            else
            {
                scrollDelay = STARTSCROLLDELAY;
            }
        }
    }

    return wxDragMove;
}

bool MGTextDropTarget::OnDropText(wxCoord x, wxCoord y, const wxString& data)
{
    if (data == "") return false;

    long mousePos = x;
    mousePos = mousePos << 16;
    mousePos += y;
    wxCommandEvent event(EVT_MGDROP);
    event.SetString(data); // this is the dropped string
    event.SetExtraLong(mousePos); // this is the mouse position packed into a long

    wxArrayString parms = wxSplit(data, ',');

    if (parms[0] == "NonModelGroup")
    {
        if (_type == "ModelGroup")
        {
            event.SetInt(0);
            wxPostEvent(_owner, event);
            return true;
        }
    }
    else if (parms[0] == "ModelGroup")
    {
        if (_type == "ModelGroup")
        {
            event.SetInt(1);
            wxPostEvent(_owner, event);
            return true;
        }
        else if (_type == "NonModelGroup")
        {
            event.SetInt(2);
            wxPostEvent(_owner, event);
            return true;
        }
    }

    return false;
}

void ModelGroupPanel::OnDrop(wxCommandEvent& event)
{
    int x = event.GetExtraLong() >> 16;
    int y = event.GetExtraLong() & 0xFFFF;

    switch (event.GetInt())
    {
    case 0:
        // Non model dropped into models (an add)
    {
        int flags = wxLIST_HITTEST_ONITEM;
        long index = ListBoxModelsInGroup->HitTest(wxPoint(x, y), flags);
        AddSelectedModels(index);
    }
    break;
    case 1:
        // Model dropped into models (a reorder)
    {
        int flags = wxLIST_HITTEST_ONITEM;
        long index = ListBoxModelsInGroup->HitTest(wxPoint(x, y), flags);

        ClearSelections(ListBoxModelsInGroup, wxLIST_STATE_DROPHILITED);
        MoveSelectedModelsTo(index);
    }
    break;
    case 2:
        // Model dropped into non model (a remove)
        RemoveSelectedModels();
        break;
    default:
        break;
    }

    ValidateWindow();
}

#pragma endregion Drag and Drop

void ModelGroupPanel::OnListBoxAddToModelGroupBeginDrag(wxListEvent& event)
{
    if (ListBoxAddToModelGroup->GetSelectedItemCount() == 0) return;

    _dragRowModel = false;
    _dragRowNonModel = true;

    wxString drag = "NonModelGroup";
    for (int i = 0; i < (int)ListBoxAddToModelGroup->GetItemCount(); ++i)
    {
        if (IsItemSelected(ListBoxAddToModelGroup, i))
        {
            drag += "," + ListBoxAddToModelGroup->GetItemText(i, 0);
        }
    }

    wxTextDataObject my_data(drag);
    MGDropSource dragSource(this, false, true);
    dragSource.SetData(my_data);
    dragSource.DoDragDrop(wxDrag_DefaultMove);
    SetCursor(wxCURSOR_ARROW);

    ValidateWindow();
}

void ModelGroupPanel::OnListBoxAddToModelGroupItemSelect(wxListEvent& event)
{
    ValidateWindow();
}

void ModelGroupPanel::OnListBoxModelsInGroupBeginDrag(wxListEvent& event)
{
    if (ListBoxModelsInGroup->GetSelectedItemCount() == 0) return;

    _dragRowModel = true;
    _dragRowNonModel = false;

    wxString drag = "ModelGroup";
    for (int i = 0; i < (int)ListBoxModelsInGroup->GetItemCount(); ++i)
    {
        if (IsItemSelected(ListBoxModelsInGroup, i))
        {
            drag += "," + ListBoxModelsInGroup->GetItemText(i, 0);
        }
    }

    wxTextDataObject my_data(drag);
    MGDropSource dragSource(this, true, false);
    dragSource.SetData(my_data);
    dragSource.DoDragDrop(wxDrag_DefaultMove);
    SetCursor(wxCURSOR_ARROW);

    ValidateWindow();
}

void ModelGroupPanel::OnListBoxModelsInGroupItemSelect(wxListEvent& event)
{
    ValidateWindow();
}

bool ModelGroupPanel::IsItemSelected(wxListCtrl* ctrl, int item)
{
    return ctrl->GetItemState(item, wxLIST_STATE_SELECTED) == wxLIST_STATE_SELECTED;
}

void ModelGroupPanel::ValidateWindow()
{
    ModelGroup* mg = static_cast<ModelGroup*>(mModels[mGroup]);
    if (ChoiceModelLayoutType->GetStringSelection() == "Minimal Grid" && mg != nullptr && !mg->IsFromBase())
    {
        SpinCtrl_XCentreOffset->Enable(true);
        SpinCtrl_YCentreOffset->Enable(true);
    }
    else
    {
        SpinCtrl_XCentreOffset->Enable(false);
        SpinCtrl_YCentreOffset->Enable(false);
    }

    SizeSpinCtrl->Enable(mg != nullptr && !mg->IsFromBase());
    ColourPickerCtrl_ModelGroupTagColour->Enable(mg != nullptr && !mg->IsFromBase());
    Choice_DefaultCamera->Enable(mg != nullptr && !mg->IsFromBase());
    ChoiceModelLayoutType->Enable(mg != nullptr && !mg->IsFromBase());
    ChoicePreviews->Enable(mg != nullptr && !mg->IsFromBase());

    bool moveable = true;

    // this is incomplete but its a start
    if (mg != nullptr && mg->IsFromBase() && ListBoxModelsInGroup->GetSelectedItemCount() == 1)
    {
        for (int i = 0; i < ListBoxModelsInGroup->GetItemCount(); ++i) {
            if (IsItemSelected(ListBoxModelsInGroup, i)) {
                std::string modelName = ListBoxModelsInGroup->GetItemText(i, 0).ToStdString();
                if (mg->IsModelFromBase(modelName)) {
                    moveable = false;
                }
            }
        }
    }

    if (ListBoxAddToModelGroup->GetSelectedItemCount() == 0)
    {
        ButtonAddModel->Enable(false);
    }
    else
    {
        ButtonAddModel->Enable(true);
    }

    if (ListBoxModelsInGroup->GetSelectedItemCount() == 0)
    {
        ButtonRemoveModel->Enable(false);
    }
    else
    {
        ButtonRemoveModel->Enable(moveable);
    }

    if (GetSelectedModelCount() > 0 && GetSelectedModelCount() < ListBoxModelsInGroup->GetItemCount())
    {
        ButtonMoveUp->Enable(moveable);
        ButtonMoveDown->Enable(moveable);
    }
    else
    {
        ButtonMoveUp->Enable(false);
        ButtonMoveDown->Enable(false);
    }
}

int ModelGroupPanel::GetSelectedModelCount()
{
    return ListBoxModelsInGroup->GetSelectedItemCount();
}

// A preview shows the models of its groups too. Whether this member comes or
// goes makes no difference if it is in the preview of the group by itself.
bool ModelGroupPanel::MayChangePreview(const Model* member)
{
    const Model* g = mModels[mGroup];
    if (g == nullptr || member->GetDisplayAs() == DisplayAsType::ModelGroup) {
        return true;
    }
    if (member->GetDisplayAs() == DisplayAsType::SubModel) {
        member = static_cast<const SubModel*>(member)->GetParent();
    }
    // "All Previews" does not include Unassigned
    return member->GetLayoutGroup() != g->GetLayoutGroup() &&
           (member->GetLayoutGroup() != "All Previews" || g->GetLayoutGroup() == "Unassigned");
}

void ModelGroupPanel::AddSelectedModels(int index)
{
    ListBoxModelsInGroup->Freeze();
    ListBoxAddToModelGroup->Freeze();
    ClearSelections(ListBoxModelsInGroup, wxLIST_STATE_SELECTED | wxLIST_STATE_DROPHILITED);
    if (index == -1) index = ListBoxModelsInGroup->GetItemCount();
    int added = 0;
    for (int i = 0; i < (int)ListBoxAddToModelGroup->GetItemCount(); ++i)
    {
        if (IsItemSelected(ListBoxAddToModelGroup, i))
        {
            std::string modelName = ListBoxAddToModelGroup->GetItemText(i, 0).ToStdString();
            int idx = ListBoxModelsInGroup->InsertItem(index + added, modelName);
            ListBoxModelsInGroup->SetItemState(idx, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            ListBoxAddToModelGroup->DeleteItem(i);
            Model* model = mModels[modelName];
            if (model != nullptr) {
                model->GroupSelected(true);
                model->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ModelGroupPanel::AddSelectedModels");
                if (MayChangePreview(model)) {
                    model->AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST, "ModelGroupPanel::AddSelectedModels");
                }
            }
            i--;
            added++;
        }
    }
    SaveGroupChanges();

    ListBoxModelsInGroup->Thaw();
    ListBoxModelsInGroup->Refresh();
    ListBoxAddToModelGroup->Thaw();
    ListBoxAddToModelGroup->Refresh();
}

void ModelGroupPanel::RemoveSelectedModels()
{
    ModelGroup* mg = static_cast<ModelGroup*>(mModels[mGroup]);

    ListBoxModelsInGroup->Freeze();
    ListBoxAddToModelGroup->Freeze();

    ClearSelections(ListBoxAddToModelGroup, wxLIST_STATE_SELECTED | wxLIST_STATE_DROPHILITED);
    for (int i = 0; i < (int)ListBoxModelsInGroup->GetItemCount(); ++i)
    {
        if (IsItemSelected(ListBoxModelsInGroup, i))
        {
            std::string modelName = ListBoxModelsInGroup->GetItemText(i, 0).ToStdString();
            Model* model = mModels[modelName];

            if (mg != nullptr && mg->IsFromBase() && mg->IsModelFromBase(modelName))
            {
                // we wont remove these models as they came from the base show folder
            } else {
                if (model != nullptr) {
                    if ((model->GetDisplayAs() == DisplayAsType::ModelGroup && !CheckBox_ShowModelGroups->GetValue()) ||
                        (model->GetDisplayAs() == DisplayAsType::SubModel && !CheckBox_ShowSubmodels->GetValue())) {
                        // these should not be moved
                    } else {
                        int idx = ListBoxAddToModelGroup->InsertItem(0, modelName);
                        ListBoxAddToModelGroup->SetItemState(idx, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
                    }
                    model->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ModelGroupPanel::RemoveSelectedModels");
                    if (MayChangePreview(model)) {
                        model->AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST, "ModelGroupPanel::RemoveSelectedModels");
                    }
                    model->GroupSelected(false);
                }
                ListBoxModelsInGroup->DeleteItem(i);
                i--;
            }
        }
    }
    SaveGroupChanges();

    ListBoxModelsInGroup->Thaw();
    ListBoxModelsInGroup->Refresh();
    ListBoxAddToModelGroup->Thaw();
    ListBoxAddToModelGroup->Refresh();
}

void ModelGroupPanel::MoveSelectedModelsTo(int indexTo)
{
    ListBoxModelsInGroup->Freeze();
    ListBoxAddToModelGroup->Freeze();

    std::list<std::string> moved;

    int adj = 0;
    for (int i = 0; i < ListBoxModelsInGroup->GetItemCount(); ++i)
    {
        if (IsItemSelected(ListBoxModelsInGroup, i))
        {
            std::string modelName = ListBoxModelsInGroup->GetItemText(i, 0).ToStdString();
            moved.push_back(modelName);
            ListBoxModelsInGroup->SetItemState(i, 0, wxLIST_STATE_SELECTED);
            ListBoxModelsInGroup->DeleteItem(i);
            if (i < indexTo)
            {
                adj--;
            }
            i--;
        }
    }

    int added = 0;
    for (auto it = moved.begin(); it != moved.end(); ++it)
    {
        if (indexTo == -1)
        {
            int idx = ListBoxModelsInGroup->InsertItem(ListBoxModelsInGroup->GetItemCount(), *it);
            ListBoxModelsInGroup->SetItemState(idx, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        }
        else
        {
            int to = indexTo + added + adj;
            if (to < 0) to = 0;
            int idx = ListBoxModelsInGroup->InsertItem(to, *it);
            ListBoxModelsInGroup->SetItemState(idx, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
        }
        added++;
    }

    SaveGroupChanges();

    ListBoxModelsInGroup->Thaw();
    ListBoxModelsInGroup->Refresh();
    ListBoxAddToModelGroup->Thaw();
    ListBoxAddToModelGroup->Refresh();
}

void ModelGroupPanel::ClearSelections(wxListCtrl* listCtrl, long stateMask)
{
    for (int i = 0; i < listCtrl->GetItemCount(); ++i)
    {
        listCtrl->SetItemState(i, 0, stateMask);
    }
}

void ModelGroupPanel::OnCheckBox_ShowSubmodelsClick(wxCommandEvent& event)
{
    RefillAvailableModels();
}

void ModelGroupPanel::OnListBoxAddToModelGroupItemActivated(wxListEvent& event)
{
    wxCommandEvent e;
    OnButtonAddToModelGroupClick(e);
}

void ModelGroupPanel::OnListBoxModelsInGroupItemActivated(wxListEvent& event)
{
    wxCommandEvent e;
    OnButtonRemoveFromModelGroupClick(e);
}

void ModelGroupPanel::OnCheckBox_ShowModelGroupsClick(wxCommandEvent& event)
{
    RefillAvailableModels();
}

void ModelGroupPanel::OnListBoxModelsInGroupItemDeselect(wxListEvent& event)
{
    ValidateWindow();
}

void ModelGroupPanel::OnListBoxAddToModelGroupItemDeselect(wxListEvent& event)
{
    ValidateWindow();
}

void ModelGroupPanel::OnSpinCtrl_XCentreOffsetChange(wxSpinEvent& event)
{
    SaveCentreOffset();
}

void ModelGroupPanel::OnSpinCtrl_YCentreOffsetChange(wxSpinEvent& event)
{
    SaveCentreOffset();
}

void ModelGroupPanel::OnListBoxModelsInGroupItemRClick(wxListEvent& event)
{
    wxMenu mnu;
    mnu.Append(ID_MNU_COPY, "Copy From...");
    if(ListBoxModelsInGroup->GetItemCount() != 0) {
        mnu.AppendSeparator();
        mnu.Append(ID_MNU_SORTBYNAME, "Sort By Name");
        mnu.Append(ID_MNU_SORTBYLOCATION, "Sort By Location");
        mnu.AppendSeparator();
        mnu.Append(ID_MNU_CLEARALL, "Clear");
    }

    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&ModelGroupPanel::OnPopup, nullptr, this);
    PopupMenu(&mnu);
}

void ModelGroupPanel::OnPopup(wxCommandEvent& event)
{
    int id = event.GetId();
    if (id == ID_MNU_CLEARALL) {
        if (wxMessageBox("Remove All Models From Group?", "Clear Group", wxYES_NO, this) == wxYES) {
            for (int i = ListBoxModelsInGroup->GetItemCount() - 1; i >= 0; --i) {
                ListBoxModelsInGroup->SetItemState(i, 0, wxLIST_STATE_SELECTED);
                ListBoxModelsInGroup->DeleteItem(i);
            }
            SaveGroupChanges();
        }
    }
    else if (id == ID_MNU_COPY) {
        CopyModelList();
    }
    else if (id == ID_MNU_SORTBYNAME) {
        SortModelsByName();
    } else if (id == ID_MNU_SORTBYLOCATION) {
        SortModelsByLocation();
    }
}

void ModelGroupPanel::CopyModelList()
{
    wxArrayString choices = getGroupList();
    wxSingleChoiceDialog dlg(GetParent(), "", "Select Group", choices);
    if (dlg.ShowModal() == wxID_OK)
    {
        ModelGroup* cg = (ModelGroup*)mModels[dlg.GetStringSelection()];
        if (cg == nullptr) return;
        
        // Use ModelNames() getter instead of XML attribute
        const std::vector<std::string>& sourceModels = cg->ModelNames();
        
        ClearSelections(ListBoxModelsInGroup, wxLIST_STATE_SELECTED | wxLIST_STATE_DROPHILITED);
        int index = ListBoxModelsInGroup->GetItemCount();
        ModelGroup* g = (ModelGroup*)mModels[mGroup];
        
        for (const auto& modelName : sourceModels) {
            if (std::find(g->ModelNames().begin(), g->ModelNames().end(), modelName) != g->ModelNames().end())
                continue;
            ListBoxModelsInGroup->InsertItem(index, modelName);
            index++;
        }
        SaveGroupChanges();
    }
}

void ModelGroupPanel::SortModelsByName()
{
    ModelGroup* g = (ModelGroup*)mModels[mGroup];
    if (g == nullptr) return;
    wxArrayString models;
    for (int i = ListBoxModelsInGroup->GetItemCount() - 1; i >= 0; --i) {
        wxString const modelName = ListBoxModelsInGroup->GetItemText(i, 0);
        models.push_back(modelName);
        ListBoxModelsInGroup->SetItemState(i, 0, wxLIST_STATE_SELECTED);
        ListBoxModelsInGroup->DeleteItem(i);
    }
    models.Sort(wxStringNumberAwareStringCompare);
    for (int i = 0; i < (int)models.size(); ++i) {
        ListBoxModelsInGroup->InsertItem(i, models[i]);
    }
    SaveGroupChanges();
}

void ModelGroupPanel::SortModelsByLocation()
{
    ModelGroup* g = (ModelGroup*)mModels[mGroup];
    if (g == nullptr)
        return;
    std::vector<std::pair<wxString, float>> modelPos;

    for (int i = ListBoxModelsInGroup->GetItemCount() - 1; i >= 0; --i) {
        wxString const modelName = ListBoxModelsInGroup->GetItemText(i, 0);
        Model* model = mModels[modelName];
        float pos;
        if (model != nullptr) {
            if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
                Model* m = dynamic_cast<ModelGroup*>(model)->GetFirstModel();
                if (m == nullptr)
                    m = model;
                pos = m->GetLeft();
            } else {
                pos = model->GetLeft();
            }
        } else {
            pos = 0;
        }
        modelPos.push_back(std::make_pair(modelName, pos));

        ListBoxModelsInGroup->SetItemState(i, 0, wxLIST_STATE_SELECTED);
        ListBoxModelsInGroup->DeleteItem(i);
    }
    std::sort(modelPos.begin(), modelPos.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.second < rhs.second;
    });
    for (int i = 0; i < (int)modelPos.size(); ++i) {
        ListBoxModelsInGroup->InsertItem(i, modelPos[i].first);
    }
    SaveGroupChanges();
}

wxArrayString ModelGroupPanel::getGroupList()
{
    wxArrayString choices;
    for (auto it = mModels.begin(); it != mModels.end(); ++it) {
        ModelGroup* g = (ModelGroup*)it->second;
        if (g == nullptr) continue;
        if (g->GetDisplayAs() != DisplayAsType::ModelGroup) continue;
        if (g->Name() == mGroup)//Skip Current Group
            continue;
        choices.Add(g->Name());
    }
    return choices;
}

void ModelGroupPanel::OnButtonClearFilterClick(wxCommandEvent& event)
{
    TextCtrl_Filter->ChangeValue("");
    RefillAvailableModels();
}

void ModelGroupPanel::OnTextCtrl_FilterText(wxCommandEvent& event)
{
    _filterDelay.TextChanged(TextCtrl_Filter->GetValue().Trim());
}

void ModelGroupPanel::OnCheckBox_ShowInactiveModelsClick(wxCommandEvent& event)
{
    RefillAvailableModels();
}

void ModelGroupPanel::OnCheckBox_ShowOnlyModelsInCurrentViewClick(wxCommandEvent& event)
{
    RefillAvailableModels();
}

void ModelGroupPanel::OnColourPickerCtrl_ModelGroupTagColourColourChanged(wxColourPickerEvent& event)
{
    Model* g = mModels[mGroup];
    if (g != nullptr && !_savingGroupChanges) {
        g->SetTagColour(wxColourToXlColor(ColourPickerCtrl_ModelGroupTagColour->GetColour()));
    }
}

void ModelGroupPanel::OnChoice_DefaultCameraSelect(wxCommandEvent& event)
{
    SaveGroupSetting([this](ModelGroup* g) { g->SetDefaultCamera(Choice_DefaultCamera->GetStringSelection().ToStdString()); });
}

void ModelGroupPanel::OnButtonAliasesClick(wxCommandEvent& event)
{
    ModelGroup* g = (ModelGroup*)mModels[mGroup];
    if (g == nullptr)
        return;
    CollabLayoutEditLock collabLock(g, "aliases", this);
    if (!collabLock.Granted()) {
        return;
    }
    auto oldAliases = g->GetAliases();
    EditAliasesDialog dlg(this, g);

    if (dlg.ShowModal() == wxID_OK && g->GetAliases() != oldAliases) {
        g->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ModelGroupPanel::OnButtonAliasesClick");
    }
}

void ModelGroupPanel::OnSpinCtrlTextEnter(wxCommandEvent& evt)
{
    wxWindow* win = dynamic_cast<wxWindow*>(evt.GetEventObject());
    win->Navigate();
}

void ModelGroupPanel::OnTextCtrl_ModelGroupNameEnter(wxCommandEvent& event)
{
    CommitModelGroupNameEdit();
}

void ModelGroupPanel::OnTextCtrl_ModelGroupNameKillFocus(wxFocusEvent& event)
{
    CommitModelGroupNameEdit();
    event.Skip();
}

void ModelGroupPanel::CommitModelGroupNameEdit()
{
    std::string newName = Model::SafeModelName(TextCtrl_ModelGroupName->GetValue().ToStdString());
    if (newName.empty() || newName == mGroup) {
        TextCtrl_ModelGroupName->ChangeValue(mGroup);
        return;
    }

    if (mModels.GetModel(newName) != nullptr) {
        wxMessageBox(wxString::Format("Model or Group of name '%s' already exists.", newName), "Rename Group", wxOK | wxICON_WARNING, this);
        TextCtrl_ModelGroupName->ChangeValue(mGroup);
        return;
    }

    std::string oldName = mGroup;
    xLightsApp::GetFrame()->RenameModel(oldName, newName);
    mGroup = newName;

    Model* g = mModels.GetModel(newName);
    if (g != nullptr) {
        g->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS | OutputModelManager::WORK_RGBEFFECTS_CHANGE | OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "ModelGroupPanel::CommitModelGroupNameEdit");
    }

    UpdatePanel(newName);
}

void ModelGroupPanel::OnCollapsiblePaneSettingsChanged(wxCollapsiblePaneEvent& event)
{
    // Expanding/collapsing resizes this panel, which otherwise flashes the
    // hosting wxScrolledWindow blank for the same reason described in
    // SaveGroupChanges()'s freeze block above: freezing `this` alone doesn't
    // stop that ancestor repainting its whole client area on a child resize.
    std::vector<wxWindow*> toFreeze;
    for (wxWindow* w = this; w != nullptr && !w->IsTopLevel() && toFreeze.size() < 3; w = w->GetParent()) {
        toFreeze.push_back(w);
    }
    for (auto* w : toFreeze) w->Freeze();

    Layout();
    wxWindow* parent = GetParent();
    if (parent != nullptr) {
        parent->Layout();
        wxScrolledWindow* sw = dynamic_cast<wxScrolledWindow*>(parent);
        if (sw != nullptr) {
            sw->FitInside();
        }
    }

    for (auto* w : toFreeze) w->Thaw();

    GetXLightsConfig()->Write("ModelGroupSettingsPaneExpanded", !CollapsiblePaneSettings->IsCollapsed());
}
