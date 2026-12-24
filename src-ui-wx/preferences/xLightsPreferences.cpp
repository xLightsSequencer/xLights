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
#include <functional>
#include <vector>

#include <wx/preferences.h>
#ifdef __WXOSX__
#include <wx/osx/core/private.h>
#endif
#include <wx/bmpbndl.h>
#include <wx/display.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/treebook.h>
#include <wx/treectrl.h>
#ifdef __WXMSW__
#include <commctrl.h>
#endif

#include "xLightsMain.h"

#include "ViewSettingsPanel.h"
#include "EffectsGridSettingsPanel.h"
#include "SequenceFileSettingsPanel.h"
#include "BackupSettingsPanel.h"
#include "OutputSettingsPanel.h"
#include "RandomEffectsSettingsPanel.h"
#include "ColorManagerSettingsPanel.h"
#include "OtherSettingsPanel.h"
#include "CheckSequenceSettingsPanel.h"
#include "ToolbarsSettingsPanel.h"
#include "ServicesPanel.h"

namespace {
// One preferences page, for the native macOS window and the dialog used on
// Windows and Linux alike.
struct PrefPageDef {
    wxString name;
    const char* symbol; // SF Symbol, for the macOS toolbar
    const char* icon;   // SVG path in a 24x24 box, for the list on Windows and Linux
    std::function<wxWindow*(wxWindow*)> factory;
};

// This is a popup, so it stays short and tall pages scroll.
#ifdef __WXOSX__
constexpr int MAX_PAGE_HEIGHT = 425;
#else
constexpr int MAX_PAGE_HEIGHT = 405;
#endif

wxWindow* CreateScrolledPage(wxWindow* parent, const std::function<wxWindow*(wxWindow*)>& factory, const wxSize& minSize)
{
    auto* scrolled = new wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxHSCROLL);
    scrolled->SetScrollRate(scrolled->FromDIP(10), scrolled->FromDIP(10));
    wxWindow* content = factory(scrolled);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(content, 1, wxEXPAND);
    scrolled->SetSizer(sizer);

    const int maxHeight = std::min(scrolled->FromDIP(MAX_PAGE_HEIGHT), wxDisplay(wxGetTopLevelParent(parent)).GetClientArea().GetHeight() * 3 / 4);
    wxSize size = content->GetBestSize();
    size.IncTo(scrolled->FromDIP(minSize));
    scrolled->SetMinSize(wxSize(size.x, std::min(size.y, maxHeight)));
    scrolled->FitInside();
    return scrolled;
}
}

#ifdef __WXOSX__
class xLightsPreferencesPage : public wxPreferencesPage {
public:
    explicit xLightsPreferencesPage(const PrefPageDef& page) : m_page(page) {
    }

    virtual wxString GetName() const override {
        return m_page.name;
    }
    virtual wxBitmapBundle GetIcon() const override {
        // One size for every page, so the toolbar spaces and highlights them
        // alike, small enough to leave space above the names.
        return wxOSXCreateSystemBitmapBundle(m_page.symbol, wxSize(20, 20));
    }
    virtual wxWindow* CreateWindow(wxWindow* parent) override {
        // Any narrower and the toolbar moves pages into an overflow menu.
        wxWindow* page = CreateScrolledPage(parent, m_page.factory, wxSize(TOOLBAR_WIDTH, -1));
        // The window is kept for the whole session, and wx only refills the page
        // that is visible when it reopens. Refill the others as they are selected,
        // or they would save values from the show that was open before.
        page->Bind(wxEVT_SHOW, [page](wxShowEvent& event) {
            if (event.IsShown()) {
                page->TransferDataToWindow();
            }
            event.Skip();
        });
        return page;
    }

private:
    static constexpr int TOOLBAR_WIDTH = 860;
    PrefPageDef m_page;
};
#else
// A preferences dialog with the list of pages on the left (instead of tabs
// across the top). macOS keeps the native preferences window.
class xlPreferencesListDialog : public wxDialog {
public:
    xlPreferencesListDialog(wxWindow* parent, const std::vector<PrefPageDef>& pages, const wxString& initialPage = wxEmptyString)
        // Created on the screen xLights is on, so it is limited to the size of that one.
        : wxDialog(parent, wxID_ANY, _("Preferences"), wxDisplay(parent).GetClientArea().GetTopLeft(), wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER) {
        // Ensure every page's TransferDataTo/FromWindow runs on open and OK.
        SetExtraStyle(GetExtraStyle() | wxWS_EX_VALIDATE_RECURSIVELY);

        auto* book = new wxTreebook(this, wxID_ANY);
        wxTreeCtrl* list = book->GetTreeCtrl();
        list->SetWindowStyleFlag((list->GetWindowStyleFlag() & ~(wxTR_HAS_BUTTONS | wxTR_LINES_AT_ROOT)) | wxTR_NO_LINES | wxTR_FULL_ROW_HIGHLIGHT);

        wxBookCtrlBase::Images images;
        for (const auto& p : pages) {
            images.push_back(CreateIcon(p.icon, list->GetForegroundColour()));
        }
        book->SetImages(images);

#ifdef __WXMSW__
        TreeView_SetItemHeight(list->GetHWND(), FromDIP(28));
        list->Bind(wxEVT_DPI_CHANGED, [list](wxDPIChangedEvent& event) {
            TreeView_SetItemHeight(list->GetHWND(), list->FromDIP(28));
            event.Skip();
        });
#endif

        int selectIdx = 0;
        for (const auto& p : pages) {
            const int idx = book->GetPageCount();
            book->AddPage(CreateScrolledPage(book, p.factory, wxDefaultSize), p.name, false, idx);
            if (p.name == initialPage) {
                selectIdx = idx;
            }
        }
        list->SetMinSize(wxSize(list->GetBestSize().x + wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, list) + FromDIP(4), -1));
        book->SetSelection(selectIdx);

