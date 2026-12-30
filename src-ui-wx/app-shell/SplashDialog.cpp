/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SplashDialog.h"

//(*InternalHeaders(SplashDialog)
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include <wx/control.h>
#include <wx/dcbuffer.h>
#include <wx/display.h>
#include <wx/graphics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "xLightsVersion.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include <log.h>

#include "wx/artprov.h"

#ifdef __WXMSW__
#include <wx/msw/wrapwin.h>
#endif
#ifdef __WXGTK__
#include <gtk/gtk.h>
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/gdkwayland.h>
#endif
#include <chrono>
#include <thread>
#endif

namespace
{
// All sizes are DIPs.
constexpr int CARD_WIDTH = 640;
constexpr int CARD_HEIGHT = 340;
constexpr int LOGO_X = 56;
constexpr int LOGO_Y = 40;
constexpr int TEXT_MARGIN = 62;
constexpr int STATUS_CENTER_Y = 257;
constexpr int FOOTER_Y = 292;
constexpr int LINK_GAP = 24;

// Where the logo's row of bulbs sits, relative to the logo.
constexpr double BULB_FIRST_X = 10.1;
constexpr double BULB_SPACING = 20.68;
constexpr double BULB_Y = 154.9;
constexpr double BULB_RADIUS = 4.6;
constexpr double BULB_GLOW_RADIUS = 15.0;

struct Bulb {
    int slot; // the tail of the "g" takes slots 10 and 13
    unsigned char r, g, b;
};

constexpr std::array<Bulb, 22> BULBS = { {
    { 0, 2, 164, 219 }, { 1, 13, 139, 202 }, { 2, 24, 114, 186 }, { 3, 35, 89, 169 },
    { 4, 47, 63, 152 }, { 5, 72, 47, 143 }, { 6, 111, 41, 141 }, { 7, 149, 34, 139 },
    { 8, 188, 27, 137 }, { 9, 227, 20, 135 }, { 11, 233, 29, 100 }, { 12, 233, 35, 81 },
    { 14, 235, 53, 46 }, { 15, 239, 93, 45 }, { 16, 242, 133, 45 }, { 17, 246, 173, 44 },
    { 18, 250, 214, 43 }, { 19, 223, 223, 48 }, { 20, 168, 207, 57 }, { 21, 114, 191, 65 },
    { 22, 60, 175, 74 }, { 23, 6, 159, 83 }
} };

struct Palette {
    wxColour backgroundTop;
    wxColour backgroundBottom;
    wxColour border;
    wxColour footerLine;
    wxColour text;
    wxColour link;
    double unlitFade; // how far an unlit bulb fades into the background
};

const Palette DARK_PALETTE = { { 12, 18, 38 }, { 27, 33, 64 }, { 58, 68, 104 }, { 44, 53, 87 },
                               { 213, 219, 240 }, { 147, 160, 200 }, 0.72 };
const Palette LIGHT_PALETTE = { { 250, 251, 253 }, { 232, 235, 243 }, { 190, 197, 216 }, { 212, 217, 230 },
                                { 33, 40, 68 }, { 84, 96, 138 }, 0.6 };

wxColour Blend(const Bulb& bulb, const wxColour& other, double amount, unsigned char alpha = wxALPHA_OPAQUE)
{
    auto mix = [amount](unsigned char from, unsigned char to) {
        return (unsigned char)std::lround(from + (to - from) * amount);
    };
    return wxColour(mix(bulb.r, other.Red()), mix(bulb.g, other.Green()), mix(bulb.b, other.Blue()), alpha);
}
}

#ifdef __WXOSX__
void SplashDisplayNow(wxWindow* window);
#endif

//(*IdInit(SplashDialog)
//*)

#ifdef __WXGTK__
// GTK won't paint a new window until it has handled the window manager's configure
// event, and startup never reaches the event loop, so the splash stayed invisible.
// This handles only the splash's own events: nothing else queued runs mid-construction.
static void ProcessSplashEvents(GtkWidget* splash)
{
    GdkDisplay* display = gtk_widget_get_display(splash);
    gdk_display_sync(display);
    std::vector<GdkEvent*> others;
    while (GdkEvent* event = gdk_display_get_event(display)) {
        GtkWidget* target = gtk_get_event_widget(event);
        if (target && gtk_widget_get_toplevel(target) == splash) {
            // Closing the splash would only hide it until the next status update.
            if (event->type != GDK_DELETE) {
                gtk_main_do_event(event);
            }
            gdk_event_free(event);
        } else {
            others.push_back(event);
        }
    }
    for (GdkEvent* event : others) {
        gdk_display_put_event(display, event);
        gdk_event_free(event);
    }
}

