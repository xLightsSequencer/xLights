/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

//(*InternalHeaders(EffectTreeDialog)
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include <wx/busyinfo.h>
#include <wx/dcmemory.h>
#include <wx/utils.h>
#include <wx/artprov.h>

#include "EffectTreeDialog.h"
#include "xLightsApp.h"
#include "shared/utils/wxUtilities.h"
#include "render/SequenceMedia.h"
#include <fstream>
#include <set>
#include "xLightsMain.h"
#include "xLightsVersion.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "xLightsVersion.h"
#include "utils/ExternalHooks.h"
#include "XmlSerializer/FileSerializingVisitor.h"

#include <log.h>

wxDEFINE_EVENT(EVT_EFFTREEDROP, wxCommandEvent);

// Menu Constants
const long EffectTreeDialog::ID_GRID_MNU_SORT_ASC = wxNewId();
const long EffectTreeDialog::ID_GRID_MNU_SORT_ALL_ASC = wxNewId();

//(*IdInit(EffectTreeDialog)
const wxWindowID EffectTreeDialog::ID_TREECTRL1 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON11 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON9 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON10 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON12 = wxNewId();
const wxWindowID EffectTreeDialog::ID_STATICBITMAP_GIF = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON6 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON7 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON2 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON4 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON1 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON8 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON3 = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON5 = wxNewId();
const wxWindowID EffectTreeDialog::ID_TEXTCTRL_SEARCH = wxNewId();
const wxWindowID EffectTreeDialog::ID_BUTTON_SEARCH = wxNewId();
const wxWindowID EffectTreeDialog::ID_TIMER_GIF = wxNewId();
const wxWindowID EffectTreeDialog::ID_BTN_POSITION = wxNewId();
const wxWindowID EffectTreeDialog::ID_BTN_LAYERS = wxNewId();
const wxWindowID EffectTreeDialog::ID_STATICTEXT_APPLY = wxNewId();
const wxWindowID EffectTreeDialog::ID_SCROLLEDWINDOW1 = wxNewId();
//*)

BEGIN_EVENT_TABLE(EffectTreeDialog,wxPanel)
	//(*EventTable(EffectTreeDialog)
	//*)
    EVT_COMMAND(wxID_ANY, EVT_EFFTREEDROP, EffectTreeDialog::OnDropEffect)
END_EVENT_TABLE()

#define MIN_PREVIEW_SIZE 64
#define MAX_PREVIEW_SIZE 256
#define GIF_DELAY 50

