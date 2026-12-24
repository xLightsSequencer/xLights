/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MultiControllerUploadDialog.h"

#include <wx/display.h>
#include <wx/intl.h>
#include <wx/string.h>
#include <wx/listbase.h>
#include <wx/bitmap.h>
#include <wx/bmpbndl.h>
#include <wx/colour.h>
#include <wx/gdicmn.h>
#include <wx/dcmemory.h>
#include <wx/pen.h>

#include <algorithm>

#include "xLightsMain.h"
#include "settings/XLightsConfigAdapter.h"
#include "controllers/ControllerCaps.h"
#include "outputs/ControllerEthernet.h"

#include "utils/ip_utils.h"
#include "shared/utils/wxUtilities.h"

namespace {

wxBitmap CreateUploadResultBitmap(const wxColour& color, bool checkmark, bool cross, int size)
{
    wxBitmap bmp = ControllerTree::CreateLedBitmap(color, size);
    wxMemoryDC dc(bmp);
    dc.SetPen(wxPen(*wxWHITE, std::max(1, size / 8)));
    if (checkmark) {
        dc.DrawLine(size * 26 / 100, size * 52 / 100, size * 42 / 100, size * 70 / 100);
        dc.DrawLine(size * 42 / 100, size * 70 / 100, size * 76 / 100, size * 28 / 100);
    } else if (cross) {
        dc.DrawLine(size * 28 / 100, size * 28 / 100, size * 72 / 100, size * 72 / 100);
        dc.DrawLine(size * 72 / 100, size * 28 / 100, size * 28 / 100, size * 72 / 100);
    }
    dc.SelectObject(wxNullBitmap);
    return bmp;
}

wxBitmapBundle CreateUploadResultBitmapBundle(const wxColour& color, bool checkmark, bool cross, int size)
{
    wxVector<wxBitmap> bitmaps;
    for (int scale = 1; scale <= 3; ++scale) {
        bitmaps.push_back(CreateUploadResultBitmap(color, checkmark, cross, size * scale));
    }
    return wxBitmapBundle::FromBitmaps(bitmaps);
}

} // namespace

const long MultiControllerUploadDialog::ID_MCU_SELECTALL = wxNewId();
const long MultiControllerUploadDialog::ID_MCU_SELECTNONE = wxNewId();
const long MultiControllerUploadDialog::ID_MCU_SELECTACTIVE = wxNewId();
const long MultiControllerUploadDialog::ID_MCU_DESELECTINACTIVE = wxNewId();
const long MultiControllerUploadDialog::ID_MCU_SELECTAUTO = wxNewId();
const long MultiControllerUploadDialog::ID_MCU_CHECKSELECTED = wxNewId();
const long MultiControllerUploadDialog::ID_MCU_UNCHECKSELECTED = wxNewId();
const long MultiControllerUploadDialog::ID_MCU_INVERTSELECTION = wxNewId();

