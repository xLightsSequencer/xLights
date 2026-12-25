/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "RestoreBackupDialog.h"

#include <wx/button.h>
#include <wx/checklst.h>
#include <wx/dir.h>
#include <wx/display.h>
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/listbox.h>
#include <wx/log.h>
#include <wx/msgdlg.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/treectrl.h>
#include <pugixml.hpp>

#include <log.h>

#include "utils/UtilFunctions.h"

#include "globals.h"

#include "utils/ExternalHooks.h"
#include "shared/utils/wxUtilities.h"

struct BController {
    wxString Name;
    wxString Type;
    wxString IPCom;
    wxString Protocol;

    BController()
    {}
    BController(pugi::xml_node node)
    {
        ParseXML(node);
    }

    void ParseXML(pugi::xml_node node)
    {
        Name = node.attribute("Name").as_string();
        Type = node.attribute("Type").as_string();
        Protocol = node.attribute("Protocol").as_string();
        if (node.attribute("IP")) {
            IPCom = node.attribute("IP").as_string();
        }
        if (node.attribute("Port")) {
            IPCom = node.attribute("Port").as_string();
        }
    }

    [[nodiscard]] wxString ToString() const
    {
        return wxString::Format("%s:%s:%s\n", Name, IPCom, Protocol);
    }
};

struct BModel {
    wxString Name;
    wxString Type;
    wxString Layout;
    wxString StartChanel;

    BModel()
    {}
    BModel(pugi::xml_node node)
    {
        ParseXML(node);
    }

    void ParseXML(pugi::xml_node node)
    {
        Name = node.attribute("name").as_string();
        Type = node.attribute("DisplayAs").as_string();
        Layout = node.attribute("LayoutGroup").as_string();
        StartChanel = node.attribute("StartChannel").as_string();
    }

    [[nodiscard]] wxString ToString() const
    {
        return wxString::Format("%s:%s:%s\n", Name, Type, StartChanel);
    }
};

RestoreBackupDialog::RestoreBackupDialog(wxString const& showDir, wxString const& backupDir, wxWindow* parent):
    wxDialog(parent, wxID_ANY, _("Restore Backup"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _showDir(showDir), _backupDir(backupDir + wxFileName::GetPathSeparator() + "Backup")
{
    const int margin = FromDIP(12);
    const int gap = FromDIP(5);
    auto* top = new wxBoxSizer(wxVERTICAL);

    auto* backupsAndFiles = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3DSASH | wxSP_LIVE_UPDATE);
    backupsAndFiles->SetMinimumPaneSize(FromDIP(150));
    auto* backups = new wxPanel(backupsAndFiles);
    auto* backupsSizer = new wxBoxSizer(wxVERTICAL);
    backupsSizer->Add(new wxStaticText(backups, wxID_ANY, _("Backups, newest first")), 0, wxBOTTOM, gap);
    ListBoxBackups = new wxListBox(backups, wxID_ANY);
    backupsSizer->Add(ListBoxBackups, 1, wxEXPAND);
    backups->SetSizer(backupsSizer);

    auto* pages = new wxNotebook(backupsAndFiles, wxID_ANY);
    auto* layoutPage = new wxSplitterWindow(pages, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3DSASH | wxSP_LIVE_UPDATE);
    layoutPage->SetMinimumPaneSize(FromDIP(80));
    CheckListBoxLayout = new wxCheckListBox(layoutPage, wxID_ANY);
    TreeCtrlBackupLayout = new wxTreeCtrl(layoutPage, wxID_ANY);
    layoutPage->SplitVertically(CheckListBoxLayout, TreeCtrlBackupLayout, FromDIP(220));
    CheckListBoxSequences = new wxCheckListBox(pages, wxID_ANY);
    pages->AddPage(layoutPage, _("Controllers and Layout"), true);
    pages->AddPage(CheckListBoxSequences, _("Sequences"));
    backupsAndFiles->SplitVertically(backups, pages, FromDIP(220));
    top->Add(backupsAndFiles, 1, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, margin);

    auto* bottom = new wxBoxSizer(wxHORIZONTAL);
    StaticTextBackUpFolder = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE | wxST_NO_AUTORESIZE);
    StaticTextBackUpFolder->SetMinSize(wxSize(FromDIP(100), -1));
    bottom->Add(StaticTextBackUpFolder, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    ButtonRun = new wxButton(this, wxID_OK, _("Restore"));
    auto* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton(ButtonRun);
    buttons->AddButton(new wxButton(this, wxID_CANCEL));
    buttons->Realize();
    bottom->Add(buttons, 0, wxALIGN_CENTER_VERTICAL);
    top->Add(bottom, 0, wxALL | wxEXPAND, margin);
    SetSizer(top);

    ListBoxBackups->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { ShowSelectedBackup(); });
    CheckListBoxLayout->Bind(wxEVT_CHECKLISTBOX, [this](wxCommandEvent&) { ValidateWindow(); });
    CheckListBoxSequences->Bind(wxEVT_CHECKLISTBOX, [this](wxCommandEvent&) { ValidateWindow(); });
    ButtonRun->Bind(wxEVT_BUTTON, &RestoreBackupDialog::OnButtonRunClick, this);
    ButtonRun->SetDefault();
    SetEscapeId(wxID_CANCEL);

    SetMinSize(FromDIP(wxSize(600, 320)));
    wxSize size = FromDIP(wxSize(900, 520));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    CentreOnParent();

    ListBackupDir();
    ShowSelectedBackup();
    ListBoxBackups->SetFocus();
}

