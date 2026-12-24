/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ShowFolderSearchDialog.h"

#include <wx/button.h>
#include <wx/dir.h>
#include <wx/display.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/progdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/wfstream.h>
#include <wx/txtstrm.h>
#include "utils/ExternalHooks.h"
#include "shared/utils/wxUtilities.h"
#include "xLightsMain.h"

#include <log.h>
#include <wx/regex.h>

#include <algorithm>
#include <map>
#include <set>

#if defined(__WXMSW__)
static constexpr const char* SHOW_IN_FILE_MANAGER = "Show in Explorer";
#elif defined(__WXOSX__)
static constexpr const char* SHOW_IN_FILE_MANAGER = "Show in Finder";
#else
static constexpr const char* SHOW_IN_FILE_MANAGER = "Show in File Manager";
#endif

ShowFolderSearchDialog::ShowFolderSearchDialog(xLightsFrame* parent) :
    wxDialog(parent, wxID_ANY, _("Search for Show Folders"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _xLights(parent)
{
    const int gap = FromDIP(10);
    StaticText_Info = new wxStaticText(this, wxID_ANY, wxEmptyString);

    ListCtrl_Folders = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
    ListCtrl_Folders->SetMinSize(FromDIP(wxSize(300, 120)));
    ListCtrl_Folders->AppendColumn(_("Folder"), wxLIST_FORMAT_LEFT, FromDIP(460));
    ListCtrl_Folders->AppendColumn(_("Times Opened"), wxLIST_FORMAT_LEFT, FromDIP(110));

    ButtonOpen = new wxButton(this, wxID_ANY, SHOW_IN_FILE_MANAGER);
    ButtonTemp = new wxButton(this, wxID_ANY, _("Switch for This Session"));
    ButtonTemp->SetToolTip(_("Use the folder until xLights closes"));
    ButtonPermanent = new wxButton(this, wxID_ANY, _("Switch to Folder"));
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(ButtonPermanent, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, FromDIP(8));
    buttons->Add(ButtonTemp, 0, wxRIGHT | wxALIGN_CENTER_VERTICAL, FromDIP(8));
    buttons->Add(ButtonOpen, 0, wxALIGN_CENTER_VERTICAL);
    buttons->AddStretchSpacer();
    buttons->Add(CreateStdDialogButtonSizer(wxCLOSE), 0, wxALIGN_CENTER_VERTICAL);
    ButtonTemp->MoveAfterInTabOrder(ButtonPermanent);
    ButtonOpen->MoveAfterInTabOrder(ButtonTemp);
    ButtonPermanent->SetDefault();
    SetEscapeId(wxID_CLOSE);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(StaticText_Info, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    sizer->Add(ListCtrl_Folders, 1, wxEXPAND | wxALL, gap);
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);

    ListCtrl_Folders->Bind(wxEVT_LIST_ITEM_SELECTED, &ShowFolderSearchDialog::OnListCtrl_FoldersItemSelect, this);
    ListCtrl_Folders->Bind(wxEVT_LIST_ITEM_DESELECTED, &ShowFolderSearchDialog::OnListCtrl_FoldersItemSelect, this);
    ListCtrl_Folders->Bind(wxEVT_LIST_ITEM_ACTIVATED, &ShowFolderSearchDialog::OnButtonPermanentClick, this);
    ButtonTemp->Bind(wxEVT_BUTTON, &ShowFolderSearchDialog::OnButtonTempClick, this);
    ButtonPermanent->Bind(wxEVT_BUTTON, &ShowFolderSearchDialog::OnButtonPermanentClick, this);
    ButtonOpen->Bind(wxEVT_BUTTON, &ShowFolderSearchDialog::OnButtonOpenClick, this);

    FindShowFolders(FindLogFiles(FindLogFolders()));
    ValidateWindow();

    SetSizerAndFit(sizer);
    wxSize size = FromDIP(wxSize(700, 400));
    size.IncTo(GetSize());
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    CenterOnParent();
    ListCtrl_Folders->SetFocus();
}

ShowFolderSearchDialog::~ShowFolderSearchDialog()
{
}

void ShowFolderSearchDialog::ValidateWindow()
{
    const bool selected = ListCtrl_Folders->GetSelectedItemCount() > 0;
    ButtonOpen->Enable(selected);
    ButtonPermanent->Enable(selected);
    ButtonTemp->Enable(selected);
    StaticText_Info->SetLabel(ListCtrl_Folders->GetItemCount() == 0 ?
        _("No show folders found in the xLights log files on this computer.") :
        _("Show folders opened on this computer before, found in the xLights log files."));
}

std::vector<ShowFolderSearchDialog::LogFolder> ShowFolderSearchDialog::FindLogFolders() const
{
    std::vector<LogFolder> folders;
    folders.push_back({ wxString(GetLogFileFolder().string()), wxDIR_DEFAULT });

    // Older releases wrote their logs elsewhere; those files are never rotated
    // away once the app moves, so they hold the longest show-folder history.
    // Searched non-recursively: these are shared system folders.
#if defined(_WIN32) || defined(__WXMSW__)
    // log4cpp (<= 2026.03) and spdlog (2026.04 - 2026.06) logged straight into %APPDATA%
    wxString appData;
    if (wxGetEnv("APPDATA", &appData) && !appData.empty()) {
        folders.push_back({ appData, wxDIR_FILES });
    }
#elif !defined(__APPLE__)
    // Linux logged to /tmp until 2026.15
    folders.push_back({ "/tmp", wxDIR_FILES });
#endif
    return folders;
}

wxArrayString ShowFolderSearchDialog::FindLogFiles(std::vector<LogFolder> const& folders) const
{
    std::set<wxString> unique;
    for (auto const& [folder, flags] : folders) {
        if (!wxDir::Exists(folder)) {
            continue;
        }
        // wxDir filespecs are a single wildcard; "a*|b*" matches nothing
        for (auto const& spec : { "xLights_spdlog*", "xLights_l4cpp.log*" }) {
            wxArrayString found;
            GetAllFilesInDir(folder, found, spec, flags);
            unique.insert(found.begin(), found.end());
        }
    }
    wxArrayString files;
    for (auto const& f : unique) {
        files.push_back(f);
    }
    return files;
}

void ShowFolderSearchDialog::FindShowFolders(wxArrayString const& logs) {
    std::map<wxString, int> showFolders;
    //Show directory set to : D:\lights_data\cubicle.
    static wxRegEx logregex("Show directory set to : (.*)\\.");
    wxProgressDialog dlg("Searching Log Files", "Searching log files", logs.size(), this, wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT);
    dlg.Show();
    int i{ 0 };
    for (auto const& log : logs) {
        if (FileExists(log)) {
            dlg.Update(i, "Reading " + log);
            wxFileName fn(log);
            wxFileInputStream input(fn.GetFullPath());
            if (input.IsOk()) {
                wxTextInputStream text(input);
                int lineCount = 0;
                while (!input.Eof()) {
                    wxString const& line = text.ReadLine();
                    if ((++lineCount % 1000) == 0) {
                        dlg.Pulse();
                    }
                    if (line.Contains("Show directory set to")) {
                        if (logregex.Matches(line)) {
                            wxString const& folder = logregex.GetMatch(line, 1);
                            if (wxDir::Exists(folder)) {
                                if (showFolders.find(folder) == showFolders.end()) {
                                    showFolders[folder] = 1;
                                } else {
                                    showFolders[folder]++;
                                }
                            }
                        }
                    }
                }
            }
        }
        if (dlg.WasCancelled()) {
            break;
        }
#if defined(_DEBUG)
        break;
#endif
        ++i;
    }

    ListCtrl_Folders->Freeze();
    ListCtrl_Folders->DeleteAllItems();

    for (auto const& [folder,opens ]: showFolders) {
        auto item = ListCtrl_Folders->InsertItem(ListCtrl_Folders->GetItemCount(), folder);
        ListCtrl_Folders->SetItem(item, 1, wxString::Format("%i", opens));
    }
    if (!showFolders.empty()) {
        ListCtrl_Folders->SetColumnWidth(0, wxLIST_AUTOSIZE);
        ListCtrl_Folders->SetColumnWidth(0, std::max(ListCtrl_Folders->GetColumnWidth(0), FromDIP(460)));
    }
    ListCtrl_Folders->Thaw();
}

void ShowFolderSearchDialog::OnListCtrl_FoldersItemSelect(wxListEvent& event)
{
    const long selected = ListCtrl_Folders->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    _selectedFolder = selected == wxNOT_FOUND ? wxString() : ListCtrl_Folders->GetItemText(selected);
    ValidateWindow();
}

void ShowFolderSearchDialog::OnButtonTempClick(wxCommandEvent& event)
{
    if (!_selectedFolder.empty()) {
        _xLights->SetDir(_selectedFolder, false);
    }
    EndDialog(0);
}

void ShowFolderSearchDialog::OnButtonPermanentClick(wxCommandEvent& event)
{
    if (!_selectedFolder.empty()) {
        _xLights->SetDir(_selectedFolder, true);
    }
    EndDialog(0);
}

void ShowFolderSearchDialog::OnButtonOpenClick(wxCommandEvent& event) {
    if (!_selectedFolder.empty()) {
        wxLaunchDefaultApplication(_selectedFolder);
    }
}
