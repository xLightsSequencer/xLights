/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ShowDirectoriesDialog.h"

#include <wx/textdlg.h>
#include "xLightsMain.h"
#include "layout/LayoutPanel.h"
#include "layout/ViewsModelsPanel.h"
#include "preferences/PreferencesLayout.h"
#include "settings/XLightsConfigAdapter.h"
#include "shared/utils/wxUtilities.h"
#include <wx/sizer.h>
#include <wx/dirdlg.h>
#include <wx/display.h>
#include <wx/filename.h>
#include <wx/panel.h>

#include <algorithm>
#include <functional>

namespace {
    constexpr int MAX_SHOW_FAVORITES = 30;
    const std::string FAV_KEY_PREFIX = "ShowFolderFavorite";      // legacy: path only
    const std::string FAV_NAME_PREFIX = "ShowFolderFavoriteName";

#if defined(__WXMSW__)
    const wxString SHOW_IN_FILE_MANAGER = "Show in Explorer";
#elif defined(__WXOSX__)
    const wxString SHOW_IN_FILE_MANAGER = "Show in Finder";
#else
    const wxString SHOW_IN_FILE_MANAGER = "Show in File Manager";
#endif

    wxString FolderDisplayName(const wxString& path)
    {
        const wxFileName fn = wxFileName::DirName(path);
        return fn.GetDirs().IsEmpty() ? path : fn.GetDirs().Last();
    }
}

const wxWindowID ShowDirectoriesDialog::ID_BUTTON_CHANGE_PERMANENT = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_CHANGE_TEMPORARY = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_CHANGE_TEMP_AGAIN = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_STATICTEXT_SHOWDIR = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_CHANGE_BASE = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_OPEN_BASE = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_CLEAR_BASE = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_STATICTEXT_BASE_PATH = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_CHECKBOX_AUTO_UPDATE = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_UPDATE_BASE = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_LISTCTRL_FAVORITES = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_RENAME_FAV = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_ADD_FAV = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_REMOVE_FAV = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_GO_FAV_PERM = wxNewId();
const wxWindowID ShowDirectoriesDialog::ID_BUTTON_GO_FAV_TEMP = wxNewId();

wxBEGIN_EVENT_TABLE(ShowDirectoriesDialog, wxDialog)
    EVT_BUTTON(ID_BUTTON_CHANGE_PERMANENT, ShowDirectoriesDialog::OnButtonChangeShowDirPermanently)
    EVT_BUTTON(ID_BUTTON_CHANGE_TEMPORARY, ShowDirectoriesDialog::OnButtonCheckShowFolderTemporarily)
    EVT_BUTTON(ID_BUTTON_CHANGE_TEMP_AGAIN, ShowDirectoriesDialog::OnButtonChangeTemporarilyAgain)
    EVT_BUTTON(ID_BUTTON_CHANGE_BASE, ShowDirectoriesDialog::OnButtonChangeBaseShowDir)
    EVT_BUTTON(ID_BUTTON_OPEN_BASE, ShowDirectoriesDialog::OnButtonOpenBaseShowDir)
    EVT_BUTTON(ID_BUTTON_CLEAR_BASE, ShowDirectoriesDialog::OnButtonClearBaseShowDir)
    EVT_CHECKBOX(ID_CHECKBOX_AUTO_UPDATE, ShowDirectoriesDialog::OnCheckBoxAutoUpdateBase)
    EVT_BUTTON(ID_BUTTON_UPDATE_BASE, ShowDirectoriesDialog::OnButtonUpdateBase)
    EVT_BUTTON(ID_BUTTON_ADD_FAV, ShowDirectoriesDialog::OnAddFavorite)
    EVT_BUTTON(ID_BUTTON_REMOVE_FAV, ShowDirectoriesDialog::OnRemoveFavorite)
    EVT_BUTTON(ID_BUTTON_GO_FAV_PERM, ShowDirectoriesDialog::OnGoFavoritePermanent)
    EVT_BUTTON(ID_BUTTON_GO_FAV_TEMP, ShowDirectoriesDialog::OnGoFavoriteTemporary)
    EVT_LIST_ITEM_SELECTED(ID_LISTCTRL_FAVORITES, ShowDirectoriesDialog::OnFavoriteSelectionChanged)
    EVT_LIST_ITEM_DESELECTED(ID_LISTCTRL_FAVORITES, ShowDirectoriesDialog::OnFavoriteSelectionChanged)
    EVT_LIST_ITEM_ACTIVATED(ID_LISTCTRL_FAVORITES, ShowDirectoriesDialog::OnFavoriteDoubleClick)
    EVT_BUTTON(ID_BUTTON_RENAME_FAV, ShowDirectoriesDialog::OnRenameFavorite)
