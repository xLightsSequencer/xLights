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

//(*InternalHeaders(BatchRenderDialog)
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/choicdlg.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/textctrl.h>
//*)

#include <wx/dir.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/time.h>

#include <memory>
#include <set>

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
#include "render/Element.h"
#include "render/SequenceElements.h"
#include "render/SequenceFile.h"
#include "render/SequenceMedia.h"

//(*IdInit(BatchRenderDialog)
const wxWindowID BatchRenderDialog::ID_CHOICE_FILTER = wxNewId();
const wxWindowID BatchRenderDialog::ID_CHOICE_FOLDER = wxNewId();
const wxWindowID BatchRenderDialog::ID_STATICTEXT1 = wxNewId();
const wxWindowID BatchRenderDialog::ID_TEXTCTRL1 = wxNewId();
const wxWindowID BatchRenderDialog::ID_CHECKBOX1 = wxNewId();
const wxWindowID BatchRenderDialog::ID_PANEL_HOLDER = wxNewId();
const wxWindowID BatchRenderDialog::ID_BUTTON1 = wxNewId();
const wxWindowID BatchRenderDialog::ID_BUTTON2 = wxNewId();
//*)

const long BatchRenderDialog::ID_MNU_SELECTALL = wxNewId();
const long BatchRenderDialog::ID_MNU_SELECTNONE = wxNewId();
const long BatchRenderDialog::ID_MNU_SELECTHIGH = wxNewId();
const long BatchRenderDialog::ID_MNU_DESELECTHIGH = wxNewId();
const long BatchRenderDialog::ID_MNU_SELECTFPP = wxNewId();
const long BatchRenderDialog::ID_MNU_SHOWISSUES = wxNewId();

#define SORT_SEQ_NAME_COL 0
#define SORT_SEQ_TIME_COL 1
#define COL_ISSUES 3

BEGIN_EVENT_TABLE(BatchRenderDialog,wxDialog)
	//(*EventTable(BatchRenderDialog)
	//*)
EVT_TREELIST_ITEM_CONTEXT_MENU(wxID_ANY, BatchRenderDialog::SequenceListPopup)

END_EVENT_TABLE()

