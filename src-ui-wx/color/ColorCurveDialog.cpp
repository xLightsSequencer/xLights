/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/colordlg.h>
#include <wx/dcbuffer.h>
#include <wx/display.h>
#include <wx/file.h>
#include <wx/filedlg.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/stdpaths.h>

#include "ColorCurveDialog.h"
#include "xLightsMain.h"
#include "xLightsVersion.h"
#include "UtilFunctions.h"
#include "color/wxColorCurveRenderer.h"
#include "shared/controls/DialogParts.h"
#include "shared/utils/wxUtilities.h"
#include "xLightsApp.h"
#include "utils/ExternalHooks.h"
#include "sequencer/MainSequencer.h"
#include "color/xlColourData.h"

#include <log.h>
#include "shared/utils/wxUtilities.h"

BEGIN_EVENT_TABLE(ColorCurvePanel, wxWindow)
EVT_MOTION(ColorCurvePanel::mouseMoved)
EVT_LEFT_DOWN(ColorCurvePanel::mouseLeftDown)
EVT_LEFT_UP(ColorCurvePanel::mouseLeftUp)
EVT_ENTER_WINDOW(ColorCurvePanel::mouseEnter)
EVT_LEAVE_WINDOW(ColorCurvePanel::mouseLeave)
EVT_PAINT(ColorCurvePanel::Paint)
EVT_MOUSE_CAPTURE_LOST(ColorCurvePanel::mouseCaptureLost)
END_EVENT_TABLE()

ColorCurvePanel::ColorCurvePanel(ColorCurve* cc, Element* timingElement, int start, int end ,wxWindow* parent, wxWindowID id, const wxPoint &pos, const wxSize &size, long style)
    : wxWindow(parent, id, pos, size, style, "ID_VCP"), xlCustomControl(), _timingElement(timingElement)
{
    _start = start;
    _end = end;
    _cc = cc;
    Connect(wxEVT_LEFT_DOWN, (wxObjectEventFunction)&ColorCurvePanel::mouseLeftDown, 0, this);
    Connect(wxEVT_LEFT_UP, (wxObjectEventFunction)&ColorCurvePanel::mouseLeftUp, 0, this);
    Connect(wxEVT_ENTER_WINDOW, (wxObjectEventFunction)&ColorCurvePanel::mouseEnter, 0, this);
    Connect(wxEVT_LEAVE_WINDOW, (wxObjectEventFunction)&ColorCurvePanel::mouseLeave, 0, this);
    Connect(wxEVT_MOTION, (wxObjectEventFunction)&ColorCurvePanel::mouseMoved, 0, this);
    Connect(wxEVT_PAINT, (wxObjectEventFunction)&ColorCurvePanel::Paint, 0, this);
    Connect(wxEVT_MOUSE_CAPTURE_LOST, (wxObjectEventFunction)&ColorCurvePanel::mouseCaptureLost, 0, this);
    Connect(wxEVT_LEFT_DCLICK, (wxObjectEventFunction)&ColorCurvePanel::mouseLeftDClick, 0, this);
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    _grabbedPoint = -1;
    _startPoint = -1;
    _totalBorderWidth = 3; // The border around the color curve seems to account for 3 pixels, which needs to be accounted for when using the ColorCurvePanel Width.

    Refresh();
}

void ColorCurvePanel::Select(float x)
{
    _grabbedPoint = x;
    Refresh();
}

void ColorCurvePanel::Convert(float &x, wxMouseEvent& event) const
{
    wxSize size = GetSize();
    float bw = size.GetWidth() - _totalBorderWidth;

    x = event.GetX() / bw;
    x = ccSortableColorPoint::Normalise(x);
}