MultiControllerUploadDialog::MultiControllerUploadDialog(wxWindow* parent, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    wxDialog(parent, id, _("Upload to Controllers"), pos, size, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    _frame = (xLightsFrame*)parent;

    StaticText1 = new wxStaticText(this, wxID_ANY, wxEmptyString);
    _selectAllCB = new wxCheckBox(this, wxID_ANY, _("Select all"), wxDefaultPosition, wxDefaultSize, wxCHK_3STATE);
    _selectAllCB->SetToolTip(_("Select / clear all controllers shown in the list"));
    auto* filterLabel = new wxStaticText(this, wxID_ANY, _("Filter"));
    _filterCtrl = new wxSearchCtrl(this, wxID_ANY);
    _filterCtrl->ShowCancelButton(true);
    _filterCtrl->SetDescriptiveText(_("name, IP or description"));
    ListCtrl_Controllers = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_NO_HEADER);
    ListCtrl_Controllers->SetMinSize(FromDIP(wxSize(400, 140)));
    TextCtrl_Log = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
    TextCtrl_Log->SetMinSize(FromDIP(wxSize(400, 100)));
    _selectButton = new wxButton(this, wxID_ANY, _("Select..."));
    _selectButton->SetToolTip(_("Select controllers by what they have in common"));
    Button_Upload = new wxButton(this, wxID_ANY, _("Upload"));
    Button_Cancel = new wxButton(this, wxID_CLOSE, _("Close"));

    auto* headerRow = new wxBoxSizer(wxHORIZONTAL);
    headerRow->Add(_selectAllCB, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));
    headerRow->Add(filterLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    headerRow->Add(_filterCtrl, 1, wxALIGN_CENTER_VERTICAL);

    auto* stdButtons = new wxStdDialogButtonSizer();
    stdButtons->SetAffirmativeButton(Button_Upload);
    stdButtons->SetCancelButton(Button_Cancel);
    stdButtons->Realize();
    auto* buttonRow = new wxBoxSizer(wxHORIZONTAL);
    buttonRow->Add(_selectButton, 0, wxALIGN_CENTER_VERTICAL);
    buttonRow->AddStretchSpacer();
    buttonRow->Add(stdButtons, 0, wxALIGN_CENTER_VERTICAL);

    auto* topSizer = new wxBoxSizer(wxVERTICAL);
    topSizer->Add(StaticText1, 0, wxALL | wxEXPAND, FromDIP(10));
    topSizer->Add(headerRow, 0, wxLEFT | wxRIGHT | wxBOTTOM | wxEXPAND, FromDIP(10));
    topSizer->Add(ListCtrl_Controllers, 3, wxLEFT | wxRIGHT | wxEXPAND, FromDIP(10));
    topSizer->Add(TextCtrl_Log, 2, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, FromDIP(10));
    topSizer->Add(buttonRow, 0, wxALL | wxEXPAND, FromDIP(10));
    SetSizer(topSizer);
    Button_Upload->SetDefault();
    SetEscapeId(wxID_CLOSE); // also what the close box presses

    ListCtrl_Controllers->Bind(wxEVT_LIST_ITEM_CHECKED, &MultiControllerUploadDialog::OnListCtrl_ControllersItemChecked, this);
    ListCtrl_Controllers->Bind(wxEVT_LIST_ITEM_UNCHECKED, &MultiControllerUploadDialog::OnListCtrl_ControllersItemChecked, this);
    ListCtrl_Controllers->Bind(wxEVT_CONTEXT_MENU, [this](wxContextMenuEvent&) { ShowSelectMenu(); });
    _selectButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ShowSelectMenu(_selectButton->GetPosition() + wxPoint(0, _selectButton->GetSize().y)); });
    Button_Upload->Bind(wxEVT_BUTTON, &MultiControllerUploadDialog::OnButton_UploadClick, this);
    Button_Cancel->Bind(wxEVT_BUTTON, &MultiControllerUploadDialog::OnButton_CancelClick, this);

    _selectAllCB->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
        const bool check = _selectAllCB->Get3StateValue() != wxCHK_UNCHECKED;
        for (long i = 0; i < ListCtrl_Controllers->GetItemCount(); i++) {
            CheckRow(i, check);
        }
        ValidateWindow();
    });
    _filterTimer.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { RebuildList(); }, _filterTimer.GetId());
    _filterCtrl->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { _filterTimer.StartOnce(200); });
    // On macOS, Enter in the search box would otherwise press the default button and start the upload.
    _filterCtrl->Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
        if (event.GetKeyCode() != WXK_RETURN && event.GetKeyCode() != WXK_NUMPAD_ENTER) {
            event.Skip();
            return;
        }
        _filterTimer.Stop();
        RebuildList();
    });
    _filterCtrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, [this](wxCommandEvent&) {
        _filterCtrl->ChangeValue(wxEmptyString);
        _filterTimer.Stop();
        RebuildList();
    });

    const int RESULT_COLUMN_WIDTH = FromDIP(26);
    ListCtrl_Controllers->EnableCheckBoxes(true);
    ListCtrl_Controllers->AppendColumn("");
    ListCtrl_Controllers->AppendColumn("");
    ListCtrl_Controllers->SetColumnWidth(1, RESULT_COLUMN_WIDTH);
    auto stretchNameColumn = [this, RESULT_COLUMN_WIDTH]() {
        if (ListCtrl_Controllers == nullptr) return;
        int w = ListCtrl_Controllers->GetClientSize().GetWidth() - RESULT_COLUMN_WIDTH;
        if (w > FromDIP(100)) {
            ListCtrl_Controllers->SetColumnWidth(0, w);
        }
    };
    
    ListCtrl_Controllers->Bind(wxEVT_SIZE, [stretchNameColumn](wxSizeEvent& evt) {
        evt.Skip();
        stretchNameColumn();
    });

    wxVector<wxBitmapBundle> images;
    _pingIcons = ControllerTree::AppendControllerLedIcons(images);
    _resultIconProcessing = (int)images.size();
    images.push_back(ControllerTree::CreateLedBitmapBundle(wxColour(230, 160, 20), 16));
    _resultIconSuccess = (int)images.size();
    images.push_back(CreateUploadResultBitmapBundle(wxColour(40, 180, 40), true, false, 16));
    _resultIconFailure = (int)images.size();
    images.push_back(CreateUploadResultBitmapBundle(wxColour(210, 40, 40), false, true, 16));
    ListCtrl_Controllers->SetSmallImages(images);

    auto controllers = _frame->GetOutputManager()->GetControllers();
    for (const auto& it : controllers)
    {
        auto eth = it;
        if (eth != nullptr && eth->SupportsUpload() && eth->GetResolvedIP() != "MULTICAST") {
            auto caps = ControllerCaps::GetControllerConfig(eth->GetVendor(), eth->GetModel(), eth->GetVariant());
            if (caps && caps->SupportsUpload()) {
                _controllers.push_back(eth);

                // GetControllerFPPProxy() returns the raw, unresolved proxy string. Using
                // GetFPPProxy() here instead triggers a synchronous DNS lookup per controller
                // (uncached on failure, ~5s timeout each) just to build a display label.
                auto fppProxy = eth->GetControllerFPPProxy();
                wxString label = eth->GetIP();
                if (!fppProxy.empty()) {
                    label += " (via FPP " + fppProxy + ")";
                }
                if (!eth->GetDescription().empty()) {
                    label += " " + eth->GetDescription();
                }
                label += " " + eth->GetName();
                _labels.push_back(label);
            }
        }
    }
    _checked.assign(_controllers.size(), false);
    _resultIcons.assign(_controllers.size(), -1);

    LoadChecked();
    RebuildList();
    _pingRefreshTimer.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent& WXUNUSED(evt)) { RefreshPingIcons(); }, _pingRefreshTimer.GetId());
    _pingRefreshTimer.Start(1000);

    // The smallest size has room for the log, which stays hidden until there is something in it.
    GetSizer()->SetSizeHints(this);
    TextCtrl_Log->Hide();

    wxPoint loc(-1, -1);
    wxSize sz;
    LoadWindowPosition("xLightsMultiControllerUploadPos", sz, loc);
    if (loc.x != -1) {
        SetPosition(loc);
        SetSize(sz);
    } else {
        wxSize initial = FromDIP(wxSize(640, 520));
        initial.DecTo(wxDisplay(this).GetClientArea().GetSize());
        SetSize(initial);
        CentreOnParent();
    }
    Layout();
    ValidateWindow();
    ListCtrl_Controllers->SetFocus();
}

