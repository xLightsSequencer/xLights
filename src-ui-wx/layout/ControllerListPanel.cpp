/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ControllerListPanel.h"

#include <wx/button.h>
#include <wx/dataobj.h>
#include <wx/dataview.h>
#include <wx/dnd.h>
#include <wx/headerctrl.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/tokenzr.h>
#include <wx/srchctrl.h>
#include <wx/stopwatch.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textwrapper.h>
#include <wx/wrapsizer.h>

#include <wx/statbmp.h>

#include <algorithm>
#include <map>
#include <set>

#include "xLightsMain.h"
#include "layout/LayoutPanel.h"
#include "modelproperties/ScreenLocationPropertyHelper.h"
#include "models/BoxedScreenLocation.h"
#include "layout/ModelPreview.h"
#include "layout/LayoutUtils.h"
#include "layout/ControllerFullColumnsDialog.h"
#include "layout/ControllerTreeUtils.h"

#include "shared/utils/TreeListColumnVisibility.h"
#include "shared/utils/wxUtilities.h"
#include "settings/XLightsConfigAdapter.h"
#include "setup/ControllerModelDialog.h"
#include "UtilFunctions.h"
#include "controllerproperties/ControllerPropertyAdapter.h"
#include "controllerproperties/ControllerPropertyManager.h"
#include "controllers/ControllerCaps.h"
#include "controllers/ControllerUploadData.h"
#include "models/Model.h"
#include "models/OutputModelManager.h"
#include "outputs/Controller.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/ControllerNull.h"
#include "outputs/ControllerSerial.h"
#include "outputs/Output.h"
#include "outputs/OutputManager.h"
#include "shared/utils/xlPropertyGrid.h"
#include "utils/SpecialOptions.h"
#include "utils/ip_utils.h"
#include "controllers/FPPConnectDialog.h"

#include <log.h>

using namespace ControllerTree;

const long ControllerListPanel::ID_TREELIST_CONTROLLERS = wxNewId();

namespace {
const long ID_TEXTCTRL_CONTROLLER_FILTER = wxNewId();
const long ID_CTRL_MNU_ADDETHERNET = wxNewId();
const long ID_CTRL_MNU_ADDNULL = wxNewId();
const long ID_CTRL_MNU_ADDSERIAL = wxNewId();
const long ID_CTRL_MNU_ACTIVE = wxNewId();
const long ID_CTRL_MNU_ACTIVEXLIGHTS = wxNewId();
const long ID_CTRL_MNU_INACTIVE = wxNewId();
const long ID_CTRL_MNU_DELETE = wxNewId();
const long ID_CTRL_MNU_UNLINKFROMBASE = wxNewId();
const long ID_CTRL_MNU_PROMOTETOBASE = wxNewId();
// Contiguous block: OnPopup maps the offset from _OFF straight onto the
// ControllerObject::Visibility enum, so these must stay in enum order.
const long ID_CTRL_MNU_LAYOUT_OFF = wxNewId();
const long ID_CTRL_MNU_LAYOUT_CTRLTAB = wxNewId();
const long ID_CTRL_MNU_LAYOUT_LAYOUT = wxNewId();
const long ID_CTRL_MNU_LAYOUT_ALWAYS = wxNewId();
const long ID_CTRL_MNU_UPLOADOUTPUT = wxNewId();
const long ID_CTRL_MNU_FPP_CONNECT = wxNewId();
const long ID_CTRL_MNU_SORT_NAME = wxNewId();
const long ID_CTRL_MNU_SORT_ID = wxNewId();
const long ID_CTRL_MNU_SORT_IP = wxNewId();
const long ID_CTRL_MNU_SORT_FPP_PROXY = wxNewId();
const long ID_CTRL_MNU_SORT_VENDOR = wxNewId();
const long ID_CTRL_MNU_SORT_PROTOCOL = wxNewId();
const long ID_CTRL_MNU_EXPAND_ALL = wxNewId();
const long ID_CTRL_MNU_COLLAPSE_ALL = wxNewId();

// Marks our own drag payload so a drop originating elsewhere is ignored.
const char* const CTRL_DRAG_PREFIX = "xlctrlmove:";

std::string DataViewTopLevelName(const wxDataViewModel* model, wxDataViewItem item) {
    if (!item.IsOk()) return "";
    // climb until the parent's parent is invalid (parent == hidden root)
    while (model->GetParent(item).IsOk() && model->GetParent(model->GetParent(item)).IsOk()) {
        item = model->GetParent(item);
    }
    wxVariant v;
    model->GetValue(v, item, 0);
    wxDataViewIconText it;
    it << v;
    return it.GetText().ToStdString();
}

// wxTreeListCtrl's internal model has no GetAttr support, so colouring rows
// like the Setup tab list (base-linked cyan/blue, inactive base-linked pale
// blue, inactive local grey) requires wrapping that model in a forwarding
// proxy that supplies the attributes. Child rows inherit their controller's
// colour because the lookup climbs to the top-level row.
class CtrlAttrProxyModel : public wxDataViewModel {
public:
    CtrlAttrProxyModel(wxDataViewModel* inner, OutputManager* om) :
        _inner(inner), _om(om) {
        _inner->IncRef();
        _notifier = new Forward(this);
        _inner->AddNotifier(_notifier); // inner model owns and deletes it
    }

    void GetValue(wxVariant& v, const wxDataViewItem& item, unsigned int col) const override { _inner->GetValue(v, item, col); }
    bool SetValue(const wxVariant& v, const wxDataViewItem& item, unsigned int col) override { return _inner->SetValue(v, item, col); }
    bool HasValue(const wxDataViewItem& item, unsigned col) const override { return _inner->HasValue(item, col); }
    wxDataViewItem GetParent(const wxDataViewItem& item) const override { return _inner->GetParent(item); }
    bool IsContainer(const wxDataViewItem& item) const override { return _inner->IsContainer(item); }
    bool HasContainerColumns(const wxDataViewItem& item) const override { return _inner->HasContainerColumns(item); }
    unsigned int GetChildren(const wxDataViewItem& item, wxDataViewItemArray& children) const override { return _inner->GetChildren(item, children); }
    int Compare(const wxDataViewItem& item1, const wxDataViewItem& item2, unsigned int column, bool ascending) const override { return _inner->Compare(item1, item2, column, ascending); }
    bool HasDefaultCompare() const override { return _inner->HasDefaultCompare(); }
    bool IsListModel() const override { return _inner->IsListModel(); }
    bool IsEnabled(const wxDataViewItem& item, unsigned int col) const override { return _inner->IsEnabled(item, col); }
    void Resort() override { _inner->Resort(); }

    bool GetAttr(const wxDataViewItem& item, unsigned int col, wxDataViewItemAttr& attr) const override {
        Controller* c = _om->GetController(TopLevelNameCached(item));
        if (c == nullptr) return false;
        bool hasAttr = false;
        if (col == 0) {
            attr.SetBold(true);
            hasAttr = true;
        }
        if (c->IsFromBase()) {
            attr.SetColour(c->IsActive() ? CyanOrBlue() : (IsDarkMode() ? wxColour(0x80, 0x80, 0xFF) : wxColour(90, 90, 170)));
            return true;
        }
        if (!c->IsActive()) {
            attr.SetColour(IsDarkMode() ? *wxLIGHT_GREY : wxColour(110, 110, 110));
            return true;
        }
        return hasAttr;
    }

protected:
    ~CtrlAttrProxyModel() override {
        _inner->RemoveNotifier(_notifier); // deletes the notifier
        _inner->DecRef();
    }

private:
    // GetAttr runs per cell, and resolving the owning controller means climbing
    // to the top-level row and round-tripping its label through a wxVariant.
    // Consecutive calls walk the columns of one row, so remembering the last
    // item collapses that to once per row. The name (not the Controller*) is
    // cached so a controller deleted before the tree is rebuilt can't be
    // dereferenced.
    const std::string& TopLevelNameCached(const wxDataViewItem& item) const {
        if (item.GetID() != _lastId) {
            _lastId = item.GetID();
            _lastName = DataViewTopLevelName(_inner, item);
        }
        return _lastName;
    }
    void InvalidateNameCache() {
        _lastId = nullptr;
        _lastName.clear();
    }

    // Relays change notifications from the wrapped model to this proxy's
    // listeners (the view), which otherwise would never hear about updates
    // made through the wxTreeListCtrl API.
    class Forward : public wxDataViewModelNotifier {
    public:
        explicit Forward(CtrlAttrProxyModel* t) : _t(t) {}
        bool ItemAdded(const wxDataViewItem& parent, const wxDataViewItem& item) override { return _t->ItemAdded(parent, item); }
        bool ItemDeleted(const wxDataViewItem& parent, const wxDataViewItem& item) override { _t->InvalidateNameCache(); return _t->ItemDeleted(parent, item); }
        bool ItemChanged(const wxDataViewItem& item) override { _t->InvalidateNameCache(); return _t->ItemChanged(item); }
        bool ItemsAdded(const wxDataViewItem& parent, const wxDataViewItemArray& items) override { return _t->ItemsAdded(parent, items); }
        bool ItemsDeleted(const wxDataViewItem& parent, const wxDataViewItemArray& items) override { _t->InvalidateNameCache(); return _t->ItemsDeleted(parent, items); }
        bool ItemsChanged(const wxDataViewItemArray& items) override { _t->InvalidateNameCache(); return _t->ItemsChanged(items); }
        bool ValueChanged(const wxDataViewItem& item, unsigned int col) override { _t->InvalidateNameCache(); return _t->ValueChanged(item, col); }
        bool Cleared() override { _t->InvalidateNameCache(); return _t->Cleared(); }
        bool BeforeReset() override { _t->InvalidateNameCache(); return _t->BeforeReset(); }
        bool AfterReset() override { _t->InvalidateNameCache(); return _t->AfterReset(); }
        // base-class Resort() only notifies the proxy's listeners; calling the
        // proxy's own override would bounce back into the inner model forever
        void Resort() override { _t->wxDataViewModel::Resort(); }

    private:
        CtrlAttrProxyModel* _t;
    };