ColorCurveDialog::ColorCurveDialog(wxWindow* parent, ColorCurve* cc, wxWindowID id) :
    wxDialog(parent, id, _("Color Curve"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _cc(cc), _backup(*cc)
{
    int start = -1;
    int end = -1;
    Effect* eff = xLightsApp::GetFrame()->GetMainSequencer()->GetSelectedEffect();
    if (eff != nullptr)
    {
        start = eff->GetStartTimeMS();
        end = eff->GetEndTimeMS();
    }

    Element* timingElement = xLightsApp::GetFrame()->GetMainSequencer()->PanelEffectGrid->GetActiveTimingElement();

    _ccp = new ColorCurvePanel(_cc, timingElement, start, end, this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSIMPLE_BORDER | wxFULL_REPAINT_ON_RESIZE);
    _ccp->SetMinSize(FromDIP(wxSize(440, 80)));
    _ccp->SetType(_cc->GetType());

#ifdef __WXOSX__
    const wxString undo = "Cmd+Z";
#else
    const wxString undo = "Ctrl+Z";
#endif
    auto* help = CreateHelpText(this, wxString::Format(_("Click to add a color, drag to move it, double-click to change it.\nDelete removes the selected color, %s undoes."), undo));
    help->Wrap(FromDIP(440));

    _blendMode = new wxChoice(this, wxID_ANY);
    _blendMode->Append(_("None"));
    _blendMode->Append(_("Gradient"));
    _blendMode->Append(_("Random"));
    _blendMode->SetStringSelection(_cc->GetType());
    _blendMode->SetMinSize(wxSize(FromDIP(150), -1));
    auto* flip = new wxButton(this, wxID_ANY, _("Flip Colors"));
    flip->SetToolTip(_("Put the colors in the opposite order."));

    auto* heading = new wxStaticText(this, wxID_ANY, _("Presets"));
    heading->SetFont(heading->GetFont().Bold());
    auto* load = new wxButton(this, wxID_ANY, _("Load..."));
    auto* exportCurve = new wxButton(this, wxID_ANY, _("Export..."));
    _presets = new CurvePresetList(this);

    const int gap = FromDIP(10);
#ifdef __WXOSX__
    const wxString colon = ":";
#else
    const wxString colon;
#endif
    auto* blendRow = new wxBoxSizer(wxHORIZONTAL);
    blendRow->Add(new wxStaticText(this, wxID_ANY, _("Blend mode") + colon), 0, wxALIGN_CENTER_VERTICAL);
    blendRow->Add(_blendMode, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    blendRow->AddStretchSpacer();
    blendRow->Add(flip, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);

    auto* presetRow = new wxBoxSizer(wxHORIZONTAL);
    presetRow->Add(heading, 0, wxALIGN_CENTER_VERTICAL);
    presetRow->AddStretchSpacer();
    presetRow->Add(load, 0, wxALIGN_CENTER_VERTICAL);
    presetRow->Add(exportCurve, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(5));

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(_ccp, 2, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);
    sizer->Add(help, 0, wxLEFT | wxRIGHT | wxTOP, gap);
    sizer->Add(blendRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);
    sizer->Add(presetRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);
    sizer->Add(_presets, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, gap);
    sizer->Add(CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, gap);
    SetSizer(sizer);

    _blendMode->Bind(wxEVT_CHOICE, &ColorCurveDialog::OnBlendMode, this);
    flip->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { _ccp->Flip(); });
    load->Bind(wxEVT_BUTTON, &ColorCurveDialog::OnLoad, this);
    exportCurve->Bind(wxEVT_BUTTON, &ColorCurveDialog::OnExport, this);
    Bind(wxEVT_BUTTON, &ColorCurveDialog::OnOk, this, wxID_OK);
    Bind(wxEVT_BUTTON, &ColorCurveDialog::OnCancel, this, wxID_CANCEL);
    Bind(wxEVT_CHAR_HOOK, &ColorCurveDialog::OnCharHook, this);

    PopulatePresets();

    sizer->SetSizeHints(this);
    wxSize size = FromDIP(wxSize(620, 440));
    size.IncTo(GetMinSize());
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    CentreOnParent();

    _blendMode->SetFocus();
}

void ColorCurveDialog::ProcessPresetDir(wxDir& directory, bool subdirs)
{
    spdlog::info("ColorCurveDialog Scanning directory for *.xcc files: {}.", directory.GetNameWithSep().ToStdString());

    int count = 0;

    wxArrayString files;
    GetAllFilesInDir(directory.GetNameWithSep(), files, "*.xcc");
    for (auto &filename : files) {
        count++;
        wxFileName fn(filename);
        const wxString path = fn.GetFullPath();
        if (!_presets->Contains(path) && FileExists(path)) {
            ColorCurve cc;
            cc.SetId("Dummy");
            cc.LoadXCC(path);
            if (cc.IsActive()) { // will only be active if it loaded ok
                const wxSize size = _presets->GetPictureSize();
                _presets->Add(path, wxColorCurveRenderer::GetColorCurveImage(cc, size.x, size.y, false), [this, path] { LoadPreset(path); });
            }
        }
    }
    spdlog::info("    Found {}.", count);

    if (subdirs) {
        wxString filename;
        bool cont = directory.GetFirst(&filename, "*", wxDIR_DIRS);
        while (cont) {
            wxDir dir(directory.GetNameWithSep() + filename);
            ProcessPresetDir(dir, subdirs);
            cont = directory.GetNext(&filename);
        }
    }
}

void ColorCurveDialog::PopulatePresets()
{
    
    wxDir dir(xLightsFrame::CurrentDir);

    ProcessPresetDir(dir, false);

    wxString d = xLightsFrame::CurrentDir + "/colorcurves";

    if (wxDir::Exists(d))
    {
        dir.Open(d);
        ProcessPresetDir(dir, true);
    }
    else
    {
        spdlog::info("Directory for *.xcc files not found: {}.", d.ToStdString());
    }

    wxStandardPaths stdp = wxStandardPaths::Get();

#ifndef __WXMSW__
    d = wxStandardPaths::Get().GetResourcesDir() + "/colorcurves";
#else
    d = wxFileName(stdp.GetExecutablePath()).GetPath() + "/colorcurves";
#endif
    if (wxDir::Exists(d))
    {
        dir.Open(d);
        ProcessPresetDir(dir, true);
    }
    else
    {
        spdlog::info("Directory for *.xcc files not found: {}.", d.ToStdString());
    }

    _presets->Finish();
}

void ColorCurveDialog::OnOk(wxCommandEvent& event)
{
    EndDialog(wxID_OK);
}

void ColorCurveDialog::OnCancel(wxCommandEvent& event)
{
    *_cc = _backup;
    EndDialog(wxID_CANCEL);
}

void ColorCurveDialog::OnBlendMode(wxCommandEvent& event)
{
    const std::string type = _blendMode->GetStringSelection().ToStdString();
    _ccp->SetType(type);
    _cc->SetType(type);
    _ccp->Refresh();
}

#pragma region Mouse Control

void ColorCurvePanel::Undo()
{
    if (_undo.size() > 0)
    {
        const auto [pt, putBack] = _undo.back();
        _undo.pop_back();

        if (putBack)
        {
            _cc->SetValueAt(pt.x, pt.color);
        }
        else
        {
            _cc->DeletePoint(pt.x);
        }

        if (pt.DoNext())
        {
            Undo();
        }
    }
    Reloaded();
}

void ColorCurvePanel::Reloaded()
{
    _grabbedPoint = -1;
    _startPoint = -1;
    SetToolTip("");
    if (HasCapture())
    {
        ReleaseMouse();
    }
    Refresh();
}

void ColorCurvePanel::SaveUndo(ccSortableColorPoint& point, bool del)
{
    _undo.emplace_back(point, del);
}

void ColorCurvePanel::mouseLeftDClick(wxMouseEvent& event)
{
    float x;
    Convert(x, event);
    x = ccSortableColorPoint::Normalise(x);

    Select(x);

    if (!_cc->IsSetPoint(x))
    {
        _cc->SetValueAt(x, _cc->GetValueAt(x));
    }
    ccSortableColorPoint* pt = _cc->GetPointAt(x);

    auto const& [res, color] = xlColourData::INSTANCE.ShowColorDialog(this, xlColorToWxColour(pt->color));
    if (res == wxID_OK) {
        SaveUndo(*pt, true);
        _cc->SetValueAt(x, wxColourToXlColor(color));
    }
    Refresh();
    SetToolTip("");
}

void ColorCurvePanel::ClearUndo()
{
    _undo.clear();
}

void ColorCurvePanel::mouseLeftDown(wxMouseEvent& event)
{
    float x;
    Convert(x, event);
    x = ccSortableColorPoint::Normalise(x);

    _grabbedPoint = x;

    if (_cc->IsSetPoint(_grabbedPoint))
    {
        _startPoint = _grabbedPoint;
    }
    else
    {
        _startPoint = -1;
        _cc->SetValueAt(_grabbedPoint, _cc->GetValueAt(_grabbedPoint));
    }

    _minGrabbedPoint = _cc->FindMinPointLessThan(_grabbedPoint);
    _maxGrabbedPoint = _cc->FindMaxPointGreaterThan(_grabbedPoint);

    std::string time = "";
    if (_start != -1)
    {
        time = std::string(FORMATTIME((int)(_start + (_end - _start) * x))) + ", ";
    }

    SetToolTip(wxString::Format("%s%.1f", time, _grabbedPoint * 100));

    CaptureMouse();
    Refresh();
}

void ColorCurvePanel::mouseCaptureLost(wxMouseCaptureLostEvent& event)
{
    _startPoint = -1;
    SetToolTip("");
    Refresh();
}

void ColorCurvePanel::Flip()
{
    _cc->Flip();
    _grabbedPoint = -1;
    ClearUndo();
    SetToolTip("");
    Refresh();
}

void ColorCurvePanel::mouseLeftUp(wxMouseEvent& event)
{
    if (HasCapture())
    {
        float x;
        Convert(x, event);
        x = ccSortableColorPoint::Normalise(x);

        if (x <= _minGrabbedPoint)
        {
            x = _minGrabbedPoint;
        }
        else if (x > _maxGrabbedPoint)
        {
            x = _maxGrabbedPoint;
        }

        xlColor c = xlBLACK;
        if (x != _grabbedPoint)
        {

            // find the original grabbed point in the grid
            if (_cc->IsSetPoint(_grabbedPoint))
            {
                c = _cc->GetValueAt(_grabbedPoint);
            }
            _cc->SetValueAt(x, c);
            if (_cc->IsSetPoint(_grabbedPoint))
            {
                _cc->DeletePoint(_grabbedPoint);
            }
        }

        ccSortableColorPoint* pt = _cc->GetPointAt(x);
        wxASSERT(pt != nullptr);
        if (_startPoint < 0)
        {
            SaveUndo(*pt, false);
        }
        else if (x != _startPoint)
        {
            SaveUndo(*pt, false);
            ccSortableColorPoint ptdel(_startPoint, pt->color, true);
            SaveUndo(ptdel, true);
        }

        _startPoint = -1;
        ReleaseMouse();
    }
    Refresh();
    SetToolTip("");
}

void ColorCurvePanel::Delete()
{
    if (_grabbedPoint >= 0 && _cc->IsSetPoint(_grabbedPoint))
    {
        ccSortableColorPoint* pt = _cc->GetPointAt(_grabbedPoint);
        wxASSERT(pt != nullptr);
        SaveUndo(*pt, true);

        _cc->DeletePoint(_grabbedPoint);
        _grabbedPoint = -1;
        Refresh();
    }
}

void ColorCurvePanel::mouseEnter(wxMouseEvent& event)
{
    SetCursor(wxCURSOR_CROSS);
    mouseMoved(event);
}

void ColorCurvePanel::mouseLeave(wxMouseEvent& event)
{
    SetCursor(wxCURSOR_DEFAULT);
}

void ColorCurvePanel::mouseMoved(wxMouseEvent& event)
{
    static const wxCursor s_sizeWE(wxCURSOR_SIZEWE);
    static const wxCursor s_cross(wxCURSOR_CROSS);

    float x;
    Convert(x, event);
    x = ccSortableColorPoint::Normalise(x);

    if (_cc->NearPoint(x))
    {
        SetCursor(s_sizeWE);
    }
    else
    {
        SetCursor(s_cross);
        std::string time = "";
        if (_start != -1)
        {
            time = std::string(FORMATTIME((int)(_start + (_end - _start) * x))) + ", ";
        }
        SetToolTip(wxString::Format("%s%.1f", time, x * 100));
    }

    if (HasCapture())
    {
        if (x <= _minGrabbedPoint)
        {
            x = _minGrabbedPoint;
        }
        else if (x > _maxGrabbedPoint)
        {
            x = _maxGrabbedPoint;
        }

        if (x != _grabbedPoint)
        {
            xlColor c = _cc->GetValueAt(_grabbedPoint);

            if (_cc->IsSetPoint(_grabbedPoint))
            {
                _cc->SetValueAt(x, c);
            }
            else
            {
                _cc->SetValueAt(x, xlBLACK);
            }
            if (_cc->IsSetPoint(_grabbedPoint))
            {
                _cc->DeletePoint(_grabbedPoint);
            }
            _grabbedPoint = x;

            Refresh();

            std::string time = "";
            if (_start != -1)
            {
                time = std::string(FORMATTIME((int)(_start + (_end - _start) * x))) + ", ";
            }
            SetToolTip(wxString::Format("%s%.1f", time, _grabbedPoint * 100));
        }
    }
}
#pragma endregion Mouse Control

void ColorCurvePanel::DrawHouse(wxAutoBufferedPaintDC& pdc, int x, int height, bool selected, const wxColor& c, wxPointList& pl)
{
    const float hsel = 0.15f;

    // draw filled colour
    pdc.SetPen(*wxTRANSPARENT_PEN);
    pdc.SetBrush(wxBrush(c));
    pdc.DrawPolygon(&pl, x, height);

    HSVValue hsv = wxColourToXlColor(c).asHSV();

    // draw border
    if (hsv.value < 0.6)
    {
        if (selected)
        {
            // draw selected rectangle
            pdc.SetBrush(*wxYELLOW_BRUSH);
            pdc.DrawRectangle(x + pl.front()->x, height - (int)(hsel * (float)height), pl.back()->x - pl.front()->x, (int)(hsel * (float)height));
            pdc.SetPen(wxPen(*wxWHITE, 1));
            pdc.SetBrush(*wxTRANSPARENT_BRUSH);
            pdc.DrawLine(x + pl.front()->x, height - (int)(hsel * (float)height), x + pl.back()->x, height - (int)(hsel * (float)height));
        }

        pdc.SetPen(wxPen(*wxWHITE, 1));
        pdc.SetBrush(*wxTRANSPARENT_BRUSH);
        pdc.DrawPolygon(&pl, x, height);
    }
    else
    {
        if (selected)
        {
            // draw selected rectangle
            pdc.SetBrush(*wxYELLOW_BRUSH);
            pdc.DrawRectangle(x + pl.front()->x, height - (int)(hsel * (float)height), pl.back()->x - pl.front()->x, (int)(hsel * (float)height));
            pdc.SetPen(wxPen(*wxBLACK, 1));
            pdc.SetBrush(*wxTRANSPARENT_BRUSH);
            pdc.DrawLine(x + pl.front()->x, height - (int)(hsel * (float)height), x + pl.back()->x, height - (int)(hsel * (float)height));
        }

        // draw black border
        pdc.SetPen(wxPen(*wxBLACK,1));
        pdc.SetBrush(*wxTRANSPARENT_BRUSH);
        pdc.DrawPolygon(&pl, x, height);
    }
}

void ColorCurvePanel::DrawStopsAsHouses(wxAutoBufferedPaintDC& pdc)
{
    wxSize s = GetSize();
    int width = s.GetWidth() - _totalBorderWidth;
    std::list<ccSortableColorPoint> pts = _cc->GetPoints();

    wxPointList pl;
    pl.push_back(new wxPoint(width*-0.01, 0));
    pl.push_back(new wxPoint(width*-0.01, s.GetHeight()*-0.22));
    pl.push_back(new wxPoint(0, s.GetHeight()*-0.30));
    pl.push_back(new wxPoint(width*0.01, s.GetHeight()*-0.22));
    pl.push_back(new wxPoint(width*0.01, 0));

    if (pts.size() > 0)
    {
        for (auto p = pts.begin()++; p != pts.end(); ++p)
        {
            DrawHouse(pdc, p->x * width, s.GetHeight(), false, xlColorToWxColour(_cc->GetValueAt(p->x)), pl);
        }
    }

    if (_grabbedPoint >= 0)
    {
        DrawHouse(pdc, _grabbedPoint * width, s.GetHeight(), true, xlColorToWxColour(_cc->GetValueAt(_grabbedPoint)), pl);
    }
}

void ColorCurvePanel::DrawTiming(wxAutoBufferedPaintDC& pdc, long timeMS)
{
    wxSize s = GetSize();
    long interval = _end - _start;
    float pos = (float)(timeMS - _start) / (float)interval;
    int x = pos * (s.GetWidth() - _totalBorderWidth);

    pdc.SetPen(BlueOrLightBlue());
    pdc.DrawLine(x, 0, x, s.GetHeight());
}

void ColorCurvePanel::DrawTiming(wxAutoBufferedPaintDC& pdc)
{
    if (_timingElement == nullptr) return;

    EffectLayer* el = _timingElement->GetEffectLayer(0);

    for (int i = 0; i < el->GetEffectCount(); i++)
    {
        Effect* e = el->GetEffect(i);
        if (e->GetStartTimeMS() >= _start || e->GetStartTimeMS() <= _end)
        {
            DrawTiming(pdc, e->GetStartTimeMS());
        }
        if (e->GetEndTimeMS() >= _start || e->GetEndTimeMS() <= _end)
        {
            DrawTiming(pdc, e->GetEndTimeMS());
        }
    }
}

void ColorCurvePanel::DrawStopsAsLines(wxAutoBufferedPaintDC& pdc)
{
    wxSize s = GetSize();
    std::list<ccSortableColorPoint> pts = _cc->GetPoints();

    if (pts.size() > 0)
    {
        pdc.SetPen(wxPen(*wxRED, 3, wxPENSTYLE_SOLID));

        for (auto p = pts.begin()++; p != pts.end(); ++p)
        {
            if (p->x == 1.0)
            {
                pdc.DrawLine(p->x * s.GetWidth() - 2, 0, p->x * s.GetWidth() - 2, s.GetHeight());
            }
            else
            {
                pdc.DrawLine(p->x * s.GetWidth(), 0, p->x * s.GetWidth(), s.GetHeight());
            }
        }
    }

    if (_grabbedPoint >= 0)
    {
        pdc.SetPen(wxPen(*wxBLUE, 3, wxPENSTYLE_SOLID));
        if (_grabbedPoint == 1.0)
        {
            pdc.DrawLine(_grabbedPoint * s.GetWidth() - 2, 0, _grabbedPoint * s.GetWidth() - 2, s.GetHeight());
        }
        else
        {
            pdc.DrawLine(_grabbedPoint * s.GetWidth(), 0, _grabbedPoint * s.GetWidth(), s.GetHeight());
        }
    }
}

void ColorCurvePanel::Paint(wxPaintEvent& event)
{
    wxAutoBufferedPaintDC pdc(this);
    wxSize s = GetSize();

    pdc.SetPen(wxPen(wxSystemSettings::GetColour(wxSYS_COLOUR_FRAMEBK)));
    pdc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_FRAMEBK)));
    pdc.DrawRectangle(0, 0, s.GetWidth(), s.GetHeight());
    pdc.SetBrush(*wxTRANSPARENT_BRUSH);

    if (_cc != nullptr)
    {
        wxBitmap bmp = wxColorCurveRenderer::GetColorCurveImage(*_cc, s.GetWidth(), s.GetHeight(), true);
        pdc.DrawBitmap(bmp, 0, 0);

        //DrawStopsAsLines(pdc);
        DrawStopsAsHouses(pdc);
    }

    DrawTiming(pdc);
}

