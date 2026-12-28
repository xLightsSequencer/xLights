/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BatchRenderDialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/choicdlg.h>
#include <wx/dir.h>
#include <wx/display.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/time.h>

#include <algorithm>
#include <memory>

#include "preferences/PreferencesLayout.h"
#include "settings/XLightsConfigAdapter.h"
#include "utils/ExternalHooks.h"
#include "utils/FileUtils.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "globals.h"
#include "xLightsMain.h"
#include "xLightsApp.h"


#include "discovery/Discovery.h"
#include "setup/DiscoveryAuthDialog.h"
#include "controllers/FPP.h"
#include "outputs/OutputManager.h"

const long BatchRenderDialog::ID_MNU_SELECTALL = wxNewId();
const long BatchRenderDialog::ID_MNU_SELECTNONE = wxNewId();
const long BatchRenderDialog::ID_MNU_SELECTHIGH = wxNewId();
const long BatchRenderDialog::ID_MNU_DESELECTHIGH = wxNewId();
const long BatchRenderDialog::ID_MNU_SELECTFPP = wxNewId();
const long BatchRenderDialog::ID_MNU_SELECTFOLDER = wxNewId();

#define SORT_SEQ_NAME_COL 0
#define SORT_SEQ_TIME_COL 1

namespace {
// The first entries of FolderChoice. The subfolders follow.
constexpr int ALL_FOLDERS = 0;
constexpr int SHOW_FOLDER_ONLY = 1;
}

BEGIN_EVENT_TABLE(BatchRenderDialog, wxDialog)
EVT_TREELIST_ITEM_CONTEXT_MENU(wxID_ANY, BatchRenderDialog::SequenceListPopup)
END_EVENT_TABLE()