    wxDataViewModel* _inner;
    OutputManager* _om;
    Forward* _notifier;
    mutable void* _lastId = nullptr;
    mutable std::string _lastName;
};

void HighlightModelRow(ModelPreview* preview, const CtrlRowData* md, ModelManager& allModels) {
    Model* m = allModels[md->modelName];
    if (m == nullptr) return;
    // CtrlRowData channels come from UDControllerPortModel (1-based absolute);
    // ModelPreview compares against Model::NodeStartChannel (0-based absolute).
    const uint32_t first = md->startChannel > 0 ? (uint32_t)(md->startChannel - 1) : 0;
    const uint32_t last = md->endChannel > 0 ? (uint32_t)(md->endChannel - 1) : 0;
    if (md->isShadow) {
        Model* main = allModels[md->shadowOf];
        if (main != nullptr) {
            preview->SetPortChannelHighlight(main, first, last);
        }
    } else if (md->stringIndex >= 0) {
        preview->SetPortStringHighlight(m, md->stringIndex);
    } else {
        preview->SetPortChannelHighlight(m, first, last);
    }
}

// The default flags would stretch the last button on each row to fill the leftover width.
constexpr int WRAP_ROW_FLAGS = wxWRAPSIZER_DEFAULT_FLAGS & ~wxEXTEND_LAST_ON_EACH_LINE;
constexpr int WRAP_ROW_BORDER = 2; // DIP
constexpr int HINT_BORDER = 6;     // DIP

// A scrolled window asks for the height it has to scroll before it lays out its
// new width, and wxWrapSizer answers that from the previous layout. This one
// answers for the width the window has now.
class WidthFirstWrapSizer : public wxWrapSizer {
public:
    WidthFirstWrapSizer() : wxWrapSizer(wxHORIZONTAL, WRAP_ROW_FLAGS) {}
    wxSize CalcMin() override {
        const wxWindow* w = GetContainingWindow();
        if (w == nullptr) return wxWrapSizer::CalcMin();
        const wxSize size = CalcMinSizeFromKnownDirection(wxHORIZONTAL, w->GetClientSize().GetWidth() - 2 * w->FromDIP(WRAP_ROW_BORDER), -1);
        return wxSize(0, size.GetHeight());
    }
};
} // namespace

ControllerListPanel::ControllerListPanel(wxWindow* parent, xLightsFrame* frame, LayoutPanel* layoutPanel) :
    wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL), _frame(frame), _layoutPanel(layoutPanel) {
    // The list pane can be lower than the rows above the list need.
    SetScrollRate(0, FromDIP(5));
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
        InvalidateBestSize();
        e.Skip();
    });
    wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(CreateGlobalButtons(), 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(WRAP_ROW_BORDER));

    wxBoxSizer* filterSizer = new wxBoxSizer(wxHORIZONTAL);
    _controllerFilterCtrl = new wxSearchCtrl(this, ID_TEXTCTRL_CONTROLLER_FILTER,
        wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    _controllerFilterCtrl->SetDescriptiveText("Filter controllers...");
    _controllerFilterCtrl->SetToolTip(wxFilterQuery::Hint());
    _controllerFilterCtrl->ShowCancelButton(true);
    _controllerFilterCtrl->Bind(wxEVT_TEXT_ENTER, &ControllerListPanel::OnControllerFilterTextChanged, this);
    _controllerFilterCtrl->Bind(wxEVT_SEARCHCTRL_SEARCH_BTN, &ControllerListPanel::OnControllerFilterTextChanged, this);
    _controllerFilterCtrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, &ControllerListPanel::OnControllerFilterCancelBtn, this);
    _controllerFilterCtrl->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        const wxString text = _controllerFilterCtrl->GetValue().Trim();
        if (text.IsEmpty()) {
            ApplyControllerFilter();
        } else {
            _controllerFilterDelay.TextChanged(text);
        }
        });
    filterSizer->Add(_controllerFilterCtrl, 1, wxEXPAND | wxTOP, 2);

    _btnFullColumns = new wxButton(this, wxID_ANY, "Show All Info", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    _btnFullColumns->SetToolTip("Show every controller column for every controller in a larger window");
    _btnFullColumns->Bind(wxEVT_BUTTON, &ControllerListPanel::OnFullColumnsClick, this);
    filterSizer->Add(_btnFullColumns, 0, wxEXPAND | wxLEFT | wxTOP, 2);

    sizer->Add(filterSizer, 0, wxEXPAND);

    CreateTree();
    _controllerFilterCtrl->SetMinSize(FromDIP(wxSize(30, -1)));
    _tree->SetMinSize(FromDIP(wxSize(50, 80)));
    sizer->Add(_tree, 1, wxEXPAND | wxALL, 0);
    SetSizer(sizer);
}

ControllerListPanel::~ControllerListPanel() {
    SaveColumnOrder();
}

void ControllerListPanel::CreateTree() {
    _tree = new wxTreeListCtrl(this, ID_TREELIST_CONTROLLERS, wxDefaultPosition, wxDefaultSize,
                               wxTL_MULTIPLE, "ID_TREELIST_CONTROLLERS");

    wxVector<wxBitmapBundle> bundles;
    LayoutUtils::CreateImageList(bundles);
    _ledIcons = AppendControllerLedIcons(bundles);

    // The bundles are what is drawn. SetItemImage() does nothing without an image list as well.
    _tree->SetImages(bundles);
    _tree->AssignImageList(wxBitmapBundle::CreateImageList(_tree, bundles));

    // Column 0 (Name) is fixed; the rest are appended in saved order because
    // wxTreeListCtrl cannot programmatically reorder columns after creation.
    // With no saved order, columns default to CTRL_COLS' (alphabetical) order.
    _tree->AppendColumn(CTRL_COLS[0].title, wxCOL_WIDTH_AUTOSIZE, wxALIGN_LEFT, wxCOL_RESIZABLE);
    wxArrayString saved = wxSplit(GetXLightsConfig()->Read("LayoutControllerListCols", ""), ',');
    wxArrayString order;
    for (const auto& t : saved) {
        for (size_t i = 1; i < CTRL_COL_COUNT; i++) {
            if (t == CTRL_COLS[i].title && order.Index(t) == wxNOT_FOUND) {
                order.push_back(t);
            }
        }
    }
    for (size_t i = 1; i < CTRL_COL_COUNT; i++) {
        if (order.Index(CTRL_COLS[i].title) == wxNOT_FOUND) {
            order.push_back(CTRL_COLS[i].title);
        }
    }
    for (const auto& t : order) {
        _tree->AppendColumn(t, wxCOL_WIDTH_AUTOSIZE, wxALIGN_LEFT,
                            wxCOL_RESIZABLE | wxCOL_REORDERABLE);
    }
    _colIdx.assign(CTRL_COL_COUNT, 0);
    for (size_t i = 0; i < CTRL_COL_COUNT; i++) {
        _colIdx[i] = ColIndex(CTRL_COLS[i].title);
    }

    {
        // Re-associate the view with a proxy so base-linked / inactive
        // controllers get the same row colours as the Setup tab list.
        auto* dv = _tree->GetDataView();
        auto* proxy = new CtrlAttrProxyModel(dv->GetModel(), _frame->GetOutputManager());
        dv->AssociateModel(proxy);
        proxy->DecRef(); // the view holds the remaining reference
    }

    // New columns default to unselected (hidden) the first time they appear;
    // once a user toggles visibility their choice persists like any other column.
    static const std::vector<std::string> DEFAULT_HIDDEN_CTRL_COLS = {
        "Auto Upload", "Full xLights Control", "Keep Channels", "Port Brightness", "Port Gamma", "Proxy"
    };
    InstallTreeListColumnVisibility(_tree, "LayoutControllerListColsHidden", DEFAULT_HIDDEN_CTRL_COLS);

    _tree->GetDataView()->EnableDragSource(wxDataFormat(wxDF_TEXT));
    _tree->GetDataView()->EnableDropTarget(wxDataFormat(wxDF_TEXT));
    _tree->GetDataView()->Bind(wxEVT_DATAVIEW_ITEM_BEGIN_DRAG, &ControllerListPanel::OnBeginDrag, this);
    _tree->GetDataView()->Bind(wxEVT_DATAVIEW_ITEM_DROP_POSSIBLE, &ControllerListPanel::OnDragPossible, this);
    _tree->GetDataView()->Bind(wxEVT_DATAVIEW_ITEM_DROP, &ControllerListPanel::OnDragDrop, this);
    _tree->GetDataView()->Bind(wxEVT_DATAVIEW_COLUMN_REORDERED, [this](wxDataViewEvent&) { SaveColumnOrder(); });


    _tree->Bind(wxEVT_TREELIST_SELECTION_CHANGED, &ControllerListPanel::OnSelectionChanged, this);
    _tree->Bind(wxEVT_TREELIST_ITEM_EXPANDING, &ControllerListPanel::OnItemExpanding, this);
    _tree->Bind(wxEVT_TREELIST_ITEM_ACTIVATED, &ControllerListPanel::OnItemActivated, this);
    _tree->GetView()->Bind(wxEVT_CHAR_HOOK, &ControllerListPanel::OnCharHook, this);
    // wxTreeListCtrl's internal wxDataViewCtrl fully consumes right-clicks to
    // generate wxEVT_DATAVIEW_ITEM_CONTEXT_MENU (re-published here as
    // wxEVT_TREELIST_ITEM_CONTEXT_MENU) without ever calling event.Skip(), so
    // a generic wxEVT_CONTEXT_MENU is never actually generated for this
    // control - bind the real handler to the event that fires. Binding it
    // directly on _tree also has it run (and stop propagation, since it
    // doesn't Skip()) before LayoutPanel's own event table entry for
    // EVT_TREELIST_ITEM_CONTEXT_MENU(wxID_ANY, ...), which would otherwise
    // pop up the model-tree menu on top of ours.
    _tree->Bind(wxEVT_TREELIST_ITEM_CONTEXT_MENU, &ControllerListPanel::OnContextMenu, this);

#ifdef wxHAS_GENERIC_DATAVIEWCTRL
    _tree->GetDataView()->GenericGetHeader()->Bind(wxEVT_HEADER_END_RESIZE, [this](wxHeaderCtrlEvent& event) {
        event.Skip();
        _draggedColumns.insert(event.GetColumn());
    });
    // A double click on the divider fits the column to its contents, so measure it again too
    _tree->GetDataView()->GenericGetHeader()->Bind(wxEVT_HEADER_SEPARATOR_DCLICK, [this](wxHeaderCtrlEvent& event) {
        event.Skip();
        _draggedColumns.erase(event.GetColumn());
    });
    // The generic control (Windows) has just scaled every width and made it fixed. That
    // suits a dragged width, but automatic ones were already measured at the new scaling.
    _tree->Bind(wxEVT_DPI_CHANGED, [this](wxDPIChangedEvent& event) {
        event.Skip();
        for (unsigned i = 0; i < _tree->GetColumnCount(); i++) {
            if (!_draggedColumns.count(i)) {
                _tree->SetColumnWidth(i, wxCOL_WIDTH_AUTOSIZE);
            }
        }
    });
#endif
}

int ControllerListPanel::ColIndex(const wxString& title) const {
    for (unsigned i = 0; i < _tree->GetColumnCount(); i++) {
        if (_tree->GetDataView()->GetColumn(i)->GetTitle() == title) {
            return (int)i;
        }
    }
    return -1;
}

void ControllerListPanel::SaveColumnOrder() {
    if (_tree == nullptr) return;
    wxString colOrder;
    for (size_t i = 0; i < _tree->GetColumnCount(); i++) {
        for (unsigned j = 0; j < _tree->GetColumnCount(); j++) {
            auto* col = _tree->GetDataView()->GetColumn(j);
            auto p = _tree->GetDataView()->GetColumnPosition(col);
            if (p == (int)i && col->GetTitle() != CTRL_COLS[0].title) {
                if (!colOrder.empty()) colOrder += ",";
                colOrder += col->GetTitle();
            }
        }
    }
    GetXLightsConfig()->Write("LayoutControllerListCols", colOrder);
}