MultiControllerUploadDialog::~MultiControllerUploadDialog()
{
    _pingRefreshTimer.Stop();
    _filterTimer.Stop();
    SaveWindowPosition("xLightsMultiControllerUploadPos", this);
}

bool MultiControllerUploadDialog::MatchesFilter(size_t idx, const wxArrayString& tokens) const
{
    if (tokens.empty()) {
        return true;
    }
    const wxString label = _labels[idx].Lower();
    for (const auto& token : tokens) {
        if (!token.empty() && !label.Contains(token)) {
            return false;
        }
    }
    return true;
}

// Checked controllers stay listed whatever the filter, so nothing hidden gets uploaded.
void MultiControllerUploadDialog::RebuildList()
{
    _rebuilding = true;
    ListCtrl_Controllers->Freeze();
    ListCtrl_Controllers->DeleteAllItems();
    _rows.clear();
    const wxString filter = _filterCtrl->GetValue().Lower().Trim().Trim(false);
    const wxArrayString tokens = filter.empty() ? wxArrayString() : wxSplit(filter, ' ');
    for (size_t i = 0; i < _controllers.size(); i++) {
        if (!_checked[i] && !MatchesFilter(i, tokens)) {
            continue;
        }
        long row = ListCtrl_Controllers->InsertItem(ListCtrl_Controllers->GetItemCount(), _labels[i]);
        ListCtrl_Controllers->SetItemColumnImage(row, 0, -1);
        ListCtrl_Controllers->SetItemColumnImage(row, 1, _resultIcons[i]);
        ListCtrl_Controllers->CheckItem(row, _checked[i]);
        _rows.push_back((int)i);
    }
    ListCtrl_Controllers->Thaw();
    _rebuilding = false;
    if (_controllers.empty()) {
        StaticText1->SetLabel(_("There is no controller to upload to. Set the vendor and model of your controllers on the Controllers tab first."));
        StaticText1->Wrap(FromDIP(420));
    } else {
        StaticText1->SetLabel(_("Select all the controllers you want to upload to."));
    }
    RefreshPingIcons();
    ValidateWindow();
}

