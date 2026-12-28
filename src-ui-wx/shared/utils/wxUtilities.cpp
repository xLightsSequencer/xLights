/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "wxUtilities.h"

#include <wx/settings.h>
#include <wx/wx.h>
#include <wx/button.h>
#include <wx/hyperlink.h>
#include <wx/listctrl.h>
#include <wx/image.h>
#include <wx/dir.h>
#include <wx/file.h>
#include <wx/display.h>
#include <wx/filename.h>
#include <wx/mimetype.h>
#include <wx/protocol/http.h>
#include <wx/regex.h>
#include <wx/sckaddr.h>
#include <wx/socket.h>
#include <wx/sstream.h>
#include <wx/stdpaths.h>
#include <wx/wfstream.h>
#include "utils/AuiPerspectiveScale.h"
#include "utils/ExternalHooks.h"
#include "xLightsVersion.h"
#include "settings/XLightsConfigAdapter.h"
#include "utils/CurlManager.h"
#include "utils/string_utils.h"

#include "utils/ip_utils.h"

#include "utils/FileUtils.h"
#include "utils/WindowPlacement.h"

#include <log.h>

#ifdef __WXMSW__
#include <appmodel.h> // GetCurrentPackageFullName
#endif

#include <algorithm>
#include <filesystem>
#include <mutex>
#include <system_error>

wxDEFINE_EVENT(EVT_SETTIMINGTRACKS, wxCommandEvent);

const wxString xlEMPTY_WXSTRING{ "" };

// Moved from inline in wxUtilities.h to reduce header dependencies
wxColour xlColorToWxColour(const xlColor& c) {
    return wxColour(c.red, c.green, c.blue, c.alpha);
}

xlColor wxColourToXlColor(const wxColour& c) {
    if (!c.IsOk()) {
        return xlBLACK;
    }
    xlColor out;
    AdjustColorToDeviceColorspace(c, out.red, out.green, out.blue, out.alpha);
    return out;
}

xlImage wxImageToXlImage(const wxImage& img) {
    if (!img.IsOk()) return xlImage();
    int w = img.GetWidth();
    int h = img.GetHeight();
    xlImage result(w, h);
    const unsigned char* rgb = img.GetData();
    const unsigned char* alpha = img.HasAlpha() ? img.GetAlpha() : nullptr;
    bool hasMask = img.HasMask();
    unsigned char maskR = hasMask ? img.GetMaskRed() : 0;
    unsigned char maskG = hasMask ? img.GetMaskGreen() : 0;
    unsigned char maskB = hasMask ? img.GetMaskBlue() : 0;
    uint8_t* dst = result.GetData();
    int count = w * h;
    for (int i = 0; i < count; i++) {
        unsigned char r = rgb[i * 3];
        unsigned char g = rgb[i * 3 + 1];
        unsigned char b = rgb[i * 3 + 2];
        dst[i * 4]     = r;
        dst[i * 4 + 1] = g;
        dst[i * 4 + 2] = b;
        if (alpha) {
            dst[i * 4 + 3] = alpha[i];
        } else if (hasMask && r == maskR && g == maskG && b == maskB) {
            dst[i * 4 + 3] = 0;
        } else {
            dst[i * 4 + 3] = 255;
        }
    }
    return result;
}

wxImage xlImageToWxImage(const xlImage& img) {
    if (!img.IsOk()) return wxImage();
    int w = img.GetWidth();
    int h = img.GetHeight();
    wxImage result(w, h);
    if (!result.IsOk()) return wxImage(); // allocation failed
    result.InitAlpha();
    const uint8_t* src = img.GetData();
    unsigned char* rgb = result.GetData();
    unsigned char* alpha = result.GetAlpha();
    if (rgb == nullptr || alpha == nullptr) return wxImage();
    int count = w * h;
    for (int i = 0; i < count; i++) {
        rgb[i * 3]     = src[i * 4];
        rgb[i * 3 + 1] = src[i * 4 + 1];
        rgb[i * 3 + 2] = src[i * 4 + 2];
        alpha[i]        = src[i * 4 + 3];
    }
    return result;
}

