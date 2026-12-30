/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

//(*InternalHeaders(ControllerModelDialog)
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include "wx/printdlg.h"
#include <wx/print.h>
#include <wx/artprov.h>
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/scrolwin.h>
#include <wx/statbmp.h>
#include <wx/dcbuffer.h>
#include <wx/dcclient.h>
#include <wx/dcmemory.h>
#include <wx/dcscreen.h>
#include <wx/display.h>
#include <wx/dnd.h>
#include <wx/file.h>
#include <wx/image.h>
#include <wx/menu.h>
#include <wx/numdlg.h>
#include <wx/position.h>

#include "ControllerModelDialog.h"
#include "layout/LayoutPanel.h"
#include "layout/ModelPreview.h"
#include "models/ControllerConnection.h"
#include "models/Pixels.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "shared/utils/wxFilterQuery.h"
#include "settings/XLightsConfigAdapter.h"
#include "xLightsMain.h"
#include "controllers/ControllerCaps.h"
#include "controllers/ControllerUploadData.h"
#include "import_export/ExportSettings.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "outputs/Controller.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/Output.h"
#include "shared/utils/ExternalHooksUI.h"

#include <log.h>
#include <algorithm>
#include <cmath>

#include <xlsxwriter.h>

//(*IdInit(ControllerModelDialog)
const wxWindowID ControllerModelDialog::ID_PANEL1 = wxNewId();
const wxWindowID ControllerModelDialog::ID_SCROLLBAR1 = wxNewId();
const wxWindowID ControllerModelDialog::ID_SCROLLBAR2 = wxNewId();
const wxWindowID ControllerModelDialog::ID_STATICTEXT1 = wxNewId();
const wxWindowID ControllerModelDialog::ID_SLIDER_BOX_SCALE = wxNewId();
const wxWindowID ControllerModelDialog::ID_STATICTEXT2 = wxNewId();
const wxWindowID ControllerModelDialog::ID_SLIDER_FONT_SCALE = wxNewId();
const wxWindowID ControllerModelDialog::ID_TEXTCTRL1 = wxNewId();
const wxWindowID ControllerModelDialog::ID_PANEL3 = wxNewId();
const wxWindowID ControllerModelDialog::ID_CHECKBOX1 = wxNewId();
const wxWindowID ControllerModelDialog::ID_PANEL2 = wxNewId();
const wxWindowID ControllerModelDialog::ID_SCROLLBAR3 = wxNewId();
const wxWindowID ControllerModelDialog::ID_PANEL4 = wxNewId();
const wxWindowID ControllerModelDialog::ID_SPLITTERWINDOW1 = wxNewId();
const wxWindowID ControllerModelDialog::ID_TEXTCTRL_MODEL_FILTER = wxNewId();
//*)

const long ControllerModelDialog::CONTROLLERModel_PRINT_PREVIEW = wxNewId();
const long ControllerModelDialog::CONTROLLERModel_SAVE_CSV = wxNewId();
const long ControllerModelDialog::CONTROLLER_DMXCHANNEL = wxNewId();
const long ControllerModelDialog::CONTROLLER_CASCADEDOWNPORT = wxNewId();
const long ControllerModelDialog::CONTROLLER_DMXCHANNELCHAIN = wxNewId();
const long ControllerModelDialog::CONTROLLER_PROTOCOL = wxNewId();
const long ControllerModelDialog::CONTROLLER_REMOVEPORTMODELS = wxNewId();
const long ControllerModelDialog::CONTROLLER_MOVEMODELSTOPORT = wxNewId();
const long ControllerModelDialog::CONTROLLER_BRIGHTNESS = wxNewId();
const long ControllerModelDialog::CONTROLLER_BRIGHTNESSCLEAR = wxNewId();
const long ControllerModelDialog::CONTROLLER_REMOVEALLMODELS = wxNewId();
const long ControllerModelDialog::CONTROLLER_SMARTREMOTETYPE = wxNewId();
const long ControllerModelDialog::CONTROLLER_REMOVESMARTREMOTE = wxNewId();
const long ControllerModelDialog::CONTROLLER_SETSMARTREMOTE = wxNewId();
const long ControllerModelDialog::CONTROLLER_MODEL_STRINGS = wxNewId();
const long ControllerModelDialog::CONTROLLER_STARTNULLS = wxNewId();
const long ControllerModelDialog::CONTROLLER_ENDNULLS = wxNewId();
const long ControllerModelDialog::CONTROLLER_COLORORDER = wxNewId();
const long ControllerModelDialog::CONTROLLER_GROUPCOUNT = wxNewId();
const long ControllerModelDialog::CONTROLLER_GAMMA = wxNewId();
const long ControllerModelDialog::CONTROLLER_ADDSERIALPORT = wxNewId();

int ControllerModelDialog::s_activeCount = 0;

BEGIN_EVENT_TABLE(ControllerModelDialog, wxDialog)
//(*EventTable(ControllerModelDialog)
//*)
END_EVENT_TABLE()

#pragma region Drawing Constants
#define TOP_BOTTOM_MARGIN ScaleWithSystemDPI(GetSystemContentScaleFactor(), 10 * _scale)
#define VERTICAL_GAP ScaleWithSystemDPI(GetSystemContentScaleFactor(), 5 * _scale)
#define VERTICAL_SIZE ScaleWithSystemDPI(GetSystemContentScaleFactor(), 40 * _scale)
#define LEFT_RIGHT_MARGIN TOP_BOTTOM_MARGIN
#define HORIZONTAL_GAP VERTICAL_GAP
#define HORIZONTAL_SIZE ScaleWithSystemDPI(GetSystemContentScaleFactor(), 120 * _scale)
#define CORNER_ROUNDING ScaleWithSystemDPI(GetSystemContentScaleFactor(), 5 * _scale)
#define MODEL_ICON_SIZE ScaleWithSystemDPI(GetSystemContentScaleFactor(), 16 * _scale)
// we add this gap to the left and right of the first and last models on a SR
#define SRX_GAP ScaleWithSystemDPI(GetSystemContentScaleFactor(), 11 * _scale)
// we add this gap to the top of ports which have a SR
#define SRY_GAP ScaleWithSystemDPI(GetSystemContentScaleFactor(), 5 * _scale)
// we add this gap to the bottom of ports which have a SR ... this is where the label goes
#define SRYLABEL_SIZE (4 * SRY_GAP)
#define FIRST_MODEL_GAP_MULTIPLIER 5
#pragma endregion

#pragma region Colours
wxColour __lightBlue(135, 206, 255, wxALPHA_OPAQUE);
wxColour __lightRed(255, 133, 133, wxALPHA_OPAQUE);
wxColour __lightYellow(255, 255, 133, wxALPHA_OPAQUE);
wxColour __lightPink(255, 133, 255, wxALPHA_OPAQUE);
wxColour __lightAqua(128, 255, 255, wxALPHA_OPAQUE);
wxColour __lightGrey(225, 225, 225);
wxColour __grey(128, 128, 128, wxALPHA_OPAQUE);
wxColour __darkGrey(100, 100, 100);
wxColour __charcoal(30, 30, 30);
wxColour __lightGreen(153, 255, 145, wxALPHA_OPAQUE);
wxColour __darkGreen(6, 60, 0, wxALPHA_OPAQUE);
wxColour __darkBlue(0, 0, 60, wxALPHA_OPAQUE);
wxColour __royalBlue(65, 105, 225, wxALPHA_OPAQUE);
wxColour __lightPurple(184, 150, 255, wxALPHA_OPAQUE);
wxColour __darkPurple(49, 0, 74, wxALPHA_OPAQUE);
wxColour __darkRed(60, 0, 0, wxALPHA_OPAQUE);
wxColour __darkPink(60, 0, 60, wxALPHA_OPAQUE);
wxColour __darkAqua(60, 90, 90, wxALPHA_OPAQUE);
wxColour __darkYellow(60, 60, 0, wxALPHA_OPAQUE);
wxColour __lightOrange(255, 201, 150, wxALPHA_OPAQUE);
wxColour __darkOrange(150, 54, 3, wxALPHA_OPAQUE);
wxColour __magenta(255, 0, 255, wxALPHA_OPAQUE);
wxColour __lightShadow(211, 211, 211);
wxColour __darkShadow(30, 24, 24);
wxColour __textForeground;
wxBrush __invalidBrush;
wxBrush __dropTargetBrush;
wxBrush __over40Brush;
wxPen __dropTargetPen;
wxPen __pixelPortOutlinePen;
wxPen __serialPortOutlinePen;
wxPen __pwmPortOutlinePen;
wxPen __vmPortOutlinePen;
wxPen __lpmPortOutlinePen;
wxPen __modelOutlinePen;
wxPen __modelOutlineLastDroppedPen;
wxBrush __modelSRNoneBrush;
wxBrush __modelSRABrush;
wxBrush __modelSRBBrush;
wxBrush __modelSRCBrush;
wxBrush __modelSRDBrush;
wxBrush __modelSREBrush;
wxBrush __modelSRFBrush;
wxBrush __modelShadowBrush;
wxColour __modelSRAText;
wxColour __modelSRBText;
wxColour __modelSRCText;
wxColour __modelSRDText;
wxColour __modelSREText;
wxColour __modelSRFText;
wxPen __backgroundPen;
wxBrush __backgroundBrush;

// only in ControllerModelDialog.......
double GetSystemContentScaleFactor()
{
#ifdef __WXOSX__
    return xlOSGetMainScreenContentScaleFactor();
#else
    return double(wxScreenDC().GetPPI().y) / 96.0;
#endif
}

double ScaleWithSystemDPI(double scalingFactor, double val)
{
#ifdef __WXOSX__
    // OSX handles all the scaling itself
    return val;
#else
    return val * scalingFactor;
#endif
}

void SetColours(bool printing)
{
    __invalidBrush.SetColour(__lightRed);
    __serialPortOutlinePen.SetColour(*wxGREEN);
    __pwmPortOutlinePen.SetColour(__royalBlue);
    __over40Brush.SetColour(__lightOrange);
    __modelOutlinePen.SetColour(__grey);
    __modelOutlineLastDroppedPen.SetColour(__magenta);
    __modelOutlineLastDroppedPen.SetWidth(3);

    if (!printing && IsDarkMode()) {
        __modelOutlinePen.SetColour(__grey);
        __dropTargetBrush.SetColour(*wxBLUE);
        __dropTargetPen.SetColour(*wxBLUE);
        __over40Brush.SetColour(__darkOrange);
        __pixelPortOutlinePen.SetColour(*wxCYAN);
        __vmPortOutlinePen.SetColour(__lightBlue);
        __lpmPortOutlinePen.SetColour(__lightBlue);

        __modelSRNoneBrush.SetColour(__darkGrey);
        __modelSRABrush.SetColour(__darkGreen);
        __modelSRBBrush.SetColour(__darkPurple);
        __modelSRCBrush.SetColour(__darkOrange);
        __modelSRDBrush.SetColour(__darkAqua);
        __modelSREBrush.SetColour(__darkPink);
        __modelSRFBrush.SetColour(__darkYellow);
        __modelShadowBrush.SetColour(__darkShadow);
        __backgroundPen.SetColour(__charcoal);
        __backgroundBrush.SetColour(__charcoal);
        __modelSRAText = __lightGreen;
        __modelSRBText = __lightPurple;
        __modelSRCText = __lightOrange;
        __modelSRDText = __lightAqua;
        __modelSREText = __lightRed;
        __modelSRFText = __lightYellow;
        __textForeground = __lightGrey;
    } else {
        __modelOutlinePen.SetColour(__grey);
        __dropTargetBrush.SetColour(__lightBlue);
        __dropTargetPen.SetColour(__lightBlue);
        __pixelPortOutlinePen.SetColour(*wxRED);
        __modelSRNoneBrush.SetColour(*wxWHITE);
        __vmPortOutlinePen.SetColour(*wxBLUE);
        __lpmPortOutlinePen.SetColour(*wxBLUE);
        __modelSRABrush.SetColour(__lightGreen);
        __modelSRBBrush.SetColour(__lightPurple);
        __modelSRCBrush.SetColour(__lightOrange);
        __modelSRDBrush.SetColour(__lightAqua);
        __modelSREBrush.SetColour(__lightPink);
        __modelSRFBrush.SetColour(__lightYellow);
        __modelShadowBrush.SetColour(__lightShadow);
        __backgroundPen.SetColour(*wxWHITE);
        __backgroundBrush.SetColour(*wxWHITE);
        __modelSRAText = *wxBLACK;
        __modelSRBText = *wxBLACK;
        __modelSRCText = *wxBLACK;
        __modelSRDText = *wxBLACK;
        __modelSREText = *wxBLACK;
        __modelSRFText = *wxBLACK;
        __textForeground = *wxBLACK;
    }
}
#pragma endregion

#pragma region Object Classes

class BaseCMObject
{
public:
    const static int STYLE_PIXELS = 1;
    const static int STYLE_STRINGS = 2;
    const static int STYLE_CHANNELS = 4;
    const static int STYLE_LABEL = 8;

    // Live visualizer filter - lowercase, empty means "no filter, show
    // everything at full opacity". Set by the dialog's filter SearchCtrl on
    // every keystroke. Read by ModelCMObject::Draw at paint time to decide
    // whether to dim the model (non-matching rows fade to stay spatially
    // present but visually de-emphasized). Static so Draw can read it
    // without plumbing an extra parameter through the whole call chain.
    //
    // Match is a per-call case-insensitive substring test. The filter is
    // already lowercased (by the SearchCtrl handler) so only the candidate
    // name needs lowercasing here. A typical controller has tens of models,
    // not thousands - the per-frame cost of Lower() on model names is
    // negligible compared to the paint itself, so no separate cache.
    static wxString _visualizerFilterLower;
    static wxFilterQuery _visualizerFilterQuery;
    static void SetVisualizerFilter(const wxString& filter)
    {
        _visualizerFilterLower = filter.Lower();
        _visualizerFilterQuery = wxFilterQuery(filter);
    }
    static bool MatchesVisualizerFilter(const std::string& name) {
        if (_visualizerFilterLower.IsEmpty()) return true;
        return _visualizerFilterQuery.Matches(name);
    }

    enum class HITLOCATION { NONE,
                             LEFT,
                             RIGHT,
                             ALL };

protected:
    bool _selectable = false;
    bool _selected = false;
    bool _dragging = false;
    double _scale = 1;
    wxPoint _location = wxPoint(0, 0);
    wxSize _size = wxSize(ScaleWithSystemDPI(GetSystemContentScaleFactor(), _scale * 100),
                          ScaleWithSystemDPI(GetSystemContentScaleFactor(), _scale * 40));
    UDController* _cud = nullptr;
    ControllerCaps* _caps = nullptr;
    HITLOCATION _over = HITLOCATION::NONE;
    int _style = 0;
    bool _invalid = false;

public:
    BaseCMObject(UDController* cud, ControllerCaps* caps, wxPoint location, wxSize size, int style, double scale)
    {
        _style = style;
        _cud = cud;
        _caps = caps;
        _location = location;
        _size = size;
        _scale = scale;
        _invalid = false;
    }
    void SetLocationY(int y)
    {
        _location = wxPoint(_location.x, y);
    }
    int GetDisplayWidth() const
    {
        return _size.GetWidth();
    }
    virtual ~BaseCMObject() {
    }
    void SetInvalid(bool invalid)
    {
        _invalid = invalid;
    }
    HITLOCATION GetOver() const
    {
        return _over;
    }
    void SetOver(HITLOCATION hit)
    {
        _over = hit;
    }
    void SetHeight(int height)
    {
        _size = wxSize(_size.x, height);
    }
    HITLOCATION HitTest(wxPoint mouse)
    {
        if (mouse.x >= _location.x &&
            mouse.x <= _location.x + (_size.x / 2) &&
            mouse.y >= _location.y &&
            mouse.y <= _location.y + _size.y)
            return HITLOCATION::LEFT;
        if (mouse.x >= _location.x + (_size.x / 2) &&
            mouse.x <= _location.x + _size.x &&
            mouse.y >= _location.y &&
            mouse.y <= _location.y + _size.y)
            return HITLOCATION::RIGHT;
        return HITLOCATION::NONE;
    }
    virtual bool HitYTest(wxPoint mouse)
    {
        return (mouse.y >= _location.y &&
                mouse.y <= _location.y + _size.y);
    }
    bool BelowHitYTest(wxPoint mouse)
    {
        return (mouse.y < _location.y);
    }
    virtual void Draw(wxDC& dc, int portMargin, wxPoint mouse, wxPoint adjustedMouse, wxSize offset, float scale, bool printing, bool border, Model* lastDropped, std::string badPorts) = 0;
    virtual void DrawIcon(wxDC& dc, int portMargin, wxPoint mouse, wxPoint adjustedMouse, wxSize offset, float scale)
    {
    }

    void UpdateCUD(UDController* cud)
    {
        _cud = cud;
    }

    virtual void AddRightClickMenu(wxMenu& mnu, ControllerModelDialog* cmd)
    {}

    virtual bool HandlePopup(wxWindow* parent, wxCommandEvent& event, int id)
    {
        return false;
    }

    virtual std::string GetType() const = 0;
    wxRect GetRect() const
    {
        return wxRect(_location, _size);
    }
    void DrawTextLimited(wxDC& dc, const std::string& text, const wxPoint& pt, const wxSize& size)
    {
        dc.SetClippingRegion(pt, size);
        dc.DrawText(text, pt);
        dc.DestroyClippingRegion();
    }
    void SetSROffset(double x, double y)
    {
        _location = wxPoint(_location.x + x, _location.y + y);
    }
};

// Static member definition for BaseCMObject::_visualizerFilterLower.
// Initially empty (no filter applied).
wxString BaseCMObject::_visualizerFilterLower;
wxFilterQuery BaseCMObject::_visualizerFilterQuery;

class PortCMObject : public BaseCMObject
{
public:
    enum class PORTTYPE { PIXEL,
                          SERIAL,
                          PWM,
                          VIRTUAL_MATRIX,
                          PANEL_MATRIX };

protected:
    int _port = -1;
    PORTTYPE _type = PORTTYPE::PIXEL;

public:
    PortCMObject(PORTTYPE type, int port, UDController* cud, ControllerCaps* caps, wxPoint location, wxSize size, int style, bool invalid, double scale) :
        BaseCMObject(cud, caps, location, size, style, scale)
    {
        _invalid = invalid;
        _port = port;
        _type = type;
    }
    UDControllerPort* GetUDPort() const
    {
        if (_type == PORTTYPE::PIXEL) {
            return _cud->GetControllerPixelPort(_port);
        } else if (_type == PORTTYPE::SERIAL) {
            return _cud->GetControllerSerialPort(_port);
        } else if (_type == PORTTYPE::VIRTUAL_MATRIX) {
            return _cud->GetControllerVirtualMatrixPort(_port);
        } else if (_type == PORTTYPE::PANEL_MATRIX) {
            return _cud->GetControllerLEDPanelMatrixPort(_port);
        } else if (_type == PORTTYPE::PWM) {
            return _cud->GetControllerPWMPort(_port);
        }
        return nullptr;
    }

    int GetPortNumber() const {
        return _port;
    };

    int GetBasePort() const
    {
        return ((_port - 1) / 4) * 4 + 1;
    }

    int GetMaxPortChannels() const
    {
        if (_caps == nullptr)
            return 9999999;

        if (_type == PORTTYPE::PIXEL) {
            return _caps->GetMaxPixelPortChannels();
        } else if (_type == PORTTYPE::SERIAL) {
            // A LOR Enhanced port is a run of LOR unit IDs, not one universe.
            UDControllerPort* port = GetUDPort();
            if (port != nullptr && IsLOREnhancedProtocol(port->GetProtocol())) {
                return LOR_ENHANCED_MAX_CHANNELS;
            }
            return _caps->GetMaxSerialPortChannels(_port);
        } else if (_type == PORTTYPE::PWM) {
            return 2;
        }
        return 9999999;
    }

    int GetSmartRemoteCount() const
    {
        int count = 0;
        if (_type == PORTTYPE::PIXEL) {
            int basePort = ((_port - 1) / 4) * 4 + 1;
            for (int i = 0; i < 4; ++i) {
                count = std::max(count, _cud->GetControllerPixelPort(basePort + i)->GetSmartRemoteCount());
            }
        }
        return count;
    }

    virtual bool HitYTest(wxPoint mouse) override
    {
        int totaly = 0;

        bool mergeConsecutiveStrings = !_caps || _caps->MergeConsecutiveVirtualStrings();
        int vsc = GetUDPort()->GetRealVirtualStringCount();

        if (GetUDPort()->IsSmartRemotePort()) {
            int src = GetSmartRemoteCount();
            int empty = GetUDPort()->CountEmptySmartRemotesBefore(src + 1);
            if (mergeConsecutiveStrings) {
                totaly = src * (VERTICAL_SIZE + SRY_GAP + SRYLABEL_SIZE);

                totaly += (vsc - (src - empty)) * (VERTICAL_SIZE + VERTICAL_GAP);

            } else {
                totaly = VERTICAL_SIZE + SRY_GAP + SRYLABEL_SIZE;
            }
        } else {
            totaly = VERTICAL_SIZE;

            if (mergeConsecutiveStrings) {
                if (vsc > 1) {
                    totaly += (vsc - 1) * (VERTICAL_SIZE + VERTICAL_GAP);
                }
            }
        }

        return (mouse.y >= _location.y &&
                mouse.y <= _location.y + totaly);
    }

    int GetVirtualStringFromMouse(wxPoint mouse)
    {
        int vs = -1;
        int y = _location.y;

        while (mouse.y >= y) {
            y += VERTICAL_SIZE + VERTICAL_GAP;
            vs++;
        }

        return vs;
    }

    int GetModelCount(int sr) const
    {
        return GetUDPort()->GetModelCount(sr);
    }
    int GetModelCount() const
    {
        return GetUDPort()->GetModels().size();
    }
    Model* GetFirstModel() const
    {
        if (GetModelCount() == 0)
            return nullptr;
        return GetUDPort()->GetModels().front()->GetModel();
    }
    PORTTYPE GetPortType() const
    {
        return _type;
    }
    int GetPort() const
    {
        return _port;
    }
    virtual std::string GetType() const override
    {
        return "PORT";
    }
    virtual void Draw(wxDC& dc, int portMargin, wxPoint mouse, wxPoint adjustedMouse, wxSize offset, float scale, bool printing, bool border, Model* lastDropped, std::string badPorts) override
    {
        auto origBrush = dc.GetBrush();
        auto origPen = dc.GetPen();
        auto origText = dc.GetTextForeground();

        wxSize sz = _size;
        sz = sz.Scale(scale, scale);
        dc.SetTextForeground(__textForeground);

        UDControllerPort* p = GetUDPort();

        auto location = _location * scale;

        if (_style & STYLE_PIXELS) {
            // max is defined in pixels but the actual max is pixels * 3 channels. Using 4 channel pixels does not give you a larger number of channels
            if (_caps != nullptr && _caps->GetMaxPixelsAt40FPS() != -1) {
                // check for too many pixels for 40 FPS
                int max = _caps->GetMaxPixelsAt40FPS();
                if (p->AtLeastOneModelIsUsingSmartRemote())
                {
                    max = _caps->GetMaxPixelsAt40FPS_SR();
                }
                if (!badPorts.empty() && ContainsBetweenCommas("," + badPorts + ",", std::to_string(GetPortNumber()))) {
                        wxRect rect = wxRect(_location * scale + offset, _size * scale);
                        wxBrush shadeBrush(wxColour(255, 0, 128));
                        wxBrush oldBrush = dc.GetBrush();
                        dc.SetBrush(shadeBrush);
                        dc.DrawRectangle(rect);
                        dc.SetBrush(oldBrush);
                }
                if (p->Channels() > max * 3) {
                    // draw indicator that this port is not able to achieve 40 FPS
                    dc.SetPen(*wxTRANSPARENT_PEN);
                    dc.SetBrush(__over40Brush);
                    dc.DrawRoundedRectangle(location + offset + wxSize(sz.x * 4 / 5 - 2, sz.y / 2 - 2), wxSize(sz.x / 5, sz.y / 2), CORNER_ROUNDING * scale);
                }
            }
        }

        if (!border) {
            dc.SetPen(*wxTRANSPARENT_PEN);
        } else if (_type == PORTTYPE::PIXEL) {
            dc.SetPen(__pixelPortOutlinePen);
        } else if (_type == PORTTYPE::VIRTUAL_MATRIX) {
            dc.SetPen(__vmPortOutlinePen);
        } else if (_type == PORTTYPE::PANEL_MATRIX) {
            dc.SetPen(__lpmPortOutlinePen);
        } else if (_type == PORTTYPE::PWM) {
            dc.SetPen(__pwmPortOutlinePen);
        } else {
            dc.SetPen(__serialPortOutlinePen);
        }

        if (_over != HITLOCATION::NONE && !printing) {
            dc.SetBrush(__dropTargetBrush);
        } else if (_invalid) {
            dc.SetBrush(__invalidBrush);
        } else {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
        }

        dc.DrawRoundedRectangle(location + offset, sz, CORNER_ROUNDING * scale);

        wxPoint pt = location + offset + wxSize(2, 2);
        if (_type == PORTTYPE::PIXEL) {
            DrawTextLimited(dc, wxString::Format("Pixel Port %d", _port), pt, sz - wxSize(4, 4));
        } else if (_type == PORTTYPE::VIRTUAL_MATRIX) {
            DrawTextLimited(dc, wxString::Format("Virtual Matrix %d", _port), pt, sz - wxSize(4, 4));
        } else if (_type == PORTTYPE::PANEL_MATRIX) {
            DrawTextLimited(dc, wxString::Format("LED Panel %d", _port), pt, sz - wxSize(4, 4));
        } else if (_type == PORTTYPE::PWM) {
            DrawTextLimited(dc, wxString::Format("PWM Port %d", _port), pt, sz - wxSize(4, 4));
        } else {
            DrawTextLimited(dc, _caps != nullptr ? wxString(_caps->GetSerialPortLabel(_port)) : wxString::Format("Serial Port %d", _port), pt, sz - wxSize(4, 4));
        }
        pt += wxSize(0, (VERTICAL_SIZE * scale) / 2);

        if (_style & STYLE_PIXELS) {
            std::string label = "Pixels: ";
            wxSize szp = dc.GetTextExtent(label);
            DrawTextLimited(dc, label, pt, sz - wxSize(4, 4));
            pt += wxSize(szp.GetWidth(), 0);
            if (p->Channels() > GetMaxPortChannels()) {
                dc.SetTextForeground(*wxRED);
            }
            DrawTextLimited(dc, wxString::Format("%d", INTROUNDUPDIV(p->Channels(), GetChannelsPerPixel(p->GetProtocol()))), pt, sz - wxSize(pt.x + 2, 4));
            dc.SetTextForeground(__textForeground);
            pt += wxSize(0, (VERTICAL_SIZE * scale) / 2);
        }
        if (_style & STYLE_CHANNELS) {
            std::string label = "Channels: ";
            wxSize szp = dc.GetTextExtent(label);
            DrawTextLimited(dc, label, pt, sz - wxSize(4, 4));
            pt += wxSize(szp.GetWidth(), 0);
            if (p->Channels() > GetMaxPortChannels()) {
                dc.SetTextForeground(*wxRED);
            }
            DrawTextLimited(dc, wxString::Format("%d", p->Channels()), pt, sz - wxSize(pt.x + 2, 4));
            dc.SetTextForeground(__textForeground);
            pt += wxSize(0, (VERTICAL_SIZE * scale) / 2);
        }

        dc.SetBrush(origBrush);
        dc.SetPen(origPen);
        dc.SetTextForeground(origText);
    }
    virtual void AddRightClickMenu(wxMenu& mnu, ControllerModelDialog* cmd) override
    {
        if (_caps != nullptr) {
            if (_type == PORTTYPE::PIXEL && _caps->GetPixelProtocols().size() == 0)
                return;
            if (_type == PORTTYPE::SERIAL && _caps->GetSerialProtocols().size() == 0)
                return;
            if (_type == PORTTYPE::VIRTUAL_MATRIX && !_caps->SupportsVirtualMatrix())
                return;
            if (_type == PORTTYPE::PANEL_MATRIX && !_caps->SupportsLEDPanelMatrix())
                return;
            if (_type == PORTTYPE::PWM && !_caps->SupportsPWM())
                return;
        }
        mnu.AppendSeparator();
        if (_type == PORTTYPE::PIXEL || _type == PORTTYPE::SERIAL) {
            mnu.Append(ControllerModelDialog::CONTROLLER_PROTOCOL, "Set Protocol");
        }
        if (_caps != nullptr && (_type == PORTTYPE::PIXEL) && _caps->SupportsSmartRemotes() && (_caps->GetSmartRemoteTypes().size() > 1)) {
            std::string label = "Set Smart Remote Type";
            if (_caps->AllSmartRemoteTypesPerPortMustBeSame()) {
                label += " (All Ports In Block)";
            }
            mnu.Append(ControllerModelDialog::CONTROLLER_SMARTREMOTETYPE, label);
        }
        if (_caps != nullptr && (_type == PORTTYPE::PIXEL) && _caps->SupportsSmartRemotes()) {
            mnu.Append(ControllerModelDialog::CONTROLLER_SETSMARTREMOTE, "Set Smart Remote ID and Increment");
        }
        if (_caps != nullptr && (_type == PORTTYPE::PIXEL) && _caps->SupportsSmartRemotes() && GetSmartRemoteCount() > 0) {
            mnu.Append(ControllerModelDialog::CONTROLLER_REMOVESMARTREMOTE, "Remove Smart Remote");
        }
        mnu.Append(ControllerModelDialog::CONTROLLER_REMOVEPORTMODELS, "Remove All Models From Port");
        if (_caps != nullptr && ((_type == PORTTYPE::PIXEL && _caps->GetMaxPixelPort() > 1) || (_type == PORTTYPE::SERIAL && (_caps->GetMaxSerialPort() > 1 || _caps->SupportsExtraSerialPorts())))) {
            mnu.Append(ControllerModelDialog::CONTROLLER_MOVEMODELSTOPORT, "Move All Models To Port");
        }
    }