void MultiControllerUploadDialog::CheckRow(long row, bool checked)
{
    if (row < 0 || row >= (long)_rows.size()) {
        return;
    }
    // CheckItem fires EVT_LIST_ITEM_CHECKED on MSW; keep the handler from spreading it to the selection.
    const bool wasRebuilding = _rebuilding;
    _rebuilding = true;
    _checked[_rows[row]] = checked;
    ListCtrl_Controllers->CheckItem(row, checked);
    _rebuilding = wasRebuilding;
}

long MultiControllerUploadDialog::RowForController(int idx) const
{
    auto it = std::find(_rows.begin(), _rows.end(), idx);
    return it == _rows.end() ? -1 : (long)(it - _rows.begin());
}

void MultiControllerUploadDialog::UpdateSelectAll()
{
    size_t checkedRows = 0;
    for (int idx : _rows) {
        if (_checked[idx]) {
            ++checkedRows;
        }
    }
    _selectAllCB->Enable(!_rows.empty());
    if (checkedRows == 0) {
        _selectAllCB->Set3StateValue(wxCHK_UNCHECKED);
    } else if (checkedRows == _rows.size()) {
        _selectAllCB->Set3StateValue(wxCHK_CHECKED);
    } else {
        _selectAllCB->Set3StateValue(wxCHK_UNDETERMINED);
    }
}

void MultiControllerUploadDialog::RefreshPingIcons()
{
    for (size_t row = 0; row < _rows.size(); row++) {
        int idx = _pingIcons.idxGray;
        switch (ControllerTree::ClassifyControllerPing(_controllers[_rows[row]])) {
        case ControllerTree::ControllerPingBucket::Green: idx = _pingIcons.idxGreen; break;
        case ControllerTree::ControllerPingBucket::Red: idx = _pingIcons.idxRed; break;
        default: break;
        }
        ListCtrl_Controllers->SetItemColumnImage((long)row, 0, idx);
    }
}

void MultiControllerUploadDialog::OnButton_UploadClick(wxCommandEvent& event)
{
    SaveChecked(); // the window can be closed while the upload runs
    SetCursor(wxCURSOR_WAIT);

    ListCtrl_Controllers->Disable();
    Button_Upload->Disable();
    Button_Cancel->Disable();
    _filterCtrl->Disable();
    _selectAllCB->Disable();
    _selectButton->Disable();
    const wxString instruction = StaticText1->GetLabel();
    StaticText1->SetLabel(_("Uploading. Hold Escape to stop after the current controller."));
    ShowLog();

    // ensure all start channels etc are up to date
    _frame->RecalcModels();

    const std::vector<int> ch = GetCheckedControllers();

    for (size_t i = 0; i < ch.size() && wxGetKeyState(WXK_ESCAPE) == false; i++) {
        const int idx = ch[i];
        const long row = RowForController(idx);
        auto c = _controllers[idx];
        wxString message;

        _resultIcons[idx] = _resultIconProcessing;
        if (row >= 0) {
            ListCtrl_Controllers->SetItemColumnImage(row, 1, _resultIconProcessing);
            ListCtrl_Controllers->Refresh();
            ListCtrl_Controllers->Update();
        }

        TextCtrl_Log->AppendText("Uploading to controller '" + c->GetName() + "' [" + c->GetIP() + "] " + c->GetVMV() + "\n");
        _frame->UploadInputToController(c, message);
        TextCtrl_Log->AppendText(message);
        TextCtrl_Log->AppendText("\n");
        bool outputOk = _frame->UploadOutputToController(c, message);
        TextCtrl_Log->AppendText(message);
        TextCtrl_Log->AppendText("\n");
        TextCtrl_Log->AppendText("    Done.");
	TextCtrl_Log->AppendText("\n");

        _resultIcons[idx] = outputOk ? _resultIconSuccess : _resultIconFailure;
        if (row >= 0) {
            ListCtrl_Controllers->SetItemColumnImage(row, 1, _resultIcons[idx]);
        }
    }

    // The Escape that stopped the upload must not go on to close the window.
    while (wxGetKeyState(WXK_ESCAPE)) {
        wxMilliSleep(20);
    }
    wxSafeYield(this);

    StaticText1->SetLabel(instruction);
    ListCtrl_Controllers->Enable();
    Button_Upload->Enable();
    Button_Cancel->Enable();
    _filterCtrl->Enable();
    _selectButton->Enable();
    UpdateSelectAll();
    Button_Cancel->SetFocus();
    SetCursor(wxCURSOR_ARROW);
}