std::vector<xlImage> wxImagesToXlImages(const std::vector<wxImage>& images) {
    std::vector<xlImage> result;
    result.reserve(images.size());
    for (const auto& img : images) {
        result.push_back(wxImageToXlImage(img));
    }
    return result;
}

void DisplayError(const std::string& err, wxWindow* win) {
    spdlog::error("DisplayError: {}", TextForLog(err));
    wxMessageBox(err, "Error", wxICON_ERROR | wxOK, win);
}

void DisplayWarning(const std::string& warn, wxWindow* win) {
    spdlog::warn("DisplayWarning: {}", TextForLog(warn));
    wxMessageBox(warn, "Warning", wxICON_WARNING | wxOK, win);
}

void DisplayInfo(const std::string& info, wxWindow* win) {
    spdlog::info("DisplayInfo: {}", TextForLog(info));
    wxMessageBox(info, "Information", wxICON_INFORMATION | wxOK, win);
}

void DisplayCrit(const std::string& crit, wxWindow* win) {
    spdlog::critical("DisplayCrit: {}", TextForLog(crit));
    wxMessageBox(crit, "CRITICAL", wxICON_ERROR | wxOK, win);
}

std::string DecodeIPError(int err) {
    switch (err) {
    case wxSOCKET_NOERROR:
        return "No Error";
    case wxSOCKET_INVOP:
        return "Invalid Operation";
    case wxSOCKET_IOERR:
        return "IO Error";
    case wxSOCKET_INVADDR:
        return "Invalid Address";
    case wxSOCKET_INVSOCK:
        return "Invalid Socket";
    case wxSOCKET_NOHOST:
        return "No Host";
    case wxSOCKET_INVPORT:
        return "Invalid Port";
    case wxSOCKET_WOULDBLOCK:
        return "Would Block";
    case wxSOCKET_TIMEDOUT:
        return "Timeout";
    case wxSOCKET_MEMERR:
        return "Memory Error";
    case wxSOCKET_OPTERR:
        return "Option Error";
    default:
        return "God knows what happened";
    }
}

wxArrayString Split(const wxString& s, const std::vector<char>& delimiters) {
    wxArrayString res;

    wxString w;
    for (const auto it : s) {
        bool delim = false;
        for (auto it2 : delimiters) {
            if (it == it2) {
                delim = true;
                break;
            }
        }
        if (delim) {
            res.Add(w);
            w = "";
        } else {
            w += it;
        }
    }
    res.Add(w);

    return res;
}



wxImage ApplyOrientation(const wxImage& img, int orient) {
    wxImage res = img.Copy();
    switch (orient) {
    case 2: return res.Mirror(true);  // horizontal flip
    case 3: return res.Rotate180();
    case 4: return res.Mirror(false); // vertical flip
    case 5: return res.Mirror(true).Rotate90(false); // horizontal flip + 90 CCW
    case 6: return res.Rotate90(true);  // 90 CW
    case 7: return res.Mirror(true).Rotate90(true);  // horizontal flip + 90 CW
    case 8: return res.Rotate90(false); // 90 CCW
    default: return res;
    }
}

void InvertImageRGB(wxImage& img) {
    unsigned char* imgdata = img.GetData();
    unsigned int ch = img.HasAlpha() ? 4 : 3;
    const int imgdata_size = img.GetWidth() * img.GetHeight() * ch;
    for (auto i = 0; i < imgdata_size; i += ch) {
        imgdata[i] = 255 - imgdata[i];
        imgdata[i + 1] = 255 - imgdata[i + 1];
        imgdata[i + 2] = 255 - imgdata[i + 2];
    }
}

std::string GetResourcesDirectory() {
    std::string dir = FileUtils::GetResourcesDir();
    if (dir.empty()) {
#ifndef __WXMSW__
        dir = wxStandardPaths::Get().GetResourcesDir().ToStdString();
#else
        auto exec = wxStandardPaths::Get().GetExecutablePath().ToStdString();
        dir = exec.substr(0, exec.find_last_of("/\\"));
#endif
        FileUtils::SetResourcesDir(dir);
    }
    return dir;
}

