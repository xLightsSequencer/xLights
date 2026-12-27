/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "PathGenerationDialog.h"
#include "ModelEditorLayout.h"

#include <algorithm>
#include <cmath>

#include <wx/intl.h>
#include <wx/string.h>

#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/dcbuffer.h>
#include <wx/msgdlg.h>
#include <wx/settings.h>
#include <wx/log.h>

#include "render/ValueCurve.h"
#include "utils/ExternalHooks.h"
#include "shared/utils/wxUtilities.h"

#include <log.h>

PathGenerationDialog::PathGenerationDialog(wxWindow* parent, const std::string& showFolder, wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Generate 2D Path"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER|wxMAXIMIZE_BOX)
{
    _showFolder = showFolder;
    _points.push_back({ 0.3, 0.3 });
    _points.push_back({ 0.6, 0.6 });
    const int margin = FromDIP(10);
    const int gap = FromDIP(5);
    auto* top = new wxBoxSizer(wxVERTICAL);

#ifdef __WXOSX__
    const wxString help = _("Double-click to add a point at the end, or on a line to add one there. Drag a point to move it. Delete removes the selected point, Cmd+Z undoes the last change.");
#else
    const wxString help = _("Double-click to add a point at the end, or on a line to add one there. Drag a point to move it. Delete removes the selected point, Ctrl+Z undoes the last change.");
#endif
    top->Add(ModelEditorLayout::NewHelpText(this, help), 0, wxLEFT | wxRIGHT | wxTOP, margin);

    Panel1 = new wxPanel(this, wxID_ANY);
    Panel1->SetMinSize(FromDIP(wxSize(400, 240)));
    // The frame is drawn inside the panel, so this lines it up with the rows below.
    top->Add(Panel1, 1, wxEXPAND | wxALL, margin - Border());

    auto* turn = new wxBoxSizer(wxHORIZONTAL);
    Button_FlipX = new wxButton(this, wxID_ANY, _("Flip Left to Right"));
    turn->Add(Button_FlipX, 0, wxRIGHT, gap);
    Button_FlipY = new wxButton(this, wxID_ANY, _("Flip Top to Bottom"));
    turn->Add(Button_FlipY, 0, wxRIGHT, gap);
    Button_Rotate = new wxButton(this, wxID_ANY, _("Rotate"));
    turn->Add(Button_Rotate, 0);
    top->Add(turn, 0, wxLEFT | wxRIGHT, margin);

    auto* image = new wxFlexGridSizer(0, 2, gap, margin);
    image->AddGrowableCol(1);
    image->Add(new wxStaticText(this, wxID_ANY, _("Background image")), 0, wxALIGN_CENTER_VERTICAL);
    FilePickerCtrl1 = new wxFilePickerCtrl(this, wxID_ANY, wxEmptyString, _("Select an image file"), "*.jpg;*.gif;*.png;*.bmp;*.jpeg;*.webp", wxDefaultPosition, wxDefaultSize, wxFLP_FILE_MUST_EXIST|wxFLP_OPEN|wxFLP_USE_TEXTCTRL);
    FilePickerCtrl1->SetToolTip(_("A picture to trace, such as a photo of the prop. It is not saved with the path."));
    ModelEditorLayout::ConfirmOnEnter(FilePickerCtrl1);
    image->Add(FilePickerCtrl1, 1, wxEXPAND);
    image->Add(new wxStaticText(this, wxID_ANY, _("Image visibility")), 0, wxALIGN_CENTER_VERTICAL);
    Slider_Brightness = new wxSlider(this, wxID_ANY, 100, 0, 100);
    image->Add(Slider_Brightness, 1, wxEXPAND);
    top->Add(image, 0, wxEXPAND | wxALL, margin);

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    Button_Load = new wxButton(this, wxID_ANY, _("Open..."));
    Button_Load->SetToolTip(_("Opens a path that was saved as two value curves."));
    buttons->Add(Button_Load, 0, wxALIGN_CENTER_VERTICAL);
    buttons->AddStretchSpacer();
    auto* standard = new wxStdDialogButtonSizer();
    Button_Generate = new wxButton(this, wxID_ANY, _("Save as Value Curves..."));
    Button_Generate->SetToolTip(_("Saves two value curves, one for X and one for Y. Use them for the position settings of an effect."));
    standard->SetAffirmativeButton(Button_Generate);
    Button_Close = new wxButton(this, wxID_CLOSE);
    standard->SetCancelButton(Button_Close);
    standard->Realize();
    Button_Generate->SetDefault();
    SetEscapeId(wxID_CLOSE);
    buttons->Add(standard, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, margin);
    top->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, margin);

    SetSizer(top);
    top->SetSizeHints(this);
    SetSize(FromDIP(wxSize(640, 640)));
    ModelEditorLayout::LimitToScreen(this);

    Panel1->Bind(wxEVT_PAINT, &PathGenerationDialog::OnPanel1Paint, this);
    Panel1->Bind(wxEVT_KEY_DOWN, &PathGenerationDialog::OnPanel1KeyDown, this);
    Panel1->Bind(wxEVT_LEFT_DOWN, &PathGenerationDialog::OnPanel1LeftDown, this);
    Panel1->Bind(wxEVT_LEFT_UP, &PathGenerationDialog::OnPanel1LeftUp1, this);
    Panel1->Bind(wxEVT_LEFT_DCLICK, &PathGenerationDialog::OnPanel1LeftDClick, this);
    Panel1->Bind(wxEVT_RIGHT_DOWN, &PathGenerationDialog::OnPanel1RightDown, this);
    Panel1->Bind(wxEVT_MOTION, &PathGenerationDialog::OnPanel1MouseMove, this);
    Panel1->Bind(wxEVT_SIZE, &PathGenerationDialog::OnPanel1Resize, this);
    FilePickerCtrl1->Bind(wxEVT_FILEPICKER_CHANGED, &PathGenerationDialog::OnFilePickerCtrl1FileChanged, this);
    Slider_Brightness->Bind(wxEVT_SLIDER, &PathGenerationDialog::OnSlider_BrightnessChanged, this);
    Button_FlipX->Bind(wxEVT_BUTTON, &PathGenerationDialog::OnButton_FlipXClick, this);
    Button_FlipY->Bind(wxEVT_BUTTON, &PathGenerationDialog::OnButton_FlipYClick, this);
    Button_Rotate->Bind(wxEVT_BUTTON, &PathGenerationDialog::OnButton_RotateClick, this);
    // On Windows a clicked button keeps the focus, and Ctrl+Z must undo the turn from there too.
    for (auto* button : { Button_FlipX, Button_FlipY, Button_Rotate }) {
        button->Bind(wxEVT_KEY_DOWN, &PathGenerationDialog::OnPanel1KeyDown, this);
    }
    Button_Load->Bind(wxEVT_BUTTON, &PathGenerationDialog::OnButton_LoadClick, this);
    Button_Generate->Bind(wxEVT_BUTTON, &PathGenerationDialog::OnButton_GenerateClick, this);
    Button_Generate->Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& event) { event.Enable(TotalLength() > 0); });
    Button_Close->Bind(wxEVT_BUTTON, &PathGenerationDialog::OnButton_CloseClick, this);

    Slider_Brightness->SetValue(20); // start dim by default
    RegenerateImage();
    Panel1->SetBackgroundStyle(wxBG_STYLE_PAINT);
    Panel1->SetFocus();
}