void MultiControllerUploadDialog::OnButton_CancelClick(wxCommandEvent& event)
{
    SaveChecked();
    EndDialog(wxID_CLOSE);
}

void MultiControllerUploadDialog::OnListCtrl_ControllersItemChecked(wxListEvent& event)
{
    if (_rebuilding) {
        return;
    }
    const long row = event.GetIndex();
    if (row >= 0 && row < (long)_rows.size()) {
        const bool checked = ListCtrl_Controllers->IsItemChecked(row);
        _checked[_rows[row]] = checked;
        // Ticking one row of a multi-row selection applies to the whole selection.
        if (ListCtrl_Controllers->GetItemState(row, wxLIST_STATE_SELECTED) != 0 && ListCtrl_Controllers->GetSelectedItemCount() > 1) {
            _rebuilding = true;
            for (long i = ListCtrl_Controllers->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); i != -1;
                 i = ListCtrl_Controllers->GetNextItem(i, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) {
                CheckRow(i, checked);
            }
            _rebuilding = false;
        }
    }
    ValidateWindow();
}

std::vector<int> MultiControllerUploadDialog::GetCheckedControllers() const
{
    std::vector<int> result;
    for (size_t i = 0; i < _checked.size(); i++) {
        if (_checked[i]) {
            result.push_back((int)i);
        }
    }
    return result;
}

void MultiControllerUploadDialog::ValidateWindow()
{
    Button_Upload->Enable(!GetCheckedControllers().empty());
    UpdateSelectAll();
}

void MultiControllerUploadDialog::ShowLog()
{
    if (!TextCtrl_Log->IsShown()) {
        TextCtrl_Log->Show();
        Layout();
    }
    Update();
}

void MultiControllerUploadDialog::ShowSelectMenu(const wxPoint& pos)
{
    wxMenu mnu;
    if (ListCtrl_Controllers->GetSelectedItemCount() > 0) {
        mnu.Append(ID_MCU_CHECKSELECTED, _("Check Selected"));
        mnu.Append(ID_MCU_UNCHECKSELECTED, _("Uncheck Selected"));
        mnu.AppendSeparator();
    }
    mnu.Append(ID_MCU_SELECTALL, "Select All");
    mnu.Append(ID_MCU_SELECTNONE, "Select None");
    mnu.Append(ID_MCU_INVERTSELECTION, _("Invert Selection"));
    mnu.Append(ID_MCU_SELECTACTIVE, "Select Active");
    mnu.Append(ID_MCU_SELECTAUTO, "Select Auto Config");
    mnu.Append(ID_MCU_DESELECTINACTIVE, "Deselect Inactive");

    std::vector<std::string> proxies;
    for (auto* c : _controllers) {
        // Raw, unresolved proxy string - avoids a synchronous DNS lookup per
        // controller (uncached on failure, ~5s timeout) just to build this menu.
        auto controllerproxy = c->GetControllerFPPProxy();
        if (!controllerproxy.empty()) {
            if (std::find(proxies.begin(), proxies.end(), controllerproxy) == proxies.end()) {
                proxies.push_back(controllerproxy);
            }
        }
    }
    if (!proxies.empty()) {
        std::sort(proxies.begin(), proxies.end());
        wxMenu* srMenu = new wxMenu();
        for (auto p : proxies) {
            srMenu->Append(wxNewId(), wxString(p));
        }
        srMenu->Connect(wxEVT_MENU, (wxObjectEventFunction)&MultiControllerUploadDialog::OnProxyPopup, nullptr, this);
        mnu.AppendSubMenu(srMenu, "Select with Proxy");
    }

    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&MultiControllerUploadDialog::OnPopup, nullptr, this);
    PopupMenu(&mnu, pos);
}