BatchRenderDialog::BatchRenderDialog(wxWindow* parent, OutputManager* outputManager) :
    wxDialog(parent, wxID_ANY, _("Batch Render"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER), m_outputManager(outputManager)
{
    auto* page = new wxPanel(this);
    FolderChoice = new wxChoice(page, wxID_ANY);
    FolderChoice->Append(_("All folders"));
    FolderChoice->Append(_("Show folder only"));
    FolderChoice->SetSelection(ALL_FOLDERS);
    FolderChoice->SetMinSize(wxSize(FromDIP(260), -1));
#ifdef __WXOSX__
    const wxString folderLabel = _("Folder:");
#else
    const wxString folderLabel = _("Folder");
#endif
    auto* folderRow = new wxBoxSizer(wxHORIZONTAL);
    folderRow->Add(new wxStaticText(page, wxID_ANY, folderLabel), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(10));
    folderRow->Add(FolderChoice, 0, wxALIGN_CENTER_VERTICAL);

    CheckListBox_Sequences = new wxTreeListCtrl(page, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxTL_CHECKBOX | wxTL_MULTIPLE, "ID_TREELISTVIEW_SEQUENCES");
    CheckListBox_Sequences->SetMinSize(FromDIP(wxSize(620, 120)));
    CheckListBox_Sequences->AppendColumn(_("Sequence"), wxCOL_WIDTH_AUTOSIZE, wxALIGN_LEFT, wxCOL_RESIZABLE | wxCOL_SORTABLE);
    CheckListBox_Sequences->AppendColumn(_("Modified"), FromDIP(150), wxALIGN_LEFT, wxCOL_RESIZABLE | wxCOL_SORTABLE);
    CheckListBox_Sequences->AppendColumn(_("Last render"), FromDIP(150), wxALIGN_LEFT, wxCOL_RESIZABLE | wxCOL_SORTABLE);

    auto* selection = new wxBoxSizer(wxHORIZONTAL);
    auto addSelect = [&](long id, const wxString& label) {
        auto* button = new wxButton(page, id, label);
        button->Bind(wxEVT_BUTTON, &BatchRenderDialog::OnPopupCommand, this);
        selection->Add(button, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    };
    addSelect(ID_MNU_SELECTALL, _("Select All"));
    addSelect(ID_MNU_SELECTNONE, _("Select None"));
    addSelect(ID_MNU_SELECTFPP, _("From FPP Playlist..."));
    StaticText_Selected = new wxStaticText(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxALIGN_RIGHT | wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    StaticText_Selected->SetToolTip(_("Only the ticked sequences in the list above are rendered."));
    selection->Add(StaticText_Selected, 1, wxALIGN_CENTER_VERTICAL);

    CheckBox_ForceHighDefinition = new wxCheckBox(page, wxID_ANY, _("Force high definition"));
    CheckBox_ForceHighDefinition->SetValue(true);
    CheckBox_ValidateAssets = new wxCheckBox(page, wxID_ANY, _("Check for missing or relocated files"));

    PreferencesLayout layout(page);
    // Not AddRow: a label column would indent the check boxes on macOS.
    layout.AddWide(folderRow);
    layout.AddWide(CheckListBox_Sequences, true);
    layout.AddWide(selection);
    layout.AddCheckBox(CheckBox_ForceHighDefinition, _("Render at full detail even when Low Definition Render is on."));
    layout.AddCheckBox(CheckBox_ValidateAssets, _("Lists them in the Issues column of the progress window."));
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    Button_Ok = static_cast<wxButton*>(FindWindow(wxID_OK));
    Button_Ok->SetLabel(_("Render"));
    SetSizerAndFit(sizer);

    auto* config = GetXLightsConfig();
    auto seqSortCol = config->ReadLong("BatchRendererSortCol", SORT_SEQ_NAME_COL);
    auto seqSortOrder = config->ReadBool("BatchRendererSortOrder", true);
    CheckListBox_Sequences->SetSortColumn(seqSortCol, seqSortOrder);
    CheckBox_ValidateAssets->SetValue(config->ReadBool("BatchRendererValidateAssets", true));

    FolderChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { FillSequenceList(); });
    CheckListBox_Sequences->Bind(wxEVT_TREELIST_ITEM_CHECKED, [this](wxTreeListEvent&) { ValidateWindow(); });
    Bind(wxEVT_BUTTON, &BatchRenderDialog::OnButton_OkClick, this, wxID_OK);
    Bind(wxEVT_BUTTON, &BatchRenderDialog::OnButton_CancelClick, this, wxID_CANCEL);
    Bind(wxEVT_INIT_DIALOG, &BatchRenderDialog::OnInit, this);

    ValidateWindow();
    CheckListBox_Sequences->SetFocus();
}

void BatchRenderDialog::SequenceListPopup(wxTreeListEvent& event)
{
    wxMenu mnu;
    mnu.Append(ID_MNU_SELECTALL, "Select All");
    mnu.Append(ID_MNU_SELECTNONE, "Select None");
    mnu.Append(ID_MNU_SELECTHIGH, "Select Highlighted");
    mnu.Append(ID_MNU_DESELECTHIGH, "Deselect Highlighted");

    wxTreeListItem item = event.GetItem();
    if (item.IsOk()) {
        m_contextMenuFolder = wxFileName(CheckListBox_Sequences->GetItemText(item)).GetPath();
        mnu.Append(ID_MNU_SELECTFOLDER, m_contextMenuFolder.IsEmpty()
            ? "Select All In Root Folder"
            : wxString::Format("Select All In \"%s\"", m_contextMenuFolder));
    }

    mnu.Append(ID_MNU_SELECTFPP, "Select From FPP Playlist");

    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&BatchRenderDialog::OnPopupCommand, nullptr, this);
    PopupMenu(&mnu);
}

void BatchRenderDialog::OnPopupCommand(wxCommandEvent& event) {
    int id = event.GetId();
    if (id == ID_MNU_SELECTFPP) {
        SelectFromFPPPlayList();
        return;
    }
    CheckListBox_Sequences->Freeze();
    wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        bool isChecked = CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED;
        bool isSelected = CheckListBox_Sequences->IsSelected(item);
        if (id == ID_MNU_SELECTALL && !isChecked) {
            CheckListBox_Sequences->CheckItem(item);
        } else if (id == ID_MNU_SELECTNONE && isChecked) {
            CheckListBox_Sequences->UncheckItem(item);
        } else if (id == ID_MNU_SELECTHIGH && !isChecked && isSelected) {
            CheckListBox_Sequences->CheckItem(item);
        } else if (id == ID_MNU_DESELECTHIGH && isChecked && isSelected) {
            CheckListBox_Sequences->UncheckItem(item);
        } else if (id == ID_MNU_SELECTFOLDER && !isChecked &&
                   wxFileName(CheckListBox_Sequences->GetItemText(item)).GetPath() == m_contextMenuFolder) {
            CheckListBox_Sequences->CheckItem(item);
        }
        item = CheckListBox_Sequences->GetNextItem(item);
    }
    CheckListBox_Sequences->Thaw();
    ValidateWindow();
}

