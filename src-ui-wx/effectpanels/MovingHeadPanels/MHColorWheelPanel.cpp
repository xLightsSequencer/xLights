/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MHColorWheelPanel.h"

#include <wx/dcbuffer.h>
#include "shared/utils/wxUtilities.h"
#include <wx/graphics.h>
#include <wx/rawbmp.h>

#include <glm/gtx/rotate_vector.hpp>
#include "UtilFunctions.h"

namespace
{
    const int BorderWidth = 5;
    const int handleRadius = 10;
}

BEGIN_EVENT_TABLE(MHColorWheelPanel, wxPanel)
    EVT_PAINT(MHColorWheelPanel::OnPaint)
    EVT_KEY_DOWN(MHColorWheelPanel::OnKeyDown)
    EVT_KEY_UP(MHColorWheelPanel::OnKeyUp)
    EVT_LEFT_DOWN(MHColorWheelPanel::OnLeftDown)
    EVT_LEFT_UP(MHColorWheelPanel::OnLeftUp)
    EVT_MOTION(MHColorWheelPanel::OnMouseMove)
    EVT_ENTER_WINDOW(MHColorWheelPanel::OnEntered)
    EVT_LEAVE_WINDOW(MHColorWheelPanel::OnLeave)
    EVT_SIZE(MHColorWheelPanel::OnSize)
END_EVENT_TABLE()


MHColorWheelPanel::MHColorWheelPanel(IMHColorWheelPanelParent* colorWheelParent, wxWindow* parent, wxWindowID id /*=wxID_ANY*/, const wxPoint& pos /*= wxDefaultPosition*/, const wxSize& size /*=wxDefaultSize*/) :
    MHColorPanel(parent, id, pos, size),
    m_colorWheelParent(colorWheelParent)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    CreateHsvBitmap(wxSize(256, 256));
    CreateHsvBitmapMask();
}

MHColorWheelPanel::~MHColorWheelPanel()
{
    if( m_hsvBitmap != nullptr ) {
        delete m_hsvBitmap;
    }
}

void MHColorWheelPanel::OnSize(wxSizeEvent& event){
    Refresh();
    event.Skip();
}

void MHColorWheelPanel::OnPaint(wxPaintEvent& /*event*/)
{
    wxAutoBufferedPaintDC pdc(this);

    // Windows leaves artifacts in the clear area of the mask without this clear but
    // with the clear OSX doesn't look as nice because it paints a background
    #ifdef __WXMSW__
        pdc.Clear();
    #endif

    wxRect wr = GetWheelRect();
    wxSize squareSize(wr.GetSize());

    if (!m_hsvBitmap->IsOk() || m_hsvBitmap->GetSize() != squareSize) {
        CreateHsvBitmap(squareSize);
        CreateHsvBitmapMask();
        RemapHandlesToFilters();
    }

    pdc.DrawBitmap(*m_hsvBitmap, wr.x, wr.y, true);

    // draw color handles
    const int handleSize = FromDIP(handleRadius);
    int handle = 1;
    for (auto it = m_handles.begin(); it != m_handles.end(); ++it) {
        wxPoint ptUI {NormalizedToUI2((*it).pt)};
        xlColor c {(*it).color};
        wxBrush b {xlColorToWxColour(c)};
        pdc.SetBrush(b);
        pdc.SetPen(*wxBLACK_PEN);
        pdc.DrawCircle(ptUI, handleSize-1);
        pdc.DrawCircle(ptUI, handleSize);
        pdc.DrawCircle(ptUI, handleSize+1);
        double lum = (0.299 * c.red + 0.587 * c.green + 0.114 * c.blue) / 255.0;
        pdc.SetTextForeground(lum > 0.5 ? *wxBLACK : *wxWHITE);
        wxString text = wxString::Format("%d", handle);
        const wxSize textSize = pdc.GetTextExtent(text);
        pdc.DrawText(text, ptUI.x - textSize.x / 2, ptUI.y - textSize.y / 2);
        handle++;
    }
}

