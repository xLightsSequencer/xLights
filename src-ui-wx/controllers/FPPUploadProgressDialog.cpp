#include "FPPUploadProgressDialog.h"

#include <wx/clipbrd.h>
#include <wx/gauge.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/settings.h>
#include <wx/splitter.h>
#include <wx/textctrl.h>
#include <wx/treectrl.h>

#include "settings/XLightsConfigAdapter.h"
#include "shared/utils/wxUtilities.h"

#include <algorithm>

//(*InternalHeaders(FPPUploadProgressDialog)
#include <wx/intl.h>
#include <wx/string.h>
//*)

//(*IdInit(FPPUploadProgressDialog)
const long FPPUploadProgressDialog::ID_STATICTEXT1 = wxNewId();
const long FPPUploadProgressDialog::ID_SCROLLEDWINDOW1 = wxNewId();
const long FPPUploadProgressDialog::ID_BUTTON1 = wxNewId();
//*)

BEGIN_EVENT_TABLE(FPPUploadProgressDialog,wxDialog)
    //(*EventTable(FPPUploadProgressDialog)
    //*)
END_EVENT_TABLE()

FPPUploadProgressDialog::FPPUploadProgressDialog(wxWindow* parent,wxWindowID id)
{
    //(*Initialize(FPPUploadProgressDialog)
    wxFlexGridSizer* FlexGridSizer1;
    wxFlexGridSizer* FlexGridSizer2;

    Create(parent, id, _("Upload Progress"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER, _T("id"));
    SetMinSize(wxSize(400,-1));
    FlexGridSizer1 = new wxFlexGridSizer(3, 1, 0, 0);
    FlexGridSizer1->AddGrowableCol(0);
    FlexGridSizer1->AddGrowableRow(1);
    ActionLabel = new wxStaticText(this, ID_STATICTEXT1, _("Action"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
    FlexGridSizer1->Add(ActionLabel, 1, wxALL|wxEXPAND, 5);
    scrolledWindow = new wxScrolledWindow(this, ID_SCROLLEDWINDOW1, wxDefaultPosition, wxDefaultSize, wxVSCROLL, _T("ID_SCROLLEDWINDOW1"));
    scrolledWindow->SetMinSize(wxDLG_UNIT(this,wxSize(400,0)));
    scrolledWindowSizer = new wxFlexGridSizer(0, 2, 0, 0);
    scrolledWindowSizer->AddGrowableCol(1);
    scrolledWindow->SetSizer(scrolledWindowSizer);
    FlexGridSizer1->Add(scrolledWindow, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer2 = new wxFlexGridSizer(0, 3, 0, 0);
    CancelButton = new wxButton(this, ID_BUTTON1, _("Cancel"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON1"));
    FlexGridSizer2->Add(CancelButton, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer1->Add(FlexGridSizer2, 1, wxALL|wxEXPAND, 5);
    SetSizer(FlexGridSizer1);
    Fit();

    Connect(ID_BUTTON1, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&FPPUploadProgressDialog::OnCancelButtonClick);
    //*)
    SetEscapeId(ID_BUTTON1);
    
    FlexGridSizer1->SetSizeHints(this);
    Bind(wxEVT_CLOSE_WINDOW, &FPPUploadProgressDialog::OnClose, this);
    _elapsedTimer.SetOwner(this);
    Bind(wxEVT_TIMER, [this](wxTimerEvent&) { updateOverall(); }, _elapsedTimer.GetId());
}

FPPUploadProgressDialog::~FPPUploadProgressDialog()
{
    _elapsedTimer.Stop();
    // Only remember a divider the user dragged; the default depends on the controller count.
    if (_splitter != nullptr && _sashMoved && _splitter->IsSplit()) {
        GetXLightsConfig()->Write("FPPUploadProgressSashPosition", (long)ToDIP(_splitter->GetSashPosition()));
    }
    //(*Destroy(FPPUploadProgressDialog)
    //*)
}


void FPPUploadProgressDialog::OnCancelButtonClick(wxCommandEvent& event)
{
    if (_finished) {
        EndModal(_returnCode);
        return;
    }
    RequestCancel();
}

void FPPUploadProgressDialog::OnClose(wxCloseEvent& event)
{
    if (_finished) {
        EndModal(_returnCode);
        return;
    }
    // Closing mid-upload cancels it; the dialog ends once the upload unwinds.
    RequestCancel();
    if (event.CanVeto()) {
        event.Veto();
    }
}

namespace {
wxColour OkColour() {
    return IsDarkMode() ? wxColour(90, 200, 90) : wxColour(0, 140, 0);
}
wxColour WarningColour() {
    return IsDarkMode() ? wxColour(240, 170, 60) : wxColour(200, 120, 0);
}
wxColour FailedColour() {
    return IsDarkMode() ? wxColour(255, 100, 100) : *wxRED;
}
wxColour NotStartedColour() {
    return wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT);
}

wxString FormatDuration(long ms) {
    long secs = ms / 1000;
    if (secs >= 3600) {
        return wxString::Format("%ld:%02ld:%02ld", secs / 3600, (secs / 60) % 60, secs % 60);
    }
    return wxString::Format("%ld:%02ld", secs / 60, secs % 60);
}
}

void FPPUploadProgressDialog::setSequences(const std::vector<std::string>& names)
{
    auto* sizer = dynamic_cast<wxFlexGridSizer*>(GetSizer());
    // Built even with no sequences: a settings-only upload still reports its
    // steps and controller messages here.
    if (sizer == nullptr || _completedTree != nullptr) return;
    _sequenceNames = names;
    _sequenceDone.assign(names.size(), false);

    _sequenceHeader = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
    _sequenceHeader->SetFont(_sequenceHeader->GetFont().Bold().Larger());
    // Gauges above, completed list below, with a draggable divider; extra height goes to the list.
    auto* splitter = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3D | wxSP_3DSASH | wxSP_LIVE_UPDATE);
    _splitter = splitter;
    splitter->SetMinimumPaneSize(FromDIP(40));
    splitter->SetSashGravity(0.0);
    splitter->Bind(wxEVT_SPLITTER_SASH_POS_CHANGED, [this](wxSplitterEvent& event) {
        _sashMoved = true;
        event.Skip();
    });
    sizer->Replace(scrolledWindow, splitter);
    scrolledWindow->Reparent(splitter);

    auto* completedPanel = new wxPanel(splitter, wxID_ANY);
    _completedLabel = new wxStaticText(completedPanel, wxID_ANY, wxEmptyString);
    _completedTree = new wxTreeCtrl(completedPanel, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                    wxTR_DEFAULT_STYLE | wxTR_HIDE_ROOT | wxTR_SINGLE);
    _completedTree->SetMinSize(FromDIP(wxSize(520, 80)));
    _completedTree->AddRoot(wxEmptyString);
    _completedTree->Bind(wxEVT_TREE_ITEM_MENU, &FPPUploadProgressDialog::OnTreeContextMenu, this);
    _completedTree->Bind(wxEVT_TREE_KEY_DOWN, &FPPUploadProgressDialog::OnTreeKeyDown, this);
    auto* completedSizer = new wxBoxSizer(wxVERTICAL);
    completedSizer->Add(_completedLabel, 0, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, 5);
    completedSizer->Add(_completedTree, 1, wxALL | wxEXPAND, 5);
    completedPanel->SetSizer(completedSizer);
    // Show as Text on the left, Close/Cancel pushed to the bottom-right corner.
    if (auto* buttonSizer = dynamic_cast<wxFlexGridSizer*>(CancelButton->GetContainingSizer())) {
        auto* showTextButton = new wxButton(this, wxID_ANY, _("Show as Text"));
        showTextButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ShowAsText(); });
        buttonSizer->Insert(0, showTextButton, 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);
        buttonSizer->Insert(1, 0, 0, 1);
        buttonSizer->AddGrowableCol(1, 1);
    }
    _overallLabel = new wxStaticText(this, wxID_ANY, wxEmptyString);

    // Size the gauge pane from the real row height (up to 6 rows, then it scrolls),
    // or the divider the user last dragged, but never taller than the gauges need.
    const int gaugeCount = std::max(1, (int)scrolledWindowSizer->GetItemCount() / 2);
    const int contentHeight = std::max(scrolledWindowSizer->GetMinSize().GetHeight(), FromDIP(28));
    int gaugeHeight = (contentHeight / gaugeCount) * std::min(gaugeCount, 6);
    const long savedSash = GetXLightsConfig()->ReadLong("FPPUploadProgressSashPosition", 0);
    if (savedSash > 0) {
        gaugeHeight = std::min(FromDIP((int)savedSash), contentHeight);
    }
    gaugeHeight = std::max(gaugeHeight, FromDIP(40));
    scrolledWindow->SetMinSize(wxSize(scrolledWindow->GetMinSize().GetWidth(), FromDIP(40)));
    splitter->SetMinSize(wxSize(-1, gaugeHeight + FromDIP(200)));
    splitter->SplitHorizontally(scrolledWindow, completedPanel, gaugeHeight);

    // Rows: header, action, gauges/completed splitter, overall, buttons.
    sizer->SetRows(0);
    sizer->RemoveGrowableRow(1);
    sizer->Insert(0, _sequenceHeader, 0, wxLEFT | wxRIGHT | wxTOP | wxEXPAND, FromDIP(10));
    sizer->Insert(3, _overallLabel, 0, wxLEFT | wxRIGHT | wxEXPAND, FromDIP(10));
    sizer->GetItem(ActionLabel)->SetBorder(FromDIP(10));
    sizer->GetItem(ActionLabel)->SetFlag(wxLEFT | wxRIGHT | wxTOP | wxEXPAND);
    sizer->GetItem(splitter)->SetBorder(FromDIP(10));
    sizer->AddGrowableRow(2, 1);

    _totalTime.Start();
    _elapsedTimer.Start(1000);
    if (names.empty()) {
        _sequenceHeader->SetLabel(_("Getting ready to upload"));
    } else {
        _sequenceHeader->SetLabel(wxString::Format(wxPLURAL("Getting ready to upload %d sequence", "Getting ready to upload %d sequences", (int)names.size()), (int)names.size()));
    }
    _completedLabel->SetLabel(_("Completed"));
    updateOverall();
}

void FPPUploadProgressDialog::startSequence(size_t index)
{
    if (_sequenceHeader == nullptr || index >= _sequenceNames.size()) return;
    _sequenceTime.Start();
    if (_firstSequenceStartMs < 0) {
        _firstSequenceStartMs = _totalTime.Time();
    }
    _sequenceHeader->SetLabel(wxString::Format(_("Uploading %d/%d: %s"), (int)index + 1, (int)_sequenceNames.size(),
                                               wxString::FromUTF8(_sequenceNames[index])));
    updateOverall();
}

void FPPUploadProgressDialog::finishSequence(size_t index, SequenceState state, const std::string& detail, const std::vector<ControllerResult>& controllers)
{
    if (_completedTree == nullptr || index >= _sequenceDone.size() || _sequenceDone[index]) return;
    _sequenceDone[index] = true;
    ++_completedCount;

    wxString status;
    wxColour colour;
    switch (state) {
    case SequenceState::Uploaded:
        status = wxString::Format(_("Uploaded (%s)"), FormatDuration(_sequenceTime.Time()));
        colour = OkColour();
        ++_uploadedCount;
        break;
    case SequenceState::UpToDate:
        status = _("Already up to date");
        colour = OkColour();
        ++_upToDateCount;
        break;
    case SequenceState::Skipped:
        status = detail.empty() ? _("Skipped") : wxString::Format(_("Skipped - %s"), wxString::FromUTF8(detail));
        colour = WarningColour();
        ++_skippedCount;
        break;
    case SequenceState::Failed:
        status = detail.empty() ? _("Failed") : wxString::Format(_("Failed: %s"), wxString::FromUTF8(detail));
        colour = FailedColour();
        ++_failedCount;
        break;
    case SequenceState::Cancelled:
        status = _("Cancelled");
        colour = WarningColour();
        ++_cancelledCount;
        break;
    }
    addCompleted(wxString::FromUTF8(_sequenceNames[index]) + " - " + status, colour, controllers, state == SequenceState::Failed);
    _completedLabel->SetLabel(wxString::Format(_("Completed (%d of %d sequences)"), _completedCount, (int)_sequenceNames.size()));
    updateOverall();
}

void FPPUploadProgressDialog::startStep(const std::string& title)
{
    if (_sequenceHeader != nullptr) {
        _sequenceHeader->SetLabel(wxString::FromUTF8(title));
    }
    ActionLabel->SetLabel(wxEmptyString);
}

void FPPUploadProgressDialog::finishStep(const std::string& title, const std::string& status, bool warning, const std::vector<ControllerResult>& controllers)
{
    if (_completedTree == nullptr) return;
    bool failed = std::any_of(controllers.begin(), controllers.end(), [](auto const& c) { return c.failed; });
    wxColour colour = failed ? FailedColour() : (warning ? WarningColour() : OkColour());
    addCompleted(wxString::FromUTF8(title) + " - " + wxString::FromUTF8(status), colour, controllers, failed || warning);
}

void FPPUploadProgressDialog::addCompleted(const wxString& text, const wxColour& colour, const std::vector<ControllerResult>& controllers, bool expand)
{
    wxTreeItemId item = _completedTree->AppendItem(_completedTree->GetRootItem(), text);
    _completedTree->SetItemTextColour(item, colour);
    for (auto const& c : controllers) {
        wxString label = wxString::FromUTF8(c.name);
        if (!c.status.empty()) {
            label += ": " + wxString::FromUTF8(c.status);
        }
        wxTreeItemId child = _completedTree->AppendItem(item, label);
        if (c.failed) {
            _completedTree->SetItemTextColour(child, FailedColour());
        }
        for (auto const& d : c.details) {
            _completedTree->AppendItem(child, wxString::FromUTF8(d));
        }
        if (expand && !c.details.empty()) {
            _completedTree->Expand(child);
        }
    }
    if (expand && !controllers.empty()) {
        _completedTree->Expand(item);
    }
    _completedTree->EnsureVisible(item);
}

void FPPUploadProgressDialog::updateOverall()
{
    if (_overallLabel == nullptr || _finished) return;
    int total = (int)_sequenceDone.size();
    wxString text = total == 0 ? wxString::Format(_("Elapsed %s"), FormatDuration(_totalTime.Time()))
                               : wxString::Format(_("%d of %d done - elapsed %s"), _completedCount, total, FormatDuration(_totalTime.Time()));
    if (_completedCount > 0 && _completedCount < total && _firstSequenceStartMs >= 0) {
        long avg = (_totalTime.Time() - _firstSequenceStartMs) / _completedCount;
        text += wxString::Format(_(" - about %s left"), FormatDuration(avg * (total - _completedCount)));
    }
    _overallLabel->SetLabel(text);
    _overallLabel->Update();
}

void FPPUploadProgressDialog::finish(bool wasCancelled, int returnCode, bool stayOpen)
{
    _returnCode = returnCode;
    if (!stayOpen) {
        _finished = true;
        _elapsedTimer.Stop();
        EndModal(returnCode);
        return;
    }
    int notStarted = 0;
    if (_completedTree != nullptr) {
        for (size_t i = 0; i < _sequenceDone.size(); ++i) {
            if (!_sequenceDone[i]) {
                ++notStarted;
                wxTreeItemId item = _completedTree->AppendItem(_completedTree->GetRootItem(),
                                                               wxString::FromUTF8(_sequenceNames[i]) + " - " + _("Not started"));
                _completedTree->SetItemTextColour(item, NotStartedColour());
            }
        }
    }
    _finished = true;
    _elapsedTimer.Stop();
    wxString summary;
    if (_sequenceDone.empty()) {
        summary = wxString::Format(_("Total time %s"), FormatDuration(_totalTime.Time()));
    } else {
        summary = wxString::Format(_("%d uploaded, %d already up to date, %d failed"), _uploadedCount, _upToDateCount, _failedCount);
        if (_skippedCount > 0) {
            summary += wxString::Format(_(", %d skipped"), _skippedCount);
        }
        if (_cancelledCount + notStarted > 0) {
            summary += wxString::Format(_(", %d not uploaded"), _cancelledCount + notStarted);
        }
        summary += wxString::Format(_(" - total time %s"), FormatDuration(_totalTime.Time()));
    }
    if (_overallLabel != nullptr) {
        _overallLabel->SetLabel(summary);
    }
    if (_sequenceHeader != nullptr) {
        if (wasCancelled) {
            _sequenceHeader->SetLabel(_("Upload cancelled"));
        } else if (returnCode != 0) {
            _sequenceHeader->SetLabel(_("Upload finished with problems"));
        } else {
            _sequenceHeader->SetLabel(_("Upload complete"));
        }
    }
    ActionLabel->SetLabel(wxEmptyString);
    CancelButton->SetLabelText(_("Close"));
    CancelButton->Enable(true);
    Layout();
}

void FPPUploadProgressDialog::RequestCancel()
{
    CancelButton->SetLabelText(_("Cancelling..."));
    CancelButton->Enable(false);
    cancelled = true;
}

void FPPUploadProgressDialog::setActionLabel(const std::string &action) {
    ActionLabel->SetLabel(action);
    ActionLabel->Update();
}

wxGauge *FPPUploadProgressDialog::addGauge(const std::string &name) {
    wxStaticText *label = new wxStaticText(scrolledWindow, wxID_ANY, name);
    scrolledWindowSizer->Add(label,1, wxALL |wxEXPAND,FromDIP(3));
    wxGauge *g = new wxGauge(scrolledWindow, wxID_ANY, 100);
    g->SetValue(0);
    g->SetMinSize(FromDIP(wxSize(200, -1)));
    scrolledWindowSizer->Add(g, 1, wxALL |wxEXPAND,FromDIP(3));
    g->SetRange(1000);
    return g;
}

void FPPUploadProgressDialog::AppendItemText(const wxTreeItemId& item, int depth, wxString& text) const
{
    text += wxString(' ', depth * 4) + _completedTree->GetItemText(item) + "\n";
    wxTreeItemIdValue cookie;
    for (wxTreeItemId child = _completedTree->GetFirstChild(item, cookie); child.IsOk(); child = _completedTree->GetNextChild(item, cookie)) {
        AppendItemText(child, depth + 1, text);
    }
}

static void SetClipboardText(const wxString& text)
{
    if (!text.IsEmpty() && wxTheClipboard->Open()) {
        wxTheClipboard->SetData(new wxTextDataObject(text));
        wxTheClipboard->Close();
    }
}

void FPPUploadProgressDialog::CopyItems(const wxTreeItemId& item)
{
    if (_completedTree == nullptr || !item.IsOk()) return;
    wxString text;
    AppendItemText(item, 0, text);
    SetClipboardText(text);
}

wxString FPPUploadProgressDialog::BuildReportText() const
{
    wxString text;
    if (_completedTree == nullptr) return text;
    if (_sequenceHeader != nullptr && !_sequenceHeader->GetLabel().IsEmpty()) {
        text += _sequenceHeader->GetLabel() + "\n";
    }
    const wxTreeItemId root = _completedTree->GetRootItem();
    wxTreeItemIdValue cookie;
    for (wxTreeItemId child = _completedTree->GetFirstChild(root, cookie); child.IsOk(); child = _completedTree->GetNextChild(root, cookie)) {
        AppendItemText(child, 0, text);
    }
    if (_overallLabel != nullptr && !_overallLabel->GetLabel().IsEmpty()) {
        text += _overallLabel->GetLabel() + "\n";
    }
    return text;
}

void FPPUploadProgressDialog::CopyAll()
{
    SetClipboardText(BuildReportText());
}

void FPPUploadProgressDialog::ShowAsText()
{
    wxDialog dlg(this, wxID_ANY, _("Upload Results"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* text = new wxTextCtrl(&dlg, wxID_ANY, BuildReportText(), wxDefaultPosition, dlg.FromDIP(wxSize(640, 400)),
                                wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(text, 1, wxALL | wxEXPAND, 5);
    sizer->Add(dlg.CreateStdDialogButtonSizer(wxCLOSE), 0, wxALL | wxEXPAND, 5);
    dlg.SetSizerAndFit(sizer);
    dlg.SetEscapeId(wxID_CLOSE);
    dlg.Bind(wxEVT_BUTTON, [&dlg](wxCommandEvent&) { dlg.EndModal(wxID_CLOSE); }, wxID_CLOSE);
    dlg.ShowModal();
}

void FPPUploadProgressDialog::OnTreeContextMenu(wxTreeEvent& event)
{
    const wxTreeItemId item = event.GetItem();
    if (item.IsOk()) {
        _completedTree->SelectItem(item);
    }
    wxMenu menu;
    static const int copyAllId = wxWindow::NewControlId();
    menu.Append(wxID_COPY, _("Copy"))->Enable(item.IsOk());
    menu.Append(copyAllId, _("Copy All"));
    const int chosen = _completedTree->GetPopupMenuSelectionFromUser(menu);
    if (chosen == wxID_COPY) {
        CopyItems(item);
    } else if (chosen == copyAllId) {
        CopyAll();
    }
}

void FPPUploadProgressDialog::OnTreeKeyDown(wxTreeEvent& event)
{
    const wxKeyEvent& key = event.GetKeyEvent();
    if (key.GetKeyCode() == 'C' && key.GetModifiers() == wxMOD_CONTROL) {
        CopyItems(_completedTree->GetSelection());
        return;
    }
    event.Skip();
}
