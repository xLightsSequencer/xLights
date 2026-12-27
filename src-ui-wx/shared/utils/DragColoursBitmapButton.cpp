/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "DragColoursBitmapButton.h"
#include <wx/dnd.h>
#include "xLightsMain.h"
#include "UtilFunctions.h"
#include "color/wxColorCurveRenderer.h"
#include "shared/utils/wxUtilities.h"

DragColoursBitmapButton::DragColoursBitmapButton(wxWindow* parent, wxWindowID id, const wxBitmapBundle& bitmap, const wxPoint& pos,
    const wxSize& size, long style, const wxValidator& validator,
    const wxString& name)
    : wxBitmapButton(parent, id, bitmap, pos, size, style, validator, name)
{
    Connect(wxEVT_LEFT_DOWN, wxMouseEventHandler(DragColoursBitmapButton::OnMouseLeftDown));
#ifdef __WXMSW__
    // The picture is drawn for one size, which changes with the display scaling.
    Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        event.Skip();
        if (!_c.empty() && event.GetSize().GetWidth() > 0 && event.GetSize().GetHeight() > 0) {
            SetColour(std::string(_c));
        }
    });
#endif
}

DragColoursBitmapButton::~DragColoursBitmapButton()
{
}

void DragColoursBitmapButton::DoSetSizeHints(int minW, int minH,
    int maxW, int maxH,
    int incW, int incH)
{
    int offset = 0;
#ifdef LINUX
    offset = 12; //Linux puts a 6 pixel border around it
#endif // LINUX
//SetEffect(mEffect, UnScaleWithSystemDPI(minW));
    wxBitmapButton::DoSetSizeHints(minW + offset,
        minH + offset,
        maxW + offset,
        maxH + offset,
        incW, incH);
}

void DragColoursBitmapButton::SetColour(const std::string& colour)
{
    wxSize size = GetSize();
    _c = colour;

    if (ColorCurve::IsColorCurve(colour)) {
        ColorCurve cc(colour);
        wxBitmap bbmp = wxColorCurveRenderer::GetColorCurveImage(cc, size.GetWidth(), size.GetHeight(), false);
        SetBitmapScale(bbmp, this);
        SetBitmap(bbmp);
        UnsetToolTip();
    }
    else {
        wxColour color (colour);
        wxBitmap bmp = wxColorCurveRenderer::GetSolidColourImage(size.GetWidth(), size.GetHeight(), color);
        SetBitmapScale(bmp, this);
        SetBitmap(bmp);
        SetToolTip(wxString::Format("%s\n%d,%d,%d\n%s", colour, color.Red(), color.Green(), color.Blue(), GetColorName(wxColourToXlColor(color))));
    }
}

void DragColoursBitmapButton::OnMouseLeftDown(wxMouseEvent& event)
{
    if (_c == "") {
        return;
    }

    wxTextDataObject dragData(_c);

#ifdef __linux__
    wxIcon dragCursor;
    dragCursor.CopyFromBitmap(GetBitmap().ConvertToImage());
#else
    wxCursor dragCursor(GetBitmap().ConvertToImage());
#endif

    wxDropSource dragSource(GetParent(), dragCursor, dragCursor, dragCursor);

    dragSource.SetData(dragData);
    dragSource.DoDragDrop(wxDragCopy);
}

void DragColoursBitmapButton::SetBitmap(const wxBitmapBundle& bpm)
{
    wxBitmapButton::SetBitmap(bpm);
}