void MHColorWheelPanel::OnKeyDown(wxKeyEvent& event) {
    int keycode = event.GetKeyCode();
    if (keycode == WXK_DELETE) {
        if (active_handle >= 0) {
            m_handles.erase(m_handles.begin() + active_handle);
            if (m_handles.size() > 0) {
                selected_point = std::max(active_handle - 1, 0);
                active_handle = std::max(active_handle - 1, 0);
            } else {
                selected_point = -1;
                active_handle = -1;
            }
            m_colorWheelParent->NotifyColorUpdated();
            Refresh();
        }
    } else if (keycode == WXK_SHIFT) {
        m_shiftdown = true;
    }
}

void MHColorWheelPanel::OnKeyUp(wxKeyEvent& event)
{
    int keycode = event.GetKeyCode();
    if (keycode == WXK_SHIFT) {
        m_shiftdown = false;
    }
}

void MHColorWheelPanel::OnLeftDown(wxMouseEvent& event)
{
    wxAffineMatrix2D m;
    wxPoint2DDouble ptUI(m.TransformPoint(event.GetPosition()));
    m_mousePos = UItoNormalized(ptUI);
    m_mouseDown = true;
    HSVValue hsv;
    if (m_handles.size() == 0) {
        if (insideColors(ptUI.m_x, ptUI.m_y, hsv)) {
            m_handles.push_back(HandlePoint(m_mousePos, hsv));
            selected_point = 0;
            active_handle = 0;
            m_colorWheelParent->NotifyColorUpdated();
            Refresh();
        }
    } else if (insideColors(ptUI.m_x, ptUI.m_y, hsv)) {
        selected_point = HitTest(ptUI);
        if (selected_point >= 0 && !m_shiftdown) {
            active_handle = selected_point;
            if (active_handle >= 0) {
                m_handles.erase(m_handles.begin() + active_handle);
                if (m_handles.size() > 0) {
                    selected_point = std::max(active_handle - 1, 0);
                    active_handle = std::max(active_handle - 1, 0);
                } else {
                    selected_point = -1;
                    active_handle = -1;
                }
                m_colorWheelParent->NotifyColorUpdated();
            }
            Refresh();
        } else {
            if (m_handles.size() < colors.size() && !m_shiftdown) {
                active_handle = m_handles.size();
                m_handles.push_back(HandlePoint(m_mousePos, hsv));
                selected_point = active_handle;
            } else {
                if (selected_point >= 0) {
                    active_handle = selected_point;
                    m_handles[active_handle].pt.m_x = m_mousePos.m_x;
                    m_handles[active_handle].pt.m_y = m_mousePos.m_y;
                    m_handles[active_handle].color = hsv;
                    selected_point = active_handle;
                }
            }
            m_colorWheelParent->NotifyColorUpdated();
            Refresh();
        }
    }
}

void MHColorWheelPanel::OnLeftUp(wxMouseEvent& event)
{
    m_mouseDown = false;
    m_mouseDClick = false;
}

void MHColorWheelPanel::OnMouseMove(wxMouseEvent& event)
{
    wxAffineMatrix2D m;
    wxPoint2DDouble ptUI(m.TransformPoint(event.GetPosition()));
    if( m_mouseDown ) {
        if( selected_point != -1 ) {
            HSVValue hsv;
            if( insideColors(ptUI.m_x, ptUI.m_y, hsv) ) {
                if( hsv.value == m_handles[selected_point].color.value &&
                    hsv.saturation == m_handles[selected_point].color.saturation &&
                    hsv.hue == m_handles[selected_point].color.hue ) {
                    m_mousePos = UItoNormalized(ptUI);
                    m_handles[selected_point].pt.m_x = m_mousePos.m_x;
                    m_handles[selected_point].pt.m_y = m_mousePos.m_y;
                    m_handles[selected_point].color = hsv;
                    m_colorWheelParent->NotifyColorUpdated();
                    Refresh();
                }
            }
        }
    }
}

void MHColorWheelPanel::OnEntered(wxMouseEvent& /*event*/)
{
    SetFocus();
}

void MHColorWheelPanel::OnLeave(wxMouseEvent& /*event*/) 
{
    m_mouseDown = false;
    m_mouseDClick = false;
}