void ControllerListPanel::UpdateControllerList() {
    wxStopWatch sw;
    auto selections = GetSelectedControllerNames();
    selections.splice(selections.end(), _selectionHiddenByFilter);

    std::set<std::string> expanded;
    for (wxTreeListItem item = _tree->GetFirstChild(_tree->GetRootItem()); item.IsOk(); item = _tree->GetNextSibling(item)) {
        if (_tree->IsExpanded(item)) {
            expanded.insert(_tree->GetItemText(item, 0).ToStdString());
        }
    }
    expanded.merge(_expandedHiddenByFilter);
    _expandedHiddenByFilter.clear();

    _rebuildingTree = true;
    _tree->Freeze();
    _tree->DeleteAllItems();
    wxTreeListItem root = _tree->GetRootItem();
    for (const auto& it : _frame->GetOutputManager()->GetControllers()) {
        if (!ControllerMatchesFilter(it)) {
            if (std::find(selections.begin(), selections.end(), it->GetName()) != selections.end()) {
                _selectionHiddenByFilter.push_back(it->GetName());
            }
            if (expanded.count(it->GetName())) {
                _expandedHiddenByFilter.insert(it->GetName());
            }
            continue;
        }
        int iconIndex = GetControllerIconIndex(it, _frame, _ledIcons);
        wxTreeListItem item = _tree->AppendItem(root, it->GetName(), iconIndex, iconIndex);
        for (size_t col = 1; col < CTRL_COL_COUNT; col++) {
            _tree->SetItemText(item, _colIdx[col], ControllerColumnLabel(it, CTRL_COLS[col].id, _frame));
        }
        wxTreeListItem ph = _tree->AppendItem(item, "loading...");
        _tree->SetItemData(ph, new CtrlRowData(CtrlRowData::Kind::Placeholder, it->GetName()));
        if (expanded.count(it->GetName())) {
            // Expand() does not fire ITEM_EXPANDING, so the ports have to be
            // built here. Each one constructs a UDController, which walks every
            // model — the cost scales with how many controllers the user left
            // expanded, hence the timing below.
            PopulatePorts(item);
            if (_tree->GetFirstChild(item).IsOk()) {
                _tree->Expand(item);
            }
        }
        if (std::find(selections.begin(), selections.end(), it->GetName()) != selections.end()) {
            _tree->Select(item);
        }
    }
    _tree->Thaw();
    _rebuildingTree = false;
    UpdateControllerProperties();
    UpdatePreviewHighlights();

    if (sw.Time() > 500) {
        spdlog::debug("        ControllerListPanel::UpdateControllerList took {}ms", sw.Time());
    }
}

void ControllerListPanel::OnItemExpanding(wxTreeListEvent& event) {
    wxTreeListItem item = event.GetItem();
    PopulatePorts(item);
    if (!_tree->GetFirstChild(item).IsOk()) {
        // No ports were added (controller has no configured/populated ports) -
        // there's nothing to expand into, and the placeholder that made the
        // item look expandable is gone, so cancel the expand rather than
        // letting the tree try to expand a now-childless item.
        event.Veto();
    }
}

void ControllerListPanel::PopulatePorts(wxTreeListItem ctrlItem) {
    PopulateControllerPorts(_tree, ctrlItem, _frame);
}

void ControllerListPanel::RefreshPingIndicator(const Controller* controller) {
    switch (ClassifyControllerPing(controller)) {
    case ControllerPingBucket::Green:
        _ledPing->SetBitmap(_ledPingBitmaps.green);
        break;
    case ControllerPingBucket::Red:
        _ledPing->SetBitmap(_ledPingBitmaps.red);
        break;
    default:
        _ledPing->SetBitmap(_ledPingBitmaps.gray);
        break;
    }
}

void ControllerListPanel::RefreshStatusColumn() {
    UpdateControllerObjectStatusColors();
    auto selectedController = GetFirstSelectedController();
    for (wxTreeListItem item = _tree->GetFirstChild(_tree->GetRootItem()); item.IsOk(); item = _tree->GetNextSibling(item)) {
        auto controller = _frame->GetOutputManager()->GetController(_tree->GetItemText(item, 0).ToStdString());
        if (controller != nullptr) {
            int iconIndex = GetControllerIconIndex(controller, _frame, _ledIcons);
            _tree->SetItemImage(item, iconIndex, iconIndex);
            if (controller == selectedController) {
                RefreshPingIndicator(controller);
            }
        }
    }
}

void ControllerListPanel::RefreshUploadStatus() {
    const int col = ColIndex(ControllerColumnTitle(UPLOAD_STATUS_COL));
    for (wxTreeListItem item = _tree->GetFirstChild(_tree->GetRootItem()); item.IsOk(); item = _tree->GetNextSibling(item)) {
        const wxString status = _frame->GetControllerUploadStatusLabel(_tree->GetItemText(item, 0).ToStdString());
        if (col >= 0 && _tree->GetItemText(item, col) != status) {
            _tree->SetItemText(item, col, status);
        }
    }
    auto* controller = GetFirstSelectedController();
    auto* p = _propGrid != nullptr ? _propGrid->GetProperty("UploadStatus") : nullptr;
    if (controller != nullptr && p != nullptr) {
        p->SetValue(wxString(_frame->GetControllerUploadStatusLabel(controller->GetName())));
    }
}

wxTreeListItem ControllerListPanel::TopLevelItem(wxTreeListItem item) const {
    while (item.IsOk() && _tree->GetItemParent(item).IsOk() &&
           _tree->GetItemParent(item) != _tree->GetRootItem()) {
        item = _tree->GetItemParent(item);
    }
    return item;
}

std::list<std::string> ControllerListPanel::GetSelectedControllerNames() const {
    std::list<std::string> res;
    wxTreeListItems items;
    _tree->GetSelections(items);
    for (const auto& it : items) {
        wxTreeListItem top = TopLevelItem(it);
        if (!top.IsOk()) continue;
        auto name = _tree->GetItemText(top, 0).ToStdString();
        if (std::find(res.begin(), res.end(), name) == res.end()) {
            res.push_back(name);
        }
    }
    return res;
}

Controller* ControllerListPanel::GetFirstSelectedController() const {
    auto names = GetSelectedControllerNames();
    if (names.empty()) return nullptr;
    return _frame->GetOutputManager()->GetController(names.front());
}

void ControllerListPanel::SelectController(const std::string& name, bool dropModelSelection) {
    for (wxTreeListItem item = _tree->GetFirstChild(_tree->GetRootItem()); item.IsOk(); item = _tree->GetNextSibling(item)) {
        if (_tree->GetItemText(item, 0) == name) {
            _tree->UnselectAll();
            _tree->Select(item);
            _tree->EnsureVisible(item);
            // Select() does not fire wxEVT_TREELIST_SELECTION_CHANGED, so callers
            // driving selection programmatically (e.g. clicking the controller's
            // box in the layout preview) would otherwise see the tree highlight
            // update but the property grid stay stale.
            ApplyTreeSelection(dropModelSelection);
            break;
        }
    }
}

bool ControllerListPanel::NetworkChangesAllowed() const {
    return !_frame->GetOutputManager()->IsOutputting() && !_frame->GetCurrentDir().empty() && !_frame->IsLayoutLocked();
}

wxString ControllerListPanel::NetworkChangesBlockedReason() const {
    if (_frame->IsLayoutLocked()) {
        return _frame->GetLayoutLockReason();
    }
    return "Properties cannot be edited when outputting to lights.";
}

void ControllerListPanel::OnControllerFilterCancelBtn(wxCommandEvent& event) {
    _controllerFilterCtrl->ChangeValue("");
    ApplyControllerFilter();
}

void ControllerListPanel::OnControllerFilterTextChanged(wxCommandEvent& event) {
    ApplyControllerFilter();
}

void ControllerListPanel::ApplyControllerFilter() {
    _controllerFilterDelay.Stop();
    const wxString text = _controllerFilterCtrl->GetValue().Trim();
    auto visible = [this] {
        std::vector<Controller*> controllers;
        for (Controller* c : _frame->GetOutputManager()->GetControllers()) {
            if (ControllerMatchesFilter(c)) controllers.push_back(c);
        }
        return controllers;
    };
    const auto before = visible();
    if (_controllerFilterString.IsEmpty()) {
        _unfilteredRows = LayoutUtils::GetTreeRowsInView(_tree);
        _unfilteredSelection = GetSelectedControllerNames();
    }
    _controllerFilterString = text;
    _controllerFilterQuery = wxFilterQuery(text);
    if (visible() == before) {
        return;
    }
    UpdateControllerList();

    if (text.IsEmpty()) {
        LayoutUtils::ShowTreeRows(_tree, _unfilteredRows);
    }
    const auto selected = GetSelectedControllerNames();
    const bool sameSelection = std::is_permutation(selected.begin(), selected.end(), _unfilteredSelection.begin(), _unfilteredSelection.end());
    if (!selected.empty() && (!text.IsEmpty() || !sameSelection)) {
        LayoutUtils::ShowTreeRows(_tree, { selected.front() });
    }
}

void ControllerListPanel::OnFullColumnsClick(wxCommandEvent& event) {
    ControllerFullColumnsDialog dlg(this, _frame);
    dlg.ShowModal();

    wxString lastSelected = dlg.GetLastSelectedController();
    if (!lastSelected.IsEmpty()) {
        SelectController(lastSelected.ToStdString());
    }
}

bool ControllerListPanel::ControllerMatchesFilter(const Controller* controller) const {
    if (_controllerFilterCtrl == nullptr || _controllerFilterString.IsEmpty()) return true;

    return _controllerFilterQuery.Matches(controller->GetName());
}

void ControllerListPanel::OnSelectionChanged(wxTreeListEvent& event) {
    if (_rebuildingTree) {
        // UpdateControllerList refreshes the properties and highlights itself.
        return;
    }
    ApplyTreeSelection(true);
}

void ControllerListPanel::ApplyTreeSelection(bool dropModelSelection) {
    _selectionHiddenByFilter.clear();
    // A model clicked in the preview on this page would otherwise stay selected
    // (with handles) next to the models the new row highlights.
    if (dropModelSelection && _layoutPanel->IsControllersPageActive()) {
        _layoutPanel->UnSelectModelsOnly();
    }
    UpdateControllerProperties();
    UpdatePreviewHighlights();
}