PathGenerationDialog::~PathGenerationDialog()
{
}

void PathGenerationDialog::OnButton_LoadClick(wxCommandEvent& event)
{
    wxLogNull logNo;

    ValueCurve vc1("");
    ValueCurve vc2("");
    vc1.SetActive(true);
    vc2.SetActive(true);
    vc1.SetId("Dummy");
    vc2.SetId("Dummy");
    vc1.SetType("Custom");
    vc2.SetType("Custom");

    std::string vcf = ValueCurve::GetValueCurveFolder(_showFolder);

    wxString filename = wxFileSelector(_("Choose value curve file"), vcf, wxEmptyString, wxEmptyString, "Value Curve files (*.xvc)|*.xvc", wxFD_OPEN);
    if (filename.IsEmpty()) return;

    if (unsaved && wxMessageBox(_("The path has not been saved. Replace it with the one from the file?"), _("Generate 2D Path"),
                                wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) {
        return;
    }

    _points.clear();
    _selected = -1;
    _movefrom = {-1, -1};
    _undo.clear();

    wxFileName fn(filename);
    if (fn.GetName().Last() == 'Y')
    {
        vc2.LoadXVC(fn.GetFullPath().ToStdString());
        wxFileName fn2 = fn;
        fn2.SetName(fn.GetName().Left(fn.GetName().Length() - 1) + "X");
        if (FileExists(fn2))
        {
            vc1.LoadXVC(fn2.GetFullPath().ToStdString());
        }
    }
    else if (fn.GetName().Last() == 'X')
    {
        vc1.LoadXVC(fn.GetFullPath().ToStdString());
        wxFileName fn2 = fn;
        fn2.SetName(fn.GetName().Left(fn.GetName().Length() - 1) + "Y");
        if (FileExists(fn2)) {
            vc2.LoadXVC(fn2.GetFullPath().ToStdString());
        }
    }
    else
    {
        vc1.LoadXVC(fn.GetFullPath().ToStdString());
    }

    auto p1 = vc1.GetPoints();
    auto p2 = vc2.GetPoints();

    auto itx = p1.begin();
    auto ity = p2.begin();

    while (itx != p1.end() || ity != p2.end())
    {
        if (itx != p1.end() && ity != p2.end())
        {
            if (itx->x == ity->x)
            {
                _points.emplace_back(std::pair<float, float>(itx->y, ity->y));
                ++itx;
                ++ity;
            }
            else if (itx->x < ity->x)
            {
                _points.emplace_back(std::pair<float,float>(itx->y, 0.0f));
                ++itx;
            }
            else
            {
                _points.emplace_back(std::pair<float, float>(0.0f, ity->y));
                ++ity;
            }
        }
        else if (itx != p1.end())
        {
            _points.emplace_back(std::pair<float, float>(itx->y, 0.0f));
            ++itx;
        }
        else if (ity != p2.end())
        {
            _points.emplace_back(std::pair<float, float>(0.0f, ity->y));
            ++ity;
        }
        else
        {
            wxASSERT(false);
        }
    }
    unsaved = false;
    Panel1->Refresh(true);
}

float PathGenerationDialog::TotalLength() const
{
    float len = 0.0;
    auto last = _points.begin();
    bool first = true;

    for (auto pt = begin(_points); pt != end(_points); ++pt)
    {
        if (first)
        {
            first = false;
        }
        else
        {
            len += GetDistance(*last, *pt);
        }
        last = pt;
    }
    return len;
}

float PathGenerationDialog::GetDistance(const std::pair<float, float>& pt1, const std::pair<float, float>& pt2)
{
    return sqrt((pt2.first - pt1.first) * (pt2.first - pt1.first) + (pt2.second - pt1.second) * (pt2.second - pt1.second));
}

void PathGenerationDialog::OnButton_GenerateClick(wxCommandEvent& event)
{
    wxLogNull logNo;
    std::string vcf = ValueCurve::GetValueCurveFolder(_showFolder);

    wxString filename = wxFileSelector(_("Value curve file to save"), vcf, wxEmptyString, wxEmptyString, "Value Curve files (*.xvc)|*.xvc", wxFD_SAVE);
    if (filename.IsEmpty()) return;

    // if it ends in x or y ... remove it
    wxFileName fn(filename);
    if (fn.GetName().Lower().EndsWith("x") || fn.GetName().Lower().EndsWith("y"))
    {
        fn.SetName(fn.GetName().Left(fn.GetName().Length() - 1));
        filename = fn.GetFullPath();
    }

    wxFileName fn1(filename);
    fn1.SetName(fn1.GetName() + "X");
    wxFileName fn2(filename);
    fn2.SetName(fn2.GetName() + "Y");

    if (FileExists(fn1.GetFullPath()) || FileExists(fn2.GetFullPath()))
    {
        if (wxMessageBox("Replace the value curves that have this name?", "Replace Value Curves", wxYES_NO, this) == wxNO) return;
    }

    ValueCurve vc1("");
    ValueCurve vc2("");
    vc1.SetActive(true);
    vc2.SetActive(true);
    vc1.SetType("Custom");
    vc2.SetType("Custom");

    float totallen = TotalLength();
    auto last = _points.begin();
    bool first = true;
    float x = 0.0;
    for (auto pt = begin(_points); pt != end(_points); ++pt)
    {
        if (first)
        {
            first = false;
        }
        else
        {
            float thislen = GetDistance(*last, *pt);
            x += thislen / totallen;
            wxASSERT(x <= 1.001);
            if (x > 1.0) x = 1.0;
        }
        vc1.SetValueAt(x, pt->first);
        vc2.SetValueAt(x, pt->second);
        last = pt;
    }
    wxASSERT(x >= 0.999 && x <= 1.0);

    vc1.SaveXVC(fn1.GetFullPath().ToStdString());
    vc2.SaveXVC(fn2.GetFullPath().ToStdString());

    unsaved = false;
}

void PathGenerationDialog::OnButton_CloseClick(wxCommandEvent& event)
{
    if (unsaved)
    {
        if (wxMessageBox("The path has not been saved. Close anyway?", "Generate 2D Path", wxYES_NO | wxNO_DEFAULT, this) == wxNO)
        {
            return;
        }
    }
    EndDialog(wxID_CLOSE);
}

wxPoint PathGenerationDialog::CreatePoint(const std::pair<float, float>& pt) const
{
    auto size = Panel1->GetSize();
    return wxPoint(pt.first * (size.GetWidth() - 2 * Border()) + Border(),
                   size.GetHeight() - Border() - pt.second * (size.GetHeight() - 2 * Border()));
}

void PathGenerationDialog::OnPanel1Paint(wxPaintEvent& event)
{
    wxAutoBufferedPaintDC pdc(Panel1);

    const wxColour lineColour = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
    const int lineWidth = FromDIP(1);
    const int pointSize = FromDIP(9);
    auto drawPoint = [&](const std::pair<float, float>& pt, const wxColour& colour) {
        pdc.SetPen(wxPen(lineColour, lineWidth));
        pdc.SetBrush(wxBrush(colour));
        const auto point = CreatePoint(pt);
        pdc.DrawRectangle(point.x - pointSize / 2, point.y - pointSize / 2, pointSize, pointSize);
    };

    pdc.SetBackground(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW)));
    pdc.Clear();

    pdc.SetPen(wxPen(LightOrMediumGrey(), lineWidth));
    pdc.SetBrush(*wxTRANSPARENT_BRUSH);
    pdc.DrawRectangle(Border(), Border(), Panel1->GetSize().GetWidth() - 2 * Border(),
        Panel1->GetSize().GetHeight() - 2 * Border());

    if (_image.get() != nullptr)
    {
        pdc.DrawBitmap(*_image, 0, 0);
    }

    if (_points.size() > 1)
    {
        int l = 0;
        int p = 1;
        auto last = _points.begin();
        for (auto it = std::next(_points.begin()); it != _points.end(); ++it)
        {
            if (l == _selected || p == _selected)
            {
                pdc.SetPen(wxPen(*wxGREEN, FromDIP(3)));
            }
            else
            {
                pdc.SetPen(wxPen(lineColour, 2 * lineWidth));
            }
            pdc.DrawLine(CreatePoint(*last), CreatePoint(*it));
            last = it;
            ++l;
            ++p;
        }
    }

    for (auto pt = _points.begin(); pt != _points.end(); ++pt)
    {
        drawPoint(*pt, pt == _points.begin() ? *wxCYAN : *wxBLUE);
    }

    if (_selected >= 0)
    {
        drawPoint(*GetPoint(_selected), *wxRED);
    }
}