wxEND_EVENT_TABLE()

ShowDirectoriesDialog::ShowDirectoriesDialog(xLightsFrame* parent)
    : wxDialog(parent, wxID_ANY, _("Show Folder"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    _xLights = parent;

    auto* page = new wxPanel(this);
    PreferencesLayout layout(page);

    auto addPath = [this, page](wxSizer* sizer, wxWindowID id, std::function<wxString()> folder) {
        auto* text = new wxStaticText(page, id, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE | wxST_NO_AUTORESIZE);
        text->SetMinSize(wxSize(FromDIP(200), -1)); // a long path is shortened, it does not widen the window
        text->Bind(wxEVT_LEFT_DCLICK, [folder](wxMouseEvent&) {
            if (!folder().empty()) wxLaunchDefaultApplication(folder());
        });
        sizer->Add(text, 0, wxEXPAND | wxBOTTOM, FromDIP(8));
        return text;
    };
    auto addButton = [this, page](wxSizer* sizer, wxWindowID id, const wxString& label) {
        auto* button = new wxButton(page, id, label);
        sizer->Add(button, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, FromDIP(8));
        return button;
    };
    auto addShowButton = [&addButton](wxSizer* sizer, std::function<wxString()> folder) {
        auto* button = addButton(sizer, wxID_ANY, SHOW_IN_FILE_MANAGER);
        button->Bind(wxEVT_BUTTON, [folder](wxCommandEvent&) { wxLaunchDefaultApplication(folder()); });
        return button;
    };

    const auto showFolder = [this]() { return _xLights->CurrentDir; };
    auto* showSizer = new wxBoxSizer(wxVERTICAL);
    ShowDirectoryLabel = addPath(showSizer, ID_STATICTEXT_SHOWDIR, showFolder);
    auto* showButtons = new wxBoxSizer(wxHORIZONTAL);
    Button_ChangeShowDirPermanently = addButton(showButtons, ID_BUTTON_CHANGE_PERMANENT, _("Choose Folder..."));
    Button_ChangeTemporarilyAgain = addButton(showButtons, ID_BUTTON_CHANGE_TEMP_AGAIN, _("Choose for This Session..."));
    Button_CheckShowFolderTemporarily = addButton(showButtons, ID_BUTTON_CHANGE_TEMPORARY, _("Back to Permanent Folder"));
    Button_ShowFolder = addShowButton(showButtons, showFolder);
    showSizer->Add(showButtons, 0, wxBOTTOM, FromDIP(8));
    StaticText_SessionNote = new wxStaticText(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
    StaticText_SessionNote->SetMinSize(wxSize(FromDIP(200), -1));
    showSizer->Add(StaticText_SessionNote, 0, wxEXPAND);
    layout.AddHeading(_("Current Show Folder"));
    layout.AddWide(showSizer);

    // Only built when the base show folder feature is enabled.
    if (_xLights->IsShowBaseShowFolder()) {
        const auto baseFolder = [this]() { return wxString(_xLights->_outputManager.GetBaseShowDir()); };
        auto* baseSizer = new wxBoxSizer(wxVERTICAL);
        StaticText_BaseShowDir = addPath(baseSizer, ID_STATICTEXT_BASE_PATH, baseFolder);
        auto* baseButtons = new wxBoxSizer(wxHORIZONTAL);
        Button_ChangeBaseShowDir = addButton(baseButtons, ID_BUTTON_CHANGE_BASE, _("Choose Folder..."));
        Button_OpenBaseShowDir = addButton(baseButtons, ID_BUTTON_OPEN_BASE, _("Switch for This Session"));
        Button_OpenBaseShowDir->SetToolTip(_("Make the base show folder the show folder until xLights closes"));
        Button_ShowBaseFolder = addShowButton(baseButtons, baseFolder);
        Button_ClearBaseShowDir = addButton(baseButtons, ID_BUTTON_CLEAR_BASE, _("Clear"));
        Button_ClearBaseShowDir->SetToolTip(_("Stop using a base show folder"));
        baseSizer->Add(baseButtons, 0, wxBOTTOM, FromDIP(8));
        auto* updateSizer = new wxBoxSizer(wxHORIZONTAL);
        CheckBox_AutoUpdateBase = new wxCheckBox(page, ID_CHECKBOX_AUTO_UPDATE, _("Update from the base show folder each time the show folder opens"));
        updateSizer->Add(CheckBox_AutoUpdateBase, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, FromDIP(12));
        Button_UpdateBase = addButton(updateSizer, ID_BUTTON_UPDATE_BASE, _("Update Now"));
        baseSizer->Add(updateSizer);
        layout.AddHeading(_("Base Show Folder"));
        layout.AddText(_("Controllers and models can be brought in from a base show folder that several shows share."));
        layout.AddWide(baseSizer);
    }

    layout.AddHeading(_("Favorite Show Folders"));
    layout.AddText(_("Folders you switch between often. They are also in the File menu."));
    FavoritesList = new wxListCtrl(page, ID_LISTCTRL_FAVORITES, wxDefaultPosition, wxDefaultSize,
                                   wxLC_REPORT | wxLC_SINGLE_SEL);
    FavoritesList->SetMinSize(FromDIP(wxSize(300, 100)));
    FavoritesList->AppendColumn(_("Name"), wxLIST_FORMAT_LEFT, FromDIP(160));
    FavoritesList->AppendColumn(_("Folder"), wxLIST_FORMAT_LEFT, FromDIP(420));
    FavoritesList->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        event.Skip();
        FillListColumn(FavoritesList, 1);
    });
    layout.AddWide(FavoritesList, true);

    wxBoxSizer* favButtons = new wxBoxSizer(wxHORIZONTAL);
    Button_GoFavPermanent = addButton(favButtons, ID_BUTTON_GO_FAV_PERM, _("Switch to Folder"));
    Button_GoFavTemporary = addButton(favButtons, ID_BUTTON_GO_FAV_TEMP, _("Switch for This Session"));
    favButtons->AddStretchSpacer(1);
    Button_AddFavorite = addButton(favButtons, ID_BUTTON_ADD_FAV, _("Add Current"));
    Button_AddFavorite->SetToolTip(_("Make the current show folder a favorite"));
    Button_RenameFavorite = addButton(favButtons, ID_BUTTON_RENAME_FAV, _("Rename..."));
    Button_RenameFavorite->SetToolTip(_("Change the name shown in the File menu"));
    Button_RemoveFavorite = new wxButton(page, ID_BUTTON_REMOVE_FAV, _("Remove"));
    favButtons->Add(Button_RemoveFavorite, 0, wxALIGN_CENTER_VERTICAL);
    layout.AddWide(favButtons);
    layout.Finish();

    wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);
    mainSizer->Add(page, 1, wxEXPAND);
    mainSizer->Add(CreateStdDialogButtonSizer(wxCLOSE), 0, wxEXPAND | wxALL, FromDIP(10));
    SetEscapeId(wxID_CLOSE);

    LoadFavorites();
    RefreshFavoritesList();
    UpdateControlsState();

    SetSizerAndFit(mainSizer);
    wxSize size = GetSize();
    size.IncTo(FromDIP(wxSize(660, 440)));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    CenterOnParent();
    Button_ChangeShowDirPermanently->SetFocus();
}