// Size / location for the placement box, appended to the controller properties
// so the box can be positioned numerically as well as by dragging - and so the
// numbers track a drag live (resetPropertyGrid routes here on this page).
// Removed again when the box is hidden, since they'd edit something invisible.
void ControllerListPanel::RefreshControllerPlacementProperties(ControllerObject* co) {
    if (_propGrid == nullptr) return;

    static const char* kPlacementKeys[] = {
        "LayoutShowLabel", "LayoutLabelSize", "Locked", "ModelX", "ModelY", "ModelZ",
        "ScaleX", "ScaleY", "ScaleZ", "RotateX", "RotateY", "RotateZ"
    };

    const bool want = (co != nullptr && co->GetVisibility() != ControllerObject::Visibility::Off);
    const bool have = (_propGrid->GetPropertyByName("ModelX") != nullptr);

    if (!want) {
        if (have) {
            for (const char* k : kPlacementKeys) {
                if (auto* prop = _propGrid->GetPropertyByName(k)) {
                    _propGrid->DeleteProperty(prop);
                }
            }
        }
        return;
    }

    if (!have) {
        auto* lbl = _propGrid->Append(new wxBoolProperty("Show Label", "LayoutShowLabel", co->GetShowLabel()));
        lbl->SetEditor("CheckBox");
        lbl->SetHelpString("Draws the controller name under its box in the preview.");
        auto* sz = _propGrid->Append(new wxIntProperty("Label Size (%)", "LayoutLabelSize", co->GetLabelSize()));
        sz->SetAttribute("Min", ControllerObject::MIN_LABEL_SIZE);
        sz->SetAttribute("Max", ControllerObject::MAX_LABEL_SIZE);
        sz->SetEditor("SpinCtrl");
        sz->SetHelpString("Size of the name label, as a percentage of the size that fits it to the box.");
        sz->Enable(co->GetShowLabel());
        // Base-reference overload - it dynamic_casts to the concrete location
        // internally; the typed ones are private.
        ScreenLocationPropertyHelper::AddSizeLocationProperties(co->GetObjectScreenLocation(), _propGrid);
        return;
    }

    // Already present - just refresh values so a drag updates them live.
    // Skip whichever field is being edited so typing isn't clobbered.
    const auto& loc = dynamic_cast<const BoxedScreenLocation&>(co->GetObjectScreenLocation());
    wxPGProperty* editing = _propGrid->GetSelection();
    auto setIf = [&](const char* key, double v) {
        auto* prop = _propGrid->GetPropertyByName(key);
        if (prop != nullptr && prop != editing) prop->SetValue(v);
    };
    if (auto* prop = _propGrid->GetPropertyByName("LayoutShowLabel"); prop != nullptr && prop != editing) {
        prop->SetValue(co->GetShowLabel());
    }
    if (auto* prop = _propGrid->GetPropertyByName("LayoutLabelSize"); prop != nullptr) {
        if (prop != editing) prop->SetValue(co->GetLabelSize());
        prop->Enable(co->GetShowLabel());
    }
    if (auto* prop = _propGrid->GetPropertyByName("Locked"); prop != nullptr && prop != editing) {
        prop->SetValue(loc.IsLocked());
    }
    setIf("ModelX", loc.GetWorldPos_X());
    setIf("ModelY", loc.GetWorldPos_Y());
    setIf("ModelZ", loc.GetWorldPos_Z());
    setIf("ScaleX", loc.GetScaleX());
    setIf("ScaleY", loc.GetScaleY());
    setIf("ScaleZ", loc.GetScaleZ());
    setIf("RotateX", loc.GetRotateX());
    setIf("RotateY", loc.GetRotateY());
    setIf("RotateZ", loc.GetRotateZ());
}

// Turning visibility on creates the placement box on demand - nothing is written
// to the rgbeffects file until the user asks for it, which is what keeps
// existing shows untouched. Turning it back Off keeps the object so the
// placement survives; only deleting the controller removes it.
void ControllerListPanel::SetControllerObjectVisibility(const std::string& controllerName, ControllerObject::Visibility vis) {
    auto* co = _frame->AllObjects.GetControllerObject(controllerName);
    if (co == nullptr) {
        if (vis == ControllerObject::Visibility::Off) {
            return;
        }
        co = _frame->AllObjects.CreateControllerObject(controllerName);
        if (co == nullptr) {
            return;
        }
        // Drop it in the middle of the preview so it is on screen to be dragged.
        if (auto* preview = _layoutPanel->GetMainPreview(); preview != nullptr) {
            int vw = 0;
            int vh = 0;
            preview->GetVirtualCanvasSize(vw, vh);
            if (vw > 0 && vh > 0) {
                co->GetObjectScreenLocation().SetPosition(vw / 2.0f, vh / 2.0f);
            }
        }
    }
    co->SetVisibility(vis);
    UpdateControllerObjectStatusColors();
    auto* omm = _frame->GetOutputModelManager();
    omm->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ControllerListPanel::SetControllerObjectVisibility");
    omm->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ControllerListPanel::SetControllerObjectVisibility");
}

// Core has no notion of pinging, so the tint is pushed in from here whenever
// the tree's own status indicators are refreshed.
void ControllerListPanel::UpdateControllerObjectStatusColors() {
    for (auto it = _frame->AllObjects.begin(); it != _frame->AllObjects.end(); ++it) {
        auto* co = dynamic_cast<ControllerObject*>(it->second);
        if (co == nullptr) {
            continue;
        }
        const Controller* c = _frame->GetOutputManager()->GetController(co->GetControllerName());
        switch (ClassifyControllerPing(c)) {
        case ControllerPingBucket::Green:
            co->SetStatusColor(xlColor(48, 120, 64));
            break;
        case ControllerPingBucket::Red:
            co->SetStatusColor(xlColor(140, 52, 52));
            break;
        default:
            co->SetStatusColor(xlColor(96, 96, 104));
            break;
        }
    }
}

void ControllerListPanel::ClearPreviewHighlights() {
    auto* preview = _layoutPanel->GetMainPreview();
    if (preview == nullptr) return;
    preview->ClearPortStringHighlights();
    _frame->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                                 "ControllerListPanel::ClearPreviewHighlights");
}

void ControllerListPanel::UpdatePreviewHighlights() {
    // The tree keeps its selection while another page is showing, and network
    // and model-list work rebuild it from there.
    if (!_layoutPanel->IsControllersPageActive()) {
        ClearPreviewHighlights();
        return;
    }
    auto* preview = _layoutPanel->GetMainPreview();
    if (preview == nullptr) return;
    preview->ClearPortStringHighlights();
    // A controller/port tree selection change supersedes the "Show Models Not
    // On Controller" highlight - otherwise the orange highlight lingers on
    // screen alongside whatever the newly-selected row highlights yellow.
    for (auto m : preview->GetModels()) {
        m->NotOnController = false;
    }

    auto highlightWholeModel = [&](Model* m) {
        if (m == nullptr) return;
        // Shadow models resolve to the model they shadow
        if (m->IsShadowModel()) {
            Model* main = _frame->AllModels[m->GetShadowModelFor()];
            if (main != nullptr) {
                preview->SetPortChannelHighlight(main, m->GetFirstChannel(), m->GetLastChannel());
            }
            return;
        }
        preview->SetPortChannelHighlight(m, m->GetFirstChannel(), m->GetLastChannel());
    };

    wxTreeListItems items;
    _tree->GetSelections(items);
    for (const auto& item : items) {
        auto* data = dynamic_cast<CtrlRowData*>(_tree->GetItemData(item));
        if (data == nullptr) {
            // Controller row: highlight every model on the controller
            auto ctrlName = _tree->GetItemText(item, 0).ToStdString();
            for (const auto& [name, model] : _frame->AllModels) {
                if (model->GetDisplayAs() == DisplayAsType::ModelGroup) continue;
                Controller* ctrl = model->GetController();
                if (ctrl == nullptr || ctrl->GetName() != ctrlName) continue;
                highlightWholeModel(model);
            }
        } else if (data->kind == CtrlRowData::Kind::Port) {
            // Port row: highlight each model row beneath it
            for (wxTreeListItem mi = _tree->GetFirstChild(item); mi.IsOk(); mi = _tree->GetNextSibling(mi)) {
                auto* md = dynamic_cast<CtrlRowData*>(_tree->GetItemData(mi));
                if (md != nullptr && md->kind == CtrlRowData::Kind::Model) {
                    HighlightModelRow(preview, md, _frame->AllModels);
                }
            }
        } else if (data->kind == CtrlRowData::Kind::Model) {
            HighlightModelRow(preview, data, _frame->AllModels);
        }
    }

    const auto selected = GetSelectedControllerNames();
    preview->SetControllerHighlights(std::set<std::string>(selected.begin(), selected.end()));
    _frame->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
                                                 "ControllerListPanel::UpdatePreviewHighlights");
}

void ControllerListPanel::OnItemActivated(wxTreeListEvent& event) {
    auto name = _tree->GetItemText(TopLevelItem(event.GetItem()), 0);
    auto controller = _frame->GetOutputManager()->GetController(name);
    if (wxGetKeyState(WXK_CONTROL) || wxGetKeyState(WXK_SHIFT)) {
        if (controller != nullptr && controller->GetIP() != "") {
            ::wxLaunchDefaultBrowser(controller->GetWebURL());
        }
    } else {
        if (!NetworkChangesAllowed()) {
            return;
        }
        if (controller != nullptr) {
            int usingip = _frame->GetOutputManager()->GetControllerCount(controller->GetType(), controller->GetColumn2Label());
            if (usingip == 1 && controller->CanVisualise()) {
                // The dialog holds this Controller for its whole modal loop; a show folder
                // change arriving in that loop (automation) would free it.
                xLightsFrame::SequenceBusyScope busy(_frame, "Controller Visualise");
                UDController cud(controller, _frame->GetOutputManager(), &_frame->AllModels, true);
                ControllerModelDialog dlg(_frame, &cud, &_frame->AllModels, controller);
                dlg.ShowModal();
            } else {
                DisplayError(name + " cannot be Visualised", this);
            }
        } else {
            DisplayError(name + " cannot find the controller", this);
        }
    }
}

