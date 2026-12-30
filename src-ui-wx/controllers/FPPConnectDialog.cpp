//(*InternalHeaders(FPPConnectDialog)
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include <wx/regex.h>
#include <wx/volume.h>
#include <wx/progdlg.h>
#include <wx/dir.h>
#include <wx/hyperlink.h>
#include <wx/choicdlg.h>
#include <wx/msgdlg.h>
#include <wx/dcclient.h>
#include <wx/display.h>
#include <wx/settings.h>
#include <wx/wupdlock.h>

#include "FPPConnectDialog.h"
#include "xLightsMain.h"
#include "settings/XLightsConfigAdapter.h"
#include "controllers/FPP.h"
#include "render/SequenceFile.h"
#include "outputs/Output.h"
#include "outputs/OutputManager.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"
#include "outputs/ControllerEthernet.h"
#include "utils/CurlManager.h"
#include "controllers/ControllerCaps.h"
#include "utils/ip_utils.h"
#include "FPPUploadProgressDialog.h"
#include "layout/ModelPreview.h"

#include "nlohmann/json.hpp"

#include <log.h>

#include "utils/XsqFileScanner.h"
#include "render/FSEQFile.h"
#include "Parallel.h"
#include "discovery/Discovery.h"
#include "setup/DiscoveryAuthDialog.h"
#include "controllers/Falcon.h"
#include "controllers/Experience.h"
#include "controllers/PowerDMX.h"
#include <algorithm>
#include <chrono>
#include <future>
#include <thread>
#include <iterator>
#include <memory>

//(*IdInit(FPPConnectDialog)
const wxWindowID FPPConnectDialog::ID_SCROLLEDWINDOW1 = wxNewId();
const wxWindowID FPPConnectDialog::ID_STATICTEXT1 = wxNewId();
const wxWindowID FPPConnectDialog::ID_CHOICE_FILTER = wxNewId();
const wxWindowID FPPConnectDialog::ID_STATICTEXT2 = wxNewId();
const wxWindowID FPPConnectDialog::ID_CHOICE_FOLDER = wxNewId();
const wxWindowID FPPConnectDialog::ID_STATICTEXT3 = wxNewId();
const wxWindowID FPPConnectDialog::ID_STATICTEXT4 = wxNewId();
const wxWindowID FPPConnectDialog::ID_PANEL2 = wxNewId();
const wxWindowID FPPConnectDialog::ID_PANEL1 = wxNewId();
const wxWindowID FPPConnectDialog::ID_SPLITTERWINDOW1 = wxNewId();
const wxWindowID FPPConnectDialog::ID_BUTTON1 = wxNewId();
const wxWindowID FPPConnectDialog::ID_BUTTON2 = wxNewId();
const wxWindowID FPPConnectDialog::ID_CHECKBOX_ONLYCONFIGURED = wxNewId();
const wxWindowID FPPConnectDialog::ID_CHECKBOX1 = wxNewId();
const wxWindowID FPPConnectDialog::ID_BUTTON_Upload = wxNewId();
//*)

static const long ID_FPP_INSTANCE_LIST = wxNewId();

static const long ID_POPUP_MNU_SORT_NAME = wxNewId();
static const long ID_POPUP_MNU_SORT_IP = wxNewId();
static const long ID_POPUP_MNU_SELECT_ALL = wxNewId();
static const long ID_POPUP_MNU_DESELECT_ALL = wxNewId();
static const long ID_POPUP_MNU_SORT_UPLOAD = wxNewId();
static const long ID_POPUP_MNU_CAPE_SELECT_ALL = wxNewId();
static const long ID_POPUP_MNU_CAPE_DESELECT_ALL = wxNewId();
static const long ID_POPUP_MNU_MEDIA_DESELECT_ALL = wxNewId();
static const long ID_POPUP_MNU_SELECT_HIGH = wxNewId();
static const long ID_POPUP_MNU_DESELECT_HIGH = wxNewId();
static const long ID_POPUP_MNU_SELECT_BATCH = wxNewId();
static const long ID_POPUP_MNU_SELECT_FAILED = wxNewId();
static const long ID_POPUP_MNU_SELECT_SUBNET = wxNewId();

wxString locationSortCol = "ip";

#define SORT_SEQ_NAME_COL 0
#define SORT_SEQ_TIME_COL 1
#define SORT_SEQ_MEDIA_COL 2

BEGIN_EVENT_TABLE(FPPConnectDialog,wxDialog)
	//(*EventTable(FPPConnectDialog)
	//*)
    EVT_TREELIST_ITEM_CONTEXT_MENU(wxID_ANY, FPPConnectDialog::SequenceListPopup)

END_EVENT_TABLE()


class SequencePathData : public wxClientData {
public:
    wxString fseq;
    wxString media;
    // Set while the fseq is a cloud-only placeholder whose header we have not
    // read yet; it is read (downloaded) only when it is uploaded.
    bool cloudFseq = false;
    // Set while the xsq is a cloud-only placeholder whose media we have not
    // read yet; it is read (downloaded) only when it is uploaded.
    wxString cloudXsq;
    // The sequence was saved since without rendering it again.
    bool outdated = false;
    // It was selected before, and is again once it is up to date.
    bool keepSelected = false;
};

static SequencePathData* GetSequencePathData(wxTreeListCtrl* ctrl, const wxTreeListItem& item) {
    return dynamic_cast<SequencePathData*>(ctrl->GetItemData(item));
}

static wxString GetSequencePath(wxTreeListCtrl* ctrl, const wxTreeListItem& item) {
    auto* d = dynamic_cast<SequencePathData*>(ctrl->GetItemData(item));
    return d != nullptr ? d->fseq : ctrl->GetItemText(item);
}

static wxString GetMediaPath(wxTreeListCtrl* ctrl, const wxTreeListItem& item) {
    auto* d = dynamic_cast<SequencePathData*>(ctrl->GetItemData(item));
    return d != nullptr ? d->media : ctrl->GetItemText(item, 2);
}

static wxColour InstanceRowShade(wxWindow* win, wxSystemColour fallback) {
    // On macOS a window's default background can be a dynamic/pattern NSColor with
    // no RGB components, which reads back as black.
    wxColour base = win->GetBackgroundColour();
    if (!base.IsOk() || !base.IsSolid() || base.Alpha() == 0) {
        base = wxSystemSettings::GetColour(fallback);
    }
    return base.ChangeLightness(base.GetLuminance() < 0.5 ? 115 : 93);
}

static const std::string CHECK_COL = "ID_UPLOAD_";
static const std::string FSEQ_COL = "ID_FSEQTYPE_";
static const std::string MEDIA_COL = "ID_MEDIA_";
static const std::string MODELS_COL = "ID_MODELS_";
static const std::string UDP_COL = "ID_UDPOUT_";
static const std::string PROXY_COL = "ID_PROXY_";
static const std::string PLAYLIST_COL = "ID_PLAYLIST_";
static const std::string UPLOAD_CONTROLLER_COL = "ID_CONTROLLER_";

static const char* const HOST_SETTING_PREFIXES[] = {
    "FPPConnectUpload_", "FPPConnectUploadMedia_", "FPPConnectUploadFSEQType_", "FPPConnectUploadModels_",
    "FPPConnectUploadUDPOut_", "FPPConnectUploadPixelOut_", "FPPConnectUploadProxy_"
};