std::string GetEffectMetadataDirectory() {
    // Bootstrap the resources dir (wx-dependent lookup), then delegate to the
    // canonical wx-free resolver in FileUtils so desktop, iPad, and any headless
    // host resolve identically.
    GetResourcesDirectory();
    std::string dir = FileUtils::GetEffectMetadataDirectory();
    if (dir.empty()) {
        spdlog::error("Effect metadata directory not found under {}", GetResourcesDirectory());
    }
    return dir;
}


bool IsRunningPackaged() {
#ifdef __WXMSW__
    UINT32 length = 0;
    LONG rc = GetCurrentPackageFullName(&length, nullptr);
    return rc != APPMODEL_ERROR_NO_PACKAGE;
#else
    return false;
#endif
}

std::string GetUserVampPluginDir() {
    return (wxStandardPaths::Get().GetUserLocalDataDir() + wxFileName::GetPathSeparator() + "VampPlugins").ToStdString();
}

void ConfigureVampPath() {
#ifdef __WXMSW__
    wxString existing;
    if (wxGetEnv("VAMP_PATH", &existing) && !existing.empty()) {
        return; // respect a user-provided VAMP_PATH
    }
    wxString userDir = GetUserVampPluginDir();
    if (!wxDirExists(userDir)) {
        wxFileName::Mkdir(userDir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
    }
    wxString programFiles;
    if (!wxGetEnv("ProgramFiles", &programFiles) || programFiles.empty()) {
        programFiles = "C:\\Program Files";
    }
    // Search the per-user dir first (used by packaged/Store installs that can't
    // write Program Files), then the standard pack location.
    wxString vampPath = userDir + ";" + programFiles + "\\Vamp Plugins";
    wxSetEnv("VAMP_PATH", vampPath);
    spdlog::info("Set VAMP_PATH to '{}'", vampPath.ToStdString());
#endif
}

void DownloadVamp() {
#ifdef __WXMSW__
    static const char* const PACK_URL = "https://github.com/vamp-plugins/vamp-plugin-pack/releases/download/v2.0/Vamp.Plugin.Pack.Installer.2.0.exe";
    if (IsRunningPackaged()) {
        // Store/MSIX: the package dir is read-only and the user may not be an
        // admin, so fetch the official installer and run it silently into the
        // per-user plugin dir. xLights hosts nothing - the binaries come from the
        // official source onto the user's own machine (no redistribution).
        std::string target = GetUserVampPluginDir();
        wxFileName::Mkdir(target, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
        std::string installer = (wxFileName::GetTempDir() + wxFileName::GetPathSeparator() + "Vamp.Plugin.Pack.Installer.2.0.exe").ToStdString();
        {
            wxBusyCursor busy;
            if (!CurlManager::HTTPSGetFile(PACK_URL, installer)) {
                wxMessageBox("Failed to download the Vamp Plugin Pack. Please try again, or install it manually from https://www.vamp-plugins.org/pack.html", "Download failed", wxICON_ERROR);
                return;
            }
        }
        // NSIS silent install to a per-user dir: "/S /D=<dir>". /D must be last and
        // unquoted, so use the 8.3 short path to survive any spaces in the path.
        wxString shortTarget = wxFileName::DirName(target).GetShortPath();
        if (shortTarget.empty()) shortTarget = target;
        wxString cmd = "\"" + installer + "\" /S /D=" + shortTarget;
        wxBusyCursor busy;
        long rc = wxExecute(cmd, wxEXEC_SYNC);
        if (rc == 0) {
            wxMessageBox("Vamp audio-analysis plugins installed. Please close and reopen xLights to use them.", "Vamp plugins installed");
        } else {
            wxMessageBox("The Vamp Plugin Pack installer did not complete. You can install it manually from https://www.vamp-plugins.org/pack.html", "Install incomplete", wxICON_WARNING);
        }
        return;
    }
    // Classic install: direct the user to the official installer (targets Program Files).
    wxMessageBox("We are about to download the Vamp plugins for your platform. Once downloaded please install them and then close and reopen xLights to use them.");
    ::wxLaunchDefaultBrowser(PACK_URL);
#else
    // Mac/Linux: xLights never bundles Vamp; point at the official pack page.
    wxMessageBox("We are about to open the Vamp plugin pack download page. Once installed please close and reopen xLights to use them.");
    ::wxLaunchDefaultBrowser("https://www.vamp-plugins.org/pack.html");
#endif
}

inline bool is_base64(unsigned char c) {
    return (isalnum(c) || (c == '+') || (c == '/'));
}

// returns number of chars at the end that couldn't be decoded
int base64_decode(const wxString& encoded_string, std::vector<unsigned char>& data) {
    static const std::string base64_chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

    size_t in_len = encoded_string.size();
    int i = 0;
    int in_ = 0;
    unsigned char char_array_4[4], char_array_3[3];

    while (in_len-- && (encoded_string[in_] != '=') && is_base64(encoded_string[in_])) {
        char_array_4[i++] = encoded_string[in_];
        in_++;
        if (i == 4) {
            for (i = 0; i < 4; i++) {
                char_array_4[i] = base64_chars.find(char_array_4[i]);
            }

            char_array_3[0] = (char_array_4[0] << 2) + ((char_array_4[1] & 0x30) >> 4);
            char_array_3[1] = ((char_array_4[1] & 0xf) << 4) + ((char_array_4[2] & 0x3c) >> 2);
            char_array_3[2] = ((char_array_4[2] & 0x3) << 6) + char_array_4[3];

            for (i = 0; (i < 3); i++) {
                data.resize(data.size() + 1);
                data[data.size() - 1] = char_array_3[i];
            }
            i = 0;
        }
    }

    if (i && encoded_string[in_] == '=') {
        for (int j = i; j < 4; j++) {
            char_array_4[j] = 0;
        }

        for (int j = 0; j < 4; j++) {
            char_array_4[j] = base64_chars.find(char_array_4[j]);
        }

        char_array_3[0] = (char_array_4[0] << 2) + ((char_array_4[1] & 0x30) >> 4);
        char_array_3[1] = ((char_array_4[1] & 0xf) << 4) + ((char_array_4[2] & 0x3c) >> 2);
        char_array_3[2] = ((char_array_4[2] & 0x3) << 6) + char_array_4[3];

        for (int j = 0; (j < i - 1); j++) {
            data.resize(data.size() + 1);
            data[data.size() - 1] = char_array_3[j];
        }
    }
    return i;
}

void SaveInt(const std::string& tag, int value) {
    auto* config = GetXLightsConfig();
    config->Write(tag, value);
}

int LoadInt(const std::string& tag, int defaultValue) {
    auto* config = GetXLightsConfig();
    return config->ReadLong(tag, defaultValue);
}

void SaveWindowPosition(const std::string& tag, wxWindow* window) {
    auto* config = GetXLightsConfig();
    if (window != nullptr) {
        wxPoint position = window->GetPosition();
        wxSize size = window->GetSize();
        config->Write(tag, wxString::Format("%d|%d|%d|%d", position.x, position.y, size.GetWidth(), size.GetHeight()));
    } else {
        config->DeleteEntry(tag);
    }
}

void LoadWindowPosition(const std::string& tag, wxSize& size, wxPoint& position) {
    if (wxGetKeyState(WXK_COMMAND) || wxGetKeyState(WXK_CONTROL)) {
        return;
    }
    auto* config = GetXLightsConfig();

    wxString pos = config->Read(tag, "");

    position.x = -1;
    position.y = -1;
    size.SetWidth(-1);
    size.SetHeight(-1);

    wxArrayString ss = wxSplit(pos, '|');

    if (ss.size() == 4) {
        wxPoint p(wxAtoi(ss[0]), wxAtoi(ss[1]));
        wxSize s(wxAtoi(ss[2]), wxAtoi(ss[3]));

        // A position saved on a monitor that is no longer attached would open
        // the window where nobody can see it (and, for a modal dialog, make
        // xLights look hung). Only restore it if enough of the title bar lands
        // on a current display to grab and drag.
        int headerHeight = std::max(wxSystemSettings::GetMetric(wxSYS_CAPTION_Y), 20);
        // const so Intersect() returns a new rect instead of shrinking header in place.
        const wxRect header(p.x, p.y, std::max(s.GetWidth(), 1), headerHeight);
        int needed = std::min(100, header.GetWidth());
        bool onScreen = false;
        for (unsigned int i = 0; i < wxDisplay::GetCount() && !onScreen; ++i) {
            wxRect visible = header.Intersect(wxDisplay(i).GetClientArea());
            onScreen = visible.GetWidth() >= needed && visible.GetHeight() > 0;
        }
        if (onScreen) {
            position = p;
            size = s;
        }
    }
}

void EnsureWindowIsOnScreen(wxTopLevelWindow* window) {
    std::vector<WindowPlacement::Rect> screens;
    for (unsigned int i = 0; i < wxDisplay::GetCount(); ++i) {
        const wxRect area = wxDisplay(i).GetClientArea();
        screens.push_back({ area.x, area.y, area.width, area.height });
    }
    const wxRect rect = window->GetRect();
    const WindowPlacement::Rect now{ rect.x, rect.y, rect.width, rect.height };
    // Without a border to drag, the content of the window has a fixed size.
    const wxSize smallest = window->HasFlag(wxRESIZE_BORDER) ? window->GetMinSize() : rect.GetSize();
    // Windows has an invisible border around a window, which is off the screen when it is snapped or maximized.
    const auto placed = WindowPlacement::MoveOntoScreen(now, screens, window->FromDIP(8), smallest.x, smallest.y);
    if (placed != now) {
        window->SetSize(placed.x, placed.y, placed.width, placed.height, wxSIZE_ALLOW_MINUS_ONE);
    }
}

// Not GetDPIScaleFactor(): that is 2 on a Retina Mac, where sizes are not scaled.
wxString WithDisplayScale(const wxString& perspective, const wxWindow* window) {
    return ToWXString(AuiPerspective::WithScale(ToStdString(perspective), window->FromDIP(100)));
}

wxString ToDisplayScale(const wxString& perspective, const wxWindow* window, bool toolbars) {
    return ToWXString(AuiPerspective::ToScale(ToStdString(perspective), window->FromDIP(100), toolbars));
}

void OptimiseDialogPosition(wxDialog* dlg) {
    wxPoint pos = wxGetMousePosition();
    wxSize sz = dlg->GetSize();
    pos.x -= sz.GetWidth() / 2;
    pos.y -= sz.GetHeight() / 2;

    // ensure it is on a single screen
    int d = wxDisplay::GetFromPoint(wxGetMousePosition());
    if (d < 0)
        d = 0;
    wxDisplay display(d);
    if (display.IsOk()) {
        wxRect displayRect = display.GetClientArea();
        if (pos.y < displayRect.GetTop())
            pos.y = displayRect.GetTop();
        if (pos.y + sz.GetHeight() > displayRect.GetBottom())
            pos.y = displayRect.GetBottom() - sz.GetHeight();
        if (pos.x < displayRect.GetLeft())
            pos.x = displayRect.GetLeft();
        if (pos.x + sz.GetWidth() > displayRect.GetRight())
            pos.x = displayRect.GetRight() - sz.GetWidth();
    }

    dlg->SetPosition(pos);
    EnsureWindowIsOnScreen(dlg);
}

nlohmann::json xLightsRequest(int xFadePort, const wxString& message, const std::string& ipAddress) {
    std::string url = "http://" + ipAddress + ":" + std::to_string(GetxFadePort(xFadePort)) + "/xlDoAutomation";
    int responseCode = 0;
    auto resultString = CurlManager::HTTPSPost(url, message, "", "", "application/json", 30 * 60, {}, &responseCode);
    if (resultString != "" && (responseCode == 200 || responseCode >= 500)) {
        nlohmann::json result = nlohmann::json::parse(resultString);
        result["res"] = (int)responseCode;
        return result;
    }

    std::string const msg = "{\"res\":504,\"msg\":\"Unable to connect.\"}";
    nlohmann::json result = nlohmann::json::parse(msg);
    return result;
}
bool xLightsRequest(std::string& result, int xFadePort, const wxString& request, const std::string& ipAddress) {
    std::string url = "http://" + ipAddress + ":" + std::to_string(GetxFadePort(xFadePort)) + "/" + request;
    int responseCode = 0;
    result = CurlManager::HTTPSGet(url, "", "", 30 * 60, {}, &responseCode);
    return responseCode == 200;
}

void ViewTempFile(const wxString& content, const wxString& name, const wxString& type) {
    wxFile f;
    const wxString filename = wxFileName::CreateTempFileName(name) + "." + type;

    f.Open(filename, wxFile::write);
    if (!f.IsOpened()) {
        DisplayError("Unable to create " + filename + " file. skip.");
        return;
    }

    if (f.IsOpened()) {
        f.Write(content);

        f.Close();

        wxFileType* ft = wxTheMimeTypesManager->GetFileTypeFromExtension(type);
        if (ft != nullptr) {
            const wxString command = ft->GetOpenCommand(filename);

            if (command.IsEmpty()) {
                DisplayError(wxString::Format("Unable to show " + name + " file '%s'.", filename).ToStdString());
            } else {
                wxUnsetEnv("LD_PRELOAD");
                wxExecute(command);
            }
            delete ft;
        }
    }
}

bool IsValidLocalIP(const wxIPV4address& ip) {
    return ip_utils::IsValidLocalIP(ip.IPAddress().ToStdString());
}

wxColor NoticeRed() {
    return IsDarkMode() ? wxColour(0xFF, 0x6B, 0x6B) : wxColour(0xC0, 0x00, 0x00);
}
wxColor NoticeOrange() {
    return IsDarkMode() ? wxColour(0xE0, 0x8A, 0x20) : wxColour(0xA8, 0x55, 0x00);
}
wxColor NoticeBlue() {
    return IsDarkMode() ? wxColour(0x6A, 0xA9, 0xFF) : wxColour(0x1A, 0x5F, 0xB4);
}
wxColor CyanOrBlue() {
    if (IsDarkMode()) {
        // In Dark Mode blue is hard to read, use cyan for some things
        return *wxCYAN;
    } else {
        return *wxBLUE;
    }
}
wxColor BlueOrLightBlue() {
    if (IsDarkMode()) {
        // In Dark Mode blue is hard to read, use a lighter blue if
        // what is displayed really needs to be blue
        // Use Royal Blue RGB
        static const wxColor lightBlue(0x41, 0x69, 0xE1);
        return lightBlue;
    } else {
        return *wxBLUE;
    }
}
wxColor LightOrMediumGrey() {
    if (IsDarkMode()) {
        static const wxColor medGray(128, 128, 128);
        return medGray;
    } else {
        return *wxLIGHT_GREY;
    }
}
wxColor RedOrLightRed() {
    if (IsDarkMode()) {
        // In Dark Mode pure red is hard to read on grey, use a lighter salmon/coral red
        static const wxColor lightRed(0xFF, 0x6B, 0x6B);
        return lightRed;
    } else {
        return *wxRED;
    }
}
wxColor OrangeOrDarkOrange() {
    if (IsDarkMode()) {
        return xlColorToWxColour(xlORANGE);
    } else {
        // Bright orange is hard to read on white
        static const wxColor darkOrange(160, 80, 0);
        return darkOrange;
    }
}

void SetLinkColours(wxHyperlinkCtrl* link) {
    link->SetNormalColour(CyanOrBlue());
    link->SetVisitedColour(CyanOrBlue());
}

void ShowLink(wxHyperlinkCtrl* link, const wxString& url) {
    if (!url.empty()) {
        link->SetURL(url);
        link->SetToolTip(url);
        // The Windows control goes back to its own dark blue when the address or the label changes.
        SetLinkColours(link);
    }
    link->Show(!url.empty());
}

void FillListColumn(wxListCtrl* list, int column) {
    // Not wxLIST_AUTOSIZE or the client size: on Windows both change with the scroll bars, which
    // sends another size event, and that can go on forever.
    int width = list->GetSize().x - wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, list) - list->FromDIP(6);
    for (int i = 0; i < list->GetColumnCount(); ++i) {
        if (i != column) {
            width -= list->GetColumnWidth(i);
        }
    }
    for (int row = 0; row < list->GetItemCount(); ++row) {
        width = std::max(width, list->GetTextExtent(list->GetItemText(row, column)).x + list->FromDIP(16));
    }
    list->SetColumnWidth(column, width);
}

wxString ShowInFileManagerLabel() {
#if defined(__WXMSW__)
    return _("Show in Explorer");
#elif defined(__WXOSX__)
    return _("Show in Finder");
#else
    return _("Show in File Manager");
#endif
}

void CleanupIpAddress(wxString& IpAddr) {
    static wxRegEx leadingzero1("(^0+)(?:[1-9]|0\\.)", wxRE_ADVANCED);
    if (leadingzero1.Matches(IpAddr)) {
        wxString s0 = leadingzero1.GetMatch(IpAddr, 0);
        wxString s1 = leadingzero1.GetMatch(IpAddr, 1);
        leadingzero1.ReplaceFirst(&IpAddr, "" + s0.Right(s0.size() - s1.size()));
    }
    static wxRegEx leadingzero2("(\\.0+)(?:[1-9]|0\\.|0$)", wxRE_ADVANCED);
    while (leadingzero2.Matches(IpAddr)) // need to do it several times because the results overlap
    {
        wxString s0 = leadingzero2.GetMatch(IpAddr, 0);
        wxString s1 = leadingzero2.GetMatch(IpAddr, 1);
        leadingzero2.ReplaceFirst(&IpAddr, "." + s0.Right(s0.size() - s1.size()));
    }
}

#ifdef __WXMSW__
bool IsSuppressDarkMode() {
    auto* config = GetXLightsConfig();
    return config->ReadBool("SuppressDarkMode", false);
}

void SetSuppressDarkMode(bool suppress) {
    if (IsSuppressDarkMode() != suppress) {
        auto* config = GetXLightsConfig();
        config->Write("SuppressDarkMode", suppress);
        wxMessageBox("Restart " + wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetName() + " to enable/disable dark mode properly.");
    }
}
#endif

bool IsDarkMode() {
    // Not the suppress dark mode preference: it only takes effect at the next start, and a dark
    // Windows contrast theme keeps the background dark in spite of it.
    return wxSystemSettings::GetAppearance().IsDark();
}

void SetBitmapScale(wxBitmap& bitmap, const wxWindow* window) {
#ifdef __WXMSW__
    bitmap.SetScaleFactor(window->GetDPIScaleFactor());
#endif
}

// ExternalHooks wx-dependent fallback implementations (non-macOS)
#ifndef __APPLE__
bool FileExists(const wxString &s, bool waitForDownload) {
    return wxFile::Exists(s);
}
bool FileExists(const wxFileName &fn, bool waitForDownload) {
    return fn.FileExists();
}
void GetAllFilesInDir(const wxString& dir, wxArrayString& files, const wxString& filespec, int flags) {
    wxDir::GetAllFiles(dir, &files, filespec, flags);
}
void SetButtonBackground(wxButton* b, const wxColour& c, int bgType) {
    b->SetBackgroundColour(c);
    b->Refresh();
}
void AdjustColorToDeviceColorspace(const wxColor& c, uint8_t &r, uint8_t &g, uint8_t &b, uint8_t &a) {
    r = c.Red(); g = c.Green(); b = c.Blue(); a = c.Alpha();
}
bool DoInAppPurchases(wxWindow*) { return false; }
wxString GetOSFormattedClipboardData() { return ""; }
#endif


void SetConfigBool(const std::string& key, bool value) {
    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        config->Write(key, value);
    }
}

bool GetConfigBool(const std::string& key, bool defaultValue) {
    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        return config->ReadBool(key, defaultValue);
    }
    return defaultValue;
}
