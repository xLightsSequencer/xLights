#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <list>
#include <utility>

#include <wx/colourdata.h>
#include <wx/dialog.h>
#include <wx/dir.h>

#include "shared/utils/xlCustomControl.h"
#include "render/ColorCurve.h"

class CurvePresetList;
class wxAutoBufferedPaintDC;
class wxChoice;
class Element;

class ColorCurvePanel : public wxWindow, public xlCustomControl
{
public:
    ColorCurvePanel(ColorCurve* cc, Element* timingElement, int start, int end , wxWindow* parent, wxWindowID id, const wxPoint &pos = wxDefaultPosition,
        const wxSize &size = wxDefaultSize, long style = 0);
    virtual ~ColorCurvePanel() {};
    virtual bool AcceptsFocusFromKeyboard() const override { return false; }
    virtual void SetValue(const std::string &val) override {};
    void SetValue(ColorCurve* cc) { _cc = cc; }
    void SetType(std::string type) { _type = type; }
    void Delete();
    void Flip();
    void Undo();
    void SaveUndo(ccSortableColorPoint& point, bool del);
    void Select(float x);
    void Reloaded();
    void ClearUndo();
    bool IsDirty() { return _undo.size() > 0; }

protected:
    DECLARE_EVENT_TABLE()

    void mouseEnter(wxMouseEvent& event);
    void mouseLeave(wxMouseEvent& event);
    void mouseLeftDown(wxMouseEvent& event);
    void mouseLeftDClick(wxMouseEvent& event);
    void mouseLeftUp(wxMouseEvent& event);
    void mouseMoved(wxMouseEvent& event);
    void Paint(wxPaintEvent& event);
    void mouseCaptureLost(wxMouseCaptureLostEvent& event);
private:
    void Convert(float &x, wxMouseEvent& event) const;
    void DrawStopsAsLines(wxAutoBufferedPaintDC& pdc);
    void DrawStopsAsHouses(wxAutoBufferedPaintDC& pdc);
    void DrawHouse(wxAutoBufferedPaintDC& pdc, int x, int height, bool selected, const wxColor& c, wxPointList& pl);
    void DrawTiming(wxAutoBufferedPaintDC& pdc);
    void DrawTiming(wxAutoBufferedPaintDC& pdc, long timeMS);
    ColorCurve *_cc;
    //float _originalGrabbedPoint;
    float _grabbedPoint;
    float _startPoint;
    float _minGrabbedPoint;
    float _maxGrabbedPoint;
    std::string _type;
    std::list<std::pair<ccSortableColorPoint, bool>> _undo; // true puts the point back, false removes it
    int _start;
    int _end;
    int _totalBorderWidth;
    Element* _timingElement;
};

class ColorCurveDialog: public wxDialog
{
    ColorCurve* _cc;
    ColorCurve _backup;
    ColorCurvePanel* _ccp;
    wxChoice* _blendMode;
    CurvePresetList* _presets;
    bool _exported = false;

    void PopulatePresets();
    void ProcessPresetDir(wxDir& directory, bool subdirs);
    void LoadCurve(const wxString& filename);
    void LoadPreset(const wxString& filename);

    void OnOk(wxCommandEvent& event);
    void OnCancel(wxCommandEvent& event);
    void OnBlendMode(wxCommandEvent& event);
    void OnCharHook(wxKeyEvent& event);
    void OnLoad(wxCommandEvent& event);
    void OnExport(wxCommandEvent& event);

public:
    ColorCurveDialog(wxWindow* parent, ColorCurve* cc, wxWindowID id = wxID_ANY);
    bool DidExport() const { return _exported; }
};