void PathGenerationDialog::OnPanel1KeyDown(wxKeyEvent& event)
{
    if (event.GetKeyCode() == WXK_DELETE || event.GetKeyCode() == WXK_BACK)
    {
        if (_selected >= 0)
        {
            unsaved = true;
            auto it = GetPoint(_selected);
            _undo.push_back({ _selected, "delete", *it });
            _points.erase(it);
            Panel1->Refresh(true);
            _selected = -1;
        }
    }
    else if ((event.GetKeyCode() == 'Z' || event.GetKeyCode() == 'z') && (event.ControlDown() || event.CmdDown()))
    {
        if (_undo.size() > 0)
        {
            unsaved = true;
            auto undo = _undo.back();
            //auto[index, action, pos] = undo;
            int index;
            std::string action;
            std::pair<float, float> pos;
            std::tie(index, action, pos) = undo;
            _undo.pop_back();
            _selected = -1;
            if (action == "add")
            {
                auto it = GetPoint(index);
                _points.erase(it);
            }
            else if (action == "delete")
            {
                if (index == 0)
                {
                    _points.push_front(pos);
                }
                else
                {
                    auto it = GetPoint(index - 1);
                    _points.insert(next(it), pos);
                }
            }
            else if (action == "movefrom")
            {
                auto it = GetPoint(index);
                *it = pos;
            }
            else if (action == "flipx")
            {
                FlipX();
            }
            else if (action == "flipy")
            {
                FlipY();
            }
            else if (action == "rotate")
            {
                SwapXY();
                FlipX();
            }
            Panel1->Refresh(true);
        }
    }
    else
    {
        event.Skip();
    }
}