        auto* topSizer = new wxBoxSizer(wxVERTICAL);
        topSizer->Add(book, 1, wxEXPAND | wxALL, FromDIP(8));
        topSizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
        SetSizerAndFit(topSizer);
        // The pages scroll and the buttons keep their place, so it can be made smaller.
        wxSize minSize = FromDIP(wxSize(480, 320));
        minSize.DecTo(GetSize());
        SetMinSize(minSize);
        CentreOnParent();
    }

private:
    static wxBitmapBundle CreateIcon(const char* path, const wxColour& colour) {
        const wxString svg = wxString::Format(R"(<svg viewBox="0 0 24 24"><path d="%s" fill="none" stroke="%s" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/></svg>)",
                                              path, colour.GetAsString(wxC2S_HTML_SYNTAX));
        return wxBitmapBundle::FromSVG(svg.utf8_str(), wxSize(20, 20));
    }
};
#endif

void xLightsFrame::OnMenuItemPreferencesSelected(wxCommandEvent& event)
{
    ShowPreferencesDialog();
}

// Right-click on the Effects toolbar jumps straight to Preferences >
// Toolbars instead of making the user hunt for it in the general
// Preferences list.
void xLightsFrame::OnEffectsToolBarContextMenu(wxContextMenuEvent& event)
{
    ShowPreferencesDialog("Toolbars");
}