wxArrayString BatchRenderDialog::GetFileList() const
{
    wxArrayString lst;
    wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        if (CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED) {
            wxString sequences = CheckListBox_Sequences->GetItemText(item);
            lst.push_back(sequences);
        }
        item = CheckListBox_Sequences->GetNextItem(item);
    }

    return lst;
}

// wxProgressDialog::Pulse() runs a nested event loop on every call. Pulsing per
// directory both dominates the scan and makes AppKit step the just-shown dialog's
// animations from that nested loop ("Animating backwards in time!" on the console),
// so put the dialog up only if the scan is actually slow and pulse at a fixed rate.
class SeqScanProgress {
public:
    explicit SeqScanProgress(wxWindow* parent) : m_parent(parent), m_start(wxGetUTCTimeMillis()) {}

    // Cheap enough to gate every file visited: nothing but a clock read happens
    // until an update is actually due, so the caller can skip formatting a
    // message it would only throw away.
    [[nodiscard]] bool Due() const {
        return Due(wxGetUTCTimeMillis());
    }

    void Pulse(const wxString& msg) {
        const wxLongLong now = wxGetUTCTimeMillis();
        if (!Due(now)) {
            return;
        }
        if (m_dlg == nullptr) {
            m_dlg = std::make_unique<wxProgressDialog>("Searching for Sequences", msg, 100, m_parent);
        } else {
            m_dlg->Pulse(msg);
        }
        m_last = now;
    }

    void Done() {
        if (m_dlg != nullptr) {
            m_dlg->Update(100);
            m_dlg->Hide();
        }
    }

private:
    [[nodiscard]] bool Due(wxLongLong now) const {
        return m_dlg == nullptr ? (now - m_start >= SHOW_DELAY_MS)
                                : (now - m_last >= PULSE_INTERVAL_MS);
    }

    static constexpr long SHOW_DELAY_MS = 400;
    static constexpr long PULSE_INTERVAL_MS = 100;

    wxWindow* m_parent;
    wxLongLong m_start;
    wxLongLong m_last { 0 };
    std::unique_ptr<wxProgressDialog> m_dlg;
};

namespace {
class SeqFileTraverser : public wxDirTraverser {
public:
    SeqFileTraverser(const wxString& root, wxArrayString& out, SeqScanProgress* prgs)
        : m_root(root), m_out(out), m_prgs(prgs) {}

    wxDirTraverseResult OnFile(const wxString& path) override {
        wxString lower = path.Lower();
        if (!lower.EndsWith(".xsq") && !lower.EndsWith(".xml"))
            return wxDIR_CONTINUE;
        if (path.Contains("\\._") || path.Contains("/._"))
            return wxDIR_CONTINUE;
        wxString name = path.Mid(m_root.length());
        if (!name.IsEmpty() && (name[0] == '/' || name[0] == '\\'))
            name = name.Mid(1);
        if (!name.Contains("xlights_"))
            m_out.push_back(name);
        if (m_prgs != nullptr && m_prgs->Due())
            m_prgs->Pulse(wxString::Format("Found %d sequences...", (int)m_out.size()));
        return wxDIR_CONTINUE;
    }