void ControllerListPanel::OnContextMenu(wxTreeListEvent& event) {
    wxMenu mnu;
    std::string ethernet = "Insert E1.31/ArtNET/DDP";
    if (SpecialOptions::GetOption("xxx") == "true") {
        ethernet += "xxx";
    }

    std::vector<Controller*> selected;
    for (const auto& name : GetSelectedControllerNames()) {
        Controller* c = _frame->GetOutputManager()->GetController(name);
        if (c != nullptr) selected.push_back(c);
    }
    bool anyFromBase = std::any_of(selected.begin(), selected.end(), [](const Controller* c) { return c->IsFromBase(); });
    bool allFromBase = !selected.empty() && std::all_of(selected.begin(), selected.end(), [](const Controller* c) { return c->IsFromBase(); });
    
    bool allowed = NetworkChangesAllowed();
    bool canActivate = allowed && !selected.empty() && !anyFromBase;
    bool canUpload = allowed && selected.size() == 1 && selected.front()->SupportsUpload();

    mnu.Append(ID_CTRL_MNU_ADDETHERNET, ethernet)->Enable(allowed);
    mnu.Append(ID_CTRL_MNU_ADDNULL, "Insert NULL")->Enable(allowed);
    mnu.Append(ID_CTRL_MNU_ADDSERIAL, "Insert DMX/LOR/DLight/Renard")->Enable(allowed);
    mnu.Append(ID_CTRL_MNU_ACTIVE, "Activate")->Enable(canActivate);
    mnu.Append(ID_CTRL_MNU_ACTIVEXLIGHTS, "Activate in xLights Only")->Enable(canActivate);
    mnu.Append(ID_CTRL_MNU_INACTIVE, "Deactivate")->Enable(canActivate);
    mnu.Append(ID_CTRL_MNU_DELETE, "Delete")->Enable(allowed && !selected.empty());
    mnu.Append(ID_CTRL_MNU_UNLINKFROMBASE, "Unlink from Base Show Folder")->Enable(allowed && allFromBase);
    if (!_frame->GetOutputManager()->GetBaseShowDir().empty()) {
        mnu.Append(ID_CTRL_MNU_PROMOTETOBASE, "Promote to Base Show Folder")->Enable(allowed && !allFromBase && !selected.empty() && _frame->CanPromoteToBaseShowFolder());
    }
    {
        auto* visMenu = new wxMenu();
        const ControllerObject* co = selected.size() == 1
            ? _frame->AllObjects.GetControllerObject(selected.front()->GetName())
            : nullptr;
        const auto current = co != nullptr ? co->GetVisibility() : ControllerObject::Visibility::Off;
        const std::pair<long, const char*> items[] = {
            { ID_CTRL_MNU_LAYOUT_OFF,     "Off" },
            { ID_CTRL_MNU_LAYOUT_CTRLTAB, "Controller Tab Only" },
            { ID_CTRL_MNU_LAYOUT_LAYOUT,  "Layout Panel" },
            { ID_CTRL_MNU_LAYOUT_ALWAYS,  "Always" },
        };
        int idx = 0;
        for (const auto& [mid, label] : items) {
            wxMenuItem* mi = visMenu->Append(mid, label, wxEmptyString, wxITEM_CHECK);
            mi->Check(selected.size() == 1 && idx == (int)current);
            ++idx;
        }
        visMenu->Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&ControllerListPanel::OnPopup, nullptr, this);
        mnu.Append(wxID_ANY, "Show on Layout", visMenu)->Enable(!selected.empty());
    }
    bool isIpController = false;
    std::string targetIp;
    if (selected.size() == 1) {
        // Not resolved here: an unreachable hostname would stall the menu for the lookup timeout.
        targetIp = selected.front()->GetIP();
        isIpController = !targetIp.empty() && targetIp != "MULTICAST";
    }

    mnu.Append(ID_CTRL_MNU_UPLOADOUTPUT, "Upload Output")->Enable(canUpload);
    mnu.Append(ID_CTRL_MNU_FPP_CONNECT, "FPP Connect")->Enable(allowed && isIpController);

    mnu.AppendSeparator();
    wxMenu* sort = new wxMenu();
    sort->Append(ID_CTRL_MNU_SORT_NAME, "by Name")->Enable(allowed);
    sort->Append(ID_CTRL_MNU_SORT_ID, "by ID")->Enable(allowed);
    sort->Append(ID_CTRL_MNU_SORT_IP, "by IP")->Enable(allowed);
    sort->Append(ID_CTRL_MNU_SORT_FPP_PROXY, "by FPP Proxy")->Enable(allowed);
    sort->Append(ID_CTRL_MNU_SORT_VENDOR, "by Controller Model")->Enable(allowed);
    sort->Append(ID_CTRL_MNU_SORT_PROTOCOL, "by Controller Protocol")->Enable(allowed);
    mnu.AppendSubMenu(sort, "Sort");

    mnu.AppendSeparator();
    mnu.Append(ID_CTRL_MNU_EXPAND_ALL, "Expand All Controllers");
    mnu.Append(ID_CTRL_MNU_COLLAPSE_ALL, "Collapse All");

    mnu.Bind(wxEVT_MENU, &ControllerListPanel::OnPopup, this);
    PopupMenu(&mnu);
}

void ControllerListPanel::OnPopup(wxCommandEvent& event) {
    long id = event.GetId();
    if (id != ID_CTRL_MNU_EXPAND_ALL && id != ID_CTRL_MNU_COLLAPSE_ALL) {
        if (!NetworkChangesAllowed()) return;
    }
    auto* om = _frame->GetOutputManager();
    auto* omm = _frame->GetOutputModelManager();

    int insertAt = -1;
    {
        wxTreeListItems items;
        _tree->GetSelections(items);
        if (!items.empty()) {
            wxTreeListItem top = TopLevelItem(items.front());
            int idx = 0;
            for (wxTreeListItem it = _tree->GetFirstChild(_tree->GetRootItem()); it.IsOk(); it = _tree->GetNextSibling(it), idx++) {
                if (it == top) {
                    insertAt = idx;
                    break;
                }
            }
        }
    }

    auto queueStandardWork = [omm](const std::string& from, Controller* c = nullptr) {
        omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, from);
        omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANNELSCHANGE, from);
        omm->AddASAPWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST, from, nullptr, c);
        omm->AddLayoutTabWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, from);
    };

    if (id == ID_CTRL_MNU_ADDSERIAL) {
        auto c = new ControllerSerial(om);
        om->AddController(c, insertAt);
        queueStandardWork("ControllerListPanel:ADDSERIAL", c);
    } else if (id == ID_CTRL_MNU_ADDETHERNET) {
        auto c = new ControllerEthernet(om);
        om->AddController(c, insertAt);
        queueStandardWork("ControllerListPanel:ADDETHERNET", c);
    } else if (id == ID_CTRL_MNU_ADDNULL) {
        auto c = new ControllerNull(om);
        om->AddController(c, insertAt);
        queueStandardWork("ControllerListPanel:ADDNULL", c);
    } else if (id == ID_CTRL_MNU_ACTIVE) {
        ActivateSelectedControllers("Active");
        queueStandardWork("ControllerListPanel:ACTIVE");
    } else if (id == ID_CTRL_MNU_ACTIVEXLIGHTS) {
        ActivateSelectedControllers("xLights Only");
        queueStandardWork("ControllerListPanel:ACTIVEXLIGHTS");
    } else if (id == ID_CTRL_MNU_INACTIVE) {
        ActivateSelectedControllers("Inactive");
        queueStandardWork("ControllerListPanel:INACTIVE");
    } else if (id == ID_CTRL_MNU_DELETE) {
        DeleteSelectedControllers();
    } else if (id >= ID_CTRL_MNU_LAYOUT_OFF && id <= ID_CTRL_MNU_LAYOUT_ALWAYS) {
        const auto vis = (ControllerObject::Visibility)(id - ID_CTRL_MNU_LAYOUT_OFF);
        for (const auto& name : GetSelectedControllerNames()) {
            SetControllerObjectVisibility(name, vis);
        }
        UpdateControllerProperties();
    } else if (id == ID_CTRL_MNU_PROMOTETOBASE) {
        auto names = GetSelectedControllerNames();
        _frame->PromoteToBaseShowFolder({ names.begin(), names.end() }, {}, {});
    } else if (id == ID_CTRL_MNU_UNLINKFROMBASE) {
        UnlinkSelectedControllers();
        omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel:UNLINK");
        omm->AddASAPWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST, "ControllerListPanel:UNLINK");
    } else if (id == ID_CTRL_MNU_UPLOADOUTPUT) {
        auto names = GetSelectedControllerNames();
        if (!names.empty()) {
            _frame->UploadControllerOutput(_frame->GetOutputManager()->GetController(names.front()));
            UpdateControllerProperties();
        }
    } else if (id == ID_CTRL_MNU_FPP_CONNECT) {
        auto names = GetSelectedControllerNames();
        if (!names.empty()) {
            Controller* c = om->GetController(names.front());
            if (c != nullptr) {
                std::string targetIp = c->GetResolvedIP(true);
                if (targetIp.empty()) {
                    targetIp = c->GetIP();
                }
                if (!targetIp.empty() && targetIp != "MULTICAST" && !_frame->RefuseIfCollabHostOnly("upload to controllers", this)) {
                    _layoutPanel->UnSelectAllModels();
                    _frame->RecalcModels();

                    _frame->OfferSaveBeforeUpload(_frame);

                    FPPConnectDialog dlg(_frame, _frame->GetOutputManager(), targetIp);
                    dlg.ShowModal();
                }
            }
        }
    } else if (id == ID_CTRL_MNU_SORT_NAME) {
        om->SortControllersbyName();
        queueStandardWork("ControllerListPanel:SORT_NAME");
    } else if (id == ID_CTRL_MNU_SORT_ID) {
        om->SortControllersbyID();
        queueStandardWork("ControllerListPanel:SORT_ID");
    } else if (id == ID_CTRL_MNU_SORT_IP) {
        om->SortControllersbyIP();
        queueStandardWork("ControllerListPanel:SORT_IP");
    } else if (id == ID_CTRL_MNU_SORT_FPP_PROXY) {
        om->SortControllersbyFPPProxy();
        queueStandardWork("ControllerListPanel:SORT_FPP_PROXY");
    } else if (id == ID_CTRL_MNU_SORT_VENDOR) {
        om->SortControllersbyModel();
        queueStandardWork("ControllerListPanel:SORT_VENDOR");
    } else if (id == ID_CTRL_MNU_SORT_PROTOCOL) {
        om->SortControllersbyProtocal();
        queueStandardWork("ControllerListPanel:SORT_PROTOCOL");
    } else if (id == ID_CTRL_MNU_EXPAND_ALL) {
        ExpandAllControllers();
    } else if (id == ID_CTRL_MNU_COLLAPSE_ALL) {
        CollapseAll();
    }
}

void ControllerListPanel::ActivateSelectedControllers(const std::string& active) {
    for (const auto& name : GetSelectedControllerNames()) {
        auto c = _frame->GetOutputManager()->GetController(name);
        if (c != nullptr) {
            c->SetActive(active);
        }
    }
}

void ControllerListPanel::UnlinkSelectedControllers() {
    bool objectsChanged = false;
    for (const auto& name : GetSelectedControllerNames()) {
        auto c = _frame->GetOutputManager()->GetController(name);
        if (c != nullptr) {
            c->SetFromBase(false);
        }
        // The placement box unlinks with its controller. Otherwise it stays
        // FromBase and the next merge snaps it back to the base folder's
        // position, undoing wherever the user put it - the exact thing they
        // unlinked to prevent.
        auto* co = _frame->AllObjects.GetControllerObject(name);
        if (co != nullptr && co->IsFromBase()) {
            co->SetFromBase(false);
            objectsChanged = true;
        }
    }
    if (objectsChanged) {
        _frame->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ControllerListPanel::UnlinkSelectedControllers");
    }
}