// The nearest point other than start within reach of the mouse. Points in the
// same place are taken in turn, so that clicking again reaches the one below.
int PathGenerationDialog::GetMouseOverPoint(const std::pair<float, float>& pt, int start, int reach) const
{
    const wxPoint mouse = CreatePoint(pt);
    std::vector<wxPoint> points;
    for (const auto& p : _points)
    {
        points.push_back(CreatePoint(p));
    }

    const int count = (int)points.size();
    int nearest = -1;
    double nearestDistance = FromDIP(reach);
    for (int i = 1; i <= count; ++i)
    {
        const int pos = (start + i) % count;
        const double distance = std::hypot(points[pos].x - mouse.x, points[pos].y - mouse.y);
        if (pos != start && (distance < nearestDistance || (nearest < 0 && distance == nearestDistance)))
        {
            nearest = pos;
            nearestDistance = distance;
        }
    }
    return nearest;
}

int PathGenerationDialog::GetMouseOverLine(const std::pair<float, float>& pt) const
{
    if (_points.size() < 2) return -1;

    const wxPoint mouse = CreatePoint(pt);
    int pos = 0;
    auto last = _points.begin();
    for (auto p = next(_points.begin()); p != _points.end(); ++p)
    {
        if (DistanceFromLine(mouse, CreatePoint(*last), CreatePoint(*p)) <= FromDIP(5))
        {
            return pos;
        }
        last = p;
        pos++;
    }

    return -1;
}