int MHColorWheelPanel::HitTest( wxPoint2DDouble& ptUI )
{
    const int handleSize = FromDIP(handleRadius);
    for (int i = 0; i < (int)m_handles.size(); ++i ) {
        wxPoint2DDouble pt{NormalizedToUI(m_handles[i].pt)};
        if( (ptUI.m_x > pt.m_x - handleSize) &&
        (ptUI.m_x < pt.m_x + handleSize) &&
        (ptUI.m_y > pt.m_y - handleSize) &&
        (ptUI.m_y < pt.m_y + handleSize) ) {
            return i;
        }
    }
    return -1;
}

wxRect MHColorWheelPanel::GetWheelRect() const
{
    wxSize sz = GetSize();
    int side = std::min(sz.GetWidth(), sz.GetHeight());
    if (side < 50) side = 50;
    int x = (sz.GetWidth()  - side) / 2;
    int y = (sz.GetHeight() - side) / 2;
    return wxRect(x, y, side, side);
}

wxPoint2DDouble MHColorWheelPanel::UItoNormalized(const wxPoint2DDouble& pt) const
{
    wxRect wr = GetWheelRect();
    wxPoint o(wr.x + BorderWidth + 1, wr.y + BorderWidth + 1);
    wxSize sz(wr.width - 2 * BorderWidth - 2, wr.height - 2 * BorderWidth - 2);

    double x = double(pt.m_x - o.x) / sz.GetWidth();
    double y = double(pt.m_y - o.y) / sz.GetHeight();

    return wxPoint2DDouble(x, 1. - y);
}

wxPoint2DDouble MHColorWheelPanel::NormalizedToUI(const wxPoint2DDouble& pt) const
{
    wxRect wr = GetWheelRect();
    wxPoint o(wr.x + BorderWidth + 1, wr.y + BorderWidth + 1);
    wxSize sz(wr.width - 2 * BorderWidth - 2, wr.height - 2 * BorderWidth - 2);

    double x = pt.m_x * sz.GetWidth();
    double y = pt.m_y * sz.GetHeight();
    return wxPoint2DDouble(o.x + x, o.y + (sz.GetHeight() - y));
}

wxPoint MHColorWheelPanel::NormalizedToUI2(const wxPoint2DDouble& pt) const
{
    wxPoint2DDouble pt1 = NormalizedToUI(pt);
    return wxPoint((int)pt1.m_x, (int)pt1.m_y);
}

void MHColorWheelPanel::RemapHandlesToFilters()
{
    wxRect wr = GetWheelRect();
    for (auto& handle : m_handles) {
        for (const auto& filter : m_filters) {
            if (fabs(filter.color.hue        - handle.color.hue)        < 0.001 &&
                fabs(filter.color.saturation - handle.color.saturation) < 0.001 &&
                fabs(filter.color.value      - handle.color.value)      < 0.001) {
                handle.pt = UItoNormalized(wxPoint2DDouble(wr.x + filter.x, wr.y + filter.y));
                break;
            }
        }
    }
}

void MHColorWheelPanel::CreateHsvBitmap(const wxSize& newSize)
{
    center = (float)newSize.GetWidth() / 2.0f;
    radius = center - FromDIP(10);

    if( m_hsvBitmap != nullptr ) {
        delete m_hsvBitmap;
        m_hsvBitmap = nullptr;
    }

    m_hsvBitmap = new wxBitmap( newSize.GetWidth(), newSize.GetHeight() );

    wxMemoryDC memDC;
    memDC.SelectObject(*m_hsvBitmap);
    
    int num_colors = colors.size();
    float pie_size = 360.0f / num_colors;
    float slot_radius = PI / num_colors * radius / ((PI/num_colors) + 1.0f);
    float hyp = radius - slot_radius;
    slot_radius *= 0.8f;
    float start_angle = 0.0f;
    memDC.SetPen(*wxBLACK_PEN);
    memDC.SetBrush(*wxLIGHT_GREY_BRUSH);
    memDC.DrawCircle(center, center, radius);
    m_filters.clear();
    for (auto const& col : colors) {
        float x = sin(glm::radians(start_angle)) * hyp + center;
        float y = cos(glm::radians(start_angle)) * hyp + center;
        memDC.SetBrush(wxColour(col.red,col.green,col.blue));
        memDC.DrawCircle(x, y, slot_radius);
        start_angle += pie_size;
        m_filters.push_back(FilterLocation(x, y, slot_radius, col));
    }

    memDC.SelectObject(wxNullBitmap);
}

