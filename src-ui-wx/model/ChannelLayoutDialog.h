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

#include <wx/dialog.h>

class wxHtmlEasyPrinting;
class wxHtmlWindow;
class wxSlider;
class wxStaticText;

class ChannelLayoutDialog: public wxDialog
{
public:

    ChannelLayoutDialog(wxWindow* parent);
    virtual ~ChannelLayoutDialog();

    void SetHtmlSource(wxString& html);

private:
    void OnButton_PrintClick(wxCommandEvent& event);
    void OnButtonOpenInBrowerClick(wxCommandEvent& event);
    void OnHtmlMouseWheel(wxMouseEvent& event);
    void ApplyZoom(int zoomPercent);
    void ApplyFontSize(int fontSize);
    int ZoomToFontSize(int zoomPercent) const;
    int FontSizeToZoom(int fontSize) const;
    void FitNodeLayoutToWindow();
    wxString GetDisplayHtml() const;

    wxHtmlEasyPrinting* HtmlEasyPrint;
    wxHtmlWindow* HtmlWindow1;
    wxSlider* SliderZoom;
    wxStaticText* StaticTextZoom;
    wxString HtmlSource;
    int _zoomPercent { 100 };
    int _fontSize { 0 };
    int _wheelRotation { 0 };
};