void ColorCurveDialog::OnCharHook(wxKeyEvent& event)
{
    const int key = event.GetKeyCode();
    if (key == WXK_DELETE || key == WXK_BACK)
    {
        _ccp->Delete();
    }
    else if (key == 'Z' && event.ControlDown())
    {
        _ccp->Undo();
    }
    else
    {
        event.Skip();
    }
}

void ColorCurveDialog::LoadCurve(const wxString& filename)
{
    const std::string id = _cc->GetId(); // loading replaces it
    _cc->LoadXCC(filename);
    if (!_cc->IsOk())
    {
        DisplayError(("Could not load the color curve " + filename).ToStdString(), this);
    }
    _cc->SetId(id);
    _ccp->SetType(_cc->GetType());
    _ccp->Reloaded();
    _ccp->ClearUndo();
    _blendMode->SetStringSelection(_cc->GetType());
}

void ColorCurveDialog::OnLoad(wxCommandEvent& event)
{
    wxString filename = wxFileSelector(_("Choose color curve file"), wxEmptyString, wxEmptyString, wxEmptyString, "Color Curve files (*.xcc)|*.xcc", wxFD_OPEN, this);
    if (!filename.IsEmpty())
    {
        LoadCurve(filename);
    }
}

void ColorCurveDialog::LoadPreset(const wxString& filename)
{
    if (_ccp->IsDirty() && wxMessageBox(_("Replace the color curve you changed with this preset?"), _("Replace Color Curve"), wxYES_NO | wxCENTER, this) == wxNO)
    {
        return;
    }
    LoadCurve(filename);
}

void ColorCurveDialog::OnExport(wxCommandEvent& event)
{
    wxLogNull logNo; //kludge: avoid "error 0" message from wxWidgets after new file is written
    wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, "ColorCurve", wxEmptyString, "Color Curves (*.xcc)|*.xcc", wxFD_SAVE | wxFD_OVERWRITE_PROMPT, this);
    if (filename.IsEmpty()) return;

    wxFile f(filename);
    
    spdlog::info("Saving to xcc file {}.", filename.ToStdString());

    if (!f.Create(filename, true) || !f.IsOpened())
    {
        DisplayError(wxString::Format("Unable to create file %s. Error %d\n", filename, f.GetLastError()).ToStdString());
        return;
    }

    _cc->SetActive(true);

    wxString v = xlights_version_string;
    f.Write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<colorcurve \n");
    f.Write(wxString::Format("data=\"%s\" ", (const char *)_cc->Serialise().c_str()));
    f.Write(wxString::Format("SourceVersion=\"%s\" ", v));
    f.Write(" >\n");
    f.Write("</colorcurve>");
    f.Close();

    _exported = true;

    _ccp->ClearUndo();

    PopulatePresets();
}
