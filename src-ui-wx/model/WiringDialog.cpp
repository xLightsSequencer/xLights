/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/intl.h>
#include <wx/string.h>

#include <algorithm>
#include <map>
#include <list>
#include <cmath>

#include <wx/button.h>
#include <wx/position.h>
#include <wx/dcmemory.h>
#include <wx/dcscreen.h>
#include <wx/image.h>
#include <wx/menu.h>
#include <wx/filepicker.h>
#include <wx/cmndata.h>
#include <wx/prntbase.h>
#include <wx/msgdlg.h>
#include <wx/filedlg.h>

#include "cad/DXFWriter.h"

#include "ModelEditorLayout.h"
#include "WiringDialog.h"
#include "models/Model.h"

#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "settings/XLightsConfigAdapter.h"

#include <log.h>

#define MINFONTSIZE 8
#define MAXFONTSIZE 72
#define FONTSIZEINCREMENT 4

const long WiringDialog::ID_MNU_RESET = wxNewId();
const long WiringDialog::ID_MNU_EXPORT = wxNewId();
const long WiringDialog::ID_MNU_EXPORTLARGE = wxNewId();
const long WiringDialog::ID_MNU_EXPORTDXF = wxNewId();
const long WiringDialog::ID_MNU_PRINT = wxNewId();
const long WiringDialog::ID_MNU_DARK = wxNewId();
const long WiringDialog::ID_MNU_GRAY = wxNewId();
const long WiringDialog::ID_MNU_LIGHT = wxNewId();
const long WiringDialog::ID_MNU_FRONT = wxNewId();
const long WiringDialog::ID_MNU_REAR = wxNewId();
const long WiringDialog::ID_MNU_FONTSMALLER = wxNewId();
const long WiringDialog::ID_MNU_FONTLARGER = wxNewId();
const long WiringDialog::ID_MNU_ROTATE = wxNewId();

