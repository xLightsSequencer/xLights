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

#include <wx/panel.h>
#include <wx/regex.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/treelist.h>
#include <wx/utils.h>

#include <list>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "layout/ControllerTreeUtils.h"
#include "shared/utils/wxFilterQuery.h"
#include "models/ControllerObject.h"

using namespace ControllerTree;

class xLightsFrame;
class LayoutPanel;
class Controller;
class wxDataViewEvent;
class ControllerPropertyAdapter;
class xlPropertyGrid;
class wxButton;
class wxPropertyGridEvent;
class wxStaticText;
class wxStaticBitmap;
class wxSearchCtrl;
class wxWrapSizer;

class ControllerListPanel : public wxScrolledWindow {
public:
    ControllerListPanel(wxWindow* parent, xLightsFrame* frame, LayoutPanel* layoutPanel);
    virtual ~ControllerListPanel();

    void UpdateControllerList();
    void RefreshStatusColumn();
    void RefreshUploadStatus();
    std::list<std::string> GetSelectedControllerNames() const;
    Controller* GetFirstSelectedController() const;
    // dropModelSelection: false for programmatic re-selects (e.g. after network
    // work), which must not disturb a model the user is working with.
    void SelectController(const std::string& name, bool dropModelSelection = true);
    wxTreeListCtrl* GetTree() const { return _tree; }
    void SaveColumnOrder();
    wxWindow* CreatePropertiesPanel(wxWindow* parent);
    void UpdateControllerProperties();
    void ClearPreviewHighlights();
    void UpdatePreviewHighlights();
    void SetControllerObjectVisibility(const std::string& controllerName, ControllerObject::Visibility vis);
    void RefreshControllerPlacementProperties(ControllerObject* co);
    void UpdateControllerObjectStatusColors();

protected:
    // Scrolling on the click that gives the list the focus would move another
    // row under the mouse, and a drag would start from that row.
    bool ShouldScrollToChildOnFocus(wxWindow* child) override {
        return _tree == nullptr || !_tree->IsDescendant(child) || !wxGetMouseState().ButtonIsDown(wxMOUSE_BTN_ANY);
    }

private:
    void OnControllerPropertyGridChange(wxPropertyGridEvent& event);
    void OnControllerPropertyGridCollapsed(wxPropertyGridEvent& event);
    void OnControllerPropertyGridExpanded(wxPropertyGridEvent& event);
    void CreateTree();
    int ColIndex(const wxString& title) const;
    void OnSelectionChanged(wxTreeListEvent& event);
    void ApplyTreeSelection(bool dropModelSelection);
    void OnItemActivated(wxTreeListEvent& event);
    void OnContextMenu(wxTreeListEvent& event);
    void ExpandAllControllers();
    void CollapseAll();
    wxTreeListItem TopLevelItem(wxTreeListItem item) const;
    void RefreshPingIndicator(const Controller* controller);
    void PopulatePorts(wxTreeListItem ctrlItem);
    void OnItemExpanding(wxTreeListEvent& event);
    void OnBeginDrag(wxDataViewEvent& event);
    void OnDragPossible(wxDataViewEvent& event);
    void OnDragDrop(wxDataViewEvent& event);
    void OnPopup(wxCommandEvent& event);
    void OnCharHook(wxKeyEvent& event);
    void DeleteSelectedControllers();
    void ActivateSelectedControllers(const std::string& active);
    void UnlinkSelectedControllers();
    bool NetworkChangesAllowed() const;
    wxString NetworkChangesBlockedReason() const;
    void OnControllerFilterTextChanged(wxCommandEvent& event);
    void OnControllerFilterCancelBtn(wxCommandEvent& event);
    bool ControllerMatchesFilter(const Controller* controller) const;
    void ApplyControllerFilter();
    void OnFullColumnsClick(wxCommandEvent& event);
    wxSizer* CreateGlobalButtons();
    void UpdateNoSelectionHint();

    xLightsFrame* _frame = nullptr;
    LayoutPanel* _layoutPanel = nullptr;
    wxTreeListCtrl* _tree = nullptr;
    // Set while UpdateControllerList rebuilds the tree: some ports report the
    // rows it deletes and re-selects as selection changes.
    bool _rebuildingTree = false;
    std::vector<int> _colIdx;
    std::set<unsigned> _draggedColumns; // width set by hand, only filled on Windows

    wxSearchCtrl* _controllerFilterCtrl = nullptr;
    wxString _controllerFilterString;
    wxFilterQuery _controllerFilterQuery;
    FilterDelay _controllerFilterDelay{ [this] { ApplyControllerFilter(); } };
    std::vector<wxString> _unfilteredRows; // in view when the filter began
    std::list<std::string> _unfilteredSelection; // selected when the filter began
    // Selected controllers the filter took out of the list, selected again when
    // they return unless something else was selected meanwhile.
    std::list<std::string> _selectionHiddenByFilter;
    std::set<std::string> _expandedHiddenByFilter;
    wxButton* _btnFullColumns = nullptr;
    ControllerTree::ControllerLedIcons _ledIcons;

    xlPropertyGrid* _propGrid = nullptr;
    std::unique_ptr<ControllerPropertyAdapter> _adapter;
    wxScrolledWindow* _propsPanel = nullptr;
    wxStaticText* _noSelectionHint = nullptr;
    wxStaticBitmap* _ledPing = nullptr;
    ControllerTree::ControllerLedBitmaps _ledPingBitmaps;
    wxButton* _btnAddController = nullptr;
    wxButton* _btnVisualise = nullptr;
    wxButton* _btnUploadInput = nullptr;
    wxButton* _btnUploadOutput = nullptr;
    wxButton* _btnOpen = nullptr;
    wxButton* _btnOpenProxy = nullptr;
    wxButton* _btnFPPConnect = nullptr;
    wxButton* _btnDiscover = nullptr;

    static const long ID_TREELIST_CONTROLLERS;
};