    virtual bool HandlePopup(wxWindow* parent, wxCommandEvent& event, int id) override
    {
        if (id == ControllerModelDialog::CONTROLLER_REMOVEPORTMODELS) {
            UDControllerPort* port = nullptr;
            if (_type == PORTTYPE::PIXEL) {
                port = _cud->GetControllerPixelPort(GetPort());
            } else if (_type == PORTTYPE::VIRTUAL_MATRIX) {
                port = _cud->GetControllerVirtualMatrixPort(GetPort());
            } else if (_type == PORTTYPE::PANEL_MATRIX) {
                port = _cud->GetControllerLEDPanelMatrixPort(GetPort());
            } else if (_type == PORTTYPE::PWM) {
                port = _cud->GetControllerPWMPort(GetPort());
            } else {
                port = _cud->GetControllerSerialPort(GetPort());
            }
            if (port) {
                for (const auto& it : port->GetModels()) {
                    it->GetModel()->SetModelChain("");
                    if (it->GetModel()->GetControllerName() != "") {
                        it->GetModel()->SetControllerName(NO_CONTROLLER);
                    }
                    it->GetModel()->SetControllerPort(0);
                }
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_MOVEMODELSTOPORT) {
            int max = _caps->GetMaxPixelPort();
            if (_type == PORTTYPE::SERIAL)
                max = _caps->GetMaxSerialPort();

            int target = 0;
            if (_type == PORTTYPE::SERIAL && _caps->SupportsExtraSerialPorts()) {
                // adapter ports are picked by name, their numbers mean nothing to a user
                wxArrayString names;
                std::vector<int> ports;
                for (int i = 1; i <= max; i++) {
                    ports.push_back(i);
                }
                for (int i : _caps->GetExtraSerialPorts()) {
                    ports.push_back(i);
                }
                for (int i : ports) {
                    names.push_back(_caps->GetSerialPortLabel(i));
                }
                wxSingleChoiceDialog dlg(parent, "Select The Port To Move The Models To", "Port", names);
                if (dlg.ShowModal() == wxID_OK) {
                    target = ports[dlg.GetSelection()];
                }
            } else {
                wxNumberEntryDialog dlg(parent, "Enter The Port To Move The Models To", "Port", "Port", GetPort(), 1, max);
                if (dlg.ShowModal() == wxID_OK) {
                    target = dlg.GetValue();
                }
            }
            if (target > 0) {
                if (_type == PORTTYPE::SERIAL) {
                    auto from = _cud->GetControllerSerialPort(GetPort());
                    auto to = _cud->GetControllerSerialPort(target);
                    if (from->GetPort() != to->GetPort()) {
                        auto last = to->GetLastModel();
                        bool first = true;
                        for (const auto& it : from->GetModels()) {
                            if (first) {
                                it->GetModel()->SetModelChain("");
                                first = false;
                                if (last != nullptr) {
                                    it->GetModel()->SetModelChain(last->GetName());
                                }
                            }
                            it->GetModel()->SetControllerPort(to->GetPort());
                        }
                    }
                } else {
                    auto from = _cud->GetControllerPixelPort(GetPort());
                    auto to = _cud->GetControllerPixelPort(target);
                    if (from->GetPort() != to->GetPort()) {
                        auto last = to->GetLastModel();
                        bool first = true;
                        for (const auto& it : from->GetModels()) {
                            if (first) {
                                it->GetModel()->SetModelChain("");
                                first = false;
                                if (last != nullptr) {
                                    it->GetModel()->SetModelChain(last->GetName());
                                }
                            }
                            it->GetModel()->SetControllerPort(to->GetPort());
                        }
                    }
                }
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_PROTOCOL) {
            wxArrayString choices;
            if (_caps != nullptr) {
                if (_type == PORTTYPE::PIXEL) {
                    for (const auto& it : GetAllPixelTypes(_caps->GetPixelProtocols(), false, true, false)) {
                        choices.push_back(it);
                    }
                } else if (_type == PORTTYPE::SERIAL) {
                    for (const auto& it : GetAllSerialTypes(_caps->GetSerialProtocols())) {
                        choices.push_back(it);
                    }
                }
            } else {
                for (const auto& it : GetAllPixelTypes(true, true)) {
                    if (_type == PORTTYPE::PIXEL && IsPixelProtocol(it)) {
                        choices.push_back(it);
                    } else if (_type == PORTTYPE::SERIAL && !IsPixelProtocol(it)) {
                        choices.push_back(it);
                    }
                }
            }

            wxSingleChoiceDialog dlg(parent, "Port Protocol", "Protocol", choices);
            if (dlg.ShowModal() == wxID_OK) {
                if (_caps != nullptr && !_caps->SupportsMultipleSimultaneousOutputProtocols()) {
                    // We have to apply the protocol to all ports
                    if (_type == PORTTYPE::PIXEL) {
                        for (int i = 1; i <= _cud->GetMaxPixelPort(); i++) {
                            for (const auto& it : _cud->GetControllerPixelPort(i)->GetModels()) {
                                it->GetModel()->SetControllerProtocol(choices[dlg.GetSelection()]);
                            }
                        }
                    } else if (_type == PORTTYPE::SERIAL) {
                        for (int i = 1; i <= _cud->GetMaxSerialPort(); i++) {
                            if (!_cud->HasSerialPort(i)) {
                                continue;
                            }
                            for (const auto& it : _cud->GetControllerSerialPort(i)->GetModels()) {
                                it->GetModel()->SetControllerProtocol(choices[dlg.GetSelection()]);
                            }
                        }
                    }
                } else {
                    // We only need to apply the protocol to this port
                    for (const auto& it : GetUDPort()->GetModels()) {
                        it->GetModel()->SetControllerProtocol(choices[dlg.GetSelection()]);
                    }
                }
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_SMARTREMOTETYPE) {
            if (_caps != nullptr) {
                wxArrayString choices;
                auto types = _caps->GetSmartRemoteTypes();
                std::transform(types.begin(), types.end(), std::back_inserter(choices),
                               [](auto const& str) { return str; });
                int selection{ -1 };
                if (GetUDPort()->GetModels().size() != 0 && nullptr != GetUDPort()->GetModels().front()) {
                    selection = choices.Index(GetUDPort()->GetModels().front()->GetSmartRemoteType());
                }
                wxSingleChoiceDialog dlg(parent, "Port Smart Remote Type", "Smart Remote Type", choices);
                if (selection >= 0 && selection < (int)choices.size()) {
                    dlg.SetSelection(selection);
                }
                if (dlg.ShowModal() == wxID_OK) {
                    if (_caps->AllSmartRemoteTypesPerPortMustBeSame()) {
                        int basePort = GetBasePort();
                        for (uint8_t p = 0; p < 4; ++p) {
                            for (const auto& it : _cud->GetControllerPixelPort(basePort + p)->GetModels()) {
                                auto* model = it->GetModel();
                                if (model->GetSmartRemote() == 0) {
                                    model->SetSmartRemote(1);
                                }
                                model->SetControllerProperty(CtrlProps::USE_SMART_REMOTE);
                                model->SetSmartRemoteType(choices[dlg.GetSelection()]);
                            }
                        }
                    } else {
                        for (const auto& it : GetUDPort()->GetModels()) {
                            auto* model = it->GetModel();
                            if (model->GetSmartRemote() == 0) {
                                model->SetSmartRemote(1);
                            }
                            model->SetControllerProperty(CtrlProps::USE_SMART_REMOTE);
                            model->SetSmartRemoteType(choices[dlg.GetSelection()]);
                        }
                    }
                }
                return true;
            }
        } else if (id == ControllerModelDialog::CONTROLLER_REMOVESMARTREMOTE) {
            int basePort = GetBasePort();
            for (uint8_t p = 0; p < 4; ++p) {
                auto* port = _cud->GetControllerPixelPort(basePort + p);
                for (const auto& it : port->GetModels()) {
                    it->GetModel()->ClearControllerProperty(CtrlProps::USE_SMART_REMOTE);
                }
                port->ClearSmartRemoteOnAllModels();
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_SETSMARTREMOTE) {
            wxArrayString choices;
            int sr_count = _caps->GetSmartRemoteCount();
            if (_caps->GetVendor() == "HinksPix") {
                for (int i = 0; i < sr_count; i++) {
                    choices.Add(wxString::Format("%d", i));
                }
            } else {
                for (int i = 0; i < sr_count; i++) {
                    choices.Add(wxString(char(65 + i)));
                }
            }
            int selection{ -1 };
            if (GetUDPort()->GetModels().size() != 0 && nullptr != GetUDPort()->GetModels().front()) {
                selection = GetUDPort()->GetModels().front()->GetSmartRemote() - 1;//0=none, 1=A,Falcon/FPP, 1=0,HinksPix
            }
            wxSingleChoiceDialog dlg(parent, "Port Smart Remote ID", "Smart Remote ID", choices);
            if (selection >= 0 && selection < (int)choices.size()) {
                dlg.SetSelection(selection);
            }
            if (dlg.ShowModal() == wxID_OK) {
                int startId = dlg.GetSelection();
                std::string lastName;
                for (const auto& it : GetUDPort()->GetModels()) {
                    if (lastName == it->GetModel()->Name()) {//skip multistring models sequentuial ports
                        continue;
                    }
                    it->GetModel()->SetControllerProperty(CtrlProps::USE_SMART_REMOTE);
                    it->GetModel()->SetSmartRemote(startId + 1);
                    int max_cas = std::min(it->GetModel()->GetSRMaxCascade(), (int)std::ceil(it->GetModel()->GetNumPhysicalStrings() / 4.0));
                    max_cas = std::max(max_cas, 1);
                    startId += max_cas;
                    if (startId >= sr_count) {
                        startId = (sr_count - 1);
                    }
                    lastName = it->GetModel()->Name();
                }
            }
            return true;
        }
        return false;
    }
};

class SRCMObject : public BaseCMObject
{
    int _smartRemote = 0;
    std::string _name;
    UDControllerPort* _port = nullptr;
    UDController* _controller = nullptr;

public:
    SRCMObject(UDControllerPort* pp, int smartRemote, UDController* cud, ControllerCaps* caps, wxPoint location, wxSize size, int style, double scale, bool useNumbersAsName) :
        BaseCMObject(cud, caps, location, size, style, scale)
    {
        _port = pp;
        _controller = cud;

        if (useNumbersAsName) {
            _name = wxString::Format("%d", smartRemote - 1);
        } else {
            _name = wxString::Format("%c", 64 + smartRemote);
        }
        _smartRemote = smartRemote;
    }

    int GetBasePort() const
    {
        return ((_port->GetPort() - 1) / 4) * 4 + 1;
    }

    bool IsSameRemote(BaseCMObject* other) const
    {
        bool same = false;
        SRCMObject* sr = dynamic_cast<SRCMObject*>(other);

        if (sr != nullptr) {
            if (GetBasePort() == sr->GetBasePort() && GetSmartRemote() == sr->GetSmartRemote()) {
                same = true;
            }
        }

        return same;
    }

    void SetAllModelsToReceiver(int fromPort, int toPort, int fromSR, int toSR)
    {
        auto fromPP = _controller->GetControllerPixelPort(fromPort);
        auto toPP = _controller->GetControllerPixelPort(toPort);
        if (fromPP != nullptr && toPP != nullptr) {
            if (toPP->GetModelCount(toSR) == 0) {
                // the easy case ... no models on that sr
                for (auto& it : fromPP->GetModels()) {
                    if (it->GetSmartRemote() == fromSR && it->IsFirstModelString()) {
                        it->GetModel()->SetControllerPort(toPort);
                        it->GetModel()->SetSmartRemote(toSR);
                    }
                }
            } else {
                // the not so easy case ... find the last model on the port
                std::string lastName;
                for (auto& it : toPP->GetModels()) {
                    if (it->GetSmartRemote() == toSR) {
                        lastName = it->GetName();
                    }
                }
                for (auto& it : fromPP->GetModels()) {
                    if (it->GetSmartRemote() == fromSR && it->IsFirstModelString()) {
                        it->GetModel()->SetControllerPort(toPort);
                        if (lastName != "") {
                            it->GetModel()->SetModelChain(lastName);
                            lastName = "";
                        }
                        it->GetModel()->SetSmartRemote(toSR);
                    }
                }
            }
        }
    }

    void SetAllModelsToReceiver(UDControllerPort* port, int from, int to)
    {
        int por = ((_port->GetPort() - 1) / 4) * 4 + 1;
        for (uint8_t p = por; p < por + 4; ++p) {
            auto pp = _controller->GetControllerPixelPort(p);
            if (pp != nullptr) {
                if (pp->GetModelCount(to) == 0) {
                    // the easy case ... no models on that sr
                    for (auto& it : pp->GetModels()) {
                        if (it->GetSmartRemote() == from)
                            it->GetModel()->SetSmartRemote(to);
                    }
                } else {
                    // the not so easy case ... find the last model on the port
                    std::string lastName;
                    for (auto& it : pp->GetModels()) {
                        if (it->GetSmartRemote() == to) {
                            lastName = it->GetName();
                        }
                    }
                    for (auto& it : pp->GetModels()) {
                        if (it->GetSmartRemote() == from) {
                            if (lastName != "") {
                                it->GetModel()->SetModelChain(lastName);
                                lastName = "";
                            }
                            it->GetModel()->SetSmartRemote(to);
                        }
                    }
                }
            }
        }
    }

    UDControllerPort* GetPort() const
    {
        return _port;
    }

    std::string GetProtocol() const
    {
        if (_port != nullptr)
            return _port->GetProtocol();
        return "";
    }

    int GetSmartRemote() const
    {
        return _smartRemote;
    }

    std::string GetName() const
    {
        return _name;
    }

    int GetVirtualStringCount() const
    {
        int count = 0;
        if (_port != nullptr) {
            for (const auto& it : _port->GetVirtualStrings()) {
                if (!it->_isDummy && it->_smartRemote == _smartRemote)
                    ++count;
            }
        }
        return count;
    }

    int Channels() const
    {
        int count = 0;
        if (_port != nullptr) {
            for (const auto& it : _port->GetVirtualStrings()) {
                if (it->_smartRemote == _smartRemote)
                    count += it->Channels();
            }
        }
        return count;
    }

    float GetAmps(int defaultBrightness) const
    {
        if (_port != nullptr) {
            return _port->GetAmps(defaultBrightness, _smartRemote);
        }
        return 0.0f;
    }

    int StartChannel() const
    {
        if (_port != nullptr) {
            auto m = _port->GetFirstModel(_smartRemote);
            if (m != nullptr)
                return m->GetStartChannel();
        }
        return 0;
    }

    int GetUniverse() const
    {
        if (_port != nullptr) {
            auto m = _port->GetFirstModel(_smartRemote);
            if (m != nullptr)
                return m->GetUniverse();
        }
        return 0;
    }

    int GetUniverseStartChannel() const
    {
        if (_port != nullptr) {
            auto m = _port->GetFirstModel(_smartRemote);
            if (m != nullptr)
                return m->GetUniverseStartChannel();
        }
        return 0;
    }

    virtual std::string GetType() const override
    {
        return "SR";
    }
    virtual void Draw(wxDC& dc, int portMargin, wxPoint mouse, wxPoint adjustedMouse, wxSize offset, float scale, bool printing, bool border, Model* lastDropped, std::string badPorts) override
    {
        auto origBrush = dc.GetBrush();
        auto origPen = dc.GetPen();
        auto origText = dc.GetTextForeground();
        dc.SetTextForeground(__textForeground);

        if (!border) {
            dc.SetPen(*wxTRANSPARENT_PEN);
        } else {
            dc.SetPen(__modelOutlinePen);
        }

        switch (_smartRemote) {
        case 0:
            dc.SetBrush(__modelSRNoneBrush);
            break;
        case 1:
        case 7:
        case 13:
            dc.SetBrush(__modelSRABrush);
            dc.SetTextForeground(__modelSRAText);
            break;
        case 2:
        case 8:
        case 14:
            dc.SetBrush(__modelSRBBrush);
            dc.SetTextForeground(__modelSRBText);
            break;
        case 3:
        case 9:
        case 15:
            dc.SetBrush(__modelSRCBrush);
            dc.SetTextForeground(__modelSRCText);
            break;
        case 4:
        case 10:
        case 16:
            dc.SetBrush(__modelSRDBrush);
            dc.SetTextForeground(__modelSRDText);
            break;
        case 5:
        case 11:
        case 17:
            dc.SetBrush(__modelSREBrush);
            dc.SetTextForeground(__modelSREText);
            break;
        case 6:
        case 12:
        case 18:
            dc.SetBrush(__modelSRFBrush);
            dc.SetTextForeground(__modelSRFText);
            break;
        default:
            dc.SetBrush(__invalidBrush);
            break;
        }

        if (_invalid) {
            dc.SetBrush(__invalidBrush);
        }

        auto location = _location * scale;

        if (_over == HITLOCATION::ALL && !printing) {
            dc.SetBrush(__dropTargetBrush);
        }

        wxSize sz = _size;
        sz = sz.Scale(scale, scale);
        dc.DrawRectangle(location + offset, sz);

        if (_over != HITLOCATION::NONE && _over != HITLOCATION::ALL && !printing) {
            // need to draw partial drop over
            if (_over == HITLOCATION::LEFT) {
                dc.SetPen(__dropTargetPen);
                dc.SetBrush(__dropTargetBrush);
                wxSize ssz = wxSize((sz.x - 2) / 2, sz.y - 2);
                dc.DrawRectangle(location + offset + wxSize(1, 1), ssz);
            } else if (_over == HITLOCATION::RIGHT) {
                dc.SetPen(__dropTargetPen);
                dc.SetBrush(__dropTargetBrush);
                wxSize ssz = wxSize((sz.x - 2) / 2, sz.y - 2);
                dc.DrawRectangle(location + offset + wxSize((sz.x / 2), 1), ssz);
            }
        }

        wxPoint pt = location + wxSize(2, (_size.y - 2 - 3 * SRY_GAP) * scale) + offset;
        DrawTextLimited(dc, _name, pt, sz - wxSize(4, 4));
        // pt += wxSize(0, ((VERTICAL_SIZE + SRY_GAP + SRYLABEL_SIZE) * scale) / 2);

        dc.SetBrush(origBrush);
        dc.SetPen(origPen);
        dc.SetTextForeground(origText);
    }

    virtual void DrawIcon(wxDC& dc, int portMargin, wxPoint mouse, wxPoint adjustedMouse, wxSize offset, float scale) override
    {
        auto origBrush = dc.GetBrush();
        auto origPen = dc.GetPen();
        auto origText = dc.GetTextForeground();
        dc.SetTextForeground(__textForeground);

        dc.SetPen(*wxTRANSPARENT_PEN);

        switch (_smartRemote) {
        case 0:
            dc.SetBrush(__modelSRNoneBrush);
            break;
        case 1:
        case 7:
        case 13:
            dc.SetBrush(__modelSRABrush);
            dc.SetTextForeground(__modelSRAText);
            break;
        case 2:
        case 8:
        case 14:
            dc.SetBrush(__modelSRBBrush);
            dc.SetTextForeground(__modelSRBText);
            break;
        case 3:
        case 9:
        case 15:
            dc.SetBrush(__modelSRCBrush);
            dc.SetTextForeground(__modelSRCText);
            break;
        case 4:
        case 10:
        case 16:
            dc.SetBrush(__modelSRDBrush);
            dc.SetTextForeground(__modelSRDText);
            break;
        case 5:
        case 11:
        case 17:
            dc.SetBrush(__modelSREBrush);
            dc.SetTextForeground(__modelSREText);
            break;
        case 6:
        case 12:
        case 18:
            dc.SetBrush(__modelSRFBrush);
            dc.SetTextForeground(__modelSRFText);
            break;
        default:
            dc.SetBrush(__invalidBrush);
            break;
        }

        auto location = _location * scale;

        // Was a hardcoded wxSize(32, 32), never scaled - fixed print/preview
        // box size regardless of how small `scale` shrank everything else.
        // The offset math below expects the pre-scale 32x32 value (it applies
        // its own "* scale" over the whole expression), so keep both.
        wxSize rawSz(32, 32);
        wxSize sz = rawSz.Scale(scale, scale);
        dc.DrawRectangle(location + offset, sz);

        wxPoint pt = location + wxSize(2, (rawSz.y - 2 - 3 * SRY_GAP) * scale) + offset;
        DrawTextLimited(dc, _name, pt, sz - wxSize(4, 4));
        // pt += wxSize(0, ((VERTICAL_SIZE + SRY_GAP + SRYLABEL_SIZE) * scale) / 2);

        dc.SetBrush(origBrush);
        dc.SetPen(origPen);
        dc.SetTextForeground(origText);
    }

    virtual void AddRightClickMenu(wxMenu& mnu, ControllerModelDialog* cmd) override
    {
        if (_caps != nullptr && _caps->SupportsSmartRemotes()) {
            wxMenu* srMenu = new wxMenu();

            int srcount = _caps->GetSmartRemoteCount();

            auto mi = srMenu->AppendRadioItem(wxNewId(), "None");
            if (_smartRemote == 0)
                mi->Check();
            if (_caps->GetVendor() == "HinksPix") {
                for (int i = 0; i < srcount; i++) {
                    mi = srMenu->AppendRadioItem(wxNewId(), wxString::Format("%d", i));
                    if (_smartRemote == i + 1)
                        mi->Check();
                }
            } else {
                for (int i = 0; i < srcount; i++) {
                    mi = srMenu->AppendRadioItem(wxNewId(), wxString(char(65 + i)));
                    if (_smartRemote == i + 1)
                        mi->Check();
                }
            }

            srMenu->Connect(wxEVT_MENU, (wxObjectEventFunction)&ControllerModelDialog::OnPopupCommand, nullptr, cmd);
            mnu.AppendSubMenu(srMenu, "Smart Remote");
        }
    }

    virtual bool HandlePopup(wxWindow* parent, wxCommandEvent& event, int id) override
    {
        wxString label = ((wxMenu*)event.GetEventObject())->GetLabelText(id);
        if (label == "None") {
            SetAllModelsToReceiver(_port, _smartRemote, 0);
            return true;
        } else if ((label >= "0" && label <= "9") || (label >= "10" && label <= "19")) {
            SetAllModelsToReceiver(_port, _smartRemote, wxAtoi(label) + 1);
            return true;
        } else if (label >= "A" && label <= "Z") {
            SetAllModelsToReceiver(_port, _smartRemote, int(label[0]) - 64);
            return true;
        }
        return false;
    }
};

class ModelCMObject : public BaseCMObject
{
protected:
    ModelManager* _mm = nullptr;
    std::string _name;
    bool _outline = false;
    bool _main = false;
    std::string _displayName;
    std::string _label;
    int _string = 0;
    UDControllerPort* _port = nullptr;
    int _virtualString;
    bool _isShadowed = false;
    bool _isShadowFor = false;

public:
    ModelCMObject(UDControllerPort* port, int virtualString, const std::string& name, const std::string displayName, ModelManager* mm, UDController* cud, ControllerCaps* caps, wxPoint location, wxSize size, int style, double scale, const std::string &label = "") :
        BaseCMObject(cud, caps, location, size, style, scale), _mm(mm), _label(label), _port(port), _virtualString(virtualString)
    {
        _name = name;
        _main = name == displayName;
        _displayName = displayName;
        if (name != displayName && name + "-str-1" == displayName) {
            _main = true;
        }
        if (name != displayName) {
            _string = wxAtoi(AfterLast(displayName, '-')) - 1;
        }
        auto cmn = displayName.substr(0, displayName.find("-str-"));
        if (GetModel() != nullptr) {
            _isShadowed = GetModel()->GetModelManager().IsModelShadowing(GetModel());
            _isShadowFor = GetModel()->GetShadowModelFor() != "";
        } else if (cmn != "" && (*mm)[cmn] != nullptr) {
            auto m = (*mm)[cmn];
            _isShadowed = mm->IsModelShadowing(m);
            _isShadowFor = m->GetShadowModelFor() != "";
        }
    }
    void SetString(int i) {
        _string = i;
    }
    std::string GetName() const
    {
        return _name;
    }
    std::string GetDisplayName() const
    {
        return _displayName;
    }
    int GetVirtualString() const
    {
        return _virtualString;
    }
    int GetString() const
    {
        return _string;
    }
    int GetSmartRemote() const
    {
        return GetUDModel()->GetSmartRemote();
    }
    UDControllerPort* GetPort() const
    {
        return _port;
    }
    bool NameStartsWith(char c)
    {
        if (_name == "")
            return false;
        char cn = _name[0];
        if (cn >= 65 && cn <= 90)
            cn += 32;

        return cn == c;
    }
    UDControllerPortModel* GetUDModel() const
    {
        if (_cud == nullptr)
            return nullptr;
        return _cud->GetControllerPortModel(_name, _string);
    }
    Model* AlwaysGetModel() const
    {
        return _mm->GetModel(_name);
    }
    Model* GetModel() const
    {
        if (_main) {
            return _mm->GetModel(_name);
        } else {
            return nullptr;
        }
    }
    bool IsMain() const
    {
        return _main;
    }
    bool IsOutline() const
    {
        return _outline;
    }
    bool IsPortSR(int p, int sr) const
    {
        return _port->GetPort() == p && GetSmartRemote() == sr;
    }
    virtual std::string GetType() const override
    {
        return "MODEL";
    }
    virtual void Draw(wxDC& dc, int portMargin, wxPoint mouse, wxPoint adjustedMouse, wxSize offset, float scale, bool printing, bool border, Model* lastDropped, std::string badPorts) override
    {
        auto origBrush = dc.GetBrush();
        auto origPen = dc.GetPen();
        auto origText = dc.GetTextForeground();
        dc.SetTextForeground(__textForeground);

        Model* m = _mm->GetModel(_name);
        UDControllerPortModel* udcpm = GetUDModel();

        // If a visualizer filter is active and this model doesn't match, paint
        // it with a dimmed / de-emphasized palette so the controller layout
        // stays spatially intact but the user's eye is drawn to the matching
        // models.
        //
        // Scope: the SAME ModelCMObject::Draw is used by both panes of this
        // dialog. The left (controller) pane calls Draw with a positive
        // portMargin (space reserved for port labels). The right (available
        // models) pane calls Draw with portMargin==0 - so we gate dimming
        // on portMargin>0 to keep the right pane's filter (TextCtrl_ModelFilter)
        // completely independent from the visualizer filter.
        //
        // Printing paths also pass portMargin==0, so they're naturally
        // excluded. The previous !_dragging check was dead code - drag state
        // is tracked by ControllerModelDialog::_dragging (a pointer) not by
        // BaseCMObject::_dragging (a bool that's never set).
        const bool dimForFilter = portMargin > 0 && !MatchesVisualizerFilter(_name);

        if (!border) {
            dc.SetPen(*wxTRANSPARENT_PEN);
        } else {
            if (!printing && m == lastDropped && _main) {
                dc.SetPen(__modelOutlineLastDroppedPen);
            } else {
                dc.SetPen(__modelOutlinePen);
            }
        }

        if (udcpm != nullptr) {
            int maxSR = 15;
            if (_caps != nullptr)
                maxSR = _caps->GetSmartRemoteCount();

            if (udcpm->GetSmartRemote() > maxSR) {
                dc.SetBrush(__invalidBrush);
            } else {
                dc.SetBrush(__modelSRNoneBrush);
            }
        } else {
            dc.SetBrush(__modelSRNoneBrush);
        }

        if (_invalid) {
            dc.SetBrush(__invalidBrush);
        }

        _outline = false;
        if (_dragging && !printing) {
            dc.SetBrush(IsDarkMode() ? wxColour(100, 100, 0) : wxColour(255, 255, 128));
        } else if (mouse.x > portMargin && HitTest(adjustedMouse) != HITLOCATION::NONE && !printing) {
            _outline = true;
            dc.SetPen(wxPen(dc.GetPen().GetColour(), 3));
        }

        // Apply the dimming overrides LAST so they win over brush/pen choices
        // above. Solid colours (not alpha) so the visual is consistent across
        // every wx backend we ship, and derived from the active theme so
        // "dimmed" truly means less prominent in BOTH light mode (pale grey
        // approaching the light background) and dark mode (dark grey
        // approaching the dark background). The previous fixed 240/200/170
        // palette looked right in light mode but became MORE prominent than
        // normal items in dark mode.
        if (dimForFilter) {
            const wxColour bg = __backgroundBrush.GetColour();
            const wxColour fg = __textForeground;
            auto blend = [](unsigned char bc, unsigned char fc, int fgWeightPct) -> unsigned char {
                return static_cast<unsigned char>(
                    (bc * (100 - fgWeightPct) + fc * fgWeightPct) / 100);
            };
            // Dark mode needs a little more foreground weight to stay
            // legible since the starting point is near-black.
            const bool dark = IsDarkMode();
            const int brushW = dark ? 15 : 8;
            const int penW   = dark ? 30 : 22;
            const int textW  = dark ? 45 : 35;
            dc.SetBrush(wxBrush(wxColour(
                blend(bg.Red(),   fg.Red(),   brushW),
                blend(bg.Green(), fg.Green(), brushW),
                blend(bg.Blue(),  fg.Blue(),  brushW))));
            dc.SetPen(wxPen(wxColour(
                blend(bg.Red(),   fg.Red(),   penW),
                blend(bg.Green(), fg.Green(), penW),
                blend(bg.Blue(),  fg.Blue(),  penW))));
            dc.SetTextForeground(wxColour(
                blend(bg.Red(),   fg.Red(),   textW),
                blend(bg.Green(), fg.Green(), textW),
                blend(bg.Blue(),  fg.Blue(),  textW)));
        }

        auto location = _location * scale;

        wxSize sz = _size;
        sz = sz.Scale(scale, scale);
        if (_isShadowed) {
            dc.SetPen(wxPen(dc.GetPen().GetColour(), dc.GetPen().GetWidth(), wxPENSTYLE_LONG_DASH));
            dc.SetBrush(__modelShadowBrush);
        }
        if (_isShadowFor) {
            dc.SetPen(wxPen(dc.GetPen().GetColour(), dc.GetPen().GetWidth(), wxPENSTYLE_LONG_DASH));
        }
        dc.DrawRectangle(location + offset, sz);
        if (_over == HITLOCATION::LEFT) {
            dc.SetPen(__dropTargetPen);
            dc.SetBrush(__dropTargetBrush);
            wxSize ssz = wxSize((sz.x - 2) / 2, sz.y - 2);
            dc.DrawRectangle(location + offset + wxSize(1, 1), ssz);
        } else if (_over == HITLOCATION::RIGHT) {
            dc.SetPen(__dropTargetPen);
            dc.SetBrush(__dropTargetBrush);
            wxSize ssz = wxSize((sz.x - 2) / 2, sz.y - 2);
            dc.DrawRectangle(location + offset + wxSize((sz.x / 2), 1), ssz);
        }

        wxPoint pt = location + wxSize(2, 2) + offset;
        DrawTextLimited(dc, _displayName, pt, sz - wxSize(4, 4));
        pt += wxSize(0, (VERTICAL_SIZE * scale) / 2);
        if (m != nullptr) {
            if (m->IsFromBase()) {
                wxString linkChar = wxString::FromUTF8("\xF0\x9F\x94\x97"); // 🔗 U+1F517
                wxSize charSz = dc.GetTextExtent(linkChar);
                wxPoint linkPt(location.x + offset.x + sz.x - charSz.x - ScaleWithSystemDPI(GetSystemContentScaleFactor(), 3),
                               location.y + offset.y + ScaleWithSystemDPI(GetSystemContentScaleFactor(), 3));
                dc.SetClippingRegion(location + offset, sz);
                dc.DrawText(linkChar, linkPt);
                dc.DestroyClippingRegion();
            }

            auto iconType = "xlART_" + DisplayAsTypeToString(m->GetDisplayAs()) + "_ICON";
            // MODEL_ICON_SIZE only bakes in the on-screen _scale; everything
            // else here (box position/size, text offset) also multiplies by
            // the scale parameter Draw() was called with, so without it the
            // icon stays a fixed size while the box around it shrinks/grows
            // for print/preview. Also cap it to whatever space is actually
            // left in the box - both vertically (below the name line: boxes
            // with several stat lines don't grow taller to accommodate the
            // icon) and horizontally (narrow boxes at a low Box Size setting
            // can be narrower than a "nominal" icon, which - since the icon
            // is right-aligned within the box - pushed it out past the right
            // edge instead of just shrinking to fit).
            int marginPx = ScaleWithSystemDPI(GetSystemContentScaleFactor(), 3);
            int iconSize = std::max(1, (int)std::lround(MODEL_ICON_SIZE * scale));
            int availableHeight = (int)(location.y + offset.y + sz.y - pt.y) - 2;
            int availableWidth = (int)sz.x - 2 * marginPx;
            if (availableHeight > 0) {
                iconSize = std::min(iconSize, availableHeight);
            }
            if (availableWidth > 0) {
                iconSize = std::min(iconSize, availableWidth);
            }
            iconSize = std::max(1, iconSize);

            wxBitmapBundle bmp = wxArtProvider::GetBitmapBundle(wxART_MAKE_ART_ID_FROM_STR(iconType), wxART_BUTTON, wxDefaultSize);
            if (bmp.IsOk()) {
                // offset.x was missing here (compare the linked-model emoji
                // draw just above, which correctly includes it) - harmless
                // while offset was always (0,0), but RenderFullPreview() now
                // calls in with a non-zero offset, which shifted the icon
                // away from the box entirely instead of just its bottom edge.
                int drawX = location.x + offset.x + sz.x - marginPx - iconSize;
                // iconSize is derived from MODEL_ICON_SIZE, which already
                // applies ScaleWithSystemDPI internally, and we rasterize
                // to a plain wxBitmap below with no Retina scale-factor
                // tag - so the drawn bitmap must be exactly iconSize
                // pixels on every platform. Doubling for "Retina" here
                // (the old __WXOSX__ branch) or re-applying DPI scaling
                // (the old non-OSX branch) both inflated the actually-
                // drawn bitmap well past what drawX/pt.y and the size
                // caps above assumed, which is why the icon kept
                // blowing past the box regardless of those caps.
                int targetPx = std::max(1, iconSize);
                // Fetch a known-good source resolution and rescale it
                // ourselves rather than asking wxBitmapBundle for targetPx
                // directly - for this custom art type it may only have a
                // couple of native resolutions registered and isn't
                // guaranteed to resample down to an arbitrary small size
                // (which is exactly what a shrunk print/preview box needs).
                wxBitmap srcBmp = bmp.GetBitmap(wxSize(32, 32));
                if (srcBmp.IsOk()) {
                    wxImage img = srcBmp.ConvertToImage();
                    if (img.GetWidth() != targetPx || img.GetHeight() != targetPx) {
                        img = img.Scale(targetPx, targetPx, wxIMAGE_QUALITY_HIGH);
                    }
                    dc.DrawBitmap(wxBitmap(img), drawX, pt.y);
                }
            }

            if (udcpm != nullptr) {
                uint32_t chs = udcpm->Channels();
                if (_style & STYLE_PIXELS) {
                    if (udcpm->GetModel()->GetDisplayAs() == DisplayAsType::ChannelBlock || udcpm->GetModel()->SingleChannel || udcpm->GetModel()->SingleNode) {
                        DrawTextLimited(dc, wxString::Format("Channels: %ld", (long)chs), pt, sz - wxSize(4, 4));
                    } else {
                        DrawTextLimited(dc, wxString::Format("Pixels: %ld", (long)chs / udcpm->GetChannelsPerPixel()), pt, sz - wxSize(4, 4));
                    }
                    pt += wxSize(0, (VERTICAL_SIZE * scale) / 2);
                }
                if (_style & STYLE_CHANNELS) {
                    DrawTextLimited(dc, wxString::Format("Channels: %ld [%d]", (long)chs, udcpm->GetDMXChannelOffset()), pt, sz - wxSize(4, 4));
                    pt += wxSize(0, (VERTICAL_SIZE * scale) / 2);
                }
            }
            if (_style & STYLE_STRINGS) {
                DrawTextLimited(dc, wxString::Format("Strings: %d", m->GetNumPhysicalStrings()), pt, sz - wxSize(4, 4));
                pt += wxSize(0, (VERTICAL_SIZE * scale) / 2);
            }
            if (_style & STYLE_LABEL) {
                DrawTextLimited(dc, _label, pt, sz - wxSize(4, 4));
                pt += wxSize(0, (VERTICAL_SIZE * scale) / 2);
            }
        }

        dc.SetBrush(origBrush);
        dc.SetPen(origPen);
        dc.SetTextForeground(origText);
    }

    virtual void AddRightClickMenu(wxMenu& mnu, ControllerModelDialog* cmd) override
    {
        if (_caps != nullptr && GetModel() != nullptr && GetModel()->IsPixelProtocol()) {
            if (!GetModel()->HasSingleNode(GetModel()->GetStringType()) && GetModel()->SupportsChangingStringCount()) {
                mnu.AppendSeparator();
                mnu.Append(ControllerModelDialog::CONTROLLER_MODEL_STRINGS, "Change String Count");
            }

            if (_caps->SupportsSmartRemotes()) {
                wxMenu* srMenu = new wxMenu();
                mnu.AppendSeparator();

                int srcount = _caps->GetSmartRemoteCount();

                auto mi = srMenu->AppendRadioItem(wxNewId(), "None");
                if (GetModel()->GetSmartRemote() == 0){
                    mi->Check();
                }

                for (int i = 0; i < srcount; i++) {
                    if (_caps->GetVendor() == "HinksPix") {
                        mi = srMenu->AppendRadioItem(wxNewId(), wxString::Format("%d", i), "SR Port");
                    } else {
                        mi = srMenu->AppendRadioItem(wxNewId(), wxString(char(65 + i)), "SR Port");
                    }
                    if (GetModel()->GetSmartRemote() == i + 1) {
                        mi->Check();
                    }
                }

                if (_caps->GetSmartRemoteTypes().size() > 1) {
                    wxMenu* srType = new wxMenu();
                    for (auto const& smtype : _caps->GetSmartRemoteTypes()) {
                        mi = srType->AppendRadioItem(wxNewId(), smtype);
                        if (GetModel()->GetSmartRemoteType() == smtype) {
                            mi->Check();
                        }
                    }
                    srMenu->AppendSeparator();
                    srMenu->AppendSubMenu(srType, "Type");
                    srType->Connect(wxEVT_MENU, (wxObjectEventFunction)&ControllerModelDialog::OnPopupCommand, nullptr, cmd);
                }

                if (GetModel()->GetNumPhysicalStrings() > 1) {
                    srMenu->AppendSeparator();
                    mi = srMenu->AppendCheckItem(ControllerModelDialog::CONTROLLER_CASCADEDOWNPORT, "Cascade Down Port");
                    mi->Check(GetModel()->GetSRCascadeOnPort());

                    wxMenu* srMax = new wxMenu();
                    for (int i = 0; i < srcount; i++) {
                        mi = srMax->AppendRadioItem(wxNewId(), wxString::Format("%d", i + 1), "Cascade");
                        if (GetModel()->GetSRMaxCascade() == i + 1) {
                            mi->Check();
                        }
                    }

                    srMenu->AppendSubMenu(srMax, "Cascaded Remotes");
                    srMax->Connect(wxEVT_MENU, (wxObjectEventFunction)&ControllerModelDialog::OnPopupCommand, nullptr, cmd);
                }

                srMenu->Connect(wxEVT_MENU, (wxObjectEventFunction)&ControllerModelDialog::OnPopupCommand, nullptr, cmd);
                mnu.AppendSubMenu(srMenu, "Smart Remote");
            }

            if (_caps->SupportsPixelPortBrightness()) {
                mnu.AppendSeparator();
                mnu.Append(ControllerModelDialog::CONTROLLER_BRIGHTNESS, "Set Brightness");
                if (GetModel()->IsCtrlPropertySet(CtrlProps::BRIGHTNESS_ACTIVE)) {
                    mnu.Append(ControllerModelDialog::CONTROLLER_BRIGHTNESSCLEAR, "Clear Brightness");
                }
            }
            if (_caps->SupportsPixelPortGamma()) {
                mnu.Append(ControllerModelDialog::CONTROLLER_GAMMA, "Set Gamma");
            }
            if (_caps->SupportsPixelPortNullPixels()) {
                mnu.Append(ControllerModelDialog::CONTROLLER_STARTNULLS, "Set Start Nulls");
            }
            if (_caps->SupportsPixelPortEndNullPixels()) {
                mnu.Append(ControllerModelDialog::CONTROLLER_ENDNULLS, "Set End Nulls");
            }
            if (_caps->SupportsPixelPortColourOrder()) {
                mnu.Append(ControllerModelDialog::CONTROLLER_COLORORDER, "Set Color Order");
            }
            if (_caps->SupportsPixelPortGrouping()) {
                mnu.Append(ControllerModelDialog::CONTROLLER_GROUPCOUNT, "Set Group Count");
            }
            
        } else if (GetModel() != nullptr && GetModel()->IsSerialProtocol()) {
            mnu.AppendSeparator();
            mnu.Append(ControllerModelDialog::CONTROLLER_DMXCHANNEL, "Set Channel");
            mnu.Append(ControllerModelDialog::CONTROLLER_DMXCHANNELCHAIN, "Set Channel and Chain");
        }
    }

    virtual bool HandlePopup(wxWindow* parent, wxCommandEvent& event, int id) override
    {
        if (GetModel() == nullptr)
            return false;

        if (id == ControllerModelDialog::CONTROLLER_CASCADEDOWNPORT) {
            GetModel()->SetSRCascadeOnPort(((wxMenu*)event.GetEventObject())->IsChecked(id));
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_DMXCHANNEL || id == ControllerModelDialog::CONTROLLER_DMXCHANNELCHAIN) {
            // A LOR Enhanced model is placed by unit ID; its channel on the
            // port is pixel 1 of that unit.
            bool lorEnhanced = IsLOREnhancedProtocol(GetModel()->GetControllerProtocol());
            int value = lorEnhanced ? LOREnhancedUnitFromChannel(GetModel()->GetControllerDMXChannel()) : GetModel()->GetControllerDMXChannel();
            wxNumberEntryDialog dlg(parent, lorEnhanced ? "Enter the LOR unit ID" : "Enter the DMX channel", lorEnhanced ? "Unit ID" : "Channel",
                                    lorEnhanced ? "LOR Unit ID" : "DMX Channel", value, 1, lorEnhanced ? LOR_ENHANCED_MAX_UNIT : 512);
            if (dlg.ShowModal() != wxID_OK) {
                return true;
            }
            int ch = lorEnhanced ? LOREnhancedChannel(dlg.GetValue(), 1) : dlg.GetValue();
            if (id == ControllerModelDialog::CONTROLLER_DMXCHANNEL) {
                GetModel()->SetControllerDMXChannel(ch);
            } else {
                auto port = _cud->GetPortContainingModel(GetModel());
                bool start = false;
                for (const auto& it : port->GetModels()) {
                    if (start || it->GetModel() == GetModel()) {
                        it->GetModel()->SetControllerDMXChannel(ch);
                        ch += it->Channels();
                        start = true;
                    }
                }
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_BRIGHTNESS) {
            wxNumberEntryDialog dlg(parent, "Enter the Model Brightness", "Brightness", "Model Brightness", GetModel()->GetControllerBrightness(), 0, 100);
            if (dlg.ShowModal() == wxID_OK) {
                GetModel()->SetControllerProperty(CtrlProps::BRIGHTNESS_ACTIVE);
                GetModel()->SetControllerBrightness(dlg.GetValue());
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_STARTNULLS) {
            wxNumberEntryDialog dlg(parent, "Enter the Model Start Nulls", "Start Nulls", "Start Nulls", GetModel()->GetControllerStartNulls(), 0, 100);
            if (dlg.ShowModal() == wxID_OK) {
                GetModel()->SetControllerProperty(CtrlProps::START_NULLS_ACTIVE);
                GetModel()->SetControllerStartNulls(dlg.GetValue());
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_ENDNULLS) {
            wxNumberEntryDialog dlg(parent, "Enter the End Nulls", "End Nulls", "Model End Nulls", GetModel()->GetControllerEndNulls(), 0, 100);
            if (dlg.ShowModal() == wxID_OK) {
                GetModel()->SetControllerProperty(CtrlProps::END_NULLS_ACTIVE);
                GetModel()->SetControllerEndNulls(dlg.GetValue());
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_COLORORDER) {
            const auto& colorOrderList = Model::CONTROLLER_COLORORDER;
            wxArrayString choices;
            for (const auto& c : colorOrderList) choices.push_back(c);
            int selection = choices.Index(GetModel()->GetControllerColorOrder());
            wxSingleChoiceDialog dlg(parent, "Model Color Order", "Color Order", choices);
            if (selection >= 0 && selection < (int)choices.size()) {
                dlg.SetSelection(selection);
            }
            if (dlg.ShowModal() == wxID_OK) {
                GetModel()->SetControllerProperty(CtrlProps::COLOR_ORDER_ACTIVE);
                GetModel()->SetControllerColorOrder(colorOrderList[dlg.GetSelection()]);
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_GROUPCOUNT) {
            wxNumberEntryDialog dlg(parent, "Enter the Group Count", "Group Count", "Model Group Count", GetModel()->GetControllerGroupCount(), 1, 500);
            if (dlg.ShowModal() == wxID_OK) {
                GetModel()->SetControllerProperty(CtrlProps::GROUP_COUNT_ACTIVE);
                GetModel()->SetControllerGroupCount(dlg.GetValue());
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_GAMMA) {
            wxTextEntryDialog dialog(parent, "Enter the Model Gamma", "Gamma", wxString::Format("%.1f", GetModel()->GetControllerGamma()));
            if (dialog.ShowModal() == wxID_OK) {
                auto d_gamma = wxAtof(dialog.GetValue());
                if (d_gamma > 0.1 && d_gamma < 100.0) {
                    GetModel()->SetControllerProperty(CtrlProps::GAMMA_ACTIVE);
                    GetModel()->SetControllerGamma(d_gamma);
                }
            }
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_BRIGHTNESSCLEAR) {
            // This was deleting an attribute that we don't use anymore
            GetModel()->ClearControllerProperty(ControllerConnection::BRIGHTNESS_ACTIVE);
            return true;
        } else if (id == ControllerModelDialog::CONTROLLER_MODEL_STRINGS) {
            wxNumberEntryDialog dlg(parent, "Set String Count", "String Count", "Model String Count", GetModel()->GetNumPhysicalStrings(), 1, 100);
            if (dlg.ShowModal() == wxID_OK) {
                std::string mess;
                if (!GetModel()->ChangeStringCount(dlg.GetValue(), mess)) {
                    DisplayError(mess, parent);
                }
            }
            return true;
        } else {
            wxString label = ((wxMenu*)event.GetEventObject())->GetLabelText(id);
            wxString title = ((wxMenu*)event.GetEventObject())->GetHelpString(id);
            auto const types = GetModel()->GetSmartRemoteTypes();
            if (std::find(types.begin(), types.end(), label.ToStdString()) != types.end()) {
                int const port = GetModel()->GetControllerPort();
                int const sm = GetModel()->GetSmartRemote();
                int lowPort = (((port - 1) / 4) * 4) + 1;
                int highPort = lowPort + 3 < _cud->GetMaxPixelPort() ? lowPort + 3 : _cud->GetMaxPixelPort();
                for (int i = lowPort; i <= highPort; i++) {
                    for (const auto& it : _cud->GetControllerPixelPort(i)->GetModels()) {
                        if (it->GetModel()->GetSmartRemote() == sm) {
                            it->GetModel()->SetSmartRemoteType(label);
                        }
                    }
                }
                return true;
            } else if (label == "None") {
                GetModel()->SetSmartRemote(0);
                return true;
            } else if (title == "SR Port") {
                if (label >= "A" && label <= "Z") {
                    GetModel()->SetSmartRemote(int(label[0]) - 64);
                    return true;
                }
                GetModel()->SetSmartRemote(wxAtoi(label) + 1);
                return true;
            } else if (title == "Cascade") {
                int max = wxAtoi(label);
                if (max >= 1) {
                    GetModel()->SetSRMaxCascade(max);
                    return true;
                }
            }
        }
        return false;
    }
};
#pragma endregion

#pragma region Drop Target
class CMDTextDropTarget : public wxTextDropTarget
{
public:
    CMDTextDropTarget(std::list<BaseCMObject*>* objects, ControllerModelDialog* owner, wxPanel* target, bool anywhere, double& scale, ControllerCaps* caps) :
        _objects(objects),
        _owner(owner),
        _target(target),
        _anywhere(anywhere),
        _scale(scale),
        _caps(caps){};

    virtual bool OnDropText(wxCoord x, wxCoord y, const wxString& data) override
    {
        if (data == "")
            return false;

        wxPoint mouse = wxPoint(x, y);
        mouse += _owner->GetScrollPosition(_target);

        if (data.StartsWith("Model:")) {
            _owner->DropFromModels(mouse, data.AfterFirst(':'), _target);
            return true;
        } else if (data.StartsWith("Controller:")) {
            _owner->DropFromController(mouse, data.AfterFirst(':').ToStdString(), _target);
            return true;
        }
        return false;
    }

#define SCROLLMARGIN 20
#define SCROLLBY 20
    virtual wxDragResult OnDragOver(wxCoord x, wxCoord y, wxDragResult def) override
    {
        _owner->EnsureModelsCurrent();
        // handle auto scroll while dragging
        if (y > _target->GetSize().GetHeight() - SCROLLMARGIN) {
            if (_owner->Scroll(_target, 0, SCROLLBY))
                return wxDragNone;
        } else if (y < SCROLLMARGIN) {
            if (_owner->Scroll(_target, 0, -SCROLLBY))
                return wxDragNone;
        } else if (x < SCROLLMARGIN) {
            if (_owner->Scroll(_target, -SCROLLBY, 0))
                return wxDragNone;
        } else if (x > _target->GetSize().GetWidth() - SCROLLMARGIN) {
            if (_owner->Scroll(_target, SCROLLBY, 0))
                return wxDragNone;
        }

        if (_anywhere)
            return wxDragMove;

        wxDragResult res = wxDragNone;
        BaseCMObject* port = nullptr;
        BaseCMObject* sr = nullptr;

        wxPoint mouse(x, y);
        mouse += _owner->GetScrollPosition(_target);

        int portMargin = _objects->front()->GetRect().GetRight() + 2;

        for (const auto& it : *_objects) {
            it->SetOver(BaseCMObject::HITLOCATION::NONE);
        }

        for (const auto& it : *_objects) {
            auto m = dynamic_cast<ModelCMObject*>(it);
            auto sro = dynamic_cast<SRCMObject*>(it);
            // we can only be over a model if we are to the right of the port labels
            if (it->GetType() == "MODEL" && x > portMargin && it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE && !_owner->IsDragging(m) && (m == nullptr || m->IsMain())) {
                it->SetOver(it->HitTest(mouse));
                res = wxDragMove;
                if (port != nullptr)
                    port->SetOver(BaseCMObject::HITLOCATION::NONE);
                if (sr != nullptr)
                    sr->SetOver(BaseCMObject::HITLOCATION::NONE);
                port = nullptr;
                sr = nullptr;
                break;
            } else if (it->GetType() == "SR" && x > portMargin && it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE && !sro->IsSameRemote(_owner->GetDragging())) {
                // if we are dragging model then it should be all ... but if it is a SR then it should be the hit test result
                it->SetOver(BaseCMObject::HITLOCATION::ALL);
                if (port != nullptr)
                    port->SetOver(BaseCMObject::HITLOCATION::NONE);
                sr = it;
                port = nullptr;
                res = wxDragMove;
            } else if (it->GetType() == "PORT" && it->HitYTest(wxPoint(x, y + _owner->GetScrollPosition(_target).y))) {
                if (sr == nullptr) {
                    it->SetOver(BaseCMObject::HITLOCATION::ALL);
                    port = it;
                    if (sr != nullptr)
                        sr->SetOver(BaseCMObject::HITLOCATION::NONE);
                    sr = nullptr;
                    res = wxDragMove;
                }
            }
        }

        _target->Refresh();

        return res;
    }

    std::list<BaseCMObject*>* _objects = nullptr;
    ControllerModelDialog* _owner = nullptr;
    wxPanel* _target = nullptr;
    bool _anywhere = false;
    double& _scale;
    ControllerCaps* _caps = nullptr;
};
#pragma endregion

#pragma region Printing
ControllerModelPrintout::ControllerModelPrintout(ControllerModelDialog* controllerDialog, const wxString& title, wxSize boxSize, wxSize panelSize) :
    _controllerDialog(controllerDialog),
    _page_count(1),
    _page_count_w(1),
    _page_count_h(1),
    _orient(wxPORTRAIT),
    _paper_type(wxPAPER_LETTER),
    _max_x(600),
    _max_y(800),
    _box_size(boxSize),
    _panel_size(panelSize)
{}

bool ControllerModelPrintout::OnPrintPage(int pageNum)
{
    int x_page = (pageNum - 1) % _page_count_w;
    int y_page = (pageNum - 1) / _page_count_w;
    int startX = x_page * _max_x;
    int startY = y_page * _max_y;

    wxString pagename = wxString::Format("Page %d-%d", y_page + 1, x_page + 1);

    wxBitmap bmp = _controllerDialog->RenderPicture(startY, startX, _max_x, _max_y, pagename);
    wxDC* dc = GetDC();

    MapScreenSizeToPage();
    FitThisSizeToPageMargins(bmp.GetSize(), _page_setup);
    dc->DrawBitmap(bmp, 0, 0);
    return true;
}

bool ControllerModelPrintout::HasPage(int pageNum)
{
    if (pageNum >= 1 && pageNum <= _page_count)
        return true;
    else
        return false;
}

void ControllerModelPrintout::OnBeginPrinting()
{
    wxSize paperSize = _page_setup.GetPaperSize();

    // I'm using arbitrary scale factors
    if (_orient == wxPORTRAIT) {
        _max_x = paperSize.GetWidth() * 3.0;
        _max_y = paperSize.GetHeight() * 3.0;
    } else {
        _max_x = paperSize.GetHeight() * 3.0;
        _max_y = paperSize.GetWidth() * 3.0;
    }

    // Snap down to a whole number of boxes per page BEFORE calibrating the DC
    // scale below. Calibrating first (the previous order) fit the DC to the
    // larger, unsnapped paper area, then shrank the per-page area to a box
    // multiple afterward - so the printed grid never actually reached the
    // margins it was supposedly fitted to, leaving the page under-filled.
    int boxPerPageH = _max_y / _box_size.GetY();
    _max_y = (boxPerPageH)*_box_size.GetY();
    _page_count_h = std::ceil((float)_panel_size.GetY() / (float)_max_y);

    int boxPerPageW = _max_x / _box_size.GetX();
    _max_x = (boxPerPageW)*_box_size.GetX();
    _page_count_w = std::ceil((float)_panel_size.GetX() / (float)_max_x);

    FitThisSizeToPageMargins(wxSize(_max_x, _max_y), _page_setup);

    _page_count = _page_count_w * _page_count_h;
}

void ControllerModelPrintout::preparePrint()
{
    // Paper/orientation are already set via SetDefaultPageSetup() from the
    // print preview dialog's own controls, so there's no need for the OS
    // Page Setup dialog here - showing it was redundant with our own UI and,
    // since it wasn't reliably pre-populated from _page_setup, could end up
    // overriding the user's preview-dialog choice with different values right
    // before printing.
    _page_setup.SetMarginTopLeft(wxPoint(16, 16));
    _page_setup.SetMarginBottomRight(wxPoint(16, 16));
}

void ControllerModelPrintout::SetDefaultPageSetup(wxPaperSize paperId, wxPrintOrientation orient)
{
    wxPrintData printdata = _page_setup.GetPrintData();
    printdata.SetPaperId(paperId);
    printdata.SetOrientation(orient);
    _page_setup = wxPageSetupDialogData(printdata);
    _paper_type = paperId;
    _orient = orient;
}
#pragma endregion

#pragma region Constructor
ControllerModelDialog::ControllerModelDialog(wxWindow* parent, UDController* cud, ModelManager* mm, Controller* controller, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    _cud(cud),
    _controller(controller),
    _mm(mm),
    _xLights((xLightsFrame*)parent)
{
    ++s_activeCount;

    //(*Initialize(ControllerModelDialog)
    wxBoxSizer* BoxSizer1;
    wxFlexGridSizer* FlexGridSizer1;
    wxFlexGridSizer* FlexGridSizer2;
    wxFlexGridSizer* FlexGridSizer3;
    wxFlexGridSizer* FlexGridSizer5;

    Create(parent, wxID_ANY, _("Controller Visualiser"), wxDefaultPosition, wxDefaultSize, wxCAPTION|wxRESIZE_BORDER|wxCLOSE_BOX|wxMAXIMIZE_BOX, _T("wxID_ANY"));
    SetClientSize(wxSize(500,500));
    FlexGridSizer1 = new wxFlexGridSizer(1, 1, 0, 0);
    FlexGridSizer1->AddGrowableCol(0);
    FlexGridSizer1->AddGrowableRow(0);
    SplitterWindow1 = new wxSplitterWindow(this, ID_SPLITTERWINDOW1, wxDefaultPosition, wxDefaultSize, wxSP_3D|wxSP_LIVE_UPDATE|wxTAB_TRAVERSAL, _T("ID_SPLITTERWINDOW1"));
    SplitterWindow1->SetSashGravity(1);
    Panel3 = new wxPanel(SplitterWindow1, ID_PANEL3, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL3"));
    FlexGridSizer5 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer5->AddGrowableCol(0);
    FlexGridSizer5->AddGrowableRow(0);
    PanelController = new wxPanel(Panel3, ID_PANEL1, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE, _T("ID_PANEL1"));
    FlexGridSizer5->Add(PanelController, 1, wxALL|wxEXPAND, 0);
    ScrollBar_Controller_V = new wxScrollBar(Panel3, ID_SCROLLBAR1, wxDefaultPosition, wxDefaultSize, wxSB_VERTICAL, wxDefaultValidator, _T("ID_SCROLLBAR1"));
    ScrollBar_Controller_V->SetScrollbar(0, 1, 10, 1);
    FlexGridSizer5->Add(ScrollBar_Controller_V, 1, wxALL|wxEXPAND, 0);
    ScrollBar_Controller_H = new wxScrollBar(Panel3, ID_SCROLLBAR2, wxDefaultPosition, wxDefaultSize, wxSB_HORIZONTAL, wxDefaultValidator, _T("ID_SCROLLBAR2"));
    ScrollBar_Controller_H->SetScrollbar(0, 1, 10, 1);
    FlexGridSizer5->Add(ScrollBar_Controller_H, 1, wxALL|wxEXPAND, 0);
    FlexGridSizer5->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 0);
    BoxSizer1 = new wxBoxSizer(wxHORIZONTAL);
    StaticText1 = new wxStaticText(Panel3, ID_STATICTEXT1, _("Box size:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
    BoxSizer1->Add(StaticText1, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
    Slider_Box_Scale = new wxSlider(Panel3, ID_SLIDER_BOX_SCALE, 10, 1, 50, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_BOX_SCALE"));
    Slider_Box_Scale->SetTickFreq(1);
    Slider_Box_Scale->SetToolTip(_("Box Size"));
    BoxSizer1->Add(Slider_Box_Scale, 1, wxALL|wxEXPAND, 1);
    StaticText2 = new wxStaticText(Panel3, ID_STATICTEXT2, _("Font size:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT2"));
    BoxSizer1->Add(StaticText2, 0, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
    Slider_Font_Scale = new wxSlider(Panel3, ID_SLIDER_FONT_SCALE, 15, 1, 72, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_SLIDER_FONT_SCALE"));
    Slider_Font_Scale->SetTickFreq(1);
    Slider_Font_Scale->SetToolTip(_("Font Size"));
    BoxSizer1->Add(Slider_Font_Scale, 1, wxALL|wxEXPAND, 1);
    FlexGridSizer5->Add(BoxSizer1, 1, wxALL|wxEXPAND, 3);
    FlexGridSizer5->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Check = new wxTextCtrl(Panel3, ID_TEXTCTRL1, wxEmptyString, wxDefaultPosition, wxSize(-1,100), wxTE_MULTILINE|wxTE_READONLY|wxALWAYS_SHOW_SB, wxDefaultValidator, _T("ID_TEXTCTRL1"));
    FlexGridSizer5->Add(TextCtrl_Check, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer5->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Panel3->SetSizer(FlexGridSizer5);
    Panel4 = new wxPanel(SplitterWindow1, ID_PANEL4, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL4"));
    FlexGridSizer3 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer3->AddGrowableCol(0);
    FlexGridSizer3->AddGrowableRow(2);
    CheckBox_HideOtherControllerModels = new wxCheckBox(Panel4, ID_CHECKBOX1, _("Hide models assigned to other controllers"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
    CheckBox_HideOtherControllerModels->SetValue(false);
    FlexGridSizer3->Add(CheckBox_HideOtherControllerModels, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_ModelFilter = new wxSearchCtrl(Panel4, ID_TEXTCTRL_MODEL_FILTER, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    TextCtrl_ModelFilter->SetDescriptiveText(_("Filter models..."));
    TextCtrl_ModelFilter->ShowCancelButton(true);
    FlexGridSizer3->Add(TextCtrl_ModelFilter, 0, wxALL|wxEXPAND, 5);
    FlexGridSizer2 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer2->AddGrowableCol(0);
    FlexGridSizer2->AddGrowableRow(0);
    PanelModels = new wxPanel(Panel4, ID_PANEL2, wxDefaultPosition, wxDefaultSize, wxBORDER_SIMPLE, _T("ID_PANEL2"));
    FlexGridSizer2->Add(PanelModels, 1, wxALL|wxEXPAND, 0);
    ScrollBar_Models = new wxScrollBar(Panel4, ID_SCROLLBAR3, wxDefaultPosition, wxDefaultSize, wxSB_VERTICAL, wxDefaultValidator, _T("ID_SCROLLBAR3"));
    ScrollBar_Models->SetScrollbar(0, 1, 10, 1);
    FlexGridSizer2->Add(ScrollBar_Models, 1, wxALL|wxEXPAND, 0);
    FlexGridSizer3->Add(FlexGridSizer2, 1, wxALL|wxEXPAND, 0);
    Panel4->SetSizer(FlexGridSizer3);
    SplitterWindow1->SplitVertically(Panel3, Panel4);
    SplitterWindow1->SetSashPosition(1000);
    FlexGridSizer1->Add(SplitterWindow1, 1, wxALL|wxEXPAND, 5);
    SetSizer(FlexGridSizer1);
    Layout();

    PanelController->Connect(wxEVT_PAINT, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerPaint, NULL, this);
    PanelController->Connect(wxEVT_KEY_DOWN, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerKeyDown, NULL, this);
    PanelController->Connect(wxEVT_LEFT_DOWN, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerLeftDown, NULL, this);
    PanelController->Connect(wxEVT_LEFT_UP, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerLeftUp, NULL, this);
    PanelController->Connect(wxEVT_LEFT_DCLICK, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerLeftDClick, NULL, this);
    PanelController->Connect(wxEVT_RIGHT_DOWN, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerRightDown, NULL, this);
    PanelController->Connect(wxEVT_MOTION, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerMouseMove, NULL, this);
    PanelController->Connect(wxEVT_ENTER_WINDOW, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerMouseEnter, NULL, this);
    PanelController->Connect(wxEVT_LEAVE_WINDOW, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerMouseLeave, NULL, this);
    PanelController->Connect(wxEVT_MOUSEWHEEL, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerMouseWheel, NULL, this);
    PanelController->Connect(wxEVT_SIZE, (wxObjectEventFunction)&ControllerModelDialog::OnPanelControllerResize, NULL, this);
    Connect(ID_SCROLLBAR1, wxEVT_SCROLL_TOP|wxEVT_SCROLL_BOTTOM|wxEVT_SCROLL_LINEUP|wxEVT_SCROLL_LINEDOWN|wxEVT_SCROLL_PAGEUP|wxEVT_SCROLL_PAGEDOWN|wxEVT_SCROLL_THUMBTRACK|wxEVT_SCROLL_THUMBRELEASE|wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_Controller_VScroll);
    Connect(ID_SCROLLBAR1, wxEVT_SCROLL_THUMBTRACK, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_Controller_VScrollThumbTrack);
    Connect(ID_SCROLLBAR1, wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_Controller_VScrollChanged);
    Connect(ID_SCROLLBAR2, wxEVT_SCROLL_TOP|wxEVT_SCROLL_BOTTOM|wxEVT_SCROLL_LINEUP|wxEVT_SCROLL_LINEDOWN|wxEVT_SCROLL_PAGEUP|wxEVT_SCROLL_PAGEDOWN|wxEVT_SCROLL_THUMBTRACK|wxEVT_SCROLL_THUMBRELEASE|wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_Controller_HScroll);
    Connect(ID_SCROLLBAR2, wxEVT_SCROLL_THUMBTRACK, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_Controller_HScrollThumbTrack);
    Connect(ID_SCROLLBAR2, wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_Controller_HScrollChanged);
    Connect(ID_SLIDER_BOX_SCALE, wxEVT_COMMAND_SLIDER_UPDATED, (wxObjectEventFunction)&ControllerModelDialog::OnSlider_ScaleCmdSliderUpdated);
    Connect(ID_SLIDER_FONT_SCALE, wxEVT_COMMAND_SLIDER_UPDATED, (wxObjectEventFunction)&ControllerModelDialog::OnSlider_ScaleCmdSliderUpdated);
    Connect(ID_CHECKBOX1, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&ControllerModelDialog::OnCheckBox_HideOtherControllerModelsClick);
    TextCtrl_ModelFilter->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN, &ControllerModelDialog::OnTextCtrl_ModelFilterCancel, this);
    TextCtrl_ModelFilter->Bind(wxEVT_SEARCHCTRL_SEARCH_BTN, &ControllerModelDialog::OnTextCtrl_ModelFilterText, this);
    TextCtrl_ModelFilter->Bind(wxEVT_TEXT, &ControllerModelDialog::OnTextCtrl_ModelFilterText, this);
    PanelModels->Connect(wxEVT_PAINT, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsPaint, NULL, this);
    PanelModels->Connect(wxEVT_KEY_DOWN, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsKeyDown, NULL, this);
    PanelModels->Connect(wxEVT_LEFT_DOWN, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsLeftDown, NULL, this);
    PanelModels->Connect(wxEVT_LEFT_UP, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsLeftUp, NULL, this);
    PanelModels->Connect(wxEVT_LEFT_DCLICK, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsLeftDClick, NULL, this);
    PanelModels->Connect(wxEVT_RIGHT_DOWN, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsRightDown, NULL, this);
    PanelModels->Connect(wxEVT_MOTION, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsMouseMove, NULL, this);
    PanelModels->Connect(wxEVT_ENTER_WINDOW, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsMouseEnter, NULL, this);
    PanelModels->Connect(wxEVT_LEAVE_WINDOW, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsMouseLeave, NULL, this);
    PanelModels->Connect(wxEVT_MOUSEWHEEL, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsMouseWheel, NULL, this);
    PanelModels->Connect(wxEVT_SIZE, (wxObjectEventFunction)&ControllerModelDialog::OnPanelModelsResize, NULL, this);
    Connect(ID_SCROLLBAR3, wxEVT_SCROLL_TOP|wxEVT_SCROLL_BOTTOM|wxEVT_SCROLL_LINEUP|wxEVT_SCROLL_LINEDOWN|wxEVT_SCROLL_PAGEUP|wxEVT_SCROLL_PAGEDOWN|wxEVT_SCROLL_THUMBTRACK|wxEVT_SCROLL_THUMBRELEASE|wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_ModelsScroll);
    Connect(ID_SCROLLBAR3, wxEVT_SCROLL_THUMBTRACK, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_ModelsScrollThumbTrack);
    Connect(ID_SCROLLBAR3, wxEVT_SCROLL_CHANGED, (wxObjectEventFunction)&ControllerModelDialog::OnScrollBar_ModelsScrollChanged);
    //*)

    auto* moreButton = new wxButton(Panel3, wxID_ANY, _("More..."));
    moreButton->SetToolTip(_("Print, save as a spreadsheet or remove all models. Right-click a model or port for its own commands."));
    moreButton->Bind(wxEVT_BUTTON, [this, moreButton](wxCommandEvent&) {
        EnsureModelsCurrent();
        ShowControllerMenu(nullptr, ScreenToClient(moreButton->ClientToScreen(wxPoint(0, moreButton->GetSize().y))));
    });
    moreButton->Bind(wxEVT_KEY_DOWN, &ControllerModelDialog::OnKeyDown, this);
    moreButton->MoveAfterInTabOrder(Slider_Font_Scale);
    TextCtrl_Check->SetMinSize(FromDIP(wxSize(-1, 100)));
    Slider_Font_Scale->GetContainingSizer()->Add(moreButton, 0, wxALL | wxALIGN_CENTER_VERTICAL, FromDIP(5));
    for (auto* slider : { Slider_Box_Scale, Slider_Font_Scale }) {
        slider->GetContainingSizer()->GetItem(slider)->SetFlag(wxALL | wxALIGN_CENTER_VERTICAL);
    }

    // Reset the static visualizer filter to empty on every dialog construction
    // so a stale value from a previous dialog session can't carry over and
    // unexpectedly dim models on the newly-opened visualizer. The SearchCtrl
    // itself starts empty, so this just keeps the static in sync.
    BaseCMObject::SetVisualizerFilter(wxEmptyString);

    // The model-pool filter (TextCtrl_ModelFilter) is the single filter for
    // this dialog: it hides non-matching unassigned models in the pool AND
    // dims non-matching assigned models on the controller visualizer (see
    // OnTextCtrl_ModelFilterText). No separate visualizer filter box.
    TextCtrl_ModelFilter->SetToolTip(wxString::Format(_(
        "Filters the model pool and dims non-matching models on the "
        "controller visualizer. Empty filter = normal view.\n%s"), wxFilterQuery::Hint()));

    ::SetColours(false);

    PanelController->SetBackgroundStyle(wxBG_STYLE_PAINT);
    PanelModels->SetBackgroundStyle(wxBG_STYLE_PAINT);

    Connect(wxEVT_KEY_DOWN, (wxObjectEventFunction)&ControllerModelDialog::OnKeyDown, 0, this);
    TextCtrl_Check->Bind(wxEVT_KEY_DOWN, &ControllerModelDialog::OnKeyDown, this);
    CheckBox_HideOtherControllerModels->Bind(wxEVT_KEY_DOWN, &ControllerModelDialog::OnKeyDown, this);
    ScrollBar_Controller_H->Bind(wxEVT_KEY_DOWN, &ControllerModelDialog::OnKeyDown, this);
    ScrollBar_Controller_V->Bind(wxEVT_KEY_DOWN, &ControllerModelDialog::OnKeyDown, this);
    ScrollBar_Models->Bind(wxEVT_KEY_DOWN, &ControllerModelDialog::OnKeyDown, this);
    TextCtrl_ModelFilter->Bind(wxEVT_KEY_DOWN, &ControllerModelDialog::OnKeyDown, this);

    // PanelController->SetBackgroundStyle(wxBG_STYLE_PAINT);
    // PanelModels->SetBackgroundStyle(wxBG_STYLE_PAINT);

    wxSize panel4Size = wxSize(std::max((int)(LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + LEFT_RIGHT_MARGIN + ScrollBar_Models->GetSize().GetWidth() + 10), (int)CheckBox_HideOtherControllerModels->GetSize().GetWidth() + FromDIP(12)), -1);
    Panel4->SetMinSize(panel4Size);
    wxSize const screen = wxDisplay(this).GetClientArea().GetSize();
    wxSize minimum = FromDIP(wxSize(640, 400));
    minimum.DecTo(screen);
    SetMinSize(minimum);
    wxSize initial = FromDIP(wxSize(1200, 800));
    initial.DecTo(screen);
    SetSize(initial);

    if (_cud == nullptr) {
        spdlog::critical("ControllerModelDialog created with no ControllerUploadData ... this is not going to end well.");
    }

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        CheckBox_HideOtherControllerModels->SetValue(config->ReadBool("ControllerModelHideOtherControllerModels", false));
        Slider_Box_Scale->SetValue(config->ReadLong("ControllerModelBoxScale", 10));
        Slider_Font_Scale->SetValue(config->ReadLong("ControllerModelFontScale", 15));
        _scale = Slider_Box_Scale->GetValue() / 10.0;

        wxPoint loc(-1, -1);
        wxSize sz;
        LoadWindowPosition("ControllerModelDialogPosition", sz, loc);
        if (loc.x != -1) {
            SetPosition(loc);
            SetSize(sz);
        }
        EnsureWindowIsOnScreen(this);
    }

    // The sash moves with the width of the window, so it is set after the last resize.
    Layout();
    int sash = GetClientSize().GetWidth() - std::max(panel4Size.GetWidth(), FromDIP(200));
    if (config != nullptr) {
        sash = config->ReadLong("ControllerModelSashPosition", sash);
    }
    SplitterWindow1->SetSashPosition(sash);

    _autoLayout = _controller->IsAutoLayout();

    _title = controller->GetLongDescription();
    SetLabel(_title);

    _caps = ControllerCaps::GetControllerConfig(_controller);

    CMDTextDropTarget* cmdt = new CMDTextDropTarget(&_controllers, this, PanelController, false, _scale, _caps);
    PanelController->SetDropTarget(cmdt);

    cmdt = new CMDTextDropTarget(&_models, this, PanelModels, true, _scale, _caps);
    PanelModels->SetDropTarget(cmdt);

    bool changed = false;

    if (_autoLayout) {
        // If you are doing auto layout then all models must have controller name set ... this may much up model chaining but it has to be done
        // or things will get funky
        if (_cud->SetAllModelsToControllerName(_controller->GetName())) {
            wxMessageBox("This controller uses Auto Layout, so the models on its ports have been assigned to it. That can change the order of the models on a port. Check the order here and correct it if needed.", "Models Assigned to This Controller", wxOK | wxICON_INFORMATION | wxCENTER, parent);
            changed = true;
        }
    } else {
        CheckBox_HideOtherControllerModels->SetValue(false);
        CheckBox_HideOtherControllerModels->Enable(false);
    }

    if (_caps != nullptr) {
        changed |= _cud->SetAllModelsToValidProtocols(_caps->GetPixelProtocols(), _caps->GetSerialProtocols(), !_caps->SupportsMultipleSimultaneousOutputProtocols());

        if (!_caps->SupportsSmartRemotes()) {
            changed |= _cud->ClearSmartRemoteOnAllModels();
        }
    }

    // force all models to be re-laid out if auto layout models is selected
    if (_controller->IsAutoLayout()) {
        _xLights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "ControllerModelDialog::ControllerModelDialog");
        _xLights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "ControllerModelDialog::ControllerModelDialog");
    }

    if (changed) {
        // Now need to let all the recalculations work
        while (!_xLights->DoAllWork()) {
            // dont get into a redraw loop from here
            _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
        }
    }

    ReloadModels();
    Layout();

    PanelModels->SetFocus();
}

ControllerModelDialog::~ControllerModelDialog()
{
    // The highlight tracks this window's selection, so it goes with it.
    ClearVisualiserHighlight();

    // Clear the static visualizer filter - otherwise a stale value would
    // linger past the lifetime of this dialog and dim models the next time
    // the dialog is constructed before the user typed anything.
    BaseCMObject::SetVisualizerFilter(wxEmptyString);

    --s_activeCount;
    SaveWindowPosition("ControllerModelDialogPosition", this);
    auto* config = GetXLightsConfig();
    config->Write("ControllerModelSashPosition", SplitterWindow1->GetSashPosition());

    while (_models.size() > 0) {
        delete _models.front();
        _models.pop_front();
    }

    while (_controllers.size() > 0) {
        delete _controllers.front();
        _controllers.pop_front();
    }

    //(*Destroy(ControllerModelDialog)
    //*)
}
#pragma endregion

bool ModelSortName(const BaseCMObject* first, const BaseCMObject* second)
{
    auto mm1 = dynamic_cast<const ModelCMObject*>(first);
    auto mm2 = dynamic_cast<const ModelCMObject*>(second);

    if (mm1 == nullptr || mm2 == nullptr) {
        return first->GetType() < second->GetType();
    }

    wxString m1 = mm1->GetName();
    m1.LowerCase();
    wxString m2 = mm2->GetName();
    m2.LowerCase();

    return NumberAwareStringCompare(m1, m2) < 0;
}

// _cud's ports hold the Model* from its last Rescan, but this dialog's modal
// loop still dispatches collaboration edits and queued model work, which can
// add, replace or delete models under it. Every handler that reads _cud or
// _lastDropped calls this first.
bool ControllerModelDialog::EnsureModelsCurrent()
{
    if (_cud->IsCurrent()) {
        return false;
    }
    if (!_mm->IsModelValid(_lastDropped)) {
        _lastDropped = nullptr;
    }
    ReloadModels();
    return true;
}

void ControllerModelDialog::ReloadModels()
{
    // we are  deleting the models, make sure the deleted stuff is not referenced
    _dragging = nullptr;
    _popup = nullptr;
    
    _cud->Rescan(true);
    std::string check;
    if (_caps != nullptr) {
        _cud->Check(_caps, check);
    }

    while (_models.size() > 0) {
        delete _models.front();
        _models.pop_front();
    }

    while (_controllers.size() > 0) {
        delete _controllers.front();
        _controllers.pop_front();
    }

    FixDMXChannels();

    int hiddenUnassignedPreview = 0;
    for (const auto& it : *_mm) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            if (it.second->IsActive() && it.second->GetLayoutGroup() == "Unassigned" && _cud->GetControllerPortModel(it.second->GetName(), 0) == nullptr) {
                ++hiddenUnassignedPreview;
            }
            if (_controller->ContainsChannels(it.second->GetFirstChannel() + 1, it.second->GetLastChannel() + 1)) {
                auto shadows = it.second->GetShadowedBy();
                if (shadows.size() > 0) {
                    std::string sh;
                    for (const auto& it : shadows) {
                        if (sh != "")
                            sh += ", ";
                        sh += it;
                    }
                    check += "WARN: " + it.second->Name() + " is shadowed by " + sh + ".\n";
                }
            }
        }
    }
    if (!_autoLayout) {
        check += "WARN: Auto Layout not set. Some functionality disabled.\n";
    }
    if (!_controller->IsAutoSize()) {
        check += "WARN: Auto Size not set. Some functionality disabled.\n";
    }
    // a handful is normal; many usually means an import or deleted preview left models with nowhere to show
    if (hiddenUnassignedPreview > 10) {
        check += "WARN: " + std::to_string(hiddenUnassignedPreview) + " models are not shown because their Preview is 'Unassigned'. Set their Preview in Layout to make them available here.\n";
    }

    TextCtrl_Check->SetValue(check);

    wxString modelFilter = TextCtrl_ModelFilter->GetValue().Lower();
    wxFilterQuery const modelFilterQuery(TextCtrl_ModelFilter->GetValue());
    for (const auto& it : *_mm) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup && it.second->IsActive()) {
            if (_cud->GetControllerPortModel(it.second->GetName(), 0) == nullptr &&
                ((_autoLayout && !CheckBox_HideOtherControllerModels->GetValue()) || // hide models on other controllers not set
                    ((_autoLayout && CheckBox_HideOtherControllerModels->GetValue() && (it.second->GetController() == nullptr || _controller->GetName() == it.second->GetControllerName() || it.second->GetControllerName() == "" || it.second->GetControllerName() == NO_CONTROLLER || _controller->ContainsChannels(it.second->GetFirstChannel() + 1, it.second->GetLastChannel() + 1))) ||
                        _controller->ContainsChannels(it.second->GetFirstChannel() + 1, it.second->GetLastChannel() + 1)))) {
                if (modelFilter.empty() || modelFilterQuery.Matches(it.second->GetName())) {
                    _models.push_back(new ModelCMObject(nullptr, 0, it.second->GetName(), it.second->GetName(), _mm, _cud, _caps, wxPoint(5, 0), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE), BaseCMObject::STYLE_STRINGS, _scale));
                }
            }
        }
    }

    _models.sort(ModelSortName);

    int y = TOP_BOTTOM_MARGIN;
    for (auto it : _models) {
        it->SetLocationY(y);
        y += VERTICAL_GAP + VERTICAL_SIZE;
    }

    _scale = (Slider_Box_Scale->GetValue() / 10.0);
    _modelsy = y;

    int panely = PanelModels->GetSize().y;
    ScrollBar_Models->SetRange(_modelsy);
    ScrollBar_Models->SetPageSize(_modelsy / 10);
    ScrollBar_Models->SetThumbSize(panely);
    PanelModels->Refresh();

    y = VERTICAL_GAP;

    // go through and mark any ports in blocks where at least one model is on a smart remote ... we need to leave more space on these ports for the SR visual element
    _cud->TagSmartRemotePorts();

    std::list<int> pixelPortsWithSmartRemotes;

    bool mergeConsecutiveVirtualStrings = _caps == nullptr ? true : _caps->MergeConsecutiveVirtualStrings();

    int maxx = 0;
    for (int i = 0; i < std::max((_caps == nullptr ? 0 : _caps->GetMaxPixelPort()), _cud->GetMaxPixelPort()); i++) {
        auto cmp = new PortCMObject(PortCMObject::PORTTYPE::PIXEL, i + 1, _cud, _caps, wxPoint(LEFT_RIGHT_MARGIN, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE), BaseCMObject::STYLE_PIXELS, i + 1 > (_caps == nullptr ? _cud->GetMaxPixelPort() : _caps->GetMaxPixelPort()), _scale);
        _controllers.push_back(cmp);

        auto pp = _cud->GetControllerPixelPort(i + 1);
        if (pp != nullptr) {
            int currentSmartRemote = 0;
            int smartRemoteCount = _cud->GetSmartRemoteCount(i + 1);

            if (!mergeConsecutiveVirtualStrings) {
                if (pp->IsSmartRemotePort()) {
                    y += SRY_GAP; // this adds the gap for FPP controllers
                }
            }

            if (_caps != nullptr && _caps->SupportsUniversePerString() && _controller->GetType() == CONTROLLER_ETHERNET) {
                auto const ups = ((ControllerEthernet*)_controller)->IsUniversePerString();
                pp->SetPackedStrings(!ups);
                pp->SetSeparateUniverses(ups);
            }

            if (_caps == nullptr || _caps->SupportsVirtualStrings()) {
                pp->CreateVirtualStrings(mergeConsecutiveVirtualStrings);
                if (pp->GetVirtualStringCount() == 0) {
                    y += VERTICAL_GAP + VERTICAL_SIZE;
                    if (mergeConsecutiveVirtualStrings) {
                        if (pp->IsSmartRemotePort()) {
                            y += SRY_GAP + SRYLABEL_SIZE;
                            for (int sr = 1; sr < smartRemoteCount; ++sr) {
                                y += VERTICAL_GAP + VERTICAL_SIZE + SRY_GAP + SRYLABEL_SIZE;
                            }
                        }
                    }
                } else {
                    int vs = 0;
                    int x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP;
                    for (const auto& it : pp->GetVirtualStrings()) {
                        for (const auto& it2 : it->_models) {
                            if (pp->IsSmartRemotePort() && it2->GetSmartRemote() > currentSmartRemote) {
                                if (mergeConsecutiveVirtualStrings) {
                                    if (currentSmartRemote > 0) {
                                        y += SRYLABEL_SIZE;
                                    }
                                    for (int i = currentSmartRemote; i < it2->GetSmartRemote(); ++i) {
                                        y += SRY_GAP;
                                        if (i != it2->GetSmartRemote() - 1) {
                                            y += SRYLABEL_SIZE;
                                        }
                                    }
                                }
                            }

                            if (it2->GetModel() != nullptr) {
                                if (it2->GetModel()->GetSmartRemote() != 0)
                                    pixelPortsWithSmartRemotes.push_back(i + 1);
                                auto cmm = new ModelCMObject(pp, vs, it2->GetModel()->GetName(), it2->GetName(), _mm, _cud, _caps, wxPoint(x, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE), BaseCMObject::STYLE_PIXELS, _scale);
                                _controllers.push_back(cmm);
                                x += HORIZONTAL_SIZE + HORIZONTAL_GAP;
                            }

                            currentSmartRemote = it2->GetSmartRemote();
                        }
                        if (x > maxx)
                            maxx = x;
                        if (mergeConsecutiveVirtualStrings) {
                            y += VERTICAL_GAP + VERTICAL_SIZE;
                            x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP;
                        }
                    }
                    if (!mergeConsecutiveVirtualStrings) {
                        y += VERTICAL_GAP + VERTICAL_SIZE;
                    } else {
                        if (pp->IsSmartRemotePort()) {
                            y += SRYLABEL_SIZE;
                        }
                        for (int sr = currentSmartRemote; sr < smartRemoteCount; ++sr) {
                            y += VERTICAL_GAP + VERTICAL_SIZE + SRY_GAP + SRYLABEL_SIZE;
                        }
                    }
                }
            } else {
                int x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP;
                for (const auto& it : pp->GetModels()) {
                    if (it->GetModel() != nullptr) {
                        auto cmm = new ModelCMObject(pp, 0, it->GetModel()->GetName(), it->GetName(), _mm, _cud, _caps, wxPoint(x, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE), BaseCMObject::STYLE_PIXELS, _scale);
                        _controllers.push_back(cmm);
                        x += HORIZONTAL_SIZE + HORIZONTAL_GAP;
                    }
                }
                if (x > maxx)
                    maxx = x;
                y += VERTICAL_GAP + VERTICAL_SIZE;
            }

            if (!mergeConsecutiveVirtualStrings) {
                if (pp->IsSmartRemotePort()) {
                    y += SRYLABEL_SIZE; // this adds the gap for FPP controllers
                }

                // Now add in the smart receivers for the port ... as they are all in a line things are easier
                for (int sr = 1; sr <= smartRemoteCount; ++sr) {
                    wxPoint start(999999, 999999);
                    wxSize size(0, 0);
                    int empty = pp->CountEmptySmartRemotesBefore(sr);
                    for (auto& it : _controllers) {
                        if (it->GetType() == "MODEL" && static_cast<ModelCMObject*>(it)->IsPortSR(i + 1, sr)) {
                            it->SetSROffset((sr - 1) * 2 * SRX_GAP /* - (sr > 1 ? SRX_GAP : 0) */ + empty * (HORIZONTAL_GAP), 0);
                            start = wxPoint(std::min(start.x, (int)(it->GetRect().x - SRX_GAP)), std::min(start.y, (int)(it->GetRect().y - SRY_GAP)));
                            size = wxSize(std::max((int)(it->GetRect().GetRight() - start.x + SRX_GAP), size.x), std::max((int)(it->GetRect().y + it->GetRect().height - start.y + SRY_GAP + SRYLABEL_SIZE - VERTICAL_GAP), size.y));
                        }
                    }

                    if (size == wxSize(0, 0)) {
                        // we need to do special things if there are no models
                        size = wxSize(2 * SRX_GAP, SRY_GAP + VERTICAL_SIZE + SRYLABEL_SIZE);

                        // need to find last end before this one
                        int x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP + (sr - 1) * (2 * SRX_GAP + HORIZONTAL_GAP) - SRX_GAP;
                        for (const auto& it : _controllers) {
                            if (it->GetType() == "MODEL") {
                                int msr = static_cast<ModelCMObject*>(it)->GetSmartRemote();
                                int mp = static_cast<ModelCMObject*>(it)->GetPort()->GetPort();
                                if (msr < sr && mp == pp->GetPort()) {
                                    x = std::max(x, (int)(it->GetRect().GetRight() + (sr - msr) * (2 * SRX_GAP + HORIZONTAL_GAP) - SRX_GAP));
                                }
                            }
                        }
                        start = wxPoint(x, cmp->GetRect().y);
                    }

                    auto csr = new SRCMObject(pp, sr, _cud, _caps, start, size, BaseCMObject::STYLE_PIXELS, _scale, _controller->GetVendor() == "HinksPix");
                    _controllers.push_back(csr);
                }
            } else {
                // Now add in the smart receivers for the port
                for (int sr = 1; sr <= smartRemoteCount; ++sr) {
                    wxPoint start(999999, 999999);
                    wxSize size(0, 0);
                    int porty = 0;
                    for (const auto& it : _controllers) {
                        if (it->GetType() == "PORT" && static_cast<PortCMObject*>(it)->GetPort() == i + 1) {
                            porty = it->GetRect().y;
                        }
                        if (it->GetType() == "MODEL" && static_cast<ModelCMObject*>(it)->IsPortSR(i + 1, sr)) {
                            start = wxPoint(std::min(start.x, (int)(it->GetRect().x - SRX_GAP)), std::min(start.y, (int)(it->GetRect().y - SRY_GAP)));
                            size = wxSize(std::max((int)(it->GetRect().GetRight() - start.x + SRX_GAP), size.x), std::max((int)(it->GetRect().y + it->GetRect().height - start.y + SRY_GAP + SRYLABEL_SIZE - VERTICAL_GAP), size.y));
                        }
                    }

                    if (size == wxSize(0, 0)) {
                        int x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP - SRX_GAP;
                        int y = porty;
                        int lastSR = 0;
                        for (const auto& it : pp->GetVirtualStrings()) {
                            if (it->_smartRemote == sr) {
                                break;
                            } else {
                                lastSR = it->_smartRemote;
                                y += VERTICAL_GAP + VERTICAL_SIZE;
                            }
                        }
                        for (int j = 1; j < sr; ++j) {
                            y += SRY_GAP + SRYLABEL_SIZE;
                        }
                        for (int j = lastSR + 1; j < sr; ++j) {
                            y += VERTICAL_GAP + VERTICAL_SIZE;
                        }
                        start = wxPoint(x, y);
                        size = wxSize(2 * SRX_GAP, SRY_GAP + SRYLABEL_SIZE + VERTICAL_SIZE);
                    }

                    auto csr = new SRCMObject(pp, sr, _cud, _caps, start, size, BaseCMObject::STYLE_PIXELS, _scale, _controller->GetVendor() == "HinksPix");
                    _controllers.push_back(csr);
                }
            }
        }
    }

    // The controller's own serial ports always get a row.  An adapter port only gets one
    // once a model is on it or the user adds it, so a cape doesn't show a dozen empty
    // USB rows.
    std::vector<int> serialPorts;
    int const capsSerial = _caps == nullptr ? _cud->GetMaxSerialPort() : _caps->GetMaxSerialPort();
    for (int i = 1; i <= capsSerial; i++) {
        serialPorts.push_back(i);
    }
    for (int i = capsSerial + 1; i <= _cud->GetMaxSerialPort(); i++) {
        bool const used = _cud->HasSerialPort(i) && !_cud->GetControllerSerialPort(i)->GetModels().empty();
        if (used || (_caps != nullptr && _caps->IsExtraSerialPort(i) && _shownExtraSerialPorts.count(i))) {
            serialPorts.push_back(i);
        }
    }
    for (int i : _shownExtraSerialPorts) {
        if (i > _cud->GetMaxSerialPort()) {
            serialPorts.push_back(i);
        }
    }
    for (int port : serialPorts) {
        bool const invalid = _caps != nullptr && !_caps->IsValidSerialPort(port);
        _controllers.push_back(new PortCMObject(PortCMObject::PORTTYPE::SERIAL, port, _cud, _caps, wxPoint(LEFT_RIGHT_MARGIN, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE), BaseCMObject::STYLE_CHANNELS, invalid, _scale));
        auto sp = _cud->GetControllerSerialPort(port);
        if (sp != nullptr) {
            int x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP;
            for (const auto& it : sp->GetModels()) {
                auto cmm = new ModelCMObject(sp, 0, it->GetName(), it->GetName(), _mm, _cud, _caps, wxPoint(x, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE), BaseCMObject::STYLE_CHANNELS, _scale);
                _controllers.push_back(cmm);
                x += HORIZONTAL_SIZE + HORIZONTAL_GAP;
            }
            if (x > maxx)
                maxx = x;
        }
        y += VERTICAL_GAP + VERTICAL_SIZE;
    }
    
    for (int i = 0; i < std::max((_caps == nullptr ? 0 : _caps->GetMaxPWMPort()), _cud->GetMaxPWMPort()); i++) {
        _controllers.push_back(new PortCMObject(PortCMObject::PORTTYPE::PWM, i + 1, _cud, _caps,
                                                wxPoint(LEFT_RIGHT_MARGIN, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE),
                                                BaseCMObject::STYLE_CHANNELS, false, _scale));
        auto sp = _cud->GetControllerPWMPort(i + 1);
        if (sp != nullptr) {
            int x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP;
            for (const auto& it : sp->GetModels()) {
                auto cmm = new ModelCMObject(sp, 0, it->GetName(), it->GetName(), _mm, _cud, _caps, wxPoint(x, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE),
                                             BaseCMObject::STYLE_LABEL, _scale, it->GetLabel());
                cmm->SetString(it->GetString());
                _controllers.push_back(cmm);
                x += HORIZONTAL_SIZE + HORIZONTAL_GAP;
            }
            if (x > maxx)
                maxx = x;
        }
        y += VERTICAL_GAP + VERTICAL_SIZE;
    }
    for (int i = 0; i < std::max((_caps == nullptr ? 0 : _caps->GetMaxVirtualMatrixPort()), _cud->GetMaxVirtualMatrixPort()); i++) {
        _controllers.push_back(new PortCMObject(PortCMObject::PORTTYPE::VIRTUAL_MATRIX, i + 1, _cud, _caps,
                                                wxPoint(LEFT_RIGHT_MARGIN, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE),
                                                BaseCMObject::STYLE_CHANNELS, false, _scale));
        auto sp = _cud->GetControllerVirtualMatrixPort(i + 1);
        if (sp != nullptr) {
            int x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP;
            for (const auto& it : sp->GetModels()) {
                auto cmm = new ModelCMObject(sp, 0, it->GetName(), it->GetName(), _mm, _cud, _caps, wxPoint(x, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE),
                                             BaseCMObject::STYLE_CHANNELS, _scale);
                _controllers.push_back(cmm);
                x += HORIZONTAL_SIZE + HORIZONTAL_GAP;
            }
            if (x > maxx)
                maxx = x;
        }
        y += VERTICAL_GAP + VERTICAL_SIZE;
    }

    for (int i = 0; i < std::max((_caps == nullptr ? 0 : _caps->GetMaxLEDPanelMatrixPort()), _cud->GetMaxLEDPanelMatrixPort()); i++) {
        _controllers.push_back(new PortCMObject(PortCMObject::PORTTYPE::PANEL_MATRIX, i + 1, _cud, _caps,
                                                wxPoint(LEFT_RIGHT_MARGIN, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE),
                                                BaseCMObject::STYLE_CHANNELS, false, _scale));
        auto sp = _cud->GetControllerLEDPanelMatrixPort(i + 1);
        if (sp != nullptr) {
            int x = LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP;
            for (const auto& it : sp->GetModels()) {
                auto cmm = new ModelCMObject(sp, 0, it->GetName(), it->GetName(), _mm, _cud, _caps, wxPoint(x, y), wxSize(HORIZONTAL_SIZE, VERTICAL_SIZE),
                                             BaseCMObject::STYLE_CHANNELS, _scale);
                _controllers.push_back(cmm);
                x += HORIZONTAL_SIZE + HORIZONTAL_GAP;
            }
            if (x > maxx)
                maxx = x;
        }
        y += VERTICAL_GAP + VERTICAL_SIZE;
    }

    y -= VERTICAL_GAP;
    y += TOP_BOTTOM_MARGIN;
    maxx -= HORIZONTAL_GAP;
    maxx += LEFT_RIGHT_MARGIN;

    _controllersx = maxx;
    _controllersy = y;

    int panelx = PanelController->GetSize().x;
    ScrollBar_Controller_H->SetRange(_controllersx);
    ScrollBar_Controller_H->SetPageSize(_controllersx / 10);
    ScrollBar_Controller_H->SetThumbSize(panelx);

    panely = PanelController->GetSize().y;
    ScrollBar_Controller_V->SetRange(_controllersy);
    ScrollBar_Controller_V->SetPageSize(_controllersy / 10);
    ScrollBar_Controller_V->SetThumbSize(panely);

    // scan through all ports if any models are on smart remotes then all must be
    auto last = std::unique(pixelPortsWithSmartRemotes.begin(), pixelPortsWithSmartRemotes.end());
    pixelPortsWithSmartRemotes.erase(last, pixelPortsWithSmartRemotes.end());

    for (auto p : pixelPortsWithSmartRemotes) {
        for (const auto& it : _controllers) {
            auto m = dynamic_cast<ModelCMObject*>(it);
            if (m != nullptr && m->GetModel() != nullptr &&
                m->GetModel()->IsPixelProtocol() &&
                m->GetModel()->GetControllerPort() == p &&
                m->GetModel()->GetSmartRemote() == 0) {
                m->SetInvalid(true);
            }
        }
    }

    PanelController->Refresh();
    PanelModels->Refresh();
}

void ControllerModelDialog::OnPopupCommand(wxCommandEvent& event)
{
    EnsureModelsCurrent();
    

    int id = event.GetId();
    if (id == CONTROLLERModel_PRINT_PREVIEW) {
        PrintPreviewScreen();
    } else if (id == CONTROLLERModel_SAVE_CSV) {
        SaveCSV();
    } else if (id == CONTROLLER_REMOVEALLMODELS) {
        if (wxMessageBox("Remove all the models from this controller? The models stay in the layout.", "Remove All Models", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION | wxCENTER, this) == wxNO) {
            return;
        }
        spdlog::debug("removing all models from controller.");
        for (const auto& it : _controllers) {
            ModelCMObject* m = dynamic_cast<ModelCMObject*>(it);
            if (m != nullptr && m->GetModel() != nullptr) {
                // Removing a model from the controller
                if (_autoLayout) {
                    m->GetModel()->SetModelChain("");
                    if (m->GetModel()->GetControllerName() != "") {
                        m->GetModel()->SetControllerName(NO_CONTROLLER);
                    }
                }
                m->GetModel()->SetControllerPort(0);
            }
        }
        while (!_xLights->DoAllWork()) {
            // dont get into a redraw loop from here
            _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
        }
        ReloadModels();
    } else if (id == CONTROLLER_ADDSERIALPORT) {
        // A row to drop models on for a USB adapter plugged into the controller.  It is not
        // saved: once a model is on the port the row comes from the model.
        wxArrayString names;
        std::vector<int> ports;
        for (int i : _caps->GetExtraSerialPorts()) {
            bool const shown = _shownExtraSerialPorts.count(i) || (_cud->HasSerialPort(i) && !_cud->GetControllerSerialPort(i)->GetModels().empty());
            if (!shown) {
                ports.push_back(i);
                names.push_back(_caps->GetSerialPortLabel(i));
            }
        }
        if (ports.empty()) {
            return;
        }
        wxSingleChoiceDialog dlg(this, "Serial device the adapter appears as on the controller", "Add Serial Adapter Port", names);
        if (dlg.ShowModal() == wxID_OK) {
            _shownExtraSerialPorts.insert(ports[dlg.GetSelection()]);
            ReloadModels();
        }
    } else if (_popup != nullptr) {
        if (_popup->HandlePopup(this, event, id)) {
            while (!_xLights->DoAllWork()) {
                // dont get into a redraw loop from here
                _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
            }
            ReloadModels();
        }
    }
}

wxSize ControllerModelDialog::GetControllersExtent() const
{
    int panX = 0;
    int panY = 0;
    for (const auto& it : _controllers) {
        if ((it->GetRect().GetY() + it->GetRect().GetHeight()) > panY) {
            panY = it->GetRect().GetY() + it->GetRect().GetHeight() + 5;
        }

        if ((it->GetRect().GetX() + it->GetRect().GetWidth()) > panX) {
            panX = it->GetRect().GetX() + it->GetRect().GetWidth() + 5;
        }
    }
    return wxSize(panX, panY);
}

// _printScale is the box size the user picked for printing, independent of
// the on-screen _scale slider; the _controllers/_models geometry is frozen in
// on-screen-_scale units at layout time, so everything gets rescaled by the
// ratio between the two. Floored so a low print-scale combined with a high
// on-screen _scale (e.g. print box size turned way down after the on-screen
// slider was turned way up) can't shrink the ratio enough to round box
// positions/sizes down to nothing and make the preview appear blank.
double ControllerModelDialog::GetPrintRatio() const
{
    double ratio = (_scale != 0) ? (_printScale / _scale) : 1.0;
    return std::max(ratio, 0.08);
}

ControllerModelPrintout* ControllerModelDialog::CreatePrintout()
{
    wxSize extent = GetControllersExtent();
    double ratio = GetPrintRatio();
    wxSize boxSize(std::lround((HORIZONTAL_SIZE + HORIZONTAL_GAP) * ratio), std::lround((VERTICAL_SIZE + VERTICAL_GAP) * ratio));
    wxSize panelSize(std::lround(extent.GetWidth() * ratio), std::lround(extent.GetHeight() * ratio));

    ControllerModelPrintout* printout = new ControllerModelPrintout(this, _title, boxSize, panelSize);
    printout->SetDefaultPageSetup(_printPaperId, _printOrientation);
    return printout;
}

void ControllerModelDialog::FitPrintScaleToPage()
{
    // Approximate one page's usable area using the same arbitrary scale
    // factor ControllerModelPrintout::OnBeginPrinting() applies to the paper
    // size (in mm), so this lines up with what actually prints without
    // needing an active print DC to ask FitThisSizeToPageMargins directly.
    wxPrintData printData;
    printData.SetOrientation(_printOrientation);
    printData.SetPaperId(_printPaperId);
    wxPageSetupDialogData pageSetup(printData);
    pageSetup.SetMarginTopLeft(wxPoint(16, 16));
    pageSetup.SetMarginBottomRight(wxPoint(16, 16));

    wxSize paperSize = pageSetup.GetPaperSize();
    double maxX, maxY;
    // GetPaperSize() always returns the paper's portrait dimensions - swap
    // them for landscape to match ControllerModelPrintout::OnBeginPrinting(),
    // otherwise switching orientation has no visible effect on the fit.
    if (_printOrientation == wxPORTRAIT) {
        maxX = paperSize.GetWidth() * 3.0;
        maxY = paperSize.GetHeight() * 3.0;
    } else {
        maxX = paperSize.GetHeight() * 3.0;
        maxY = paperSize.GetWidth() * 3.0;
    }
    wxPoint tl = pageSetup.GetMarginTopLeft();
    wxPoint br = pageSetup.GetMarginBottomRight();
    maxX -= (tl.x + br.x) * 3.0;
    maxY -= (tl.y + br.y) * 3.0;

    wxSize extent = GetControllersExtent();
    if (extent.GetWidth() <= 0 || extent.GetHeight() <= 0 || maxX <= 0 || maxY <= 0) return;

    double fit = std::min(maxX / (double)extent.GetWidth(), maxY / (double)extent.GetHeight());
    _printScale = std::clamp(_scale * fit, 0.0, 1.0);
}

ControllerModelDialog::PrintPageLayout ControllerModelDialog::GetPrintPageLayout() const
{
    PrintPageLayout layout;

    double ratio = GetPrintRatio();
    wxSize boxSize(std::lround((HORIZONTAL_SIZE + HORIZONTAL_GAP) * ratio), std::lround((VERTICAL_SIZE + VERTICAL_GAP) * ratio));
    wxSize extent = GetControllersExtent();
    wxSize panelSize(std::lround(extent.GetWidth() * ratio), std::lround(extent.GetHeight() * ratio));

    wxPrintData printData;
    printData.SetOrientation(_printOrientation);
    printData.SetPaperId(_printPaperId);
    wxPageSetupDialogData pageSetup(printData);
    wxSize paperSize = pageSetup.GetPaperSize();

    // Mirrors ControllerModelPrintout::OnBeginPrinting() exactly (same
    // arbitrary "paper mm x 3" scale, no margin subtraction - margins only
    // affect the printer DC calibration, not the box/page counts) so the
    // preview's page breaks land exactly where the real print job puts them.
    double maxX, maxY;
    if (_printOrientation == wxPORTRAIT) {
        maxX = paperSize.GetWidth() * 3.0;
        maxY = paperSize.GetHeight() * 3.0;
    } else {
        maxX = paperSize.GetHeight() * 3.0;
        maxY = paperSize.GetWidth() * 3.0;
    }

    if (boxSize.GetX() <= 0 || boxSize.GetY() <= 0 || maxX <= 0 || maxY <= 0) {
        layout.pageSize = panelSize;
        return layout;
    }

    int boxPerPageH = std::max(1, (int)(maxY / boxSize.GetY()));
    int boxPerPageW = std::max(1, (int)(maxX / boxSize.GetX()));
    layout.pageSize = wxSize(boxPerPageW * boxSize.GetX(), boxPerPageH * boxSize.GetY());
    layout.pagesWide = std::max(1, (int)std::ceil((double)panelSize.GetX() / layout.pageSize.GetWidth()));
    layout.pagesHigh = std::max(1, (int)std::ceil((double)panelSize.GetY() / layout.pageSize.GetHeight()));
    return layout;
}

void ControllerModelDialog::PrintScreen()
{
    ControllerModelPrintout* printout = CreatePrintout();
    printout->preparePrint();
    wxPrintDialogData printDialogData(printout->getPrintData());
    wxPrinter printer(&printDialogData);

    if (!printer.Print(this, printout, true)) {
        if (wxPrinter::GetLastError() == wxPRINTER_ERROR) {
            DisplayError(wxString::Format("Problem printing controller layout. %d", wxPrinter::GetLastError()).ToStdString(), this);
        }
    } else {
        printDialogData = printer.GetPrintDialogData();
    }
    delete printout;
}

wxBitmap ControllerModelDialog::RenderFullPreview()
{
    wxSize extent = GetControllersExtent();
    double ratio = GetPrintRatio();
    int w = std::max(20, (int)std::lround(extent.GetWidth() * ratio));
    int h = std::max(20, (int)std::lround(extent.GetHeight() * ratio));
    // RenderPicture() moves everything down by the height of the title
    h += (int)std::lround((TOP_BOTTOM_MARGIN + (VERTICAL_SIZE / 2) + VERTICAL_GAP) * ratio);
    // Start one pixel above/left of the origin: RenderPicture()'s bounds
    // check is strictly-greater-than (it's written for splitting content
    // across print pages, where a shared boundary must only count once), so
    // an object whose scaled position rounds down to exactly 0 - routine at
    // low box sizes - would otherwise be silently dropped instead of drawn.
    wxBitmap bmp = RenderPicture(-1, -1, w + 1, h + 1, wxEmptyString);

    // Overlay page-break lines so the preview shows how content actually
    // splits across pages at the current paper size/orientation/box size,
    // matching ControllerModelPrintout::OnBeginPrinting()'s pagination math.
    PrintPageLayout layout = GetPrintPageLayout();
    if (layout.pageSize.GetWidth() > 0 && layout.pageSize.GetHeight() > 0) {
        wxMemoryDC dc(bmp);
        dc.SetPen(wxPen(*wxRED, 2, wxPENSTYLE_SHORT_DASH));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        int bmpW = bmp.GetWidth();
        int bmpH = bmp.GetHeight();
        // +1 to match RenderPicture()'s (-1,-1) origin offset above.
        for (int py = 0; py <= layout.pagesHigh; ++py) {
            int y = py * layout.pageSize.GetHeight() + 1;
            if (y >= 0 && y <= bmpH) dc.DrawLine(0, y, bmpW, y);
        }
        for (int px = 0; px <= layout.pagesWide; ++px) {
            int x = px * layout.pageSize.GetWidth() + 1;
            if (x >= 0 && x <= bmpW) dc.DrawLine(x, 0, x, bmpH);
        }
        dc.SelectObject(wxNullBitmap);
    }

    return bmp;
}

void ControllerModelDialog::PrintPreviewScreen()
{
    // ControllerModelDialog itself is always opened with ShowModal()
    // (ControllerListPanel.cpp), so a plain non-modal Show() here left this
    // preview dialog visible but unable to receive clicks on macOS -- input
    // routing during an app-modal loop only reaches the modal dialog's own
    // modal chain, not an unrelated sibling top-level window. ShowModal() (and
    // stack allocation, matching LayoutPrintPreviewDialog) fixes the input
    // routing and the previous heap-allocated dlg leak in one move.
    ControllerModelPrintPreviewDialog dlg(this, this, "Print - " + _title);
    dlg.ShowModal();
}

namespace
{
    struct PaperSizeOption {
        const char* name;
        wxPaperSize id;
    };
    const PaperSizeOption PRINT_PAPER_SIZE_OPTIONS[] = {
        { "Letter", wxPAPER_LETTER },
        { "Legal", wxPAPER_LEGAL },
        { "Tabloid", wxPAPER_TABLOID },
        { "A4", wxPAPER_A4 },
        { "A3", wxPAPER_A3 },
    };
    const size_t PRINT_PAPER_SIZE_OPTION_COUNT = sizeof(PRINT_PAPER_SIZE_OPTIONS) / sizeof(PRINT_PAPER_SIZE_OPTIONS[0]);
}

ControllerModelPrintPreviewDialog::ControllerModelPrintPreviewDialog(ControllerModelDialog* owner, wxWindow* parent, const wxString& title) :
    wxDialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _owner(owner)
{
    wxBoxSizer* topSizer = new wxBoxSizer(wxVERTICAL);

    wxBoxSizer* toolbar = new wxBoxSizer(wxHORIZONTAL);
    toolbar->Add(new wxStaticText(this, wxID_ANY, "Size on page"), 0, wxALIGN_CENTER_VERTICAL | wxALL, FromDIP(6));
    // Print scale range is 0-1 with 0.1 precision; wxSlider is integer-only,
    // so the internal range is scaled up by 10 (0-10) and converted below.
    _boxSizeSlider = new wxSlider(this, wxID_ANY, std::lround(std::clamp(_owner->GetPrintScale(), 0.0, 1.0) * 10), 0, 10,
                                   wxDefaultPosition, FromDIP(wxSize(150, -1)));
    _boxSizeSlider->SetToolTip("How big the ports and models are printed");
    toolbar->Add(_boxSizeSlider, 0, wxALIGN_CENTER_VERTICAL | wxALL, FromDIP(6));
    wxButton* fitButton = new wxButton(this, wxID_ANY, "Fit to Page");
    toolbar->Add(fitButton, 0, wxALIGN_CENTER_VERTICAL | wxALL, FromDIP(6));

    toolbar->Add(new wxStaticText(this, wxID_ANY, "Paper"), 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxTOP | wxBOTTOM, FromDIP(6));
    _paperChoice = new wxChoice(this, wxID_ANY);
    int paperSel = 0;
    for (size_t i = 0; i < PRINT_PAPER_SIZE_OPTION_COUNT; ++i) {
        _paperChoice->Append(PRINT_PAPER_SIZE_OPTIONS[i].name);
        if (PRINT_PAPER_SIZE_OPTIONS[i].id == _owner->GetPrintPaperId()) {
            paperSel = (int)i;
        }
    }
    _paperChoice->SetSelection(paperSel);
    toolbar->Add(_paperChoice, 0, wxALIGN_CENTER_VERTICAL | wxALL, FromDIP(6));

    _orientationChoice = new wxChoice(this, wxID_ANY);
    _orientationChoice->Append("Portrait");
    _orientationChoice->Append("Landscape");
    _orientationChoice->SetSelection(_owner->GetPrintOrientation() == wxLANDSCAPE ? 1 : 0);
    toolbar->Add(_orientationChoice, 0, wxALIGN_CENTER_VERTICAL | wxALL, FromDIP(6));
    topSizer->Add(toolbar, 0, wxEXPAND);

    _canvas = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SUNKEN);
    _canvas->SetBackgroundColour(LightOrMediumGrey());
    _bitmapCtrl = new wxStaticBitmap(_canvas, wxID_ANY, wxBitmap());
    wxBoxSizer* canvasSizer = new wxBoxSizer(wxVERTICAL);
    canvasSizer->Add(_bitmapCtrl, 0, wxALL, FromDIP(10));
    _canvas->SetSizer(canvasSizer);
    _canvas->SetScrollRate(20, 20);
    _canvas->SetMinSize(FromDIP(wxSize(400, 200)));
    topSizer->Add(_canvas, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(6));

    wxButton* printButton = new wxButton(this, wxID_ANY, "Print...");
    wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer();
    buttons->SetAffirmativeButton(printButton);
    buttons->SetCancelButton(new wxButton(this, wxID_CANCEL, "Close"));
    buttons->Realize();
    printButton->SetDefault();
    topSizer->Add(buttons, 0, wxEXPAND | wxALL, FromDIP(6));

    SetSizerAndFit(topSizer);
    wxSize initial = FromDIP(wxSize(900, 760));
    initial.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(initial);
    CentreOnParent();

    // wxEVT_SLIDER (rather than wxEVT_SCROLL_CHANGED) so dragging updates the
    // preview live - cheap here since this just repaints a bitmap in place,
    // not recreate a whole window like the old wxPrintPreview-based version.
    _boxSizeSlider->Bind(wxEVT_SLIDER, &ControllerModelPrintPreviewDialog::OnBoxSizeChanged, this);
    fitButton->Bind(wxEVT_BUTTON, &ControllerModelPrintPreviewDialog::OnFitToPage, this);
    _paperChoice->Bind(wxEVT_CHOICE, &ControllerModelPrintPreviewDialog::OnPageSetupChanged, this);
    _orientationChoice->Bind(wxEVT_CHOICE, &ControllerModelPrintPreviewDialog::OnPageSetupChanged, this);
    printButton->Bind(wxEVT_BUTTON, &ControllerModelPrintPreviewDialog::OnPrint, this);

    RefreshPreview();
}

void ControllerModelPrintPreviewDialog::RefreshPreview()
{
    wxBitmap bmp = _owner->RenderFullPreview();
    _bitmapCtrl->SetBitmap(bmp);
    _canvas->SetVirtualSize(bmp.GetSize());
    _canvas->FitInside();
    _canvas->Layout();
    _canvas->Refresh();
}

void ControllerModelPrintPreviewDialog::OnBoxSizeChanged(wxCommandEvent& event)
{
    _owner->SetPrintScale(_boxSizeSlider->GetValue() / 10.0);
    RefreshPreview();
}

void ControllerModelPrintPreviewDialog::OnFitToPage(wxCommandEvent& event)
{
    _owner->FitPrintScaleToPage();
    _boxSizeSlider->SetValue(std::lround(std::clamp(_owner->GetPrintScale(), 0.0, 1.0) * 10));
    RefreshPreview();
}

void ControllerModelPrintPreviewDialog::OnPageSetupChanged(wxCommandEvent& event)
{
    int sel = _paperChoice->GetSelection();
    if (sel >= 0 && (size_t)sel < PRINT_PAPER_SIZE_OPTION_COUNT) {
        _owner->SetPrintPaperId(PRINT_PAPER_SIZE_OPTIONS[sel].id);
    }
    _owner->SetPrintOrientation(_orientationChoice->GetSelection() == 1 ? wxLANDSCAPE : wxPORTRAIT);

    // Re-fit so the box size reflects the newly selected paper/orientation
    // immediately, rather than leaving the preview unchanged (the render
    // itself has no page-boundary concept, so this is the only way the
    // choice visibly does anything until the user clicks Print).
    _owner->FitPrintScaleToPage();
    _boxSizeSlider->SetValue(std::lround(std::clamp(_owner->GetPrintScale(), 0.0, 1.0) * 10));
    RefreshPreview();
}

void ControllerModelPrintPreviewDialog::OnPrint(wxCommandEvent& event)
{
    _owner->PrintScreen();
}

wxBitmap ControllerModelDialog::RenderPicture(int startY, int startX, int width, int height, wxString const& pageName)
{
    ::SetColours(true);

    // startY/startX/endY/endX (and _box_size/_panel_size, upstream in
    // CreatePrintout()/RenderFullPreview()) are in print-scale units; the
    // controller objects' own rects are in on-screen-_scale units, so scale
    // them the same way before comparing or drawing.
    double ratio = GetPrintRatio();

    wxBitmap bitmap;

    float maxx = width * 1.1;
    float maxy = height * 1.1;

    bitmap.Create(maxx, maxy);

    wxMemoryDC dc;
    dc.SelectObject(bitmap);

    dc.SetTextForeground(__textForeground);

    dc.SetPen(*wxWHITE_PEN);
    dc.SetBrush(*wxWHITE_BRUSH);

    dc.DrawRectangle(wxPoint(0, 0), bitmap.GetSize());

    dc.SetDeviceOrigin(0, 0);

    // TOP_BOTTOM_MARGIN/LEFT_RIGHT_MARGIN/VERTICAL_SIZE/getFontSize() are all
    // sized off the on-screen _scale, not the print ratio - left unscaled,
    // this header eats a fixed amount of space regardless of box size, so at
    // low ratios it can consume the entire (correctly small) bitmap height
    // and push every box off the bottom edge, making the preview look blank.
    int leftMargin = std::max(1, (int)std::lround(LEFT_RIGHT_MARGIN * ratio));
    int rowPos = std::max(1, (int)std::lround(TOP_BOTTOM_MARGIN * ratio));
    wxFont font = wxFont(wxSize(0, std::max(4, (int)std::lround(getFontSize() * ratio))), wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL, false, _T("Arial"), wxFONTENCODING_DEFAULT);
    dc.SetFont(font);

    dc.DrawText(wxString::Format("%s %s", _title, pageName), leftMargin, rowPos);
    rowPos += std::max(1, (int)std::lround(((VERTICAL_SIZE / 2) + VERTICAL_GAP) * ratio));

    int endY = startY + height;
    int endX = startX + width;

    // draw ports and smart receivers first
    for (const auto& it : _controllers) {
        if (it->GetType() != "MODEL") {
            wxRect r = it->GetRect();
            int ry = std::lround(r.GetY() * ratio);
            int rx = std::lround(r.GetX() * ratio);
            if (ry > startY && ry < endY && rx > startX && rx < endX) {
                it->Draw(dc, 0, wxPoint(0, 0), wxPoint(0, 0), wxSize(-startX, rowPos - startY), ratio, true, true, nullptr, "");
            }
        }
    }

    for (const auto& it : _controllers) {
        if (it->GetType() == "MODEL") {
            wxRect r = it->GetRect();
            int ry = std::lround(r.GetY() * ratio);
            int rx = std::lround(r.GetX() * ratio);
            if (ry > startY && ry < endY && rx > startX && rx < endX) {
                it->Draw(dc, 0, wxPoint(0, 0), wxPoint(0, 0), wxSize(-startX, rowPos - startY), ratio, true, true, nullptr, "");
            }
        }
    }

    ::SetColours(false);

    return bitmap;
}

void ControllerModelDialog::SaveCSV() {
    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets after new file is written

    wxString cleanName = _controller->GetShortDescription();
    cleanName.Replace(".", "_");
    cleanName += ".xlsx";
    wxString const filename = wxFileSelector(_("Save Controller Spreadsheet"), wxEmptyString, cleanName, wxEmptyString, "Export files (*.xlsx)|*.xlsx", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);

    if (filename.IsEmpty()) {
        return;
    }
   
    lxw_workbook* workbook = workbook_new(filename.c_str());
    lxw_worksheet* worksheet = workbook_add_worksheet(workbook, NULL);

    lxw_format* header_format = workbook_add_format(workbook);
    format_set_align(header_format, LXW_ALIGN_CENTER);
    format_set_align(header_format, LXW_ALIGN_VERTICAL_CENTER);
    format_set_bold(header_format);
    format_set_bg_color(header_format, LXW_COLOR_YELLOW);
    format_set_border(header_format, LXW_BORDER_THIN);

    lxw_format* first_format = workbook_add_format(workbook);
    format_set_border(first_format, LXW_BORDER_MEDIUM);
    format_set_bold(first_format);

    lxw_format* format = workbook_add_format(workbook);
    format_set_border(format, LXW_BORDER_THIN);

    lxw_format* sr1_format = workbook_add_format(workbook);
    format_set_bg_color(sr1_format, 0x99FF99);
    format_set_border(sr1_format, LXW_BORDER_THIN);

    lxw_format* sr2_format = workbook_add_format(workbook);
    format_set_bg_color(sr2_format, 0xB896FF);
    format_set_border(sr2_format, LXW_BORDER_THIN);

    lxw_format* sr3_format = workbook_add_format(workbook);
    format_set_bg_color(sr3_format, 0xFFC996);
    format_set_border(sr3_format, LXW_BORDER_THIN);

    lxw_format* sr4_format = workbook_add_format(workbook);
    format_set_bg_color(sr4_format, 0x80FFFF);
    format_set_border(sr4_format, LXW_BORDER_THIN);

    lxw_format* sr5_format = workbook_add_format(workbook);
    format_set_bg_color(sr5_format, 0xFF85FF);
    format_set_border(sr5_format, LXW_BORDER_THIN);

    lxw_format* sr6_format = workbook_add_format(workbook);
    format_set_bg_color(sr6_format, 0xFFFF85);
    format_set_border(sr6_format, LXW_BORDER_THIN);

    int row{ 0 };
    std::map<int, double> _col_widths;
    int columSize{ 0 };

    std::vector<std::vector<std::string>> const lines = _cud->ExportAsCSV(ExportSettings::GetSettings(this), _controller->GetDefaultBrightnessUnderFullControl(), columSize);

    worksheet_merge_range(worksheet, row, 0, row, columSize, _controller->GetShortDescription().c_str(), header_format);
    ++row;
    auto lformat = first_format;

    for (auto const& line : lines) {
        for (int i = 1; i <= columSize; ++i) {
            worksheet_write_blank(worksheet, row, i, lformat);
        }
        int col{ 0 };
        for (auto const& column : line) {
            if (column.empty()) {
                continue;
            }
            if (column.find("Remote A") != std::string::npos || 
                column.find("Remote G") != std::string::npos ||
                column.find("Remote M") != std::string::npos) {
                lformat = sr1_format;
            }
            if (column.find("Remote B") != std::string::npos ||
                column.find("Remote H") != std::string::npos ||
                column.find("Remote N") != std::string::npos) {
                lformat = sr2_format;
            }
            if (column.find("Remote C") != std::string::npos ||
                column.find("Remote I") != std::string::npos ||
                column.find("Remote O") != std::string::npos) {
                lformat = sr3_format;
            }
            if (column.find("Remote D") != std::string::npos ||
                column.find("Remote J") != std::string::npos ||
                column.find("Remote P") != std::string::npos) {
                lformat = sr4_format;
            }
            if (column.find("Remote E") != std::string::npos ||
                column.find("Remote K") != std::string::npos ) {
                lformat = sr5_format;
            }
            if (column.find("Remote F") != std::string::npos ||
                column.find("Remote L") != std::string::npos) {
                lformat = sr6_format;
            }
            worksheet_write_string(worksheet, row, col, column.c_str(), lformat);
            double const width = column.size() + 1.3; // estimate column width
            if (_col_widths[col] < width) {
                _col_widths[col] = width;
                worksheet_set_column(worksheet, col, col, width, NULL);
            }
            ++col;
        }
        ++row;
        lformat = format;
    }
    
    lxw_error const error = workbook_close(workbook);
    if (error) {
        DisplayError(wxString::Format("Unable to create Spreadsheet, Error %d = %s\n", error, lxw_strerror(error)).ToStdString());
        return;
    }
}

// Ensure DMX channels increase as you move left to right
void ControllerModelDialog::FixDMXChannels()
{
    bool changed = false;
    for (int i = 0; i < _cud->GetMaxSerialPort(); i++) {
        if (!_cud->HasSerialPort(i + 1)) {
            continue;
        }
        int next = -1;
        auto p = _cud->GetControllerSerialPort(i + 1);
        for (const auto& it : p->GetModels()) {
            if (next == -1) {
                next = it->GetModel()->GetControllerDMXChannel();
                if (next == 0)
                    next = 1;
                next += it->GetModel()->GetSerialChannelSpan(next);
            } else {
                if (it->GetModel()->GetControllerDMXChannel() < next) {
                    changed = true;
                    it->GetModel()->SetControllerDMXChannel(next);
                }
                next = it->GetModel()->GetControllerDMXChannel() + it->GetModel()->GetSerialChannelSpan(it->GetModel()->GetControllerDMXChannel());
            }
        }
    }

    while (!_xLights->DoAllWork()) {
        // dont get into a redraw loop from here
        _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
    }

    // if we changed anything, or the work above changed the models, we need to scan it one more time
    if (changed || !_cud->IsCurrent()) {
        _cud->Rescan(true);
    }
}

PortCMObject* ControllerModelDialog::GetPortContainingModel(Model* m)
{
    PortCMObject* lastPort = nullptr;
    for (const auto& it : _controllers) {
        auto mm = dynamic_cast<ModelCMObject*>(it);
        if (mm != nullptr && mm->GetModel() == m) {
            return lastPort;
        } else {
            auto p = dynamic_cast<PortCMObject*>(it);
            if (p != nullptr)
                lastPort = p;
        }
    }
    return nullptr;
}

ModelCMObject* ControllerModelDialog::GetModelsCMObject(Model* m)
{
    for (const auto& it : _controllers) {
        auto mm = dynamic_cast<ModelCMObject*>(it);
        if (mm != nullptr && mm->GetModel() == m) {
            return mm;
        }
    }
    return nullptr;
}

void ControllerModelDialog::DropModelFromModelsPaneOnModel(ModelCMObject* dropped, Model* on, bool rhs)
{
    if (dropped == nullptr)
        return;

    auto m = dropped->GetModel();
    if (m == nullptr)
        return;

    auto port = GetPortContainingModel(on);
    wxASSERT(port != nullptr);
    if (port == nullptr)
        return;

    m->SetControllerPort(port->GetPort());
    if (port->GetPortType() == PortCMObject::PORTTYPE::PIXEL) {
        if (port->GetModelCount() == 0) {
            if (_caps != nullptr && !_caps->IsValidPixelProtocol(m->GetControllerProtocol()) && _caps->GetPixelProtocols().size() > 0)
                m->SetControllerProtocol(_caps->GetPixelProtocols().front());
            if (!m->IsPixelProtocol())
                m->SetControllerProtocol("ws2811");
        } else {
            m->SetControllerProtocol(on->GetControllerProtocol());
        }
        if (_caps != nullptr) {
            if (!_caps->SupportsSmartRemotes()) {
                m->SetSmartRemote(0);
            } else {
                if (port->GetUDPort()->AtLeastOneModelIsUsingSmartRemote()) {
                    m->SetSmartRemote(1);
                }
            }
        }
    } else if (port->GetPortType() == PortCMObject::PORTTYPE::VIRTUAL_MATRIX) {
        m->SetControllerProtocol("Virtual Matrix");
        m->SetSmartRemote(0);
    } else if (port->GetPortType() == PortCMObject::PORTTYPE::PANEL_MATRIX) {
        // keep whichever panel driver family the model already named
        if (!::IsLEDPanelMatrixProtocol(m->GetControllerProtocol())) {
            m->SetControllerProtocol(PROTOCOL_LED_PANEL_MATRIX);
        }
        m->SetSmartRemote(0);
    } else if (port->GetPortType() == PortCMObject::PORTTYPE::PWM) {
        m->SetControllerProtocol("PWM");
        m->SetSmartRemote(0);
    } else {
        if (port->GetModelCount() == 0) {
            if (_caps != nullptr && !_caps->IsValidSerialProtocol(m->GetControllerProtocol()) && _caps->GetSerialProtocols().size() > 0)
                m->SetControllerProtocol(_caps->GetSerialProtocols().front());
            if (!m->IsSerialProtocol())
                m->SetControllerProtocol("dmx");
            if (m->GetControllerDMXChannel() == 0)
                m->SetControllerDMXChannel(1);
        } else {
            m->SetControllerProtocol(on->GetControllerProtocol());
        }
    }

    if (_autoLayout) {
        m->SetControllerName(_controller->GetName());
    }

    // dropped on a model
    if (_autoLayout && on != nullptr) {
        m->SetSmartRemote(on->GetSmartRemote());
        if (!rhs) {
            if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                m->SetModelChain("");
                on->SetModelChain("");
                Model* last = port->GetUDPort()->GetModelBefore(on);
                int nextch = on->GetControllerDMXChannel() - m->GetChanCount();
                if (nextch < 1)
                    nextch = 1;
                if (last != nullptr) {
                    if (last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel()) > (size_t)nextch) {
                        nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                    }
                }
                if (m->GetControllerDMXChannel() < nextch)
                    m->SetControllerDMXChannel(nextch);
                Model* next = on;
                last = m;
                while (next != nullptr) {
                    nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                    if (next->GetControllerDMXChannel() < nextch)
                        next->SetControllerDMXChannel(nextch);
                    last = next;
                    next = port->GetUDPort()->GetModelAfter(last);
                }
            } else {
                m->SetModelChain(on->GetModelChain());
                on->SetModelChain(">" + m->GetName());
            }
        } else {
            Model* next = port->GetUDPort()->GetModelAfter(on);
            if (next != nullptr) {
                next->SetModelChain(">" + m->GetName());
            }
            m->SetModelChain(">" + on->GetName());

            if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                m->SetModelChain("");
                on->SetModelChain("");
                if (next != nullptr)
                    next->SetModelChain("");
                int nextch = on->GetControllerDMXChannel() + on->GetSerialChannelSpan(on->GetControllerDMXChannel());
                m->SetControllerDMXChannel(nextch);
                Model* last = m;
                while (next != nullptr) {
                    nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                    if (next->GetControllerDMXChannel() < nextch)
                        next->SetControllerDMXChannel(nextch);
                    last = next;
                    next = port->GetUDPort()->GetModelAfter(last);
                }
            }
        }
    }

    _lastDropped = dropped->GetModel();
}

void ControllerModelDialog::DropFromModels(const wxPoint& location, const std::string& name, wxPanel* target)
{
    EnsureModelsCurrent();
    

    auto m = _mm->GetModel(name);
    if (m == nullptr) {
        spdlog::debug("Model '{}' was dropped from models but it could not be found.", (const char*)name.c_str());
        _lastDropped = nullptr;
        ClearOver(PanelController, _controllers);
        return;
    }

    spdlog::debug("Model '{}' dropped from models pane.", (const char*)name.c_str());

    // model dragged from models
    if (target == PanelModels) {
        // do nothing
        spdlog::debug("   onto the models pane ... nothing to do.");
    } else {
        spdlog::debug("    onto the controller pane.");

        auto port = GetControllerPortAtLocation(location);
        auto sr = GetControllerSRAtLocation();
        if (port != nullptr) {
            spdlog::debug("    onto port {}.", port->GetPort());
            m->SetControllerPort(port->GetPort());
            if (port->GetPortType() == PortCMObject::PORTTYPE::PIXEL) {
                if (port->GetModelCount() == 0) {
                    if (_caps != nullptr && !_caps->IsValidPixelProtocol(m->GetControllerProtocol()) && _caps->GetPixelProtocols().size() > 0) {
                        // try to find a compatible protocol
                        auto np = ChooseBestControllerPixel(_caps->GetPixelProtocols(), m->GetControllerProtocol());
                        if (np != "") {
                            m->SetControllerProtocol(np);
                        } else {
                            m->SetControllerProtocol(_caps->GetPixelProtocols().front());
                        }
                    }
                    if (!m->IsPixelProtocol())
                        m->SetControllerProtocol("ws2811");
                } else {
                    m->SetControllerProtocol(port->GetFirstModel()->GetControllerProtocol());
                }
                if (sr != nullptr) {
                    m->SetSmartRemote(sr->GetSmartRemote());
                } else {
                    if (_caps != nullptr) {
                        if (!_caps->SupportsSmartRemotes()) {
                            m->SetSmartRemote(0);
                        } else {
                            if (port->GetUDPort()->AtLeastOneModelIsUsingSmartRemote()) {
                                m->SetSmartRemote(1);
                            }
                        }
                    }
                }
            } else if (port->GetPortType() == PortCMObject::PORTTYPE::VIRTUAL_MATRIX) {
                m->SetControllerProtocol("Virtual Matrix");
                m->SetSmartRemote(0);
            } else if (port->GetPortType() == PortCMObject::PORTTYPE::PANEL_MATRIX) {
                // keep whichever panel driver family the model already named
                if (!::IsLEDPanelMatrixProtocol(m->GetControllerProtocol())) {
                    m->SetControllerProtocol(PROTOCOL_LED_PANEL_MATRIX);
                }
                m->SetSmartRemote(0);
            } else if (port->GetPortType() == PortCMObject::PORTTYPE::PWM) {
                m->SetControllerProtocol("PWM");
                m->SetSmartRemote(0);
            } else {
                if (port->GetModelCount() == 0) {
                    if (_caps != nullptr && !_caps->IsValidSerialProtocol(m->GetControllerProtocol()) && _caps->GetSerialProtocols().size() > 0) {
                        // try to find a compatible protocol
                        auto np = ChooseBestControllerSerial(_caps->GetSerialProtocols(), m->GetControllerProtocol());
                        if (np != "") {
                            m->SetControllerProtocol(np);
                        } else {
                            m->SetControllerProtocol(_caps->GetSerialProtocols().front());
                        }
                    }
                    if (!m->IsSerialProtocol())
                        m->SetControllerProtocol("dmx");
                    if (m->GetControllerDMXChannel() == 0)
                        m->SetControllerDMXChannel(1);
                } else {
                    m->SetControllerProtocol(port->GetFirstModel()->GetControllerProtocol());
                }
            }

            if (_autoLayout) {
                m->SetControllerName(_controller->GetName());
            }

            auto ob = GetControllerToDropOn();
            ModelCMObject* mob = dynamic_cast<ModelCMObject*>(ob);
            BaseCMObject::HITLOCATION hit = BaseCMObject::HITLOCATION::NONE;
            if (ob != nullptr)
                hit = ob->HitTest(location);

            if (mob == nullptr || !mob->IsMain()) {
                if (sr != nullptr) {
                    // dropped on a sr
                    spdlog::debug("    Processing it as a drop onto the SR ... so setting it to end.");

                    if (_autoLayout) {
                        UDControllerPortModel* lastModel = nullptr;
                        for (const auto& it : port->GetUDPort()->GetModels()) {
                            if (it->GetSmartRemote() == sr->GetSmartRemote()) {
                                lastModel = it;
                            }
                        }
                        if (lastModel != nullptr) {
                            m->SetModelChain(">" + lastModel->GetName());
                        }
                    }
                } else {
                    spdlog::debug("    Processing it as a drop onto the port ... so setting it to end.");

                    // dropped on a port .. or not on the first string of a model
                    // If no model already there put it at the beginning ... else chain it to end
                    if (_autoLayout) {
                        auto fmud = port->GetUDPort()->GetLastModel();
                        if (fmud != nullptr && fmud->IsFirstModelString()) {
                            Model* lm = fmud->GetModel();
                            if (lm != nullptr) {
                                if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                                    m->SetModelChain("");
                                    int nextch = lm->GetControllerDMXChannel() + lm->GetSerialChannelSpan(lm->GetControllerDMXChannel());
                                    if (m->GetControllerDMXChannel() < nextch)
                                        m->SetControllerDMXChannel(nextch);
                                } else {
                                    m->SetModelChain(">" + lm->GetName());
                                    if (port->GetUDPort()->IsSmartRemotePort()) {
                                        m->SetSmartRemote(port->GetSmartRemoteCount());
                                    }
                                }
                            }
                        } else {
                            m->SetModelChain("");
                            if (m->GetControllerDMXChannel() == 0)
                                m->SetControllerDMXChannel(1);
                        }
                    }
                }
            } else {
                Model* droppedOn = _mm->GetModel(mob->GetName());
                spdlog::debug("    Dropped onto model {}.", (const char*)droppedOn->GetName().c_str());

                // dropped on a model
                if (_autoLayout) {
                    m->SetSmartRemote(droppedOn->GetSmartRemote());
                    if (hit == BaseCMObject::HITLOCATION::LEFT) {
                        spdlog::debug("    On the left hand side.");
                        spdlog::debug("    Left of {} which comes after {}.", (const char*)droppedOn->GetName().c_str(), (const char*)droppedOn->GetModelChain().c_str());
                        if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                            m->SetModelChain("");
                            droppedOn->SetModelChain("");
                            Model* last = port->GetUDPort()->GetModelBefore(droppedOn);
                            int nextch = droppedOn->GetControllerDMXChannel() - m->GetChanCount();
                            if (nextch < 1)
                                nextch = 1;
                            if (last != nullptr) {
                                if (last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel()) > (size_t)nextch) {
                                    nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                                }
                            }
                            if (m->GetControllerDMXChannel() < nextch)
                                m->SetControllerDMXChannel(nextch);
                            Model* next = droppedOn;
                            last = m;
                            while (next != nullptr) {
                                nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                                if (next->GetControllerDMXChannel() < nextch)
                                    next->SetControllerDMXChannel(nextch);
                                last = next;
                                next = port->GetUDPort()->GetModelAfter(last);
                            }
                        } else {
                            m->SetModelChain(droppedOn->GetModelChain());
                            droppedOn->SetModelChain(">" + m->GetName());
                        }
                    } else {
                        spdlog::debug("    On the right hand side.");
                        Model* next = port->GetUDPort()->GetModelAfter(droppedOn);
                        if (next != nullptr) {
                            spdlog::debug("    Right of {} which comes before {}.", (const char*)droppedOn->GetName().c_str(), (const char*)next->GetName().c_str());
                            next->SetModelChain(">" + m->GetName());
                        } else {
                            spdlog::debug("    Right of {}.", (const char*)droppedOn->GetName().c_str());
                        }
                        m->SetModelChain(">" + droppedOn->GetName());

                        if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                            m->SetModelChain("");
                            droppedOn->SetModelChain("");
                            if (next != nullptr)
                                next->SetModelChain("");
                            int nextch = droppedOn->GetControllerDMXChannel() + droppedOn->GetSerialChannelSpan(droppedOn->GetControllerDMXChannel());
                            m->SetControllerDMXChannel(nextch);
                            Model* last = m;
                            while (next != nullptr) {
                                nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                                if (next->GetControllerDMXChannel() < nextch)
                                    next->SetControllerDMXChannel(nextch);
                                last = next;
                                next = port->GetUDPort()->GetModelAfter(last);
                            }
                        }
                    }
                }
            }
            _lastDropped = m;
        } else {
            spdlog::debug("    but not onto a port ... so nothing to do.");
            _lastDropped = nullptr;
        }

        ClearOver(PanelController, _controllers);

        while (!_xLights->DoAllWork()) {
            // dont get into a redraw loop from here
            _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
        }
        ReloadModels();
    }
}

bool CloseTo(const wxPoint& p1, const wxPoint& p2)
{
    return (std::abs(p1.x - p2.x) < 3) && (std::abs(p1.y - p2.y) < 3);
}

void ControllerModelDialog::DropFromController(const wxPoint& location, const std::string& name, wxPanel* target)
{
    EnsureModelsCurrent();


    if (StartsWith(name, "PORT:")) {
        // this is a port label being dropped - move every model on it

        auto dr = dynamic_cast<PortCMObject*>(GetDragging());
        if (dr == nullptr) {
            _lastDropped = nullptr;
            return;
        }

        if (target == PanelModels) {
            // dropped on the models pool - remove every model on the port from the controller
            UDControllerPort* from = dr->GetUDPort();
            if (from != nullptr) {
                for (const auto& it : from->GetModels()) {
                    it->GetModel()->SetModelChain("");
                    if (it->GetModel()->GetControllerName() != "") {
                        it->GetModel()->SetControllerName(NO_CONTROLLER);
                    }
                    it->GetModel()->SetControllerPort(0);
                }

                while (!_xLights->DoAllWork()) {
                    // dont get into a redraw loop from here
                    _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
                }
                ReloadModels();
            }
            _lastDropped = nullptr;
        } else {
            auto port = GetControllerPortAtLocation(location);
            if (port != nullptr && port->GetPortType() == dr->GetPortType() && port->GetPort() != dr->GetPort()) {
                spdlog::debug("Port {} dropped onto port {} - moving all its models.", dr->GetPort(), port->GetPort());

                UDControllerPort* from = dr->GetUDPort();
                UDControllerPort* to = port->GetUDPort();
                if (from != nullptr && to != nullptr) {
                    auto last = to->GetLastModel();
                    bool first = true;
                    for (const auto& it : from->GetModels()) {
                        if (first) {
                            it->GetModel()->SetModelChain("");
                            first = false;
                            if (last != nullptr) {
                                it->GetModel()->SetModelChain(last->GetName());
                            }
                        }
                        it->GetModel()->SetControllerPort(to->GetPort());
                    }
                }
            }

            if (port != nullptr)
                port->SetOver(BaseCMObject::HITLOCATION::NONE);

            while (!_xLights->DoAllWork()) {
                // dont get into a redraw loop from here
                _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
            }
            ReloadModels();
        }

        _dragStartLocation = wxPoint(-99999, -99999);

        ClearOver(PanelController, _controllers);

        return;
    }

    if (StartsWith(name, "SR:")) {
        // this is a SR being dropped

        if (target == PanelModels) {
            // we dont do anything
            _lastDropped = nullptr;
        } else {
            // dragging a SR somewhere

            auto port = GetControllerPortAtLocation(location);
            auto sr = GetControllerSRAtLocation();
            auto dr = dynamic_cast<SRCMObject*>(GetDragging());
            if (dr == nullptr) {
                _lastDropped = nullptr;
                return;
            }
            int basePortFrom = dr->GetBasePort();
            int srFrom = dr->GetSmartRemote();
            int basePortTo = -1;
            int srTo = -1;

            if (sr != nullptr && !sr->IsSameRemote(GetDragging())) {
                // dropped on another SR

                // move all these models to these ports and remotes
                basePortTo = sr->GetBasePort();
                srTo = sr->GetSmartRemote();

            } else if (port != nullptr && port->GetBasePort() != dr->GetBasePort()) {
                // dropped on a port
                basePortTo = port->GetBasePort();

                // if port has no SR with this name or it is empty then just put all these models on these ports
                if (port->GetModelCount(srFrom) == 0) {
                    srTo = dr->GetSmartRemote();
                }
                // else add this remote after the last remote on this port
                else {
                    if (_caps != nullptr && port->GetSmartRemoteCount() + 1 <= _caps->GetSmartRemoteCount()) {
                        srTo = port->GetSmartRemoteCount() + 1;
                    }
                }
            }

            if (basePortTo != -1 && srTo != -1) {
                // move the models
                for (uint8_t i = 0; i < 4; ++i) {
                    dr->SetAllModelsToReceiver(basePortFrom + i, basePortTo + i, srFrom, srTo);
                }
            }

            if (sr != nullptr)
                sr->SetOver(BaseCMObject::HITLOCATION::NONE);
            if (port != nullptr)
                port->SetOver(BaseCMObject::HITLOCATION::NONE);

            while (!_xLights->DoAllWork()) {
                // dont get into a redraw loop from here
                _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
            }
            ReloadModels();
        }

        _dragStartLocation = wxPoint(-99999, -99999);

        ClearOver(PanelController, _controllers);

        return;
    }

    spdlog::debug("Model {} dropped from controllers pane.", (const char*)name.c_str());

    // model dragged from controllers
    auto m = _mm->GetModel(name);
    if (m == nullptr) {
        _lastDropped = nullptr;
        _dragStartLocation = wxPoint(-99999, -99999);

        ClearOver(PanelController, _controllers);

        return;
    }

    if (target == PanelModels) {
        spdlog::debug("   onto the models pane ... so remove the model from the controller.");
        // Removing a model from the controller
        if (_autoLayout) {
            // get the model after this model
            Model* nextFrom = _cud->GetModelAfter(m);
            if (nextFrom != nullptr) {
                nextFrom->SetModelChain(m->GetModelChain());
            }

            if (m->GetControllerName() != "") {
                m->SetControllerName(NO_CONTROLLER);
            }
            m->SetModelChain("");
        }
        m->SetControllerPort(0);
        _lastDropped = nullptr;
    } else {
        // we only do something if the model was actually moved
        if (!CloseTo(location, _dragStartLocation)) {
            spdlog::debug("    onto the controller pane.");

            auto port = GetControllerPortAtLocation(location);
            auto sr = GetControllerSRAtLocation();
            if (port != nullptr) {
                spdlog::debug("    onto port {}.", port->GetPort());
                m->SetControllerPort(port->GetPort());
                if (sr != nullptr) {
                    m->SetSmartRemote(sr->GetSmartRemote());
                }
                if (port->GetPortType() == PortCMObject::PORTTYPE::PIXEL) {
                    if (port->GetModelCount() == 0) {
                        if (_caps != nullptr && !_caps->IsValidPixelProtocol(m->GetControllerProtocol()) && _caps->GetPixelProtocols().size() > 0) {
                            auto np = ChooseBestControllerPixel(_caps->GetPixelProtocols(), m->GetControllerProtocol());
                            if (np != "") {
                                m->SetControllerProtocol(np);
                            } else {
                                m->SetControllerProtocol(_caps->GetPixelProtocols().front());
                            }
                        }
                        if (!m->IsPixelProtocol())
                            m->SetControllerProtocol("ws2811");
                    } else {
                        m->SetControllerProtocol(port->GetFirstModel()->GetControllerProtocol());
                    }
                } else if (port->GetPortType() == PortCMObject::PORTTYPE::VIRTUAL_MATRIX) {
                    m->SetControllerProtocol("Virtual Matrix");
                    m->SetSmartRemote(0);
                } else if (port->GetPortType() == PortCMObject::PORTTYPE::PANEL_MATRIX) {
                    // keep whichever panel driver family the model already named
                    if (!::IsLEDPanelMatrixProtocol(m->GetControllerProtocol())) {
                        m->SetControllerProtocol(PROTOCOL_LED_PANEL_MATRIX);
                    }
                    m->SetSmartRemote(0);
                } else if (port->GetPortType() == PortCMObject::PORTTYPE::PWM) {
                    m->SetControllerProtocol("PWM");
                    m->SetSmartRemote(0);
                } else {
                    if (port->GetModelCount() == 0) {
                        if (_caps != nullptr && !_caps->IsValidSerialProtocol(m->GetControllerProtocol()) && _caps->GetSerialProtocols().size() > 0) {
                            auto np = ChooseBestControllerSerial(_caps->GetSerialProtocols(), m->GetControllerProtocol());
                            if (np != "") {
                                m->SetControllerProtocol(np);
                            } else {
                                m->SetControllerProtocol(_caps->GetSerialProtocols().front());
                            }
                        }
                        if (!m->IsSerialProtocol())
                            m->SetControllerProtocol("dmx");
                    } else {
                        if (port->GetModelCount() == 0) {
                            if (_caps != nullptr && !_caps->IsValidSerialProtocol(m->GetControllerProtocol()) && _caps->GetSerialProtocols().size() > 0)
                                m->SetControllerProtocol(_caps->GetSerialProtocols().front());
                            if (!m->IsSerialProtocol())
                                m->SetControllerProtocol("dmx");
                        } else {
                            m->SetControllerProtocol(port->GetFirstModel()->GetControllerProtocol());
                        }
                    }
                }
                if (_autoLayout) {
                    m->SetControllerName(_controller->GetName());
                }

                auto ob = GetControllerToDropOn();
                ModelCMObject* mob = dynamic_cast<ModelCMObject*>(ob);
                BaseCMObject::HITLOCATION hit = BaseCMObject::HITLOCATION::NONE;
                if (ob != nullptr)
                    hit = ob->HitTest(location);

                if (mob != nullptr && mob->GetModel() == m) {
                    // dropped onto ourselves ... nothing to do
                } else if (mob == nullptr || !mob->IsMain()) {
                    spdlog::debug("    Processing it as a drop onto the port ... so setting it to beginning.");

                    // dropped on a port .. or not on the first string of a model
                    // If no model already there put it at the beginning ... else chain it
                    if (_autoLayout) {
                        UDControllerPort* cudp = port->GetUDPort();

                        // Because we are moving a model already in a chain we need to patch that over first
                        Model* nextfrom = _cud->GetModelAfter(m);
                        if (nextfrom != nullptr) {
                            spdlog::debug("    Model {} was removed from existing chain so {} now chains to {}", (const char*)m->GetName().c_str(), (const char*)nextfrom->GetName().c_str(), (const char*)m->GetModelChain().c_str());
                            nextfrom->SetModelChain(m->GetModelChain());
                        }

                        auto fmud = cudp->GetLastModel();
                        if (fmud == nullptr) {
                            m->SetModelChain("");
                            if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                                m->SetControllerDMXChannel(1);
                            }
                        } else {
                            if (fmud != nullptr && fmud->IsFirstModelString()) {
                                Model* lm = fmud->GetModel();
                                // m already last on this port: it stays where it is
                                if (lm != nullptr && lm != m) {
                                    m->SetModelChain(">" + lm->GetName());
                                }
                            }
                            if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                                m->SetModelChain("");
                                Model* last = port->GetUDPort()->GetLastModel()->GetModel();
                                if (last == m) {
                                    last = port->GetUDPort()->GetModelBefore(last);
                                }
                                if (last == nullptr) {
                                    // nothing to do
                                } else {
                                    int nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                                    if (m->GetControllerDMXChannel() < nextch) {
                                        m->SetControllerDMXChannel(nextch);
                                    }
                                }
                            }
                        }
                    }
                    _lastDropped = m;
                } else {
                    Model* droppedOn = _mm->GetModel(mob->GetName());
                    spdlog::debug("    Dropped onto model {}.", (const char*)droppedOn->GetName().c_str());

                    // dropped on a model
                    if (_autoLayout) {
                        m->SetSmartRemote(droppedOn->GetSmartRemote());
                        // Because we are moving a model already in a chain we need to patch that over first
                        Model* nextfrom = _cud->GetModelAfter(m);
                        if (nextfrom != nullptr) {
                            // Already right after droppedOn only means "not moved" for a right-hand drop;
                            // dropping on its left swaps them, so whatever followed m must be re-chained.
                            bool unmoved = hit == BaseCMObject::HITLOCATION::LEFT ? nextfrom == droppedOn
                                                                                  : m->GetModelChain() == ">" + droppedOn->GetName();
                            if (unmoved) {
                                spdlog::debug("    Model did not actually move.");
                            } else {
                                spdlog::debug("    Model {} was removed from existing chain so {} now chains to {}", (const char*)m->GetName().c_str(), (const char*)nextfrom->GetName().c_str(), (const char*)m->GetModelChain().c_str());
                                nextfrom->SetModelChain(m->GetModelChain());
                            }
                        }

                        if (hit == BaseCMObject::HITLOCATION::LEFT) {
                            spdlog::debug("    On the left hand side.");
                            spdlog::debug("    Left of {} which comes after {}.", (const char*)droppedOn->GetName().c_str(), (const char*)droppedOn->GetModelChain().c_str());
                            if (droppedOn->GetModelChain() != ">" + m->GetName()) {
                                m->SetModelChain(droppedOn->GetModelChain());
                                droppedOn->SetModelChain(">" + m->GetName());
                            }
                            if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                                m->SetModelChain("");
                                droppedOn->SetModelChain("");
                                Model* last = port->GetUDPort()->GetModelBefore(droppedOn);
                                int nextch = droppedOn->GetControllerDMXChannel() - m->GetChanCount();
                                if (nextch < 1)
                                    nextch = 1;
                                if (last != nullptr) {
                                    if (last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel()) > (size_t)nextch) {
                                        nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                                    }
                                }
                                if (m->GetControllerDMXChannel() < nextch) {
                                    m->SetControllerDMXChannel(nextch);
                                } else if (droppedOn->GetControllerDMXChannel() - (int)m->GetChanCount() < m->GetControllerDMXChannel()) {
                                    m->SetControllerDMXChannel(nextch);
                                }
                                Model* next = droppedOn;
                                last = m;
                                while (next != nullptr) {
                                    nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                                    if (next != m && next->GetControllerDMXChannel() < nextch)
                                        next->SetControllerDMXChannel(nextch);
                                    last = next;
                                    next = port->GetUDPort()->GetModelAfter(last);
                                }
                            }
                        } else {
                            spdlog::debug("    On the right hand side.");
                            if (m->GetModelChain() != ">" + droppedOn->GetName()) {
                                Model* next = port->GetUDPort()->GetModelAfter(droppedOn);
                                if (next != nullptr) {
                                    spdlog::debug("    Right of {} which comes before {}.", (const char*)droppedOn->GetName().c_str(), (const char*)next->GetName().c_str());
                                    next->SetModelChain(">" + m->GetName());
                                } else {
                                    spdlog::debug("    Right of {}.", (const char*)droppedOn->GetName().c_str());
                                }
                                m->SetModelChain(">" + droppedOn->GetName());
                                if (port->GetPortType() == PortCMObject::PORTTYPE::SERIAL) {
                                    m->SetModelChain("");
                                    droppedOn->SetModelChain("");
                                    if (next != nullptr)
                                        next->SetModelChain("");
                                    int nextch = droppedOn->GetControllerDMXChannel() + droppedOn->GetSerialChannelSpan(droppedOn->GetControllerDMXChannel());
                                    m->SetControllerDMXChannel(nextch);
                                    Model* last = m;
                                    while (next != nullptr) {
                                        nextch = last->GetControllerDMXChannel() + last->GetSerialChannelSpan(last->GetControllerDMXChannel());
                                        if (next != m && next->GetControllerDMXChannel() < nextch)
                                            next->SetControllerDMXChannel(nextch);
                                        last = next;
                                        next = port->GetUDPort()->GetModelAfter(last);
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                spdlog::debug("    but not onto a port ... so nothing to do.");
            }
        }
    }

    _dragStartLocation = wxPoint(-99999, -99999);

    ClearOver(PanelController, _controllers);

    while (!_xLights->DoAllWork()) {
        // dont get into a redraw loop from here
        _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
    }
    ReloadModels();
}

void ControllerModelDialog::OnPanelControllerLeftDown(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    int portMargin = _controllers.front()->GetRect().GetRight() + 2;

    wxPoint mouse = event.GetPosition();

    if (mouse.x < portMargin) {
        // clicked on the port label itself (not a model tile) - dragging it
        // elsewhere moves every model on the port, not just one
        wxPoint adjustedMouse = mouse + GetScrollPosition(PanelController);
        auto port = GetControllerPortAtLocation(adjustedMouse);
        if (port != nullptr) {
            _dragStartLocation = adjustedMouse;

            wxTextDataObject dragData("Controller:PORT:" + std::to_string(port->GetPort()));

            wxBitmap bmp(32, 32);
            wxMemoryDC dc;
            dc.SelectObject(bmp);
            port->Draw(dc, portMargin, wxPoint(-4, -4), wxPoint(-4, -4), wxSize(-1 * port->GetRect().GetLeft(), -1 * port->GetRect().GetTop()), 1, false, false, _lastDropped, "");

#ifdef __linux__
            wxIcon dragCursor;
            dragCursor.CopyFromBitmap(bmp.ConvertToImage());
#else
            wxCursor dragCursor(bmp.ConvertToImage());
#endif

            wxDropSource dragSource(this, dragCursor, dragCursor, dragCursor);

            if (PanelController->GetToolTipText() != "") {
                PanelController->SetToolTip("");
            }
            if (PanelModels->GetToolTipText() != "") {
                PanelModels->SetToolTip("");
            }

            _dragging = port;

            dragSource.SetData(dragData);
            dragSource.DoDragDrop(wxDragMove);

            _dragging = nullptr;
        }
        return;
    }

    mouse += GetScrollPosition(PanelController);

    Model* const previousHighlight = CurrentVisualiserHighlight();
    bool hitTile = false;

    for (const auto& it : _controllers) {
        if (it->GetType() == "MODEL" && it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE) {
            auto m = dynamic_cast<ModelCMObject*>(it);
            hitTile = true;
            if (m->IsMain()) {
                // A drop rebuilds _controllers, so every BaseCMObject here is
                // dangling once DoDragDrop returns. The Model itself belongs to
                // ModelManager and outlives that, so hold on to it instead of m.
                Model* const clickedModel = m->GetModel();
                // Pick it now so the highlight is up for the whole drag.
                SetVisualiserHighlight(clickedModel);
                // when a model is clicked on then it becomes the last dropped
                if (_lastDropped != m->GetModel()) {
                    // redraw the model that used to be last dropped
                    if (_lastDropped != nullptr) {
                        auto mm = GetModelsCMObject(_lastDropped);
                        if (mm != nullptr) {
                            wxRect rect = mm->GetRect();
                            rect.Offset(-1 * GetScrollPosition(PanelController));
                            PanelController->RefreshRect(rect);
                        }
                    }

                    _lastDropped = m->GetModel();

                    // redraw the new last dropped
                    wxRect rect = it->GetRect();
                    rect.Offset(-1 * GetScrollPosition(PanelController));
                    PanelController->RefreshRect(rect);
                }

                _dragStartLocation = mouse;

                wxTextDataObject dragData("Controller:" + ((ModelCMObject*)it)->GetName());

                wxBitmap bmp(32, 32);
                wxMemoryDC dc;
                dc.SelectObject(bmp);
                it->Draw(dc, portMargin, wxPoint(-4, -4), wxPoint(-4, -4), wxSize(-1 * it->GetRect().GetLeft(), -1 * it->GetRect().GetTop()), 1, false, false, _lastDropped, "");

#ifdef __linux__
                wxIcon dragCursor;
                dragCursor.CopyFromBitmap(bmp.ConvertToImage());
#else
                wxCursor dragCursor(bmp.ConvertToImage());
#endif

                wxDropSource dragSource(this, dragCursor, dragCursor, dragCursor);

                if (PanelController->GetToolTipText() != "") {
                    PanelController->SetToolTip("");
                }
                if (PanelModels->GetToolTipText() != "") {
                    PanelModels->SetToolTip("");
                }

                _dragging = m;

                dragSource.SetData(dragData);
                // Screen position either side of the drag: a release over the
                // same pane can come back as wxDragMove even when nothing moved,
                // so the pointer is the reliable way to tell a click from a drag.
                wxPoint const pressAt = wxGetMousePosition();
                dragSource.DoDragDrop(wxDragMove);
                wxPoint const releaseAt = wxGetMousePosition();

                _dragging = nullptr;
                // The blue tracks the selected tile: a click on the already
                // picked one unselects, and a drag ends the selection once the
                // model has been moved. Only a click on a different tile keeps it.
                bool const wasClick = IsClickNotDrag(pressAt, releaseAt);
                if (!wasClick || clickedModel == previousHighlight) {
                    SetVisualiserHighlight(nullptr);
                }
            } else {
                // Later strings of a multi-string model can't be dragged, but
                // they are still that model, so they pick/unpick it the same way.
                Model* const clickedModel = m->AlwaysGetModel();
                SetVisualiserHighlight(clickedModel == previousHighlight ? nullptr : clickedModel);
            }
            break;
        } else if (it->GetType() == "SR" && it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE) {
            auto sr = dynamic_cast<SRCMObject*>(it);

            _dragStartLocation = mouse;

            wxTextDataObject dragData("Controller:SR:" + sr->GetName());

            wxBitmap bmp(32, 32);
            wxMemoryDC dc;
            dc.SelectObject(bmp);
            sr->DrawIcon(dc, portMargin, wxPoint(-4, -4), wxPoint(-4, -4), wxSize(-1 * sr->GetRect().GetLeft(), -1 * sr->GetRect().GetTop()), 1);

#ifdef __linux__
            wxIcon dragCursor;
            dragCursor.CopyFromBitmap(bmp.ConvertToImage());
#else
            wxCursor dragCursor(bmp.ConvertToImage());
#endif

            wxDropSource dragSource(this, dragCursor, dragCursor, dragCursor);

            if (PanelController->GetToolTipText() != "") {
                PanelController->SetToolTip("");
            }
            if (PanelModels->GetToolTipText() != "") {
                PanelModels->SetToolTip("");
            }

            _dragging = sr;

            dragSource.SetData(dragData);
            dragSource.DoDragDrop(wxDragMove);

            _dragging = nullptr;
            break;
        }
    }

    // Pressing anywhere that is not a model tile deselects.
    if (!hitTile) {
        SetVisualiserHighlight(nullptr);
    }
}

bool ControllerModelDialog::MaybeSetSmartRemote(wxKeyEvent& event)
{
    if (!event.ControlDown() && !event.CmdDown())
        return false;

    int keyCode = event.GetKeyCode();
    if (keyCode >= 65 && keyCode <= 90)
        keyCode += 32;

    int remote = 0;
    if (keyCode == 32) {
        // this will set to none
    } else if (keyCode >= 97 && keyCode <= 127) {
        remote = keyCode - 32 - 64;
    } else {
        return false;
    }

    // GetControllerCaps() is null for a model that is not assigned to a controller
    ControllerCaps* caps = _lastDropped != nullptr ? _lastDropped->GetControllerCaps() : nullptr;
    if (caps != nullptr && caps->SupportsSmartRemotes() && remote <= caps->GetSmartRemoteCount()) {
        _lastDropped->SetSmartRemote(remote);

        while (!_xLights->DoAllWork()) {
            // dont get into a redraw loop from here
            _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
        }
        ReloadModels();

        return true;
    }

    return false;
}

void ControllerModelDialog::OnPanelControllerKeyDown(wxKeyEvent& event)
{
    EnsureModelsCurrent();
    if (!MaybeSetSmartRemote(event)) {
        ScrollToKey(event.GetKeyCode());
    }

    if (event.GetKeyCode() == WXK_ESCAPE) {
        EndDialog(wxCLOSE);
    }
    event.Skip();
}

void ControllerModelDialog::OnKeyDown(wxKeyEvent& event)
{
    EnsureModelsCurrent();
    if (!MaybeSetSmartRemote(event)) {
        ScrollToKey(event.GetKeyCode());
    }

    if (event.GetKeyCode() == WXK_ESCAPE) {
        EndDialog(wxCLOSE);
    }
    event.Skip();
}

void ControllerModelDialog::OnPanelModelsKeyDown(wxKeyEvent& event)
{
    EnsureModelsCurrent();
    if (!MaybeSetSmartRemote(event)) {
        ScrollToKey(event.GetKeyCode());
    }

    if (event.GetKeyCode() == WXK_ESCAPE) {
        EndDialog(wxCLOSE);
    }
    event.Skip();
}

void ControllerModelDialog::OnPanelControllerLeftUp(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    _dragging = nullptr;
    ClearOver(PanelController, _controllers);
}

void ControllerModelDialog::OnPanelControllerLeftDClick(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    wxPoint mouse = event.GetPosition();
    wxPoint adjustedMouse = mouse + GetScrollPosition(PanelController);

    ModelCMObject* cm = dynamic_cast<ModelCMObject*>(GetControllerCMObjectAt(mouse, adjustedMouse));
    if (cm != nullptr) {
        DropFromController(wxPoint(0, 0), cm->GetName(), PanelModels);

        while (!_xLights->DoAllWork()) {
            // dont get into a redraw loop from here
            _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
        }
        ReloadModels();
    }
}

void ControllerModelDialog::OnPanelControllerMouseMove(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    wxPoint mouse = event.GetPosition();
    mouse += GetScrollPosition(PanelController);

    if (_dragging != nullptr) {
        auto m = dynamic_cast<ModelCMObject*>(_dragging);
        if (m != nullptr) {
            bool handled = false;
            // handle ports first
            for (const auto& it : _controllers) {
                if (it->GetType() == "PORT") {
                    auto hit = it->HitTest(mouse);
                    if (hit != BaseCMObject::HITLOCATION::NONE) {
                        handled = true;
                        it->SetOver(BaseCMObject::HITLOCATION::RIGHT);
                        wxRect rect = it->GetRect();
                        rect.Offset(-1 * GetScrollPosition(PanelController));
                        PanelController->RefreshRect(rect);
                    } else {
                        ClearOver(PanelController, _controllers);
                    }
                }
            }

            // now models if not handled
            for (const auto& it : _controllers) {
                if (it->GetType() != "PORT") {
                    auto hit = it->HitTest(mouse);
                    if (!handled && hit != BaseCMObject::HITLOCATION::NONE) {
                        if (it->GetOver() != hit) {
                            if (it->GetType() == "SR") {
                                // when over an SR we highlight it all
                                it->SetOver(BaseCMObject::HITLOCATION::ALL);
                            } else {
                                // when over a model we just highlight the side
                                it->SetOver(hit);
                            }
                            wxRect rect = it->GetRect();
                            rect.Offset(-1 * GetScrollPosition(PanelController));
                            PanelController->RefreshRect(rect);
                        }
                    } else {
                        ClearOver(PanelController, _controllers);
                    }
                }
            }
        } else {
            auto sr = dynamic_cast<SRCMObject*>(_dragging);
            if (sr != nullptr) {
                bool handled = false;
                // handle ports first
                for (const auto& it : _controllers) {
                    if (it->GetType() == "PORT") {
                        auto hit = it->HitTest(mouse);
                        if (hit != BaseCMObject::HITLOCATION::NONE) {
                            handled = true;
                            it->SetOver(BaseCMObject::HITLOCATION::RIGHT);
                            wxRect rect = it->GetRect();
                            rect.Offset(-1 * GetScrollPosition(PanelController));
                            PanelController->RefreshRect(rect);
                        } else {
                            ClearOver(PanelController, _controllers);
                        }
                    }
                }

                // now SRs if not handled
                for (const auto& it : _controllers) {
                    if (it->GetType() == "SR") {
                        auto hit = it->HitTest(mouse);
                        if (!handled && hit != BaseCMObject::HITLOCATION::NONE) {
                            auto sr = static_cast<SRCMObject*>(it);
                            // If over A or over the max SR then dont highlight an option which is not possible
                            if (sr->GetSmartRemote() == 1 && hit == BaseCMObject::HITLOCATION::LEFT) {
                                hit = BaseCMObject::HITLOCATION::ALL;
                            } else if (_caps != nullptr && sr->GetSmartRemote() == _caps->GetSmartRemoteCount() && hit == BaseCMObject::HITLOCATION::RIGHT) {
                                hit = BaseCMObject::HITLOCATION::ALL;
                            }
                            if (it->GetOver() != hit) {
                                it->SetOver(hit);
                                wxRect rect = it->GetRect();
                                rect.Offset(-1 * GetScrollPosition(PanelController));
                                PanelController->RefreshRect(rect);
                            }
                        } else {
                            ClearOver(PanelController, _controllers);
                        }
                    }
                }
            }
        }
    } else {
        std::string tt = "";

        if (event.GetPosition().x < _controllers.front()->GetRect().GetRight() + 2) {
            for (const auto& it : _controllers) {
                if (it->GetType() == "PORT") {
                    if (it->HitYTest(mouse)) {
                        auto port = dynamic_cast<PortCMObject*>(it);
                        if (port != nullptr) {
                            tt = GetPortTooltip(port->GetUDPort(), port->GetVirtualStringFromMouse(mouse));
                        }
                        break;
                    }
                }
            }
        } else {
            for (const auto& it : _controllers) {
                bool ishit = it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE;
                auto m = dynamic_cast<ModelCMObject*>(it);
                auto sr = dynamic_cast<SRCMObject*>(it);
                if (ishit || (m != nullptr && m->IsOutline())) {
                    wxRect rect = it->GetRect();
                    rect.Offset(-1 * GetScrollPosition(PanelController));
                    PanelController->RefreshRect(rect);
                    if (ishit) {
                        if (m != nullptr) {
                            tt = GetModelTooltip(m);
                        } else if (sr != nullptr) {
                            tt = GetSRTooltip(sr);
                        }
                    }
                    break;
                }
            }
        }

        if (PanelController->GetToolTipText() != tt) {
            PanelController->SetToolTip(tt);
        }
    }
}

void ControllerModelDialog::OnPanelControllerMouseEnter(wxMouseEvent& event)
{
}

void ControllerModelDialog::OnPanelControllerMouseLeave(wxMouseEvent& event)
{
    ClearOver(PanelController, _controllers);
}

void ControllerModelDialog::ClearOver(wxPanel* panel, std::list<BaseCMObject*> list)
{
    for (const auto& it : list) {
        if (it->GetOver() != BaseCMObject::HITLOCATION::NONE) {
            it->SetOver(BaseCMObject::HITLOCATION::NONE);
            wxRect rect = it->GetRect();
            rect.Offset(-1 * GetScrollPosition(panel));
            panel->RefreshRect(rect);
        }
    }
}

std::string ControllerModelDialog::GetPortTooltip(UDControllerPort* port, int virtualString)
{
    std::string protocol;
    if (port->GetProtocol() != "") {
        protocol = wxString::Format("Protocol: %s\n", port->GetProtocol());
    }

    if (!port->IsPixelProtocol() && port->GetFirstModel() != nullptr) {
		protocol += wxString::Format("Rate: %d bps\n", port->GetFirstModel()->GetModel()->GetControllerProtocolSpeed());
	}

    std::string vs;
    std::string sc;
    std::string sr;
    std::string sa;

    if (_caps != nullptr && !_caps->MergeConsecutiveVirtualStrings() && port->GetVirtualStringCount() > 1) {
        vs = wxString::Format("Virtual Strings: %d\n", port->GetVirtualStringCount());
    } else if (port->GetVirtualStringCount() > 1) {
        vs = wxString::Format("Virtual String: %d\n", virtualString + 1);
    }

    if (port->Channels() > 0 && port->GetType() == "Pixel") {
        sa = wxString::Format("Estimated Current Draw: %0.2fA\n", port->GetAmps(_controller->GetDefaultBrightnessUnderFullControl()));
    }

    if (port->GetVirtualStringCount() <= 1 || virtualString < 0 || (_caps != nullptr && !_caps->MergeConsecutiveVirtualStrings())) {
        if (port->GetModelCount() > 0 && port->Channels() > 0) {
            sc = wxString::Format("Start Channel: %d (#%d:%d)\nChannels: %d (Pixels %d)",
                                  port->GetStartChannel(),
                                  port->GetUniverse(),
                                  port->GetUniverseStartChannel(),
                                  port->Channels(),
                                  INTROUNDUPDIV(port->Channels(), GetChannelsPerPixel(port->GetProtocol())));
        }
    } else {
        auto pvs = port->GetVirtualString(virtualString);
        if (pvs == nullptr) {
        } else {
            switch (pvs->_smartRemote) {
            case 1:
                sr = "Smart Remote: A\n";
                break;
            case 2:
                sr = "Smart Remote: B\n";
                break;
            case 3:
                sr = "Smart Remote: C\n";
                break;
            default:
                break;
            }
            if (pvs->Channels() > 0) {
                sc = wxString::Format("Start Channel: %d (#%d:%d)\nChannels: %d (Pixels %d)",
                                      pvs->_startChannel,
                                      pvs->_universe,
                                      pvs->_universeStartChannel,
                                      pvs->Channels(),
                                      INTROUNDUPDIV(pvs->Channels(), pvs->_channelsPerPixel));
            }
        }
    }

    std::string fps40;
    if (_caps != nullptr && _caps->GetMaxPixelsAt40FPS() != -1) {
        int max = _caps->GetMaxPixelsAt40FPS();
        if (port->AtLeastOneModelIsUsingSmartRemote())
        {
            max = _caps->GetMaxPixelsAt40FPS_SR();
        }
        if (port->Channels() > max * 3)
        {
            fps40 = "\nToo many pixels for 40FPS.";
        }
    }

    return wxString::Format("Port: %d\nType: %s\n%s%s%s%s%s%s", port->GetPort(), port->GetType(), sa, protocol, sr, vs, sc, fps40);
}

std::string ControllerModelDialog::GetSRTooltip(SRCMObject* sr)
{
    std::string protocol;
    if (sr->GetProtocol() != "") {
        protocol = wxString::Format("Protocol: %s\n", sr->GetProtocol());
    }

    std::string vs;
    std::string sc;
    std::string srn;
    std::string sa;

    if (sr->GetVirtualStringCount() > 1) {
        vs = wxString::Format("Virtual Strings: %d\n", sr->GetVirtualStringCount());
    }

    if (sr->Channels() > 0) {
        sa = wxString::Format("Estimated Current Draw: %0.2fA\n", sr->GetAmps(_controller->GetDefaultBrightnessUnderFullControl()));
    }

    srn = "Smart Remote: " + sr->GetName() + "\n";
    if (sr->Channels() > 0) {
        sc = wxString::Format("Start Channel: %d (#%d:%d)\nChannels: %d (Pixels %d)",
                              sr->StartChannel(),
                              sr->GetUniverse(),
                              sr->GetUniverseStartChannel(),
                              sr->Channels(),
                              INTROUNDUPDIV(sr->Channels(), GetChannelsPerPixel(sr->GetProtocol())));
    }

    return wxString::Format("Port: %d\n%s%s%s%s%s", sr->GetPort()->GetPort(), srn, protocol, vs, sa, sc);
}

std::string ControllerModelDialog::GetModelTooltip(ModelCMObject* mob)
{
    std::string shadow;
    std::string controllerName;
    std::string type;
    std::string protocol;
    std::string description;
    int32_t channelOffset;
    std::string ip;
    std::string universe;
    std::string inactive;
    std::string baud;
    int startUniverse;
    int endUniverse;
    bool isSubsequentString = false;

    auto m = mob->GetModel();
    if (m == nullptr) {
        // this is a 2nd+ string on a model
        isSubsequentString = true;
        m = _mm->GetModel(mob->GetName());
        if (m == nullptr)
            return "";
    }

    wxString sr;
    if (m->GetSmartRemote() != 0) {
        sr = "Smart Remote: ";
        sr += m->GetSmartRemoteLetterForString(mob->GetString() + 1);
        if (!isSubsequentString) {
            sr += wxString::Format("\nSmart Remote Type: %s", m->GetSmartRemoteType());
            sr += wxString::Format("\nSmart Remote Cascade Down Port: %s", toStr(m->GetSRCascadeOnPort()));
            sr += wxString::Format("\nSmart Remote Cascade Length: %d", m->GetSRMaxCascade());
        }
        sr += "\n";
    }

    _xLights->GetControllerDetailsForChannel(m->GetFirstChannel() + 1, controllerName, type, protocol, description,
                                             channelOffset, ip, universe, inactive, baud, startUniverse, endUniverse);

    if (m->IsShadowModel()) {
        shadow = "Shadowing '" + m->GetShadowModelFor() + "'\n";
    } else {
        auto shadows = m->GetShadowedBy();
        if (shadows.size() > 0) {
            std::string sh;
            for (const auto& it : shadows) {
                if (sh != "")
                    sh += ", ";
                sh += it;
            }
            shadow = "Shadowed By: " + sh + "\n";
        }
    }

    std::string mdescription;
    if (m->description != "") {
        mdescription = "\nDescription: '" + m->description + "'";
    }

    auto om = _xLights->GetOutputManager();

    std::string usc;
    std::string dmx;
    std::string stringSettings;
    std::string stringText = "Strings " + std::to_string(m->GetNumPhysicalStrings())+ "\n";
    if (m->IsSerialProtocol()) {
        dmx = wxString::Format("\nChannel %d", m->GetControllerDMXChannel());
        UDControllerPortModel* udm = mob->GetUDModel();
        if (udm != nullptr) {
            auto ep = dynamic_cast<ControllerEthernet*>(_controller);
            if (ep != nullptr) {
                if (m->GetStartChannelInDisplayFormat(om)[0] != '#' && (ep->GetProtocol() == OUTPUT_E131 || ep->GetProtocol() == OUTPUT_ARTNET)) {
                    usc = wxString::Format(" [#%d:%d]",
                                           udm->GetUniverse(),
                                           udm->GetUniverseStartChannel());
                }
            }
        }
    } else if (m->IsMatrixProtocol()) {
        // Any extra matrix properties to display?
    } else if (m->IsPWMProtocol()) {
        UDControllerPortModel* udm = mob->GetUDModel();
        if (udm) {
            usc = std::to_string(udm->GetStartChannel() + 1) + "\nBits: ";
            if (udm->GetStartChannel() == udm->GetEndChannel()) {
                usc += "8";
            } else {
                usc += "16";
            }
            isSubsequentString = udm->GetString() != 0;
            stringText = "";
        }
    } else {
        UDControllerPortModel* udm = mob->GetUDModel();
        if (udm != nullptr) {
            UDControllerPort* udp = mob->GetPort();
            float modelAmps = udp != nullptr ?
                udp->GetAmps(udm, _controller->GetDefaultBrightnessUnderFullControl()) :
                udm->GetAmps(_controller->GetDefaultBrightnessUnderFullControl());
            stringSettings += wxString::Format("\nEstimated Current Draw: %0.2fA", modelAmps);
            if (udm->GetBrightness(-1) != -1) {
                stringSettings += wxString::Format("\nBrightness: %d%%", udm->GetBrightness(-1));
            }
            if (udm->GetColourOrder("xxx") != "xxx") {
                stringSettings += wxString::Format("\nColor Order: %s", udm->GetColourOrder(""));
            }
            if (udm->GetDirection("xxx") != "xxx") {
                stringSettings += wxString::Format("\nDirection: %s", udm->GetDirection(""));
            }
            if (udm->GetGamma(-1) != -1) {
                stringSettings += wxString::Format("\nGamma: %.1f", (float)udm->GetGamma(0));
            }
            if (udm->GetGroupCount(-1) != -1) {
                stringSettings += wxString::Format("\nGrouping: %d", udm->GetGroupCount(0));
            }
            if (udm->GetStartNullPixels(-1) != -1) {
                stringSettings += wxString::Format("\nStart Null Pixels: %d", udm->GetStartNullPixels(0));
            }
            if (udm->GetEndNullPixels(-1) != -1) {
                stringSettings += wxString::Format("\nEnd Null Pixels: %d", udm->GetEndNullPixels(0));
            }
            if (udm->GetSmartTs(-1) != -1) {
                stringSettings += wxString::Format("\nSmart Ts: %d", udm->GetSmartTs(0));
            }

            auto ep = dynamic_cast<ControllerEthernet*>(_controller);
            if (ep != nullptr) {
                if (m->GetStartChannelInDisplayFormat(om)[0] != '#' && (ep->GetProtocol() == OUTPUT_E131 || ep->GetProtocol() == OUTPUT_ARTNET)) {
                    usc = wxString::Format(" [#%d:%d]",
                                           udm->GetUniverse(),
                                           udm->GetUniverseStartChannel());
                }
            }
        }
    }

    // Not a fan of this code here but I dont have a better place for it right now
    std::string special;
    if (_controller->GetVendor() == "HinksPix" && Contains(_controller->GetModel(), "PRO")) {
        if (m->GetSmartRemote() != 0) {
            int absPort = m->GetControllerPort();
            int absSM = m->GetSmartRemote();
            std::string SMType = m->GetSmartRemoteType();

            if (mob->GetPort() != nullptr) {
                absPort = mob->GetPort()->GetPort();
                absSM = m->GetSmartRemoteForString(mob->GetString() + 1);
                SMType = mob->GetPort()->GetSmartRemoteType(absSM);
            }

            int port4 = (absPort - 1) % 4 + 1;
            int port16 = ((absPort - 1) % 4) * 4 + ((absSM - 1) % 4) + 1;
            if (SMType.find("16") != std::string::npos && SMType.find("ac") == std::string::npos) {
                special = wxString::Format("\nHinksPix 16 Port Long Range Port : %d", port16).ToStdString();
            } else {
                special = wxString::Format("\nHinksPix 4 Port Long Range Port : %d", port4).ToStdString();
            }
        }
    }

    std::string sccc;
    if (isSubsequentString) {
        if (usc != "") {
            sccc = wxString::Format("Start Channel: %s\n", usc).ToStdString();
        }
    } else {
        sccc = wxString::Format("Start Channel: %s%s\nEnd Channel %s\n", m->GetStartChannelInDisplayFormat(om), usc, m->GetLastChannelInStartChannelFormat(om)).ToStdString();
    }

    std::string mc;
    if (!isSubsequentString) {
        mc = wxString::Format("Model Chain : % s\n", m->GetModelChain() == "" ? "Beginning" : m->GetModelChain()).ToStdString();
    }

    if (_autoLayout) {
        return wxString::Format("Name: %s\n%sController Name: %s\n%s%s%s%sPort: %d\nProtocol: %s%s%s%s%s",
                                mob->GetDisplayName(), shadow, controllerName, mc, sccc, stringText,
                                sr, mob->GetPort() != nullptr ? (mob->GetPort()->GetPort() == 0 ? m->GetControllerPort() : mob->GetPort()->GetPort()) : m->GetControllerPort(), m->GetControllerProtocol(), dmx, mdescription, stringSettings, special)
            .ToStdString();
    } else {
        return wxString::Format("name: %s\n%sController Name: %s\nIP/Serial: %s\n%s%sSmart Remote: %s\nPort: %d\nProtocol: %s%s%s%s%s",
                                mob->GetDisplayName(), shadow, controllerName, universe, sccc, stringText,
                                sr, mob->GetPort() != nullptr ? (mob->GetPort()->GetPort() == 0 ? m->GetControllerPort() : mob->GetPort()->GetPort()) : m->GetControllerPort(), m->GetControllerProtocol(), dmx, mdescription, stringSettings, special)
            .ToStdString();
    }
}

bool ControllerModelDialog::Scroll(wxPanel* panel, int scrollByX, int scrollByY)
{
    

    bool scrolled = false;

    // we dont scroll models panel
    if (panel == PanelModels)
        return scrolled;

    int maxx = ScrollBar_Controller_H->GetRange();
    int maxy = ScrollBar_Controller_V->GetRange();

    spdlog::debug("Current Scroll Position: {}, {}", ScrollBar_Controller_H->GetThumbPosition(), ScrollBar_Controller_V->GetThumbPosition());
    spdlog::debug("Scroll Range: {}, {}", maxx, maxy);
    spdlog::debug("Scroll By: {}, {}", scrollByX, scrollByY);

    if (scrollByX > 0 && ScrollBar_Controller_H->GetThumbPosition() < maxx - SCROLLBY) {
        scrolled = true;
        ScrollBar_Controller_H->SetThumbPosition(ScrollBar_Controller_H->GetThumbPosition() + scrollByX);
        if (ScrollBar_Controller_H->GetThumbPosition() > maxx) {
            ScrollBar_Controller_H->SetThumbPosition(maxx);
        }
    } else if (scrollByX < 0 && ScrollBar_Controller_H->GetThumbPosition() > 0) {
        scrolled = true;
        ScrollBar_Controller_H->SetThumbPosition(ScrollBar_Controller_H->GetThumbPosition() + scrollByX);
        if (ScrollBar_Controller_H->GetThumbPosition() < 0) {
            ScrollBar_Controller_H->SetThumbPosition(0);
        }
    }

    if (scrollByY > 0 && ScrollBar_Controller_V->GetThumbPosition() < maxy - SCROLLBY) {
        scrolled = true;
        ScrollBar_Controller_V->SetThumbPosition(ScrollBar_Controller_V->GetThumbPosition() + scrollByY);
        if (ScrollBar_Controller_V->GetThumbPosition() > maxy) {
            ScrollBar_Controller_V->SetThumbPosition(maxy);
        }
    } else if (scrollByY < 0 && ScrollBar_Controller_V->GetThumbPosition() > 0) {
        scrolled = true;
        ScrollBar_Controller_V->SetThumbPosition(ScrollBar_Controller_V->GetThumbPosition() + scrollByY);
        if (ScrollBar_Controller_V->GetThumbPosition() < 0) {
            ScrollBar_Controller_V->SetThumbPosition(0);
        }
    }

    if (scrolled)
        PanelController->Refresh();

    return scrolled;
}

wxPoint ControllerModelDialog::GetScrollPosition(wxPanel* panel) const
{
    if (panel == PanelModels) {
        return wxPoint(0, ScrollBar_Models->GetThumbPosition());
    }
    return wxPoint(ScrollBar_Controller_H->GetThumbPosition(), ScrollBar_Controller_V->GetThumbPosition());
}

void ControllerModelDialog::OnPanelControllerRightDown(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    wxPoint mouse = event.GetPosition();
    wxPoint adjustedMouse = mouse + GetScrollPosition(PanelController);
    mouse += wxPoint(0, GetScrollPosition(PanelController).y);
    ShowControllerMenu(GetControllerCMObjectAt(mouse, adjustedMouse));
}

void ControllerModelDialog::ShowControllerMenu(BaseCMObject* cm, const wxPoint& pos)
{
    wxMenu mnu;
    mnu.Append(CONTROLLERModel_PRINT_PREVIEW, "Print...");
    mnu.Append(CONTROLLERModel_SAVE_CSV, "Save As Spreadsheet...");

    if (_cud->HasModels()) {
        mnu.Append(CONTROLLER_REMOVEALLMODELS, "Remove All Models From Controller");
    }
    if (_caps != nullptr && _caps->SupportsExtraSerialPorts()) {
        mnu.Append(CONTROLLER_ADDSERIALPORT, "Add Serial Adapter Port...");
    }

    if (cm != nullptr) {
        cm->AddRightClickMenu(mnu, this);
    }
    _popup = cm;

    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&ControllerModelDialog::OnPopupCommand, nullptr, this);
    PopupMenu(&mnu, pos);
}

void ControllerModelDialog::OnPanelControllerPaint(wxPaintEvent& event)
{
    wxAutoBufferedPaintDC dc(PanelController);

    dc.SetPen(__backgroundPen);
    dc.SetBrush(__backgroundBrush);
    dc.DrawRectangle(0, 0, PanelController->GetSize().GetWidth(), PanelController->GetSize().GetHeight());

    // Reloading runs queued model work, which doesn't belong inside a paint;
    // the reload refreshes both panels.
    if (!_cud->IsCurrent()) {
        CallAfter([this]() { EnsureModelsCurrent(); });
        return;
    }

    if (_controllers.size() == 0)
        return;

    int xOffset = ScrollBar_Controller_H->GetThumbPosition();
    int yOffset = ScrollBar_Controller_V->GetThumbPosition();

    dc.SetDeviceOrigin(-xOffset, -yOffset);

    wxPoint mouse = PanelController->ScreenToClient(wxGetMousePosition());
    wxPoint adjustedMouse = mouse + GetScrollPosition(PanelController);
    mouse += wxPoint(0, GetScrollPosition(PanelController).y);
    int portMargin = _controllers.front()->GetRect().GetRight() + 2;

    wxFont font = wxFont(wxSize(0, getFontSize()), wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL, false, _T("Arial"), wxFONTENCODING_DEFAULT);
    dc.SetFont(font);

    // draw the SR first
    for (const auto& it : _controllers) {
        if (it->GetType() == "SR") {
            it->Draw(dc, portMargin, mouse, adjustedMouse, wxSize(0, 0), 1, false, true, _lastDropped, "");
        }
    }

    // now draw the models
    for (const auto& it : _controllers) {
        if (it->GetType() == "MODEL") {
            it->Draw(dc, portMargin, mouse, adjustedMouse, wxSize(0, 0), 1, false, true, _lastDropped, "");
        }
    }

    // now undo the offset and draw the ports
    dc.SetDeviceOrigin(0, -yOffset);
    dc.SetPen(__backgroundPen);
    dc.SetBrush(__backgroundBrush);
    dc.DrawRectangle(0, 0, _controllers.front()->GetRect().GetRight() + 2, _controllers.back()->GetRect().GetBottom() + 10);

    auto ctrlDesc = this->_title;
    ctrlDesc.erase(std::remove(ctrlDesc.begin(), ctrlDesc.end(), ' '), ctrlDesc.end());
    std::string badPorts = ctrlDesc.substr(ctrlDesc.find("BadPorts:") + 9);

    for (const auto& it : _controllers) {
        if (it->GetType() == "PORT") {
            it->Draw(dc, portMargin, mouse, adjustedMouse, wxSize(0, 0), 1, false, true, _lastDropped, badPorts);
        }
    }

    if (_caps != nullptr && _caps->GetNumberOfBanks() > 1) {
        std::vector<wxColor> colours = { *wxRED, *wxGREEN, *wxBLUE, *wxYELLOW, wxColour(0xFF, 0x00, 0xFF) };
        int bankSize = _caps->GetBankSize();
        int barX = (GetPixelPort(1)->GetRect().GetLeft() - 2) / 2;
        for (int i = 0; i < _caps->GetNumberOfBanks(); i++) {
            int topPort = i * bankSize + 1;
            int bottomPort = std::min((i + 1) * bankSize, _caps->GetMaxPixelPort());
            auto tp = GetPixelPort(topPort);
            auto bp = GetPixelPort(bottomPort);
            if (tp != nullptr && bp != nullptr) {
                int topPortY = tp->GetRect().GetTop();
                int bottomPortY = bp->GetRect().GetBottom();
                dc.SetBrush(wxBrush(colours[i % colours.size()]));
                dc.DrawRectangle(0, topPortY, barX, bottomPortY - topPortY);
            }
        }
    }

    if (_caps != nullptr && _caps->SupportsRemotes()) {
#define PORTS_PER_REMOTE 4
        std::vector<wxColor> colours = { *wxRED, *wxGREEN, *wxBLUE, *wxYELLOW, wxColour(0xFF, 0x00, 0xFF) };
        wxColor replacementColour = *wxCYAN;
        int barX1 = (GetPixelPort(1)->GetRect().GetLeft() - 2) / 2;
        int barX2 = GetPixelPort(1)->GetRect().GetLeft() - 2;
        int bankSize = -1;
        if (_caps->GetNumberOfBanks() > 1) {
            bankSize = _caps->GetBankSize();
        }
        for (int i = 0; i < _caps->GetMaxPixelPort() / PORTS_PER_REMOTE; i++) {
            int topPort = i * PORTS_PER_REMOTE + 1;
            int bottomPort = std::min((i + 1) * PORTS_PER_REMOTE, _caps->GetMaxPixelPort());
            auto tp = GetPixelPort(topPort);
            auto bp = GetPixelPort(bottomPort);
            if (tp != nullptr && bp != nullptr) {
                int topPortY = tp->GetRect().GetTop();
                int bottomPortY = bp->GetRect().GetBottom();
                wxColor c = colours[i % colours.size()];
                if (bankSize != -1) {
                    int bank = topPort / bankSize;
                    if (colours[bank % colours.size()] == c) {
                        c = replacementColour;
                    }
                }
                dc.SetBrush(wxBrush(c));
                dc.DrawRectangle(barX1, topPortY, barX2 - barX1, bottomPortY - topPortY);
            }
        }
    }
}

PortCMObject* ControllerModelDialog::GetPixelPort(int port) const
{
    for (const auto& it : _controllers) {
        if (it->GetType() == "PORT") {
            auto p = dynamic_cast<PortCMObject*>(it);
            if (p->GetPortType() == PortCMObject::PORTTYPE::PIXEL && p->GetPort() == port) {
                return p;
            }
        }
    }
    return nullptr;
}

void ControllerModelDialog::OnScrollBar_Controller_HScroll(wxScrollEvent& event)
{
    PanelController->Refresh();
}

void ControllerModelDialog::OnScrollBar_Controller_HScrollThumbTrack(wxScrollEvent& event)
{
    PanelController->Refresh();
}

void ControllerModelDialog::OnScrollBar_Controller_HScrollChanged(wxScrollEvent& event)
{
    PanelController->Refresh();
}

void ControllerModelDialog::OnScrollBar_Controller_VScroll(wxScrollEvent& event)
{
    PanelController->Refresh();
}

void ControllerModelDialog::OnScrollBar_Controller_VScrollThumbTrack(wxScrollEvent& event)
{
    PanelController->Refresh();
}

void ControllerModelDialog::OnScrollBar_Controller_VScrollChanged(wxScrollEvent& event)
{
    PanelController->Refresh();
}

#pragma region Models Panel
void ControllerModelDialog::OnScrollBar_ModelsScroll(wxScrollEvent& event)
{
    PanelModels->Refresh();
}

void ControllerModelDialog::OnScrollBar_ModelsScrollThumbTrack(wxScrollEvent& event)
{
    PanelModels->Refresh();
}

void ControllerModelDialog::OnScrollBar_ModelsScrollChanged(wxScrollEvent& event)
{
    
    spdlog::debug("Models Scrollbar: {}", ScrollBar_Models->GetThumbPosition());
    PanelModels->Refresh();
}

void ControllerModelDialog::OnPanelModelsPaint(wxPaintEvent& event)
{
    wxAutoBufferedPaintDC dc(PanelModels);

    dc.SetPen(__backgroundPen);
    dc.SetBrush(__backgroundBrush);
    dc.DrawRectangle(0, 0, PanelModels->GetSize().GetWidth(), PanelModels->GetSize().GetHeight());

    // Reloading runs queued model work, which doesn't belong inside a paint;
    // the reload refreshes both panels.
    if (!_cud->IsCurrent()) {
        CallAfter([this]() { EnsureModelsCurrent(); });
        return;
    }

    int yOffset = ScrollBar_Models->GetThumbPosition();

    dc.SetDeviceOrigin(0, -yOffset);

    wxPoint mouse = PanelModels->ScreenToClient(wxGetMousePosition());
    mouse += GetScrollPosition(PanelModels);
    wxFont font = wxFont(wxSize(0, getFontSize()), wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL, false, _T("Arial"), wxFONTENCODING_DEFAULT);
    dc.SetFont(font);

    for (const auto& it : _models) {
        it->Draw(dc, 0, mouse, mouse, wxSize(0, 0), 1, false, true, nullptr, "");
    }
}

void ControllerModelDialog::ScrollToKey(int keyCode)
{
    if (keyCode >= 65 && keyCode <= 90)
        keyCode += 32;
    for (const auto& it : _models) {
        ModelCMObject* m = dynamic_cast<ModelCMObject*>(it);
        if (m != nullptr && m->NameStartsWith((char)keyCode)) {
            ScrollBar_Models->SetThumbPosition(m->GetRect().GetPosition().y);
            PanelModels->Refresh();
            break;
        }
    }
}

void ControllerModelDialog::OnPanelModelsLeftDown(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    wxPoint mouse = event.GetPosition();

    mouse += GetScrollPosition(PanelModels);

    Model* const previousHighlight = CurrentVisualiserHighlight();
    bool hitTile = false;

    for (const auto& it : _models) {
        auto m = static_cast<ModelCMObject*>(it);
        if (it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE) {
            hitTile = true;
            Model* const clicked = _mm->GetModel(m->GetName());
            // Pick it now so the highlight is up for the whole drag.
            SetVisualiserHighlight(clicked);

            wxTextDataObject dragData("Model:" + m->GetName());

            wxBitmap bmp(32, 32);
            wxMemoryDC dc;
            dc.SelectObject(bmp);
            it->Draw(dc, 0, wxPoint(-4, -4), wxPoint(-4, -4), wxSize(-1 * it->GetRect().GetLeft(), -1 * it->GetRect().GetTop()), 1, false, false, nullptr, "");

#ifdef __linux__
            wxIcon dragCursor;
            dragCursor.CopyFromBitmap(bmp.ConvertToImage());
#else
            wxCursor dragCursor(bmp.ConvertToImage());
#endif

            wxDropSource dragSource(this, dragCursor, dragCursor, dragCursor);

            _dragging = m;

            if (PanelController->GetToolTipText() != "") {
                PanelController->SetToolTip("");
            }
            if (PanelModels->GetToolTipText() != "") {
                PanelModels->SetToolTip("");
            }

            dragSource.SetData(dragData);
            wxPoint const pressAt = wxGetMousePosition();
            dragSource.DoDragDrop(wxDragMove);
            wxPoint const releaseAt = wxGetMousePosition();

            _dragging = nullptr;
            ClearNotOnControllerHighlight();
            // The blue tracks the selected tile: a click on the already picked
            // one unselects, and a drag ends the selection once the model has
            // been moved. Only a click on a different tile keeps it.
            bool const wasClick = IsClickNotDrag(pressAt, releaseAt);
            if (!wasClick || clicked == previousHighlight) {
                SetVisualiserHighlight(nullptr);
            }
            break;
        }
    }

    // Pressing anywhere that is not a model tile deselects.
    if (!hitTile) {
        SetVisualiserHighlight(nullptr);
    }
}

bool ControllerModelDialog::IsClickNotDrag(const wxPoint& pressAt, const wxPoint& releaseAt) const
{
    int const slop = FromDIP(3);
    return std::abs(pressAt.x - releaseAt.x) <= slop && std::abs(pressAt.y - releaseAt.y) <= slop;
}

Model* ControllerModelDialog::CurrentVisualiserHighlight() const
{
    if (_xLights == nullptr || _xLights->GetLayoutPanel() == nullptr) {
        return nullptr;
    }
    ModelPreview* preview = _xLights->GetLayoutPanel()->GetMainPreview();
    if (preview == nullptr) {
        return nullptr;
    }
    for (auto pm : preview->GetModels()) {
        if (pm->HighlightedInVisualiser) {
            return pm;
        }
    }
    return nullptr;
}

void ControllerModelDialog::SetVisualiserHighlight(Model* model)
{
    if (_xLights == nullptr || _xLights->GetLayoutPanel() == nullptr) {
        return;
    }
    ModelPreview* preview = _xLights->GetLayoutPanel()->GetMainPreview();
    if (preview == nullptr) {
        return;
    }
    bool changed = false;
    for (auto pm : preview->GetModels()) {
        bool const highlight = (model != nullptr && pm == model);
        if (pm->HighlightedInVisualiser != highlight) {
            pm->HighlightedInVisualiser = highlight;
            changed = true;
        }
    }
    if (changed) {
        _xLights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
            "ControllerModelDialog::SetVisualiserHighlight");
    }
}

void ControllerModelDialog::ClearVisualiserHighlight()
{
    SetVisualiserHighlight(nullptr);
}

void ControllerModelDialog::ClearNotOnControllerHighlight()
{
    if (_xLights->GetLayoutPanel() == nullptr) {
        return;
    }
    ModelPreview* preview = _xLights->GetLayoutPanel()->GetMainPreview();
    if (preview == nullptr) {
        return;
    }
    bool clearedNotOnController = false;
    for (auto pm : preview->GetModels()) {
        if (pm->NotOnController) {
            pm->NotOnController = false;
            clearedNotOnController = true;
        }
    }
    if (clearedNotOnController) {
        _xLights->GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW,
            "ControllerModelDialog::ClearNotOnControllerHighlight");
    }
}

void ControllerModelDialog::OnPanelModelsLeftUp(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    _dragging = nullptr;
    ClearOver(PanelController, _controllers);
    ClearNotOnControllerHighlight();
}

void ControllerModelDialog::OnPanelModelsLeftDClick(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    if (_lastDropped == nullptr)
        return;

    wxPoint mouse = event.GetPosition();
    mouse += GetScrollPosition(PanelModels);

    ModelCMObject* cm = dynamic_cast<ModelCMObject*>(GetModelsCMObjectAt(mouse));
    if (cm != nullptr) {
        auto m = cm->GetName();
        DropModelFromModelsPaneOnModel(cm, _lastDropped, true);

        while (!_xLights->DoAllWork()) {
            // dont get into a redraw loop from here
            _xLights->GetOutputModelManager()->RemoveWork("ASAP", OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW);
        }
        ReloadModels();

        for (const auto& it : _controllers) {
            cm = dynamic_cast<ModelCMObject*>(it);
            if (cm != nullptr && cm->GetName() == m) {
                EnsureSelectedModelIsVisible(cm);
                break;
            }
        }
    }
}

void ControllerModelDialog::EnsureSelectedModelIsVisible(ModelCMObject* cm)
{
    auto left = cm->GetRect().GetLeft();
    auto right = cm->GetRect().GetRight();
    auto top = cm->GetRect().GetTop();
    auto bottom = cm->GetRect().GetBottom();

    auto pos = GetScrollPosition(PanelController);

    bool scrolled = false;

    int x = ScrollBar_Controller_H->GetThumbPosition();
    int y = ScrollBar_Controller_V->GetThumbPosition();

    if (left < pos.x + LEFT_RIGHT_MARGIN + HORIZONTAL_SIZE + FIRST_MODEL_GAP_MULTIPLIER * HORIZONTAL_GAP) {
        x = left - 10;
        scrolled = true;
    } else if (right > pos.x + PanelController->GetSize().GetWidth()) {
        x = right - PanelController->GetSize().GetWidth() + 10;
        scrolled = true;
    }

    if (bottom > pos.y + PanelController->GetSize().GetHeight()) {
        y = bottom - PanelController->GetSize().GetHeight() + 10;
        scrolled = true;
    } else if (top < pos.y) {
        y = top - 10;
        scrolled = true;
    }

    if (scrolled) {
        ScrollBar_Controller_H->SetThumbPosition(x);
        ScrollBar_Controller_V->SetThumbPosition(y);
        PanelController->Refresh();
    }
}

void ControllerModelDialog::OnPanelModelsRightDown(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    wxPoint mouse = event.GetPosition();
    mouse += GetScrollPosition(PanelModels);

    wxMenu mnu;

    BaseCMObject* cm = GetModelsCMObjectAt(mouse);
    if (cm != nullptr) {
        cm->AddRightClickMenu(mnu, this);
    }
    _popup = cm;

    mnu.Connect(wxEVT_MENU, (wxObjectEventFunction)&ControllerModelDialog::OnPopupCommand, nullptr, this);
    PopupMenu(&mnu);
}

void ControllerModelDialog::OnPanelModelsMouseMove(wxMouseEvent& event)
{
    EnsureModelsCurrent();
    wxPoint mouse = event.GetPosition();
    mouse += GetScrollPosition(PanelModels);

    std::string tt = "";
    if (_dragging == nullptr) {
        for (const auto& it : _models) {
            bool ishit = it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE;

            if (ishit || ((ModelCMObject*)it)->IsOutline()) {
                wxRect rect = it->GetRect();
                rect.Offset(-1 * GetScrollPosition(PanelModels));
                PanelModels->RefreshRect(rect);
                if (ishit) {
                    auto m = dynamic_cast<ModelCMObject*>(it);
                    if (m != nullptr) {
                        tt = GetModelTooltip(m);
                    }
                }
            }
        }
    }
    if (PanelModels->GetToolTipText() != tt) {
        PanelModels->SetToolTip(tt);
    }
}

void ControllerModelDialog::OnPanelModelsMouseWheel(wxMouseEvent& event)
{
    int position = ScrollBar_Models->GetThumbPosition();
    position -= event.GetWheelRotation();
    ScrollBar_Models->SetThumbPosition(position);
    PanelModels->Refresh();
}

void ControllerModelDialog::OnPanelModelsResize(wxSizeEvent& event)
{
    int panely = PanelModels->GetSize().y;
    ScrollBar_Models->SetRange(_modelsy);
    ScrollBar_Models->SetPageSize(_modelsy / 10);
    ScrollBar_Models->SetThumbSize(panely);
    PanelModels->Refresh();
}

void ControllerModelDialog::OnPanelModelsMouseEnter(wxMouseEvent& event)
{
}

void ControllerModelDialog::OnPanelModelsMouseLeave(wxMouseEvent& event)
{
}
#pragma endregion

#pragma region Controller Ports Panel
void ControllerModelDialog::OnPanelControllerMouseWheel(wxMouseEvent& event)
{
    bool vertical = true;
    if (event.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL) {
        vertical = false;
    }
    if (event.ShiftDown()) {
        vertical = !vertical;
    }
    if (!vertical) {
        int position = ScrollBar_Controller_H->GetThumbPosition();
        position += event.GetWheelRotation();
        ScrollBar_Controller_H->SetThumbPosition(position);
    } else {
        int position = ScrollBar_Controller_V->GetThumbPosition();
        position -= event.GetWheelRotation();
        ScrollBar_Controller_V->SetThumbPosition(position);
    }

    PanelController->Refresh();
}

void ControllerModelDialog::OnPanelControllerResize(wxSizeEvent& event)
{
    int panelx = PanelController->GetSize().x;
    ScrollBar_Controller_H->SetRange(_controllersx);
    ScrollBar_Controller_H->SetPageSize(_controllersx / 10);
    ScrollBar_Controller_H->SetThumbSize(panelx);

    int panely = PanelController->GetSize().y;
    ScrollBar_Controller_V->SetRange(_controllersy);
    ScrollBar_Controller_V->SetPageSize(_controllersy / 10);
    ScrollBar_Controller_V->SetThumbSize(panely);
    PanelController->Refresh();
}
#pragma endregion

// gets the object which has its highlight set
BaseCMObject* ControllerModelDialog::GetControllerToDropOn()
{
    for (const auto& it : _controllers) {
        if (it->GetOver() != BaseCMObject::HITLOCATION::NONE) {
            return it;
        }
    }
    return nullptr;
}

BaseCMObject* ControllerModelDialog::GetControllerCMObjectAt(wxPoint mouse, wxPoint adjustedMouse)
{
    // look for ports first
    for (const auto& it : _controllers) {
        if (it->GetType() == "PORT") {
            if (it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE)
                return it;
        }
    }

    // if in the port region and nothing found then we hit nothing
    if (mouse.x < _controllers.front()->GetRect().GetRight() + 2)
        return nullptr;

    // now check for models as these take priority
    for (const auto& it : _controllers) {
        if (it->GetType() == "MODEL" && it->HitTest(adjustedMouse) != BaseCMObject::HITLOCATION::NONE)
            return it;
    }

    // now srs
    for (const auto& it : _controllers) {
        if (it->GetType() == "SR" && it->HitTest(adjustedMouse) != BaseCMObject::HITLOCATION::NONE)
            return it;
    }
    return nullptr;
}

BaseCMObject* ControllerModelDialog::GetModelsCMObjectAt(wxPoint mouse)
{
    for (const auto& it : _models) {
        if (it->HitTest(mouse) != BaseCMObject::HITLOCATION::NONE)
            return it;
    }
    return nullptr;
}

PortCMObject* ControllerModelDialog::GetControllerPortAtLocation(wxPoint mouse)
{
    BaseCMObject* last = nullptr;
    for (const auto& it : _controllers) {
        if (it->GetType() == "PORT") {
            if (it->HitYTest(mouse))
                return dynamic_cast<PortCMObject*>(it);
            last = it;
        }
        if (it->BelowHitYTest(mouse))
            return dynamic_cast<PortCMObject*>(last);
    }
    return nullptr;
}

SRCMObject* ControllerModelDialog::GetControllerSRAtLocation()
{
    return dynamic_cast<SRCMObject*>(GetControllerToDropOn());
}

void ControllerModelDialog::OnCheckBox_HideOtherControllerModelsClick(wxCommandEvent& event)
{
    auto* config = GetXLightsConfig();
    config->Write("ControllerModelHideOtherControllerModels", CheckBox_HideOtherControllerModels->IsChecked());
    ReloadModels();
}

void ControllerModelDialog::OnSlider_ScaleCmdSliderUpdated(wxScrollEvent& event)
{
    auto* config = GetXLightsConfig();
    config->Write("ControllerModelBoxScale", Slider_Box_Scale->GetValue());
    config->Write("ControllerModelFontScale", Slider_Font_Scale->GetValue());
    ReloadModels();
}

void ControllerModelDialog::OnTextCtrl_ModelFilterText(wxCommandEvent& event)
{
    // Single filter for both panes: rebuild the model pool (hiding
    // non-matching unassigned models) and update the visualizer dim filter
    // that ModelCMObject::Draw reads at paint time (dimming non-matching
    // assigned models on the controller). Lowercased once here so the
    // Draw-time match is a cheap Contains() per model.
    BaseCMObject::SetVisualizerFilter(TextCtrl_ModelFilter->GetValue());
    if (BaseCMObject::_visualizerFilterLower.IsEmpty()) {
        // Back to the full list: the tile picked out of the filtered list is no
        // longer what the user is looking at.
        ClearVisualiserHighlight();
    }
    ScrollBar_Models->SetThumbPosition(0);
    ReloadModels();
    PanelController->Refresh();
}

void ControllerModelDialog::OnTextCtrl_ModelFilterCancel(wxCommandEvent& event)
{
    TextCtrl_ModelFilter->SetValue(wxEmptyString);
    BaseCMObject::SetVisualizerFilter(wxEmptyString);
    ClearVisualiserHighlight();
    ScrollBar_Models->SetThumbPosition(0);
    ReloadModels();
    PanelController->Refresh();
}

double ControllerModelDialog::getFontSize()
{
    return ScaleWithSystemDPI(GetSystemContentScaleFactor(), Slider_Font_Scale->GetValue());
}
