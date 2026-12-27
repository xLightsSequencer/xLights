/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "sequencer/SelectPanel.h"

#include "render/SequenceElements.h"
#include "sequencer/EffectsGrid.h"
#include "sequencer/MainSequencer.h"
#include "render/Effect.h"
#include "render/Element.h"
#include "UtilFunctions.h"
#include "Color.h"
#include "shared/utils/wxUtilities.h"

#include <cmath>
#include <set>

//(*InternalHeaders(SelectPanel)
#include <wx/intl.h>
#include <wx/string.h>
//*)

//(*IdInit(SelectPanel)
const wxWindowID SelectPanel::ID_STATICTEXT1 = wxNewId();
const wxWindowID SelectPanel::ID_COMBOBOX_SELECT_EFFECT = wxNewId();
const wxWindowID SelectPanel::ID_STATICTEXT8 = wxNewId();
const wxWindowID SelectPanel::ID_COMBOBOX_SELECT_BUFFERSTYLE = wxNewId();
const wxWindowID SelectPanel::ID_STATICTEXT2 = wxNewId();
const wxWindowID SelectPanel::ID_LISTBOX_SELECT_MODELS = wxNewId();
const wxWindowID SelectPanel::ID_BUTTON_SELECT_MODEL_ALL = wxNewId();
const wxWindowID SelectPanel::ID_STATICTEXT6 = wxNewId();
const wxWindowID SelectPanel::ID_STATICTEXT3 = wxNewId();
const wxWindowID SelectPanel::ID_TEXTCTRL_SELECT_STARTTIME = wxNewId();
const wxWindowID SelectPanel::ID_STATICTEXT5 = wxNewId();
const wxWindowID SelectPanel::ID_TEXTCTRL_SELECT_ENDTIME = wxNewId();
const wxWindowID SelectPanel::ID_BUTTON_SELECT_ALL_TIME = wxNewId();
const wxWindowID SelectPanel::ID_STATICTEXT7 = wxNewId();
const wxWindowID SelectPanel::ID_COLOURPICKERCTRL_SELECT = wxNewId();
const wxWindowID SelectPanel::ID_SLIDER_COLOR_SENSITIVITY = wxNewId();
const wxWindowID SelectPanel::ID_BUTTON_SELECT_ALL_COLOR = wxNewId();
const wxWindowID SelectPanel::ID_STATICTEXT4 = wxNewId();
const wxWindowID SelectPanel::ID_LISTCTRL_Select_Effects = wxNewId();
const wxWindowID SelectPanel::ID_BUTTON_SELECT_EFFECT_ALL = wxNewId();
const wxWindowID SelectPanel::ID_BUTTON_SELECT_REFRESH = wxNewId();
const wxWindowID SelectPanel::ID_SCROLLEDWINDOW1 = wxNewId();
//*)

BEGIN_EVENT_TABLE(SelectPanel,wxPanel)
	//(*EventTable(SelectPanel)
	//*)
END_EVENT_TABLE()