FPPConnectDialog::FPPConnectDialog(wxWindow* parent, OutputManager* outputManager, const std::string& targetIp, wxWindowID id,const wxPoint& pos,const wxSize& size)
{
    _outputManager = outputManager;
    _targetIp = targetIp;
    _frame = static_cast<xLightsFrame*>(parent);

	//(*Initialize(FPPConnectDialog)
	wxBoxSizer* BoxSizer1;
	wxButton* cancelButton;
	wxFlexGridSizer* FlexGridSizer1;
	wxFlexGridSizer* FlexGridSizer2;
	wxFlexGridSizer* FlexGridSizer3;
	wxFlexGridSizer* FlexGridSizer4;
	wxStaticText* StaticText3;

	Create(parent, wxID_ANY, _("FPP Connect"), wxDefaultPosition, wxDefaultSize, wxCAPTION|wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER|wxCLOSE_BOX|wxMAXIMIZE_BOX, _T("wxID_ANY"));
	SetMinSize(wxSize(800,-1));
	FlexGridSizer1 = new wxFlexGridSizer(0, 1, 0, 0);
	FlexGridSizer1->AddGrowableCol(0);
	FlexGridSizer1->AddGrowableRow(0);
	SplitterWindow1 = new wxSplitterWindow(this, ID_SPLITTERWINDOW1, wxDefaultPosition, wxDefaultSize, wxSP_3D|wxSP_3DSASH|wxSP_LIVE_UPDATE, _T("ID_SPLITTERWINDOW1"));
	SplitterWindow1->SetMinimumPaneSize(100);
	SplitterWindow1->SetSashGravity(0.5);
	FPPInstanceList = new wxScrolledWindow(SplitterWindow1, ID_SCROLLEDWINDOW1, wxDefaultPosition, wxDefaultSize, wxVSCROLL|wxHSCROLL, _T("ID_SCROLLEDWINDOW1"));
	FPPInstanceList->SetMinSize(wxDLG_UNIT(SplitterWindow1,wxSize(800,100)));
	FPPInstanceSizer = new wxFlexGridSizer(0, 12, 0, 0);
	FPPInstanceList->SetSizer(FPPInstanceSizer);
	Panel1 = new wxPanel(SplitterWindow1, ID_PANEL1, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL1"));
	FlexGridSizer2 = new wxFlexGridSizer(2, 1, 0, 0);
	FlexGridSizer2->AddGrowableCol(0);
	FlexGridSizer2->AddGrowableRow(1);
	FlexGridSizer3 = new wxFlexGridSizer(0, 6, 0, 0);
	FlexGridSizer3->AddGrowableCol(5);
	StaticText1 = new wxStaticText(Panel1, ID_STATICTEXT1, _("Filter:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
	FlexGridSizer3->Add(StaticText1, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	ChoiceFilter = new wxChoice(Panel1, ID_CHOICE_FILTER, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_FILTER"));
	ChoiceFilter->SetSelection( ChoiceFilter->Append(_("Include Subfolders")) );
	ChoiceFilter->Append(_("This Folder Only"));
	FlexGridSizer3->Add(ChoiceFilter, 1, wxALL|wxEXPAND, 5);
	StaticText2 = new wxStaticText(Panel1, ID_STATICTEXT2, _("Folder:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT2"));
	FlexGridSizer3->Add(StaticText2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
	ChoiceFolder = new wxChoice(Panel1, ID_CHOICE_FOLDER, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_FOLDER"));
	FlexGridSizer3->Add(ChoiceFolder, 1, wxALL|wxEXPAND, 5);
	Selected_Label = new wxStaticText(Panel1, ID_STATICTEXT3, _("Selected: 0"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT3"));
	FlexGridSizer3->Add(Selected_Label, 1, wxALL|wxEXPAND, 5);
	BoxSizer1 = new wxBoxSizer(wxHORIZONTAL);
	BoxSizer1->Add(40,0,0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
	ShowDirLabel = new wxStaticText(Panel1, ID_STATICTEXT4, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE, _T("ID_STATICTEXT4"));
	BoxSizer1->Add(ShowDirLabel, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer3->Add(BoxSizer1, 1, wxEXPAND, 0);
	FlexGridSizer2->Add(FlexGridSizer3, 1, wxEXPAND, 0);
	CheckListBoxHolder = new wxPanel(Panel1, ID_PANEL2, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL2"));
	CheckListBoxHolder->SetMinSize(wxSize(-1,100));
	FlexGridSizer2->Add(CheckListBoxHolder, 1, wxALL|wxEXPAND, 0);
	Panel1->SetSizer(FlexGridSizer2);
	SplitterWindow1->SplitHorizontally(FPPInstanceList, Panel1);
	FlexGridSizer1->Add(SplitterWindow1, 1, wxALL|wxEXPAND, 5);
	FlexGridSizer4 = new wxFlexGridSizer(0, 7, 0, 0);
	FlexGridSizer4->AddGrowableCol(3);
	FlexGridSizer4->AddGrowableRow(0);
	AddFPPButton = new wxButton(this, ID_BUTTON1, _("Add FPP"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON1"));
	FlexGridSizer4->Add(AddFPPButton, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	ReDiscover = new wxButton(this, ID_BUTTON2, _("Search Again"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON2"));
	FlexGridSizer4->Add(ReDiscover, 1, wxALL, 5);
	CheckBox_OnlyConfigured = new wxCheckBox(this, ID_CHECKBOX_ONLYCONFIGURED, _("Only Show Configured FPPs"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_ONLYCONFIGURED"));
	CheckBox_OnlyConfigured->SetValue(false);
	CheckBox_OnlyConfigured->SetToolTip(_("List only the FPPs in this show: the controllers on the Controllers tab, their FPP proxies and the FPPs added with Add FPP. Other FPPs found on the network are hidden and are not asked for a password."));
	FlexGridSizer4->Add(CheckBox_OnlyConfigured, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	StaticText3 = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
	FlexGridSizer4->Add(StaticText3, 1, wxALL|wxEXPAND, 5);
	KeepWinOpen = new wxCheckBox(this, ID_CHECKBOX1, _("Keep open after upload"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
	KeepWinOpen->SetValue(false);
	FlexGridSizer4->Add(KeepWinOpen, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	Button_Upload = new wxButton(this, ID_BUTTON_Upload, _("Upload"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Upload"));
	FlexGridSizer4->Add(Button_Upload, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	cancelButton = new wxButton(this, wxID_CANCEL, _("Close"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("wxID_CANCEL"));
	FlexGridSizer4->Add(cancelButton, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
	FlexGridSizer1->Add(FlexGridSizer4, 1, wxALL|wxEXPAND, 5);
	SetSizer(FlexGridSizer1);
	Fit();

	Connect(ID_CHOICE_FILTER, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&FPPConnectDialog::OnChoiceFilterSelect);
	Connect(ID_CHOICE_FOLDER, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&FPPConnectDialog::OnChoiceFolderSelect);
	Connect(ID_BUTTON1, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&FPPConnectDialog::OnAddFPPButtonClick);
	Connect(ID_BUTTON2, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&FPPConnectDialog::OnFPPReDiscoverClick);
	Connect(ID_CHECKBOX_ONLYCONFIGURED, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&FPPConnectDialog::OnCheckBox_OnlyConfiguredClick);
	Connect(ID_BUTTON_Upload, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&FPPConnectDialog::OnButton_UploadClick);
	Connect(wxID_ANY, wxEVT_CLOSE_WINDOW, (wxObjectEventFunction)&FPPConnectDialog::OnClose);
	Connect(wxID_CANCEL, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&FPPConnectDialog::OnCancelButtonClick);
	//*)

    SplitterWindow1->SetMinimumPaneSize(FromDIP(100));
    FPPInstanceList->SetMinSize(FromDIP(wxSize(740, 100)));
    Button_Upload->SetDefault();

    FPPInstanceList->Bind(wxEVT_PAINT, &FPPConnectDialog::OnInstanceListPaint, this);

    ShowDirLabel->SetFont(ShowDirLabel->GetFont().Bold());
    ShowDirLabel->SetLabel(xLightsFrame::CurrentDir);
    ShowDirLabel->SetToolTip(xLightsFrame::CurrentDir);
    ShowDirLabel->SetMinSize(FromDIP(wxSize(150, -1)));
    for (auto* label : { Selected_Label, ShowDirLabel }) {
        label->GetContainingSizer()->GetItem(label)->SetFlag(wxALL | wxALIGN_CENTER_VERTICAL);
    }
    FlexGridSizer1->GetItem(SplitterWindow1)->SetBorder(FromDIP(10));
    FPPInstanceSizer->SetVGap(FromDIP(2));

    CheckListBox_Sequences = new wxTreeListCtrl(Panel1, wxID_ANY,
                                                wxDefaultPosition, wxDefaultSize,
                                                wxTL_CHECKBOX | wxTL_MULTIPLE, "ID_TREELISTVIEW_SEQUENCES");
    Connect(CheckListBox_Sequences->GetId(), wxEVT_TREELIST_ITEM_CHECKED, (wxObjectEventFunction)&FPPConnectDialog::OnSequenceListToggled);
    CheckListBox_Sequences->SetMinSize(FromDIP(wxSize(-1, 100)));
    CheckListBox_Sequences->AppendColumn("Sequence", wxCOL_WIDTH_AUTOSIZE,
                                         wxALIGN_LEFT,
                                         wxCOL_RESIZABLE | wxCOL_SORTABLE);
    CheckListBox_Sequences->AppendColumn("Modified Date", wxCOL_WIDTH_AUTOSIZE,
                                         wxALIGN_LEFT,
                                         wxCOL_RESIZABLE | wxCOL_SORTABLE);
    CheckListBox_Sequences->AppendColumn("Media", wxCOL_WIDTH_AUTOSIZE,
                                         wxALIGN_LEFT,
                                         wxCOL_RESIZABLE | wxCOL_SORTABLE);
    CheckListBox_Sequences->AppendColumn("Channel Count", wxCOL_WIDTH_AUTOSIZE,
                                         wxALIGN_LEFT,
                                         wxCOL_RESIZABLE | wxCOL_SORTABLE);

    auto* config = GetXLightsConfig();
    auto seqSortCol = config->ReadLong("xLightsFPPConnectSequenceSortCol", SORT_SEQ_NAME_COL);
    auto seqSortOrder = config->ReadBool("xLightsFPPConnectSequenceSortOrder", true);
    CheckListBox_Sequences->SetSortColumn(seqSortCol, seqSortOrder);

    wxDataViewCtrl* seqDataView = CheckListBox_Sequences->GetDataView();
    seqDataView->SetWindowStyleFlag(seqDataView->GetWindowStyleFlag() | wxDV_ROW_LINES);
    seqDataView->SetAlternateRowColour(InstanceRowShade(CheckListBox_Sequences, wxSYS_COLOUR_LISTBOX));
    wxItemAttr headerAttr;
    headerAttr.SetFont(CheckListBox_Sequences->GetFont().Bold());
    seqDataView->SetHeaderAttr(headerAttr);

    FlexGridSizer2->Replace(CheckListBoxHolder, CheckListBox_Sequences, true);

    CheckListBoxHolder->Destroy();

    CloudNoticeLabel = new wxStaticText(Panel1, wxID_ANY, wxEmptyString);
    CloudNoticeLabel->SetToolTip(_("These files are stored only in the cloud (e.g. OneDrive Files On-Demand). "
                                   "Their details are read, and the files downloaded, only when they are uploaded.\n\n"
                                   "To avoid the wait, right-click the show folder in Explorer and choose 'Always keep on this device'."));
    CloudNoticeLabel->Hide();
    FlexGridSizer2->SetRows(3);
    FlexGridSizer2->Add(CloudNoticeLabel, 1, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, 5);

    FlexGridSizer2->Layout();
    FlexGridSizer1->Fit(this);
    FlexGridSizer1->SetSizeHints(this);

    wxProgressDialog prgs("Discovering FPP Instances",
                          "Discovering FPP Instances", 100, parent);
    prgs.Pulse("Discovering FPP Instances");
    prgs.Show();

    _discoveryDelegate = std::make_unique<wxDiscoveryDelegate>(this);
    _authFilter = std::make_unique<PromptFilterDiscoveryDelegate>(_discoveryDelegate.get(), [this](const std::string& host) {
        return AllowPasswordPrompt(host);
    });
    CheckBox_OnlyConfigured->SetValue(_targetIp.empty() && config->ReadBool("FPPConnectOnlyConfigured", false));
    instances = _frame->DiscoverFPPInstances(_authFilter.get(), _targetIp);
    ApplyConfiguredFilter();

    wxPanel *p1 = AddInstanceHeader("Upload", "Enable to Upload Files/Configs to this FPP Device.");
    p1->Connect(wxEVT_CONTEXT_MENU, (wxObjectEventFunction)& FPPConnectDialog::UploadPopupMenu, nullptr, this);
    wxPanel *p2 = AddInstanceHeader("Host Name/IP Address", "FPP's hostname and current IP Address.");
    p2->Connect(wxEVT_CONTEXT_MENU, (wxObjectEventFunction)& FPPConnectDialog::HostSortMenu, nullptr, this);
    AddInstanceHeader("Mode", "FPP Mode.");
    wxPanel* p4 = AddInstanceHeader("Media", "Enable to upload MP3, MP4 or WAV files to play your show music.*\n \nSuggested to only enable on the FPP device that plays your audio.\n \n* - Special use cases for sending video files to a Virtual Matrix.");
    p4->Connect(wxEVT_CONTEXT_MENU, (wxObjectEventFunction)&FPPConnectDialog::MediaPopupMenu, nullptr, this);
    AddInstanceHeader("UDP Out", "'None'- Device is not going to send Pixel data across the network.\n \n'All' This will send pixel data over your Show Network from FPP instance to all controllers marked as 'ACTIVE'.\n \n'Proxied' will send pixel data to only controllers that are set as proxies on this FPP device.");
    AddInstanceHeader("Add Proxies", "Automatically adds proxy settings to this FPP device");
    wxPanel *p5 = AddInstanceHeader("Upload Outputs", "When selected will upload latest inputs/outputs from xLights to your FPP device.\n \nThis may Restart FPPD and disrupt a running show.");
    p5->Connect(wxEVT_CONTEXT_MENU, (wxObjectEventFunction)& FPPConnectDialog::CapePopupMenu, nullptr, this);
    AddInstanceHeader("FSEQ Type", "FSEQ file version.\n \nV2 Sparse/zstd is recommended - Unless not supported by your controller");
    AddInstanceHeader("Models", "Upload models for selected controller to FPP for Display Testing.\n \nTypically not required and will Restart FPPD when selected.");
    AddInstanceHeader("Playlist","Select playlist to add uploaded sequences to.");
    AddInstanceHeader("Description", "Description of this FPP device from FPP Network settings.");
    AddInstanceHeader("Version", "FPP software version.");

    prgs.Pulse("Populating FPP instance list");
    if (config != nullptr) {
        config->Read("FPPConnectLocationSort", &locationSortCol);
    }
    SortInstances();
    PopulateFPPInstanceList(&prgs);
    prgs.Update(100);
    prgs.Hide();
    GetFolderList(xLightsFrame::CurrentDir);

    if (config != nullptr) {
        int filterSelect = -1;
        wxString folderSelect = "";
        config->Read("FPPConnectFilterSelection", &filterSelect);
        config->Read("FPPConnectFolderSelection", &folderSelect);
        if (filterSelect != wxNOT_FOUND)
        {
            ChoiceFilter->SetSelection(filterSelect);
        }
        int ifoldSelect = ChoiceFolder->FindString(folderSelect);
        if (ifoldSelect != wxNOT_FOUND) {
            ChoiceFolder->SetSelection(ifoldSelect);
        } else {
            ChoiceFolder->SetSelection(0);
        }
    }

    LoadSequences();

    SetSizer(FlexGridSizer1);
    FlexGridSizer1->Fit(this);
    FlexGridSizer1->SetSizeHints(this);

    wxPoint loc(-1, -1);
    wxSize sz;
    LoadWindowPosition("xLightsFPPConnectPos", sz, loc);
    if (loc.x != -1) {
        if (sz.GetWidth() < 400)
            sz.SetWidth(400);
        if (sz.GetHeight() < 300)
            sz.SetHeight(300);
        SetPosition(loc);
        SetSize(sz);
    } else {
        wxSize initial = FromDIP(wxSize(1200, 760));
        initial.DecTo(wxDisplay(this).GetClientArea().GetSize());
        SetSize(initial);
        CentreOnParent();
    }
    Layout();
    int h = config->ReadLong("FPPConnectSashPosition", 0);
    if (h == 0) {
        h = SplitterWindow1->GetSize().GetHeight() * 33 / 100;
    }
    SplitterWindow1->SetSashPosition(h);
    KeepWinOpen->SetValue(config->ReadBool("FPPConnectKeepOpen", false));
    EnsureWindowIsOnScreen(this);
    Layout();

    UpdateSeqCount();
    if (!_targetIp.empty()) {
        AddFPPButton->Hide();
        CheckBox_OnlyConfigured->Hide();
    }
}

void FPPConnectDialog::UpdateSeqCount()
{
    uint32_t items = 0;
    uint32_t selected = 0;
    uint32_t cloudItems = 0;
    uint32_t cloudSelected = 0;

    auto item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        items++;
        const bool checked = CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED;
        if (checked)
            selected++;
        auto* d = GetSequencePathData(CheckListBox_Sequences, item);
        if (d != nullptr && d->cloudFseq) {
            cloudItems++;
            if (checked)
                cloudSelected++;
        }
        item = CheckListBox_Sequences->GetNextItem(item);
    }

    if (items == 0) {
        Selected_Label->SetLabel(_("No rendered sequences (FSEQ files) here"));
    } else {
        Selected_Label->SetLabel(wxString::Format("Selected: %u/%u", selected, items));
    }
    if (CloudNoticeLabel != nullptr) {
        if (cloudItems > 0) {
            CloudNoticeLabel->SetLabel(wxString::Format(_("Cloud only: %u sequence(s), %u selected. They are downloaded when uploaded, which may take a while."),
                                                        cloudItems, cloudSelected));
        }
        CloudNoticeLabel->Show(cloudItems > 0);
    }
    Panel1->Layout();
}

uint32_t FPPConnectDialog::GetSelectedSeqCount() {
    uint32_t selected = 0;

    auto item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        if (CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED)
            selected++;
        item = CheckListBox_Sequences->GetNextItem(item);
    }

    return selected;
}

void FPPConnectDialog::OnSequenceListToggled(wxDataViewEvent& event)
{
    UpdateSeqCount();
}

std::vector<int> FPPConnectDialog::SplitIP(const wxString& ip) const {
    std::vector<int> components;
    wxString temp;
    for (size_t i = 0; i < ip.size(); ++i) {
        if (ip[i] == '.') {
            components.push_back(wxAtoi(temp));
            temp = "";
        } else {
            temp += ip[i];
        }
    }
    components.push_back(wxAtoi(temp)); // Add the last component
    return components;
}

void FPPConnectDialog::OnHostSortClick(wxCommandEvent& evt) {
    if (evt.GetId() == ID_POPUP_MNU_SORT_NAME || locationSortCol == "name") {
        SaveSettings(true);
        instances.sort(sortByName);
        locationSortCol = "name";
        PopulateFPPInstanceList();
    }
}

void FPPConnectDialog::OnIPSortClick(wxCommandEvent& evt) {
    if (evt.GetId() == ID_POPUP_MNU_SORT_IP || locationSortCol == "ip") {
        SaveSettings(true);
        //  Sort the instances ip IP using a number-aware comparison function (lambda)
        instances.sort([this](const FPP* a, const FPP* b) {
            std::vector<int> aComponents = SplitIP(a->ipAddress);
            std::vector<int> bComponents = SplitIP(b->ipAddress);
            for (size_t i = 0; i < aComponents.size() && i < bComponents.size(); ++i) {
                if (aComponents[i] != bComponents[i])
                    return aComponents[i] < bComponents[i];
            }
            return aComponents.size() < bComponents.size();
        });
        locationSortCol = "ip";
        PopulateFPPInstanceList();
    }
}

void FPPConnectDialog::HostSortMenu(wxContextMenuEvent& event) {
    wxMenu mnu;
    mnu.Append(ID_POPUP_MNU_SORT_NAME, "Sort by HostName");
    mnu.Append(ID_POPUP_MNU_SORT_IP, "Sort by IP Address");
    mnu.Connect(ID_POPUP_MNU_SORT_NAME, wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler(FPPConnectDialog::OnHostSortClick), NULL, this);
    mnu.Connect(ID_POPUP_MNU_SORT_IP, wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler(FPPConnectDialog::OnIPSortClick), NULL, this);
    PopupMenu(&mnu);
}

void FPPConnectDialog::CapePopupMenu(wxContextMenuEvent& event)
{
    wxMenu mnu;
    mnu.Append(ID_POPUP_MNU_SELECT_ALL, "Select All");
    mnu.Append(ID_POPUP_MNU_DESELECT_ALL, "Deselect All");
    mnu.Connect(wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler(FPPConnectDialog::OnCapePopupClick), NULL, this);
    PopupMenu(&mnu);
}

void FPPConnectDialog::OnCapePopupClick(wxCommandEvent& event)
{
    int row = 0;
    for (const auto& inst : instances) {
        std::string l = inst->hostName + " - " + inst->ipAddress;
        if (inst->fppType == FPP_TYPE::FPP) {
            if (inst->supportedForFPPConnect()) {
                std::string rowStr = std::to_string(row);
                if (event.GetId() == ID_POPUP_MNU_SELECT_ALL) {
                    SetCheckValue(UPLOAD_CONTROLLER_COL + rowStr, true);
                } else if (event.GetId() == ID_POPUP_MNU_DESELECT_ALL) {
                    SetCheckValue(UPLOAD_CONTROLLER_COL + rowStr, false);
                }
            }
        }
        row++;
    }
}

void FPPConnectDialog::UploadPopupMenu(wxContextMenuEvent& event) {
    wxMenu mnu;
    mnu.Append(ID_POPUP_MNU_SELECT_ALL, "Select All");
    mnu.Append(ID_POPUP_MNU_DESELECT_ALL, "Deselect All");
    mnu.Append(ID_POPUP_MNU_SORT_UPLOAD, "Sort");
    mnu.Append(ID_POPUP_MNU_SELECT_SUBNET, "Select Subnet");
    mnu.Connect(wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler(FPPConnectDialog::OnUploadPopupClick), NULL, this);
    PopupMenu(&mnu);
}

void FPPConnectDialog::OnUploadPopupClick(wxCommandEvent& event) {
    if (ID_POPUP_MNU_SELECT_SUBNET == event.GetId()) {
        SelectIPsWithSubnet();
        return;
    }
    if (event.GetId() == ID_POPUP_MNU_SORT_UPLOAD) {
        instances.sort(sortByUpload);
        PopulateFPPInstanceList();
        return;
    }
      int row = 0;
      for (const auto& inst : instances) {
          std::string l = inst->hostName + " - " + inst->ipAddress;
          if (inst->fppType == FPP_TYPE::FPP) {
              if (inst->supportedForFPPConnect()) {
                  std::string rowStr = std::to_string(row);
                  if (event.GetId() == ID_POPUP_MNU_SELECT_ALL) {
                      SetCheckValue(CHECK_COL + rowStr, true);
                  } else if (event.GetId() == ID_POPUP_MNU_DESELECT_ALL) {
                      SetCheckValue(CHECK_COL + rowStr, false);
                  }
              }
          }
          row++;
      }
}

void FPPConnectDialog::SelectIPsWithSubnet() {
    wxArrayString subs;
    for (const auto& inst : instances) {

        wxString const& sub_net = BeforeLast(inst->ipAddress, '.') + ".0";
        if (wxNOT_FOUND == subs.Index(sub_net)) {
            subs.push_back(sub_net);
        }
    }
    wxString const& message = "Select Subnet";
    wxSingleChoiceDialog dlg(this, message, message, subs);

    if (dlg.ShowModal() != wxID_OK) {
       // return dlg.GetStringSelection();
        return;
    }

    std::string const& subnet = dlg.GetStringSelection();
    int row { 0 };
    for (const auto& inst : instances) {
        if (inst->fppType == FPP_TYPE::FPP) {
            if (inst->supportedForFPPConnect()) {
                std::string rowStr = std::to_string(row);
                if (ip_utils::IsInSameSubnet(subnet, inst->ipAddress)) {
                    SetCheckValue(CHECK_COL + rowStr, true);
                } else {
                    SetCheckValue(CHECK_COL + rowStr, false);
                }
            }
        } 
        row++;
    }
}

void FPPConnectDialog::MediaPopupMenu(wxContextMenuEvent& event) {
    wxMenu mnu;
    mnu.Append(ID_POPUP_MNU_DESELECT_ALL, "Deselect All");
    mnu.Connect(wxEVT_COMMAND_MENU_SELECTED, wxCommandEventHandler(FPPConnectDialog::OnMediaPopupClick), NULL, this);
    PopupMenu(&mnu);
}

void FPPConnectDialog::OnMediaPopupClick(wxCommandEvent& event) {
    int row = 0;
    for (const auto& inst : instances) {
        std::string l = inst->hostName + " - " + inst->ipAddress;
        if (inst->fppType == FPP_TYPE::FPP) {
            if (inst->supportedForFPPConnect()) {
                std::string rowStr = std::to_string(row);
                if (event.GetId() == ID_POPUP_MNU_DESELECT_ALL) {
                    SetCheckValue(MEDIA_COL + rowStr, false);
                }
            }
        }
        row++;
    }
}

void FPPConnectDialog::PopulateFPPInstanceList(wxProgressDialog *prgs) {
    FPPInstanceList->Freeze();
    //remove all the children from the first upload checkbox on
    wxWindow *w = FPPInstanceList->FindWindow(CHECK_COL + "0");
    while (w) {
        wxWindow *tmp = w->GetNextSibling();
        w->Destroy();
        w = tmp;
    }
    while (FPPInstanceSizer->GetItemCount () > 12) {
        FPPInstanceSizer->Remove(12);
    }

    std::list<std::string> discoveredControllers;
    for (const auto& c : instances) discoveredControllers.push_back(c->ipAddress);
    if (!_targetIp.empty()) {
        if (instances.empty()) {
            FPP* missing = new FPP(_targetIp);
            missing->hostName = _targetIp;
            instances.push_back(missing);
        }
    } else {
        for (const auto& ctrl : this->_outputManager->GetControllers()) {
            auto c = dynamic_cast<ControllerEthernet*>(ctrl);
            if (c != nullptr && c->GetActive() == Controller::ACTIVESTATE::ACTIVEINXLIGHTSONLY) {
                if (std::find(discoveredControllers.begin(), discoveredControllers.end(), c->GetResolvedIP()) == discoveredControllers.end()) {
                    FPP* missing = new FPP(c->GetResolvedIP());
                    missing->hostName = c->GetIP();
                    instances.push_back(missing);
                }
            }
        }
    }

    // Lines the cells up with the text of their column heading
    const int cellBorder = FromDIP(6);
    const int textCell = wxLEFT | wxRIGHT | wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL;

    int row = 0;
    for (const auto& inst : instances) {
        std::string rowStr = std::to_string(row);
        wxCheckBox *doUploadCheckbox = new wxCheckBox(FPPInstanceList, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, CHECK_COL + rowStr);
        FPPInstanceSizer->Add(doUploadCheckbox, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 1);

        std::string lhn = inst->hostName;
        if (inst->hostName.find('.') == std::string::npos) {
            lhn += ".local";
        }
        lhn = "http://" + ip_utils::WebHost(lhn, inst->WebPort());
        std::string lip = "http://" + ip_utils::WebHost(inst->ipAddress, inst->WebPort());
        if (!inst->proxy().empty()) {
            lip = "http://" + ip_utils::WebHost(inst->proxy()) + "/proxy/" + ip_utils::WebHost(inst->ipAddress, inst->WebPort());
            lhn = lip;
        }
        wxWindow* hostIPWidget;
        if (inst->hostName.empty() || inst->hostName == inst->ipAddress || inst->ipAddress.empty()) {
            std::string label = inst->hostName.empty() ? inst->ipAddress : inst->hostName;
            auto link1 = new wxHyperlinkCtrl(FPPInstanceList, wxID_ANY, label, inst->ipAddress.empty() ? lhn : lip, wxDefaultPosition, wxDefaultSize, wxHL_DEFAULT_STYLE, "ID_HOSTNAME_" + rowStr);
            link1->SetNormalColour(CyanOrBlue());
            link1->SetVisitedColour(CyanOrBlue());
            hostIPWidget = link1;
        } else {
            wxPanel* hostIPPanel = new wxPanel(FPPInstanceList, wxID_ANY);
            wxBoxSizer* hostIPSizer = new wxBoxSizer(wxHORIZONTAL);
            auto link1 = new wxHyperlinkCtrl(hostIPPanel, wxID_ANY, inst->hostName, lhn, wxDefaultPosition, wxDefaultSize, wxHL_DEFAULT_STYLE, "ID_HOSTNAME_" + rowStr);
            link1->SetNormalColour(CyanOrBlue());
            link1->SetVisitedColour(CyanOrBlue());
            hostIPSizer->Add(link1, 0, wxALIGN_CENTER_VERTICAL, 0);
            hostIPSizer->Add(new wxStaticText(hostIPPanel, wxID_ANY, " / "), 0, wxALIGN_CENTER_VERTICAL, 0);
            auto link2 = new wxHyperlinkCtrl(hostIPPanel, wxID_ANY, inst->ipAddress, lip, wxDefaultPosition, wxDefaultSize, wxHL_DEFAULT_STYLE, "ID_IP_" + rowStr);
            link2->SetNormalColour(CyanOrBlue());
            link2->SetVisitedColour(CyanOrBlue());
            hostIPSizer->Add(link2, 0, wxALIGN_CENTER_VERTICAL, 0);
            hostIPPanel->SetSizer(hostIPSizer);
            hostIPSizer->Fit(hostIPPanel);
            hostIPWidget = hostIPPanel;
        }
        hostIPWidget->SetMinSize(wxSize(hostIPWidget->GetBestSize().GetWidth() + 2 * hostIPWidget->GetCharWidth(), -1));
        FPPInstanceSizer->Add(hostIPWidget, 1, textCell, cellBorder);

        auto descriptionLabel = new wxStaticText(FPPInstanceList, wxID_ANY, inst->description, wxDefaultPosition, wxDefaultSize, 0, "ID_DESCRIPTION_" + rowStr);
        descriptionLabel->SetMinSize(wxSize(descriptionLabel->GetBestSize().GetWidth() + 2 * descriptionLabel->GetCharWidth(), -1));

        auto mode = inst->mode;
        auto modeLabel = new wxStaticText(FPPInstanceList, wxID_ANY, mode, wxDefaultPosition, wxDefaultSize, 0, "ID_MODE_" + rowStr);
        FPPInstanceSizer->Add(modeLabel, 1, textCell, cellBorder);

        auto versionLabel = new wxStaticText(FPPInstanceList, wxID_ANY, inst->fullVersion, wxDefaultPosition, wxDefaultSize, 0, "ID_VERSION_" + rowStr);

        wxWindow* fseqWidget = nullptr;
        int fseqBorder = cellBorder;
        //FSEQ Type listbox
        if (inst->fppType == FPP_TYPE::FPP) {
            if (!inst->supportedForFPPConnect()) {
                doUploadCheckbox->SetValue(false);
                doUploadCheckbox->Enable(false);

                if (!inst->fullVersion.empty()) {
                    fseqWidget = new wxStaticText(FPPInstanceList, wxID_ANY, "Unsupported", wxDefaultPosition, wxDefaultSize, 0, "ID_STATIC_TEXT_FS_" + rowStr);
                }else {
                    fseqWidget = new wxStaticText(FPPInstanceList, wxID_ANY, "Unavailable", wxDefaultPosition, wxDefaultSize, 0, "ID_STATIC_TEXT_FS_" + rowStr);
                }
            } else {
                wxChoice *Choice1 = new wxChoice(FPPInstanceList, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, FSEQ_COL + rowStr);
                Choice1->Append(_("V1"));
                Choice1->Append(_("V2 zstd"));
                Choice1->Append(_("V2 Sparse/zstd"));
                Choice1->Append(_("V2 Sparse/Uncompressed"));
                Choice1->SetSelection(inst->mode == "master" ? 1 : 2);
                fseqWidget = Choice1;
                fseqBorder = 0;
            }
        } else if (inst->fppType == FPP_TYPE::FALCONV4V5 
            || inst->fppType == FPP_TYPE::POWERDMX) {
            wxChoice* Choice1 = new wxChoice(FPPInstanceList, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, FSEQ_COL + rowStr);
            Choice1->Append(_("V1"));
            Choice1->Append(_("V2 zlib"));
            Choice1->Append(_("V2 Sparse/zlib"));
            Choice1->Append(_("V2 Sparse/Uncompressed"));
            Choice1->Append(_("V2 Uncompressed"));
            Choice1->SetSelection(2);
            fseqWidget = Choice1;
            fseqBorder = 0;
        } else if (inst->fppType == FPP_TYPE::ESPIXELSTICK ) {
            // a controller that converts compressed files by itself gets the smaller file
            fseqWidget = new wxStaticText(FPPInstanceList, wxID_ANY, inst->canUploadZstdFseq ? "V2 Sparse/zstd" : "V2 Sparse/Uncompressed", wxDefaultPosition, wxDefaultSize, 0, "ID_STATIC_TEXT_FS_" + rowStr);
        } else if (inst->fppType == FPP_TYPE::GENIUS) {
            wxChoice* Choice1 = new wxChoice(FPPInstanceList, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, FSEQ_COL + rowStr);
            if (inst->fullVersion.starts_with("1")) {
                Choice1->Append(_("V2 Sparse/Uncompressed"));
            } else {                
                Choice1->Append(_("V2 Sparse/zlib"));
                Choice1->Append(_("V2 Sparse/Uncompressed"));
                Choice1->Append(_("V2 zlib"));
                Choice1->Append(_("V2 Uncompressed"));
            }
            Choice1->SetSelection(0);
            fseqWidget = Choice1;
            fseqBorder = 0;
        } else {
            fseqWidget = new wxStaticText(FPPInstanceList, wxID_ANY, "V1", wxDefaultPosition, wxDefaultSize, 0, "ID_STATIC_TEXT_FS_" + rowStr);
        }

        wxWindow* mediaWidget = nullptr;
        wxWindow* modelsWidget = nullptr;
        wxWindow* udpWidget = nullptr;
        wxWindow* proxyWidget = nullptr;
        wxWindow* playlistWidget = nullptr;
        bool playlistExpands = false;
        if (inst->fppType == FPP_TYPE::FPP && inst->supportedForFPPConnect()) {
            wxCheckBox *CheckBox1 = new wxCheckBox(FPPInstanceList, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, MEDIA_COL + rowStr);
            mediaWidget = CheckBox1;
            wxChoice* Choice1 = new wxChoice(FPPInstanceList, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, MODELS_COL + rowStr);

            Choice1->Append(_("None"));
            Choice1->Append(_("All"));
            Choice1->Append(_("Local"));
            Choice1->SetSelection(0);
            modelsWidget = Choice1;

            Choice1 = new wxChoice(FPPInstanceList, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, UDP_COL + rowStr);

            Choice1->Append(_("None"));
            Choice1->Append(_("All"));
            Choice1->Append(_("Proxied"));
            Choice1->SetSelection(0);
            udpWidget = Choice1;
            if (inst->solePlayer) {
				SetChoiceValueIndex(UDP_COL + rowStr, 1);
			} else if (inst->isaProxy) {
				SetChoiceValueIndex(UDP_COL + rowStr, 2);
			}
            wxCheckBox* CheckBoxProxy = new wxCheckBox(FPPInstanceList, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, PROXY_COL + rowStr);
            proxyWidget = CheckBoxProxy;
			CheckBoxProxy->SetValue(inst->isaProxy);

            //playlist combo box
            if (StartsWith(inst->mode, "player") || StartsWith(inst->mode, "master")) {
                wxComboBox* ComboBox1 = new wxComboBox(FPPInstanceList, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, 0, wxTE_PROCESS_ENTER, wxDefaultValidator, PLAYLIST_COL + rowStr);
                ComboBox1->Append(_(""));
                for (const auto& pl : inst->playlists) {
                    ComboBox1->Append(pl);
                }
                playlistWidget = ComboBox1;
                playlistExpands = true;
            } else {
                playlistWidget = new wxStaticText(FPPInstanceList, wxID_ANY, "");
            }

        } else if (inst->fppType == FPP_TYPE::FALCONV4V5) {
            // this probably needs to be moved as this is not really a zlib thing but only the falcons end up here today so I am going to put it here for now
            wxCheckBox *CheckBox1 = new wxCheckBox(FPPInstanceList, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, MEDIA_COL + rowStr);
            CheckBox1->SetValue(inst->mode != "remote");
            mediaWidget = CheckBox1;
        }

        auto c = _outputManager->GetControllers(inst->ipAddress);
        const ControllerCaps* caps = nullptr;
        if (c.size() == 1) {
            if (ControllerEthernet* controller = dynamic_cast<ControllerEthernet*>(c.front())) {
                caps = controller->GetControllerCaps();
            }
        }
        std::string m = FPP::GetCapeDisplayName(inst->pixelControllerType, caps);
        wxWindow* capeWidget = nullptr;
        if (m != "") {
            std::string desc = m;
            if (inst->panelSize != "") {
                desc += " - " + inst->panelSize;
            }
            wxCheckBox *CheckBox1 = new wxCheckBox(FPPInstanceList, wxID_ANY, desc, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, UPLOAD_CONTROLLER_COL + rowStr);
            CheckBox1->SetValue(false);
            capeWidget = CheckBox1;
        }

        auto addCell = [this](wxWindow* w, int flags, int border) {
            if (w != nullptr) {
                FPPInstanceSizer->Add(w, 1, flags, border);
            } else {
                FPPInstanceSizer->Add(0, 0, 1, wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL, 1);
            }
        };
        addCell(mediaWidget, wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL, 1);
        addCell(udpWidget, wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL, 1);
        addCell(proxyWidget, wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL, 1);
        addCell(capeWidget, textCell, cellBorder);
        addCell(fseqWidget, textCell, fseqBorder);
        addCell(modelsWidget, wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL, 1);
        addCell(playlistWidget, playlistExpands ? (wxALL | wxEXPAND) : (wxALL | wxALIGN_CENTER_HORIZONTAL | wxALIGN_CENTER_VERTICAL), playlistExpands ? 0 : 1);
        FPPInstanceSizer->Add(descriptionLabel, 1, textCell, cellBorder);
        FPPInstanceSizer->Add(versionLabel, 1, textCell, cellBorder);

        ++row;
    }
    for (size_t col = 0; col < 12; ++col) {
        FPPInstanceSizer->Show(col, !instances.empty());
    }
    if (instances.empty()) {
        wxString message = _("No FPP was found. Check that it is switched on and on this network, then choose Search Again.\nIf it still isn't listed, choose Add FPP and enter its address.");
        if (!_hiddenInstances.empty()) {
            message = _("None of the FPPs found belongs to this show. Untick Only Show Configured FPPs to see them.");
        }
        // Named like the first row, so that the next fill removes it
        auto* label = new wxStaticText(FPPInstanceList, wxID_ANY, message, wxDefaultPosition, wxDefaultSize, 0, CHECK_COL + "0");
        FPPInstanceSizer->Add(label, 1, wxALL, FromDIP(10));
    }
    ApplySavedHostSettings();

    const wxColour shade = InstanceRowShade(FPPInstanceList, wxSYS_COLOUR_BTNFACE);
    const int cols = FPPInstanceSizer->GetCols();
    int idx = 0;
    for (auto* item : FPPInstanceSizer->GetChildren()) {
        int r = idx++ / cols - 1;
        if (r < 0 || (r % 2) == 0 || !item->IsWindow()) {
            continue;
        }
        wxWindow* win = item->GetWindow();
        if (dynamic_cast<wxStaticText*>(win) != nullptr || dynamic_cast<wxCheckBox*>(win) != nullptr || dynamic_cast<wxHyperlinkCtrl*>(win) != nullptr) {
            win->SetBackgroundColour(shade);
        } else if (dynamic_cast<wxPanel*>(win) != nullptr) {
            win->SetBackgroundColour(shade);
            for (auto* child : win->GetChildren()) {
                child->SetBackgroundColour(shade);
            }
        }
    }

    FPPInstanceList->FitInside();
    FPPInstanceList->SetScrollRate(FromDIP(10), FromDIP(10));
    FPPInstanceList->Thaw();
    FPPInstanceList->Refresh();
}

wxPanel *FPPConnectDialog::AddInstanceHeader(const std::string &h, const std::string &tt) {
    wxPanel *Panel1 = new wxPanel(FPPInstanceList, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSIMPLE_BORDER|wxTAB_TRAVERSAL, _T("ID_PANEL1"));
    wxBoxSizer *BoxSizer1 = new wxBoxSizer(wxHORIZONTAL);
    wxStaticText *StaticText3 = new wxStaticText(Panel1, wxID_ANY, h, wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
    if(!tt.empty())
        StaticText3->SetToolTip(tt);
    BoxSizer1->Add(StaticText3, 1, wxLEFT|wxRIGHT|wxEXPAND, 5);
    Panel1->SetSizer(BoxSizer1);
    BoxSizer1->Fit(Panel1);
    BoxSizer1->SetSizeHints(Panel1);
    FPPInstanceSizer->Add(Panel1, 1, wxALL|wxEXPAND, 0);
    return Panel1;
}

void FPPConnectDialog::AddInstanceRow(const FPP &inst) {

}

void FPPConnectDialog::OnInstanceListPaint(wxPaintEvent& event) {
    wxPaintDC dc(FPPInstanceList);

    const int cols = FPPInstanceSizer->GetCols();
    std::vector<wxRect> rows;
    int right = 0;
    int idx = 0;
    for (auto* item : FPPInstanceSizer->GetChildren()) {
        int r = idx++ / cols - 1;
        if (!item->IsWindow()) {
            continue;
        }
        wxWindow* win = item->GetWindow();
        if (!win->IsShown()) {
            continue;
        }
        right = std::max(right, win->GetRect().GetRight());
        if (r < 0) {
            continue;
        }
        if (r >= static_cast<int>(rows.size())) {
            rows.resize(r + 1);
        }
        if (rows[r].IsEmpty()) {
            rows[r] = win->GetRect();
        } else {
            rows[r].Union(win->GetRect());
        }
    }
    if (rows.size() < 2) {
        return;
    }

    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(InstanceRowShade(FPPInstanceList, wxSYS_COLOUR_BTNFACE)));
    for (size_t r = 1; r < rows.size(); r += 2) {
        if (!rows[r].IsEmpty()) {
            dc.DrawRectangle(0, rows[r].GetTop() - 1, right + 2, rows[r].GetHeight() + 2);
        }
    }
}

void FPPConnectDialog::OnPopup(wxCommandEvent &event)
{
    int id = event.GetId();
    if (ID_POPUP_MNU_SELECT_BATCH == id) {
        SequenceSelector("BatchRendererItemList");
        return;
    }
    if (ID_POPUP_MNU_SELECT_FAILED == id) {
        SequenceSelector("FPPConnectFailedList");
        return;
    }
    wxWindowUpdateLocker freezeList(CheckListBox_Sequences);
    wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        bool isChecked = CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED;
        bool isSelected = CheckListBox_Sequences->IsSelected(item);
        if (id == ID_POPUP_MNU_SELECT_ALL && !isChecked) {
            CheckListBox_Sequences->CheckItem(item);
        } else if (id == ID_POPUP_MNU_DESELECT_ALL && isChecked) {
            CheckListBox_Sequences->UncheckItem(item);
        } else if (id == ID_POPUP_MNU_SELECT_HIGH && isSelected) {
            CheckListBox_Sequences->CheckItem(item);
        } else if (id == ID_POPUP_MNU_DESELECT_HIGH && isSelected) {
            CheckListBox_Sequences->UncheckItem(item);
        }
        item = CheckListBox_Sequences->GetNextItem(item);
    }
    UpdateSeqCount();
}

void FPPConnectDialog::SequenceSelector(const std::string regexKey) {

    auto* config = GetXLightsConfig();
    if (nullptr == config) {
        return;
    }
    auto const list = config->ReadStringList(regexKey);

    if (!list.empty()) {
        xLightsFrame* frame = _frame;
        wxString const& showDirectory = frame->GetShowDirectory();
        wxString const& fseqDirectory = frame->GetFseqDirectory();

        wxWindowUpdateLocker freezeList(CheckListBox_Sequences);
        auto uitem = CheckListBox_Sequences->GetFirstItem();
        while (uitem.IsOk()) {
            auto const& isChecked = CheckListBox_Sequences->GetCheckedState(uitem) == wxCHK_CHECKED;
            if (isChecked) {
                CheckListBox_Sequences->UncheckItem(uitem);
            } 
            uitem = CheckListBox_Sequences->GetNextItem(uitem);
        }
        for (auto const& seq : list) {
            auto const& xsqName = showDirectory + wxFileName::GetPathSeparator() + wxString::FromUTF8(seq);
            wxFileName fseqFile(xsqName);
            fseqFile.SetExt("fseq");
            
            if (fseqDirectory != showDirectory) {
                fseqFile.SetPath(fseqDirectory);
            }
            auto const& fseqName = fseqFile.GetFullPath();
            auto item = CheckListBox_Sequences->GetFirstItem();
            while (item.IsOk()) {
                if (GetSequencePath(CheckListBox_Sequences, item) == fseqName) {
                    CheckListBox_Sequences->CheckItem(item);
                    break;
                }
                item = CheckListBox_Sequences->GetNextItem(item);
            }
        }
        UpdateSeqCount();
    }
}

FPPConnectDialog::~FPPConnectDialog()
{
    unsigned int sortCol = SORT_SEQ_NAME_COL;
    bool ascendingOrder = 1;
    auto* config = GetXLightsConfig();
    CheckListBox_Sequences->GetSortColumn(&sortCol, &ascendingOrder);
    config->Write("xLightsFPPConnectSequenceSortCol", sortCol);
    config->Write("xLightsFPPConnectSequenceSortOrder", ascendingOrder);

    int i = SplitterWindow1->GetSashPosition();
    config->Write("FPPConnectSashPosition", i);
    config->Write("FPPConnectKeepOpen", KeepWinOpen->GetValue());

    SaveWindowPosition("xLightsFPPConnectPos", this);

	//(*Destroy(FPPConnectDialog)
	//*)

    for (const auto& a : instances) {
        delete a;
    }
    for (const auto& a : _hiddenInstances) {
        delete a;
    }
}

void FPPConnectDialog::LoadSequencesFromFolder(wxString const& dir)
{
    std::set<wxString> knownPaths;
    for (auto item = CheckListBox_Sequences->GetFirstItem(); item.IsOk(); item = CheckListBox_Sequences->GetNextItem(item)) {
        knownPaths.insert(GetSequencePath(CheckListBox_Sequences, item));
    }
    LoadSequencesFromFolder(dir, knownPaths);
}

std::string FPPConnectDialog::ResolveSequenceMedia(const std::string& media) const
{
    std::string mediaName = media;
    if (mediaName.empty() || FileUtils::FileExistsNoDownload(mediaName)) {
        return mediaName;
    }
    xLightsFrame* frame = _frame;
    wxFileName fn(mediaName);
    for (auto& md : frame->GetMediaFolders()) {
        wxString tmn = md + GetPathSeparator() + fn.GetFullName();
        if (FileUtils::FileExistsNoDownload(tmn)) {
            return ToUTF8(tmn);
        }
    }
    std::string fixedMN = FileUtils::FixFile(ToUTF8(frame->CurrentDir), mediaName);
    if (!FileUtils::FileExistsNoDownload(fixedMN)) {
        spdlog::info("Could not find media: {} ", mediaName.c_str());
        return "";
    }
    return fixedMN;
}

bool FPPConnectDialog::ResolveCloudSequence(FPPUploadProgressDialog* prgs, const wxTreeListItem& item)
{
    auto* pathData = GetSequencePathData(CheckListBox_Sequences, item);
    if (pathData == nullptr || (!pathData->cloudFseq && pathData->cloudXsq.empty())) {
        return true;
    }
    const bool readFseq = pathData->cloudFseq;
    const std::string fseq = ToUTF8(pathData->fseq);
    const std::string xsq = ToUTF8(pathData->cloudXsq);
    prgs->setActionLabel(ToUTF8(wxString::Format(_("Downloading %s from the cloud"), wxFileName(pathData->fseq).GetFullName())));
    spdlog::info("Downloading cloud only sequence before upload: {}", fseq);

    struct CloudSequenceInfo {
        bool opened = false;
        unsigned long long channels = 0;
        std::string xsqMedia;
        std::string fseqMedia;
    };
    // The first read of a placeholder blocks until the whole file is downloaded;
    // do it off the UI thread so the progress dialog keeps painting. The thread is
    // detached so a cancel can stop waiting while the download finishes on its own.
    std::packaged_task<CloudSequenceInfo()> task([fseq, xsq, readFseq]() {
        CloudSequenceInfo info;
        if (!xsq.empty()) {
            info.xsqMedia = ScanXsqFile(xsq).mediaFile;
        }
        if (readFseq) {
            try {
                std::unique_ptr<FSEQFile> sf(FSEQFile::openFSEQFile(fseq));
                if (sf != nullptr) {
                    info.opened = true;
                    info.channels = static_cast<unsigned long long>(sf->getChannelCount());
                    info.fseqMedia = sf->getMediaFilename();
                }
            } catch (...) {
                spdlog::warn("ResolveCloudSequence: exception reading FSEQ file: {}", fseq);
            }
        }
        return info;
    });
    std::future<CloudSequenceInfo> pending = task.get_future();
    std::thread(std::move(task)).detach();
    while (pending.wait_for(std::chrono::milliseconds(50)) != std::future_status::ready) {
        if (prgs->isCancelled()) {
            spdlog::info("Upload cancelled while downloading cloud only sequence: {}", fseq);
            return false;
        }
        wxYield();
    }
    const CloudSequenceInfo info = pending.get();

    pathData->cloudFseq = false;
    pathData->cloudXsq.clear();
    if (readFseq) {
        CheckListBox_Sequences->SetItemText(item, 3, info.opened ? wxString::Format("%llu", info.channels) : wxString());
    }

    // As when the xsq is local, its media wins over the one in the fseq header
    std::string mediaName = ResolveSequenceMedia(info.xsqMedia);
    if (mediaName.empty() && pathData->media.empty() && !info.fseqMedia.empty() && pathData->fseq.Lower().EndsWith(".fseq")) {
        std::string m = FileUtils::FixFile(std::string(""), info.fseqMedia);
        if (FileUtils::FileExistsNoDownload(m)) {
            mediaName = m;
        }
    }
    if (!mediaName.empty()) {
        pathData->media = ToWXString(mediaName);
        CheckListBox_Sequences->SetItemText(item, 2, wxFileName(pathData->media).GetFullName() + "  ");
    }
    UpdateSeqCount();
    return true;
}

void FPPConnectDialog::AddSequenceListItem(const wxString& fseqPath, const std::string& media, std::set<wxString>& knownPaths, const wxString& cloudXsq) const
{
    wxTreeListItem item = CheckListBox_Sequences->AppendItem(CheckListBox_Sequences->GetRootItem(),
                                                             "  " + SequenceDisplayName(fseqPath) + "  ");
    auto* pathData = new SequencePathData();
    pathData->fseq = fseqPath;
    CheckListBox_Sequences->SetItemData(item, pathData);

    DisplayDateModified(fseqPath, item);

    std::string mediaName = media;
    if (FileUtils::IsCloudPlaceholder(ToUTF8(fseqPath))) {
        // Opening it to read the header would download the whole fseq
        spdlog::debug("FSEQ is cloud only, details deferred to upload: {}", ToUTF8(fseqPath));
        pathData->cloudFseq = true;
        CheckListBox_Sequences->SetItemText(item, 3, _("Cloud only") + "  ");
    } else if (FileExists(fseqPath)) {
        try {
            std::unique_ptr<FSEQFile> sf(FSEQFile::openFSEQFile(ToUTF8(fseqPath)));
            if (sf != nullptr) {
                if (auto it = _outdatedFseqs.find(wxFileName(fseqPath).GetFullPath()); it != _outdatedFseqs.end() && it->second.count(sf->getUniqueId()) != 0) {
                    pathData->outdated = true;
                    CheckListBox_Sequences->SetItemText(item, 1, CheckListBox_Sequences->GetItemText(item, 1) + _("older than the sequence") + "  ");
                }
                auto ch = sf->getChannelCount();
                CheckListBox_Sequences->SetItemText(item, 3, wxString::Format("%llu", static_cast<unsigned long long>(ch)));
                if (mediaName.empty() && fseqPath.Lower().EndsWith(".fseq")) {
                    std::string m = sf->getMediaFilename();
                    if (!m.empty()) {
                        m = FileUtils::FixFile(std::string(""), m);
                        if (FileUtils::FileExistsNoDownload(m)) {
                            mediaName = m;
                        }
                    }
                }
            }
        } catch (...) {
            spdlog::warn("AddSequenceListItem: exception reading FSEQ file: {}", ToUTF8(fseqPath));
        }
    }
    // The xsq's media takes priority over the fseq header's, so read it at upload
    pathData->cloudXsq = cloudXsq;

    if (!mediaName.empty()) {
        CheckListBox_Sequences->SetItemText(item, 2, wxFileName(ToWXString(mediaName)).GetFullName() + "  ");
        pathData->media = ToWXString(mediaName);
    }

    knownPaths.insert(fseqPath);
}

void FPPConnectDialog::LoadSequencesFromFolder(wxString const& dir, std::set<wxString>& knownPaths)
{
    wxLogNull logNo; //kludge: avoid "error 0" message from wxWidgets
    spdlog::info("Scanning folder for sequences for FPP upload: {}", ToUTF8(dir));

    wxDir directory;
    if (!directory.Open(dir)) {
        spdlog::warn("LoadSequencesFromFolder: could not open directory: {}", ToUTF8(dir));
        return;
    }

    wxArrayString files;
    try {
        GetAllFilesInDir(dir, files, "*.x*");
    } catch (const std::exception& e) {
        spdlog::warn("LoadSequencesFromFolder: exception listing *.x* files in folder: {} ({})", ToUTF8(dir), e.what());
        files.clear();
    } catch (...) {
        spdlog::warn("LoadSequencesFromFolder: unknown (non-std) exception listing *.x* files in folder: {}", ToUTF8(dir));
        files.clear();
    }

    for (auto &filename : files) {
        try {
            wxFileName fn(filename);
            wxString file = fn.GetFullName();
            if (file != XLIGHTS_RGBEFFECTS_FILE
                && file != OutputManager::GetNetworksFileName()
                && file != XLIGHTS_KEYBINDING_FILE
                && (file.Lower().EndsWith("xml") || file.Lower().EndsWith("xsq"))) {
                // Reading even the first few KB of a cloud-only xsq downloads all of it.
                // Skip the scan and let a matching fseq decide that it is a sequence;
                // a cloud-only .xml is too likely not to be one to assume it is.
                const bool xsqInCloud = FileUtils::IsCloudPlaceholder(ToUTF8(filename));
                if (xsqInCloud ? !file.Lower().EndsWith("xsq") : !FileExists(filename)) {
                    continue;
                }
                bool isSequence = true;
                std::string mediaName;
                std::set<uint64_t> outdatedFseqs;
                if (!xsqInCloud) {
                    // Quick scan of first few KB to detect xLights sequence and media file
                    XsqFileInfo info = ScanXsqFile(ToUTF8(filename));
                    isSequence = info.isSequence;
                    mediaName = info.mediaFile;
                    outdatedFseqs = info.outdatedFseqs;
                }

                xLightsFrame* frame = _frame;

                // if fpp dir and show dir match then start with the fseq in the current dir ... only if that does not exist take the one from the show dir
                // this is consistent with the code in SaveSequence
                wxString fseqName = dir + wxFileName::GetPathSeparator() + file.substr(0, file.length() - 4) + ".fseq";
                auto fseqExists = [](const wxString& f) { return FileUtils::FileExistsNoDownload(ToUTF8(f)); };
                if (frame->GetFseqDirectory() != frame->GetShowDirectory() || !fseqExists(fseqName)) {
                    fseqName = frame->GetFseqDirectory() + GetPathSeparator() + file.substr(0, file.length() - 4) + ".fseq";
                }
                if (isSequence) {
                    //need to check for existence of fseq
                    if (!fseqExists(fseqName)) {
                        isSequence = false;
                    }
                }
                mediaName = ResolveSequenceMedia(mediaName);
                spdlog::debug("XML:  {}   IsSeq:  {}    FSEQ:  {}   Media:  {}   Cloud: {}", (const char*)file.c_str(), isSequence, (const char*)fseqName.c_str(), (const char*)mediaName.c_str(), xsqInCloud);
                if (isSequence) {

                    // where you have show folders within show folders and sequences with the same name
                    // such as when you have an imported subfolder this can create duplicates ... so lets first check
                    // we dont already have the fseq file in the list

                    if (knownPaths.find(fseqName) == knownPaths.end()) {
                        _outdatedFseqs[wxFileName(fseqName).GetFullPath()].merge(outdatedFseqs);
                        AddSequenceListItem(fseqName, mediaName, knownPaths, xsqInCloud ? filename : wxString());
                    }
                }
            }
        } catch (const std::exception& e) {
            spdlog::warn("LoadSequencesFromFolder: exception processing file: {} ({})", ToUTF8(filename), e.what());
        } catch (...) {
            spdlog::warn("LoadSequencesFromFolder: unknown (non-std) exception processing file: {}", ToUTF8(filename));
        }
    }

    // we also need to load fseq/eseq files which may not have the same name as an xsq file
    files.clear();
    try {
        GetAllFilesInDir(dir, files, "*.?seq");
    } catch (const std::exception& e) {
        spdlog::warn("LoadSequencesFromFolder: exception listing *.?seq files in folder: {} ({})", ToUTF8(dir), e.what());
        files.clear();
    } catch (...) {
        spdlog::warn("LoadSequencesFromFolder: unknown (non-std) exception listing *.?seq files in folder: {}", ToUTF8(dir));
        files.clear();
    }

    for (auto& filename : files) {
        try {
            spdlog::debug("SEQ:  {}", ToUTF8(filename));

            if (knownPaths.find(filename) == knownPaths.end()) {
                AddSequenceListItem(filename, "", knownPaths);
            }
        } catch (const std::exception& e) {
            spdlog::warn("LoadSequencesFromFolder: exception processing seq file: {} ({})", ToUTF8(filename), e.what());
        } catch (...) {
            spdlog::warn("LoadSequencesFromFolder: unknown (non-std) exception processing seq file: {}", ToUTF8(filename));
        }
    }

    if (ChoiceFilter->GetSelection() == 0) {
        wxString file;
        bool fcont = directory.GetFirst(&file, wxEmptyString, wxDIR_DIRS);
        while (fcont) {
            if (file != "Backup") {
                // Each subfolder recurses independently -- a failure two levels
                // down shouldn't be reported against this folder, and shouldn't
                // stop siblings of the failing subfolder from being scanned.
                LoadSequencesFromFolder(dir + wxFileName::GetPathSeparator() + file, knownPaths);
            }
            fcont = directory.GetNext(&file);
        }
    }
}

void FPPConnectDialog::FindOutdatedFseqs(wxString const& dir)
{
    wxLogNull logNo;
    wxDir directory;
    if (!directory.Open(dir)) {
        return;
    }
    wxString file;
    for (bool more = directory.GetFirst(&file, "*.xsq", wxDIR_FILES); more; more = directory.GetNext(&file)) {
        const std::string xsq = ToUTF8(dir + wxFileName::GetPathSeparator() + file);
        wxFileName fseq(_frame->GetFseqDirectory(), file);
        fseq.SetExt("fseq");
        if (FileUtils::FileExistsNoDownload(ToUTF8(fseq.GetFullPath())) && !FileUtils::IsCloudPlaceholder(xsq)) {
            _outdatedFseqs[fseq.GetFullPath()].merge(ScanXsqFile(xsq).outdatedFseqs);
        }
    }
    for (bool more = directory.GetFirst(&file, wxEmptyString, wxDIR_DIRS); more; more = directory.GetNext(&file)) {
        if (file != "Backup") {
            FindOutdatedFseqs(dir + wxFileName::GetPathSeparator() + file);
        }
    }
}

void FPPConnectDialog::LoadSequences()
{
    // On macOS every append/text/check change reloads the table and re-measures
    // all autosized columns; frozen, the column sizing is done once on Thaw().
    wxWindowUpdateLocker freezeList(CheckListBox_Sequences);
    CheckListBox_Sequences->DeleteAllItems();
    xLightsFrame* frame = _frame;
    wxString fseqDir = frame->GetFseqDirectory();
    if (fseqDir.IsEmpty()) {
        fseqDir = xLightsFrame::CurrentDir;
    }

    _outdatedFseqs.clear();
    if (ChoiceFolder->GetSelection() == 0) {
        if (fseqDir != frame->GetShowDirectory()) {
            // The sequences are not beside the files listed.
            FindOutdatedFseqs(xLightsFrame::CurrentDir);
        }
        LoadSequencesFromFolder(fseqDir);
    }
    else {
        const wxString folder = ChoiceFolder->GetString(ChoiceFolder->GetSelection());
        LoadSequencesFromFolder(xLightsFrame::CurrentDir + wxFileName::GetPathSeparator() + folder);
    }

    if (xLightsFrame::CurrentSeqXmlFile != nullptr) {
        wxString curSeq = xLightsFrame::CurrentSeqXmlFile->GetFullPath();
        if (!curSeq.StartsWith(xLightsFrame::CurrentDir)) {
            LoadSequencesFromFolder(curSeq);
        }
        wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
        while (item.IsOk()) {
            if (curSeq == GetSequencePath(CheckListBox_Sequences, item)) {
                CheckListBox_Sequences->CheckItem(item);
                break;
            }
            item = CheckListBox_Sequences->GetNextItem(item);
        }
    }

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        auto const saved = config->ReadStringList("FPPConnectSelectedSequences");

        if (!saved.empty()) {
            std::set<std::string> const savedUploadItems(saved.begin(), saved.end());

            wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
            while (item.IsOk()) {
                if (savedUploadItems.count(GetSequencePath(CheckListBox_Sequences, item).utf8_string()) != 0) {
                    auto* pathData = GetSequencePathData(CheckListBox_Sequences, item);
                    if (pathData != nullptr && pathData->outdated) {
                        pathData->keepSelected = true;
                    } else {
                        CheckListBox_Sequences->CheckItem(item);
                    }
                }
                item = CheckListBox_Sequences->GetNextItem(item);
            }
        }
    }

    CheckListBox_Sequences->SetColumnWidth(2, wxCOL_WIDTH_AUTOSIZE);
    CheckListBox_Sequences->SetColumnWidth(1, wxCOL_WIDTH_AUTOSIZE);
    CheckListBox_Sequences->SetColumnWidth(0, wxCOL_WIDTH_AUTOSIZE);
    if (!CheckListBox_Sequences->GetFirstItem().IsOk()) {
        CheckListBox_Sequences->SetColumnWidth(0, FromDIP(250));
    }
}

void FPPConnectDialog::OnButton_UploadClick(wxCommandEvent& event)
{
    std::vector<bool> doUpload(instances.size());
    for (size_t i = 0; i < doUpload.size(); ++i) {
        doUpload[i] = GetCheckValue(CHECK_COL + std::to_string(i));
    }
    if (std::find(doUpload.begin(), doUpload.end(), true) == doUpload.end()) {
        if (instances.empty()) {
            DisplayError("There is no FPP in the list. Choose Search Again to look for one, or Add FPP to enter its address.", this);
        } else {
            DisplayError("Tick Upload for at least one FPP in the list.", this);
        }
        return;
    }

    Button_Upload->Enable(false);
    AddFPPButton->Enable(false);

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        config->WriteStringList("FPPConnectFailedList", {});
        config->Flush();
    }
    for (const auto& inst : instances) {
		inst->faileduploads.clear();
		inst->ClearUploadedSequences();
		inst->ResetUnreachable();
	}

    FPPUploadProgressDialog prgs(this);
    int row = 0;
    for (auto* inst : instances) {
        inst->_ui = _frame;
        // not in discovery so we can increase the timeouts to make sure things get transferred
        inst->defaultConnectTimeout = 5000;
        inst->messages.clear();
        if (doUpload[row]) {
            std::string rowStr = std::to_string(row);
            std::string l = inst->hostName + " - " + inst->ipAddress;
            wxGauge* gauge = prgs.addGauge(l);
            inst->setProgress({
                [gauge](int val) { gauge->SetValue(val); },
                [&prgs]() -> bool { return prgs.isCancelled(); },
                []() { wxYield(); }
            });
        } else {
            inst->setProgress({});
        }
        ++row;
    }
    //prgs.SetSize(450, 400);
    prgs.scrolledWindow->SetSizer(prgs.scrolledWindowSizer);
    prgs.scrolledWindow->FitInside();
    prgs.scrolledWindow->SetScrollRate(5, 5);
    std::vector<std::string> seqNames;
    for (wxTreeListItem it = CheckListBox_Sequences->GetFirstItem(); it.IsOk(); it = CheckListBox_Sequences->GetNextItem(it)) {
        if (CheckListBox_Sequences->GetCheckedState(it) == wxCHK_CHECKED) {
            seqNames.push_back(ToUTF8(wxFileName(GetSequencePath(CheckListBox_Sequences, it)).GetFullName()));
        }
    }
    prgs.setSequences(seqNames);
    prgs.SetSizeHints(prgs.FromDIP(wxSize(350, 400)));
    prgs.Fit();
    prgs.setActionLabel("Preparing Configuration");

    _uploadProgressDialog = &prgs;
    _uploadInProgress = true;
    CallAfter(&FPPConnectDialog::doUpload, &prgs, doUpload);
    int c = prgs.ShowModal();
    _uploadInProgress = false;
    _uploadProgressDialog = nullptr;

    if (_closeRequestedDuringUpload) {
        // The user tried to close this dialog while the upload was still
        // running; we vetoed that close and cancelled the upload instead
        // (see OnClose). Now that the nested modal has safely unwound,
        // honor the close request.
        _closeRequestedDuringUpload = false;
        EndDialog(wxID_CLOSE);
        return;
    }

    if (!c) {
        SaveSettings();
        auto kwo = this->KeepWinOpen->Get3StateValue();
        if (kwo != wxCHK_CHECKED) {
#ifndef _DEBUG
        EndDialog(wxID_CLOSE);
#endif
        }
    }
    Button_Upload->Enable(true);
    AddFPPButton->Enable(true);
}

// fppd prefers a saved model over the one it auto-creates for a port with the
// same description, so xLights-generated models left behind by an earlier
// models upload keep driving overlays and Display Testing at their old
// channels after the layout changes.  Offer to refresh them rather than doing
// it silently - a models upload restarts fppd.
void FPPConnectDialog::PromptForOutdatedModels(FPPUploadProgressDialog *prgs, const std::vector<bool>& doUpload, std::vector<int>& modelsMode) {
    prgs->startStep(ToUTF8(_("Checking models")));
    prgs->setActionLabel(ToUTF8(_("Comparing the models on each FPP with the layout")));

    std::map<int, int> refresh;
    std::map<int, size_t> resultIndex;
    std::vector<FPPUploadProgressDialog::ControllerResult> results;
    int checkedCount = 0;
    wxString details;
    int row = 0;
    for (const auto& inst : instances) {
        if (doUpload[row] && inst->fppType == FPP_TYPE::FPP && inst->supportedForFPPConnect() && modelsMode[row] != 0) {
            results.push_back({ inst->hostName + " - " + inst->ipAddress, ToUTF8(_("Models will be uploaded")) });
        } else if (doUpload[row] && modelsMode[row] == 0 && inst->fppType == FPP_TYPE::FPP && inst->supportedForFPPConnect()) {
            ++checkedCount;
            auto c = _outputManager->GetControllers(inst->ipAddress);
            int32_t sc = 0;
            int32_t ec = std::numeric_limits<int32_t>::max();
            if (c.size() == 1) {
                sc = c.front()->GetStartChannel();
                ec = c.front()->GetEndChannel();
            }
            bool allInRange = true;
            auto outdated = inst->FindOutdatedXLightsModels(&_frame->AllModels, sc, ec, allInRange);
            if (!outdated.empty()) {
                refresh[row] = (c.size() == 1 && allInRange) ? 2 : 1;

                wxString names;
                for (size_t i = 0; i < outdated.size() && i < 5; ++i) {
                    names += (i ? ", " : "") + ToWXString(outdated[i]);
                }
                if (outdated.size() > 5) {
                    names += wxString::Format(" and %d more", (int)(outdated.size() - 5));
                }
                details += "\n" + ToWXString(inst->hostName) + " (" + ToWXString(inst->ipAddress) + "): " + names;
                resultIndex[row] = results.size();
                results.push_back({ inst->hostName + " - " + inst->ipAddress, ToUTF8(_("Out of date: ") + names) });
            } else {
                results.push_back({ inst->hostName + " - " + inst->ipAddress, ToUTF8(_("Up to date")) });
            }
        }
        ++row;
    }
    if (refresh.empty()) {
        wxString status = results.empty() ? _("nothing to check") : (checkedCount > 0 ? _("up to date") : _("will be uploaded"));
        prgs->finishStep(ToUTF8(_("Models")), ToUTF8(status), false, results);
        return;
    }
    const wxString outdatedOn = wxString::Format(wxPLURAL("out of date on %d controller", "out of date on %d controllers", (int)refresh.size()), (int)refresh.size());

    wxString msg = "These FPP instances have models uploaded by xLights that no longer match the layout:\n" + details +
                   "\n\nFPP uses them for Display Testing and pixel overlays in place of the models it creates from the "
                   "string outputs, so they will light the wrong pixels.\n\n"
                   "Upload models to these instances now? FPPD will restart.";
    wxMessageDialog dlg(prgs, msg, "Outdated Models on FPP", wxYES_NO | wxICON_WARNING | wxCENTRE);
    dlg.SetYesNoLabels("Upload Models", "Leave As Is");
    if (dlg.ShowModal() != wxID_YES) {
        for (const auto& [r, idx] : resultIndex) {
            results[idx].status += ToUTF8(_(" - left as is"));
        }
        prgs->finishStep(ToUTF8(_("Models")), ToUTF8(outdatedOn + _(", left as is")), true, results);
        return;
    }
    for (const auto& [r, mode] : refresh) {
        modelsMode[r] = mode;
    }
    for (const auto& [r, idx] : resultIndex) {
        results[idx].status += ToUTF8(_(" - will be uploaded"));
    }
    prgs->finishStep(ToUTF8(_("Models")), ToUTF8(outdatedOn + _(", will be uploaded")), false, results);
}

void FPPConnectDialog::doUpload(FPPUploadProgressDialog *prgs, std::vector<bool> doUpload) {
    
    xLightsFrame* frame = _frame;
    int pw, ph;
    frame->GetLayoutPreview()->GetVirtualCanvasSize(pw, ph);
    std::map<std::string, std::string> virtualDisplayData;
    FPP::CreateVirtualDisplayMap(frame->AllModels, frame->AllObjects, pw, ph, virtualDisplayData);
    bool cancelled = false;

    std::vector<int> modelsMode(instances.size());
    for (size_t r = 0; r < instances.size(); ++r) {
        modelsMode[r] = GetChoiceValueIndex(MODELS_COL + std::to_string(r));
    }
    PromptForOutdatedModels(prgs, doUpload, modelsMode);

    prgs->startStep(ToUTF8(_("Sending controller settings")));
    std::vector<FPPUploadProgressDialog::ControllerResult> settingsResults;
    int settingsFailed = 0;
    int row = 0;
    for (const auto& inst : instances) {
        std::string rowStr = std::to_string(row);
        if (!cancelled && doUpload[row]) {
            prgs->setActionLabel(ToUTF8(wxString::Format(_("Sending settings to %s - %s"), wxString::FromUTF8(inst->hostName), wxString::FromUTF8(inst->ipAddress))));
            std::vector<wxString> sent;
            bool noConnection = false;
            auto controller = _outputManager->GetControllers(inst->ipAddress);
            if (controller.size() == 1 && inst->ranges == "") {
                ControllerEthernet *ipcontroller = dynamic_cast<ControllerEthernet*>(controller.front());
                if (ipcontroller) {
                    uint32_t sc = ipcontroller->GetStartChannel() - 1;
                    inst->ranges = std::to_string(sc) + "-" + std::to_string(sc + ipcontroller->GetChannels() - 1);
                }
            }
            if (inst->fppType == FPP_TYPE::FPP) {
                std::string playlist = GetChoiceValue(PLAYLIST_COL + rowStr);
                if (playlist != "") {
                    cancelled |= inst->UploadPlaylist(playlist);
                    sent.push_back(_("playlist"));
                }
                if (GetCheckValue(PROXY_COL + rowStr)) {
                    cancelled |= inst->UploadControllerProxies(_outputManager);
                    sent.push_back(_("proxies"));
                }
                if (GetChoiceValueIndex(UDP_COL + rowStr) == 1) {
                    std::map<int, int> udpRanges;
                    auto outputs = inst->CreateUniverseFile(_outputManager->GetControllers(), false, &udpRanges);
                    cancelled |= inst->UploadUDPOut(outputs);
                    //add the UDP ranges into the list of ranges
                    std::map<int, int> rngs(udpRanges);
                    inst->FillRanges(rngs);
                    inst->SetNewRanges(rngs);
                    inst->SetRestartFlag();
                    sent.push_back(_("UDP outputs"));
                } else if (GetChoiceValueIndex(UDP_COL + rowStr) == 2) {
                    cancelled |= inst->UploadUDPOutputsForProxy(_outputManager);
                    inst->SetRestartFlag();
                    sent.push_back(_("UDP outputs"));
                }
                if (GetCheckValue(UPLOAD_CONTROLLER_COL + rowStr)) {
                    auto c = _outputManager->GetControllers(inst->ipAddress);
                    if (c.size() == 1) {
                        bool controllerCancelled = false;
                        controllerCancelled |= inst->UploadPanelOutputs(&frame->AllModels, _outputManager, c.front());
                        controllerCancelled |= inst->UploadVirtualMatrixOutputs(&frame->AllModels, _outputManager, c.front());
                        controllerCancelled |= inst->UploadPixelOutputs(&frame->AllModels, _outputManager, c.front());
                        controllerCancelled |= inst->UploadSerialOutputs(&frame->AllModels, _outputManager, c.front());
                        controllerCancelled |= inst->SetInputUniversesBridge(c.front());
                        cancelled |= controllerCancelled;
                        sent.push_back(_("controller outputs"));

                        if (!controllerCancelled) {
                            auto ts = FormatTimestamp();
                            auto* config = GetXLightsConfig();
                            auto ctrlName = c.front()->GetName();
                            config->Write(MakeControllerTimestampKey("LastInputUpload", ctrlName, frame->showDirectory), wxString::FromUTF8(ts.c_str()));
                            config->Write(MakeControllerTimestampKey("LastOutputUpload", ctrlName, frame->showDirectory), wxString::FromUTF8(ts.c_str()));
                            config->Flush();
                        }
                    }
                }
                if (modelsMode[row] == 1) {
                    auto const& memoryMaps = inst->CreateModelMemoryMap(&frame->AllModels, 0, std::numeric_limits<int32_t>::max());
                    cancelled |= inst->UploadModels(memoryMaps);
                    cancelled |= inst->UploadSubModelsAndGroups(&frame->AllModels, 0, std::numeric_limits<int32_t>::max());
                    // each of these sets the restart flag if it changed anything
                    cancelled |= inst->UploadDisplayMap(virtualDisplayData);
                    sent.push_back(_("models"));
                } else if (modelsMode[row] == 2) {
                    auto c = _outputManager->GetControllers(inst->ipAddress);
                    if (c.size() == 1) {
                        auto const& memoryMaps = inst->CreateModelMemoryMap(&frame->AllModels, c.front()->GetStartChannel(), c.front()->GetEndChannel());
                        cancelled |= inst->UploadModels(memoryMaps);
                        cancelled |= inst->UploadSubModelsAndGroups(&frame->AllModels, c.front()->GetStartChannel(), c.front()->GetEndChannel());
                        sent.push_back(_("models"));
                        // cancelled |= inst->UploadDisplayMap(displayMap);
                    }
                }
                //if restart flag is now set, restart and recheck range
                inst->Restart(true);
            } else if (GetCheckValue(UPLOAD_CONTROLLER_COL + rowStr) && controller.size() == 1) {
                BaseController* bc = BaseController::CreateBaseController(controller.front(), inst->ipAddress);
                if (bc == nullptr) {
                    // CreateBaseController returns null when the controller has no
                    // caps, or resolves to a multicast address. Every other caller
                    // checks; this one made a virtual call through the null instead.
                    inst->messages.push_back("Unable to upload: no usable connection for this controller.");
                    noConnection = true;
                } else if (bc->UploadForImmediateOutput(&frame->AllModels, _outputManager, controller.front(), frame)) {
                    sent.push_back(_("controller outputs"));
                    auto ts = FormatTimestamp();
                    auto* config = GetXLightsConfig();
                    auto ctrlName = controller.front()->GetName();
                    config->Write(MakeControllerTimestampKey("LastInputUpload", ctrlName, frame->showDirectory), wxString::FromUTF8(ts.c_str()));
                    config->Write(MakeControllerTimestampKey("LastOutputUpload", ctrlName, frame->showDirectory), wxString::FromUTF8(ts.c_str()));
                    config->Flush();
                }
                delete bc;
            }
            const bool failed = cancelled && !prgs->isCancelled();
            wxString status;
            for (auto const& what : sent) {
                status += (status.empty() ? _("Sent ") : wxString(", ")) + what;
            }
            if (noConnection) {
                status = _("Failed: no usable connection");
                ++settingsFailed;
            } else if (inst->IsUnreachable()) {
                status = _("Failed: not responding");
                noConnection = true;
                ++settingsFailed;
            } else if (failed) {
                status = _("Failed") + (status.empty() ? wxString() : " (" + status + ")");
                ++settingsFailed;
            } else if (cancelled) {
                status = _("Cancelled");
            } else if (status.empty()) {
                status = _("Nothing to send");
            }
            settingsResults.push_back({ inst->hostName + " - " + inst->ipAddress, ToUTF8(status), failed || noConnection });
        } else if (doUpload[row]) {
            // skipped because an earlier controller failed or the upload was cancelled
            settingsResults.push_back({ inst->hostName + " - " + inst->ipAddress, ToUTF8(_("Not sent")) });
        }
        ++row;
    }
    // UploadDisplayMap queues the virtual display assets; finish them here
    // rather than leaving them to an idle pump after the dialog is gone
    while (CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
        wxYield();
    }
    wxString settingsStatus = _("done");
    if (settingsFailed > 0) {
        settingsStatus = wxString::Format(wxPLURAL("failed on %d controller", "failed on %d controllers", settingsFailed), settingsFailed);
    } else if (cancelled) {
        settingsStatus = _("cancelled");
    }
    prgs->finishStep(ToUTF8(_("Controller settings")), ToUTF8(settingsStatus), cancelled, settingsResults);
    row = 0;
    for (const auto& inst : instances) {
        if (!cancelled && doUpload[row]) {
            // update the channel ranges now that the config has been uploaded an fppd restarted
            inst->UpdateChannelRanges();
        }
        ++row;
    }
    row = 0;
    size_t seqIndex = 0;
    wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
    while (item.IsOk()) {
        if (CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED) {
            cancelled |= prgs->isCancelled();
            if (cancelled) {
                // nothing more is sent; finish() lists the rest as not started
                break;
            }
            for (const auto& inst : instances) {
                inst->updateProgress(0, true);
            }
            prgs->startSequence(seqIndex);
            std::vector<size_t> failuresBefore;
            for (const auto& inst : instances) {
                failuresBefore.push_back(inst->faileduploads.size());
            }
            std::vector<bool> willUpload(instances.size(), false);
            std::vector<bool> sendFailed(instances.size(), false);
            std::vector<bool> upToDate(instances.size(), false);
            std::vector<bool> uploaded(instances.size(), false);
            int seqUploadTargets = 0;
            if (!ResolveCloudSequence(prgs, item)) {
                cancelled = true;
                prgs->finishSequence(seqIndex, FPPUploadProgressDialog::SequenceState::Cancelled, "", {});
                break;
            }
            wxString fseqRaw = GetSequencePath(CheckListBox_Sequences, item);
            std::string fseq = ToUTF8(fseqRaw);
            std::string media = ToUTF8(GetMediaPath(CheckListBox_Sequences, item));

            FSEQFile *seq = FSEQFile::openFSEQFile(fseq);
            const bool seqOpened = seq != nullptr;
            if (seq) {
                // every frame is read in order below to build the upload
                seq->setReadPattern(FSEQFile::ReadPattern::Bulk);
                bool uploadingMedia = false;
                for (row = 0; row < (int)doUpload.size() && !media.empty(); ++row) {
                    uploadingMedia |= doUpload[row] && GetCheckValue(MEDIA_COL + std::to_string(row));
                }
                if (uploadingMedia) {
                    prgs->setActionLabel(ToUTF8(wxString::Format(_("Checking media (%s) and FSEQ file for %s"), wxFileName(ToWXString(media)).GetFullName(), wxFileName(ToWXString(fseq)).GetFullName())));
                } else {
                    prgs->setActionLabel(ToUTF8(wxString::Format(_("Checking FSEQ file for %s"), wxFileName(ToWXString(fseq)).GetFullName())));
                }
                row = 0;
                for (const auto& inst : instances) {
                    if (!cancelled && doUpload[row]) {
                        inst->PrefetchSequenceMeta(fseq);
                    }
                    row++;
                }
                while (CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
                    wxYield();
                }
                row = 0;
                int uploadCount = 0;
                int prepareCount = 0;
                for (const auto& inst : instances) {
                    std::string rowStr = std::to_string(row);
                    if (!cancelled && doUpload[row]) {
                        std::string m2 = media;
                        if (!GetCheckValue(MEDIA_COL + rowStr)) {
                            m2 = "";
                        }

                        int fseqversion{ 1 };
                        FSEQFile::CompressionType cType{ FSEQFile::CompressionType::none };
                        bool sparse{ false };
                        if (inst->fppType == FPP_TYPE::FPP || inst->fppType == FPP_TYPE::FALCONV4V5 || inst->fppType == FPP_TYPE::GENIUS || inst->fppType == FPP_TYPE::POWERDMX) {
                            std::tie(fseqversion, cType, sparse) = DecodeFSEQVersionAndCompression(GetChoiceValue(FSEQ_COL + rowStr));
                        } else {
                            fseqversion = 2;
                            sparse = true;
                            if (inst->fppType == FPP_TYPE::ESPIXELSTICK && inst->canUploadZstdFseq) {
                                cType = FSEQFile::CompressionType::zstd;
                            }
                        }
                        if (inst->PrepareUploadSequence(seq, fseq, m2, fseqversion, cType, sparse)) {
                            sendFailed[row] = true;
                            cancelled = true;
                        } else {
                            upToDate[row] = !inst->WillUploadSequence();
                        }
                    }
                    row++;
                }
                while (CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
                    wxYield();
                }
                row = 0;
                for (const auto& inst : instances) {
                    if (!cancelled && doUpload[row]) {
                        if (inst->WillUploadSequence()) {
                            willUpload[row] = true;
                            uploadCount++;
                            if (inst->NeedCustomSequence()) {
                                prepareCount++;
                            }
                        } else {
                            inst->updateProgress(1000, true);
                        }
                    }
                    row++;
                }
                seqUploadTargets = uploadCount;
                if (!cancelled && uploadCount) {
                    // Only the remotes whose copy is out of date get a file built or sent;
                    // the rest were marked done above and their bars stay that way.
                    std::vector<FPP*> generating;
                    std::vector<FPP*> uploading;
                    row = 0;
                    for (const auto& inst : instances) {
                        if (doUpload[row] && inst->WillUploadSequence()) {
                            uploading.push_back(inst);
                            if (inst->NeedCustomSequence()) {
                                generating.push_back(inst);
                            }
                        }
                        row++;
                    }
                    bool damaged = false;
                    if (prepareCount) {
                        prgs->setActionLabel(ToUTF8(wxString::Format(_("Preparing FSEQ file for %s"), wxFileName(ToWXString(fseq)).GetFullName())));
                        for (const auto& inst : generating) {
                            inst->updateProgress(0, false);
                        }
                        wxYield();
                        int lastDone = 0;
                        static const int FRAMES_TO_BUFFER = 50;
                        std::vector<std::vector<uint8_t>> frames(FRAMES_TO_BUFFER);
                        for (size_t x = 0; x < frames.size(); x++) {
                            frames[x].resize(seq->getMaxChannel() + 1);
                        }
                        // Indexable view of instances so the per-frame fan-out below
                        // needs no cursor; position still lines up with doUpload's row.
                        std::vector<FPP*> targets(instances.begin(), instances.end());

                        for (size_t frame = 0; frame < seq->getNumFrames() && !cancelled; frame++) {
                            int donePct = frame * 1000 / seq->getNumFrames();
                            if (donePct != lastDone) {
                                lastDone = donePct;
                                for (const auto& inst : generating) {
                                    inst->updateProgress(donePct, false);
                                }
                                wxYield();
                            }

                            int lastBuffered = 0;
                            size_t startFrame = frame;
                            //Read a bunch of frames so each parallel thread has more info to work with before returning out here
                            while (lastBuffered < FRAMES_TO_BUFFER && frame < seq->getNumFrames()) {
                                FSEQFile::FrameData *f = seq->getFrame(frame);
                                if (f != nullptr) {
                                    if (!f->readFrame(&frames[lastBuffered][0], frames[lastBuffered].size())) {
                                        damaged = true;
                                    }
                                    delete f;
                                } else {
                                    damaged = true;
                                }
                                lastBuffered++;
                                frame++;
                            }
                            frame--;
                            parallel_for(0, (int)targets.size(), [startFrame, lastBuffered, &frames, &doUpload, &targets](int row) {
                                if (doUpload[row]) {
                                    for (int x = 0; x < lastBuffered; x++) {
                                        targets[row]->AddFrameToUpload(startFrame + x, &frames[x][0]);
                                    }
                                }
                            });
                        }
                    }
                    if (damaged || seq->readFailed()) {
                        for (const auto& inst : uploading) {
                            inst->FailUploadSequence(FPP::DAMAGED_SEQUENCE);
                        }
                    }
                    row = 0;
                    prgs->setActionLabel(ToUTF8(wxString::Format(_("Sending %s to controllers"), wxFileName(ToWXString(fseq)).GetFullName())));
                    for (const auto& inst : uploading) {
                        inst->updateProgress(0, false);
                    }
                    wxYield();

                    for (const auto &inst : instances) {
                        if (!cancelled && doUpload[row]) {
                            const size_t failuresBeforeFinalize = inst->faileduploads.size();
                            cancelled |= inst->FinalizeUploadSequence();

                            if (inst->faileduploads.size() > failuresBeforeFinalize) {
                                // The sequence file couldn't be read or written, so there is nothing to send.
                                inst->ClearTempFile();
                            } else if (inst->fppType == FPP_TYPE::FALCONV4V5) {
                                // a falcon
                                std::string proxy = "";
                                auto c = _outputManager->GetControllers(inst->ipAddress);
                                if (c.size() == 1) proxy = c.front()->GetFPPProxy();
                                Falcon falcon(inst->ipAddress, proxy);

                                if (falcon.IsConnected()) {
                                    std::string m2 = media;
                                    std::string rowStr = std::to_string(row);
                                    if (!GetCheckValue(MEDIA_COL + rowStr)) {
                                        if (m2 != "") {
                                            spdlog::debug("Media file {} not uploaded because media checkbox not selected.", (const char*)m2.c_str());
                                        }
                                        m2 = "";
                                    }
                                    std::function<bool(int, std::string)> updateProg = [&prgs, inst](int val, std::string msg)
                                    {
                                        prgs->setActionLabel(msg);
                                        inst->updateProgress(val, true);
                                        return true;
                                    };
                                    cancelled |= !falcon.UploadSequence(inst->GetTempFile(), fseq, inst->mode == "remote" ? "" : m2, updateProg);
                                }
                                else {
                                    spdlog::debug("Upload failed as FxxV4 is not connected.");
                                    cancelled = true;
                                }
                                inst->ClearTempFile();
                            } else if (inst->fppType == FPP_TYPE::GENIUS) {
                                // a Genius
                                std::string proxy;
                                auto c = _outputManager->GetControllers(inst->ipAddress);
                                if (c.size() == 1) {
                                    proxy = c.front()->GetFPPProxy();
                                }
                                Experience genius(inst->ipAddress, proxy);
                                if (genius.IsConnected()) {
                                        std::function<bool(int, std::string)> updateProg = [&prgs, inst](int val, std::string msg) {
                                        prgs->setActionLabel(msg);
                                        inst->updateProgress(val, true);
                                        return true;
                                    };
                                    cancelled |= !genius.UploadSequence(inst->GetTempFile(), fseq, updateProg);
                                } else {
                                    spdlog::debug("Upload failed as Genius is not connected.");
                                    cancelled = true;
                                }
                                inst->ClearTempFile();
                            } else if (inst->fppType == FPP_TYPE::POWERDMX) {
                                // a PowerDMX
                                std::string proxy;
                                auto c = _outputManager->GetControllers(inst->ipAddress);
                                if (c.size() == 1) {
                                    proxy = c.front()->GetFPPProxy();
                                }
                                PowerDMX powerMax(inst->ipAddress, proxy);
                                if (powerMax.IsConnected()) {
                                    std::function<bool(int, std::string)> updateProg = [&prgs, inst](int val, std::string msg) {
                                        prgs->setActionLabel(msg);
                                        inst->updateProgress(val, true);
                                        return true;
                                    };
                                    cancelled |= !powerMax.UploadSequence(inst->GetTempFile(), fseq, updateProg);
                                } else {
                                    spdlog::debug("Upload failed as PowerDMX is not connected.");
                                    cancelled = true;
                                }
                                inst->ClearTempFile();
                            }
                            if (cancelled) {
                                sendFailed[row] = true;
                            } else {
                                uploaded[row] = willUpload[row];
                            }
                        }
                        row++;
                    }
                    while (CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
                        wxYield();
                    }
                    cancelled |= prgs->isCancelled();
                }
            }
            delete seq;
            std::vector<FPPUploadProgressDialog::ControllerResult> results;
            int failedControllers = 0;
            int mediaOnlyUploads = 0;
            int noChannelSkips = 0;
            int targets = 0;
            if (seqOpened) {
                size_t i = 0;
                for (const auto& inst : instances) {
                    if (doUpload[i]) {
                        ++targets;
                        FPPUploadProgressDialog::ControllerResult r;
                        r.name = inst->hostName + " - " + inst->ipAddress;
                        if (inst->faileduploads.size() > failuresBefore[i]) {
                            std::string files;
                            for (auto f = std::next(inst->faileduploads.begin(), failuresBefore[i]); f != inst->faileduploads.end(); ++f) {
                                files += (files.empty() ? "" : ", ") + *f;
                            }
                            r.status = ToUTF8(wxString::Format(_("Failed: %s"), wxString::FromUTF8(files)));
                            r.failed = true;
                            ++failedControllers;
                        } else if (sendFailed[i]) {
                            r.status = prgs->isCancelled() ? ToUTF8(_("Cancelled")) : ToUTF8(_("Failed"));
                            r.failed = !prgs->isCancelled();
                            failedControllers += r.failed ? 1 : 0;
                        } else if (upToDate[i] && inst->GetUploadMediaState() == FPP::MediaUploadState::Uploading) {
                            r.status = prgs->isCancelled() ? ToUTF8(_("Cancelled")) : ToUTF8(_("Uploaded media"));
                            ++mediaOnlyUploads;
                        } else if (upToDate[i] && inst->GetUploadNoChannels()) {
                            r.status = ToUTF8(_("Skipped - no channels on this controller"));
                            ++noChannelSkips;
                        } else if (upToDate[i]) {
                            r.status = ToUTF8(_("Already up to date"));
                        } else if (uploaded[i]) {
                            // an upload still in flight when Cancel was pressed is abandoned
                            r.status = prgs->isCancelled() ? ToUTF8(_("Cancelled")) : ToUTF8(_("Uploaded"));
                        } else {
                            // skipped because another controller failed or the upload was cancelled
                            r.status = ToUTF8(_("Not uploaded"));
                        }
                        if (willUpload[i]) {
                            r.details.push_back(ToUTF8(wxString::Format(_("FSEQ v%d, %s, %s, %u channels"),
                                inst->GetUploadFSEQVersion(),
                                FSEQFile::CompressionTypeStrings[(int)inst->GetUploadCompressionType()],
                                inst->GetUploadSparse() ? _("sparse") : _("full"),
                                inst->GetUploadChannelCount())));
                        }
                        const wxString mediaName = wxString::FromUTF8(inst->GetUploadMediaName());
                        // PrepareUploadSequence ran for this sequence only when one of these is set
                        switch ((upToDate[i] || willUpload[i]) ? inst->GetUploadMediaState() : FPP::MediaUploadState::None) {
                        case FPP::MediaUploadState::Uploading:
                            r.details.push_back(ToUTF8(wxString::Format(_("Media: %s - uploaded (%s)"), mediaName,
                                wxFileName::GetHumanReadableSize(wxULongLong(inst->GetUploadMediaSize())))));
                            break;
                        case FPP::MediaUploadState::UpToDate:
                            r.details.push_back(ToUTF8(wxString::Format(_("Media: %s - already up to date"), mediaName)));
                            break;
                        case FPP::MediaUploadState::NotFound:
                            r.details.push_back(ToUTF8(wxString::Format(_("Media: %s - not found"), mediaName)));
                            break;
                        default:
                            break;
                        }
                        results.push_back(r);
                    }
                    ++i;
                }
            }
            if (!seqOpened) {
                prgs->finishSequence(seqIndex, FPPUploadProgressDialog::SequenceState::Failed, ToUTF8(_("could not open the fseq")), results);
            } else if (failedControllers > 0) {
                prgs->finishSequence(seqIndex, FPPUploadProgressDialog::SequenceState::Failed,
                                     ToUTF8(wxString::Format(wxPLURAL("on %d controller", "on %d controllers", failedControllers), failedControllers)), results);
            } else if (cancelled) {
                prgs->finishSequence(seqIndex, FPPUploadProgressDialog::SequenceState::Cancelled, "", results);
            } else if (seqUploadTargets == 0 && mediaOnlyUploads == 0 && noChannelSkips > 0 && noChannelSkips == targets) {
                prgs->finishSequence(seqIndex, FPPUploadProgressDialog::SequenceState::Skipped,
                                     ToUTF8(_("no channels on the selected controllers")), results);
            } else if (seqUploadTargets == 0 && mediaOnlyUploads == 0) {
                prgs->finishSequence(seqIndex, FPPUploadProgressDialog::SequenceState::UpToDate, "", results);
            } else {
                prgs->finishSequence(seqIndex, FPPUploadProgressDialog::SequenceState::Uploaded, "", results);
            }
            ++seqIndex;
        }
        item = CheckListBox_Sequences->GetNextItem(item);
    }
    row = 0;


    std::string messages;
    std::vector<FPPUploadProgressDialog::ControllerResult> messageResults;
    std::vector<std::string> failedUploadsList;
    for (const auto& inst : instances) {
        std::string rowStr = std::to_string(row);
        if (inst->fppType == FPP_TYPE::FPP) {
            if (!cancelled && doUpload[row]) {
                std::string playlist = GetChoiceValue(PLAYLIST_COL + rowStr);
                if (playlist != "") {
                    cancelled |= inst->UploadPlaylist(playlist);
                }
                inst->Restart(true);
            }
        }
        if (!inst->messages.empty()) {
            messages += inst->ipAddress;
            if (inst->hostName != "" && inst->hostName != inst->ipAddress) {
                messages += "/";
                messages += inst->hostName;
            }
            messages += ":\n";
            for (auto &m : inst->messages) {
                messages += "    ";
                messages += m;
                messages += "\n";
            }
            FPPUploadProgressDialog::ControllerResult r;
            r.name = inst->hostName + " - " + inst->ipAddress;
            r.details.assign(inst->messages.begin(), inst->messages.end());
            messageResults.push_back(r);
        }
        if (!inst->faileduploads.empty()) {
            failedUploadsList.insert(failedUploadsList.end(), inst->faileduploads.begin(), inst->faileduploads.end());
		}
        row++;
    }
    if (!failedUploadsList.empty()) {
        auto* config = GetXLightsConfig();
        if (config != nullptr) {
            config->WriteStringList("FPPConnectFailedList", failedUploadsList);
            config->Flush();
        }
    };
    xLightsFrame* xlframe = _frame;
    // The results list is only worth keeping on screen when FPP Connect itself stays open.
    const bool stayOpen = KeepWinOpen->Get3StateValue() == wxCHK_CHECKED && !_closeRequestedDuringUpload;
    if (messages != "") {
        xlframe->SetStatusText("FPP Connect Upload had errors or warnings", 0);
        spdlog::warn("FPP Connect Upload had errors or warnings:\n" + messages);
        if (stayOpen) {
            prgs->finishStep(ToUTF8(_("Controller messages")),
                             ToUTF8(wxString::Format(wxPLURAL("%d controller reported problems", "%d controllers reported problems", (int)messageResults.size()), (int)messageResults.size())),
                             true, messageResults);
        } else {
            wxMessageBox(messages, "Problems Uploading", wxOK | wxCENTRE, this);
        }
        prgs->finish(prgs->isCancelled(), 2, stayOpen);
    } else {
        if (cancelled) {
            xlframe->SetStatusText("FPP Connect Upload Cancelled", 0);
            prgs->finish(prgs->isCancelled(), 1, stayOpen);
        } else {
            xlframe->SetStatusText("FPP Connect Upload Complete", 0);
            prgs->finish(false, 0, stayOpen);
        }
    };
}

bool FPPConnectDialog::GetCheckValue(const std::string &col) {
    wxWindow *w = FPPInstanceList->FindWindow(col);
    if (w) {
        wxCheckBox *cb = dynamic_cast<wxCheckBox*>(w);
        if (cb) {
            return cb->GetValue();
        }
    }
    return false;
}
int FPPConnectDialog::GetChoiceValueIndex(const std::string &col) {
    wxWindow *w = FPPInstanceList->FindWindow(col);
    if (w) {
        wxItemContainer *cb = dynamic_cast<wxItemContainer*>(w);
        if (cb) {
            return cb->GetSelection();
        }
    }
    return 0;
}

std::string FPPConnectDialog::GetChoiceValue(const std::string &col) {
    wxWindow *w = FPPInstanceList->FindWindow(col);
    if (w) {
        wxComboBox *comboBox = dynamic_cast<wxComboBox*>(w);
        if (comboBox) {
            return ToStdString(comboBox->GetValue());
        }

        wxItemContainer *cb = dynamic_cast<wxItemContainer*>(w);
        if (cb) {
            return ToStdString(cb->GetStringSelection());
        }
    }
    return "";
}

void FPPConnectDialog::SetChoiceValueIndex(const std::string &col, int i) {
    wxWindow *w = FPPInstanceList->FindWindow(ToWXString(col));
    if (w) {
        wxItemContainer *cb = dynamic_cast<wxItemContainer*>(w);
        if (cb && i >= 0 && i < (int)cb->GetCount()) {
            cb->SetSelection(i);
        }
    }
}
void FPPConnectDialog::SetCheckValue(const std::string &col, bool b) {
    wxWindow *w = FPPInstanceList->FindWindow(ToWXString(col));
    if (w) {
        wxCheckBox *cb = dynamic_cast<wxCheckBox*>(w);
        if (cb && cb->IsEnabled()) {
            cb->SetValue(b);
        }
    }

}

void FPPConnectDialog::SaveSettings(bool onlyInsts)
{
    auto* config = GetXLightsConfig();
    if (!onlyInsts) {
        std::vector<std::string> selected;
        wxTreeListItem item = CheckListBox_Sequences->GetFirstItem();
        while (item.IsOk()) {
            bool isChecked = CheckListBox_Sequences->GetCheckedState(item) == wxCHK_CHECKED;
            const auto* pathData = GetSequencePathData(CheckListBox_Sequences, item);
            if (isChecked || (pathData != nullptr && pathData->keepSelected)) {
                selected.push_back(GetSequencePath(CheckListBox_Sequences, item).utf8_string());
            }
            item = CheckListBox_Sequences->GetNextItem(item);
        }

        config->WriteStringList("FPPConnectSelectedSequences", selected);
        config->Write("FPPConnectFilterSelection", ChoiceFilter->GetSelection());
        config->Write("FPPConnectFolderSelection", ChoiceFolder->GetString(ChoiceFolder->GetSelection()));
        config->Write("FPPConnectLocationSort", locationSortCol);
    }

    int row = 0;
    for (const auto& inst : instances) {
        std::string rowStr = std::to_string(row);
        wxString keyPostfx = HostSettingKey(inst);
        bool bval;
        int lval;
        // only save the settings if they are different from defaults, or if previously changed and saved - this will help new users with auto setting up UPD & proxy
        if (GetCheckValue(CHECK_COL + rowStr) != false || config->Read("FPPConnectUpload_" + keyPostfx, &bval)) {
            config->Write("FPPConnectUpload_" + keyPostfx, GetCheckValue(CHECK_COL + rowStr));
        }
        if (GetCheckValue(MEDIA_COL + rowStr) != false || config->Read("FPPConnectUploadMedia_" + keyPostfx, &bval)) {
            config->Write("FPPConnectUploadMedia_" + keyPostfx, GetCheckValue(MEDIA_COL + rowStr));
        }
        if (inst->fppType == FPP_TYPE::FPP && inst->supportedForFPPConnect()) {
            if (GetChoiceValueIndex(FSEQ_COL + rowStr) != 2 || config->Read("FPPConnectUploadFSEQType_" + keyPostfx, &lval)) {
                config->Write("FPPConnectUploadFSEQType_" + keyPostfx, GetChoiceValueIndex(FSEQ_COL + rowStr));
            }
        } else if (inst->fppType == FPP_TYPE::FALCONV4V5) {
            if (GetChoiceValueIndex(FSEQ_COL + rowStr) != 2 || config->Read("FPPConnectUploadFSEQType_" + keyPostfx, &lval)) {
                config->Write("FPPConnectUploadFSEQType_" + keyPostfx, GetChoiceValueIndex(FSEQ_COL + rowStr));
            }
        }
        if (GetChoiceValueIndex(MODELS_COL + rowStr) != 0 || config->Read("FPPConnectUploadModels_" + keyPostfx, &lval)) {
            config->Write("FPPConnectUploadModels_" + keyPostfx, GetChoiceValueIndex(MODELS_COL + rowStr));
        }
        if (GetChoiceValueIndex(UDP_COL + rowStr) > 0 || config->Read("FPPConnectUploadUDPOut_" + keyPostfx, &lval)) {
            config->Write("FPPConnectUploadUDPOut_" + keyPostfx, GetChoiceValueIndex(UDP_COL + rowStr));
        }
        if (GetCheckValue(UPLOAD_CONTROLLER_COL + rowStr) != false || config->Read("FPPConnectUploadPixelOut_" + keyPostfx, &bval)) {
            config->Write("FPPConnectUploadPixelOut_" + keyPostfx, GetCheckValue(UPLOAD_CONTROLLER_COL + rowStr));
        }
        if (GetCheckValue(PROXY_COL + rowStr) != false || config->Read("FPPConnectUploadProxy_" + keyPostfx, &bval)) {
            config->Write("FPPConnectUploadProxy_" + keyPostfx, GetCheckValue(PROXY_COL + rowStr));
        }
        row++;
    }
    config->Flush();
}

wxString FPPConnectDialog::Fixitup(wxString val) {
    val.Replace(":", "_");
    val.Replace("/", "_");
    val.Replace("\\", "_");
    val.Replace(".", "_");
    return val;
}

wxString FPPConnectDialog::HostSettingKey(const FPP* inst) {
    return Fixitup(inst->uuid.empty() ? inst->ipAddress : inst->uuid);
}

void FPPConnectDialog::ApplySavedHostSettings()
{
    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        int row = 0;
        for (const auto& inst : instances) {
            std::string rowStr = std::to_string(row);
            const wxString key = HostSettingKey(inst);

            // Settings for a device with an ID are saved under the ID. Anything under its IP
            // was saved before it reported one, or belonged to whichever device last held
            // the address, so drop it rather than let it resurface.
            if (!inst->uuid.empty() && !inst->ipAddress.empty()) {
                const wxString ipKey = Fixitup(inst->ipAddress);
                for (const char* prefix : HOST_SETTING_PREFIXES) {
                    config->DeleteEntry(prefix + ipKey);
                }
            }

            bool bval = false;
            int lval = 0;
            if (config->Read("FPPConnectUpload_" + key, &bval)) {
                SetCheckValue(CHECK_COL + rowStr, bval);
                inst->upload = bval;
            }
            if ((inst->fppType == FPP_TYPE::FPP || inst->fppType == FPP_TYPE::FALCONV4V5) && config->Read("FPPConnectUploadFSEQType_" + key, &lval)) {
                SetChoiceValueIndex(FSEQ_COL + rowStr, lval);
            }
            if (config->Read("FPPConnectUploadMedia_" + key, &bval)) {
                SetCheckValue(MEDIA_COL + rowStr, bval);
            }
            if (config->Read("FPPConnectUploadModels_" + key, &lval)) {
                SetChoiceValueIndex(MODELS_COL + rowStr, lval);
            }
            if (config->Read("FPPConnectUploadUDPOut_" + key, &lval)) {
                SetChoiceValueIndex(UDP_COL + rowStr, lval);
            }
            if (config->Read("FPPConnectUploadPixelOut_" + key, &bval)) {
                SetCheckValue(UPLOAD_CONTROLLER_COL + rowStr, bval);
            }
            if (config->Read("FPPConnectUploadProxy_" + key, &bval)) {
                SetCheckValue(PROXY_COL + rowStr, bval);
            }
            row++;
        }
    }
}

bool FPPConnectDialog::RequestClose(int rc)
{
    if (_uploadInProgress) {
        // Ending this dialog here would EndDialog() it while the nested
        // Upload Progress dialog (parented to this one) is still running its
        // own modal loop. That teardown race can leave the main frame
        // permanently disabled with no visible dialog left to dismiss it.
        // Cancel the upload instead and finish closing once
        // OnButton_UploadClick's ShowModal() call unwinds.
        _closeRequestedDuringUpload = true;
        if (_uploadProgressDialog) {
            _uploadProgressDialog->RequestCancel();
        }
        return false;
    }
    EndDialog(rc);
    return true;
}

void FPPConnectDialog::OnClose(wxCloseEvent& event)
{
    if (!RequestClose(0) && event.CanVeto()) {
        event.Veto();
    }
}

void FPPConnectDialog::OnCancelButtonClick(wxCommandEvent& event)
{
    // The outer dialog's own Cancel button (wxID_CANCEL) has no explicit
    // handler by default, so wx's built-in wxDialogBase button handling
    // calls EndDialog(wxID_CANCEL) directly -- bypassing OnClose() and the
    // wxEVT_CLOSE_WINDOW event entirely, and with it the upload-in-progress
    // guard above. Route it through the same guarded path.
    RequestClose(wxID_CANCEL);
}

void FPPConnectDialog::SequenceListPopup(wxTreeListEvent& event)
{
    wxMenu mnu;
    mnu.Append(ID_POPUP_MNU_SELECT_ALL, "Select All");
    mnu.Append(ID_POPUP_MNU_DESELECT_ALL, "Clear Selections");
    mnu.Append(ID_POPUP_MNU_SELECT_HIGH, "Select Highlighted");
    mnu.Append(ID_POPUP_MNU_DESELECT_HIGH, "Deselect Highlighted");
    mnu.Append(ID_POPUP_MNU_SELECT_BATCH, "Select Batch Render");
    mnu.Append(ID_POPUP_MNU_SELECT_FAILED, "Select Failed Uploads");
    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&FPPConnectDialog::OnPopup, nullptr, this);
    PopupMenu(&mnu);
}

bool FPPConnectDialog::OnlyConfigured() const {
    return _targetIp.empty() && CheckBox_OnlyConfigured->GetValue();
}

std::set<std::string> FPPConnectDialog::ShowHosts() const {
    std::list<std::string> extra = xLightsFrame::GetForcedFPPAddresses();
    if (!_addingHost.empty()) {
        extra.push_back(_addingHost);
    }
    return FPP::GetShowHosts(_outputManager, extra);
}

bool FPPConnectDialog::AllowPasswordPrompt(const std::string& host) const {
    if (!OnlyConfigured()) {
        return true;
    }
    auto hosts = ShowHosts();
    if (FPP::IsShowHost(hosts, host)) {
        return true;
    }
    // The prompt can come by IP for a show host given by name that hasn't resolved yet
    for (const auto& h : hosts) {
        if (!ip_utils::IsIPValid(h) && case_insensitive_match(ip_utils::ResolveIP(h), host)) {
            return true;
        }
    }
    return false;
}

void FPPConnectDialog::ApplyConfiguredFilter() {
    instances.splice(instances.end(), _hiddenInstances);
    if (!OnlyConfigured()) {
        return;
    }
    auto hosts = ShowHosts();
    for (auto it = instances.begin(); it != instances.end();) {
        auto cur = it++;
        if (!FPP::IsShowHost(hosts, (*cur)->ipAddress, (*cur)->hostName)) {
            _hiddenInstances.splice(_hiddenInstances.end(), instances, cur);
        }
    }
}

void FPPConnectDialog::SortInstances() {
    if (locationSortCol == "name") {
        instances.sort(sortByName);
    } else {
        instances.sort([this](const FPP* a, const FPP* b) {
            std::vector<int> aComponents = SplitIP(a->ipAddress);
            std::vector<int> bComponents = SplitIP(b->ipAddress);
            for (size_t i = 0; i < aComponents.size() && i < bComponents.size(); ++i) {
                if (aComponents[i] != bComponents[i])
                    return aComponents[i] < bComponents[i];
            }
            return aComponents.size() < bComponents.size();
        });
    }
}

void FPPConnectDialog::OnCheckBox_OnlyConfiguredClick(wxCommandEvent& event) {
    auto* config = GetXLightsConfig();
    config->Write("FPPConnectOnlyConfigured", CheckBox_OnlyConfigured->GetValue());
    config->Flush();

    SaveSettings(true);
    ApplyConfiguredFilter();
    SortInstances();
    PopulateFPPInstanceList();

    // An FPP whose password prompt was skipped while the box was ticked never made it into the list
    if (!CheckBox_OnlyConfigured->GetValue() && !_authFilter->TakeRefusedHosts().empty()) {
        Rediscover();
    }
}

void FPPConnectDialog::OnFPPReDiscoverClick(wxCommandEvent& event) {
    Rediscover();
}

void FPPConnectDialog::Rediscover() {
    instances.splice(instances.end(), _hiddenInstances);
    size_t curSize = instances.size();

    wxProgressDialog prgs("Discovering FPP Instances",
                          "Discovering FPP Instances", 100, this);
    prgs.Pulse("Discovering FPP Instances");
    prgs.Show();
    std::list<FPP*> newInstances = _frame->DiscoverFPPInstances(_authFilter.get(), _targetIp);

    for (FPP* fpp : newInstances) {
        bool found = false;

        for (auto f : instances) {
            if (f->ipAddress == fpp->ipAddress) {
                found = true;
            }
        }

        if (!found) {
            prgs.Pulse("Gathering configuration for " + fpp->hostName + " - " + fpp->ipAddress);
            fpp->AuthenticateAndUpdateVersions();
            fpp->probePixelControllerType();
            instances.push_back(fpp);
        } else {
            delete fpp;
        }
    }
    bool added = curSize < instances.size();
    ApplyConfiguredFilter();
    if (added) {
        SortInstances();
        PopulateFPPInstanceList();
    }
    prgs.Hide();
}

void FPPConnectDialog::OnAddFPPButtonClick(wxCommandEvent& event)
{
    wxTextEntryDialog dlg(this, "Find FPP Instance", "Enter IP address or hostname for FPP Instance");
    if (dlg.ShowModal() == wxID_OK) {
        if (!ip_utils::IsIPValidOrHostname(ToStdString(dlg.GetValue()))) {
            DisplayError(wxString::Format("'%s' is not a valid IP address or host name.", dlg.GetValue()), this);
            return;
        }
        std::string ipAd = ToStdString(dlg.GetValue());
        // MapToFPPInstances only checks `instances` for duplicates, so put the hidden ones back first
        instances.splice(instances.end(), _hiddenInstances);
        size_t curSize = instances.size();
        _addingHost = ipAd;

        wxProgressDialog prgs("Gathering configuration for " + ipAd,
                              "Gathering configuration for " + ipAd, 100, this);
        prgs.Pulse("Gathering configuration for " + ipAd);
        prgs.Show();

        std::list<std::string> add;
        add.push_back(ipAd);

        Discovery discovery(_outputManager, _authFilter.get());
        FPP::PrepareDiscovery(discovery, add, false);
        FPP::PrepareControllerTypeProbes(discovery, add);
        discovery.Discover();
        FPP::MapToFPPInstances(discovery, instances, _outputManager);

        bool added = curSize < instances.size();
        if (added) {
            size_t cur = 0;
            for (const auto &fpp : instances) {
                if (cur >= curSize) {
                    fpp->_authDelegate = _authFilter.get();
                    prgs.Pulse("Gathering configuration for " + fpp->hostName + " - " + fpp->ipAddress);
                    fpp->AuthenticateAndUpdateVersions();
                    fpp->probePixelControllerType();
                }
                cur++;
            }

            //it worked, we found some new instances, record this
            auto* config = GetXLightsConfig();
            wxString ip;
            config->Read("FPPConnectForcedIPs", &ip);
            if (!ip.Contains(dlg.GetValue())) {
                if (ip != "") {
                    ip += "|";
                }
                ip += dlg.GetValue();
                config->Write("FPPConnectForcedIPs", ip);
                config->Flush();
            }
        }
        _addingHost.clear();
        ApplyConfiguredFilter();
        if (added) {
            SortInstances();
            PopulateFPPInstanceList();
        }

        prgs.Hide();
        if (!added) {
            DisplayError(wxString::Format("No new FPP was found at '%s'. Check the address and that the FPP is switched on.", dlg.GetValue()), this);
        }
    }
}

void FPPConnectDialog::OnChoiceFolderSelect(wxCommandEvent& event)
{
    LoadSequences();
}

void FPPConnectDialog::OnChoiceFilterSelect(wxCommandEvent& event)
{
    LoadSequences();
}

void FPPConnectDialog::GetFolderList(const wxString& folder)
{
    ChoiceFolder->Append("--Show Folder--");
    wxArrayString subfolders;
    wxDir dir(folder);
    if (!dir.IsOpened())
    {
        return;
    }
    wxString strFile;

    if (dir.GetFirst(&strFile, "*", wxDIR_HIDDEN | wxDIR_DIRS))
        subfolders.Add(strFile);

    while (dir.GetNext(&strFile))
    {
        subfolders.Add(strFile);
    }
    subfolders.Sort();
    for (const auto& subfolder: subfolders)
    {
        if(subfolder.StartsWith("Backup"))
            continue;
        if (subfolder.StartsWith("."))
            continue;
        ChoiceFolder->Append(subfolder);
    }
}

wxString FPPConnectDialog::SequenceDisplayName(const wxString& filePath) const
{
    xLightsFrame* frame = static_cast<xLightsFrame*>(GetParent());
    const wxString bases[2] = { xLightsFrame::CurrentDir, ToWXString(frame->GetFseqDirectory()) };
    for (wxString base : bases) {
        if (base.empty()) {
            continue;
        }
        if (!base.EndsWith("\\") && !base.EndsWith("/")) {
            base += wxFileName::GetPathSeparator();
        }
#ifdef __WXMSW__
        const bool underBase = filePath.Lower().StartsWith(base.Lower());
#else
        const bool underBase = filePath.StartsWith(base);
#endif
        if (underBase) {
            wxString rel = filePath.Mid(base.length());
            rel.Replace("\\", "/");
            return rel;
        }
    }
    return wxFileName(filePath).GetFullName();
}

void FPPConnectDialog::DisplayDateModified(const wxString& filePath, wxTreeListItem &item) const
{
    if (!FileUtils::FileExistsNoDownload(ToUTF8(filePath))) {
        return;
    }
    try {
        time_t mtime = wxFileModificationTime(filePath);
        wxDateTime last_modified_time(mtime);
        // A corrupted/out-of-range mtime (seen with some cloud-synced or
        // cross-filesystem-copied files) leaves wxDateTime invalid; formatting
        // it anyway is what was throwing/asserting for just this one file
        // while every other file in the folder scanned fine.
        if (!last_modified_time.IsValid()) {
            spdlog::warn("DisplayDateModified: implausible modification time ({}) for file: {}", (long long)mtime, ToUTF8(filePath));
            return;
        }
        CheckListBox_Sequences->SetItemText(item, 1, last_modified_time.Format(wxT("%Y-%m-%d %H:%M:%S")) + "  ");
    } catch (const std::exception& e) {
        spdlog::warn("DisplayDateModified: exception formatting modification time for file: {} ({})", ToUTF8(filePath), e.what());
    } catch (...) {
        spdlog::warn("DisplayDateModified: unknown (non-std) exception formatting modification time for file: {}", ToUTF8(filePath));
    }
}

std::tuple<int, FSEQFile::CompressionType, bool> FPPConnectDialog::DecodeFSEQVersionAndCompression(const std::string& selection) const {
    if (::Lower(selection).starts_with("v1")) {
        return { 1, FSEQFile::CompressionType::none, false };
    }    
    const int ver { 2 };
    bool sparse{ ::Contains(::Lower(selection), "sparse") };
    FSEQFile::CompressionType cType{ FSEQFile::CompressionType::none };
    if (::Contains(::Lower(selection), "zlib")) {
        cType = FSEQFile::CompressionType::zlib;
    }
    if (::Contains(::Lower(selection), "zstd")) {
        cType = FSEQFile::CompressionType::zstd;
    }
    return { ver, cType, sparse };
}