// wxWindow::Update() does nothing on Wayland, where GDK hands a painted window to the
// compositor only from its frame clock. These are the clock's own steps for one frame,
// without the event loop that would also run timers and everything else queued.
static void PaintSplashOnWayland(GtkWidget* splash)
{
#ifdef GDK_WINDOWING_WAYLAND
    GdkDisplay* display = gtk_widget_get_display(splash);
    if (!GDK_IS_WAYLAND_DISPLAY(display) || !gtk_widget_get_mapped(splash)) {
        return;
    }
    GdkFrameClock* clock = gtk_widget_get_frame_clock(splash);
    if (!clock) {
        return;
    }
    g_signal_emit_by_name(clock, "layout");
    g_signal_emit_by_name(clock, "paint");
    g_signal_emit_by_name(clock, "after-paint");
    gdk_display_flush(display);
#endif
}
#endif

BEGIN_EVENT_TABLE(SplashDialog,wxDialog)
	//(*EventTable(SplashDialog)
	//*)
END_EVENT_TABLE()

SplashDialog::SplashDialog(wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);

	//(*Initialize(SplashDialog)
	Create(parent, id, _("xLights"), wxDefaultPosition, wxDefaultSize, wxSIMPLE_BORDER|wxSTATIC_BORDER|wxNO_BORDER|wxFULL_REPAINT_ON_RESIZE, _T("id"));
	SetClientSize(wxSize(640,340));
	Move(wxDefaultPosition);
	Center();

	Connect(wxEVT_PAINT,(wxObjectEventFunction)&SplashDialog::OnPaint);
	//*)

    SetIcons(wxArtProvider::GetIconBundle("xlART_xLights_Icons", wxART_FRAME_ICON));

    _dark = IsDarkMode();
    _logo = wxArtProvider::GetBitmapBundle(_dark ? "xlART_xLights_SplashLogo" : "xlART_xLights_SplashLogoLight", wxART_OTHER);
    spdlog::debug("Splash logo loaded. IsOk {}", _logo.IsOk() ? "TRUE" : "FALSE");
    _status = _("Starting xLights...");

    SetClientSize(FromDIP(wxSize(CARD_WIDTH, CARD_HEIGHT)));
    Center();
}

SplashDialog::~SplashDialog()
{
	//(*Destroy(SplashDialog)
	//*)
}

bool SplashDialog::Show(bool show)
{
    const bool changed = wxDialog::Show(show);
    _awaitingFirstPaint = show && (changed || _awaitingFirstPaint);
    return changed;
}

