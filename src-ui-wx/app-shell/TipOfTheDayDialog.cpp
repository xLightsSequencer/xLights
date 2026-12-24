/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "TipOfTheDayDialog.h"

//(*InternalHeaders(TipOfTheDayDialog)
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include <wx/stdpaths.h>

#include "UtilFunctions.h"
#include "settings/XLightsConfigAdapter.h"
#include "shared/utils/wxUtilities.h"
#include "xLightsApp.h"
#include "xLightsMain.h"
#include "utils/CurlManager.h"
#include "CachedFileDownloader.h"

#include <log.h>
#include <algorithm>
#include <mutex>

#ifdef USE_WEBVIEW_FOR_TOD
#include <wx/webview.h>
static const std::string TOD_BASE_URL = "https://raw.githack.com/xLightsSequencer/xLights/master/TipOfDay/";
#else
static const std::string TOD_BASE_URL = "https://raw.githubusercontent.com/xLightsSequencer/xLights/master/TipOfDay/";
#endif

#define USE_GITHUB_HOSTED_TOD

//(*IdInit(TipOfTheDayDialog)
const long TipOfTheDayDialog::ID_HTMLWINDOW1 = wxNewId();
const long TipOfTheDayDialog::ID_ShowTips_CHECKBOX = wxNewId();
const long TipOfTheDayDialog::ID_BUTTON1 = wxNewId();
const long TipOfTheDayDialog::ID_BUTTON2 = wxNewId();
//*)

BEGIN_EVENT_TABLE(TipOfTheDayDialog,wxDialog)
	//(*EventTable(TipOfTheDayDialog)
	//*)
END_EVENT_TABLE()

class TODTracker
{
    XLightsConfigAdapter* config = GetXLightsTODConfig();
public:
    TODTracker()
    {
    }

    void ClearVisited()
    {
        config->DeleteAll();
        config->Flush();
    }

    int GetVisited(const std::string& tod)
    {
        return static_cast<int>(config->ReadLong(tod, 0));
    }

    void AddVisited(const std::string& tod)
    {
        int i = static_cast<int>(config->ReadLong(tod, 0));
        config->Write(tod, ++i);
        config->Flush();
    }
};

// The download can outlast the window it reports to.
struct TipOfDayLink {
    std::mutex lock;
    wxWindow* notify = nullptr;
};

class TipOfDayThread : public wxThread
{
    std::shared_ptr<TipOfDayLink> _link;
    std::string _downloadTo;

public:
    TipOfDayThread(std::shared_ptr<TipOfDayLink> link) :
        _link(std::move(link))
    {}

    virtual void* Entry() override
    {
        // download Tip of day content here
        auto file = CachedFileDownloader::GetDefaultCache().GetFile(TOD_BASE_URL + "tod.xml", CACHEFOR::CACHETIME_DAY);
        CachedFileDownloader::GetDefaultCache().Save();

        wxCommandEvent e(EVT_TIPOFDAY_READY);
        e.SetString(file);
        std::lock_guard<std::mutex> l(_link->lock);
        if (_link->notify != nullptr) {
            wxPostEvent(_link->notify, e);
        }

        return nullptr;
    }
};

class xlCachedHtmlWindow : public wxHtmlWindow {
public:
    xlCachedHtmlWindow(wxWindow *parent, wxWindowID id=wxID_ANY, const wxPoint &pos=wxDefaultPosition, const wxSize &size=wxDefaultSize, long style=wxHW_DEFAULT_STYLE, const wxString &name="htmlWindow") : wxHtmlWindow(parent, id, pos, size, style, name) {
    }
    virtual ~xlCachedHtmlWindow() {
    }