SelectPanel::SelectPanel(SequenceElements* elements, MainSequencer* sequencer, wxWindow* parent,wxWindowID id)
{
	//(*Initialize(SelectPanel)
	wxBoxSizer* BoxSizer1;
	wxFlexGridSizer* FlexGridSizer1;
	wxFlexGridSizer* FlexGridSizer2;
	wxFlexGridSizer* FlexGridSizerContent;

	Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("wxID_ANY"));
	Hide();
	FlexGridSizer1 = new wxFlexGridSizer(1, 1, 0, 0);
	FlexGridSizer1->AddGrowableCol(0);
	FlexGridSizer1->AddGrowableRow(0);
	ScrolledWindow1 = new wxScrolledWindow(this, ID_SCROLLEDWINDOW1, wxDefaultPosition, wxDefaultSize, wxVSCROLL|wxHSCROLL, _T("ID_SCROLLEDWINDOW1"));
	FlexGridSizer1->Add(ScrolledWindow1, 1, wxEXPAND, 0);
	FlexGridSizerContent = new wxFlexGridSizer(0, 3, 0, 0);
	FlexGridSizerContent->AddGrowableCol(1);
	FlexGridSizerContent->AddGrowableRow(5);
	StaticText1 = new wxStaticText(ScrolledWindow1, ID_STATICTEXT1, _("Effect Type:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
	FlexGridSizerContent->Add(StaticText1, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ComboBox_Select_Effect = new wxComboBox(ScrolledWindow1, ID_COMBOBOX_SELECT_EFFECT, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, 0, wxCB_SORT|wxCB_READONLY|wxTE_PROCESS_ENTER, wxDefaultValidator, _T("ID_COMBOBOX_SELECT_EFFECT"));
	FlexGridSizerContent->Add(ComboBox_Select_Effect, 1, wxALL|wxEXPAND, 5);
	FlexGridSizerContent->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	StaticText8 = new wxStaticText(ScrolledWindow1, ID_STATICTEXT8, _("Render Style:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT8"));
	FlexGridSizerContent->Add(StaticText8, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ComboBox_Select_BufferStyle = new wxComboBox(ScrolledWindow1, ID_COMBOBOX_SELECT_BUFFERSTYLE, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, 0, wxCB_READONLY|wxTE_PROCESS_ENTER, wxDefaultValidator, _T("ID_COMBOBOX_SELECT_BUFFERSTYLE"));
	ComboBox_Select_BufferStyle->Append(_("Any"));
	FlexGridSizerContent->Add(ComboBox_Select_BufferStyle, 1, wxALL|wxEXPAND, 5);
	FlexGridSizerContent->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	StaticText2 = new wxStaticText(ScrolledWindow1, ID_STATICTEXT2, _("Model:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT2"));
	FlexGridSizerContent->Add(StaticText2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ListBox_Select_Models = new wxListBox(ScrolledWindow1, ID_LISTBOX_SELECT_MODELS, wxDefaultPosition, wxDefaultSize, 0, 0, wxLB_EXTENDED|wxLB_SORT, wxDefaultValidator, _T("ID_LISTBOX_SELECT_MODELS"));
	FlexGridSizerContent->Add(ListBox_Select_Models, 1, wxALL|wxEXPAND, 5);
	Button_Select_Model_All = new wxButton(ScrolledWindow1, ID_BUTTON_SELECT_MODEL_ALL, _("Select All"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SELECT_MODEL_ALL"));
	FlexGridSizerContent->Add(Button_Select_Model_All, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	StaticText6 = new wxStaticText(ScrolledWindow1, ID_STATICTEXT6, _("Time:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT6"));
	FlexGridSizerContent->Add(StaticText6, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	FlexGridSizer2 = new wxFlexGridSizer(0, 4, 0, 0);
	StaticText3 = new wxStaticText(ScrolledWindow1, ID_STATICTEXT3, _("Start"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT3"));
	FlexGridSizer2->Add(StaticText3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	TextCtrl_Select_StartTime = new wxTextCtrl(ScrolledWindow1, ID_TEXTCTRL_SELECT_STARTTIME, _T("000.0"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(30,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_SELECT_STARTTIME"));
	TextCtrl_Select_StartTime->SetMaxLength(7);
	TextCtrl_Select_StartTime->SetMinSize(wxDLG_UNIT(this,wxSize(35,-1)));
	FlexGridSizer2->Add(TextCtrl_Select_StartTime, 1, wxALL, 5);
	StaticText5 = new wxStaticText(ScrolledWindow1, ID_STATICTEXT5, _("End"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT5"));
	FlexGridSizer2->Add(StaticText5, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	TextCtrl_Select_EndTime = new wxTextCtrl(ScrolledWindow1, ID_TEXTCTRL_SELECT_ENDTIME, _T("000.0"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(30,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_SELECT_ENDTIME"));
	TextCtrl_Select_EndTime->SetMaxLength(7);
	TextCtrl_Select_EndTime->SetMinSize(wxDLG_UNIT(this,wxSize(35,-1)));
	FlexGridSizer2->Add(TextCtrl_Select_EndTime, 1, wxALL, 5);
	FlexGridSizerContent->Add(FlexGridSizer2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	Button_Select_All_Time = new wxButton(ScrolledWindow1, ID_BUTTON_SELECT_ALL_TIME, _("Select All "), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SELECT_ALL_TIME"));
	FlexGridSizerContent->Add(Button_Select_All_Time, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	StaticText7 = new wxStaticText(ScrolledWindow1, ID_STATICTEXT7, _("Color:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT7"));
	FlexGridSizerContent->Add(StaticText7, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	BoxSizer1 = new wxBoxSizer(wxHORIZONTAL);
	ColourPickerCtrlSelect = new wxColourPickerCtrl(ScrolledWindow1, ID_COLOURPICKERCTRL_SELECT, wxColour(0,0,0), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_COLOURPICKERCTRL_SELECT"));
	BoxSizer1->Add(ColourPickerCtrlSelect, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	SliderColorSensitivity = new wxSlider(ScrolledWindow1, ID_SLIDER_COLOR_SENSITIVITY, 255, 0, 255, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_COLOR_SENSITIVITY"));
	SliderColorSensitivity->SetToolTip(_("Sensitivity of Color Match"));
	BoxSizer1->Add(SliderColorSensitivity, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	FlexGridSizerContent->Add(BoxSizer1, 1, wxALL|wxEXPAND, 5);
	Button_Select_All_Color = new wxButton(ScrolledWindow1, ID_BUTTON_SELECT_ALL_COLOR, _("Reset"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SELECT_ALL_COLOR"));
	FlexGridSizerContent->Add(Button_Select_All_Color, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	StaticText4 = new wxStaticText(ScrolledWindow1, ID_STATICTEXT4, _("Effects\nby Time:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT4"));
	FlexGridSizerContent->Add(StaticText4, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ListCtrl_Select_Effects = new wxListCtrl(ScrolledWindow1, ID_LISTCTRL_Select_Effects, wxDefaultPosition, wxDefaultSize, wxLC_REPORT|wxLC_NO_HEADER|wxLC_SORT_ASCENDING, wxDefaultValidator, _T("ID_LISTCTRL_Select_Effects"));
	FlexGridSizerContent->Add(ListCtrl_Select_Effects, 1, wxALL|wxEXPAND, 5);
	Button_Select_Effect_All = new wxButton(ScrolledWindow1, ID_BUTTON_SELECT_EFFECT_ALL, _("Select All"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SELECT_EFFECT_ALL"));
	FlexGridSizerContent->Add(Button_Select_Effect_All, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	FlexGridSizerContent->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	Button_Select_Refresh = new wxButton(ScrolledWindow1, ID_BUTTON_SELECT_REFRESH, _("Refresh"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SELECT_REFRESH"));
	FlexGridSizerContent->Add(Button_Select_Refresh, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ScrolledWindow1->SetSizer(FlexGridSizerContent);
	SetSizer(FlexGridSizer1);
	FlexGridSizer1->SetSizeHints(this);

	Connect(ID_COMBOBOX_SELECT_EFFECT, wxEVT_COMMAND_COMBOBOX_SELECTED, (wxObjectEventFunction)&SelectPanel::OnComboBox_Select_EffectSelected);
	Connect(ID_COMBOBOX_SELECT_EFFECT, wxEVT_COMMAND_COMBOBOX_DROPDOWN, (wxObjectEventFunction)&SelectPanel::OnComboBox_Select_EffectDropdown);
	Connect(ID_COMBOBOX_SELECT_BUFFERSTYLE, wxEVT_COMMAND_COMBOBOX_SELECTED, (wxObjectEventFunction)&SelectPanel::OnComboBox_Select_BufferStyleSelected);
	Connect(ID_LISTBOX_SELECT_MODELS, wxEVT_COMMAND_LISTBOX_SELECTED, (wxObjectEventFunction)&SelectPanel::OnListBox_Select_ModelsSelect);
	Connect(ID_BUTTON_SELECT_MODEL_ALL, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SelectPanel::OnButton_Select_Model_AllClick);
	Connect(ID_TEXTCTRL_SELECT_STARTTIME, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SelectPanel::OnTextCtrl_Select_StartTimeText);
	Connect(ID_TEXTCTRL_SELECT_ENDTIME, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SelectPanel::OnTextCtrl_Select_EndTimeText);
	Connect(ID_BUTTON_SELECT_ALL_TIME, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SelectPanel::OnButton_Select_All_TimeClick);
	Connect(ID_COLOURPICKERCTRL_SELECT, wxEVT_COMMAND_COLOURPICKER_CHANGED, (wxObjectEventFunction)&SelectPanel::OnColourPickerCtrlSelectColourChanged);
	Connect(ID_SLIDER_COLOR_SENSITIVITY, wxEVT_COMMAND_SLIDER_UPDATED, (wxObjectEventFunction)&SelectPanel::OnSliderColorSensitivityCmdSliderUpdated);
	Connect(ID_BUTTON_SELECT_ALL_COLOR, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SelectPanel::OnButton_Select_All_ColorClick);
	Connect(ID_LISTCTRL_Select_Effects, wxEVT_COMMAND_LIST_ITEM_SELECTED, (wxObjectEventFunction)&SelectPanel::OnListCtrl_Select_EffectsItemSelect);
	Connect(ID_LISTCTRL_Select_Effects, wxEVT_COMMAND_LIST_ITEM_DESELECTED, (wxObjectEventFunction)&SelectPanel::OnListCtrl_Select_EffectsItemDeselect);
	Connect(ID_BUTTON_SELECT_EFFECT_ALL, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SelectPanel::OnButton_Select_Effect_AllClick);
	Connect(ID_BUTTON_SELECT_REFRESH, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SelectPanel::OnButton_Select_RefreshClick);
	//*)

    mSequenceElements = elements;
    mainSequencer = sequencer;

    ListCtrl_Select_Effects->AppendColumn("", wxLIST_FORMAT_LEFT, 1000);
    SetMinSize(wxSize(50, 50));

    ScrolledWindow1->SetScrollRate(10, 10);
    ScrolledWindow1->FitInside();
}

SelectPanel::~SelectPanel()
{
	//(*Destroy(SelectPanel)
	//*)
}

std::string SelectPanel::GetEffectTypeFilter() const
{
    int typeIdx = ComboBox_Select_Effect->GetSelection();
    return (typeIdx >= 0) ? ComboBox_Select_Effect->GetString(typeIdx).ToStdString() : std::string();
}

// The single filter both lists use, so the model list only offers models whose
// effects list will not come up empty.
std::vector<Effect*> SelectPanel::GetMatchingEffects(EffectLayer* elay, const std::string& type, int startTime, int endTime) const
{
    std::vector<Effect*> effs = type.empty() ? elay->GetAllEffectsByTime(startTime, endTime) : elay->GetEffectsByTypeAndTime(type, startTime, endTime);
    std::erase_if(effs, [this](Effect* eff) { return !ContainsColor(eff) || !MatchesBufferStyle(eff); });
    return effs;
}

void SelectPanel::populateModelsList()
{
    std::vector<wxString> models;

    auto const type = GetEffectTypeFilter();
    auto const [starttime, endtime] = GetStartAndEndTime();

    auto layerMatches = [&](EffectLayer* elay) {
        return !GetMatchingEffects(elay, type, starttime, endtime).empty();
    };

    for (int i = 0; i < (int)mSequenceElements->GetElementCount(); i++) {
        Element* el = mSequenceElements->GetElement(i);
        if (el->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
            continue;
        }

        for (int j = 0; j < (int)el->GetEffectLayerCount(); ++j) {
            if (layerMatches(el->GetEffectLayer(j))) {
                models.push_back(el->GetFullName());
                break;
            }
        }

        if (el->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
            ModelElement* mel = dynamic_cast<ModelElement*>(el);
            if (mel != nullptr) {
                for (int x = 0; x < mel->GetSubModelAndStrandCount(); ++x) {
                    SubModelElement* sme = mel->GetSubModel(x);
                    if (sme != nullptr) {
                        for (size_t j = 0; j < sme->GetEffectLayerCount(); j++) {
                            if (layerMatches(sme->GetEffectLayer(j))) {
                                models.push_back(sme->GetFullName());
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
    std::sort(models.begin(), models.end());

    ListBox_Select_Models->Set(models);

    for (size_t i = 0; i < ListBox_Select_Models->GetCount(); i++) {
        if (mUserSelectedModels.contains(ListBox_Select_Models->GetString(i))) {
            ListBox_Select_Models->SetSelection(i);
        }
    }

    if (ListBox_Select_Models->GetCount() == 1) {
        ListBox_Select_Models->SetSelection(0);
        populateEffectsList();
    }
}

void SelectPanel::RememberModelSelections()
{
    // only the visible rows can have changed; hidden ones keep their remembered state
    for (size_t i = 0; i < ListBox_Select_Models->GetCount(); i++) {
        auto const name = ListBox_Select_Models->GetString(i);
        if (ListBox_Select_Models->IsSelected(i)) {
            mUserSelectedModels.insert(name);
        } else {
            mUserSelectedModels.erase(name);
        }
    }
}

void SelectPanel::ResetEndTime()
{
    // ChangeValue so this doesn't re-enter the time filter handlers
    TextCtrl_Select_EndTime->ChangeValue(wxString::Format("%05.1f", (mainSequencer->PanelTimeLine->GetTimeLength() / 1000.0)));
}

static int wxCALLBACK EffectTimeSortFunc(wxIntPtr item1, wxIntPtr item2, wxIntPtr)
{
    return reinterpret_cast<Effect*>(item1)->GetStartTimeMS() - reinterpret_cast<Effect*>(item2)->GetStartTimeMS();
}

void SelectPanel::populateEffectsList()
{
    ListCtrl_Select_Effects->ClearAll();
    ListCtrl_Select_Effects->AppendColumn("", wxLIST_FORMAT_LEFT, 1000);

    wxArrayInt modelsSelected;
    ListBox_Select_Models->GetSelections(modelsSelected);

    auto const type = GetEffectTypeFilter();

    if (modelsSelected.size() != 0) {
        auto const[starttime, endtime] = GetStartAndEndTime();
        std::set<Effect*> listed;
        for (auto value : modelsSelected) {
            auto const& modelname = ListBox_Select_Models->GetString(value);
            Element* el = mSequenceElements->GetElement(modelname);
            if (el == nullptr || el->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
                continue;
            }

            wxString tmpname;
            if (modelsSelected.size() > 1) {
                tmpname = modelname;
            }

            for (int i = 0; i < (int)el->GetEffectLayerCount(); ++i) {
                EffectLayer* elay = el->GetEffectLayer(i);
                for (Effect* eff : GetMatchingEffects(elay, type, starttime, endtime)) {
                    if (!listed.insert(eff).second) {
                        continue;
                    }
                    auto id = ListCtrl_Select_Effects->InsertItem(ListCtrl_Select_Effects->GetItemCount(), wxString::Format("[%s,%s] %s", FORMATTIME(eff->GetStartTimeMS()), FORMATTIME(eff->GetEndTimeMS()), tmpname));
                    ListCtrl_Select_Effects->SetItemPtrData(id, (wxUIntPtr)eff);
                }
            }

            if (el->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
                ModelElement* mel = dynamic_cast<ModelElement*>(el);
                if (mel != nullptr) {
                    for (int x = 0; x < mel->GetSubModelAndStrandCount(); ++x) {
                        SubModelElement* sme = mel->GetSubModel(x);
                        if (sme != nullptr) {
                            if (modelsSelected.size() > 1) {
                                tmpname = sme->GetFullName();
                            }
                            for (size_t j = 0; j < sme->GetEffectLayerCount(); j++) {
                                EffectLayer* elay = sme->GetEffectLayer(j);
                                for (Effect* eff : GetMatchingEffects(elay, type, starttime, endtime)) {
                                    if (!listed.insert(eff).second) {
                                        continue;
                                    }
                                    auto id = ListCtrl_Select_Effects->InsertItem(ListCtrl_Select_Effects->GetItemCount(), wxString::Format("[%s,%s] %s", FORMATTIME(eff->GetStartTimeMS()), FORMATTIME(eff->GetEndTimeMS()), tmpname));
                                    ListCtrl_Select_Effects->SetItemPtrData(id, (wxUIntPtr)eff);
                                }
                            }
                        }
                    }
                }
            }
        }

        ListCtrl_Select_Effects->SortItems(EffectTimeSortFunc, 0);

        if (ListCtrl_Select_Effects->GetItemCount() == 1) {
            ListCtrl_Select_Effects->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
            ScheduleSelectEffects(false);
        }
    }
}

void SelectPanel::SelectEffects()
{
    wxArrayInt effectsSelected;
    for (int i = 0; i < ListCtrl_Select_Effects->GetItemCount(); ++i) {
        if (ListCtrl_Select_Effects->GetItemState(i, wxLIST_STATE_SELECTED) == wxLIST_STATE_SELECTED) {
            effectsSelected.Add(i);
        }
    }

    if (effectsSelected.size() != 0) {
        bool first = true;
        mSequenceElements->UnSelectAllEffects();

        for (auto value : effectsSelected) {
            Effect* eff = (Effect*)ListCtrl_Select_Effects->GetItemData(value);
            // The list holds raw pointers captured when it was populated; an undo
            // or a grid edit since then can have deleted the effect out from under it
            if (eff != nullptr && mSequenceElements->IsValidEffect(eff)) {
                eff->SetSelected(EFFECT_SELECTED);
                if (first) {
                    mainSequencer->PanelEffectGrid->RaiseSelectedEffectChanged(eff, false);
                    mainSequencer->EnsureEffectVisible(eff);
                    first = false;
                }
            }
        }
        mainSequencer->PanelEffectGrid->Refresh();
    }
}

// The list control sends one selected/deselected event per row, so Select All,
// a shift-click range or a click that clears a large selection arrives as a
// burst of events. Apply the final selection once, after the burst.
// SelectEffects leaves keyboard focus on the effect grid; a click in the list
// takes it back to the list, Select All leaves it on the grid for copy/delete.
void SelectPanel::ScheduleSelectEffects(bool focusList)
{
    mFocusListAfterSelect = focusList;
    if (mSelectEffectsPending) {
        return;
    }
    mSelectEffectsPending = true;
    CallAfter([this]() {
        mSelectEffectsPending = false;
        SelectEffects();
        if (mFocusListAfterSelect) {
            ListCtrl_Select_Effects->SetFocus();
        }
    });
}

void SelectPanel::OnButton_Select_RefreshClick(wxCommandEvent& event)
{
#ifdef __LINUX__
    if (!ListCtrl_Select_Effects->GetItemCount()) OnComboBox_Select_EffectDropdown(event); //kludge: compensate for missed evt
#endif
    GetBufferStyles();
    ResetEndTime();
    populateModelsList();
    populateEffectsList();
}

void SelectPanel::OnComboBox_Select_ModelsTextEnter(wxCommandEvent& event)
{
    populateModelsList();
}

void SelectPanel::OnListBox_Select_ModelsSelect(wxCommandEvent& event)
{
    RememberModelSelections();
    populateEffectsList();
}

void SelectPanel::OnButton_Select_Model_AllClick(wxCommandEvent& event)
{
    for (size_t i = 0; i < ListBox_Select_Models->GetCount(); ++i) {
        ListBox_Select_Models->SetSelection(i);
    }
    RememberModelSelections();
    populateEffectsList();
}

void SelectPanel::OnButton_Select_Effect_AllClick(wxCommandEvent& event)
{
    for (int i = 0; i < ListCtrl_Select_Effects->GetItemCount(); ++i) {
        ListCtrl_Select_Effects->SetItemState(i, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    }
    ScheduleSelectEffects(false);
}

void SelectPanel::OnTextCtrl_Select_StartTimeText(wxCommandEvent& event)
{
    populateModelsList();
    populateEffectsList();
}

void SelectPanel::OnTextCtrl_Select_EndTimeText(wxCommandEvent& event)
{
    populateModelsList();
    populateEffectsList();
}

std::pair< int, int > SelectPanel::GetStartAndEndTime()
{
    //convert from string value of seconds to int of milliseconds
    int startTime = (int)std::lround(wxAtof(TextCtrl_Select_StartTime->GetValue()) * 1000.0);
    auto const endText = TextCtrl_Select_EndTime->GetValue();
    int endTime = endText.IsEmpty() ? mainSequencer->PanelTimeLine->GetTimeLength() : (int)std::lround(wxAtof(endText) * 1000.0);
    return std::make_pair(startTime, endTime);
}

void SelectPanel::OnButton_Select_All_TimeClick(wxCommandEvent& event)
{
    TextCtrl_Select_StartTime->SetValue("000.0");
    TextCtrl_Select_EndTime->SetValue(wxString::Format("%05.1f", (mainSequencer->PanelTimeLine->GetTimeLength() / 1000.0)));
}

void SelectPanel::OnComboBox_Select_EffectDropdown(wxCommandEvent& event)
{
    GetEffectTypes();
    GetBufferStyles();
}

void SelectPanel::OnComboBox_Select_BufferStyleSelected(wxCommandEvent& event)
{
    ResetEndTime();
    populateModelsList();
    populateEffectsList();
}

void SelectPanel::OnComboBox_Select_EffectSelected(wxCommandEvent& event)
{
    ResetEndTime();
    populateModelsList();
    populateEffectsList();
}

void SelectPanel::GetEffectTypes()
{
    auto const& types = mSequenceElements->GetAllUsedEffectTypes();
    std::vector<wxString> keys;
    for (std::string const& typ : types) {
        keys.push_back(typ);
    }
    std::sort(keys.begin(), keys.end());
    ComboBox_Select_Effect->Set(keys);
}

void SelectPanel::GetBufferStyles()
{
    std::set<std::string> styles;
    for (int i = 0; i < mSequenceElements->GetElementCount(); i++) {
        Element* el = mSequenceElements->GetElement(i);
        if (el->GetType() == ElementType::ELEMENT_TYPE_TIMING) continue;
        for (int j = 0; j < el->GetEffectLayerCount(); j++) {
            EffectLayer* elay = el->GetEffectLayer(j);
            for (int k = 0; k < elay->GetEffectCount(); k++) {
                styles.insert(elay->GetEffect(k)->GetSetting("B_CHOICE_BufferStyle").empty() ?
                    "Default" : elay->GetEffect(k)->GetSetting("B_CHOICE_BufferStyle"));
            }
        }
        if (el->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
            ModelElement* mel = dynamic_cast<ModelElement*>(el);
            if (mel != nullptr) {
                for (int x = 0; x < mel->GetSubModelAndStrandCount(); x++) {
                    SubModelElement* sme = mel->GetSubModel(x);
                    if (sme != nullptr) {
                        for (size_t j = 0; j < sme->GetEffectLayerCount(); j++) {
                            EffectLayer* elay = sme->GetEffectLayer(j);
                            for (int k = 0; k < elay->GetEffectCount(); k++) {
                                styles.insert(elay->GetEffect(k)->GetSetting("B_CHOICE_BufferStyle").empty() ?
                                    "Default" : elay->GetEffect(k)->GetSetting("B_CHOICE_BufferStyle"));
                            }
                        }
                    }
                }
            }
        }
    }
    auto cur = ComboBox_Select_BufferStyle->GetStringSelection();
    ComboBox_Select_BufferStyle->Clear();
    ComboBox_Select_BufferStyle->Append(_("Any"));
    for (auto const& s : styles) {
        ComboBox_Select_BufferStyle->Append(s);
    }
    if (ComboBox_Select_BufferStyle->FindString(cur) != wxNOT_FOUND) {
        ComboBox_Select_BufferStyle->SetStringSelection(cur);
    } else {
        ComboBox_Select_BufferStyle->SetStringSelection("Any");
    }
}

void SelectPanel::ClearData()
{
    ComboBox_Select_Effect->Clear();
    ListCtrl_Select_Effects->ClearAll();
    ListCtrl_Select_Effects->AppendColumn("", wxLIST_FORMAT_LEFT, 1000);
    ListBox_Select_Models->Clear();
    mUserSelectedModels.clear();
    TextCtrl_Select_StartTime->ChangeValue(wxEmptyString);
    TextCtrl_Select_EndTime->ChangeValue(wxEmptyString);
    ComboBox_Select_BufferStyle->Clear();
    ComboBox_Select_BufferStyle->Append(_("Any"));
    ComboBox_Select_BufferStyle->SetStringSelection("Any");
}

bool SelectPanel::ContainsColor(Effect* eff) const
{
    int const diff = SliderColorSensitivity->GetValue();

    xlColor const search_color = wxColourToXlColor(ColourPickerCtrlSelect->GetColour());

    // if the effect has no colour then process it as white
    if (eff->GetPalette().size() == 0) {
        if (std::abs(search_color.Red() - xlWHITE.Red()) <= diff &&
            std::abs(search_color.Green() - xlWHITE.Green()) <= diff &&
            std::abs(search_color.Blue() - xlWHITE.Blue()) <= diff) {
            return true;
        }
    }
    else {
        for (auto const& color : eff->GetPalette()) {
            if (std::abs(search_color.Red() - color.Red()) <= diff &&
                std::abs(search_color.Green() - color.Green()) <= diff &&
                std::abs(search_color.Blue() - color.Blue()) <= diff) {
                return true;
            }
        }
    }
    return false;
}

bool SelectPanel::MatchesBufferStyle(Effect* eff) const
{
    int idx = ComboBox_Select_BufferStyle->GetSelection();
    if (idx <= 0) return true; // "Any" or nothing selected
    wxString sel = ComboBox_Select_BufferStyle->GetString(idx);
    if (sel.empty() || sel == "Any") return true;
    auto const& style = eff->GetSetting("B_CHOICE_BufferStyle");
    return (style.empty() ? "Default" : style) == sel.ToStdString();
}

void SelectPanel::OnColourPickerCtrlSelectColourChanged(wxColourPickerEvent& event)
{
    SliderColorSensitivity->SetValue(0);
    populateModelsList();
    populateEffectsList();
}

void SelectPanel::OnSliderColorSensitivityCmdSliderUpdated(wxScrollEvent& event)
{
    populateModelsList();
    populateEffectsList();
}

void SelectPanel::OnButton_Select_All_ColorClick(wxCommandEvent& event)
{
    ColourPickerCtrlSelect->SetColour(*wxBLACK);
    SliderColorSensitivity->SetValue(255);
    populateModelsList();
    populateEffectsList();
}

void SelectPanel::OnListCtrl_Select_EffectsItemSelect(wxListEvent& event)
{
    ScheduleSelectEffects(true);
}

void SelectPanel::OnListCtrl_Select_EffectsItemDeselect(wxListEvent& event)
{
    ScheduleSelectEffects(true);
}