    wxDirTraverseResult OnDir(const wxString& path) override {
        wxString upper = path.Upper();
        if (upper.Contains("\\BACKUP") || upper.Contains("/BACKUP") ||
            upper.Contains("\\._") || upper.Contains("/._"))
            return wxDIR_IGNORE;
        if (m_prgs)
            m_prgs->Pulse(wxFileName(path).GetFullName());
        return wxDIR_CONTINUE;
    }

private:
    wxString m_root;
    wxArrayString& m_out;
    SeqScanProgress* m_prgs;
};
} // namespace

void BatchRenderDialog::GetSeqList(const wxString& folder, SeqScanProgress* prgs)
{
    wxArrayString files;
    wxDir dir(folder);
    if (dir.IsOpened()) {
        SeqFileTraverser traverser(folder, files, prgs);
        dir.Traverse(traverser, wxEmptyString, wxDIR_FILES | wxDIR_DIRS);
    }
    files.Sort();
    for (const auto& name : files) {
        allFiles.push_back(name);
    }
}

// The folders in the show folder that hold sequences, at any depth.
void BatchRenderDialog::FillFolderList()
{
    wxArrayString folders;
    for (const auto& name : allFiles) {
        const size_t end = name.find_first_of("/\\");
        if (end != wxString::npos && folders.Index(name.Left(end)) == wxNOT_FOUND) {
            folders.Add(name.Left(end));
        }
    }
    folders.Sort();
    FolderChoice->Append(folders);
}

bool BatchRenderDialog::Prepare(const wxString& showDir)
{
    SeqScanProgress prgs(this);
    showDirectory = showDir;
    prgs.Pulse("Searching for Sequences");
    GetSeqList(showDir, &prgs);
    FillFolderList();

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        int filterSelect { -1 };
        wxString folderSelect;
        config->Read("BatchRendererFilterSelection", &filterSelect);
        config->Read("BatchRendererFolderSelection", &folderSelect);
        const int folder = FolderChoice->FindString(folderSelect, true);
        if (filterSelect == 1) {
            FolderChoice->SetSelection(SHOW_FOLDER_ONLY);
        } else if (folder > SHOW_FOLDER_ONLY) {
            FolderChoice->SetSelection(folder);
        }

        prgs.Pulse("Processing sequences...");

        const bool hasTicks = config->GetEntryType("BatchRendererTickedList") != XLightsConfigAdapter::EntryType::Unknown;
        for (const auto& saved : config->ReadStringList(hasTicks ? "BatchRendererTickedList" : "BatchRendererItemList")) {
            _ticked.insert(wxString::FromUTF8(saved));
        }
        FillSequenceList();
    }
    prgs.Done();
    ValidateWindow();
    return true;
}

void BatchRenderDialog::OnInit(wxInitDialogEvent& event)
{
    wxSize size = FromDIP(wxSize(780, 560));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    Center();
    wxPoint loc = wxDefaultPosition;
    wxSize sz;
    LoadWindowPosition("BatchRendererPos", sz, loc);
    if (loc.x != -1) {
        sz.IncTo(GetMinSize());
        SetPosition(loc);
        SetSize(sz);
    }
    EnsureWindowIsOnScreen(this);
    Layout();
}

void BatchRenderDialog::RememberTicks()
{
    for (wxTreeListItem item = CheckListBox_Sequences->GetFirstItem(); item.IsOk(); item = CheckListBox_Sequences->GetNextItem(item)) {
        if (CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED) {
            _ticked.insert(CheckListBox_Sequences->GetItemText(item));
        } else {
            _ticked.erase(CheckListBox_Sequences->GetItemText(item));
        }
    }
}