    void Reset() {
        baseURL = "";
        baseFileLocation = "";
    }
    virtual bool LoadPage(const wxString& location) override {
        Reset();
        return wxHtmlWindow::LoadPage(location);
    }
    virtual wxHtmlOpeningStatus OnHTMLOpeningURL(wxHtmlURLType type, const wxString &u, wxString *redirect) const override {
        wxString url = u;

        if (baseURL == "") {
            baseURL = url.substr(0, url.find_last_of("/"));
        } else if (baseFileLocation != "") {
            url = baseURL + url.substr(baseFileLocation.size());
        }
        auto file = CachedFileDownloader::GetDefaultCache().GetFile(url.ToStdString(), CACHEFOR::CACHETIME_LONG);
        if (file != "") {
            CachedFileDownloader::GetDefaultCache().Save();
            *redirect = file;
            if (baseFileLocation == "") {
                baseFileLocation = file.substr(0, file.find_last_of(wxFileName::GetPathSeparator()));
            }
            return wxHTML_REDIRECT;
        }
        return wxHtmlWindow::OnHTMLOpeningURL(type, url, redirect);
    }
    mutable std::string baseURL;
    mutable std::string baseFileLocation;
};

TipOfTheDayDialog::TipOfTheDayDialog(const std::string& url, wxWindow* parent, wxWindowID id, const wxPoint& pos, const wxSize& size)
{
    //(*Initialize(TipOfTheDayDialog)
    wxFlexGridSizer* FlexGridSizer2;

    Create(parent, id, _("Tip of the day"), wxDefaultPosition, wxDefaultSize, wxCAPTION|wxRESIZE_BORDER|wxCLOSE_BOX, _T("id"));
    SetClientSize(wxSize(1000,800));
    Move(wxDefaultPosition);
    SetMinSize(wxSize(1000,800));
    FlexGridSizer1 = new wxFlexGridSizer(2, 1, 0, 0);
    FlexGridSizer1->AddGrowableCol(0);
    FlexGridSizer1->AddGrowableRow(0);
    HtmlWindow1 = new xlCachedHtmlWindow(this, ID_HTMLWINDOW1, wxDefaultPosition, wxDefaultSize, wxHW_SCROLLBAR_AUTO, _T("ID_HTMLWINDOW1"));
    HtmlWindow1->SetPage(_("<html><body><p>Loading...</p></body></html>"));
    FlexGridSizer1->Add(HtmlWindow1, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer2 = new wxFlexGridSizer(1, 3, 0, 0);
    FlexGridSizer2->AddGrowableCol(0);
    ShowTipsCheckbox = new wxCheckBox(this, ID_ShowTips_CHECKBOX, _("Show Tips on Startup"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_ShowTips_CHECKBOX"));
    ShowTipsCheckbox->SetValue(true);
    FlexGridSizer2->Add(ShowTipsCheckbox, 1, wxALL|wxEXPAND, 5);
    Button_Next = new wxButton(this, ID_BUTTON1, _("Give me another one"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON1"));
    FlexGridSizer2->Add(Button_Next, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    CloseButton = new wxButton(this, ID_BUTTON2, _("Close"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON2"));
    CloseButton->SetDefault();
    FlexGridSizer2->Add(CloseButton, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer1->Add(FlexGridSizer2, 1, wxALL|wxEXPAND, 5);
    SetSizer(FlexGridSizer1);
    Layout();

    Connect(ID_ShowTips_CHECKBOX,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&TipOfTheDayDialog::OnShowTipsCheckboxClick);
    Connect(ID_BUTTON1,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&TipOfTheDayDialog::OnButton_NextClick);
    Connect(ID_BUTTON2,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&TipOfTheDayDialog::OnCloseButtonClick);
    //*)

#ifdef USE_WEBVIEW_FOR_TOD
    webView = wxWebView::New(this, wxID_ANY);
    FlexGridSizer1->Replace(HtmlWindow1, webView);
#endif
    
    SetSize(1200, 800);
    Layout();
    
    wxPoint loc;
    wxSize sz;
    LoadWindowPosition("xLightsTipOfTheDay", sz, loc);
    if (loc.x != -1) {
        if (sz.GetWidth() < 400)
            sz.SetWidth(400);
        if (sz.GetHeight() < 300)
            sz.SetHeight(300);
        SetPosition(loc);
        SetSize(sz);
        Layout();
    }
    EnsureWindowHeaderIsOnScreen(this);

    LoadURL(url);
}

bool TipOfTheDayDialog::LoadURL(const std::string& url)
{
    bool loaded = false;
    // The caller reports a failure; wx would put up an error box of its own.
    wxLogNull logNo;
    if (url != "") {
        spdlog::warn("Tip Of Day: {}", url);
        if (StartsWith(url, "file://")) {
            auto file = url.substr(7);
            if (!wxFile::Exists(file)) {
                spdlog::warn("Tip Of Day unable to load file: {}", file);
                spdlog::info("Current directory: {}", wxGetCwd().ToStdString());
            } else {
#ifdef USE_WEBVIEW_FOR_TOD
                webView->LoadURL(url);
                loaded = true;
#else
                HtmlWindow1->Reset();
                loaded = HtmlWindow1->LoadFile(wxFileName(file));
#endif
            }
        } else {
#ifdef USE_WEBVIEW_FOR_TOD
            webView->LoadURL(url);
            loaded = true;
#else
            loaded = HtmlWindow1->LoadPage(url);
#endif
        }
        if (!loaded) {
            spdlog::warn("Tip Of Day unable to load: {}", url);
        }
    }
    Layout();
    return loaded;
}

std::string TipOfTheDayDialog::BuildURL(const std::string& url) const
{
#ifdef USE_GITHUB_HOSTED_TOD
    return TOD_BASE_URL + url;
#else
    // exe location/TipOfDay/tod.xml
    wxFileName f(wxStandardPaths::Get().GetExecutablePath());
    return f.GetPath() + "/TipOfDay/" + url;
#endif
}

// levels are beginner, intermediate, advanced, expert
bool TipOfTheDayDialog::IsLevelGreaterOrEqualTo(const std::string& act, const std::string& min)
{
    if (act == min)
        return true;

    if (min == "Beginner")
        return true;

    if (min == "Intermediate") {
        return act == "Advanced" || act == "Expert";
    }

    if (min == "Advanced") {
        return act == "Expert";
    }

    return false;
}

TipOfTheDayDialog::TipResult TipOfTheDayDialog::GetTODAtLevel(pugi::xml_document& doc, TODTracker& tracker, const std::string& level, bool force)
{
    uint32_t unvisited = 0;
    uint32_t of = 0;
    #ifdef __WXMSW__
        #define PLAT "Windows"
    #elif defined __WXOSX__
        #define PLAT "OSX"
    #elif defined LINUX
        #define PLAT "Linux"
    #else
        #define PLAT "UNKNOWN"
    #endif

    for (pugi::xml_node n = doc.document_element().first_child(); n; n = n.next_sibling()) {
        if (std::string_view(n.name()) == "tip") {
            std::string url = n.attribute("url").as_string();
            if (url != "") {
                std::string exclude = n.attribute("exclude").as_string();

                if (!Contains(exclude, PLAT)) {
                    std::string tiplevel = n.attribute("level").as_string("Beginner");

                    if (level == tiplevel) {
                        ++of;
                        if (tracker.GetVisited(url) == 0) {
                            unvisited++;
                        }
                    }
                }
            }
        }
    }

    if (of == 0) {
        return TipResult::None;
    }

    if (unvisited == 0) {
        return TipResult::None;
    }

    // rand01() can return exactly 1
    uint32_t choice = std::min(unvisited - 1, static_cast<uint32_t>(rand01() * unvisited));

    pugi::xml_node n = doc.document_element().first_child();
    do {
        std::string url = n.attribute("url").as_string();
        if (url != "") {
            std::string exclude = n.attribute("exclude").as_string();
            if (!Contains(exclude, PLAT)) {
                std::string tiplevel = n.attribute("level").as_string("Beginner");
                if (tracker.GetVisited(url) == 0 && level == tiplevel) {
                    if (choice == 0) {
                        const bool loaded = LoadURL(BuildURL(url));
                        if (loaded) {
                            tracker.AddVisited(url);
                        } else if (force) {
                            HtmlWindow1->SetPage(_("<html><body><p>Couldn't load this tip. Check your network connection.</p></body></html>"));
                        } else {
                            return TipResult::LoadFailed;
                        }

                        if (!IsShown()) {
                            Show();
                            Raise();
                        }

                        return TipResult::Shown;
                    }
                    --choice;
                }
            }
        }
        n = n.next_sibling();
    } while (n);

    return TipResult::None;
}

bool TipOfTheDayDialog::DoTipOfDay(bool force)
{
    spdlog::debug("Getting tip of the day");

    pugi::xml_document doc;
#ifdef USE_GITHUB_HOSTED_TOD
    _thread = nullptr;
#else
#endif

    auto* config = GetXLightsConfig();
    auto mintiplevel = config->Read("MinTipLevel", "Beginner");
    auto onlyshowunseen = config->Read("OnlyShowUnseenTips", true);

    // if tips are disabled then just exit
    if (mintiplevel == "Off") {
        if (force) {
            mintiplevel = "Beginner";
        } else {
            spdlog::debug("Tip of the day disabled.");
            return false;
        }
        ShowTipsCheckbox->SetValue(0);
    } else {
        ShowTipsCheckbox->SetValue(1);
    }

    
    
    std::string file = GetTODXMLFile();
    if (!wxFile::Exists(file)) {
        spdlog::warn("Tip Of Day unable to load file: {}", file);
        spdlog::info("Current directory: {}", wxGetCwd().ToStdString());
        return false;
    } else {
        spdlog::debug("Loading tip of the day xml file {}.", file);
        if (!doc.load_file(file.c_str())) {
            spdlog::warn("Error loading xml file: {}", file);
            return false;
        }

        TODTracker tracker;
        const std::string levels[] = { "Beginner", "Intermediate", "Advanced", "Expert" };
        for (const auto& level : levels) {
            if (!IsLevelGreaterOrEqualTo(level, mintiplevel)) {
                continue;
            }
            // A tip that failed to load stays unseen; the next one would fail too.
            const TipResult result = GetTODAtLevel(doc, tracker, level, force);
            if (result != TipResult::None) {
                return result == TipResult::Shown;
            }
        }

        // if everything has been seen then clear visited and start again
        if (!onlyshowunseen) {
            spdlog::debug("Clearing viewed tips.");
            ClearVisited();
            return DoTipOfDay(force);
        }
    }

    return false;
}

void TipOfTheDayDialog::ClearVisited()
{
    TODTracker tracker;
    tracker.ClearVisited();
}

void TipOfTheDayDialog::PrepTipOfDay(wxWindow* notify)
{
    // if we want to now we can spin up a thread and download any tip of day content. When done we should send to the notify within a EVT_TIPOFDAY_READY message
#ifdef USE_GITHUB_HOSTED_TOD
    _link = std::make_shared<TipOfDayLink>();
    _link->notify = notify;
    _thread = new TipOfDayThread(_link);
    _thread->Run();
#else
    // exe location/TipOfDay/tod.xml
    wxFileName f(wxStandardPaths::Get().GetExecutablePath());
    std::string fname = f.GetPath() + "/TipOfDay/tod.xml";

    wxCommandEvent e(EVT_TIPOFDAY_READY);
    e.SetString(fname);
    wxPostEvent(notify, e);
#endif
}

TipOfTheDayDialog::~TipOfTheDayDialog()
{
	//(*Destroy(TipOfTheDayDialog)
	//*)
    if (_link != nullptr) {
        std::lock_guard<std::mutex> l(_link->lock);
        _link->notify = nullptr;
    }
    SaveWindowPosition("xLightsTipOfTheDay", this);
}

void TipOfTheDayDialog::OnButton_NextClick(wxCommandEvent& event)
{
    if (!DoTipOfDay(true)) {
        wxBell();
        Button_Next->Disable();
    }
}

void TipOfTheDayDialog::OnCloseButtonClick(wxCommandEvent& event)
{
    Close();
}

void TipOfTheDayDialog::OnShowTipsCheckboxClick(wxCommandEvent& event)
{
    xLightsApp::GetFrame()->SetTipsEnabled(ShowTipsCheckbox->GetValue());
}