void MultiControllerUploadDialog::OnPopup(wxCommandEvent& event)
{
    if (event.GetId() == ID_MCU_CHECKSELECTED || event.GetId() == ID_MCU_UNCHECKSELECTED) {
        const bool check = event.GetId() == ID_MCU_CHECKSELECTED;
        for (long i = ListCtrl_Controllers->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED); i != -1;
             i = ListCtrl_Controllers->GetNextItem(i, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED)) {
            CheckRow(i, check);
        }
        ValidateWindow();
    } else if (event.GetId() == ID_MCU_SELECTALL) {
        for (long i = 0; i < ListCtrl_Controllers->GetItemCount(); i++) {
            CheckRow(i, true);
        }
        ValidateWindow();
    } else if (event.GetId() == ID_MCU_INVERTSELECTION) {
        for (long i = 0; i < ListCtrl_Controllers->GetItemCount(); i++) {
            CheckRow(i, !_checked[_rows[i]]);
        }
        ValidateWindow();
    } else if (event.GetId() == ID_MCU_SELECTNONE) {
        for (long i = 0; i < ListCtrl_Controllers->GetItemCount(); i++) {
            CheckRow(i, false);
        }
        ValidateWindow();
    } else if (event.GetId() == ID_MCU_SELECTACTIVE) {
        for (long i = 0; i < ListCtrl_Controllers->GetItemCount(); i++) {
            if (_controllers[_rows[i]]->IsActive()) {
                CheckRow(i, true);
            }

        }
        ValidateWindow();
    } else if (event.GetId() == ID_MCU_DESELECTINACTIVE) {
        for (long i = 0; i < ListCtrl_Controllers->GetItemCount(); i++) {
            if (!_controllers[_rows[i]]->IsActive()) {
                CheckRow(i, false);
            }
        }
        ValidateWindow();
    } else if (event.GetId() == ID_MCU_SELECTAUTO) {
        for (long i = 0; i < ListCtrl_Controllers->GetItemCount(); i++) {
            if (_controllers[_rows[i]]->IsAutoLayout()) {
                CheckRow(i, true);
            }
        }
        ValidateWindow();
    }
}

void MultiControllerUploadDialog::OnProxyPopup(wxCommandEvent& event)
{
    auto id = event.GetId();
    wxString label = ((wxMenu*)event.GetEventObject())->GetLabelText(id);
    for (long i = 0; i < ListCtrl_Controllers->GetItemCount(); i++) {
        if (!_controllers[_rows[i]] || _controllers[_rows[i]]->GetControllerFPPProxy().empty()) {
            continue;
        }
        if (label.compare(_controllers[_rows[i]]->GetControllerFPPProxy()) == 0) {
            CheckRow(i, true);
        }
    }
    ValidateWindow();
}

void MultiControllerUploadDialog::SaveChecked()
{
    std::vector<std::string> selected_controllers;
    for (int idx : GetCheckedControllers()) {
        selected_controllers.push_back(_controllers[idx]->GetIP());
    }

    auto* config = GetXLightsConfig();
    config->Write("MultiControllerUploadSelection", wxString(Join(selected_controllers, ",")));
    config->Flush();
}

void MultiControllerUploadDialog::LoadChecked()
{
    auto* config = GetXLightsConfig();

    if (config != nullptr) {
        wxString controllerSelect = "";

        config->Read("MultiControllerUploadSelection", &controllerSelect);
        std::vector<std::string> selected_controllers = Split(controllerSelect, ',');
        for (size_t i = 0; i < _controllers.size(); i++) {
            if (std::find(selected_controllers.begin(), selected_controllers.end(), _controllers[i]->GetIP()) != selected_controllers.end()) {
                _checked[i] = true;
            }
        }
    }
}