ShowDirectoriesDialog::~ShowDirectoriesDialog()
{
}

void ShowDirectoriesDialog::UpdateControlsState()
{
    wxString currentDir = _xLights->CurrentDir;
    std::string baseShowDir = _xLights->_outputManager.GetBaseShowDir();
    bool permanent = (_xLights->_permanentShowFolder.empty() || _xLights->_permanentShowFolder == currentDir.ToStdString());
    bool readOnly = _xLights->IsReadOnlyMode();

    ShowDirectoryLabel->SetLabelText(currentDir.empty() ? _("No show folder chosen yet") : currentDir);
    ShowDirectoryLabel->SetToolTip(currentDir);
    Button_ShowFolder->Enable(!currentDir.empty());

    // The base-show-folder controls only exist when that feature is enabled.
    if (CheckBox_AutoUpdateBase != nullptr) {
        const bool hasBase = !baseShowDir.empty();
        CheckBox_AutoUpdateBase->SetValue(_xLights->_outputManager.IsAutoUpdateFromBaseShowDir());
        CheckBox_AutoUpdateBase->Enable(!readOnly);
        StaticText_BaseShowDir->SetLabelText(hasBase ? wxString(baseShowDir) : _("No base show folder"));
        StaticText_BaseShowDir->SetToolTip(baseShowDir);
        Button_UpdateBase->Enable(hasBase && !readOnly);
        Button_ClearBaseShowDir->Enable(hasBase && !readOnly);
        Button_OpenBaseShowDir->Enable(hasBase && !readOnly);
        Button_ShowBaseFolder->Enable(hasBase);
        Button_ChangeBaseShowDir->Enable(!readOnly);
    }

    Button_ChangeShowDirPermanently->Enable(!readOnly);
    Button_CheckShowFolderTemporarily->Enable(!readOnly);
    Button_ChangeTemporarilyAgain->Enable(!readOnly);
    Button_CheckShowFolderTemporarily->Show(!permanent);
    Button_CheckShowFolderTemporarily->SetToolTip(_xLights->_permanentShowFolder);

    wxString note = _("A folder chosen for this session is used only until xLights closes.");
    if (readOnly) {
        note = _("xLights is in read-only mode, so the show folder cannot be changed.");
    } else if (!permanent) {
        note = wxString::Format(_("Used for this session only. The permanent show folder is %s"), _xLights->_permanentShowFolder);
    }
    StaticText_SessionNote->SetLabelText(note);
    StaticText_SessionNote->SetToolTip(permanent ? wxString() : note);

    UpdateFavoriteButtons();
    ShowDirectoryLabel->GetParent()->Layout();
}