double PathGenerationDialog::DistanceFromLine(const wxPoint& pt, const wxPoint& from, const wxPoint& to)
{
    const double dx = to.x - from.x;
    const double dy = to.y - from.y;
    const double length = dx * dx + dy * dy;
    const double t = length == 0 ? 0 : std::clamp(((pt.x - from.x) * dx + (pt.y - from.y) * dy) / length, 0.0, 1.0);
    return std::hypot(from.x + t * dx - pt.x, from.y + t * dy - pt.y);
}

std::list<std::pair<float,float>>::iterator PathGenerationDialog::GetPoint(int index)
{
    wxASSERT(index < (int)_points.size());
    std::list<std::pair<float, float>>::iterator it = _points.begin();
    advance(it, index);
    return it;
}

#pragma region Mouse Handling

std::pair<float, float> PathGenerationDialog::ConvertMousePosition(const wxPoint& pt) const
{
    std::pair<float, float> res;
    auto size = Panel1->GetSize();
    res.first = static_cast<float>(pt.x - Border()) / (size.GetWidth() - 2 * Border());
    res.second = static_cast<float>(size.GetHeight() - pt.y - Border()) / (size.GetHeight() - 2 * Border());
    if (res.first < 0) res.first = 0;
    if (res.second < 0) res.second = 0;
    if (res.first > 1) res.first = 1;
    if (res.second > 1) res.second = 1;
    return res;
}