RestoreBackupDialog::~RestoreBackupDialog()
{
}

void RestoreBackupDialog::ValidateWindow()
{
    wxArrayInt laysel;
    CheckListBoxLayout->GetCheckedItems(laysel);
    wxArrayInt seqsel;
    CheckListBoxSequences->GetCheckedItems(seqsel);
    if (laysel.size() + seqsel.size() == 0) {
        ButtonRun->Enable(false);
    } else {
        ButtonRun->Enable(true);
    }
}

void RestoreBackupDialog::OnButtonRunClick(wxCommandEvent& event)
{
    _restoreFiles.clear();
    if (_restoreDir.empty()) {
        return;
    }

    for (size_t x = 0; x < CheckListBoxLayout->GetCount(); x++) {
        if (CheckListBoxLayout->IsChecked(x)) {
            _restoreFiles.push_back(CheckListBoxLayout->GetString(x));
        }
    }
    for (size_t x = 0; x < CheckListBoxSequences->GetCount(); x++) {
        if (CheckListBoxSequences->IsChecked(x)) {
            _restoreFiles.push_back(CheckListBoxSequences->GetString(x));
        }
    }
    if (_restoreFiles.empty()) {
        return;
    }
    if (wxMessageBox(wxString::Format("Replace the current versions in your show folder with these files from the backup? (%d selected)\n\nThis cannot be undone.", (int)_restoreFiles.size()),
                     "Restore Backup", wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES) {
        return;
    }
    EndDialog(wxID_OK);
}

void RestoreBackupDialog::ShowSelectedBackup()
{
    int sel = ListBoxBackups->GetSelection();
    if (sel == wxNOT_FOUND) {
        ValidateWindow();
        return;
    }
    auto const name = ListBoxBackups->GetString(sel);
    wxString const folder = _backupDir + wxFileName::GetPathSeparator() + name;

    if (wxDir::Exists(folder)) {
        _restoreDir = folder;
        PopulateLayoutDataBox(folder);
        PopulateLayoutList(folder);
        PopulateSequenceList(folder);
    }
    ValidateWindow();
}

void RestoreBackupDialog::ListBackupDir()
{
    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets
    

    StaticTextBackUpFolder->SetToolTip(_backupDir);
    if (!wxDir::Exists(_backupDir)) {
        spdlog::info("Backup folder doesnt exist: {}", (const char*)_backupDir.c_str());
        StaticTextBackUpFolder->SetLabelText("Backup folder not found: " + _backupDir);
        StaticTextBackUpFolder->SetForegroundColour(RedOrLightRed());
        return;
    }

    spdlog::info("Scanning Backup folder: {}", (const char*)_backupDir.c_str());

    wxDir directory;
    directory.Open(_backupDir);

    wxString folder;
    bool fcont = directory.IsOpened() && directory.GetFirst(&folder, wxEmptyString, wxDIR_DIRS);

    wxArrayString dirList;
    while (fcont) {
        dirList.Add(folder);
        fcont = directory.GetNext(&folder);
    }
    dirList.Sort(true);
    ListBoxBackups->Append(dirList);

    if (dirList.empty()) {
        StaticTextBackUpFolder->SetLabelText("No backups yet in " + _backupDir);
    } else {
        StaticTextBackUpFolder->SetLabelText("Backup folder: " + _backupDir);
        ListBoxBackups->SetSelection(0);
    }
}

void RestoreBackupDialog::PopulateLayoutDataBox(wxString const& folder)
{
    TreeCtrlBackupLayout->DeleteAllItems();
    auto treeRootID = TreeCtrlBackupLayout->AddRoot(folder);

    auto const controllers = LoadNetworkFile(folder);
    auto const models = LoadRGBEffectsFile(folder);

    auto curGroupID = TreeCtrlBackupLayout->AppendItem(treeRootID,
        wxString::Format("Controllers (%zu)", controllers.size()));
    TreeCtrlBackupLayout->SetItemHasChildren(curGroupID);
    for (auto const& c : controllers) {
        auto item = TreeCtrlBackupLayout->AppendItem(curGroupID, c.Name);
        TreeCtrlBackupLayout->SetItemHasChildren(item);
        TreeCtrlBackupLayout->AppendItem(item, "IP/Com: " + c.IPCom);
        TreeCtrlBackupLayout->AppendItem(item, "Type: " + c.Type);
        TreeCtrlBackupLayout->AppendItem(item, "Protocol: " + c.Protocol);
    }

    curGroupID = TreeCtrlBackupLayout->AppendItem(treeRootID,
        wxString::Format("Models (%zu)", models.size()));
    TreeCtrlBackupLayout->SetItemHasChildren(curGroupID);

    for (auto const& m : models) {
        wxTreeItemId item = TreeCtrlBackupLayout->AppendItem(curGroupID, m.Name);
        TreeCtrlBackupLayout->SetItemHasChildren(item);
        TreeCtrlBackupLayout->AppendItem(item, "Type: " + m.Type);
        TreeCtrlBackupLayout->AppendItem(item, "Start channel: " + m.StartChanel);
        TreeCtrlBackupLayout->AppendItem(item, "Preview: " + m.Layout);
    }

    TreeCtrlBackupLayout->Expand(treeRootID);
    wxTreeItemIdValue cookie;
    for (wxTreeItemId item = TreeCtrlBackupLayout->GetFirstChild(treeRootID, cookie); item.IsOk(); item = TreeCtrlBackupLayout->GetNextChild(treeRootID, cookie)) {
        TreeCtrlBackupLayout->Expand(item);
    }
    //TreeCtrlBackupLayout->ExpandAll();
}

void RestoreBackupDialog::PopulateLayoutList(wxString const& folder)
{
    CheckListBoxLayout->Clear();

    if (FileExists(wxFileName(folder, XLIGHTS_NETWORK_FILE))) {
        auto idx = CheckListBoxLayout->Append(XLIGHTS_NETWORK_FILE);
        CheckListBoxLayout->Check(idx);
    }
    if (FileExists(wxFileName(folder, XLIGHTS_RGBEFFECTS_FILE))) {
        auto idx = CheckListBoxLayout->Append(XLIGHTS_RGBEFFECTS_FILE);
        CheckListBoxLayout->Check(idx);
    }
    if (FileExists(wxFileName(folder, XLIGHTS_KEYBINDING_FILE))) {
        auto idx = CheckListBoxLayout->Append(XLIGHTS_KEYBINDING_FILE);
        CheckListBoxLayout->Check(idx);
    }
    if (FileExists(wxFileName(folder, XLIGHTS_PRESETS_FILE))) {
        auto idx = CheckListBoxLayout->Append(XLIGHTS_PRESETS_FILE);
        CheckListBoxLayout->Check(idx);
    }

}

void RestoreBackupDialog::PopulateSequenceList(wxString const& folder)
{
    CheckListBoxSequences->Clear();
    auto const sequences = GetSeqList(folder);
    for (auto const& s : sequences) {
        CheckListBoxSequences->Append(s);
    }
}

std::vector<BController> RestoreBackupDialog::LoadNetworkFile(wxString const& folder) const
{
    std::vector<BController> controllers;
    
    wxFileName networkFile;
    // load network
    networkFile.AssignDir(folder);
    networkFile.SetFullName(_(XLIGHTS_NETWORK_FILE));
    if (networkFile.FileExists()) {
        pugi::xml_document doc;
        if (doc.load_file(networkFile.GetFullPath().mb_str())) {
            for (pugi::xml_node e = doc.document_element().first_child(); e; e = e.next_sibling()) {
                if (std::string_view(e.name()) == "Controller") {
                    controllers.emplace_back(e);
                }
            }
        } else {
            spdlog::warn("Error loading networks file: {}.", (const char*)networkFile.GetFullPath().c_str());
        }
    } else {
        spdlog::warn("Network file not found: {}.", (const char*)networkFile.GetFullPath().c_str());
    }

    std::sort(controllers.begin(), controllers.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.Name < rhs.Name;
    });

    return controllers;
}

