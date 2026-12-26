#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include <wx/artprov.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/dialog.h>
#include <wx/display.h>
#include <wx/font.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>

#include "models/ModelManager.h" // ReplaceGroupMode (shared desktop/iPad)
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/textctrl.h>

// Multi-select dialog with a live filter, used by LayoutPanel::ReplaceModel to
// pick the target model(s) to replace. Check state is kept persistent across
// filter changes so the user can type to narrow the list, check things, change
// the filter, and retain earlier selections.
class ReplaceModelDialog : public wxDialog {
public:
    ReplaceModelDialog(wxWindow* parent,
                       const wxString& sourceName,
                       const std::vector<std::string>& candidateNames,
                       const std::set<std::string>& baseLinkedNames = {})
        : wxDialog(parent, wxID_ANY,
                   wxString::Format(_("Replace Models - %s"), sourceName),
                   wxDefaultPosition, wxDefaultSize,
                   wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
          _allCandidates(candidateNames),
          _baseLinked(baseLinkedNames)
    {
        auto* top = new wxBoxSizer(wxVERTICAL);
        const int gap = FromDIP(8);

        auto* intro = new wxStaticText(this, wxID_ANY, wxEmptyString);
        intro->SetLabelText(wxString::Format(_("Each checked model is replaced with a copy of %s."), sourceName));
        intro->Wrap(FromDIP(440));
        top->Add(intro, 0, wxLEFT | wxRIGHT | wxTOP, gap);

        auto* filterRow = new wxBoxSizer(wxHORIZONTAL);
        filterRow->Add(new wxStaticText(this, wxID_ANY, _("Models to replace:")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        _filterCtrl = new wxTextCtrl(this, wxID_ANY);
        _filterCtrl->SetHint(_("Filter by name"));
        filterRow->Add(_filterCtrl, 1, wxALIGN_CENTER_VERTICAL);
        top->Add(filterRow, 0, wxEXPAND | wxALL, gap);

        // Native check boxes in a scrolled window, so the list looks right on
        // every platform and stays usable with 100+ models.
        _rowsWindow = new wxScrolledWindow(this, wxID_ANY,
                                           wxDefaultPosition, wxDefaultSize,
                                           wxVSCROLL | wxBORDER_THEME);
        _rowsWindow->SetMinSize(FromDIP(wxSize(360, 140)));
        _rowsWindow->SetScrollRate(0, FromDIP(16));
        _rowsSizer = new wxBoxSizer(wxVERTICAL);
        _rowsWindow->SetSizer(_rowsSizer);
        top->Add(_rowsWindow, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);

        _masterCB = new wxCheckBox(this, wxID_ANY, _("Select all models in the list"),
                                   wxDefaultPosition, wxDefaultSize, wxCHK_3STATE);
        top->Add(_masterCB, 0, wxALL, gap);

        auto* keepLabel = new wxStaticText(this, wxID_ANY, _("Keep from each replaced model"));
        keepLabel->SetFont(keepLabel->GetFont().Bold());
        top->Add(keepLabel, 0, wxLEFT | wxRIGHT | wxTOP, gap);
        _copyStartChannelCB = new wxCheckBox(this, wxID_ANY, _("Start channel and controller settings"));
        _copySizePosCB = new wxCheckBox(this, wxID_ANY, _("Position and size"));
        _mergeSubmodelsCB = new wxCheckBox(this, wxID_ANY, _("Submodels"));
        _copyStartChannelCB->SetValue(true);
        _copySizePosCB->SetValue(true);
        for (auto* cb : { _copyStartChannelCB, _copySizePosCB, _mergeSubmodelsCB }) {
            top->Add(cb, 0, wxLEFT | wxRIGHT | wxTOP, gap);
        }

        // Model-group handling. The replacement clone takes the target's name,
        // so it already inherits the target's own groups (group membership is
        // by name). The other two options reconcile the replaced model's groups
        // against the current (source) model's groups.
        const wxString groupChoices[] = {
            _("The groups of the replaced model"),
            _("The groups of the copied model"),
            _("The groups of both models")
        };
        auto* groupRow = new wxBoxSizer(wxHORIZONTAL);
        groupRow->Add(new wxStaticText(this, wxID_ANY, _("Put the copy in")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
        _groupMode = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, 3, groupChoices);
        _groupMode->SetSelection(0);
        _groupMode->SetToolTip(_("Groups inside other groups, and groups from the base show folder, are left unchanged."));
        groupRow->Add(_groupMode, 1, wxALIGN_CENTER_VERTICAL);
        top->AddSpacer(FromDIP(4));
        top->Add(groupRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);

        auto* outer = new wxBoxSizer(wxVERTICAL);
        outer->Add(top, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(4));
        outer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, gap);
        _okBtn = static_cast<wxButton*>(FindWindow(wxID_OK));
        _okBtn->SetLabel(_("Replace"));

        BuildRows();
        ApplyFilter();

        _filterCtrl->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
            ApplyFilter();
        });
        _masterCB->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
            // 3-state checkbox: use Get3StateValue() — IsChecked() asserts
            // on a 3-state in wxWidgets debug builds. Treat anything that
            // isn't explicitly "checked" as an uncheck-all. Only rows
            // currently passing the filter (i.e. visible) are affected.
            const bool shouldCheck = _masterCB->Get3StateValue() == wxCHK_CHECKED;
            for (auto& row : _allRows) {
                if (row.baseLinked || !row.panel->IsShown()) continue;
                row.cb->SetValue(shouldCheck);
                if (shouldCheck) {
                    _checkedSet.insert(row.name);
                } else {
                    _checkedSet.erase(row.name);
                }
            }
            UpdateMasterState();
        });

