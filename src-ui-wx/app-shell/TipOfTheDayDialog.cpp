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

#include <wx/display.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/string.h>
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

TipOfTheDayDialog::TipOfTheDayDialog(const std::string& url, wxWindow* parent)
{
    Create(parent, wxID_ANY, _("Tip of the Day"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    const int gap = FromDIP(8);
    auto* top = new wxBoxSizer(wxVERTICAL);
    HtmlWindow1 = new xlCachedHtmlWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHW_SCROLLBAR_AUTO);
    HtmlWindow1->SetBorders(FromDIP(12));
    HtmlWindow1->SetPage(_("<html><body><p>Loading...</p></body></html>"));
    top->Add(HtmlWindow1, 1, wxEXPAND);

    auto* row = new wxBoxSizer(wxHORIZONTAL);
    ShowTipsCheckbox = new wxCheckBox(this, wxID_ANY, _("Show tips at startup"));
    ShowTipsCheckbox->SetValue(true);
    row->Add(ShowTipsCheckbox, 0, wxALIGN_CENTER_VERTICAL);
    row->AddStretchSpacer();
    Button_Next = new wxButton(this, wxID_ANY, _("Next Tip"));
    row->Add(Button_Next, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    CloseButton = new wxButton(this, wxID_CLOSE);
    row->Add(CloseButton, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    top->Add(row, 0, wxEXPAND | wxALL, FromDIP(12));
    SetSizer(top);

    SetEscapeId(wxID_CLOSE);
    CloseButton->SetDefault();

    ShowTipsCheckbox->Bind(wxEVT_CHECKBOX, &TipOfTheDayDialog::OnShowTipsCheckboxClick, this);
    Button_Next->Bind(wxEVT_BUTTON, &TipOfTheDayDialog::OnButton_NextClick, this);

#ifdef USE_WEBVIEW_FOR_TOD
    webView = wxWebView::New(this, wxID_ANY);
    top->Replace(HtmlWindow1, webView);
#endif

    SetMinSize(FromDIP(wxSize(400, 300)));
    wxPoint loc = wxDefaultPosition;
    wxSize sz;
    LoadWindowPosition("xLightsTipOfTheDay", sz, loc);
    if (loc.x != -1) {
        SetPosition(loc);
        sz.IncTo(GetMinSize());
    } else {
        sz = FromDIP(wxSize(800, 560));
    }
    sz.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(sz);
    if (loc.x == -1) {
        CentreOnScreen();
    }
    Layout();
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
    Button_Next->Enable();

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

    
    
    _noTipReason = _downloadEnded ? NoTipReason::Unavailable : NoTipReason::Downloading;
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
        _noTipReason = NoTipReason::AllSeen;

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

void TipOfTheDayDialog::ShowNoTip()
{
    wxString text;
    switch (_noTipReason) {
    case NoTipReason::Downloading: text = _("The tips are still being downloaded. Try Next Tip in a moment."); break;
    case NoTipReason::Unavailable: text = _("The tips could not be downloaded. Check your network connection, then restart xLights."); break;
    case NoTipReason::AllSeen: text = _("You have seen all the tips. To see them again, turn on \"Recycle tips once all seen\" in Preferences."); break;
    }
    HtmlWindow1->SetPage("<html><body><p>" + text + "</p></body></html>");
    CloseButton->SetFocus();
    Button_Next->Enable(_noTipReason == NoTipReason::Downloading);
    if (!IsShown()) {
        Show();
        Raise();
    }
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
    if (_link != nullptr) {
        std::lock_guard<std::mutex> l(_link->lock);
        _link->notify = nullptr;
    }
    SaveWindowPosition("xLightsTipOfTheDay", this);
}

void TipOfTheDayDialog::OnButton_NextClick(wxCommandEvent& event)
{
    if (!DoTipOfDay(true)) {
        ShowNoTip();
    }
}

void TipOfTheDayDialog::OnShowTipsCheckboxClick(wxCommandEvent& event)
{
    xLightsApp::GetFrame()->SetTipsEnabled(ShowTipsCheckbox->GetValue());
}