void ControllerListPanel::DeleteSelectedControllers() {
    if (!NetworkChangesAllowed()) return;
    auto todel = GetSelectedControllerNames();
    if (todel.empty()) return;
    auto msg = wxString::Format("Are you sure you want to delete %d controllers.", (int)todel.size());
    if (wxMessageBox(msg, "Delete controller(s)", wxYES_NO) != wxYES) return;
    _frame->waitForPingsToComplete();
    _frame->AbortRender();
    for (const auto& it : todel) {
        if (_frame->AllObjects.GetControllerObject(it) != nullptr) {
            _layoutPanel->UnSelectAllModels(false);
            break;
        }
    }
    bool objectsChanged = false;
    for (const auto& it : todel) {
        _frame->AllModels.DeleteController(it);
        _frame->GetOutputManager()->DeleteController(it);
        objectsChanged |= _frame->AllObjects.DeleteControllerObject(it);
    }
    auto* omm = _frame->GetOutputModelManager();
    if (objectsChanged) {
        omm->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ControllerListPanel:DELETE-object");
        omm->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ControllerListPanel:DELETE-object");
    }
    omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel:DELETE");
    omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANNELSCHANGE, "ControllerListPanel:DELETE");
    omm->AddASAPWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST, "ControllerListPanel:DELETE");
    omm->AddLayoutTabWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "ControllerListPanel:DELETE");
}

void ControllerListPanel::OnBeginDrag(wxDataViewEvent& event) {
    if (!NetworkChangesAllowed()) { event.Veto(); return; }
    auto names = GetSelectedControllerNames();
    // if the drag started on a row outside the selection, drag just that row
    auto dragged = DataViewTopLevelName(event.GetModel(), event.GetItem());
    if (dragged.empty()) { event.Veto(); return; }
    if (std::find(names.begin(), names.end(), dragged) == names.end()) {
        names = { dragged };
    }
    wxString payload = CTRL_DRAG_PREFIX;
    for (const auto& n : names) {
        if (payload != CTRL_DRAG_PREFIX) payload += "|";
        payload += n;
    }
    event.SetDataObject(new wxTextDataObject(payload));
    event.SetDragFlags(wxDrag_DefaultMove);
}

void ControllerListPanel::OnDragPossible(wxDataViewEvent& event) {
#ifdef __WXOSX__
    if (event.GetProposedDropIndex() != -1) return; // same kludge as xLightsImportChannelMapDialog
#endif
    event.Allow();
    event.SetDropEffect(wxDragMove);
}

void ControllerListPanel::OnDragDrop(wxDataViewEvent& event) {
    auto* obj = dynamic_cast<wxTextDataObject*>(event.GetDataObject());
    if (obj == nullptr) {
        if (auto* comp = dynamic_cast<wxDataObjectComposite*>(event.GetDataObject())) {
            obj = (wxTextDataObject*)comp->GetObject(wxDF_TEXT);
        }
    }
    if (obj == nullptr) return;
    wxString txt = obj->GetText();
    // OSX drag drop can prepend a unicode BOM (see xLightsImportChannelMapDialog::OnDragDrop)
    int at = txt.Find(CTRL_DRAG_PREFIX);
    if (at == wxNOT_FOUND) return;
    txt = txt.Mid(at + wxStrlen(CTRL_DRAG_PREFIX));

    std::list<std::string> names;
    for (const auto& n : wxSplit(txt, '|')) {
        if (!n.empty()) names.push_back(n.ToStdString());
    }
    if (names.empty() || !NetworkChangesAllowed()) return;

    auto* om = _frame->GetOutputManager();

    // Desired final order: current order minus dragged, dragged block inserted at the target row
    std::vector<Controller*> dragged;
    std::vector<Controller*> rest;
    for (auto* c : om->GetControllers()) {
        if (std::find(names.begin(), names.end(), c->GetName()) != names.end()) {
            dragged.push_back(c);
        } else {
            rest.push_back(c);
        }
    }
    if (dragged.empty()) return;

    auto targetName = DataViewTopLevelName(event.GetModel(), event.GetItem());
    size_t insertAt = rest.size(); // empty space → move to end
    if (!targetName.empty()) {
        if (targetName == dragged.front()->GetName()) return; // dropped on itself
        for (size_t i = 0; i < rest.size(); i++) {
            if (rest[i]->GetName() == targetName) { insertAt = i; break; }
        }
        // dragging downward drops BELOW the target row, upward drops ABOVE it
        int oldIdx = om->GetControllerIndex(dragged.front());
        int tgtIdx = om->GetControllerIndex(om->GetController(targetName));
        if (tgtIdx > oldIdx && insertAt < rest.size()) insertAt++;
    }

    std::vector<Controller*> desired(rest.begin(), rest.begin() + insertAt);
    desired.insert(desired.end(), dragged.begin(), dragged.end());
    desired.insert(desired.end(), rest.begin() + insertAt, rest.end());
    for (size_t i = 0; i < desired.size(); i++) {
        om->MoveController(desired[i], (int)i);
    }

    auto* omm = _frame->GetOutputModelManager();
    omm->AddImmediateWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel::Drop");
    omm->AddImmediateWork(OutputModelManager::WORK_NETWORK_CHANNELSCHANGE, "ControllerListPanel::Drop");
    omm->AddImmediateWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST, "ControllerListPanel::Drop");
    omm->AddLayoutTabWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "ControllerListPanel::Drop");
}

void ControllerListPanel::OnCharHook(wxKeyEvent& event) {
    if (event.GetKeyCode() == WXK_DELETE || event.GetKeyCode() == WXK_BACK) {
        DeleteSelectedControllers();
    } else if (event.GetKeyCode() == 'A' && (event.ControlDown() || event.CmdDown())) {
        _tree->SelectAll();
    } else {
        event.Skip();
    }
}

wxSizer* ControllerListPanel::CreateGlobalButtons() {
    WidthFirstWrapSizer* buttonSizer = new WidthFirstWrapSizer();

    _btnAddController = new wxButton(this, wxID_ANY, "Add", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    _btnAddController->SetToolTip("Add Controller");
    _btnAddController->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (!NetworkChangesAllowed()) return;
        wxMenu mnu;
        std::string ethernet = "Add E1.31/ArtNET/DDP";
        if (SpecialOptions::GetOption("xxx") == "true") {
            ethernet += "xxx";
        }
        mnu.Append(ID_CTRL_MNU_ADDETHERNET, ethernet);
        mnu.Append(ID_CTRL_MNU_ADDNULL, "Add NULL");
        mnu.Append(ID_CTRL_MNU_ADDSERIAL, "Add DMX/LOR/DLight/Renard");

        mnu.Bind(wxEVT_MENU, &ControllerListPanel::OnPopup, this);
        _btnAddController->PopupMenu(&mnu);
    });
    _btnDiscover = new wxButton(this, wxID_ANY, "Discover", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    _btnDiscover->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) {
        if (!NetworkChangesAllowed()) return;
        _frame->OnButtonDiscoverClick(e);
    });
    _btnFPPConnect = new wxButton(this, wxID_ANY, "FPP Connect", wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
    _btnFPPConnect->Bind(wxEVT_BUTTON, [this](wxCommandEvent& e) {
        if (!NetworkChangesAllowed()) return;
        _frame->OnMenuItem_FPP_ConnectSelected(e);
    });
    for (wxButton* b : { _btnAddController, _btnDiscover, _btnFPPConnect }) {
        buttonSizer->Add(b, 0, wxALL, FromDIP(2));
    }
    return buttonSizer;
}

void ControllerListPanel::UpdateNoSelectionHint() {
    wxString hint;
    if (!_frame->GetOutputManager()->GetControllers().empty()) {
        hint = "No controller selected. Pick a controller in the list to see its properties, "
               "channel range and assigned models. ";
    } else {
        hint = "No controllers yet. ";
        if (NetworkChangesAllowed()) {
            hint += "Discover finds controllers that are switched on and in the same network, or use Add. ";
        }
        hint += "You can design a show without one. ";
    }
    hint += "The settings below apply to all controllers.";

    // wxStaticText::Wrap() does nothing when the width is the same as last time,
    // which left the text on one line after a change of height only.
    struct : wxTextWrapper {
        wxString text;
        void OnOutputLine(const wxString& line) override { text += line; }
        void OnNewLine() override { text += '\n'; }
    } wrapped;
    wrapped.Wrap(_noSelectionHint, hint, std::max(FromDIP(80), _propsPanel->GetClientSize().GetWidth() - 2 * FromDIP(HINT_BORDER)));
    _noSelectionHint->SetLabel(wrapped.text);
    _noSelectionHint->InvalidateBestSize();
}

