/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ControllerFullColumnsDialog.h"

#include "shared/utils/wxUtilities.h"

#include <wx/button.h>
#include <wx/display.h>
#include <wx/sizer.h>
#include <wx/treelist.h>

#include "xLightsMain.h"
#include "layout/ControllerTreeUtils.h"

#include "layout/LayoutUtils.h"
#include "outputs/Controller.h"
#include "outputs/OutputManager.h"

using namespace ControllerTree;

namespace {
const long ID_TREELIST_ALL_CONTROLLER_COLUMNS = wxNewId();
} // namespace

ControllerFullColumnsDialog::ControllerFullColumnsDialog(wxWindow* parent, xLightsFrame* frame) :
    wxDialog(parent, wxID_ANY, "All Controller Columns", wxDefaultPosition, wxDefaultSize,
             wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _frame(frame) {

    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);

    CreateTree();
    sizer->Add(_tree, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(10));

    // Also what Escape and the close box press
    wxButton* closeBtn = new wxButton(this, wxID_CANCEL, "Close");
    closeBtn->SetDefault();
    sizer->Add(closeBtn, 0, wxALIGN_RIGHT | wxALL, FromDIP(10));

    SetSizer(sizer);
    SetMinSize(FromDIP(wxSize(500, 300)));

    wxPoint loc(-1, -1);
    wxSize sz;
    LoadWindowPosition("ControllerFullColumnsDialogPosition", sz, loc);
    if (loc.x != -1) {
        SetPosition(loc);
        SetSize(sz);
        Layout();
    } else {
        wxSize appSize = _frame != nullptr ? _frame->GetSize() : (parent != nullptr ? parent->GetSize() : wxGetDisplaySize());
        wxSize initial((int)(appSize.GetWidth() * 0.95), (int)(appSize.GetHeight() * 0.9));
        initial.DecTo(wxDisplay(this).GetClientArea().GetSize());
        SetSize(initial);
        CentreOnParent();
    }
    EnsureWindowIsOnScreen(this);

    PopulateAllControllers();
    _tree->SetFocus();
}

ControllerFullColumnsDialog::~ControllerFullColumnsDialog() {
    SaveWindowPosition("ControllerFullColumnsDialogPosition", this);
}

void ControllerFullColumnsDialog::CreateTree() {
    _tree = new wxTreeListCtrl(this, ID_TREELIST_ALL_CONTROLLER_COLUMNS, wxDefaultPosition, wxDefaultSize,
                                wxTL_SINGLE, "ID_TREELIST_ALL_CONTROLLER_COLUMNS");

    wxVector<wxBitmapBundle> bundles;
    LayoutUtils::CreateImageList(bundles);
    _ledIcons = AppendControllerLedIcons(bundles);

    // Not a wxImageList: its bitmaps are scaled up a second time on a 200% screen
    _tree->SetImages(bundles);

    // Every column from CTRL_FULL_COLUMN_ORDER is appended, in that order,
    // and never hidden — column position i always corresponds to
    // CTRL_FULL_COLUMN_ORDER[i], so no id-to-position bookkeeping is needed
    // beyond that array.
    for (size_t i = 0; i < CTRL_FULL_COLUMN_ORDER_COUNT; i++) {
        const char* title = ControllerColumnTitle(CTRL_FULL_COLUMN_ORDER[i]);
        _tree->AppendColumn(title, wxCOL_WIDTH_AUTOSIZE, wxALIGN_LEFT, wxCOL_RESIZABLE);
    }

    _tree->Bind(wxEVT_TREELIST_ITEM_EXPANDING, &ControllerFullColumnsDialog::OnItemExpanding, this);
    _tree->Bind(wxEVT_TREELIST_SELECTION_CHANGED, &ControllerFullColumnsDialog::OnSelectionChanged, this);
}

void ControllerFullColumnsDialog::PopulateAllControllers() {
    _tree->Freeze();
    _tree->DeleteAllItems();
    wxTreeListItem root = _tree->GetRootItem();
    for (const auto& it : _frame->GetOutputManager()->GetControllers()) {
        int iconIndex = GetControllerIconIndex(it, _frame, _ledIcons);
        wxTreeListItem item = _tree->AppendItem(root, it->GetName(), iconIndex, iconIndex);
        for (size_t pos = 0; pos < CTRL_FULL_COLUMN_ORDER_COUNT; pos++) {
            int id = CTRL_FULL_COLUMN_ORDER[pos];
            if (id == 0) continue; // Name is the item's own label, column 0
            _tree->SetItemText(item, (int)pos, ControllerColumnLabel(it, id, _frame));
        }
        wxTreeListItem ph = _tree->AppendItem(item, "loading...");
        _tree->SetItemData(ph, new CtrlRowData(CtrlRowData::Kind::Placeholder, it->GetName()));
    }
    _tree->Thaw();
}

wxTreeListItem ControllerFullColumnsDialog::TopLevelItem(wxTreeListItem item) const {
    while (item.IsOk() && _tree->GetItemParent(item).IsOk() &&
           _tree->GetItemParent(item) != _tree->GetRootItem()) {
        item = _tree->GetItemParent(item);
    }
    return item;
}

void ControllerFullColumnsDialog::OnSelectionChanged(wxTreeListEvent& event) {
    wxTreeListItem top = TopLevelItem(event.GetItem());
    if (top.IsOk()) {
        _lastTouchedController = _tree->GetItemText(top, 0);
    }
}

void ControllerFullColumnsDialog::OnItemExpanding(wxTreeListEvent& event) {
    wxTreeListItem item = event.GetItem();
    bool isTopLevel = _tree->GetItemParent(item) == _tree->GetRootItem();
    PopulateControllerPorts(_tree, item, _frame);
    if (!_tree->GetFirstChild(item).IsOk()) {
        // No ports were added (controller has no configured/populated ports) -
        // there's nothing to expand into, and the placeholder that made the
        // item look expandable is gone, so cancel the expand rather than
        // letting the tree try to expand a now-childless item.
        event.Veto();
    }
    if (isTopLevel) {
        _lastTouchedController = _tree->GetItemText(item, 0);
    }
}