void xLightsFrame::ShowPreferencesDialog(const wxString& initialPage)
{
    if (readOnlyMode) {
        wxMessageBox("Preferences are not available in read only mode", "Read Only Mode", wxICON_INFORMATION | wxOK);
        return;
    }

    auto ld = _lowDefinitionRender;

    std::vector<PrefPageDef> pages;
    pages.push_back({ "Backup", "externaldrive",
                      "M4 14 L6.5 5 H17.5 L20 14 V19 H4 Z M4 14 H20 M16.5 16.5 H17",
                      [this](wxWindow* p) { return new BackupSettingsPanel(p, this); } });
    pages.push_back({ "View", "eye",
                      "M2 12 C5 6.5 8.5 5 12 5 C15.5 5 19 6.5 22 12 C19 17.5 15.5 19 12 19 C8.5 19 5 17.5 2 12 Z M9 12 A3 3 0 1 0 15 12 A3 3 0 1 0 9 12 Z",
                      [this](wxWindow* p) { return new ViewSettingsPanel(p, this); } });
    pages.push_back({ "Effects Grid", "square.grid.3x3",
                      "M4 4 H20 V20 H4 Z M4 9.33 H20 M4 14.67 H20 M9.33 4 V20 M14.67 4 V20",
                      [this](wxWindow* p) { return new EffectsGridSettingsPanel(p, this); } });
    pages.push_back({ "Sequences", "film",
                      "M3 5 H21 V19 H3 Z M7.5 5 V19 M16.5 5 V19 M3 9.67 H7.5 M3 14.33 H7.5 M16.5 9.67 H21 M16.5 14.33 H21 M7.5 12 H16.5",
                      [this](wxWindow* p) { return new SequenceFileSettingsPanel(p, this); } });
    pages.push_back({ "Output", "lightbulb",
                      "M9 17 C9 14.5 6 13.5 6 9 A6 6 0 0 1 18 9 C18 13.5 15 14.5 15 17 Z M9.5 20 H14.5",
                      [this](wxWindow* p) { return new OutputSettingsPanel(p, this); } });
    pages.push_back({ "Check Sequence", "checklist",
                      "M3 6 L4.5 7.5 L7.5 4.5 M3 12.5 L4.5 14 L7.5 11 M3 19 L4.5 20.5 L7.5 17.5 M11 6 H21 M11 12.5 H21 M11 19 H21",
                      [this](wxWindow* p) { return new CheckSequenceSettingsPanel(p, this); } });
    pages.push_back({ "Random Effects", "dice",
                      "M6 4 H18 A2 2 0 0 1 20 6 V18 A2 2 0 0 1 18 20 H6 A2 2 0 0 1 4 18 V6 A2 2 0 0 1 6 4 Z M8.5 8.5 H8.6 M15.5 8.5 H15.6 M12 12 H12.1 M8.5 15.5 H8.6 M15.5 15.5 H15.6",
                      [this](wxWindow* p) { return new RandomEffectsSettingsPanel(p, this); } });
    pages.push_back({ "Colors", "paintpalette",
                      "M12 3 C12 3 5.5 10 5.5 14.5 A6.5 6.5 0 0 0 18.5 14.5 C18.5 10 12 3 12 3 Z M9 15 A3 3 0 0 0 12 18",
                      [this](wxWindow* p) { return new ColorManagerSettingsPanel(p, this); } });
    pages.push_back({ "Other", "gearshape",
                      "M4 7 H13 M18 7 H20 M4 17 H6 M11 17 H20 M13 7 A2.5 2.5 0 1 0 18 7 A2.5 2.5 0 1 0 13 7 Z M6 17 A2.5 2.5 0 1 0 11 17 A2.5 2.5 0 1 0 6 17 Z",
                      [this](wxWindow* p) { return new OtherSettingsPanel(p, this); } });
    pages.push_back({ "Toolbars", "menubar.rectangle",
                      "M3 5 H21 V19 H3 Z M3 10 H21 M6 7.5 H7.5 M10 7.5 H11.5 M14 7.5 H15.5",
                      [this](wxWindow* p) { return new ToolbarsSettingsPanel(p, this); } });
#ifdef ENABLE_SERVICES
    pages.push_back({ "Services", "cloud",
                      "M7 19 A4.5 4.5 0 0 1 6.6 10 A6 6 0 0 1 18 9.5 A4.8 4.8 0 0 1 17.5 19 Z",
                      [this](wxWindow* p) { return new ServicesPanel(p, _serviceManager.get()); } });
#endif

#ifdef __WXOSX__
    // initialPage is intentionally unused here: wxPreferencesEditor (the
    // native macOS toolbar-style preferences window) exposes no page-select
    // API, only AddPage()/Show(). Right-clicking the Effects toolbar still
    // opens Preferences on macOS, just not pre-selected to Toolbars - the
    // user has one extra click there versus the Windows/Linux list dialog.
    if (!mPreferencesEditor.get()) {
        mPreferencesEditor.reset(new wxPreferencesEditor("Preferences"));
        for (const auto& p : pages) {
            mPreferencesEditor->AddPage(new xLightsPreferencesPage(p));
        }
    }
    mPreferencesEditor->Show(this);
#else
    xlPreferencesListDialog dlg(this, pages, initialPage);
    dlg.ShowModal();
#endif

    if (mRenderOnSave) {
        MainToolBar->SetToolShortHelp(ID_AUITOOLBAR_SAVE, _("Render All and Save"));
        MainToolBar->SetToolShortHelp(ID_AUITOOLBAR_SAVEAS, _("Render All and Save As"));
        MainToolBar->Realize();
    } else {
        MainToolBar->SetToolShortHelp(ID_AUITOOLBAR_SAVE, _("Save"));
        MainToolBar->SetToolShortHelp(ID_AUITOOLBAR_SAVEAS, _("Save As"));
        MainToolBar->Realize();
    }

    ResizeMainSequencer(); // just in case row height has changed

    if (ld != _lowDefinitionRender) {
            // just in case the user changes the low resolution renderer
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS, "Preferences Change");
        _outputModelManager.AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Preferences Change");
    }
}