        SetSizerAndFit(outer);
        wxSize size = FromDIP(wxSize(480, 600));
        size.DecTo(wxDisplay(this).GetClientArea().GetSize());
        SetSize(size);
        _filterCtrl->SetFocus();
    }

    std::vector<std::string> GetSelectedNames() const {
        std::vector<std::string> out(_checkedSet.begin(), _checkedSet.end());
        std::sort(out.begin(), out.end());
        return out;
    }

    bool CopyStartChannel() const { return _copyStartChannelCB->IsChecked(); }
    bool MergeSubmodels()   const { return _mergeSubmodelsCB->IsChecked(); }
    bool CopySizePos()      const { return _copySizePosCB->IsChecked(); }

    // How to reconcile each replaced model's group memberships against the
    // current (source) model's. Returns the shared core enum so desktop and
    // iPad drive the same ModelManager::ReconcileReplacedModelGroups helper.
    ReplaceGroupMode GroupHandling() const {
        switch (_groupMode->GetSelection()) {
        case 1:  return ReplaceGroupMode::ReplaceWithSource;
        case 2:  return ReplaceGroupMode::MergeSourceIntoTarget;
        default: return ReplaceGroupMode::NoChange;
        }
    }

private:
    // Filter is case-insensitive substring match. wxString::Lower() handles
    // Unicode correctly via the platform's locale; std::tolower / std::string
    // would byte-fold and mishandle non-ASCII model names.
    static bool PassesFilter(const std::string& name, const wxString& filterLower) {
        if (filterLower.IsEmpty()) return true;
        return wxString::FromUTF8(name).Lower().Contains(filterLower);
    }

    // Builds one native row widget per candidate, ONCE, up front. Each row is
    // wrapped in its own wxPanel so filtering can toggle visibility via
    // sizer->Show(panel, ...) instead of destroying/recreating checkboxes.
    // Recreating hundreds/thousands of native controls on every filter
    // keystroke is the thing that made this dialog feel slow on large shows;
    // show/hide of already-built widgets is effectively free by comparison.
    void BuildRows() {
        for (const auto& name : _allCandidates) {
            auto* panel = new wxPanel(_rowsWindow, wxID_ANY);
            auto* rowSizer = new wxBoxSizer(wxHORIZONTAL);
            auto* cb = new wxCheckBox(panel, wxID_ANY, name);

            // Base-folder models can't be replaced - doing so would delete a
            // model the base show folder owns. Show them disabled with the
            // link icon so the user sees why they're off-limits, and keep them
            // out of _checkedSet so master select-all and the result never
            // include them.
            const bool baseLinked = _baseLinked.count(name) > 0;
            if (baseLinked) {
                cb->SetValue(false);
                cb->Disable();
                cb->SetToolTip(_("This model comes from the base show folder and cannot be replaced here."));
                auto* icon = new wxStaticBitmap(panel, wxID_ANY,
                    wxArtProvider::GetBitmapBundle("xlART_LINK", wxART_OTHER, wxSize(16, 16)));
                icon->SetToolTip(_("This model comes from the base show folder and cannot be replaced here."));
                rowSizer->Add(cb, 0, wxALIGN_CENTER_VERTICAL);
                rowSizer->Add(icon, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(4));
            } else {
                rowSizer->Add(cb, 1, wxEXPAND);

                // When an individual row checkbox is toggled, mirror the change
                // into _checkedSet and re-evaluate the master tri-state.
                const std::string capturedName = name;
                cb->Bind(wxEVT_CHECKBOX, [this, capturedName, cb](wxCommandEvent&) {
                    if (cb->GetValue()) {
                        _checkedSet.insert(capturedName);
                    } else {
                        _checkedSet.erase(capturedName);
                    }
                    UpdateMasterState();
                });
            }

            panel->SetSizer(rowSizer);
            _rowsSizer->Add(panel, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(4));
            _allRows.push_back({ name, cb, panel, baseLinked });
        }
    }

    // Re-applies the filter to the already-built rows by toggling each row
    // panel's visibility rather than rebuilding any widgets.
    void ApplyFilter() {
        const wxString filterLower = _filterCtrl->GetValue().Lower();

        _rowsWindow->Freeze();
        for (auto& row : _allRows) {
            _rowsSizer->Show(row.panel, PassesFilter(row.name, filterLower));
        }
        _rowsSizer->Layout();
        _rowsWindow->FitInside();
        _rowsWindow->Thaw();

        UpdateMasterState();
    }

    void UpdateMasterState() {
        // Aggregate state of currently visible, actionable rows -> master
        // checkbox tri-state.
        size_t checked = 0;
        size_t total = 0;
        for (const auto& row : _allRows) {
            if (row.baseLinked || !row.panel->IsShown()) continue;
            ++total;
            if (row.cb->GetValue()) ++checked;
        }
        if (total == 0) {
            _masterCB->Set3StateValue(wxCHK_UNCHECKED);
            _masterCB->Enable(false);
        } else {
            _masterCB->Enable(true);
            if (checked == 0) {
                _masterCB->Set3StateValue(wxCHK_UNCHECKED);
            } else if (checked == total) {
                _masterCB->Set3StateValue(wxCHK_CHECKED);
            } else {
                _masterCB->Set3StateValue(wxCHK_UNDETERMINED);
            }
        }
        // OK is enabled iff at least one target is checked anywhere in the
        // full set (not just visible ones — a user could filter, check
        // something, then change the filter so it's hidden but still selected).
        _okBtn->Enable(!_checkedSet.empty());
        _okBtn->SetLabel(_checkedSet.empty() ? _("Replace")
                                             : wxString::Format(wxPLURAL("Replace %d Model", "Replace %d Models", _checkedSet.size()), (int)_checkedSet.size()));
        Layout();
    }

    struct RowEntry {
        std::string name;
        wxCheckBox* cb;
        wxWindow* panel;
        bool baseLinked;
    };

    wxTextCtrl* _filterCtrl = nullptr;
    wxCheckBox* _masterCB = nullptr;
    wxScrolledWindow* _rowsWindow = nullptr;
    wxBoxSizer* _rowsSizer = nullptr;
    wxCheckBox* _copyStartChannelCB = nullptr;
    wxCheckBox* _mergeSubmodelsCB = nullptr;
    wxCheckBox* _copySizePosCB = nullptr;
    wxChoice* _groupMode = nullptr;
    wxButton*   _okBtn = nullptr;

    std::vector<std::string> _allCandidates;
    std::set<std::string> _baseLinked;
    std::vector<RowEntry> _allRows;
    std::set<std::string> _checkedSet;
};