std::vector<BModel> RestoreBackupDialog::LoadRGBEffectsFile(wxString const& folder) const
{
    std::vector<BModel> models;

    
    wxFileName modelFile;
    // load rgb effects file
    modelFile.AssignDir(folder);
    modelFile.SetFullName(_(XLIGHTS_RGBEFFECTS_FILE));
    if (modelFile.FileExists()) {
        pugi::xml_document doc;
        if (doc.load_file(modelFile.GetFullPath().mb_str())) {
            pugi::xml_node root = doc.document_element();
            if (std::string_view(root.name()) == "xrgb") {
                for (pugi::xml_node e = root.first_child(); e; e = e.next_sibling()) {
                    if (std::string_view(e.name()) == "models") {
                        for (pugi::xml_node model = e.first_child(); model; model = model.next_sibling()) {
                            if (std::string_view(model.name()) == "model") {
                                models.emplace_back(model);
                            }
                        }
                    }
                    if (std::string_view(e.name()) == "effects") {
                        break;
                    }
                }
            } else {
                spdlog::warn("Error loading RGB Effects file: {}.", (const char*)modelFile.GetFullPath().c_str());
            }
        } else {
            spdlog::warn("Error loading RGB Effects file: {}.", (const char*)modelFile.GetFullPath().c_str());
        }
    } else {
        spdlog::warn("RGB Effects file not found: {}.", (const char*)modelFile.GetFullPath().c_str());
    }
    std::sort(models.begin(), models.end(), [](const auto& lhs, const auto& rhs) {
        return lhs.Name < rhs.Name;
    });
    return models;
}

wxArrayString RestoreBackupDialog::GetSeqList(wxString const& folder) const
{
    wxArrayString returnList;
    wxArrayString files;
    wxDir::GetAllFiles(folder, &files, "*.x*");
    files.Sort();
    for (size_t x = 0; x < files.size(); x++) {
        wxString name = files[x].SubString(folder.length(), files[x].size());
        if (name[0] == '/' || name[0] == '\\') {
            name = name.SubString(1, name.size());
        }
        if (!name.Contains("xlights_") && (name.Lower().EndsWith("xsq") || name.Lower().EndsWith("xml"))) {
            returnList.push_back(name);
        }
    }
    return returnList;
}