EffectTreeDialog::EffectTreeDialog(wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size,long style)
{
	//(*Initialize(EffectTreeDialog)
	wxBoxSizer* BoxSizer2;
	wxBoxSizer* BoxSizer3;
	wxFlexGridSizer* FlexGridSizer1;
	wxFlexGridSizer* FlexGridSizer2;
	wxFlexGridSizer* FlexGridSizer3;
	wxFlexGridSizer* FlexGridSizerContent;
	wxGridSizer* BoxSizer1;

	Create(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, style, _T("wxID_ANY"));
	FlexGridSizer1 = new wxFlexGridSizer(1, 1, 0, 0);
	FlexGridSizer1->AddGrowableCol(0);
	FlexGridSizer1->AddGrowableRow(0);
	ScrolledWindow1 = new wxScrolledWindow(this, ID_SCROLLEDWINDOW1, wxDefaultPosition, wxDefaultSize, wxVSCROLL|wxHSCROLL, _T("ID_SCROLLEDWINDOW1"));
	FlexGridSizer1->Add(ScrolledWindow1, 1, wxEXPAND, 0);
	FlexGridSizerContent = new wxFlexGridSizer(0, 1, 0, 0);
	FlexGridSizerContent->AddGrowableCol(0);
	FlexGridSizerContent->AddGrowableRow(0);
	FlexGridSizer2 = new wxFlexGridSizer(0, 3, 0, 0);
	FlexGridSizer2->AddGrowableCol(0);
	FlexGridSizer2->AddGrowableRow(0);
	TreeCtrl1 = new wxTreeCtrl(ScrolledWindow1, ID_TREECTRL1, wxDefaultPosition, wxDefaultSize, wxTR_DEFAULT_STYLE, wxDefaultValidator, _T("ID_TREECTRL1"));
	TreeCtrl1->SetMinSize(wxDLG_UNIT(this,wxSize(80,-1)));
	TreeCtrl1->SetToolTip(_("The numbers after a preset are its layers and its length."));
	FlexGridSizer2->Add(TreeCtrl1, 1, wxALL|wxEXPAND, 5);
	BoxSizer3 = new wxBoxSizer(wxVERTICAL);
	Button_Top = new wxButton(ScrolledWindow1, ID_BUTTON11, _T("^^"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(15,-1)), 0, wxDefaultValidator, _T("ID_BUTTON11"));
	Button_Top->SetToolTip(_("Move to the top of its group"));
	BoxSizer3->Add(Button_Top, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	Button_MoveUp = new wxButton(ScrolledWindow1, ID_BUTTON9, _T("^"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(15,-1)), 0, wxDefaultValidator, _T("ID_BUTTON9"));
	Button_MoveUp->SetToolTip(_("Move up"));
	BoxSizer3->Add(Button_MoveUp, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	Button_MoveDown = new wxButton(ScrolledWindow1, ID_BUTTON10, _("v"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(15,-1)), 0, wxDefaultValidator, _T("ID_BUTTON10"));
	Button_MoveDown->SetToolTip(_("Move down"));
	BoxSizer3->Add(Button_MoveDown, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	Button_Bottom = new wxButton(ScrolledWindow1, ID_BUTTON12, _("vv"), wxDefaultPosition, wxDLG_UNIT(this,wxSize(15,-1)), 0, wxDefaultValidator, _T("ID_BUTTON12"));
	Button_Bottom->SetToolTip(_("Move to the bottom of its group"));
	BoxSizer3->Add(Button_Bottom, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	FlexGridSizer2->Add(BoxSizer3, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
	FlexGridSizer3 = new wxFlexGridSizer(5, 1, 0, 0);
	FlexGridSizer3->AddGrowableCol(0);
	FlexGridSizer3->AddGrowableRow(0);
	StaticBitmapGif = new wxStaticBitmap(ScrolledWindow1, ID_STATICBITMAP_GIF, wxNullBitmap, wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICBITMAP_GIF"));
	FlexGridSizer3->Add(StaticBitmapGif, 1, wxALL|wxALIGN_CENTER_HORIZONTAL, 5);
	StaticTextApplyLabel = new wxStaticText(ScrolledWindow1, ID_STATICTEXT_APPLY, _("Apply preset as:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_APPLY"));
	FlexGridSizer3->Add(StaticTextApplyLabel, 0, wxALL|wxALIGN_LEFT, 5);
	wxBoxSizer* BoxSizerRadio = new wxBoxSizer(wxHORIZONTAL);
	btPosition = new wxRadioButton(ScrolledWindow1, ID_BTN_POSITION, _("Relative"), wxDefaultPosition, wxDefaultSize, wxRB_GROUP, wxDefaultValidator, _T("ID_BTN_POSITION"));
	btPosition->SetValue(true);
	btPosition->SetToolTip(_("Paste effects at the drop row, ignoring layer structure."));
	BoxSizerRadio->Add(btPosition, 0, wxALL|wxALIGN_CENTER_VERTICAL, 5);
	btLayers = new wxRadioButton(ScrolledWindow1, ID_BTN_LAYERS, _("Using Layers"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BTN_LAYERS"));
	btLayers->SetToolTip(_("Paste effects preserving layer structure."));
	BoxSizerRadio->Add(btLayers, 0, wxALL|wxALIGN_CENTER_VERTICAL, 5);
	FlexGridSizer3->Add(BoxSizerRadio, 0, wxALL|wxEXPAND, 0);
	BoxSizer1 = new wxGridSizer(4, 2, 0, 0);
	btApply = new wxButton(ScrolledWindow1, ID_BUTTON6, _("&Apply Preset"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON6"));
	btApply->SetToolTip(_("Apply the selected effect Preset."));
	BoxSizer1->Add(btApply, 0, wxALL|wxEXPAND, 5);
	btAddGroup = new wxButton(ScrolledWindow1, ID_BUTTON7, _("Add &Group"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON7"));
	btAddGroup->SetToolTip(_("Add effect preset group."));
	BoxSizer1->Add(btAddGroup, 0, wxALL|wxEXPAND, 5);
	btUpdate = new wxButton(ScrolledWindow1, ID_BUTTON2, _("&Update Preset"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON2"));
	btUpdate->SetToolTip(_("Update the selected effect preset to reflect current effect settings."));
	BoxSizer1->Add(btUpdate, 0, wxALL|wxEXPAND, 5);
	btDelete = new wxButton(ScrolledWindow1, ID_BUTTON4, _("&Delete"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON4"));
	btDelete->SetToolTip(_("Delete currently selected effect preset."));
	BoxSizer1->Add(btDelete, 0, wxALL|wxEXPAND, 5);
	btNewPreset = new wxButton(ScrolledWindow1, ID_BUTTON1, _("&New Preset"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON1"));
	btNewPreset->SetToolTip(_("Create New Effect Preset from current settings."));
	BoxSizer1->Add(btNewPreset, 0, wxALL|wxEXPAND, 5);
	btImport = new wxButton(ScrolledWindow1, ID_BUTTON8, _("&Import"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON8"));
	btImport->SetToolTip(_("Import presets from another file."));
	BoxSizer1->Add(btImport, 0, wxALL|wxEXPAND, 5);
	btRename = new wxButton(ScrolledWindow1, ID_BUTTON3, _("&Rename"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON3"));
	btRename->SetToolTip(_("Rename currently selected effect preset."));
	BoxSizer1->Add(btRename, 0, wxALL|wxEXPAND, 5);
	btExport = new wxButton(ScrolledWindow1, ID_BUTTON5, _("Export"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON5"));
	BoxSizer1->Add(btExport, 0, wxALL|wxEXPAND, 5);
	FlexGridSizer3->Add(BoxSizer1, 1, wxALL|wxEXPAND, 5);
	BoxSizer2 = new wxBoxSizer(wxHORIZONTAL);
	TextCtrl1 = new wxTextCtrl(ScrolledWindow1, ID_TEXTCTRL_SEARCH, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER, wxDefaultValidator, _T("ID_TEXTCTRL_SEARCH"));
	BoxSizer2->Add(TextCtrl1, 1, wxRIGHT|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 3);
	ETButton1 = new wxButton(ScrolledWindow1, ID_BUTTON_SEARCH, _("Search"), wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT, wxDefaultValidator, _T("ID_BUTTON_SEARCH"));
	BoxSizer2->Add(ETButton1, 0, wxRIGHT|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 0);
	FlexGridSizer3->Add(BoxSizer2, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer2->Add(FlexGridSizer3, 1, wxALL|wxEXPAND, 5);
	FlexGridSizerContent->Add(FlexGridSizer2, 1, wxALL|wxEXPAND, 5);
	ScrolledWindow1->SetSizer(FlexGridSizerContent);
	SetSizer(FlexGridSizer1);
	TimerGif.SetOwner(this, ID_TIMER_GIF);

	Connect(ID_TREECTRL1, wxEVT_COMMAND_TREE_BEGIN_DRAG, (wxObjectEventFunction)&EffectTreeDialog::OnTreeCtrl1BeginDrag);
	Connect(ID_TREECTRL1, wxEVT_COMMAND_TREE_ITEM_ACTIVATED, (wxObjectEventFunction)&EffectTreeDialog::OnTreeCtrl1ItemActivated);
	Connect(ID_TREECTRL1, wxEVT_COMMAND_TREE_ITEM_RIGHT_CLICK, (wxObjectEventFunction)&EffectTreeDialog::OnTreeCtrl1ItemRightClick);
	Connect(ID_TREECTRL1, wxEVT_COMMAND_TREE_SEL_CHANGED, (wxObjectEventFunction)&EffectTreeDialog::OnTreeCtrl1SelectionChanged);
	Connect(ID_TREECTRL1, wxEVT_COMMAND_TREE_KEY_DOWN, (wxObjectEventFunction)&EffectTreeDialog::OnTreeCtrl1KeyDown);
	Connect(ID_BUTTON11, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnButton_TopClick);
	Connect(ID_BUTTON9, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnButton_MoveUpClick);
	Connect(ID_BUTTON10, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnButton_MoveDownClick);
	Connect(ID_BUTTON12, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnButton_BottomClick);
	Connect(ID_BUTTON6, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnbtApplyClick);
	Connect(ID_BUTTON7, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnbtAddGroupClick);
	Connect(ID_BUTTON2, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnbtUpdateClick);
	Connect(ID_BUTTON4, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnbtDeleteClick);
	Connect(ID_BUTTON1, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnbtNewPresetClick);
	Connect(ID_BUTTON8, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnbtImportClick);
	Connect(ID_BUTTON3, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnbtRenameClick);
	Connect(ID_BUTTON5, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnbtExportClick);
	Connect(ID_TEXTCTRL_SEARCH, wxEVT_COMMAND_TEXT_ENTER, (wxObjectEventFunction)&EffectTreeDialog::OnTextCtrl1TextEnter);
	Connect(ID_BUTTON_SEARCH, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&EffectTreeDialog::OnETButton1Click);
	Connect(ID_TIMER_GIF, wxEVT_TIMER, (wxObjectEventFunction)&EffectTreeDialog::OnTimerGifTrigger);
	Connect(ID_BTN_POSITION, wxEVT_RADIOBUTTON, (wxObjectEventFunction)&EffectTreeDialog::OnBtnPositionClick);
	Connect(ID_BTN_LAYERS, wxEVT_RADIOBUTTON, (wxObjectEventFunction)&EffectTreeDialog::OnBtnLayersClick);
	//*)

    Connect(wxEVT_SHOW, (wxObjectEventFunction)&EffectTreeDialog::OnShow);

    treeRootID = TreeCtrl1->AddRoot("Effect Presets");
    xLightParent = xLightsApp::GetFrame();

    EffectTreeDialogTextDropTarget* effDropTarget = new EffectTreeDialogTextDropTarget(this, TreeCtrl1, "EffectPresetOrGroup");
    TreeCtrl1->SetDropTarget(effDropTarget);

    // Get the optimal preview size based on current panel size
    int previewSize = GetOptimalPreviewSize();

    // Set size for bitmap widget and blank image to optimal size so the dialog
    // doesn't jump around when first preset is loaded
    StaticBitmapGif->SetSize(wxSize(previewSize, previewSize));
    _blankGIFImage = BlankPreview(previewSize);
    StaticBitmapGif->SetBitmap(*_blankGIFImage.get());

    StaticBitmapGif->SetMinSize(wxSize(previewSize, previewSize));
    StaticBitmapGif->SetMaxSize(FromDIP(wxSize(MAX_PREVIEW_SIZE, MAX_PREVIEW_SIZE)));

    ScrolledWindow1->SetMinSize(FromDIP(wxSize(50, 50)));
    ScrolledWindow1->SetScrollRate(FromDIP(10), FromDIP(10));
    ScrolledWindow1->FitInside();

    Layout();

    ValidateWindow();
}

EffectTreeDialog::~EffectTreeDialog()
{
    TimerGif.Stop();
    StaticBitmapGif->SetBitmap(wxNullBitmap);

    //(*Destroy(EffectTreeDialog)
    //*)
}

void EffectTreeDialog::OnShow(wxShowEvent& event)
{
    if (IsBeingDeleted())
        return;
    if (event.IsShown()) {
        if (gifImage && gifImage->IsOk())
            TimerGif.Start(GIF_DELAY);
    } else {
        TimerGif.Stop();
    }
    event.Skip();
}

void EffectTreeDialog::ClearItems()
{
    _rebuildingTree = true;
    TreeCtrl1->UnselectAll();
    TreeCtrl1->DeleteChildren(treeRootID);
    _rebuildingTree = false;
    _baseRootID = wxTreeItemId();
    _basePresetManager.Reset();
    ValidateWindow();
}

void EffectTreeDialog::InitItems(EffectPresetManager& manager)
{
    _presetManager = &manager;

    _effectsFixed = _presetManager->FixRgbEffects();

    if (_effectsFixed) {
        wxMessageBox("Preset and Group names have been auto corrected to avoid naming collisions and illegal characters in the group/preset name. You will need to Save on the Layout Tab to persist these changes.", "Presets and Groups Updated", wxICON_INFORMATION);
        EffectsFileDirty();
    }

    _rebuildingTree = true;
    TreeCtrl1->DeleteChildren(treeRootID);
    _rebuildingTree = false;
    _baseRootID = wxTreeItemId();
    _basePresetManager.Reset();

    // Load presets from base show folder if one is configured
    std::string baseDir = xLightParent->GetOutputManager()->GetBaseShowDir();
    if (!baseDir.empty()) {
        wxFileName basePresetsFile;
        basePresetsFile.AssignDir(baseDir);
        basePresetsFile.SetFullName(_(XLIGHTS_PRESETS_FILE));
        if (_basePresetManager.LoadJsonFile(basePresetsFile.GetFullPath().ToStdString()) &&
            !_basePresetManager.GetRoot().GetChildren().empty()) {
            _baseRootID = TreeCtrl1->AppendItem(treeRootID, "From Base", -1, -1,
                new MyTreeItemData(&_basePresetManager.GetRoot()));
            TreeCtrl1->SetItemHasChildren(_baseRootID);
            TreeCtrl1->SetItemBold(_baseRootID, true);
            AddTreeElementsRecursive(_basePresetManager.GetRoot(), _baseRootID);
        }
    }

    TreeCtrl1->SetItemData(treeRootID, new MyTreeItemData(&_presetManager->GetRoot()));
    AddTreeElementsRecursive(_presetManager->GetRoot(), treeRootID);

    // Purge preview gifs that are invalid
    PurgeDanglingGifs();

    TreeCtrl1->Expand(treeRootID);
    if (_baseRootID.IsOk()) {
        TreeCtrl1->Expand(_baseRootID);
    }

    ValidateWindow();
}

void EffectTreeDialog::AddTreeElementsRecursive(EffectPresetGroup& group, wxTreeItemId curGroupID)
{
    for (const auto& child : group.GetChildren()) {
        wxString name = child->GetName();
        if (name.IsEmpty()) continue;

        if (child->IsGroup()) {
            wxTreeItemId nextGroupID = TreeCtrl1->AppendItem(curGroupID, name, -1, -1,
                new MyTreeItemData(child.get()));
            TreeCtrl1->SetItemHasChildren(nextGroupID);
            AddTreeElementsRecursive(static_cast<EffectPresetGroup&>(*child), nextGroupID);
        } else {
            EffectPreset* preset = static_cast<EffectPreset*>(child.get());
            wxString displayName = name + " [" + ParseLayers(name, preset->GetSettings()) + ", " + ParseDuration(name, preset->GetSettings()) + "ms]";
            TreeCtrl1->AppendItem(curGroupID, displayName, -1, -1, new MyTreeItemData(child.get()));
        }
    }
}

// Not HasChildren(): the tree can drop that flag from a group that is empty.
bool EffectTreeDialog::IsGroupItem(const wxTreeItemId& id) const
{
    if (!id.IsOk()) {
        return false;
    }
    auto* data = static_cast<MyTreeItemData*>(TreeCtrl1->GetItemData(id));
    return id == treeRootID || (data != nullptr && data->IsGroup());
}

bool EffectTreeDialog::IsInBaseSection(wxTreeItemId id) const
{
    if (!_baseRootID.IsOk() || !id.IsOk())
        return false;
    wxTreeItemId current = id;
    while (current.IsOk() && current != treeRootID) {
        if (current == _baseRootID)
            return true;
        current = TreeCtrl1->GetItemParent(current);
    }
    return false;
}

void EffectTreeDialog::PromptAndSaveBasePresets()
{
    std::string baseDir = xLightParent->GetOutputManager()->GetBaseShowDir();
    if (baseDir.empty())
        return;

    if (wxMessageBox("Save changes to base show folder presets?", "Base Show Folder Presets",
                     wxYES_NO | wxICON_QUESTION, this) != wxYES)
        return;

    wxFileName f;
    f.AssignDir(baseDir);
    f.SetFullName(_(XLIGHTS_PRESETS_FILE));
    if (!_basePresetManager.SaveJsonFile(f.GetFullPath().ToStdString())) {
        DisplayError(wxString::Format("Unable to save presets to %s", f.GetFullPath()), this);
    }
}

void EffectTreeDialog::ApplyEffect(bool dblClick)
{
    wxTreeItemId itemID = TreeCtrl1->GetSelection();
    if (!itemID.IsOk())
    {
         DisplayError(_("No effect selected."), this);
    }
    else if (IsGroupItem(itemID))
    {
        if (dblClick)
        {
            TreeCtrl1->Toggle(itemID);
        }
        else
        {
            DisplayError(_("An effect group can not be applied."), this);
        }
    }
    else
    {
        MyTreeItemData *item = (MyTreeItemData *)TreeCtrl1->GetItemData(itemID);
        if ( item != nullptr )
        {
            EffectPreset* preset = item->AsPreset();
            if (preset != nullptr && !preset->GetSettings().empty())
            {
                wxString settings = preset->GetSettings();
                xLightParent->ApplyEffectsPreset(settings, preset->GetXLightsVersion(), _layerMode);
            }
        }
    }
}

void EffectTreeDialog::OnbtApplyClick(wxCommandEvent& event)
{
    ApplyEffect();
    ValidateWindow();
}

bool EffectTreeDialog::PromptForName(wxWindow* parent, wxString& name, bool isNew, bool isGroup)
{
    std::string promptType = isGroup ? "Group" : "Effect Preset";
    wxString prompt = wxString::Format(isNew ? "Enter New %s Name" : "Enter %s Name", promptType);

    wxTextEntryDialog dialog(/*this*/ parent,prompt,_("Name"));
    int DlgResult;
    bool ok;
    do
    {
        ok=true;
        dialog.SetValue(name);
        DlgResult=dialog.ShowModal();
        if (DlgResult == wxID_OK)
        {
            // validate inputs
            name = dialog.GetValue();
            name.Trim();

            std::string forbiddenChars = wxFileName::GetForbiddenChars(wxPATH_WIN);
            bool hasForbiddenChar = false;
            for (const auto& illegalChar : forbiddenChars) {
                if (name.Contains(illegalChar)) {
                    hasForbiddenChar = true;
                    break;
                }
            }

            wxTreeItemId selectedItem = TreeCtrl1->GetSelection();
            MyTreeItemData *selectedItemData = (MyTreeItemData *)TreeCtrl1->GetItemData(selectedItem);

            bool nameCollission = false;
            if ((selectedItem == treeRootID || selectedItemData->IsGroup()) && isNew) {
                // adding new group/presest to root or existing group
                nameCollission = NameCollissionInGroup(selectedItem, name);
            } else {
                // renaming existing group/preset OR preset selected and adding new group/preset to current branch
                nameCollission = NameCollissionInGroup(TreeCtrl1->GetItemParent(selectedItem), name);
            }

            if (name.IsEmpty() || hasForbiddenChar || nameCollission) {
                wxString errorMsg = wxString::Format("%s name may not be empty, must be unique within the current group/root of your 'Effect Presets', and cannot contain any of the following characters '%s'.", promptType, forbiddenChars);

                ok=false;
                DisplayError(errorMsg);
            }
        }
    }
    while (DlgResult == wxID_OK && !ok);
    return (DlgResult == wxID_OK );
}
void EffectTreeDialog::OnbtNewPresetClick(wxCommandEvent& event)
{
    wxTreeItemId itemID = TreeCtrl1->GetSelection();
    wxTreeItemId parentID;
    MyTreeItemData *parentData;

    if (!itemID.IsOk())
    {
        DisplayError(_("A preset cannot be added at the currently selected location"), this);
        ValidateWindow();
        return;
    }

    wxString name;
    if (!PromptForName(this, name, true, false)) return;

    MyTreeItemData *itemData = (MyTreeItemData *)TreeCtrl1->GetItemData(itemID);
    if (itemData->IsGroup())
    {
        parentID = itemID;
        parentData = itemData;
    }
    else
    {
        parentID = TreeCtrl1->GetItemParent(itemID);
        parentData = (MyTreeItemData *)TreeCtrl1->GetItemData(parentID);
    }

    EffectPresetGroup* parentGroup = parentData->AsGroup();
    EffectPreset* newPreset = xLightParent->CreateEffectPreset(parentGroup, name.ToStdString(), !_layerMode);
    name += " [" + ParseLayers(name, newPreset->GetSettings()) + ", " + ParseDuration(name, newPreset->GetSettings()) + "ms]";
    wxTreeItemId newitemID = TreeCtrl1->AppendItem(parentID, name, -1,-1, new MyTreeItemData(newPreset));
    TreeCtrl1->Expand(parentID);
    TreeCtrl1->SelectItem(newitemID, true);
    TreeCtrl1->EnsureVisible(newitemID);
    GenerateGifImage(newitemID, true);
    if (IsInBaseSection(newitemID))
        PromptAndSaveBasePresets();
    else
        EffectsFileDirty();
    ValidateWindow();
}

// Presets saved before the LAYER: token existed (pre-2021, CopyFormat1
// PASTE_BY_CELL era) carry no marker of their original Relative/Using
// Layers intent at all. There's no way to recover that intent exactly,
// but EffectsGrid::Paste's old-format "Using Layers" branch already
// treats every distinct row value in the blob as a separate layer of
// the drop target -- i.e. a multi-row legacy capture (e.g. a combo
// effect stacking two effects on one element) is only meaningful when
// applied that way. Single-row legacy captures are unaffected either
// way, since there's nothing to stack. Used as the last-resort guess in
// IsPresetRelative.
static int CountDistinctLegacyEffectRows(const std::string& settings)
{
    std::set<int> rows;
    wxArrayString lines = wxSplit(settings, '\n');
    for (auto& line : lines)
    {
        if (line.IsEmpty()) continue;
        wxArrayString f = wxSplit(line, '\t');
        if (f.size() < 6) continue;
        if (f[0] == "CopyFormat1" || f[0] == "CopyFormatAC" || f[0] == "None") continue;
        if (f.size() > 7 && f[7] == "TIMING_EFFECT") continue;
        rows.insert(wxAtoi(f[5]));
    }
    return (int)rows.size();
}

// Whether the preset's blob makes an explicit, authoritative claim about
// its mode: RELATIVE means Relative, LAYER: (with no RELATIVE) means Using
// Layers. A pre-LAYER: legacy preset makes no claim either way -- for a
// single-row/single-effect capture the mode is moot anyway (nothing to
// spread or stack), so there's nothing true to report. Used for the "R"
// suffix ParseLayers appends to the displayed layer count, which should
// only ever assert a fact the blob actually recorded.
static bool HasExplicitRelativeMarker(const wxString& settings)
{
    return settings.Contains("\tRELATIVE");
}

// Whether a preset would apply as Relative if applied right now -- same
// three cases as above, but a legacy preset with no explicit marker still
// needs *some* default for the radio buttons, so this falls back to the
// row-count guess (see CountDistinctLegacyEffectRows) instead of leaving it
// unresolved. Drives the tree-selection auto-detect
// (OnTreeCtrl1SelectionChanged); NOT for display -- see
// HasExplicitRelativeMarker for that.
static bool IsPresetRelative(const wxString& settings)
{
    if (HasExplicitRelativeMarker(settings)) return true;
    if (settings.Contains("\tLAYER:")) return false;
    return CountDistinctLegacyEffectRows(settings.ToStdString()) <= 1;
}

wxString EffectTreeDialog::ParseLayers(wxString name, wxString settings)
{
    if (settings == "") return "0";

    //static 
    //logger_base.debug("Name: %s", (const char *)name.c_str());
    //logger_base.debug("Settings: %s", (const char *)settings.c_str());
    int res = 0;
    bool ac = false;
    // Extra empty layer rows the preset's saved lasso selection spanned above
    // its first actual effect row (see ANCHOR_ROW: in
    // MainSequencer::GetSelectedEffectsData) -- surfaced so a mis-drawn
    // selection at save time is visible instead of silently causing a
    // dropped layer on a later "Using Layers" paste.
    int leadingEmpty = 0;

    if (settings.Contains("\t"))
    {
        int start = 9999;
        int end = -1;
        int anchorRow = -1;

        wxArrayString all_efdata = wxSplit(settings, '\n');

        bool cf1 = false;
        for (size_t i = 0; i < all_efdata.size(); i++)
        {
            //logger_base.debug("    %d: %s", i, (const char *)all_efdata[i].c_str());

            wxArrayString efdata = wxSplit(all_efdata[i], '\t');

            if (efdata.size() > 0)
            {
                if (efdata[0] == "CopyFormat1")
                {
                    cf1 = true;
                    for (size_t fi = 1; fi < efdata.size(); fi++)
                    {
                        if (efdata[fi].StartsWith("ANCHOR_ROW:"))
                        {
                            anchorRow = wxAtoi(efdata[fi].Mid(11));
                            break;
                        }
                    }
                }
                else if (efdata[0] == "CopyFormatAC")
                {
                    ac = true;
                    start = wxAtoi(efdata[7]);
                    end = wxAtoi(efdata[8]);
                    break;
                }
                else
                {
                    if (cf1 && efdata.size() > 5 && efdata[0] != "CopyFormat1" && efdata[0] != "None")
                    {
                        int row = wxAtoi(efdata[5]);
                        if (row < start) start = row;
                        if (row > end) end = row;
                        //logger_base.debug("        row: %d start: %d end: %d", row, start, end);
                    }
                    else if (!cf1 && efdata.size() > 2 && efdata[0] != "None")
                    {
                        int row = wxAtoi(efdata[efdata.size() - 2]);
                        if (row < start) start = row;
                        if (row > end) end = row;
                        //logger_base.debug("        row: %d start: %d end: %d", row, start, end);
                    }
                }
            }
        }

        if (end != -1)
        {
            res = end - start + 1;
            if (anchorRow >= 0 && start > anchorRow)
            {
                leadingEmpty = start - anchorRow;
            }
        }
    }
    else
    {
        // effect1,effect2,blend,settings ...
        wxArrayString efdata = wxSplit(settings, ',');
        if (efdata.size() < 2) return "0";
        if (efdata[0] != "None") res++;
        if (efdata[1] != "None") res++;
    }

    //logger_base.debug("    **** %d", res);

    wxString countStr = (leadingEmpty > 0) ? wxString::Format("%d+%d", leadingEmpty, res) : wxString::Format("%d", res);

    if (ac)
    {
        return countStr + " - AC";
    }
    else
    {
        if (HasExplicitRelativeMarker(settings))
            countStr += "R";
        return countStr;
    }
}

wxString StripLayers(wxString s)
{
    wxString res = s;
    if (s.EndsWith("]"))
    {
        res = s.BeforeLast('[');
        if (res.EndsWith(" "))
        {
            res = res.BeforeLast(' ');
        }
    }

    return res;
}

wxString EffectTreeDialog::ParseDuration(wxString name, wxString settings)
{
    if (settings == "") return "0";

    //static 
    //logger_base.debug("Name: %s", (const char *)name.c_str());
    //logger_base.debug("Settings: %s", (const char *)settings.c_str());
    int minstart = 99999999;
    int maxend = -99999999;

    if (settings.Contains("\t"))
    {
        wxArrayString all_efdata = wxSplit(settings, '\n');

        for (size_t i = 0; i < all_efdata.size(); i++)
        {
            //logger_base.debug("    %d: %s", i, (const char *)all_efdata[i].c_str());

            wxArrayString efdata = wxSplit(all_efdata[i], '\t');

            if (efdata.size() > 0)
            {
                if (efdata[0] == "CopyFormat1")
                {
                    // nothing to do
                }
                else if (efdata.size() > 10 && efdata[0] == "CopyFormatAC")
                {
                    int start = wxAtoi(efdata[9]);
                    int end = wxAtoi(efdata[10]);
                    minstart = std::min(start, minstart);
                    maxend = std::max(end, maxend);
                    break;
                }
                else
                {
                    if (efdata.size() > 4 && efdata[0] != "CopyFormat1" && efdata[0] != "None")
                    {
                        int start = wxAtoi(efdata[3]);
                        int end = wxAtoi(efdata[4]);
                        minstart = std::min(start, minstart);
                        maxend = std::max(end, maxend);
                    }
                    else if (efdata[0] != "None")
                    {
                        wxASSERT(false);
                    }
                }
            }
        }
    }
    else
    {
        // effect1,effect2,blend,settings ...
        wxArrayString efdata = wxSplit(settings, ',');
        if (efdata.size() < 5) return "0";
        minstart = wxAtoi(efdata[3]);
        maxend = wxAtoi(efdata[4]);
    }

    if (minstart == 99999999) return "0";

    return wxString::Format("%d", maxend - minstart);
}

void EffectTreeDialog::OnbtUpdateClick(wxCommandEvent& event)
{
    wxTreeItemId itemID = TreeCtrl1->GetSelection();

    if (!itemID.IsOk() || IsGroupItem(itemID))
    {
        wxMessageBox(_("You cannot store an effect on the selected item."), _("Effect Presets"));
        ValidateWindow();
        return;
    }
    const wxString name(TreeCtrl1->GetItemText(itemID));
    if (wxMessageBox(wxString::Format(_("Replace the preset \"%s\" with the selected effects?"), StripLayers(name)), _("Update Preset"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) {
        return;
    }
    MyTreeItemData *selData = (MyTreeItemData *)TreeCtrl1->GetItemData(itemID);
    EffectPreset* preset = selData->AsPreset();

    xLightParent->UpdateEffectPreset(preset, !_layerMode);

    TreeCtrl1->SetItemText(itemID, StripLayers(name) + " [" + ParseLayers(StripLayers(name), preset->GetSettings()) + ", " + ParseDuration(StripLayers(name), preset->GetSettings()) + "ms]");

    if (IsInBaseSection(itemID))
        PromptAndSaveBasePresets();
    else
        EffectsFileDirty();
    ValidateWindow();

    GenerateGifImage(itemID, true);
}

void EffectTreeDialog::OnbtRenameClick(wxCommandEvent& event)
{
    wxTreeItemId itemID = TreeCtrl1->GetSelection();
    if (!itemID.IsOk())
    {
        DisplayError(_("You cannot rename this item"), this);
        ValidateWindow();
        return;
    }

    MyTreeItemData *itemData= (MyTreeItemData *)TreeCtrl1->GetItemData(itemID);
    EffectPresetItem* item = itemData->GetItem();

    wxString newName = item->GetName();
    if (!PromptForName(this, newName, false, itemData->IsGroup())) return;

    DeleteGifImage(itemID);

    _presetManager->RenameItem(item, newName.ToStdString());
    if (!itemData->IsGroup())
    {
        EffectPreset* preset = itemData->AsPreset();
        newName += " [" + ParseLayers(newName, preset->GetSettings()) + ", " + ParseDuration(newName, preset->GetSettings()) + "ms]";
    }

    TreeCtrl1->SetItemText(itemID, newName);
    GenerateGifImage(itemID, true);
    if (IsInBaseSection(itemID))
        PromptAndSaveBasePresets();
    else
        EffectsFileDirty();
    ValidateWindow();
}

void EffectTreeDialog::DeleteSelectedItem()
{
    wxTreeItemId selected = TreeCtrl1->GetSelection();
    if (selected.IsOk() && selected != treeRootID && selected != _baseRootID) {
        MyTreeItemData* data = (MyTreeItemData*)TreeCtrl1->GetItemData(selected);
        const wxString name = data->GetItem()->GetName();
        const wxString question = data->IsGroup() ? wxString::Format(_("Delete the group \"%s\" and everything in it?"), name)
                                                                       : wxString::Format(_("Delete the preset \"%s\"?"), name);
        if (wxMessageBox(question, _("Delete"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) {
            return;
        }
    }

    std::lock_guard<std::mutex> lock(preset_mutex);

    wxTreeItemId itemID = TreeCtrl1->GetSelection();
    wxTreeItemId parentID;

    if (!itemID.IsOk() || itemID == treeRootID || itemID == _baseRootID) {
        DisplayError(_("You cannot delete this item"), this);
        ValidateWindow();
        return;
    }

    if (IsGroupItem(itemID)) {
        DeleteGifsRecursive(itemID);
    } else {
        DeleteGifImage(itemID);
    }

    MyTreeItemData* selData = (MyTreeItemData*)TreeCtrl1->GetItemData(itemID);
    EffectPresetItem* item = selData->GetItem();
    bool wasInBase = IsInBaseSection(itemID);

    TreeCtrl1->Delete(itemID);
    _presetManager->Remove(item);
    if (wasInBase)
        PromptAndSaveBasePresets();
    else
        EffectsFileDirty();
    ValidateWindow();
}

void EffectTreeDialog::OnbtDeleteClick(wxCommandEvent& event)
{
    DeleteSelectedItem();
}

void EffectTreeDialog::OnbtAddGroupClick(wxCommandEvent& event)
{
    wxTreeItemId itemID = TreeCtrl1->GetSelection();
    wxTreeItemId parentID;
    MyTreeItemData *parentData;

	if (!itemID.IsOk())
    {
        DisplayError(_("A group cannot be added at the currently selected location"), this);
        ValidateWindow();
        return;
    }
	
    wxString name;
    if (!PromptForName(this, name, true, true)) return;

    // update Choice_Presets
    MyTreeItemData *itemData=(MyTreeItemData *)TreeCtrl1->GetItemData(itemID);
    if( itemData->IsGroup() )
    {
        parentID = itemID;
        parentData = itemData;
    }
    else
    {
        parentID = TreeCtrl1->GetItemParent(itemID);
        parentData=(MyTreeItemData *)TreeCtrl1->GetItemData(parentID);
    }

    EffectPresetGroup* parentGroup = parentData->AsGroup();
    EffectPresetGroup* newGroup = _presetManager->AddGroup(parentGroup, name.ToStdString());
    itemID = TreeCtrl1->AppendItem(parentID, name, -1,-1, new MyTreeItemData(newGroup));
    TreeCtrl1->SetItemHasChildren(itemID);
    TreeCtrl1->Expand(parentID);
    TreeCtrl1->SelectItem(itemID);
    TreeCtrl1->EnsureVisible(itemID);
    if (IsInBaseSection(itemID))
        PromptAndSaveBasePresets();
    else
        EffectsFileDirty();
    ValidateWindow();
}

void EffectTreeDialog::OnTreeCtrl1ItemActivated(wxTreeEvent& event)
{
    ApplyEffect(true);
    ValidateWindow();
}

void EffectTreeDialog::EffectsFileDirty()
{
    xLightParent->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_PRESET_CHANGE, "PresetsDirty");
}

void EffectTreeDialog::OnTreeCtrl1BeginDrag(wxTreeEvent& event)
{
    wxTreeItemId draggedItem = TreeCtrl1->GetSelection();

    if (draggedItem.IsOk() && draggedItem != treeRootID && draggedItem != _baseRootID) {
        wxString drag = "EffectPresetOrGroup";
        wxTextDataObject my_data(drag);
        wxDropSource dragSource(this);
        dragSource.SetData(my_data);
        dragSource.DoDragDrop(wxDrag_DefaultMove);
    }
}

void EffectTreeDialog::AddEffect(pugi::xml_node ele, wxTreeItemId curGroupID)
{
    wxString name = ele.attribute("name").as_string();
    wxString settings = ele.attribute("settings").as_string();
    wxString version = ele.attribute("version").as_string("0000");
    wxString xlVer = ele.attribute("xLightsVersion").as_string("4.0");
    if (!name.IsEmpty())
    {
        if (NameCollissionInGroup(curGroupID, name)) {
            DisplayError(wxString::Format("Preset '%s' already exists at '%s'", name, GetFullPathOfGroup(curGroupID)), this);
            return;
        }
        MyTreeItemData *parentData = (MyTreeItemData *)TreeCtrl1->GetItemData(curGroupID);
        EffectPresetGroup* parentGroup = parentData->AsGroup();
        EffectPreset* newPreset = _presetManager->AddPreset(parentGroup, name.ToStdString(),
                                                             settings.ToStdString(),
                                                             version.ToStdString(),
                                                             xlVer.ToStdString());
        wxString displayName = name + " [" + ParseLayers(name, settings) + ", " + ParseDuration(name, settings) + "ms]";
        auto newItem = TreeCtrl1->AppendItem(curGroupID, displayName, -1, -1, new MyTreeItemData(newPreset));
        TreeCtrl1->Expand(curGroupID);
        TreeCtrl1->SelectItem(newItem);
        TreeCtrl1->EnsureVisible(newItem);
    }
}

void EffectTreeDialog::AddGroup(pugi::xml_node ele, wxTreeItemId curGroupID)
{
    wxString name = ele.attribute("name").as_string();

    if (NameCollissionInGroup(curGroupID, name)) {
        DisplayError(wxString::Format("Group '%s' already exists at '%s'", name, GetFullPathOfGroup(curGroupID)), this);
        return;
    }

    if (!name.IsEmpty())
    {
        MyTreeItemData *parentData = (MyTreeItemData*)TreeCtrl1->GetItemData(curGroupID);
        EffectPresetGroup* parentGroup = parentData->AsGroup();
        EffectPresetGroup* newGroup = _presetManager->AddGroup(parentGroup, name.ToStdString());

        wxTreeItemId nextGroupID = TreeCtrl1->AppendItem(curGroupID, name, -1, -1, new MyTreeItemData(newGroup));
        TreeCtrl1->SetItemHasChildren(nextGroupID);

        for (pugi::xml_node ele2 = ele.first_child(); ele2; ele2 = ele2.next_sibling())
        {
            if (std::string_view(ele2.name()) == "effect")
            {
                AddEffect(ele2, nextGroupID);
            }
            else if (std::string_view(ele2.name()) == "effectGroup")
            {
                AddGroup(ele2, nextGroupID);
            }
        }
    }
}

void EffectTreeDialog::OnbtImportClick(wxCommandEvent& event)
{
    wxFileDialog* OpenDialog = new wxFileDialog( this, "Choose file to Import", wxEmptyString, wxEmptyString,
                                                "Preset files (*.xpreset)|*.xpreset|"
#ifdef __WXOSX__
                                                "Show files (*.xml)|*.xml",   //cannot filter by full name, only extension
#else
                                                "Show files (xlights_rgbeffects.xml)|xlights_rgbeffects.xml",
#endif
                                                wxFD_OPEN | wxFD_FILE_MUST_EXIST | wxFD_MULTIPLE, wxDefaultPosition);
    OpenDialog->SetDirectory(xLightParent->CurrentDir);
    if (OpenDialog->ShowModal() == wxID_OK)
    {
        wxTreeItemId id = TreeCtrl1->GetSelection();
        wxTreeItemId insertPoint = treeRootID;

        if (IsGroupItem(id))
        {
            insertPoint = id;
        }
        else if (id.IsOk())
        {
            // if on an effect then add it to the same parent
            insertPoint = TreeCtrl1->GetItemParent(id);
        }

        // Don't insert into the base show folder section
        if (IsInBaseSection(insertPoint))
            insertPoint = treeRootID;

        wxString fDir = OpenDialog->GetDirectory();
        wxArrayString files;
        OpenDialog->GetFilenames(files);

        for (auto it = files.begin(); it != files.end(); ++it)
        {
            wxString filename = *it;
            wxFileName name_and_path(filename);
            name_and_path.SetPath(fDir);
            wxString file_to_import = name_and_path.GetFullPath();

            pugi::xml_document input_xml;
            if (!input_xml.load_file(file_to_import.mb_str())) {
                spdlog::warn("EffectTreeDialog::Unable to load {} to import presets.", file_to_import.ToStdString());
                ValidateWindow();
                return;
            }

            bool presetFound = false;

            pugi::xml_node input_root = input_xml.document_element();

            if (name_and_path.GetExt().Lower() == "xpreset" || std::string_view(input_root.name()) == "preset")
            {
                for (pugi::xml_node ele = input_root.first_child(); ele; ele = ele.next_sibling())
                {
                    if (std::string_view(ele.name()) == "effectGroup")
                    {
                        AddGroup(ele, insertPoint);
                        presetFound = true;
                    }
                    else
                    {
                        AddEffect(ele, insertPoint);
                        presetFound = true;
                    }
                }
            }
            else
            {
                for (pugi::xml_node e = input_root.first_child(); e; e = e.next_sibling())
                {
                    if (std::string_view(e.name()) == "effects")
                    {
                        for (pugi::xml_node ele = e.first_child(); ele; ele = ele.next_sibling())
                        {
                            if (std::string_view(ele.name()) == "effectGroup")
                            {
                                AddGroup(ele, insertPoint);
                                presetFound = true;
                            }
                            else
                            {
                                AddEffect(ele, insertPoint);
                                presetFound = true;
                            }
                        }
                    }
                }
            }

            if (!presetFound)
            {
                DisplayError(wxString::Format("No presets found, Presets file %s is empty.\n", filename).ToStdString(), this);
                ValidateWindow();
                return;
            }
        }
        EffectsFileDirty();
    }
    ValidateWindow();
}

void EffectTreeDialog::OnbtExportClick(wxCommandEvent& event)
{
    wxTreeItemId id = TreeCtrl1->GetSelection();
    if (!id.IsOk()) return;

    wxString name = TreeCtrl1->GetItemText(id);

    wxLogNull logNo; //kludge: avoid "error 0" message from wxWidgets after new file is written

    wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, StripLayers(name), wxEmptyString, "Preset files (*.xpreset)|*.xpreset", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (filename.IsEmpty()) return;

    FileSerializingVisitor visitor(filename.ToStdString());
    if (!visitor.IsOpen()) {
        DisplayError(wxString::Format("Unable to create file %s.\n", filename).ToStdString(), this);
        ValidateWindow();
        return;
    }

    BaseSerializingVisitor::AttrCollector attr;
    attr.Add("SourceVersion", xlights_version_string);
    visitor.WriteOpenTag("preset", attr);

    bool presetFound = false;

    if (id == treeRootID) {
        wxTreeItemIdValue cookie;
        for (wxTreeItemId i = TreeCtrl1->GetFirstChild(id, cookie); i.IsOk(); i = TreeCtrl1->GetNextChild(id, cookie)) {
            MyTreeItemData* itemData = (MyTreeItemData*)TreeCtrl1->GetItemData(i);
            itemData->GetItem()->Save(visitor);
            presetFound = true;
        }
    } else {
        MyTreeItemData* itemData = (MyTreeItemData*)TreeCtrl1->GetItemData(id);
        itemData->GetItem()->Save(visitor);
        presetFound = true;
    }

    visitor.WriteCloseTag();

    if (!presetFound) {
        DisplayError(wxString::Format("No presets found, Created presets file %s is empty.\n", filename).ToStdString(), this);
        ValidateWindow();
        return;
    }
}

// This handles all the enabling and disabling of buttons ... stops lots of dialog boxes popping up when users do something
// that is not allowed.
void EffectTreeDialog::ValidateWindow()
{
    bool effectselected = false;
    bool effectgroupselected = false;

    wxTreeItemId id = TreeCtrl1->GetSelection();

    if (!id.IsOk() || id == treeRootID)
    {
        // nothing selected
    }
    else if (IsGroupItem(id))
    {
        effectgroupselected = true;
    }
    else
    {
        effectselected = true;
    }

    if (effectgroupselected)
    {
        btApply->Disable();
        btExport->Enable();
        btDelete->Enable(id != _baseRootID);
        btUpdate->Disable();
        btRename->Enable(id != _baseRootID);
        btPosition->Disable();
        btLayers->Disable();
    }
    else if (effectselected)
    {
        btApply->Enable();
        btExport->Enable();
        btDelete->Enable();
        btUpdate->Enable();
        btRename->Enable();
        btPosition->Enable();
        btLayers->Enable();
    }
    else
    {
        btApply->Disable();
        if (id == treeRootID)
        {
            btExport->Enable();
        }
        else
        {
            btExport->Disable();
        }
        btDelete->Disable();
        btUpdate->Disable();
        btRename->Disable();
        btPosition->Disable();
        btLayers->Disable();
    }

    const bool canMove = id.IsOk() && id != treeRootID && id != _baseRootID;
    const wxTreeItemId previous = canMove ? TreeCtrl1->GetPrevSibling(id) : wxTreeItemId();
    // The presets of the base show folder stay at the top.
    const bool canMoveUp = previous.IsOk() && previous != _baseRootID;
    const bool canMoveDown = canMove && TreeCtrl1->GetNextSibling(id).IsOk();
    Button_Top->Enable(canMoveUp);
    Button_MoveUp->Enable(canMoveUp);
    Button_MoveDown->Enable(canMoveDown);
    Button_Bottom->Enable(canMoveDown);
}


void EffectTreeDialog::OnTreeCtrl1SelectionChanged(wxTreeEvent& event)
{
    // wxMSW fires selection-changed while deleting the selected item
    if (_rebuildingTree)
        return;
    ValidateWindow();

    wxTreeItemId sel = TreeCtrl1->GetSelection();
    if (sel.IsOk() && !IsGroupItem(sel))
    {
        MyTreeItemData* item = (MyTreeItemData*)TreeCtrl1->GetItemData(sel);
        EffectPreset* preset = item ? item->AsPreset() : nullptr;
        _layerMode = preset != nullptr && !IsPresetRelative(preset->GetSettings());
        UpdateModeButtons();
    }

    GenerateGifImage(sel);
}

void EffectTreeDialog::UpdateModeButtons()
{
    if (btPosition == nullptr || btLayers == nullptr)
        return;
    btPosition->SetValue(!_layerMode);
    btLayers->SetValue(_layerMode);
}

void EffectTreeDialog::OnBtnPositionClick(wxCommandEvent& event)
{
    _layerMode = false;
    UpdateModeButtons();
}

void EffectTreeDialog::OnBtnLayersClick(wxCommandEvent& event)
{
    _layerMode = true;
    UpdateModeButtons();
}

wxTreeItemId EffectTreeDialog::findTreeItem(wxTreeCtrl* pTreeCtrl, const wxTreeItemId& root, const wxTreeItemId& startID, const wxString& text, bool &startfound)
{
    wxTreeItemId item = root, child;
    wxTreeItemIdValue cookie;
    wxString findtext(text), itemtext;
    bool bFound;

    //make search case insensitive
    findtext.MakeLower();

    //Loop through all element and branches, first look for start location, second loop until new element of text found
    while (item.IsOk())
    {
        if (startfound)
        {   //second state found
            itemtext = pTreeCtrl->GetItemText(item).MakeLower();
            bFound = itemtext.Contains(findtext);
            if (bFound)//text found
                return item;
        }
        //state element found
        if (item == startID)
            startfound = true;

        child = pTreeCtrl->GetFirstChild(item, cookie);
        if (child.IsOk())
            child = findTreeItem(pTreeCtrl, child, startID, text, startfound);
        if (child.IsOk())
            return child;

        item = pTreeCtrl->GetNextSibling(item);
    }

    return item;
}

void EffectTreeDialog::OnETButton1Click(wxCommandEvent& event)
{
    SearchForText();
}

void EffectTreeDialog::OnTextCtrl1TextEnter(wxCommandEvent& event)
{
    SearchForText();
}

void EffectTreeDialog::SearchForText()
{
    wxArrayTreeItemIds Selections;
    wxTreeItemId item;

    //dont search for blank strings
    if (TextCtrl1->GetValue().IsEmpty())
        return;

    item = TreeCtrl1->GetRootItem();

    // empty tree control, return
    if (!TreeCtrl1->GetCount())
        return;

    //Get Current selected ID and search from there
    wxTreeItemId startID = TreeCtrl1->GetSelection();

    bool bStartFound = false; //pass a bool by ref to keep track if staring location was found, too lazy for state machine
    item = findTreeItem(TreeCtrl1, TreeCtrl1->GetRootItem(), startID, TextCtrl1->GetValue(), bStartFound);

    //none found, start at the top of tree this time
    if (!item.IsOk())
    {
        bStartFound = false;
        item = findTreeItem(TreeCtrl1, TreeCtrl1->GetRootItem(), TreeCtrl1->GetRootItem(), TextCtrl1->GetValue(), bStartFound);
    }

    //none found anywhere
    if (!item.IsOk())
    {
        DisplayInfo(_("Search Found No Results."), this);
        return;
    }

    // found an item woot
    TreeCtrl1->UnselectAll();
    TreeCtrl1->SelectItem(item, true);
    TreeCtrl1->EnsureVisible(item);
}

wxString EffectTreeDialog::generatePresetName(wxTreeItemId itemID)
{
    wxString presetName;
    if (itemID.IsOk()) {
        MyTreeItemData* itemData = (MyTreeItemData*)TreeCtrl1->GetItemData(itemID);
        if (itemData != nullptr) {
            EffectPresetItem* item = itemData->GetItem();
            if (item == nullptr || item->IsGroup())
                return wxString();
            presetName = item->GetName();
            wxTreeItemId parentID = TreeCtrl1->GetItemParent(itemID);

            if (itemID == treeRootID)
                return wxString();

            while (parentID != treeRootID) {
                MyTreeItemData* parData = (MyTreeItemData*)TreeCtrl1->GetItemData(parentID);
                if (parData != nullptr && parData->GetItem() != nullptr) {
                    wxString pName = parData->GetItem()->GetName();
                    if (!pName.IsEmpty()) {
                        presetName.Prepend("/");
                        presetName.Prepend(pName);
                    }
                }
                parentID = TreeCtrl1->GetItemParent(parentID);
            }
        }
    }
    return presetName;
}

void EffectTreeDialog::GenerateGifImage(wxTreeItemId itemID, bool regenerate)
{
    StopGifImage();
    wxString const fullName = generatePresetName(itemID);
    if (!fullName.IsEmpty()) {
        bool inBase = IsInBaseSection(itemID);
        std::string baseDir = inBase ? xLightParent->GetOutputManager()->GetBaseShowDir() : "";
        std::string filePath = inBase
            ? xLightParent->GetPresetIconFilename(fullName.ToStdString(), baseDir)
            : xLightParent->GetPresetIconFilename(fullName.ToStdString());

        if (!FileExists(filePath) || regenerate) {
            wxWindowDisabler disableAll;
            wxBusyInfo wait(wxBusyInfoFlags()
                            .Parent(this)
                            .Text("Generating Effect Preview...")
                            .Icon(wxArtProvider::GetIcon(wxART_MAKE_ART_ID_FROM_STR(_T("xlART_EFFECTS")),wxART_OTHER, wxSize(64, 64))));

            if (inBase)
                xLightParent->WriteGIFForPreset(fullName.ToStdString(), _basePresetManager, baseDir);
            else
                xLightParent->WriteGIFForPreset(fullName.ToStdString());
        }
        LoadGifImage(filePath);
    }
}

void EffectTreeDialog::LoadGifImage(wxString const& path)
{
    TimerGif.Stop();
    if (FileExists(path) && AnimatedImage::IsGIF(path) && !xLightParent->HidePresetPreview()) {
        std::ifstream file(path.ToStdString(), std::ios::binary | std::ios::ate);
        if (!file.is_open()) return;
        auto sz = file.tellg();
        if (sz <= 0) return;
        file.seekg(0);
        std::vector<uint8_t> data(static_cast<size_t>(sz));
        file.read(reinterpret_cast<char*>(data.data()), sz);
        auto animData = LoadAnimatedGIFFromMemory(data.data(), data.size());
        gifImage = std::make_unique<AnimatedImage>(path.ToStdString(), animData);

        if (!gifImage->IsOk()) {
            gifImage = nullptr;
            ShowPreviewBitmap(*_blankGIFImage);
        }
        else {
            frameCount = 0;
            TimerGif.Start(GIF_DELAY);
        }
    } else {
        gifImage = nullptr;
    }
}

void EffectTreeDialog::ShowPreviewBitmap(const wxBitmap& bitmap)
{
    bool const resized = StaticBitmapGif->GetMinSize() != bitmap.GetSize();
    StaticBitmapGif->SetBitmap(bitmap);
    if (resized) {
        // Set MinSize same as gif size AFTER or resize doesn't work on MSW
        StaticBitmapGif->SetMinSize(bitmap.GetSize());
        ScrolledWindow1->FitInside();
        ScrolledWindow1->Layout();
    }
}

void EffectTreeDialog::PlayGifImage()
{
    if(gifImage) {
        int previewSize = GetOptimalPreviewSize();
        const xlImage& xlFrame = gifImage->GetFrameForTime(frameCount * GIF_DELAY, true);
        xlImage scaled = xlFrame.Copy();
        scaled.Rescale(previewSize, previewSize);
        ShowPreviewBitmap(wxBitmap(xlImageToWxImage(scaled)));
    }
}

void EffectTreeDialog::OnTimerGifTrigger(wxTimerEvent& event)
{
    ++frameCount;
    PlayGifImage();
}

void EffectTreeDialog::OnTreeCtrl1KeyDown(wxTreeEvent& event)
{
    auto ke = event.GetKeyEvent();
    if (!ke.CmdDown() && !ke.ControlDown() && !ke.ShiftDown() && !ke.AltDown() && event.GetKeyCode() == WXK_DELETE) {
        DeleteSelectedItem();
        event.Skip();
    }
}

std::unique_ptr<wxBitmap> EffectTreeDialog::BlankPreview(int size) const
{
    auto blank = std::make_unique<wxBitmap>(size, size);
    wxMemoryDC dc(*blank);
    dc.SetBackground(wxBrush(GetBackgroundColour()));
    dc.Clear();
    return blank;
}

void EffectTreeDialog::StopGifImage()
{
    // reset blank image to current optimal size so dialog doesn't jump around
    int previewSize = GetOptimalPreviewSize();
    _blankGIFImage = BlankPreview(previewSize);

    ShowPreviewBitmap(*_blankGIFImage);
    TimerGif.Stop();
    gifImage = nullptr;
}

void EffectTreeDialog::DeleteGifImage(wxTreeItemId itemID)
{
    StopGifImage();
    wxString const fullName = generatePresetName(itemID);
    if (!fullName.IsEmpty()) {
        bool inBase = IsInBaseSection(itemID);
        std::string filePath = inBase
            ? xLightParent->GetPresetIconFilename(fullName.ToStdString(), xLightParent->GetOutputManager()->GetBaseShowDir())
            : xLightParent->GetPresetIconFilename(fullName.ToStdString());

        if (FileExists(filePath)) {
            wxRemoveFile(filePath);
        }
    }
}

#define PREVIEW_PROPORTION 0.25f
int EffectTreeDialog::GetOptimalPreviewSize() {

    // size based on proportion of current dialog size
    int currDialogWidth = GetSize().GetWidth();
    int size = std::floor(currDialogWidth * PREVIEW_PROPORTION);

    if (size >= FromDIP(MAX_PREVIEW_SIZE)) {
        // Don't scale up above max
        return FromDIP(MAX_PREVIEW_SIZE);
    } else if (size <= FromDIP(MIN_PREVIEW_SIZE)) {
        // Don't scale down below min
        return FromDIP(MIN_PREVIEW_SIZE);
    } else {
        // scale with new size
        return size;
    }
}

bool EffectTreeDialog::FixName(std::string& name) {
    // use msw forbidden chars is it is the most strict
    std::string forbiddenChars = wxFileName::GetForbiddenChars(wxPATH_WIN);
    wxString wxName(name);

    for (const auto& illegalChar : forbiddenChars) {
        wxName.Replace(illegalChar, wxEmptyString);
    }

    bool changed = false;

    if (wxName != name) {
        changed = true;
    }

    name = wxName;
    return changed;
}

void EffectTreeDialog::FixDuplicatesInGroup(wxTreeItemId parent) {
    std::map<std::string, int> counts;

    wxTreeItemIdValue cookie;
    for (wxTreeItemId item = TreeCtrl1->GetFirstChild(parent, cookie); item.IsOk(); item = TreeCtrl1->GetNextChild(parent, cookie)) {
        std::string name = TreeCtrl1->GetItemText(item).ToStdString();
        auto [it, inserted] = counts.emplace(name, 1);
        if (!inserted) {
            int idx = ++(it->second);
            TreeCtrl1->SetItemText(item, wxString::Format("%s_%d", TreeCtrl1->GetItemText(item), idx));
        }
    }
}

bool EffectTreeDialog::NameCollissionInGroup(wxTreeItemId groupId, std::string name) {
    wxTreeItemId item = FindGroupItem(groupId, name);
    return item.IsOk();
}

wxTreeItemId EffectTreeDialog::FindGroupItem(wxTreeItemId parent, std::string name) {
    wxTreeItemIdValue cookie;
    for (wxTreeItemId item = TreeCtrl1->GetFirstChild(parent, cookie); item.IsOk(); item = TreeCtrl1->GetNextChild(parent, cookie)) {
        MyTreeItemData* grpItem = (MyTreeItemData*)TreeCtrl1->GetItemData(item);
        if (grpItem->GetItem()->GetName() == name) {
            return item;
        }
    }

    return wxTreeItemId();
}

std::string EffectTreeDialog::GetFullPathOfGroup(wxTreeItemId groupId) {
    std::list<std::string> groupNames;

    groupNames.push_back(TreeCtrl1->GetItemText(groupId));
    wxTreeItemId parent = TreeCtrl1->GetItemParent(groupId);

    while (parent.IsOk() && parent != treeRootID) {
        groupNames.push_back(TreeCtrl1->GetItemText(parent));
        parent = TreeCtrl1->GetItemParent(parent);
    }

    std::string path;

    for (const auto& p : groupNames) {
        path = path + wxString::Format("%c%s", wxFileName::GetPathSeparator(), p);
    }

    path = TreeCtrl1->GetItemText(treeRootID) + path;

    return path;
}

void EffectTreeDialog::DeleteGifsRecursive(wxTreeItemId parentId) {
    wxTreeItemIdValue cookie;
    wxTreeItemId child = TreeCtrl1->GetFirstChild(parentId, cookie);

    while (child.IsOk()) {
        if (TreeCtrl1->ItemHasChildren(child)) {
            DeleteGifsRecursive(child);
        }

        DeleteGifImage(child);
        child = TreeCtrl1->GetNextChild(child, cookie);
    }
}

std::vector<std::string> EffectTreeDialog::GetGifFileNamesRecursive(wxTreeItemId itemId)
{
    std::vector<std::string> gifNames;

    if (!TreeCtrl1->ItemHasChildren(itemId)) {
        std::string gifName = generatePresetName(itemId).ToStdString();

        // ignore empty group
        if (gifName != "") {
            wxFileName gifFileName(xLightParent->GetPresetIconFilename(gifName));
            gifNames.push_back(gifFileName.GetFullPath());
            gifNames.push_back(gifName);
        }
    }

    wxTreeItemIdValue cookie;
    wxTreeItemId child = TreeCtrl1->GetFirstChild(itemId, cookie);

    while (child.IsOk()) {
        std::string gifName = generatePresetName(child).ToStdString();

        // ignore empty group
        if (gifName != "") {
            wxFileName gifFileName(xLightParent->GetPresetIconFilename(gifName));
            gifNames.push_back(gifFileName.GetFullPath());
        }

        if ( TreeCtrl1->ItemHasChildren(child)) {
            auto list = GetGifFileNamesRecursive(child);
            if (!list.empty()) {
                gifNames.insert(gifNames.end(), list.begin(), list.end());
            }
        }

        child = TreeCtrl1->GetNextChild(itemId, cookie);
    }

    return gifNames;
}

void EffectTreeDialog::PurgeDanglingGifs() {
    // Delete gifs on disk which don't match to an item in the tree.  This can happen
    // if a user rearranges preset(s) changing the parent but then doesn't save the rgbeffects.

    wxArrayString filesOnDisk = wxArrayString();
    std::string presetDir = xLightParent->GetShowDirectory() + "/presets";
    GetAllFilesInDir(presetDir, filesOnDisk, "*.gif");

    // Get potential gif names, may or may not be generated yet
    auto filesFromTree = GetGifFileNamesRecursive(treeRootID);

    // trim filesOnDisk down to only those that are dangling
    for (const auto& treeFile : filesFromTree) {
        int foundIndex = filesOnDisk.Index(treeFile);
        if (foundIndex != wxNOT_FOUND) {
            filesOnDisk.RemoveAt(foundIndex);
        }
    }

    // Delete what remains, they are dangling
    if (filesOnDisk.GetCount() > 0) {
        for (const auto& danglingFile : filesOnDisk) {
            wxPrintf("Removing File: %s\n", danglingFile);
            wxRemoveFile(danglingFile);
        }
    }
}

void EffectTreeDialog::OnDropEffect(wxCommandEvent& event) {
    int x = event.GetExtraLong() >> 16;
    int y = event.GetExtraLong() & 0xFFFF;

    switch(event.GetInt()) {
        case 0: {

            // Effect Dropped
            int flags = wxTREE_HITTEST_ONITEM;

            wxTreeItemId dstItemId = TreeCtrl1->HitTest(wxPoint(x, y), flags);

            if (dstItemId.IsOk()) {

                bool addingToGroup = false;
                bool srcIsGroup = false;
                bool srcIsExpanded = false;
                bool parentChanged = false;

                TreeCtrl1->SetItemDropHighlight(dstItemId, false);

                // gather drag source item info
                wxTreeItemId srcItemId = TreeCtrl1->GetSelection();
                wxString srcName = TreeCtrl1->GetItemText(srcItemId);

                if (IsGroupItem(srcItemId)) {
                    srcIsGroup = true;
                    srcIsExpanded = TreeCtrl1->IsExpanded(srcItemId);
                }

                wxTreeItemId dstParentId = TreeCtrl1->GetItemParent(dstItemId);
                MyTreeItemData* srcData = (MyTreeItemData*)TreeCtrl1->GetItemData(srcItemId);
                EffectPresetItem* srcItem = srcData->GetItem();

                // gather drop target info
                MyTreeItemData* dstData = (MyTreeItemData*)TreeCtrl1->GetItemData(dstItemId);
                EffectPresetItem* dstItem = dstData->GetItem();

                if (dstData->IsGroup()) {
                    dstParentId = dstItemId;
                    addingToGroup = true;
                }

                MyTreeItemData* dstParentData = (MyTreeItemData*)TreeCtrl1->GetItemData(dstParentId);
                EffectPresetGroup* dstParentGroup = dstParentData->AsGroup();

                // Now Perform the move / rgbeffects updates
                bool dropInBase = IsInBaseSection(srcItemId);
                std::vector<std::string> priorGifFiles;

                if (TreeCtrl1->GetItemParent(srcItemId) != dstParentId) {
                    parentChanged = true;
                    priorGifFiles = GetGifFileNamesRecursive(srcItemId);
                }
                TreeCtrl1->Delete(srcItemId);

                if (addingToGroup) {
                    _presetManager->MoveItem(srcItem, dstParentGroup, nullptr);
                } else {
                    // Insert after dstItem: we need to find the item before dstItem in parent
                    // to get the correct "after" position. MoveItem inserts after the given item.
                    _presetManager->MoveItem(srcItem, dstParentGroup, dstItem);
                }

                wxTreeItemId newId;
                if (addingToGroup) {
                    newId = TreeCtrl1->AppendItem(dstParentId, srcName, -1, -1, new MyTreeItemData(srcItem));
                } else {
                    newId = TreeCtrl1->InsertItem(dstParentId, dstItemId, srcName, -1, -1, new MyTreeItemData(srcItem));
                }

                if (srcIsGroup) {
                    AddTreeElementsRecursive(static_cast<EffectPresetGroup&>(*srcItem), newId);
                    TreeCtrl1->SetItemHasChildren(newId);
                    if (srcIsExpanded) {
                        TreeCtrl1->Expand(newId);
                    }
                }

                if (parentChanged) {
                    // get new filenames
                    auto newGifFiles = GetGifFileNamesRecursive(newId);

                    // rename the gifs to new name if they exist
                    while (!priorGifFiles.empty()) {
                        wxFileName priorGifFn(priorGifFiles.front());

                        if (priorGifFn.IsOk() && FileExists(priorGifFn)) {
                            wxFileName newGifFn(newGifFiles.front());
                            wxRenameFile(priorGifFn.GetFullPath(), newGifFiles.front());
                        }
                        priorGifFiles.erase(priorGifFiles.begin());
                        newGifFiles.erase(newGifFiles.begin());
                    }
                }

                TreeCtrl1->SelectItem(newId);
                TreeCtrl1->EnsureVisible(newId);
                if (dropInBase)
                    PromptAndSaveBasePresets();
                else
                    EffectsFileDirty();
                ValidateWindow();
            }
            break;
        }
        default:
            break;
    }
}

void EffectTreeDialogTextDropTarget::UpdateItemFeedback(wxTreeItemId currItem) {

    if (_lastDragOverItem.IsOk()) {
        _tree->SetItemDropHighlight(_lastDragOverItem, false);
    }

    if (currItem.IsOk()) {
        _tree->SetItemDropHighlight(currItem, true);
    }
}

#define EXPAND_DELAY 1000
wxDragResult EffectTreeDialogTextDropTarget::OnDragOver(wxCoord x, wxCoord y, wxDragResult def)
{
    static wxLongLong lastHoverTime = wxGetUTCTimeMillis();

    if (_type == "EffectPresetOrGroup") {
        int flags = wxTREE_HITTEST_ONITEM;

        wxTreeItemId targetItem = _tree->HitTest(wxPoint(x, y), flags);

        if (targetItem.IsOk() || targetItem == _owner->treeRootID) {
            // Drops are only accepted from this tree (see OnDropText), but a drag from
            // elsewhere (e.g. the effects toolbar) also passes over it with no tree source.
            wxTreeItemId srcItem = _tree->GetSelection();
            MyTreeItemData* srcItemData = srcItem.IsOk() ? (MyTreeItemData*)_tree->GetItemData(srcItem) : nullptr;
            if (srcItemData == nullptr || srcItemData->GetItem() == nullptr) {
                UpdateItemFeedback(wxTreeItemId());
                _lastDragOverItem = wxTreeItemId();
                return wxDragNone;
            }

            if (srcItem == targetItem) {
                return wxDragNone;
            }

            // Block cross-section drags (base ↔ local)
            bool srcInBase = _owner->IsInBaseSection(srcItem);
            bool dstInBase = _owner->IsInBaseSection(targetItem);
            if (srcInBase != dstInBase) {
                UpdateItemFeedback(wxTreeItemId());
                _lastDragOverItem = wxTreeItemId();
                return wxDragNone;
            }

            wxTreeItemId parent = targetItem;

            if (!_owner->IsGroupItem(targetItem)) {
                parent = _tree->GetItemParent(targetItem);
            }

            wxTreeItemId srcParent = _tree->GetItemParent(srcItem);

            // if drag target is a different parent than source check for name collision
            if (srcParent != parent && _owner->NameCollissionInGroup(parent, srcItemData->GetItem()->GetName())) {
                return wxDragNone;
            }

            if (_lastDragOverItem == targetItem && _tree->ItemHasChildren(targetItem)) {
                if (wxGetUTCTimeMillis() - lastHoverTime >= EXPAND_DELAY) {
                    // hovering over same group for at least a second, expand it so
                    // user can drag within group
                    _tree->Expand(targetItem);
                    _lastDragOverItem = wxTreeItemId();
                }
            } else {
                // new item reset last hover time
                lastHoverTime = wxGetUTCTimeMillis();
            }

            // update highlight state
            UpdateItemFeedback(targetItem);
        } else {
            // clear all highlighting
            UpdateItemFeedback(wxTreeItemId());
        }

        _lastDragOverItem = targetItem;
    }

    return wxDragMove;
}

bool EffectTreeDialogTextDropTarget::OnDropText(wxCoord x, wxCoord y, const wxString& data) {
    if (data == "") return false;

    long mousePos = x;
    mousePos = mousePos << 16;
    mousePos += y;
    wxCommandEvent event(EVT_EFFTREEDROP);
    event.SetString(data); // this is the dropped string
    event.SetExtraLong(mousePos); // this is the mouse position packed into a long

    wxArrayString parms = wxSplit(data, ',');

    if (parms[0] == "EffectPresetOrGroup")
    {
        if (_type == "EffectPresetOrGroup")
        {
            event.SetInt(0);
            wxPostEvent(_owner, event);
            return true;
        }
    }

    return false;
}

void EffectTreeDialog::OnButton_TopClick(wxCommandEvent& event)
{
    wxTreeItemId movedItem = TreeCtrl1->GetSelection();
    if (!movedItem.IsOk() || movedItem == treeRootID) {
        return;
    }
    wxTreeItemId prevSiblingId = TreeCtrl1->GetPrevSibling(movedItem);
    if (!prevSiblingId.IsOk() || prevSiblingId == _baseRootID) {
        return;
    }
    wxTreeItemId parentItem = TreeCtrl1->GetItemParent(movedItem);
    if (!parentItem.IsOk()) {
        return;
    }
    wxTreeItemIdValue cookie;
    wxTreeItemId firstChild = TreeCtrl1->GetFirstChild(parentItem, cookie);
    if (firstChild.IsOk() && firstChild == _baseRootID) {
        firstChild = TreeCtrl1->GetNextSibling(firstChild);
    }
    if (!firstChild.IsOk()) {
        return;
    }
    MoveNode(movedItem, firstChild, true);
    wxTreeItemId nextSiblingId = TreeCtrl1->GetNextSibling(firstChild);
    if (!nextSiblingId.IsOk()) {
        return;
    }
    MoveNode(firstChild, nextSiblingId, false);
}

void EffectTreeDialog::OnButton_MoveUpClick(wxCommandEvent& event)
{
    wxTreeItemId movedItem = TreeCtrl1->GetSelection();
    if (!movedItem.IsOk() || movedItem == treeRootID) {
        return;
    }

    wxTreeItemId prevSiblingId = TreeCtrl1->GetPrevSibling(movedItem);
    if (!prevSiblingId.IsOk() || prevSiblingId == _baseRootID) {
        return;
    }
    MoveNode(prevSiblingId, movedItem, false);
}

void EffectTreeDialog::OnButton_MoveDownClick(wxCommandEvent& event)
{
    wxTreeItemId movedItem = TreeCtrl1->GetSelection();
    if (!movedItem.IsOk() || movedItem == treeRootID) {
        return;
    }

    wxTreeItemId parentId = TreeCtrl1->GetItemParent(movedItem);
    if (!parentId.IsOk()) {
        return;
    }

    wxTreeItemId nextSiblingId = TreeCtrl1->GetNextSibling(movedItem);
    while (nextSiblingId.IsOk() && TreeCtrl1->GetItemParent(nextSiblingId) != parentId) {
        nextSiblingId = TreeCtrl1->GetNextSibling(nextSiblingId);
    }

    if (!nextSiblingId.IsOk()) {
        return;
    }

    TreeCtrl1->SetItemDropHighlight(movedItem, false);
    MoveNode(movedItem, nextSiblingId, true);
}

void EffectTreeDialog::OnButton_BottomClick(wxCommandEvent& event)
{
    wxTreeItemId movedItem = TreeCtrl1->GetSelection();
    if (!movedItem.IsOk() || movedItem == treeRootID) {
        return;
    }

    wxTreeItemId parentId = TreeCtrl1->GetItemParent(movedItem);
    if (!parentId.IsOk()) {
        return;
    }

    wxTreeItemId nextSiblingId = TreeCtrl1->GetNextSibling(movedItem);
    if (!nextSiblingId.IsOk()) {
        return;
    }
    wxTreeItemId lastSiblingId = nextSiblingId;
    while (nextSiblingId.IsOk() && TreeCtrl1->GetItemParent(nextSiblingId) == parentId) {
        nextSiblingId = TreeCtrl1->GetNextSibling(nextSiblingId);
        if (nextSiblingId.IsOk())
            lastSiblingId = nextSiblingId;
    }
    MoveNode(movedItem, lastSiblingId, true);
}

void EffectTreeDialog::MoveNode(wxTreeItemId& srcItemId, wxTreeItemId& dstItemId, bool selSrc)
{
    if (!dstItemId.IsOk() || !srcItemId.IsOk()) {
        return;
    }
    bool srcIsGroup = false;
    bool srcIsExpanded = false;

    TreeCtrl1->SetItemDropHighlight(dstItemId, false);

    wxString srcName = TreeCtrl1->GetItemText(srcItemId);
    if (IsGroupItem(srcItemId)) {
        srcIsGroup = true;
        srcIsExpanded = TreeCtrl1->IsExpanded(srcItemId);
    }

    wxTreeItemId dstParentId = TreeCtrl1->GetItemParent(dstItemId);
    MyTreeItemData* srcData = (MyTreeItemData*)TreeCtrl1->GetItemData(srcItemId);
    EffectPresetItem* srcItem = srcData->GetItem();

    MyTreeItemData* dstData = (MyTreeItemData*)TreeCtrl1->GetItemData(dstItemId);
    EffectPresetItem* dstItem = dstData->GetItem();

    MyTreeItemData* dstParentData = (MyTreeItemData*)TreeCtrl1->GetItemData(dstParentId);
    EffectPresetGroup* dstParentGroup = dstParentData->AsGroup();

    TreeCtrl1->Delete(srcItemId);
    _presetManager->MoveItem(srcItem, dstParentGroup, dstItem);

    wxTreeItemId newId;
    newId = TreeCtrl1->InsertItem(dstParentId, dstItemId, srcName, -1, -1, new MyTreeItemData(srcItem));

    if (srcIsGroup) {
        AddTreeElementsRecursive(static_cast<EffectPresetGroup&>(*srcItem), newId);
        TreeCtrl1->SetItemHasChildren(newId);
        if (srcIsExpanded) {
            TreeCtrl1->Expand(newId);
        }
    }

    if (selSrc) {
        TreeCtrl1->SelectItem(newId);
        TreeCtrl1->EnsureVisible(newId);
    } else {
        TreeCtrl1->SelectItem(dstItemId);
        TreeCtrl1->EnsureVisible(dstItemId);
    }
    if (IsInBaseSection(newId))
        PromptAndSaveBasePresets();
    else
        EffectsFileDirty();
    ValidateWindow();
}

void EffectTreeDialog::OnGridPopup(wxCommandEvent& event)
{
    int id = event.GetId();
    wxTreeItemId selectedItemId = TreeCtrl1->GetSelection();

    if (!selectedItemId.IsOk()) {
        return;
    }
    wxTreeItemId parentId = treeRootID;
    if (selectedItemId != treeRootID) {
        parentId = TreeCtrl1->GetItemParent(selectedItemId);
    }
    if (!parentId.IsOk()) {
        return;
    }
    // An empty name sorts first: the presets of the base show folder stay at the top.
    const wxString baseName = _baseRootID.IsOk() ? TreeCtrl1->GetItemText(_baseRootID) : wxString();
    if (_baseRootID.IsOk()) {
        TreeCtrl1->SetItemText(_baseRootID, wxEmptyString);
    }
    if (id == ID_GRID_MNU_SORT_ASC) {
        if (TreeCtrl1->HasChildren(parentId)) {
            TreeCtrl1->SortChildren(parentId);
        }
    } else if (id == ID_GRID_MNU_SORT_ALL_ASC) {
        if (TreeCtrl1->HasChildren(parentId)) {
            SortTreeCtrl(TreeCtrl1, parentId);
        }
    }
    if (_baseRootID.IsOk()) {
        TreeCtrl1->SetItemText(_baseRootID, baseName);
    }
    ValidateWindow();
}

void EffectTreeDialog::OnTreeCtrl1ItemRightClick(wxTreeEvent& event)
{
    wxTreeItemId selectedItem = TreeCtrl1->GetSelection();
    if (selectedItem == treeRootID && TreeCtrl1->GetChildrenCount(selectedItem) == 0) {
        return;
    }
    SetFocus();
    wxMenu mnuLayer;

    wxMenuItem* menu_sort_asc = mnuLayer.Append(ID_GRID_MNU_SORT_ASC, "Sort Group");
    menu_sort_asc->Enable(true);
    wxMenuItem* menu_sort_all_asc = mnuLayer.Append(ID_GRID_MNU_SORT_ALL_ASC, "Sort All");
    menu_sort_all_asc->Enable(true);

    mnuLayer.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&EffectTreeDialog::OnGridPopup, nullptr, this);
    PopupMenu(&mnuLayer);
}

void EffectTreeDialog::SortTreeCtrl(wxTreeCtrl* treeCtrl, const wxTreeItemId& itemId)
{
    if (!itemId.IsOk())
        return;

    treeCtrl->SortChildren(itemId);

    wxTreeItemIdValue cookie;
    wxTreeItemId childId = treeCtrl->GetFirstChild(itemId, cookie);
    while (childId.IsOk()) {
        SortTreeCtrl(treeCtrl, childId);
        childId = treeCtrl->GetNextChild(itemId, cookie);
    }
}