void PathGenerationDialog::OnPanel1LeftDown(wxMouseEvent& event)
{
    Panel1->SetFocus(); // for the Delete and undo keys
    auto pt = ConvertMousePosition(event.GetPosition());
    int closept = GetMouseOverPoint(pt, -1);

    // if we are close to an existing point then assume they meant that point
    if (closept >= 0)
    {
        auto it = GetPoint(closept);
        pt = *it;
        if (closept != _selected)
        {
            _selected = -1;
        }
        else
        {
            _movefrom = pt;
        }
    }
    else
    {
        _selected = -1;
    }

    auto overpt = GetMouseOverPoint(pt, _selected, SAME_PLACE);
    if (overpt >= 0)
    {
        _selected = overpt;
        _movefrom = *GetPoint(overpt);
    }
    if (_selected >= 0)
    {
        _grabOffset = event.GetPosition() - CreatePoint(*GetPoint(_selected));
    }
    Panel1->Refresh(true);
}

void PathGenerationDialog::OnPanel1MouseMove(wxMouseEvent& event)
{
    static const wxCursor s_closedHand(wxCURSOR_CLOSED_HAND);
    static const wxCursor s_openHand(wxCURSOR_OPEN_HAND);
    static const wxCursor s_bullseye(wxCURSOR_BULLSEYE);
    static const wxCursor s_cross(wxCURSOR_CROSS);

    const bool dragging = _selected >= 0 && event.m_leftDown;
    auto pt = ConvertMousePosition(dragging ? event.GetPosition() - _grabOffset : event.GetPosition());

    // selected so we need to move the selected point
    if (dragging)
    {
        if (pt.first >= 0 && pt.first <= 1 && pt.second >= 0 && pt.second <= 1)
        {
            auto closept = GetMouseOverPoint(pt, _selected, SAME_PLACE);

            // magnetic attraction to close nodes
            if (closept >= 0 && closept != _selected)
            {
                auto cp = GetPoint(closept);
                pt.first = cp->first;
                pt.second = cp->second;
            }

            auto it = GetPoint(_selected);
            unsaved = unsaved || *it != pt;
            it->first = pt.first;
            it->second = pt.second;
            Panel1->Refresh(true);
        }
    }

    int overpt = GetMouseOverPoint(pt, -1);
    int overline = GetMouseOverLine(pt);

    if (overpt >= 0)
    {
        if (_selected >= 0 && event.m_leftDown)
        {
            Panel1->SetCursor(s_closedHand);
        }
        else
        {
            Panel1->SetCursor(s_openHand);
        }
    }
    else if (overline >= 0)
    {
        Panel1->SetCursor(s_bullseye);
    }
    else
    {
        Panel1->SetCursor(s_cross);
    }
}