void SplashDialog::SetStatus(const wxString& status, int percent)
{
    percent = std::clamp(percent, 0, 100);
    if (IsShown() && status == _status && percent == _percent) {
        return;
    }
    _status = status;
    _percent = percent;
    // Before the repaint: wx on macOS ignores paints of a hidden window.
    Show();
#ifdef __WXMSW__
    // Startup never reaches the event loop, and after 5 s without a message check
    // Windows swaps the splash for a frozen "not responding" copy. Looking at the
    // queue restarts that clock without running any queued events mid-construction;
    // a phase that goes longer than that without a status call can still freeze it.
    MSG msg;
    ::PeekMessage(&msg, nullptr, 0, 0, PM_NOREMOVE);
#endif
#ifdef __WXGTK__
    // The window manager answers a newly shown window in its own time, and nothing is
    // painted until it does, so give it a moment.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
    for (;;) {
        ProcessSplashEvents(GetHandle());
        Refresh();
        Update();
        PaintSplashOnWayland(GetHandle());
        if (!_awaitingFirstPaint || std::chrono::steady_clock::now() >= deadline) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    _awaitingFirstPaint = false;
#else
    Refresh();
    Update();
#endif
#ifdef __WXOSX__
    SplashDisplayNow(this);
#endif
}

void SplashDialog::OnPaint(wxPaintEvent& event)
{
    spdlog::debug("Splash painting.");
    _awaitingFirstPaint = false;

    wxAutoBufferedPaintDC dc(this);
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) {
        return;
    }
    gc->SetAntialiasMode(wxANTIALIAS_DEFAULT);

    const Palette& palette = _dark ? DARK_PALETTE : LIGHT_PALETTE;
    const wxSize size = GetClientSize();
    const double dip = FromDIP(1000) / 1000.0;

    gc->SetPen(*wxTRANSPARENT_PEN);
    gc->SetBrush(gc->CreateLinearGradientBrush(0, 0, 0, size.y, palette.backgroundTop, palette.backgroundBottom));
    gc->DrawRectangle(0, 0, size.x, size.y);

    // Filled edges rather than a pen, so they stay crisp at fractional scaling.
    const double edge = std::max(1.0, std::floor(dip));
    gc->SetBrush(wxBrush(palette.border));
    gc->DrawRectangle(0, 0, size.x, edge);
    gc->DrawRectangle(0, size.y - edge, size.x, edge);
    gc->DrawRectangle(0, 0, edge, size.y);
    gc->DrawRectangle(size.x - edge, 0, edge, size.y);
    gc->SetBrush(wxBrush(palette.footerLine));
    gc->DrawRectangle(edge, FromDIP(FOOTER_Y), size.x - 2 * edge, edge);

    if (_logo.IsOk()) {
        const wxSize logoSize = FromDIP(_logo.GetDefaultSize());
        gc->DrawBitmap(_logo.GetBitmapFor(this), FromDIP(LOGO_X), FromDIP(LOGO_Y), logoSize.x, logoSize.y);
    }
    DrawBulbs(*gc, dip, palette.backgroundTop, palette.unlitFade);

    // A point is 4/3 DIP, except on macOS where it is one.
    const double pointScale = 96.0 / wxDisplay::GetStdPPIValue();
    wxFont font = GetFont();
    font.SetFractionalPointSize(10 * pointScale);
    dc.SetFont(font);
    const int margin = FromDIP(TEXT_MARGIN);
    const wxString status = wxControl::Ellipsize(_status, dc, wxELLIPSIZE_MIDDLE, size.x - 2 * margin);

    double w, h;
    gc->SetFont(font, palette.text);
    gc->GetTextExtent(status, &w, &h);
    gc->DrawText(status, margin, std::round(FromDIP(STATUS_CENTER_Y) - h / 2));

    font.SetFractionalPointSize(9 * pointScale);
    gc->SetFont(font, palette.text);
    const wxString version = GetDisplayVersionString();
    gc->GetTextExtent(version, &w, &h);
    const double footerTextY = std::round((FromDIP(FOOTER_Y) + size.y - h) / 2);
    gc->DrawText(version, size.x - margin - w, footerTextY);

    gc->SetFont(font, palette.link);
    double x = margin;
    for (const char* link : { "www.xlights.org", "videos.xlights.org", "www.xlights.org/facebook" }) {
        gc->DrawText(link, x, footerTextY);
        gc->GetTextExtent(link, &w, &h);
        x += std::ceil(w) + FromDIP(LINK_GAP);
    }
}

void SplashDialog::DrawBulbs(wxGraphicsContext& gc, double dip, const wxColour& background, double unlitFade) const
{
    auto circle = [&gc](double x, double y, double radius) {
        gc.DrawEllipse(x - radius, y - radius, radius * 2, radius * 2);
    };

    const int lit = (int)std::lround(BULBS.size() * _percent / 100.0);
    const double y = (LOGO_Y + BULB_Y) * dip;
    for (int i = 0; i < (int)BULBS.size(); ++i) {
        const Bulb& bulb = BULBS[i];
        const double x = (LOGO_X + BULB_FIRST_X + bulb.slot * BULB_SPACING) * dip;
        if (i >= lit) {
            gc.SetBrush(wxBrush(Blend(bulb, background, unlitFade)));
            circle(x, y, BULB_RADIUS * dip);
            continue;
        }
        gc.SetBrush(gc.CreateRadialGradientBrush(x, y, x, y, BULB_GLOW_RADIUS * dip,
                                                 Blend(bulb, *wxWHITE, 0.2, 190), Blend(bulb, *wxWHITE, 0.2, 0)));
        circle(x, y, BULB_GLOW_RADIUS * dip);
        gc.SetBrush(wxBrush(Blend(bulb, *wxWHITE, 0.25)));
        circle(x, y, BULB_RADIUS * dip);
        gc.SetBrush(wxBrush(wxColour(255, 255, 255, 215)));
        circle(x - 1.2 * dip, y - 1.2 * dip, 1.6 * dip);
    }
}