void ShowDirectoriesDialog::OnButtonChangeShowDirPermanently(wxCommandEvent& event)
{
    if (_xLights->PromptForShowDirectory(true)) {
        EndModal(wxID_OK);
        return;
    }
    UpdateControlsState();
}

void ShowDirectoriesDialog::OnButtonCheckShowFolderTemporarily(wxCommandEvent& event)
{
    _xLights->GetDisplayElementsPanel()->SetSequenceElementsModelsViews(nullptr, nullptr, nullptr);
    _xLights->GetLayoutPanel()->ClearUndo();
    wxASSERT(!_xLights->_permanentShowFolder.empty());
    if (_xLights->SetDir(_xLights->_permanentShowFolder, true)) {
        EndModal(wxID_OK);
        return;
    }
    UpdateControlsState();
}

void ShowDirectoriesDialog::OnButtonChangeTemporarilyAgain(wxCommandEvent& event)
{
    if (_xLights->PromptForShowDirectory(false)) {
        EndModal(wxID_OK);
        return;
    }
    UpdateControlsState();
}

void ShowDirectoriesDialog::OnButtonChangeBaseShowDir(wxCommandEvent& event)
{
    wxDirDialog DirDialog1(this, _("Choose Base Show Folder"), wxEmptyString, wxDD_DEFAULT_STYLE, wxDefaultPosition, wxDefaultSize, _T("wxDirDialog"));
    if (DirDialog1.ShowModal() == wxID_OK) {
        _xLights->SetBaseShowDir(DirDialog1.GetPath());
    }
    UpdateControlsState();
}