BatchRenderDialog::BatchRenderDialog(wxWindow* parent, OutputManager* outputManager) : m_outputManager(outputManager) {
	//(*Initialize(BatchRenderDialog)
	wxFlexGridSizer* FlexGridSizer1;
	wxFlexGridSizer* FlexGridSizer2;
	wxFlexGridSizer* FlexGridSizer3;
	wxStaticText* StaticText1;
	wxStaticText* StaticText2;

	Create(parent, wxID_ANY, _("Batch Render"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER|wxCLOSE_BOX, _T("wxID_ANY"));
	FlexGridSizer1 = new wxFlexGridSizer(3, 1, 0, 0);
	FlexGridSizer1->AddGrowableCol(0);
	FlexGridSizer1->AddGrowableRow(1);
	FlexGridSizer2 = new wxFlexGridSizer(0, 2, 0, 0);
	FlexGridSizer2->AddGrowableCol(1);
	StaticText1 = new wxStaticText(this, wxID_ANY, _("Filter:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
	FlexGridSizer2->Add(StaticText1, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	FilterChoice = new wxChoice(this, ID_CHOICE_FILTER, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_FILTER"));
	FilterChoice->SetSelection( FilterChoice->Append(_("Recursive Search")) );
	FilterChoice->Append(_("Only Show Directory"));
	FlexGridSizer2->Add(FilterChoice, 1, wxALL|wxEXPAND, 5);
	StaticText2 = new wxStaticText(this, wxID_ANY, _("Folder:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
	FlexGridSizer2->Add(StaticText2, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
	FolderChoice = new wxChoice(this, ID_CHOICE_FOLDER, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_FOLDER"));
	FlexGridSizer2->Add(FolderChoice, 1, wxALL|wxEXPAND, 5);
	StaticText3 = new wxStaticText(this, ID_STATICTEXT1, _("Selected:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
	FlexGridSizer2->Add(StaticText3, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
	TextCtrl_Selected = new wxTextCtrl(this, ID_TEXTCTRL1, _("Text"), wxDefaultPosition, wxDefaultSize, wxTE_READONLY|wxTE_RIGHT, wxDefaultValidator, _T("ID_TEXTCTRL1"));
	FlexGridSizer2->Add(TextCtrl_Selected, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer2->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	CheckBox_ForceHighDefinition = new wxCheckBox(this, ID_CHECKBOX1, _("Force High Definition"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
	CheckBox_ForceHighDefinition->SetValue(true);
	FlexGridSizer2->Add(CheckBox_ForceHighDefinition, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer1->Add(FlexGridSizer2, 1, wxALL|wxEXPAND, 5);
	CheckListBoxHolder = new wxPanel(this, ID_PANEL_HOLDER, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL_HOLDER"));
	CheckListBoxHolder->SetMinSize(wxSize(150,200));
	FlexGridSizer1->Add(CheckListBoxHolder, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer3 = new wxFlexGridSizer(0, 3, 0, 0);
	Button_Ok = new wxButton(this, ID_BUTTON1, _("Ok"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON1"));
	FlexGridSizer3->Add(Button_Ok, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	Button_Cancel = new wxButton(this, ID_BUTTON2, _("Cancel"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON2"));
	FlexGridSizer3->Add(Button_Cancel, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	FlexGridSizer1->Add(FlexGridSizer3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	SetSizer(FlexGridSizer1);
	FlexGridSizer1->SetSizeHints(this);
	Center();

	Connect(ID_CHOICE_FILTER, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&BatchRenderDialog::OnFilterChoiceSelect);
	Connect(ID_CHOICE_FOLDER, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&BatchRenderDialog::OnFolderChoiceSelect);
	Connect(ID_BUTTON1, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&BatchRenderDialog::OnButton_OkClick);
	Connect(ID_BUTTON2, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&BatchRenderDialog::OnButton_CancelClick);
	Connect(wxID_ANY, wxEVT_INIT_DIALOG, (wxObjectEventFunction)&BatchRenderDialog::OnInit);
	//*)

    CheckListBox_Sequences = new wxTreeListCtrl(this, wxID_ANY,
                                                wxDefaultPosition, wxDefaultSize,
                                                wxTL_CHECKBOX | wxTL_MULTIPLE, "ID_TREELISTVIEW_SEQUENCES");
    Connect(CheckListBox_Sequences->GetId(), wxEVT_TREELIST_ITEM_CHECKED, (wxObjectEventFunction)&BatchRenderDialog::OnSequenceListToggled);
    CheckListBox_Sequences->SetMinSize(wxSize(-1, 100));
    CheckListBox_Sequences->AppendColumn("Sequence", wxCOL_WIDTH_AUTOSIZE,
                                         wxALIGN_LEFT,
                                         wxCOL_RESIZABLE | wxCOL_SORTABLE);
    CheckListBox_Sequences->AppendColumn("  Modified Date  ", wxCOL_WIDTH_AUTOSIZE,
                                         wxALIGN_CENTER,
                                         wxCOL_RESIZABLE | wxCOL_SORTABLE);
    CheckListBox_Sequences->AppendColumn("Last Render Date", wxCOL_WIDTH_AUTOSIZE,
                                         wxALIGN_LEFT,
                                         wxCOL_RESIZABLE | wxCOL_SORTABLE);
    CheckListBox_Sequences->AppendColumn("Issues", wxCOL_WIDTH_AUTOSIZE,
                                         wxALIGN_CENTER,
                                         wxCOL_RESIZABLE | wxCOL_SORTABLE);

    auto* config = GetXLightsConfig();
    auto seqSortCol = config->ReadLong("BatchRendererSortCol", SORT_SEQ_NAME_COL);
    auto seqSortOrder = config->ReadBool("BatchRendererSortOrder", true);
    CheckListBox_Sequences->SetSortColumn(seqSortCol, seqSortOrder);
    FlexGridSizer1->Replace(CheckListBoxHolder, CheckListBox_Sequences, true);

    CheckListBoxHolder->Destroy();

    FlexGridSizer1->Layout();
    FlexGridSizer1->Fit(this);
    FlexGridSizer1->SetSizeHints(this);

    SetEscapeId(Button_Cancel->GetId());
    Button_Ok->SetDefault();
    ValidateWindow();
}

void BatchRenderDialog::SequenceListPopup(wxTreeListEvent& event)
{
    wxMenu mnu;
    mnu.Append(ID_MNU_SELECTALL, "Select All");
    mnu.Append(ID_MNU_SELECTNONE, "Select None");
    mnu.Append(ID_MNU_SELECTHIGH, "Select Highlighted");
    mnu.Append(ID_MNU_DESELECTHIGH, "Deselect Highlighted");
    mnu.Append(ID_MNU_SELECTFPP, "Select From FPP Playlist");

    _popupIssuesFile.clear();
    wxTreeListItem const clicked = event.GetItem();
    if (clicked.IsOk()) {
        std::string const name = CheckListBox_Sequences->GetItemText(clicked).ToStdString();
        auto it = _sequenceIssues.find(name);
        if (it != _sequenceIssues.end() && !it->second.empty()) {
            _popupIssuesFile = name;
            mnu.AppendSeparator();
            mnu.Append(ID_MNU_SHOWISSUES, wxString::Format("Show Issues (%d)...", (int)it->second.size()));
        }
    }

    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&BatchRenderDialog::OnPopupCommand, nullptr, this);
    PopupMenu(&mnu);
}

void BatchRenderDialog::OnPopupCommand(wxCommandEvent& event) {
    int id = event.GetId();
    if (id == ID_MNU_SELECTFPP) {
        SelectFromFPPPlayList();
        return;
    }
    if (id == ID_MNU_SHOWISSUES) {
        auto it = _sequenceIssues.find(_popupIssuesFile);
        if (it != _sequenceIssues.end()) {
            wxString msg;
            for (auto const& f : it->second) {
                msg += f + "\n";
            }
            wxMessageBox(msg, wxString::Format("Issues - %s", wxString(_popupIssuesFile)),
                         wxOK | wxICON_WARNING, this);
        }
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

void BatchRenderDialog::GetFolderList(const wxString& folder) const {
    FolderChoice->Append("");
    wxArrayString subfolders;
    wxDir dir(folder);
    if (!dir.IsOpened()) {
        return;
    }
    wxString strFile;

    if (dir.GetFirst(&strFile, "*", wxDIR_HIDDEN | wxDIR_DIRS)) {
        subfolders.Add(strFile);
    }

    while (dir.GetNext(&strFile)) {
        subfolders.Add(strFile);
    }
    subfolders.Sort();
    for (const auto& subfolder : subfolders) {
        if (subfolder.StartsWith("Backup/") || subfolder.StartsWith("Backup\\")) {
            continue;
        }
        if (subfolder.StartsWith(".")) {
            continue;
        }
        FolderChoice->Append(subfolder);
    }
}

bool BatchRenderDialog::Prepare(const wxString &showDir)
{
    SeqScanProgress prgs(this);
    showDirectory = showDir;
    prgs.Pulse("Searching for Folder");
    GetFolderList(showDir);
    prgs.Pulse("Searching for Sequences");
    GetSeqList(showDir, &prgs);
    prgs.Pulse("Checking for issues");
    ScanForIssues(&prgs);

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        int filterSelect { -1 };
        wxString folderSelect;
        config->Read("BatchRendererFilterSelection", &filterSelect);
        config->Read("BatchRendererFolderSelection", &folderSelect);
        if (filterSelect != wxNOT_FOUND) {
            FilterChoice->SetSelection(filterSelect);
        }
        int const ifoldSelect = FolderChoice->FindString(folderSelect);
        if(ifoldSelect != wxNOT_FOUND) {
            FolderChoice->SetSelection(ifoldSelect);
        }

        prgs.Pulse("Processing sequences...");

        wxCommandEvent evt;
        OnFilterChoiceSelect(evt);
        GetSizer()->Fit(this);
        GetSizer()->SetSizeHints(this);

        auto const saved = config->ReadStringList("BatchRendererItemList");

        if (!saved.empty()) {
            std::set<std::string> const savedUploadItems(saved.begin(), saved.end());

            wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
            while (item.IsOk()) {
                if (savedUploadItems.count(CheckListBox_Sequences->GetItemText(item).utf8_string()) != 0) {
                    CheckListBox_Sequences->CheckItem(item);
                }
                item = CheckListBox_Sequences->GetNextItem(item);
            }
        }
    }
    prgs.Done();
    ValidateWindow();
    return true;
}

BatchRenderDialog::~BatchRenderDialog()
{
	//(*Destroy(BatchRenderDialog)
	//*)
}

void BatchRenderDialog::OnInit(wxInitDialogEvent& event)
{
    SetSize(600, 400);
    wxPoint loc;
    wxSize sz;
    LoadWindowPosition("BatchRendererPos", sz, loc);
    if (loc.x != -1) {
        if (sz.GetWidth() < 400)
            sz.SetWidth(400);
        if (sz.GetHeight() < 300)
            sz.SetHeight(300);
        SetPosition(loc);
        SetSize(sz);
    }
    EnsureWindowHeaderIsOnScreen(this);
    Layout();
}

void BatchRenderDialog::OnFilterChoiceSelect(wxCommandEvent& event)
{
    const wxArrayString filelist = GetFileList();

    CheckListBox_Sequences->Freeze();
    CheckListBox_Sequences->DeleteAllItems();

    int const type = FilterChoice->GetSelection();
    for (const auto& a : allFiles) {
        const wxString name = a;
        switch (type) {
        case 0:
            FolderChoice->Enable();
            if (isFileInFolder(name)) {
                wxTreeListItem item = CheckListBox_Sequences->AppendItem(CheckListBox_Sequences->GetRootItem(), name);
                DisplayDateModified(a, item);
                DisplayDateRendered(a, item);
                DisplayIssues(a, item);
            }
            break;
        case 1:
            FolderChoice->Disable();
            if (!name.Contains("/") && !name.Contains("\\")) {
                wxTreeListItem item = CheckListBox_Sequences->AppendItem(CheckListBox_Sequences->GetRootItem(), name);
                DisplayDateModified(a, item);
                DisplayDateRendered(a, item);
                DisplayIssues(a, item);
            }
            break;
        }
    }

    wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        if (filelist.Index(CheckListBox_Sequences->GetItemText(item)) != wxNOT_FOUND) {
            CheckListBox_Sequences->CheckItem(item);
            break;
        }
        item = CheckListBox_Sequences->GetNextItem(item);
    }
    CheckListBox_Sequences->SetColumnWidth(1, wxCOL_WIDTH_AUTOSIZE);
    CheckListBox_Sequences->SetColumnWidth(0, wxCOL_WIDTH_AUTOSIZE);
    CheckListBox_Sequences->SetColumnWidth(COL_ISSUES, wxCOL_WIDTH_AUTOSIZE);

    CheckListBox_Sequences->Thaw();
    ValidateWindow();
}

void BatchRenderDialog::OnFolderChoiceSelect(wxCommandEvent& event)
{
    OnFilterChoiceSelect(event);
}

void BatchRenderDialog::ValidateWindow()
{
    auto count = UpdateCount();

    if (count == 0) {
        Button_Ok->Enable(false);
    }
    else {
        Button_Ok->Enable(true);
    }
}

void BatchRenderDialog::OnButton_OkClick(wxCommandEvent& event)
{
    SaveSettings();
    xLightsFrame* frame = static_cast<xLightsFrame*>(GetParent());
    auto* config = GetXLightsConfig();
    if (config != nullptr) {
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
    SaveSettings();
    EndDialog(wxID_CANCEL);
}

void BatchRenderDialog::OnSequenceListToggled(wxDataViewEvent& event)
{
    ValidateWindow();
}

bool BatchRenderDialog::isFileInFolder(const wxString& file) const {
    const wxString folder = FolderChoice->GetString(FolderChoice->GetSelection());
    if (folder.IsEmpty()) {
        return true;
    }
    if (file.StartsWith(folder + "\\") || file.StartsWith(folder + "/")) {
        return true;
    }
    return false;
}

uint32_t BatchRenderDialog::UpdateCount()
{
    uint32_t selected { 0 };

    auto item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        if (CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED) {
            selected++;
        }
        item = CheckListBox_Sequences->GetNextItem(item);
    }

    TextCtrl_Selected->SetValue(wxString::Format("%d", selected));
    return selected;
}

void BatchRenderDialog::SaveSettings()
{
    std::vector<std::string> selected;
    wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        bool const isChecked = CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED;
        if (isChecked) {
            selected.push_back(CheckListBox_Sequences->GetItemText(item).utf8_string());
        }
        item = CheckListBox_Sequences->GetNextItem(item);
    }

    unsigned int sortCol { SORT_SEQ_NAME_COL };
    bool ascendingOrder { true };

    CheckListBox_Sequences->GetSortColumn(&sortCol, &ascendingOrder);

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        config->WriteStringList("BatchRendererItemList", selected);
        config->Write("BatchRendererFilterSelection", FilterChoice->GetSelection());
        config->Write("BatchRendererFolderSelection", FolderChoice->GetString(FolderChoice->GetSelection()));
        config->Write("BatchRendererSortCol", sortCol);
        config->Write("BatchRendererSortOrder", ascendingOrder);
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

void BatchRenderDialog::DisplayIssues(std::string const& fileName, wxTreeListItem& item) const
{
    auto it = _sequenceIssues.find(fileName);
    if (it == _sequenceIssues.end() || it->second.empty()) return;
    CheckListBox_Sequences->SetItemText(item, COL_ISSUES, wxString::Format("%d issue(s)", (int)it->second.size()));
}

void BatchRenderDialog::ScanForIssues(SeqScanProgress* prgs)
{
    _sequenceIssues.clear();

    xLightsFrame* frame = static_cast<xLightsFrame*>(GetParent());
    std::string const showDir = showDirectory.ToStdString();

    for (auto const& a : allFiles) {
        std::string const name = a.ToStdString();
        std::string const fullPath = (showDirectory + wxFileName::GetPathSeparator() + a).ToStdString();
        if (!FileExists(fullPath)) continue;

        if (prgs != nullptr && prgs->Due()) {
            prgs->Pulse(wxString::Format("Checking for issues in %s...", wxFileName(a).GetFullName()));
        }

        // A throwaway SequenceElements, not the live one: parsed purely to read
        // which files its effects reference, same pattern used to load a donor
        // sequence elsewhere (e.g. ImportConvertDmxMovingHeadDialog::LoadDonor).
        // Models (and so face definitions etc.) come from the live, shared layout
        // via `frame`, since every sequence in this show directory uses it.
        SequenceFile xlf(fullPath);
        auto doc = xlf.Open(showDir, true, fullPath);
        if (!doc) continue;

        // ignore_audio=true above still parses the whole XML, just skips decoding
        // the audio, so <head><mediaFile> is read straight off `doc` here instead
        // of SequenceFile::GetMediaFile() (left empty by that flag) - and read
        // before LoadSequencerFile/AdjustEffectSettingsForVersion touch `doc`
        // below, rather than assume they leave the rest of the document alone.
        pugi::xml_node const head = doc->child("xsequence").child("head");
        std::string const seqType = head.child_value("sequenceType");
        std::string const mediaFile = head.child_value("mediaFile");

        SequenceElements scratch(frame);
        scratch.SetFrequency(frame->GetSequenceElements().GetFrequency());
        scratch.SetViewsManager(frame->GetViewsManager());
        scratch.LoadSequencerFile(xlf, *doc, showDir, true);
        xlf.AdjustEffectSettingsForVersion(scratch, frame);

        std::vector<std::string> issues;

        for (auto const& ref : scratch.GetAllReferencedFiles()) {
            // Embedded media has no file on disk to check - it IS the data,
            // exactly like xLightsFrame::ValidateEffectAssets treats it for the
            // live sequence.
            if (scratch.GetSequenceMedia().GetMediaEmbedState(ref).first) continue;
            ObtainAccessToURL(ref);
            if (!FileExists(ref, false)) {
                issues.push_back("Missing file: " + ref);
            }
        }

        // Model elements the layout no longer has under that name (renamed or
        // deleted since this sequence was last opened/saved). Deliberately
        // simpler than xLightsShowContext::ScanForMissingModels (which skips a
        // row that some OTHER model's alias list would auto-remap on open) - a
        // flag here is still a useful heads-up even when it would in fact get
        // auto-remapped, since this dialog never opens the sequence to do that.
        for (size_t i = 0; i < scratch.GetElementCount(); i++) {
            Element* el = scratch.GetElement(i);
            if (el == nullptr || el->GetType() != ElementType::ELEMENT_TYPE_MODEL) continue;
            if (el->GetEffectCount() == 0) continue;
            std::string const modelName = el->GetModelName();
            if (frame->AllModels[modelName] == nullptr) {
                issues.push_back("Missing model: " + modelName + " (" + std::to_string(el->GetEffectCount()) + " effects)");
            }
        }

        // Main audio file. Animation sequences are allowed to have no audio at all.
        if (!mediaFile.empty() && seqType != "Animation") {
            std::string const resolved = FileUtils::FixFile(showDir, mediaFile);
            ObtainAccessToURL(resolved);
            if (!FileExists(resolved, false)) {
                issues.push_back("Missing audio: " + mediaFile);
            }
        }

        if (!issues.empty()) {
            _sequenceIssues[name] = std::move(issues);
        }
    }
}

void BatchRenderDialog::SelectFromFPPPlayList()
{
    wxDiscoveryDelegate delegate(this);
    auto instances = xLightsApp::GetFrame()->DiscoverFPPInstances(&delegate);

    wxArrayString itemList;
    std::transform(instances.begin(), instances.end(), std::back_inserter(itemList),
                   [](auto const& it) { return it->hostName + " " + it->ipAddress; });

    wxSingleChoiceDialog dlg(this, "Select a FPP Device", "FPP", itemList);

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

                wxSingleChoiceDialog dlg(this, "Select a FPP PlayList", "PlayList", wxplaylists);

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