bool MHColorWheelPanel::insideColors(int x, int y, HSVValue& hsv)
{
    wxRect wr = GetWheelRect();
    float bx = (float)x - wr.x;
    float by = (float)y - wr.y;
    for (auto const& filter : m_filters) {
        float xleg = bx - filter.x;
        float yleg = by - filter.y;
        float hyp = sqrt(xleg * xleg + yleg * yleg);
        if( hyp <= filter.radius ) {  // inside a filter
            hsv = filter.color;
            return true;
        }
    }
    return false;
}

xlColor MHColorWheelPanel::GetPointColor(int x, int y)
{
    wxRect wr = GetWheelRect();
    HSVValue v;
    v.value = 1.0f;
    xlColor c;
    float xleg = (float)x - wr.x - center;
    float yleg = (float)y - wr.y - center;
    float hyp = sqrt(xleg * xleg + yleg * yleg);
    if( hyp <= radius ) {  // inside circle
        float phi = atan2(xleg, yleg) * 180.0f / PI + 630.0f;
        phi = fmod(phi, 360.0f);
        v.saturation = hyp / center;
        v.hue = phi / 360.0f;
        c.fromHSV(v);
    } else {
        c.red = 0;
        c.green = 0;
        c.blue = 0;
    }
    return c;
}

void MHColorWheelPanel::CreateHsvBitmapMask()
{
    wxColour color(0, 0, 0);
    m_hsvMask = new wxMask(*m_hsvBitmap, color);
    m_hsvBitmap->SetMask(m_hsvMask);
}

std::string MHColorWheelPanel::GetColour()
{
    if( m_handles.size() >= 0 ) {
        std::string text{"Wheel: "};
        bool add_comma = false;
        for (auto it = m_handles.begin(); it != m_handles.end(); ++it) {
            wxString color = wxString::Format("%f,%f,%f", (*it).color.hue, (*it).color.saturation, (*it).color.value);
            if( add_comma ) {
                text += ",";
            }
            text += color;
            add_comma = true;
        }
        return text;
    } else {
        return "Wheel: 0,0,0";
    }
}

void MHColorWheelPanel::SetColours( const std::string& _colors )
{
    m_handles.clear();
    selected_point = -1;
    active_handle = -1;

    wxArrayString colorTokens = wxSplit(_colors, ',');
    unsigned long num_colors = colorTokens.size() / 3;
    for( int i = 0; i < (int)num_colors; ++i ) {
        double hue { wxAtof(colorTokens[i*3]) };
        double sat { wxAtof(colorTokens[i*3+1]) };
        double val { wxAtof(colorTokens[i*3+2]) };
        HSVValue v(hue, sat, val);
        // Match the saved HSV to the nearest filter slot by color value
        wxRect wr = GetWheelRect();
        for (const auto& filter : m_filters) {
            if (fabs(filter.color.hue - hue) < 0.001 &&
                fabs(filter.color.saturation - sat) < 0.001 &&
                fabs(filter.color.value - val) < 0.001) {
                wxPoint2DDouble pt2 = UItoNormalized(wxPoint2DDouble(wr.x + filter.x, wr.y + filter.y));
                m_handles.push_back(HandlePoint(pt2, v));
                break;
            }
        }
    }
    if (!m_handles.empty()) {
        active_handle = 0;
        selected_point = 0;
    }
    Refresh();
}

void MHColorWheelPanel::ResetColours() {
    for (std::size_t i = 0; i < m_handles.size(); ++i) {
        m_handles.erase(m_handles.begin() + i);
    }
    m_colorWheelParent->NotifyColorUpdated();
    Refresh();
    selected_point = -1;
    active_handle = -1;
}

void MHColorWheelPanel::DefineColours( xlColorVector& _colors )
{
    if (_colors != colors) {
        colors = _colors;
        CreateHsvBitmap(wxSize(256, 256));
        CreateHsvBitmapMask();
        m_handles.clear();
        selected_point = -1;
        active_handle = -1;
    }
    Refresh();
}