void BatchRenderDialog::FillSequenceList()
{
    RememberTicks();

    CheckListBox_Sequences->Freeze();
    CheckListBox_Sequences->DeleteAllItems();
    for (const auto& name : allFiles) {
        if (isFileInFolder(name)) {
            wxTreeListItem item = CheckListBox_Sequences->AppendItem(CheckListBox_Sequences->GetRootItem(), name);
            DisplayDateModified(name.ToStdString(), item);
            DisplayDateRendered(name.ToStdString(), item);
            if (_ticked.count(name) != 0) {
                CheckListBox_Sequences->CheckItem(item);
            }
        }
    }
    CheckListBox_Sequences->SetColumnWidth(0, wxCOL_WIDTH_AUTOSIZE);
    CheckListBox_Sequences->Thaw();
    ValidateWindow();
}

void BatchRenderDialog::ValidateWindow()
{
    Button_Ok->Enable(UpdateCount() != 0);
}

void BatchRenderDialog::OnButton_OkClick(wxCommandEvent& event)
{
    const wxArrayString rendered = GetFileList();
    SaveSettings(rendered);
    xLightsFrame* frame = static_cast<xLightsFrame*>(GetParent());
    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        // FPP Connect's "Select Batch Render" takes this list as what was rendered, so Cancel leaves it alone.
        std::vector<std::string> names;
        for (const auto& name : rendered) {
            names.push_back(name.utf8_string());
        }
        config->WriteStringList("BatchRendererItemList", names);
        config->Write("BatchRendererGridIconBackgrounds", frame->GridIconBackgrounds());
        config->Write("BatchRendererGroupEffectBackgrounds", frame->ShowGroupEffectIndicator());
    }
    if(frame->GridIconBackgrounds()) {
        frame->SetGridIconBackgrounds(false);
    }
    if(frame->ShowGroupEffectIndicator()) {
        frame->SetShowGroupEffectIndicator(false);
    }
    EndDialog(wxID_OK);
}

void BatchRenderDialog::OnButton_CancelClick(wxCommandEvent& event)
{
    RememberTicks();
    wxArrayString ticked;
    for (const auto& name : allFiles) {
        if (_ticked.count(name) != 0) {
            ticked.Add(name);
        }
    }
    SaveSettings(ticked);
    EndDialog(wxID_CANCEL);
}

bool BatchRenderDialog::isFileInFolder(const wxString& file) const {
    const int choice = FolderChoice->GetSelection();
    if (choice == ALL_FOLDERS) {
        return true;
    }
    if (choice == SHOW_FOLDER_ONLY) {
        return !file.Contains("/") && !file.Contains("\\");
    }
    const wxString folder = FolderChoice->GetString(choice);
    if (file.StartsWith(folder + "\\") || file.StartsWith(folder + "/")) {
        return true;
    }
    return false;
}

uint32_t BatchRenderDialog::UpdateCount()
{
    uint32_t selected { 0 };
    uint32_t total { 0 };

    auto item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        if (CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED) {
            selected++;
        }
        total++;
        item = CheckListBox_Sequences->GetNextItem(item);
    }

    RememberTicks();
    const auto ticked = (uint32_t)std::count_if(allFiles.begin(), allFiles.end(), [this](const wxString& name) { return _ticked.count(name) != 0; });
    wxString text = total == 0 ? wxString(_("No sequences in this folder")) : wxString::Format(_("%u of %u selected"), selected, total);
    if (ticked > selected) {
        text += wxString::Format(_(", %u in other folders skipped"), ticked - selected);
    }
    StaticText_Selected->SetLabel(text);
    return selected;
}

void BatchRenderDialog::SaveSettings(const wxArrayString& ticked)
{
    std::vector<std::string> selected;
    for (const auto& name : ticked) {
        selected.push_back(name.utf8_string());
    }

    unsigned int sortCol { SORT_SEQ_NAME_COL };
    bool ascendingOrder { true };

    CheckListBox_Sequences->GetSortColumn(&sortCol, &ascendingOrder);

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        config->WriteStringList("BatchRendererTickedList", selected);
        const int folder = FolderChoice->GetSelection();
        config->Write("BatchRendererFilterSelection", folder == SHOW_FOLDER_ONLY ? 1 : 0);
        config->Write("BatchRendererFolderSelection", folder > SHOW_FOLDER_ONLY ? FolderChoice->GetString(folder) : wxString());
        config->Write("BatchRendererSortCol", sortCol);
        config->Write("BatchRendererSortOrder", ascendingOrder);
        config->Write("BatchRendererValidateAssets", CheckBox_ValidateAssets->IsChecked());
    }
    SaveWindowPosition("BatchRendererPos", this);
}