void ShowDirectoriesDialog::OnButtonOpenBaseShowDir(wxCommandEvent& event)
{
    _xLights->GetDisplayElementsPanel()->SetSequenceElementsModelsViews(nullptr, nullptr, nullptr);
    _xLights->GetLayoutPanel()->ClearUndo();
    if (_xLights->SetDir(_xLights->_outputManager.GetBaseShowDir(), false)) {
        EndModal(wxID_OK);
        return;
    }
    UpdateControlsState();
}

void ShowDirectoriesDialog::OnButtonClearBaseShowDir(wxCommandEvent& event)
{
    _xLights->SetBaseShowDir("");
    UpdateControlsState();
}

void ShowDirectoriesDialog::OnCheckBoxAutoUpdateBase(wxCommandEvent& event)
{
    _xLights->_outputManager.SetAutoUpdateFromBaseShowDir(CheckBox_AutoUpdateBase->IsChecked());
    _xLights->_outputModelManager.AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "OnCheckBox_AutoUpdateBaseClick");
    UpdateControlsState();
}

void ShowDirectoriesDialog::OnButtonUpdateBase(wxCommandEvent& event)
{
    SetCursor(wxCURSOR_WAIT);
    _xLights->waitForPingsToComplete();
    _xLights->UpdateFromBaseShowFolder(true);
    SetCursor(wxCURSOR_ARROW);
    UpdateControlsState();
}

// ---- Favorite (pinned) show folders ----

std::vector<ShowDirectoriesDialog::ShowFavorite> ShowDirectoriesDialog::ReadFavoritesFromConfig()
{
    std::vector<ShowFavorite> out;
    auto* config = GetXLightsConfig();
    for (int i = 0; i < MAX_SHOW_FAVORITES; ++i) {
        wxString path;
        if (!config->Read(FAV_KEY_PREFIX + std::to_string(i), &path) || path.IsEmpty()) {
            continue;
        }
        wxString name;
        config->Read(FAV_NAME_PREFIX + std::to_string(i), &name);
        if (name.IsEmpty()) {
            // Favorites saved before names existed - fall back to the folder name.
            name = FolderDisplayName(path);
        }
        out.push_back({ name, path });
    }
    return out;
}

void ShowDirectoriesDialog::LoadFavorites()
{
    _favorites = ReadFavoritesFromConfig();
}

void ShowDirectoriesDialog::SaveFavorites() const
{
    auto* config = GetXLightsConfig();
    for (int i = 0; i < MAX_SHOW_FAVORITES; ++i) {
        const std::string pathKey = FAV_KEY_PREFIX + std::to_string(i);
        const std::string nameKey = FAV_NAME_PREFIX + std::to_string(i);
        if (i < (int)_favorites.size()) {
            config->Write(pathKey, _favorites[i].path);
            config->Write(nameKey, _favorites[i].name);
        } else {
            config->DeleteEntry(pathKey);
            config->DeleteEntry(nameKey);
        }
    }
    config->Flush();
}

void ShowDirectoriesDialog::RefreshFavoritesList()
{
    if (FavoritesList == nullptr) return;
    FavoritesList->DeleteAllItems();
    for (const auto& f : _favorites) {
        const long row = FavoritesList->InsertItem(FavoritesList->GetItemCount(), f.name);
        FavoritesList->SetItem(row, 1, f.path);
    }
    FillListColumn(FavoritesList, 1);
    UpdateFavoriteButtons();
}

long ShowDirectoriesDialog::SelectedFavorite() const
{
    if (FavoritesList == nullptr) return wxNOT_FOUND;
    return FavoritesList->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
}