void PathGenerationDialog::OnPanel1RightDown(wxMouseEvent& event)
{
    _selected = -1;
    Panel1->Refresh(true);
}

void PathGenerationDialog::OnPanel1LeftDClick(wxMouseEvent& event)
{
    unsaved = true;
    _selected = -1;
    _grabOffset = wxPoint();
    auto pt = ConvertMousePosition(event.GetPosition());
    auto overline = GetMouseOverLine(pt);
    auto overpoint = GetMouseOverPoint(pt, -1);

    if (overline >= 0 && overpoint < 0)
    {
        auto it = GetPoint(overline);
        _points.insert(next(it), pt);
        _selected = overline + 1;
        _movefrom = pt;
        _undo.push_back({ _selected, "add", pt });
    }
    else
    {
        _points.emplace_back(pt);
        _selected = _points.size() - 1;
        _movefrom = pt;
        _undo.push_back({_selected, "add", pt});
    }
    Panel1->Refresh(true);
}

void PathGenerationDialog::OnPanel1LeftUp1(wxMouseEvent& event)
{
    if (_selected >= 0)
    {
        auto it = GetPoint(_selected);
        if (*it != _movefrom)
        {
            _undo.push_back({ _selected, "movefrom", _movefrom });
        }
    }
}

#pragma endregion Mouse Handling

void PathGenerationDialog::OnPanel1Resize(wxSizeEvent& event)
{
    RegenerateImage();
    Panel1->Refresh(true);
}

void PathGenerationDialog::OnFilePickerCtrl1FileChanged(wxFileDirPickerEvent& event)
{
    const wxString path = FilePickerCtrl1->GetFileName().GetFullPath();
    if (path != "") {
        ObtainAccessToURL(path);
    }
    RegenerateImage();
}

void PathGenerationDialog::OnSlider_BrightnessChanged(wxCommandEvent& event)
{
    RegenerateImage();
}

void PathGenerationDialog::RegenerateImage()
{
    bool success = FileExists(FilePickerCtrl1->GetFileName().GetFullPath());
    if (success)
    {
        wxImage image(FilePickerCtrl1->GetFileName().GetFullPath());
        success = image.IsOk();

        if (success)
        {
            auto size = Panel1->GetSize();
            image.Rescale(size.GetWidth(), size.GetHeight());

            image.InitAlpha();
            int alpha = (Slider_Brightness->GetValue() * 255) / 100;

            for (int x = 0; x < image.GetWidth(); x++)
            {
                for (int y = 0; y < image.GetHeight(); y++)
                {
                    image.SetAlpha(x, y, alpha);
                }
            }

            _image = std::make_unique<wxBitmap>(wxBitmap(image));
        }
    }

    if (!success)
    {
        _image = nullptr;
    }
    Slider_Brightness->Enable(_image != nullptr);
    Panel1->Refresh(true);
}

void PathGenerationDialog::FlipX()
{
    for (auto& pt : _points)
    {
        pt.first = 1.0 - pt.first;
    }
}

void PathGenerationDialog::FlipY()
{
    for (auto& pt : _points)
    {
        pt.second = 1.0 - pt.second;
    }
}

void PathGenerationDialog::SwapXY()
{
    for (auto& pt : _points)
    {
        std::swap(pt.first, pt.second);
    }
}

void PathGenerationDialog::OnButton_FlipXClick(wxCommandEvent& event)
{
    unsaved = true;
    FlipX();
    _undo.push_back({ -1, "flipx", {} });
    Panel1->Refresh(true);
}

void PathGenerationDialog::OnButton_FlipYClick(wxCommandEvent& event)
{
    unsaved = true;
    FlipY();
    _undo.push_back({ -1, "flipy", {} });
    Panel1->Refresh(true);
}

void PathGenerationDialog::OnButton_RotateClick(wxCommandEvent& event)
{
    unsaved = true;
    FlipX();
    SwapXY();
    _undo.push_back({ -1, "rotate", {} });
    Panel1->Refresh(true);
}