wxWindow* ControllerListPanel::CreatePropertiesPanel(wxWindow* parent) {
    // Clicking a property must not move another one under the mouse.
    class PropsPanel : public wxScrolledWindow {
    public:
        using wxScrolledWindow::wxScrolledWindow;

    protected:
        bool ShouldScrollToChildOnFocus(wxWindow* child) override {
            if (!wxGetMouseState().ButtonIsDown(wxMOUSE_BTN_ANY)) {
                return true;
            }
            for (; child != nullptr && child != this; child = child->GetParent()) {
                if (dynamic_cast<wxPropertyGrid*>(child) != nullptr) {
                    return false;
                }
            }
            return true;
        }
    };
    _propsPanel = new PropsPanel(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL);
    _propsPanel->SetScrollRate(0, FromDIP(5));
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);

    _noSelectionHint = new wxStaticText(_propsPanel, wxID_ANY, "");
    _noSelectionHint->SetMinSize(FromDIP(wxSize(50, -1)));
    _propsPanel->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
        if (_noSelectionHint->IsShown()) {
            UpdateNoSelectionHint();
        }
        _propsPanel->InvalidateBestSize();
        e.Skip();
    });

    WidthFirstWrapSizer* buttonSizer = new WidthFirstWrapSizer();

    _ledPingBitmaps = CreateControllerLedBitmaps(20);
    _ledPing = new wxStaticBitmap(_propsPanel, wxID_ANY, _ledPingBitmaps.gray, wxDefaultPosition, FromDIP(wxSize(20, 20)));
    _ledPing->Disable();
    _ledPing->SetToolTip("Controller status - click to check now");
    _ledPing->Bind(wxEVT_LEFT_UP, [this](wxMouseEvent& e) {
        _frame->PingControllerAsync(GetFirstSelectedController());
        e.Skip();
    });
    buttonSizer->Add(_ledPing, 0, wxALL | wxALIGN_CENTER_VERTICAL, FromDIP(4));

    _btnVisualise = new wxButton(_propsPanel, wxID_ANY, "Visualise");
    _btnUploadInput = new wxButton(_propsPanel, wxID_ANY, "Upload Input");
    _btnUploadOutput = new wxButton(_propsPanel, wxID_ANY, "Upload Output");
    _btnOpen = new wxButton(_propsPanel, wxID_ANY, "Open");
    _btnOpenProxy = new wxButton(_propsPanel, wxID_ANY, "Open Proxy");
    for (wxButton* b : { _btnVisualise, _btnUploadInput, _btnUploadOutput, _btnOpen, _btnOpenProxy }) {
        buttonSizer->Add(b, 0, wxALL, FromDIP(2));
        b->Enable(false);
    }
    topSizer->Add(buttonSizer, 0, wxEXPAND | wxALL, FromDIP(WRAP_ROW_BORDER));

    topSizer->Add(_noSelectionHint, 0, wxEXPAND | wxALL, FromDIP(HINT_BORDER));

    _propGrid = new xlPropertyGrid(_propsPanel, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                   wxPG_SPLITTER_AUTO_CENTER | wxPG_DEFAULT_STYLE);
    _propGrid->SetExtraStyle(wxWS_EX_PROCESS_IDLE | wxPG_EX_HELP_AS_TOOLTIPS);
    _propGrid->SetValidationFailureBehavior(wxPGVFBFlags::MarkCell | wxPGVFBFlags::Beep);
    _propGrid->AddActionTrigger(wxPGKeyboardAction::NextProperty, WXK_RETURN);
    _propGrid->DedicateKey(WXK_RETURN);
    _propGrid->AddActionTrigger(wxPGKeyboardAction::NextProperty, WXK_TAB);
    _propGrid->DedicateKey(WXK_TAB);
    _propGrid->Bind(wxEVT_PG_CHANGED, &ControllerListPanel::OnControllerPropertyGridChange, this);
    _propGrid->Bind(wxEVT_PG_ITEM_COLLAPSED, &ControllerListPanel::OnControllerPropertyGridCollapsed, this);
    _propGrid->Bind(wxEVT_PG_ITEM_EXPANDED, &ControllerListPanel::OnControllerPropertyGridExpanded, this);
    _propGrid->SetMinSize(FromDIP(wxSize(50, 120)));
    topSizer->Add(_propGrid, 1, wxEXPAND | wxALL, FromDIP(2));

    _propsPanel->SetSizer(topSizer);

    _btnVisualise->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (!NetworkChangesAllowed()) return;
        auto controller = GetFirstSelectedController();
        if (controller != nullptr) {
            // The dialog holds this Controller for its whole modal loop; a show folder
            // change arriving in that loop (automation) would free it.
            xLightsFrame::SequenceBusyScope busy(_frame, "Controller Visualise");
            UDController cud(controller, _frame->GetOutputManager(), &_frame->AllModels, true);
            ControllerModelDialog dlg(_frame, &cud, &_frame->AllModels, controller);
            dlg.ShowModal();
        }
    });
    _btnUploadInput->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (!NetworkChangesAllowed()) return;
        auto names = GetSelectedControllerNames();
        if (!names.empty()) {
            _frame->UploadControllerInput(_frame->GetOutputManager()->GetController(names.front()));
            UpdateControllerProperties();
        }
    });
    _btnUploadOutput->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        if (!NetworkChangesAllowed()) return;
        auto names = GetSelectedControllerNames();
        if (!names.empty()) {
            _frame->UploadControllerOutput(_frame->GetOutputManager()->GetController(names.front()));
            UpdateControllerProperties();
        }
    });
    _btnOpen->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        auto controller = GetFirstSelectedController();
        if (controller != nullptr && controller->GetIP() != "") {
            ::wxLaunchDefaultBrowser(controller->GetWebURL());
        }
    });
    _btnOpenProxy->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        auto controller = GetFirstSelectedController();
        if (controller != nullptr && controller->GetFPPProxy() != "") {
            ::wxLaunchDefaultBrowser("http://" + ip_utils::WebHost(controller->GetFPPProxy()));
        } else if (_frame->GetOutputManager()->GetGlobalFPPProxy() != "") {
            ::wxLaunchDefaultBrowser("http://" + ip_utils::WebHost(_frame->GetOutputManager()->GetGlobalFPPProxy()));
        }
    });

    return _propsPanel;
}

void ControllerListPanel::UpdateControllerProperties() {
    if (_propGrid == nullptr) return;

    std::list<wxPGProperty*> expandProperties;
    auto* om = _frame->GetOutputManager();

    _propGrid->Freeze();
    auto save = _propGrid->SaveEditableState();
    wxString selProp = "";
    if (_propGrid->GetSelection() != nullptr) {
        selProp = _propGrid->GetSelection()->GetName();
    }

    auto selections = GetSelectedControllerNames();

    _btnFPPConnect->Enable(NetworkChangesAllowed());
    _btnDiscover->Enable(NetworkChangesAllowed());
    _btnAddController->Enable(NetworkChangesAllowed());

    bool haveController = selections.size() == 1 && om->GetController(selections.front()) != nullptr;
    wxSizer* sizer = _propsPanel->GetSizer();
    if (!haveController) {
        UpdateNoSelectionHint();
        sizer->Show(_noSelectionHint, true);
    } else {
        sizer->Show(_noSelectionHint, false);
    }
    sizer->Show(_propGrid, true);
    _propsPanel->FitInside();

    if (!haveController) {
        _adapter.reset();
        _propGrid->Clear();
        _ledPing->Disable();
        _ledPing->SetBitmap(_ledPingBitmaps.gray);
        _btnVisualise->Enable(false);
        _btnUploadInput->Show(_frame->GetLinkedControllerUpload() == "None");
        _btnUploadInput->Enable(false);
        _btnUploadOutput->Enable(false);
        _btnOpen->Enable(false);
        bool showOpenProxy = (om->GetGlobalFPPProxy() != "");
        _btnOpenProxy->Show(showOpenProxy);
        _btnOpenProxy->Enable(showOpenProxy);

        wxPGProperty* p = _propGrid->Append(new wxBoolProperty("Controller Sync", "ControllerSync", _frame->E131Sync()));
        p->SetEditor("CheckBox");
        p->SetHelpString("Sends a sync packet at the end of each frame for controllers to synchronise light change to. Supported by E1.31, ArtNET and ZCPP. Controller support varies.");

        if (_frame->E131Sync()) {
            p = _propGrid->Append(new wxUIntProperty("E1.31 Sync Universe", "E131SyncUniverse", om->GetSyncUniverse()));
            p->SetAttribute("Min", 0);
            p->SetAttribute("Max", 64000);
            p->SetEditor("SpinCtrl");
        }
        p = _propGrid->Append(new wxUIntProperty("Max Duplicate Frames To Suppress", "MaxSuppressFrames", om->GetSuppressFrames()));
        p->SetAttribute("Min", 0);
        p->SetAttribute("Max", 1000);
        p->SetEditor("SpinCtrl");

        auto const ips = ip_utils::GetLocalIPs();
        wxPGChoices choices;
        int val = 0;
        choices.Add("");
        for (const auto& it : ips) {
            if (it == om->GetGlobalForceLocalIP()) val = choices.GetCount();
            choices.Add(it);
        }
        _propGrid->Append(new wxEnumProperty("Global Force Local IP", "ForceLocalIP", choices, val));
        _propGrid->Append(new wxStringProperty("Global FPP Proxy", "GlobalFPPProxy", om->GetGlobalFPPProxy()));

        if (!NetworkChangesAllowed()) {
            _propGrid->SetToolTip(NetworkChangesBlockedReason());
            auto it = _propGrid->GetIterator(wxPG_ITERATE_ALL, nullptr);
            while (!it.AtEnd()) {
                auto* prop = it.GetProperty();
                prop->Enable(false);
                prop->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
                it.Next(true);
            }
        } else {
            _propGrid->UnsetToolTip();
        }
    } else {
        auto controller = om->GetController(selections.front());
        if (controller != nullptr) {
            int usingip = om->GetControllerCount(controller->GetType(), controller->GetColumn2Label());

            _ledPing->Enable();
            RefreshPingIndicator(controller);
            _frame->PingControllerAsync(controller);

            bool allowed = NetworkChangesAllowed();
            _btnVisualise->Enable(allowed && usingip == 1 && controller->CanVisualise());

            auto eth = dynamic_cast<ControllerEthernet*>(controller);
            auto caps = _frame->GetControllerCaps(selections.front());
            bool showUploadInput = (_frame->GetLinkedControllerUpload() == "None");
            _btnUploadInput->Show(showUploadInput);
            if (showUploadInput) {
                bool supportsInputUpload = allowed && (caps != nullptr && caps->SupportsUpload() && usingip == 1 &&
                                            caps->SupportsInputOnlyUpload() &&
                                            (eth == nullptr || ((eth->GetProtocol() != OUTPUT_DDP || caps->NeedsDDPInputUpload()) && eth->GetProtocol() != OUTPUT_ZCPP)));
                _btnUploadInput->Enable(supportsInputUpload);
            } else {
                _btnUploadInput->Enable(false);
            }

            _btnUploadOutput->Enable(allowed && usingip == 1 && _frame->ControllerSupportsOutputUpload(controller));
            _btnOpen->Enable(eth != nullptr && eth->GetIP() != "MULTICAST" && eth->GetIP() != "" && (caps == nullptr || !caps->NoWebUI()));

            // Whether to show "Open Proxy" only depends on whether a proxy is configured, not
            // whether it currently resolves/responds - checking reachability here would mean
            // resolving the hostname on every selection change, which blocks the UI thread for
            // the full DNS/mDNS timeout (multiple seconds) whenever the proxy is unreachable
            // (see https://github.com/xLightsSequencer/xLights/issues/6852). The button's own
            // click handler resolves the proxy address at click time instead.
            bool showOpenProxy = !controller->GetControllerFPPProxy().empty() ||
                                  (om->GetGlobalFPPProxy() != "" && (eth == nullptr || eth->GetIP() != om->GetGlobalFPPProxy()));
            _btnOpenProxy->Show(showOpenProxy);
            _btnOpenProxy->Enable(showOpenProxy);

            if (!_adapter || _adapter->GetController() != controller || _adapter->NeedsRebuild()) {
                _propGrid->Clear();
                _adapter = ControllerPropertyManager::CreateAdapter(*controller);
                _adapter->AddProperties(_propGrid, &_frame->AllModels, expandProperties);
            }
            if (_adapter) {
                _adapter->UpdateProperties(_propGrid, &_frame->AllModels, expandProperties, _frame->GetOutputModelManager());
            }
            {
                auto* config = GetXLightsConfig();
                auto ctrlName = controller->GetName();

                wxPGProperty* p = _propGrid->GetProperty("LastInputUpload");
                if (!p) {
                    p = _propGrid->AppendIn(_propGrid->GetRoot(), new wxStringProperty("Last Input Upload", "LastInputUpload", "Never"));
                }
                p->ChangeFlag(wxPGFlags::ReadOnly, true);
                p->SetTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
                wxString ts;
                if (!config->Read(MakeControllerTimestampKey("LastInputUpload", ctrlName, _frame->GetShowDirectory()), &ts)) ts = "Never";
                p->SetValue(ts);

                p = _propGrid->GetProperty("LastOutputUpload");
                if (!p) {
                    p = _propGrid->AppendIn(_propGrid->GetRoot(), new wxStringProperty("Last Output Upload", "LastOutputUpload", "Never"));
                }
                p->ChangeFlag(wxPGFlags::ReadOnly, true);
                p->SetTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
                if (!config->Read(MakeControllerTimestampKey("LastOutputUpload", ctrlName, _frame->GetShowDirectory()), &ts)) ts = "Never";
                p->SetValue(ts);

                p = _propGrid->GetProperty("UploadStatus");
                if (!p) {
                    p = _propGrid->AppendIn(_propGrid->GetRoot(), new wxStringProperty("Upload Status", "UploadStatus", ""));
                    p->SetHelpString("Whether the layout or the controller's settings changed since the last upload to it. "
                                     "FPP, WLED, Falcon, Genius, ESPixelStick V4 and ILightThat controllers are also read now and then while this list is open and the lights are off, to see changes made on the controller itself.");
                }
                p->ChangeFlag(wxPGFlags::ReadOnly, true);
                p->SetTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
                p->SetValue(wxString(_frame->GetControllerUploadStatusLabel(ctrlName)));
            }

            {
                // Layout placement lives in the rgbeffects file, not on the
                // Controller, so it is appended here rather than in the adapter
                // (which only has the Controller).
                wxPGProperty* p = _propGrid->GetProperty("LayoutVisibility");
                if (!p) {
                    wxPGChoices vis;
                    vis.Add("Off");
                    vis.Add("Controller Tab Only");
                    vis.Add("Layout Panel");
                    vis.Add("Always");
                    p = _propGrid->AppendIn(_propGrid->GetRoot(), new wxEnumProperty("Show on Layout", "LayoutVisibility", vis, 0));
                    p->SetHelpString("Shows this controller as a movable box in the layout preview so you can place it where it physically sits. "
                                     "Controller Tab Only shows it while this tab is selected; Layout Panel shows it anywhere in the layout editor "
                                     "but not during playback; Always shows it everywhere.");
                }
                auto* co = _frame->AllObjects.GetControllerObject(controller->GetName());
                p->SetValue((int)(co != nullptr ? co->GetVisibility() : ControllerObject::Visibility::Off));
                RefreshControllerPlacementProperties(co);
            }

            if (controller->IsFromBase() || !allowed) {
                if (controller->IsFromBase()) {
                    _propGrid->SetToolTip("This controller comes from the base folder and its properties cannot be edited.");
                } else {
                    _propGrid->SetToolTip(NetworkChangesBlockedReason());
                }
                auto it = _propGrid->GetIterator(wxPG_ITERATE_ALL, nullptr);
                while (!it.AtEnd()) {
                    auto* p = it.GetProperty();
                    p->Enable(false);
                    p->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE));
                    if (p->GetValue().GetType() == "bool") {
                        p->SetEditor("Choice");
                    }
                    it.Next(true);
                }
            } else {
                _propGrid->UnsetToolTip();
                auto it = _propGrid->GetIterator(wxPG_ITERATE_ALL, nullptr);
                while (!it.AtEnd()) {
                    auto* p = it.GetProperty();
                    p->Enable(true);
                    p->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX));
                    if (p->GetValue().GetType() == "bool") {
                        p->SetEditor("CheckBox");
                    }
                    it.Next(true);
                }
            }
        }
    }

    _propGrid->RestoreEditableState(save);
    if (selProp != "") {
        auto p = _propGrid->GetPropertyByName(selProp);
        if (p != nullptr) _propGrid->EnsureVisible(p);
    }

    if (_adapter && _propGrid->GetPropertyByName("ControllerName") != nullptr) {
        _adapter->ValidateProperties(om, _propGrid);
    }

    _propGrid->Thaw();

    if (expandProperties.size() > 0) {
        for (const auto& it : expandProperties) {
            it->SetExpanded(true);
        }
        _propGrid->Freeze();
        expandProperties.front()->Hide(true);
        expandProperties.front()->Hide(false);
        _propGrid->Thaw();
    }
    if (_propsPanel != nullptr) {
        _propsPanel->InvalidateBestSize();
        _propsPanel->FitInside();
    }
}