void BatchRenderDialog::DisplayDateModified(std::string const& fileName, wxTreeListItem& item) const
{
    const wxString xsqName = showDirectory + wxFileName::GetPathSeparator() + fileName;
    if (FileUtils::FileExistsNoDownload(ToUTF8(xsqName))) {
        wxDateTime last_modified_time(wxFileModificationTime(xsqName));
        CheckListBox_Sequences->SetItemText(item, 1, last_modified_time.Format(wxT(" %Y-%m-%d %H:%M:%S ")));
    }
}

void BatchRenderDialog::DisplayDateRendered(std::string const& fileName, wxTreeListItem& item) const {
    xLightsFrame* frame = static_cast<xLightsFrame*>(GetParent());

    wxString fseqName = showDirectory + wxFileName::GetPathSeparator() + fileName.substr(0, fileName.length() - 4) + ".fseq";
    if (frame->GetFseqDirectory() != showDirectory || !FileUtils::FileExistsNoDownload(ToUTF8(fseqName))) {
        // The FSEQ folder is flat: a sequence in a show subfolder renders to <fseqDir>/<name>.fseq.
        fseqName = wxString(frame->GetFseqDirectory()) + wxFileName::GetPathSeparator() + wxFileName(fileName).GetName() + ".fseq";
    }

    if (FileUtils::FileExistsNoDownload(ToUTF8(fseqName))) {
        wxDateTime last_modified_time(wxFileModificationTime(fseqName));
        CheckListBox_Sequences->SetItemText(item, 2, last_modified_time.Format(wxT(" %Y-%m-%d %H:%M:%S ")));
    }
}

void BatchRenderDialog::SelectFromFPPPlayList()
{
    wxDiscoveryDelegate delegate(this);
    auto instances = xLightsApp::GetFrame()->DiscoverFPPInstances(&delegate);

    wxArrayString itemList;
    std::transform(instances.begin(), instances.end(), std::back_inserter(itemList),
                   [](auto const& it) { return it->hostName + " " + it->ipAddress; });

    if (itemList.empty()) {
        DisplayInfo("No FPP was found on the network.", this);
        return;
    }

    wxSingleChoiceDialog dlg(this, "Select an FPP Device", "FPP", itemList);

    if (dlg.ShowModal() == wxID_OK) {
        int const index = dlg.GetSelection();

        if (index >= 0 && index < (int)instances.size()) {
            FPP* fpp { nullptr };
            auto it = instances.begin();
            std::advance(it, index);
            fpp = *it;
            if (fpp != nullptr) {
                wxArrayString wxplaylists;
                std::transform(fpp->playlists.begin(), fpp->playlists.end(), std::back_inserter(wxplaylists),
                               [](auto const& it) { return it; });

                wxSingleChoiceDialog dlg(this, "Select an FPP Playlist", "Playlist", wxplaylists);

                if (dlg.ShowModal() == wxID_OK) {
                    auto const selected_playlist = dlg.GetStringSelection();
                    auto const playlist_items = fpp->GetPlaylistItems(selected_playlist);

                    wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
                    while (item.IsOk()) {
                        auto const seq = CheckListBox_Sequences->GetItemText(item);
                        wxFileName file(seq);
                        file.SetExt("fseq");
                        auto it = std::find(playlist_items.begin(), playlist_items.end(), file.GetFullName());
                        if (it != playlist_items.end()) {
                            CheckListBox_Sequences->CheckItem(item);
                        }
                        item = CheckListBox_Sequences->GetNextItem(item);
                    }
                    ValidateWindow();
                }
            }
        }
    }
}