WiringDialog::WiringDialog(wxWindow* parent, wxString modelname, wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, wxString::Format(_("Wiring - %s"), modelname), wxDefaultPosition, wxDefaultSize, wxCAPTION|wxRESIZE_BORDER|wxCLOSE_BOX|wxMAXIMIZE_BOX)
{
    _rear = true;
    _multilight = false;
    _cols = 1;
    _rows = 1;
    _rotated = false;
    _rotation = 0;

    auto* config = GetXLightsConfig();
    const long theme = config->ReadLong("xLightsWDTheme", -1);
    if (theme >= COLORTHEMETYPE::DARK && theme <= COLORTHEMETYPE::LIGHT) {
        SetColorTheme((COLORTHEMETYPE)theme);
    } else {
        SetColorTheme(IsDarkMode() ? COLORTHEMETYPE::DARK : COLORTHEMETYPE::LIGHT);
    }

    const int margin = FromDIP(10);
    const int gap = FromDIP(5);
    auto* top = new wxBoxSizer(wxVERTICAL);

    auto* view = new wxBoxSizer(wxHORIZONTAL);
    auto addLabel = [&](wxSizer* row, const wxString& label) {
        row->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    };
    auto run = [this](long command) {
        return [this, command](wxCommandEvent&) {
            wxCommandEvent event(wxEVT_MENU, command);
            OnPopup(event);
        };
    };
    addLabel(view, _("View from"));
    Choice_View = new wxChoice(this, wxID_ANY);
    Choice_View->Append(_("Rear"));
    Choice_View->Append(_("Front"));
    Choice_View->SetToolTip(_("You see the rear of the prop while you wire it. From the front everything is mirrored."));
    view->Add(Choice_View, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    auto* rotate = new wxButton(this, wxID_ANY, _("Rotate"));
    rotate->SetToolTip(_("Turns the drawing by 90 degrees."));
    view->Add(rotate, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    CheckBox_3D = new wxCheckBox(this, wxID_ANY, _("3D (drag to rotate)"));
    view->Add(CheckBox_3D, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    addLabel(view, _("Text size"));
    Slider_FontSize = new wxSlider(this, wxID_ANY, 12, MINFONTSIZE, MAXFONTSIZE);
    view->Add(Slider_FontSize, 1, wxALIGN_CENTER_VERTICAL);
    top->Add(view, 0, wxEXPAND | wxALL, margin);

    StaticBitmap_Wiring = new WiringStaticBitmap(this, wxID_ANY, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxSIMPLE_BORDER);
    StaticBitmap_Wiring->SetMinSize(FromDIP(wxSize(400, 300)));
    top->Add(StaticBitmap_Wiring, 1, wxEXPAND | wxLEFT | wxRIGHT, margin);
    top->Add(ModelEditorLayout::NewHelpText(this, _("Scroll to zoom. Double-click to see the whole drawing again."), 0), 0, wxLEFT | wxRIGHT | wxTOP, margin);

    auto* bottom = new wxBoxSizer(wxHORIZONTAL);
    addLabel(bottom, _("Colors"));
    Choice_Theme = new wxChoice(this, wxID_ANY);
    Choice_Theme->Append(_("Dark"));
    Choice_Theme->Append(_("Gray"));
    Choice_Theme->Append(_("Light"));
    bottom->Add(Choice_Theme, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    auto* exportButton = new wxButton(this, wxID_ANY, _("Export..."));
    bottom->Add(exportButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    auto* print = new wxButton(this, wxID_ANY, _("Print..."));
    bottom->Add(print, 0, wxALIGN_CENTER_VERTICAL);
    bottom->AddStretchSpacer();
    auto* close = new wxButton(this, wxID_CLOSE);
    close->SetDefault();
    SetEscapeId(wxID_CLOSE);
    bottom->Add(close, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, margin);
    top->Add(bottom, 0, wxEXPAND | wxALL, margin);

    SetSizer(top);
    top->SetSizeHints(this);

    Bind(wxEVT_SIZE, &WiringDialog::OnResize, this);
    Slider_FontSize->Bind(wxEVT_SLIDER, &WiringDialog::OnFontSizeSliderChanged, this);
    CheckBox_3D->Bind(wxEVT_CHECKBOX, &WiringDialog::On3DCheckBoxChanged, this);
    rotate->Bind(wxEVT_BUTTON, run(ID_MNU_ROTATE));
    print->Bind(wxEVT_BUTTON, run(ID_MNU_PRINT));
    Choice_View->Bind(wxEVT_CHOICE, [run](wxCommandEvent& event) {
        run(event.GetSelection() == 0 ? ID_MNU_REAR : ID_MNU_FRONT)(event);
    });
    Choice_Theme->Bind(wxEVT_CHOICE, [run](wxCommandEvent& event) {
        const long themes[] = { ID_MNU_DARK, ID_MNU_GRAY, ID_MNU_LIGHT };
        run(themes[event.GetSelection()])(event);
    });
    exportButton->Bind(wxEVT_BUTTON, [this, exportButton](wxCommandEvent&) {
        wxMenu menu;
        menu.Append(ID_MNU_EXPORT, _("Picture as Shown..."));
        menu.Append(ID_MNU_EXPORTLARGE, _("Large Picture..."));
        menu.Bind(wxEVT_MENU, &WiringDialog::OnPopup, this);
        exportButton->PopupMenu(&menu, 0, exportButton->GetSize().y);
    });
    StaticBitmap_Wiring->Bind(wxEVT_CONTEXT_MENU, &WiringDialog::RightClick, this);
    ShowSettings();

    // We redraw the whole bitmap on every update, so suppress the default
    // background erase to avoid a white flash between the erase and repaint.
    StaticBitmap_Wiring->SetBackgroundStyle(wxBG_STYLE_PAINT);

    // We always hand it a bitmap already sized to match the control's client
    // area, so it should never need to scale/stretch what we give it.
    StaticBitmap_Wiring->SetScaleMode(wxStaticBitmapBase::Scale_None);

    // Pan and zoom events
    StaticBitmap_Wiring->Connect(wxEVT_LEFT_DOWN, (wxObjectEventFunction)& WiringDialog::LeftDown, nullptr, this);
    StaticBitmap_Wiring->Connect(wxEVT_LEFT_UP, (wxObjectEventFunction)& WiringDialog::LeftUp, nullptr, this);
    StaticBitmap_Wiring->Connect(wxEVT_MOTION, (wxObjectEventFunction)& WiringDialog::Motion, nullptr, this);
    StaticBitmap_Wiring->Connect(wxEVT_MOUSE_CAPTURE_LOST, (wxObjectEventFunction)& WiringDialog::CaptureLost, nullptr, this);
    StaticBitmap_Wiring->Connect(wxEVT_MOUSEWHEEL, (wxObjectEventFunction)& WiringDialog::MouseWheel, nullptr, this);
    StaticBitmap_Wiring->Connect(wxEVT_MAGNIFY, (wxObjectEventFunction)& WiringDialog::Magnify, nullptr, this);
    StaticBitmap_Wiring->Connect(wxEVT_LEFT_DCLICK, (wxObjectEventFunction)& WiringDialog::LeftDClick, nullptr, this);

    _modelname = modelname;

    config->Read("xLightsWDFontSize", &_fontSize, 12);
    if (_fontSize < MINFONTSIZE) _fontSize = MINFONTSIZE;
    if (_fontSize > MAXFONTSIZE) _fontSize = MAXFONTSIZE;
    Slider_FontSize->SetValue(_fontSize);

    wxPoint loc(-1, -1);
    wxSize sz;
    LoadWindowPosition("xLightsWiringDialogPosition", sz, loc);
    if (loc.x != -1) {
        sz.IncTo(GetMinSize());
        SetPosition(loc);
        SetSize(sz);
    } else {
        SetSize(FromDIP(wxSize(700, 700)));
    }
    ModelEditorLayout::LimitToScreen(this);
    Layout();
    EnsureWindowHeaderIsOnScreen(this);
}

void WiringDialog::SetColorTheme(COLORTHEMETYPE themeType) {
    _selectedTheme.type = themeType;

    switch (themeType) {
        case COLORTHEMETYPE::DARK:
            _selectedTheme.multiLightDark = true;
            _selectedTheme.background = *wxBLACK;
            _selectedTheme.messageFill = *wxWHITE;
            _selectedTheme.messageAltFill = wxColour(255, 140, 0);
            _selectedTheme.messageOutline = *wxBLACK;
            _selectedTheme.wiringFill =  *wxWHITE;
            _selectedTheme.wiringOutline = *wxYELLOW;
            _selectedTheme.nodeFill = *wxWHITE;
            _selectedTheme.nodeOutline = *wxYELLOW;
            _selectedTheme.labelFill = *wxLIGHT_GREY;
            _selectedTheme.labelOutline = *wxBLACK;
            break;
        case COLORTHEMETYPE::GRAY:
            _selectedTheme.multiLightDark = true;
            _selectedTheme.background = wxColour(48,48,48);
            _selectedTheme.messageFill = *wxWHITE;
            _selectedTheme.messageAltFill = *wxYELLOW;
            _selectedTheme.messageOutline = wxColour(48,48,48);
            _selectedTheme.wiringFill = wxColour(255, 255, 255, 128);
            _selectedTheme.wiringOutline = wxColour(255, 255, 255, 128);
            _selectedTheme.nodeFill = wxColour(255, 255, 255, 128);
            _selectedTheme.nodeOutline = wxColour(255, 255, 255, 128);
            _selectedTheme.labelFill = wxColour(255, 255, 255, 179);
            _selectedTheme.labelOutline = wxColour(48,48,48);
            break;
        case COLORTHEMETYPE::LIGHT:
            _selectedTheme.multiLightDark = false;
            _selectedTheme.background = *wxWHITE;
            _selectedTheme.messageFill = *wxBLACK;
            _selectedTheme.messageAltFill = *wxBLUE;
            _selectedTheme.messageOutline = *wxWHITE;
            _selectedTheme.wiringFill =  *wxWHITE;
            _selectedTheme.wiringOutline = *wxBLACK;
            _selectedTheme.nodeFill = *wxWHITE;
            _selectedTheme.nodeOutline = *wxBLACK;
            _selectedTheme.labelFill = *wxBLACK;
            _selectedTheme.labelOutline = *wxWHITE;
        break;
    }
}

void WiringDialog::SetData(Model* model)
{
    _multilight = false;
    int nodes = model->GetNodeCount();

    std::vector<NodeBaseClassPtr> nodeList;
    model->InitRenderBufferNodes("Per Preview", "2D", "None", nodeList, _cols, _rows, 0);

    float minx = 999999;
    float miny = 999999;
    float maxx = 0;
    float maxy = 0;
    for (int i = 0; i < nodes; ++i)
    {
        auto points = nodeList[i]->Coords;

        for (const auto& it : points)
        {
            float x = it.screenX;
            float y = it.screenY;

            if (x < minx) minx = x;
            if (x > maxx) maxx = x;
            if (y < miny) miny = y;
            if (y > maxy) maxy = y;
        }
    }

    // The 4 rather than 1 adds some extra space
    _cols = maxx - minx + 8;
    _rows = maxy - miny + 4;

    // A custom model can skip node numbers, and with individual start channels its strings need not be
    // in channel order. A MultiPoint has every point on one node string and splits them by start node.
    // Both take the node and string from the model.
    bool nodesFromModel = model->GetDisplayAs() == DisplayAsType::Custom || model->GetDisplayAs() == DisplayAsType::MultiPoint;
    int string = 0;
    int stringnode = 1;
    std::map<int, std::list<WiringPoint>> data;
    for (int i = 0; i < nodes; ++i)
    {
        if (model->GetNodeStringNumber(i) != string && !nodesFromModel)
        {
            _points[string] = data;
            data.clear();
            stringnode = 1;
            string = model->GetNodeStringNumber(i);
        } else if (nodesFromModel) {
            stringnode = (int)model->GetNodeNumber((size_t)i);
            int nodeString = model->GetNodePhysicalStringIndex((size_t)i);
            if (nodeString >= 0 && nodeString != string) {
                _points[string] = data;
                data.clear();
                string = nodeString;
            }
        }

        auto points = nodeList[i]->Coords;
        for (const auto& it : points)
        {
            float x = it.screenX;
            float y = it.screenY;
            float z = it.screenZ;
            x = x - minx;
            y = y - miny + 2;
            if (model->GetDisplayAs() != DisplayAsType::Icicles)
            {
                y = _rows - y;
            }
            wxASSERT(x >= 0 && x < _cols);
            wxASSERT(y >= 0 && y <= _rows);
            data[stringnode].push_back(WiringPoint(x, y, z));
            if (!_multilight && data[stringnode].size() > 1) _multilight = true;
        }
        stringnode++;
    }
    _points[string] = data;

    // Cube models are hard to make sense of flattened to 2D, so default
    // straight into the 3D view for them. Other model types can carry some
    // incidental z variation even when their wiring is conventionally viewed
    // flat (e.g. a Tree's spiral wrap), so this is deliberately scoped to
    // Cube specifically rather than a generic "has any depth" heuristic.
    _is3D = model->GetDisplayAs() == DisplayAsType::Cube;
    CheckBox_3D->SetValue(_is3D);

    Render();
}

void WiringDialog::SetData(wxGrid* grid, bool reverse)
{
    _cols = grid->GetNumberCols();
    _rows = grid->GetNumberRows();

    _points[0] = ExtractPoints(grid, reverse);

    _multilight = false;
    for (const auto& itp : _points)
    {
        for (const auto& it : itp.second)
        {
            if (it.second.size() > 1)
            {
                _multilight = true;
                break;
            }
        }
    }

    Render();
}

void RenderText(const wxString& text, wxMemoryDC& dc, int x, int y, wxColor fore, wxColor back)
{
    dc.SetTextForeground(back);
    dc.DrawText(text, x - 1, y);
    dc.DrawText(text, x+1, y);
    dc.DrawText(text, x, y-1);
    dc.DrawText(text, x, y+1);

    dc.SetTextForeground(fore);
    dc.DrawText(text, x, y);
}

#define ADJUST_WIDTH 40.0
#define ADJUST_HEIGHT 80.0
#define FRONT_X_ADJUST (ADJUST_WIDTH / 2.0)
#define SCALE_WIDTH 0.8
#define SCALE_HEIGHT 0.8
#define PRINTSCALE 6.0
#define MIN_ZOOM 0.1f
#define MAX_ZOOM 20.0f

int AdjustX(int x, bool printer)
{
    return x + ADJUST_WIDTH / 2.0 + (printer ? 50 : 0);
}

int AdjustY(int y)
{
    return y + ADJUST_HEIGHT / 2.0;
}


// Rotates each point's model-local (x,y,z) around the layout's centre by the
// current drag-controlled yaw/pitch and re-projects it back down to (x,y) via
// a simple orthographic projection (z is kept, but nothing downstream reads
// it yet - it's there for a future depth cue). Returns the input unchanged
// when 3D mode is off, so callers can treat this as a no-op pass-through.
std::map<int, std::map<int, std::list<WiringPoint>>> WiringDialog::Apply3DRotation(const std::map<int, std::map<int, std::list<WiringPoint>>>& points) const
{
    if (!_is3D) return points;

    const double cx = _cols / 2.0;
    const double cy = _rows / 2.0;
    const double cosY = std::cos(_rotY), sinY = std::sin(_rotY);
    const double cosX = std::cos(_rotX), sinX = std::sin(_rotX);

    std::map<int, std::map<int, std::list<WiringPoint>>> result;
    for (const auto& itp : points) {
        auto& outStrings = result[itp.first];
        for (const auto& it : itp.second) {
            auto& outList = outStrings[it.first];
            for (const auto& p : it.second) {
                double px = p.x - cx;
                double py = p.y - cy;
                double pz = p.z;

                // yaw around the vertical (y) axis
                double x1 = px * cosY + pz * sinY;
                double z1 = -px * sinY + pz * cosY;

                // pitch around the horizontal (x) axis
                double y2 = py * cosX - z1 * sinX;
                double z2 = py * sinX + z1 * cosX;

                outList.push_back(WiringPoint(x1 + cx, y2 + cy, z2));
            }
        }
    }
    return result;
}

void WiringDialog::RenderNodes(wxBitmap& bitmap, std::map<int, std::map<int, std::list<WiringPoint>>>& origPoints, int width, int height, bool printer, bool fixedSize) {
    // Avoid copying the whole point set when 3D is off - only bind a rotated
    // copy when actually needed, otherwise reference origPoints directly.
    std::map<int, std::map<int, std::list<WiringPoint>>> rotatedStorage;
    if (_is3D) rotatedStorage = Apply3DRotation(origPoints);
    const std::map<int, std::map<int, std::list<WiringPoint>>>& points = _is3D ? rotatedStorage : origPoints;
    wxMemoryDC dc;
    dc.SelectObject(bitmap);

    // A picture of a fixed size must not depend on the scaling of the display.
    auto scaled = [this, fixedSize](int pixels) { return fixedSize ? pixels : FromDIP(pixels); };

    int pageWidth = bitmap.GetScaledWidth() * SCALE_WIDTH;
    int pageHeight = bitmap.GetScaledHeight() * SCALE_HEIGHT;

    // Use a single uniform scale (the tighter-fitting axis) for both x and y
    // so the model keeps its aspect ratio instead of being stretched to fill
    // a canvas whose aspect ratio doesn't match the model's.
    double pageScale = std::min((double)pageWidth / width, (double)pageHeight / height);
    const double offsetX = (pageWidth - width * pageScale) / 2.0;
    const double offsetY = (pageHeight - height * pageScale) / 2.0;

    dc.SetPen(wxPen(_selectedTheme.background));
    dc.SetBrush(wxBrush(_selectedTheme.background));

    dc.DrawRectangle(wxPoint(0, 0), bitmap.GetScaledSize());

    int r = 0.6 * pageScale / 2;
    if (r == 0)
        r = 1;

    if (!printer) {
        r = std::clamp(r, scaled(3), scaled(5));
    }

    int printScale = 1;
    // The bitmap has a scale of 1, so its text does not follow the display by itself.
    int fontSize = printer ? _fontSize : scaled(_fontSize);
    if (printer) {
        fontSize *= PRINTSCALE;
        printScale = PRINTSCALE;
    }

    wxFont font(fontSize, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD, false, wxEmptyString, wxFONTENCODING_DEFAULT);
    dc.SetFont(font);

    int penWidth = scaled(2);
    if (printer) {
        penWidth = 5;
    }

    // draw the lines
    int string = 1;
    for (const auto& itp : points) {
        int last = -10;
        WiringPoint lastpt = WiringPoint(0.0, 0.0);

        for (const auto& it : itp.second) {
            if (string % 2 == 0) {
                dc.SetBrush(wxBrush(_selectedTheme.wiringFill));
                dc.SetPen(wxPen(_selectedTheme.labelFill, penWidth));
            } else {
                dc.SetBrush(wxBrush(_selectedTheme.wiringFill));
                dc.SetPen(wxPen(_selectedTheme.wiringOutline, penWidth));
            }

            int x = (width - it.second.front().x) * pageScale + offsetX;
            if (!_rear) {
                x = pageWidth - x + FRONT_X_ADJUST;
            }
            int y = it.second.front().y * pageScale + offsetY;

            if (it.first == last + 1) {
                int lastx = (width - lastpt.x) * pageScale + offsetX;
                if (!_rear) {
                    lastx = pageWidth - lastx + FRONT_X_ADJUST;
                }
                int lasty = lastpt.y * pageScale + offsetY;
                dc.DrawLine((AdjustX(lastx, printer) * _zoom) + _start.x, (AdjustY(lasty) * _zoom) + _start.y,
                            (AdjustX(x, printer) * _zoom) + _start.x, (AdjustY(y) * _zoom) + _start.y);
            }

            last = it.first;
            lastpt = it.second.front();
        }
        string++;
    }

    // now the circles
    for (const auto& itp : points) {
        bool first = true;
        dc.SetBrush(wxBrush(_selectedTheme.messageAltFill));
        dc.SetPen(wxPen(_selectedTheme.messageAltFill, penWidth));
        for (const auto& it : itp.second) {
            int x = (width - it.second.front().x) * pageScale + offsetX;
            if (!_rear) {
                x = pageWidth - x + FRONT_X_ADJUST;
            }
            int y = it.second.front().y * pageScale + offsetY;
            dc.DrawCircle((AdjustX(x, printer) * _zoom) + _start.x, (AdjustY(y) * _zoom) + _start.y, r);
            if(first) {
                dc.SetBrush(wxBrush(_selectedTheme.nodeFill));
                dc.SetPen(wxPen(_selectedTheme.nodeOutline, penWidth));
                first = false;
            }
        }
    }

    // render the text after the lines so the text is not drawn over
    string = 1;
    bool useStringNodeFormat = true;

    // Check if the first node of the second string is 1 (indicating overlapping ranges)
    if (points.size() > 1) {
        auto it = std::next(points.begin()); // Get second string's data
        if (!it->second.empty() && it->second.begin()->first == 1) {
            useStringNodeFormat = false; // First example: use "string:node"
        }
    }

    for (const auto& itp : points) {
        for (const auto& it : itp.second) {
            int x = (width - it.second.front().x) * pageScale + offsetX;
            if (!_rear) {
                x = pageWidth - x + FRONT_X_ADJUST;
            }
            int y = it.second.front().y * pageScale + offsetY;

            std::string label;
            if (useStringNodeFormat) { // and the first point on the second string is > 1
                label = wxString::Format("%d", it.first).ToStdString();
            } else {
                label = wxString::Format("%d:%d", string, it.first).ToStdString();
            }

            if (printer) {
                RenderText(label, dc, AdjustX(x + r + 2, printer) + _start.x, AdjustY(y) + _start.y, *wxBLACK, *wxWHITE);
            } else {
                RenderText(label, dc, (AdjustX(x + r + 2, printer) * _zoom) + _start.x, (AdjustY(y) * _zoom) + _start.y, _selectedTheme.labelFill, _selectedTheme.labelOutline);
            }
        }
        string++;
    }

    int headerLineHeight = dc.GetCharHeight() + 2 * printScale;
    int headerY = 20 + _start.y;
    if (_rear) {
        RenderText("CAUTION: Reverse view", dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageFill, _selectedTheme.messageOutline);
    } else {
        RenderText("CAUTION: Front view", dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageAltFill, _selectedTheme.messageOutline);
    }
    headerY += headerLineHeight;

    RenderText("Model: " + _modelname, dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageFill, _selectedTheme.messageOutline);
    headerY += headerLineHeight;
    RenderText("Rotation: " + std::to_string(_rotation), dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageFill, _selectedTheme.messageOutline);
    headerY += headerLineHeight;

    size_t totalNodes = 0;
    for (const auto& itp : points) {
        totalNodes += itp.second.size();
    }
    RenderText("Total Nodes: " + std::to_string(totalNodes), dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageFill, _selectedTheme.messageOutline);

    dc.SetPen(*wxBLACK_PEN);
}

WiringPrintout::WiringPrintout(WiringDialog* wiringDialog)
{
    _wiringDialog = wiringDialog;
}

bool WiringPrintout::OnPrintPage(int pageNum)
{
    if (pageNum != 1) return false;

    wxRect rect = GetLogicalPageRect();
    wxBitmap bmp;
    bmp.Create(rect.GetWidth() * 0.95f, rect.GetHeight() * 0.95f);
    _wiringDialog->DrawBitmap(bmp, true);

    wxDC* dc = GetDC();
    dc->DrawBitmap(bmp, 0, 0);

    return true;
}

void WiringDialog::RenderMultiLight(wxBitmap& bitmap, std::map<int, std::map<int, std::list<WiringPoint>>>& origPoints, int width, int height, bool printer, bool fixedSize)
{
    std::map<int, std::map<int, std::list<WiringPoint>>> rotatedStorage;
    if (_is3D) rotatedStorage = Apply3DRotation(origPoints);
    const std::map<int, std::map<int, std::list<WiringPoint>>>& points = _is3D ? rotatedStorage : origPoints;

    static wxColor magenta(255, 0, 255);
    static const wxColor* colors[] = { wxRED, wxBLUE, wxGREEN, wxYELLOW, wxLIGHT_GREY, wxCYAN, wxWHITE, &magenta };
    static const wxColor* lightColors[] = { wxRED, wxBLUE, wxGREEN, wxYELLOW, wxLIGHT_GREY, wxCYAN, wxBLACK, &magenta };
    static int colorcnt = sizeof(colors) / sizeof(wxColor*);
    wxMemoryDC dc;
    dc.SelectObject(bitmap);

    // A picture of a fixed size must not depend on the scaling of the display.
    auto scaled = [this, fixedSize](int pixels) { return fixedSize ? pixels : FromDIP(pixels); };

    int pageWidth = bitmap.GetScaledWidth() * SCALE_WIDTH;
    int pageHeight = bitmap.GetScaledHeight() * SCALE_HEIGHT;

    // Use a single uniform scale (the tighter-fitting axis) for both x and y
    // so the model keeps its aspect ratio instead of being stretched to fill
    // a canvas whose aspect ratio doesn't match the model's.
    double pageScale = std::min((double)pageWidth / width, (double)pageHeight / height);
    const double offsetX = (pageWidth - width * pageScale) / 2.0;
    const double offsetY = (pageHeight - height * pageScale) / 2.0;

    dc.SetPen(wxPen(_selectedTheme.background));
    dc.SetBrush(wxBrush(_selectedTheme.background));

    dc.DrawRectangle(wxPoint(0, 0), bitmap.GetScaledSize());

    int printScale = 1;
    // The bitmap has a scale of 1, so its text does not follow the display by itself.
    int fontSize = printer ? _fontSize : scaled(_fontSize);
    if (printer)
    {
        fontSize *= PRINTSCALE;
        printScale = PRINTSCALE;
    }

    wxFont font(fontSize, wxFONTFAMILY_DEFAULT, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD, false, wxEmptyString, wxFONTENCODING_DEFAULT);
    dc.SetFont(font);

    int cindex = 0;

    int r = 0.6 * pageScale / 2;
    if (r == 0) r = 1;

    if (!printer)
    {
        r = std::clamp(r, scaled(3), scaled(5));
    }

    for (auto itp = points.begin(); itp != points.end(); ++itp)
    {
        for (auto it = itp->second.begin(); it != itp->second.end(); ++it)
        {
            if (_selectedTheme.multiLightDark)
            {
                dc.SetBrush(wxBrush(*colors[cindex], wxBRUSHSTYLE_SOLID));
            }
            else
            {
                dc.SetBrush(wxBrush(*lightColors[cindex], wxBRUSHSTYLE_SOLID));
            }

            for (auto it2 = it->second.begin(); it2 != it->second.end(); ++it2)
            {
                int x = (width - it2->x) * pageScale + offsetX;
                if (!_rear)
                {
                    x = pageWidth - x + FRONT_X_ADJUST;
                }
                int y = it2->y * pageScale + offsetY;
                dc.DrawCircle((AdjustX(x, printer) * _zoom) + _start.x, (AdjustY(y) * _zoom) + _start.y, r);
            }

            cindex++;
            cindex %= colorcnt;
        }
    }

    int string = 1;
    for (auto itp = points.begin(); itp != points.end(); ++itp)
    {
        for (auto it = itp->second.begin(); it != itp->second.end(); ++it)
        {
            for (auto it2 = it->second.begin(); it2 != it->second.end(); ++it2)
            {
                int x = (width - it2->x) * pageScale + offsetX;
                if (!_rear)
                {
                    x = pageWidth - x + FRONT_X_ADJUST;
                }
                int y = it2->y * pageScale + offsetY;

                std::string label;
                if (points.size() == 1)
                {
                    label = wxString::Format("%d", it->first).ToStdString();
                }
                else
                {
                    label = wxString::Format("%d:%d", string, it->first).ToStdString();
                }

                if (printer) {
                    RenderText(label, dc, AdjustX(x + r + 2, printer) + _start.x, AdjustY(y) + _start.y, *wxBLACK, *wxWHITE);
                } else {
                    RenderText(label, dc, (AdjustX(x + r + 2, printer) * _zoom) + _start.x, (AdjustY(y) * _zoom) + _start.y, _selectedTheme.labelFill, _selectedTheme.labelOutline);
                }
            }
        }
        string++;
    }

    int headerLineHeight = dc.GetCharHeight() + 2 * printScale;
    int headerY = 20 + _start.y;
    if (_rear) {
        RenderText("CAUTION: Reverse view", dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageFill, _selectedTheme.messageOutline);
    } else {
        RenderText("CAUTION: Front view", dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageAltFill, _selectedTheme.messageOutline);
    }
    headerY += headerLineHeight;

    RenderText("Model: " + _modelname, dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageFill, _selectedTheme.messageOutline);
    headerY += headerLineHeight;
    RenderText("Rotation: " + std::to_string(_rotation), dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageFill, _selectedTheme.messageOutline);
    headerY += headerLineHeight;

    size_t totalNodes = 0;
    for (const auto& itp : points) {
        totalNodes += itp.second.size();
    }
    RenderText("Total Nodes: " + std::to_string(totalNodes), dc, AdjustX(0, printer) + _start.x, headerY, _selectedTheme.messageFill, _selectedTheme.messageOutline);
}

std::map<int, std::list<WiringPoint>> WiringDialog::ExtractPoints(wxGrid* grid, bool reverse)
{
    std::map<int, std::list<WiringPoint>> res;

    for (size_t r = 0; r < (size_t)grid->GetNumberRows(); r++)
    {
        if (reverse)
        {
            for (int c = grid->GetNumberCols() - 1; c >= 0; c--)
            {
                wxString val = grid->GetCellValue(r, grid->GetNumberCols() - 1 - c);
                if (val != "")
                {
                    res[wxAtoi(val)].push_back(WiringPoint(c, r));
                }
            }
        }
        else
        {
            for (int c = 0; c < grid->GetNumberCols(); c++)
            {
                wxString val = grid->GetCellValue(r, c);
                if (val != "")
                {
                    res[wxAtoi(val)].push_back(WiringPoint(c, r));
                }
            }
        }
    }

    return res;
}

void WiringDialog::RotatePoints(int rotateBy) {
    _points.clear();

    float newCenterX;
    float newCenterY;

    if (_rotation == 0) {
        newCenterX = static_cast<float>(_cols) / 2;
        newCenterY = static_cast<float>(_rows) / 2;
    } else {
        newCenterX = static_cast<float>(_rows - 3) / 2;
        newCenterY = static_cast<float>(_cols - 4) / 2;
    }

    double radians = (M_PI / 180) * rotateBy;
    double c = cos(radians);
    double s = sin(radians);
    std::map<int, std::list<WiringPoint>> data;

    int string = 0;
    for (auto itp = _originalPoints.begin(); itp != _originalPoints.end(); ++itp) {
        for (auto it = itp->second.begin(); it != itp->second.end(); ++it) {
            if (_multilight) {
                for (auto it2 = it->second.begin(); it2 != it->second.end(); ++it2) {
                    float x = it2->x;
                    float y = it2->y;
                    float newX = (c * (x - newCenterX)) + (s * (y - newCenterY)) + newCenterX;
                    float newY = (c * (y - newCenterY)) - (s * (x - newCenterX)) + newCenterY;
                    data[it->first].push_back(WiringPoint(newX, newY, it2->z));
                }
            } else {
                float x = it->second.front().x;
                float y = it->second.front().y;
                float newX = (c * (x - newCenterX)) + (s * (y - newCenterY)) + newCenterX;
                float newY = (c * (y - newCenterY)) - (s * (x - newCenterX)) + newCenterY;
                data[it->first].push_back(WiringPoint(newX, newY, it->second.front().z));
            }
        }
        _points[string] = data;
        data.clear();
        string++;
    }
}

WiringDialog::~WiringDialog()
{
    SaveWindowPosition("xLightsWiringDialogPosition", this);
}

void WiringDialog::OnResize(wxSizeEvent& event)
{
    Render();
    event.Skip();
}

void WiringDialog::OnFontSizeSliderChanged(wxCommandEvent& event)
{
    _fontSize = Slider_FontSize->GetValue();
    auto* config = GetXLightsConfig();
    config->Write("xLightsWDFontSize", _fontSize);
    Render();
}

void WiringDialog::On3DCheckBoxChanged(wxCommandEvent& event)
{
    _is3D = CheckBox_3D->GetValue();
    Render();
}

void WiringDialog::ShowSettings()
{
    Choice_View->SetSelection(_rear ? 0 : 1);
    Choice_Theme->SetSelection(_selectedTheme.type);
}

void WiringDialog::RightClick(wxContextMenuEvent& event)
{
    wxMenu mnuLayer;
    mnuLayer.Append(ID_MNU_RESET, "Reset");
    mnuLayer.AppendSeparator();
    mnuLayer.Append(ID_MNU_EXPORT, "Export");
    mnuLayer.Append(ID_MNU_EXPORTLARGE, "Export Large");
#ifdef _DEBUG
    mnuLayer.Append(ID_MNU_EXPORTDXF, "Export as DXF");
#endif
    mnuLayer.Append(ID_MNU_PRINT, "Print");
    mnuLayer.AppendSeparator();
    auto dark = mnuLayer.Append(ID_MNU_DARK, "Dark", "", wxITEM_RADIO);
    auto gray = mnuLayer.Append(ID_MNU_GRAY, "Gray", "", wxITEM_RADIO);
    auto light = mnuLayer.Append(ID_MNU_LIGHT, "Light", "", wxITEM_RADIO);
    
    if (_selectedTheme.type == COLORTHEMETYPE::DARK) {
        dark->Check();
    } else if (_selectedTheme.type == COLORTHEMETYPE::GRAY) {
        gray->Check();
    } else if (_selectedTheme.type == COLORTHEMETYPE::LIGHT) {
        light->Check();
    } else {
        dark->Check();
    }
    
    mnuLayer.AppendSeparator();
    auto fontSmaller = mnuLayer.Append(ID_MNU_FONTSMALLER, "Smaller Font");
    if (_fontSize <= MINFONTSIZE) fontSmaller->Enable(false);
    mnuLayer.Append(ID_MNU_FONTLARGER, "Larger Font");
    mnuLayer.AppendSeparator();
    auto front = mnuLayer.Append(ID_MNU_FRONT, "Front", "", wxITEM_RADIO);
    auto rear = mnuLayer.Append(ID_MNU_REAR, "Rear", "", wxITEM_RADIO);
    if (_rear)
    {
        rear->Check();
    }
    else
    {
        front->Check();
    }
    mnuLayer.Append(ID_MNU_ROTATE, "Rotate 90");
    mnuLayer.Connect(wxEVT_COMMAND_MENU_SELECTED, (wxObjectEventFunction)&WiringDialog::OnPopup, nullptr, this);
    PopupMenu(&mnuLayer);
}

void WiringDialog::OnPopup(wxCommandEvent& event)
{
    int id = event.GetId();
    if (id == ID_MNU_RESET)
    {
        _zoom = 1.0f;
        _start = wxRealPoint(0, 0);
        _rotX = -0.4;
        _rotY = 0.6;
        if (_rotated) {
            _rotation = 0;
            _rotated = false;
            _points.clear();
            _points.insert(_originalPoints.begin(), _originalPoints.end());
        }
        Render();
    }
    if (id == ID_MNU_EXPORT)
    {
        wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, _modelname, wxEmptyString, "PNG File (*.png)|*.png", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (filename != "")
        {
            wxImage img = _bmp.ConvertToImage();
            img.SaveFile(filename, wxBITMAP_TYPE_PNG);
        }
    }
    else if (id == ID_MNU_EXPORTLARGE)
    {
        wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, _modelname, wxEmptyString, "PNG File (*.png)|*.png", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (filename != "")
        {
            wxImage img = Render(4096, 2048).ConvertToImage();
            img.SaveFile(filename, wxBITMAP_TYPE_PNG);
        }
    }
    else if (id == ID_MNU_EXPORTDXF)
    {
        Export_DXF();
    }
    else if (id == ID_MNU_PRINT)
    {
        wxPrintData printdata;
        static wxPrintDialogData printDialogData(printdata);
        wxPrinter printer(&printDialogData);

        ColorTheme _prePrintTheme = _selectedTheme;
        SetColorTheme(COLORTHEMETYPE::LIGHT);
        WiringPrintout printout(this);

        if (!printer.Print(this, &printout, true))
        {
            if (wxPrinter::GetLastError() == wxPRINTER_ERROR)
            {
                DisplayError(wxString::Format("Problem printing wiring. %d", wxPrinter::GetLastError()).ToStdString(), this);
            }
        }
        else
        {
            printDialogData = printer.GetPrintDialogData();
        }
        
        _selectedTheme = _prePrintTheme;
    }
    else if (id == ID_MNU_DARK)
    {
        ChooseTheme(COLORTHEMETYPE::DARK);
    }
    else if (id == ID_MNU_GRAY)
    {
        ChooseTheme(COLORTHEMETYPE::GRAY);
    }
    else if (id == ID_MNU_LIGHT)
    {
        ChooseTheme(COLORTHEMETYPE::LIGHT);
    }
    else if (id == ID_MNU_FRONT)
    {
        _rear = false;
        Render();
    }
    else if (id == ID_MNU_REAR)
    {
        _rear = true;
        Render();
    }
    else if (id == ID_MNU_FONTLARGER)
    {
        _fontSize += FONTSIZEINCREMENT;
        if (_fontSize > MAXFONTSIZE) _fontSize = MAXFONTSIZE;
        Slider_FontSize->SetValue(_fontSize);
        auto* config = GetXLightsConfig();
        config->Write("xLightsWDFontSize", _fontSize);
        Render();
    }
    else if (id == ID_MNU_FONTSMALLER)
    {
        _fontSize -= FONTSIZEINCREMENT;
        if (_fontSize < MINFONTSIZE) _fontSize = MINFONTSIZE;
        Slider_FontSize->SetValue(_fontSize);
        auto* config = GetXLightsConfig();
        config->Write("xLightsWDFontSize", _fontSize);
        Render();
    }
    else if (id == ID_MNU_ROTATE)
    {
        _rotation += 90;
        if (_rotation == 90 && !_rotated) {
            _originalPoints.insert(_points.begin(), _points.end());
            _rotated = true;
        } else if (_rotation == 360) {
            _rotation = 0;
        }
        RotatePoints(_rotation);
        _zoom = 1.0f;
        _start = wxRealPoint(0, 0);
        Render();
    }
    ShowSettings();
}

void WiringDialog::ChooseTheme(COLORTHEMETYPE themeType)
{
    SetColorTheme(themeType);
    GetXLightsConfig()->Write("xLightsWDTheme", (long)themeType);
    Render();
}

wxBitmap WiringDialog::Render(int w, int h)
{
    wxBitmap bmp;
    bmp.CreateScaled(w, h, wxBITMAP_SCREEN_DEPTH, 1.0);

    DrawBitmap(bmp, false, true);

    return bmp;
}

void WiringDialog::Render()
{
    Layout(); // make sure StaticBitmap_Wiring has been sized for the dialog's current size before we read it

    int w, h;
    StaticBitmap_Wiring->GetClientSize(&w, &h);

    _bmp.CreateScaled(w, h, wxBITMAP_SCREEN_DEPTH, 1.0);  // Using GetContentScaleFactor() was causing it to scale too much on some Windows systems.

    DrawBitmap(_bmp);

    StaticBitmap_Wiring->SetBitmap(_bmp);
    Refresh(false);
}

void WiringDialog::DrawBitmap(wxBitmap& bitmap, bool printer, bool fixedSize)
{
    wxRealPoint oldStart = _start;
    float oldZoom = _zoom;
    if (printer) {
        _start = wxRealPoint(0, 0);
        _zoom = 1.0f;
    }
    if (_multilight)
    {
        RenderMultiLight(bitmap, _points, _cols, _rows, printer, fixedSize);
    }
    else
    {
        RenderNodes(bitmap, _points, _cols, _rows, printer, fixedSize);
    }
    _start = oldStart;
    _zoom = oldZoom;
}

void WiringDialog::LeftDown(wxMouseEvent& event)
{
    if (!StaticBitmap_Wiring->HasCapture())
    {
        StaticBitmap_Wiring->CaptureMouse();
    }
    _lastMouse = event.GetPosition();
}

void WiringDialog::LeftUp(wxMouseEvent& event)
{
    if (StaticBitmap_Wiring->HasCapture())
    {
        StaticBitmap_Wiring->ReleaseMouse();
    }
}

void WiringDialog::Motion(wxMouseEvent& event)
{
    if (StaticBitmap_Wiring->HasCapture())
    {
        wxPoint delta = event.GetPosition() - _lastMouse;
        if (_is3D) {
            _rotY += delta.x * 0.01;
            _rotX += delta.y * 0.01;
            if (_rotX > 1.5) _rotX = 1.5;
            if (_rotX < -1.5) _rotX = -1.5;
        } else {
            _start = wxRealPoint(_start.x + delta.x, _start.y + delta.y);
        }
        Render();
    }
    _lastMouse = event.GetPosition();
}

void WiringDialog::AdjustZoom(float by, wxPoint mousePos)
{
    float newZoom = _zoom + by;
    if (newZoom < MIN_ZOOM) newZoom = MIN_ZOOM;
    if (newZoom > MAX_ZOOM) newZoom = MAX_ZOOM;
    if (newZoom == _zoom) return;

    // attempt to adjust start so we zoom on where the mouse is

    // mouse real pos under priort zoom
    float mx = ((float)(mousePos.x - _start.x) / _zoom);
    float my = ((float)(mousePos.y - _start.y) / _zoom);

    _zoom = newZoom;

    // work out start which would have that point at the current mouse position with the new zoom value
    float sx = -1 * ((mx * _zoom) - mousePos.x);
    float sy = -1 * ((my * _zoom) - mousePos.y);

    _start = wxRealPoint(sx, sy);
}

void WiringDialog::MouseWheel(wxMouseEvent& event)
{
    if (event.GetWheelRotation() == 0) {
        //rotation of 0 is sometimes generated for other gestures (pinch/zoom), ignore
        return;
    }

    // Raw wheel events on MSW can carry the cursor position in physical
    // screen pixels rather than the DIP client coordinates everything else
    // here uses, which drifts on scaled displays. Query the cursor directly
    // and convert it ourselves instead of trusting event.GetPosition().
    wxPoint mousePos = StaticBitmap_Wiring->ScreenToClient(wxGetMousePosition());

    if (event.GetWheelRotation() > 0) {
        AdjustZoom(0.1f, mousePos);
    }
    else
    {
        AdjustZoom(-0.1f, mousePos);
    }
    Render();
}

void WiringDialog::Magnify(wxMouseEvent& event)
{
    if (event.GetWheelRotation() == 0 || event.GetMagnification() == 0.0f) {
        //magnification of 0 is sometimes generated for other gestures (pinch/zoom), ignore
        return;
    }

    wxPoint mousePos = StaticBitmap_Wiring->ScreenToClient(wxGetMousePosition());

    if (event.GetWheelRotation() > 0) {
        AdjustZoom(0.1f, mousePos);
    }
    else
    {
        AdjustZoom(-0.1f, mousePos);
    }
    Render();
}

void WiringDialog::LeftDClick(wxMouseEvent& event)
{
    _zoom = 1.0;
    _start = wxRealPoint(0, 0);
    Render();
}

void WiringDialog::Export_DXF()
{
    wxString filename = wxFileSelector(_("Choose output file"), wxEmptyString, _modelname + "_wiring", wxEmptyString, "DXF File (*.dxf)|*.dxf", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (filename != "") {
        DXFWriter dxfFile(filename.ToStdString());
        if (!dxfFile.Open()) {
            DisplayError("Unable to create file : " + filename);
            return;
        }
        dxfFile.WriteHeader();

        double minX = 0;
        // draw the lines
        for (auto itp = _points.begin(); itp != _points.end(); ++itp) {
            int last = -10;
            WiringPoint lastpt = WiringPoint(0.0, 0.0);

            for (auto it = itp->second.begin(); it != itp->second.end(); ++it) {
                int x = it->second.front().x;

                int y = it->second.front().y ;

                if (it->first == last + 1) {
                    int lastx = (lastpt.x) ;

                    int lasty = lastpt.y ;
                    dxfFile.WriteWire(CADPoint( _start.x - lastx, _start.y - lasty, 0),
                        CADPoint( _start.x - x,  _start.y - y, 0), 0);
                }

                last = it->first;
                lastpt = it->second.front();
            }
        }

        // now the circles
        for (auto itp = _points.begin(); itp != _points.end(); ++itp) {
            for (auto it = itp->second.begin(); it != itp->second.end(); ++it) {
                int x = it->second.front().x;
                int y = it->second.front().y ;
                dxfFile.WriteNode(CADPoint( _start.x - x, _start.y - y, 0), 0);
                minX = std::min(_start.x - x, minX);
            }
        }

        // render the text after the lines so the text is not drawn over
        int string = 1;
        for (auto itp = _points.begin(); itp != _points.end(); ++itp) {
            for (auto it = itp->second.begin(); it != itp->second.end(); ++it) {
                int x = it->second.front().x;
                int y = it->second.front().y ;

                std::string label;
                if (_points.size() == 1) {
                    label = wxString::Format("%d", it->first).ToStdString();
                } else {
                    label = wxString::Format("%d:%d", string, it->first).ToStdString();
                }

                dxfFile.WriteText(CADPoint( _start.x - x, _start.y - y, 0), label, 0.5 , 0);
            }
            string++;
        }

        dxfFile.WriteText(CADPoint(minX, _start.y + 2  , 0), "Model: " + _modelname, 1, 0);
        dxfFile.WriteText(CADPoint(minX, _start.y, 0), "CAUTION: Rear view", 1, 0);

        dxfFile.WriteEndOfFile();
    }
}