void ControllerListPanel::OnControllerPropertyGridCollapsed(wxPropertyGridEvent& event) {
    if (GetSelectedControllerNames().size() == 1 && _adapter) {
        _adapter->HandleExpanded(event, false);
        _frame->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel::OnControllerPropertyGridCollapsed");
    }
}

void ControllerListPanel::OnControllerPropertyGridExpanded(wxPropertyGridEvent& event) {
    if (GetSelectedControllerNames().size() == 1 && _adapter) {
        _adapter->HandleExpanded(event, true);
        _frame->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel::OnControllerPropertyGridExpanded");
    }
}

void ControllerListPanel::OnControllerPropertyGridChange(wxPropertyGridEvent& event) {
    if (!NetworkChangesAllowed()) {
        return;
    }
    // A ping thread may be using this controller's outputs, and some edits
    // (e.g. Protocol) delete and recreate them.
    _frame->waitForPingsToComplete();
    wxString name = event.GetPropertyName();
    auto* om = _frame->GetOutputManager();
    auto* omm = _frame->GetOutputModelManager();
    auto selections = GetSelectedControllerNames();

    if (selections.size() == 1) {
        auto controllername = selections.front();
        auto controller = om->GetController(controllername);
        if (controller == nullptr) return;

        std::string oldName = controllername;
        std::string oldIP = controller->GetIP();

        if (name == "LayoutVisibility") {
            SetControllerObjectVisibility(controller->GetName(),
                                          (ControllerObject::Visibility)event.GetValue().GetLong());
            UpdateControllerProperties();
            return;
        }
        if (auto* co = _frame->AllObjects.GetControllerObject(controller->GetName()); co != nullptr) {
            if (name == "LayoutShowLabel") {
                co->SetShowLabel(event.GetValue().GetBool());
                if (auto* sz = _propGrid->GetPropertyByName("LayoutLabelSize")) sz->Enable(co->GetShowLabel());
                omm->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ControllerListPanel::LayoutShowLabel");
                omm->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ControllerListPanel::LayoutShowLabel");
                return;
            }
            if (name == "LayoutLabelSize") {
                co->SetLabelSize((int)event.GetValue().GetLong());
                omm->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ControllerListPanel::LayoutLabelSize");
                omm->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ControllerListPanel::LayoutLabelSize");
                return;
            }
            // Size / location fields share the model property-grid key names, so
            // they can only be reached once the controller keys have missed.
            // "Model" itself (the controller's Model/Category field) also starts
            // with "Model" and must stay routed to the adapter below.
            if (_propGrid->GetPropertyByName("ModelX") != nullptr && name != "Model" &&
                (name == "Locked" || name.StartsWith("Model") ||
                 name.StartsWith("Scale") || name.StartsWith("Rotate"))) {
                ScreenLocationPropertyHelper::OnPropertyGridChange(
                    co->GetObjectScreenLocation(), _propGrid, event);
                co->SetActive(true);
                omm->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ControllerListPanel::Placement");
                omm->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ControllerListPanel::Placement");
                return;
            }
        }

        auto processed = _adapter ? _adapter->HandlePropertyEvent(event, omm) : false;

        if (name == "ControllerName") {
            if (processed) {
                for (wxTreeListItem item = _tree->GetFirstChild(_tree->GetRootItem()); item.IsOk(); item = _tree->GetNextSibling(item)) {
                    if (_tree->GetItemText(item, 0) == oldName) {
                        _tree->SetItemText(item, 0, event.GetValue().GetString());
                        break;
                    }
                }
                _frame->AbortRender();
                _frame->AllModels.RenameController(oldName, ToStdString(event.GetValue().GetString()));
                // The layout placement box is bound by controller name and
                // lives in a different file, so it has to follow the rename.
                if (_frame->AllObjects.RenameController(oldName, ToStdString(event.GetValue().GetString()))) {
                    omm->AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "ControllerListPanel::RenameControllerObject");
                    omm->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "ControllerListPanel::RenameControllerObject");
                }
                omm->AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "ControllerListPanel::OnControllerPropertyGridChange::ControllerName", nullptr);
            }
        } else if (name == "IP") {
            if (ip_utils::IsIPValid(oldIP) && ip_utils::IsIPValid(controller->GetIP()) && om->GetControllers(oldIP).size() == 0) {
                _frame->AbortRender();
                _frame->AllModels.ReplaceIPInStartChannels(oldIP, controller->GetIP());
            }
        }
    } else {
        if (name == "ControllerSync") {
            _frame->SetE131Sync(event.GetValue().GetBool());
            UpdateControllerProperties();
            omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel::OnControllerPropertyGridChange::ControllerSync");
        } else if (name == "E131SyncUniverse") {
            om->SetSyncUniverse((int)event.GetValue().GetLong());
            omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel::OnControllerPropertyGridChange::E131SyncUniverse");
        } else if (name == "MaxSuppressFrames") {
            _frame->SetSuppressDuplicateFrames((int)event.GetValue().GetLong());
            omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel::OnControllerPropertyGridChange::MaxSuppressFrames");
        } else if (name == "GlobalFPPProxy") {
            om->SetGlobalFPPProxy(ToStdString(event.GetValue().GetString().Trim(true).Trim(false)));
            omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel::OnControllerPropertyGridChange::GlobalFPPProxy");
            omm->AddASAPWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST, "ControllerListPanel::OnControllerPropertyGridChange::GlobalFPPProxy", nullptr);
        } else if (name == "ForceLocalIP") {
            auto ips = ip_utils::GetLocalIPs();
            if (event.GetValue().GetLong() == 0) {
                om->SetGlobalForceLocalIP("");
            } else if ((size_t)event.GetValue().GetLong() < ips.size() + 1) {
                auto it = begin(ips);
                std::advance(it, event.GetValue().GetLong() - 1);
                om->SetGlobalForceLocalIP(*it);
            }
            omm->AddASAPWork(OutputModelManager::WORK_NETWORK_CHANGE, "ControllerListPanel::OnControllerPropertyGridChange::ForceLocalIP");
            _frame->CycleOutputsIfOn();
        }
    }

    if (!omm->IsASAPWork(OutputModelManager::WORK_UPDATE_NETWORK_LIST) && _adapter && _propGrid->GetPropertyByName("ControllerName") != nullptr) {
        _adapter->ValidateProperties(om, _propGrid);
    }
}

void ControllerListPanel::ExpandAllControllers() {
    _tree->Freeze();
    for (wxTreeListItem ctrlItem = _tree->GetFirstChild(_tree->GetRootItem()); ctrlItem.IsOk(); ctrlItem = _tree->GetNextSibling(ctrlItem)) {
        PopulatePorts(ctrlItem);
        _tree->Expand(ctrlItem);
    }
    _tree->Thaw();
}

void ControllerListPanel::CollapseAll() {
    _tree->Freeze();
    for (wxTreeListItem ctrlItem = _tree->GetFirstChild(_tree->GetRootItem()); ctrlItem.IsOk(); ctrlItem = _tree->GetNextSibling(ctrlItem)) {
        for (wxTreeListItem portItem = _tree->GetFirstChild(ctrlItem); portItem.IsOk(); portItem = _tree->GetNextSibling(portItem)) {
            _tree->Collapse(portItem);
        }
        _tree->Collapse(ctrlItem);
    }
    _tree->Thaw();
}