void ShowDirectoriesDialog::OnRenameFavorite(wxCommandEvent& event)
{
    const long sel = SelectedFavorite();
    if (sel == wxNOT_FOUND || sel >= (long)_favorites.size()) return;
    const wxString name = PromptFavoriteName(_favorites[sel].name, _("Rename Favorite"));
    if (name.IsEmpty()) return;
    _favorites[sel].name = name;
    SaveFavorites();
    RefreshFavoritesList();
    FavoritesList->SetItemState(sel, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
}

wxString ShowDirectoriesDialog::PromptFavoriteName(const wxString& suggested, const wxString& title)
{
    wxTextEntryDialog dlg(this, _("Name for this show folder"), title, suggested);
    if (dlg.ShowModal() != wxID_OK) return wxEmptyString;
    return dlg.GetValue().Trim(true).Trim(false);
}

bool ShowDirectoriesDialog::IsFavorite(const wxString& path) const
{
    return std::any_of(_favorites.begin(), _favorites.end(),
                       [&path](const ShowFavorite& f) { return f.path == path; });
}

void ShowDirectoriesDialog::UpdateFavoriteButtons()
{
    if (FavoritesList == nullptr) return;
    const bool readOnly = _xLights->IsReadOnlyMode();
    const bool hasSel = SelectedFavorite() != wxNOT_FOUND;
    Button_RemoveFavorite->Enable(hasSel && !readOnly);
    Button_RenameFavorite->Enable(hasSel && !readOnly);
    Button_GoFavPermanent->Enable(hasSel && !readOnly);
    Button_GoFavTemporary->Enable(hasSel && !readOnly);

    const wxString cur = _xLights->CurrentDir;
    Button_AddFavorite->Enable(!readOnly && !cur.IsEmpty() && !IsFavorite(cur) && (int)_favorites.size() < MAX_SHOW_FAVORITES);
}

void ShowDirectoriesDialog::SwitchToFolder(const wxString& dir, bool permanent)
{
    if (_xLights->IsReadOnlyMode()) return;
    if (_xLights->SwitchToShowFolder(dir, permanent)) {
        EndModal(wxID_OK);
        return;
    }
    UpdateControlsState();
}

void ShowDirectoriesDialog::OnAddFavorite(wxCommandEvent& event)
{
    const wxString cur = _xLights->CurrentDir;
    if (cur.IsEmpty() || IsFavorite(cur) || (int)_favorites.size() >= MAX_SHOW_FAVORITES) return;

    const wxString name = PromptFavoriteName(FolderDisplayName(cur), _("Add Favorite"));
    if (name.IsEmpty()) return; // cancelled, or blanked out

    _favorites.push_back({ name, cur });
    SaveFavorites();
    RefreshFavoritesList();
    const long row = (long)_favorites.size() - 1;
    FavoritesList->SetItemState(row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);
    UpdateFavoriteButtons();
}

void ShowDirectoriesDialog::OnRemoveFavorite(wxCommandEvent& event)
{
    const long sel = SelectedFavorite();
    if (sel == wxNOT_FOUND || sel >= (long)_favorites.size()) return;
    _favorites.erase(_favorites.begin() + sel);
    SaveFavorites();
    RefreshFavoritesList();
}

void ShowDirectoriesDialog::OnGoFavoritePermanent(wxCommandEvent& event)
{
    const long sel = SelectedFavorite();
    if (sel != wxNOT_FOUND && sel < (long)_favorites.size()) SwitchToFolder(_favorites[sel].path, true);
}

void ShowDirectoriesDialog::OnGoFavoriteTemporary(wxCommandEvent& event)
{
    const long sel = SelectedFavorite();
    if (sel != wxNOT_FOUND && sel < (long)_favorites.size()) SwitchToFolder(_favorites[sel].path, false);
}

void ShowDirectoriesDialog::OnFavoriteSelectionChanged(wxListEvent& event)
{
    UpdateFavoriteButtons();
}

void ShowDirectoriesDialog::OnFavoriteDoubleClick(wxListEvent& event)
{
    const long sel = SelectedFavorite();
    if (sel != wxNOT_FOUND && sel < (long)_favorites.size()) SwitchToFolder(_favorites[sel].path, true);
}
