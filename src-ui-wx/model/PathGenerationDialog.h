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

#include <wx/button.h>
#include <wx/dialog.h>
#include <wx/filepicker.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>

#include <list>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

class PathGenerationDialog: public wxDialog
{
    std::unique_ptr<wxBitmap> _image;
    std::string _showFolder = "";
    bool unsaved = false;
    int _selected = -1;
    std::pair<float, float> _movefrom = {-1, -1};
    wxPoint _grabOffset; // from the selected point to the mouse that holds it
    std::list<std::pair<float, float>> _points;
    std::list<std::tuple<int, std::string, std::pair<float,float>>> _undo;

    int Border() const { return Panel1->FromDIP(5); }
    void RegenerateImage();
    void FlipX();
    void FlipY();
    void SwapXY();
    std::list<std::pair<float, float>>::iterator GetPoint(int index);
    wxPoint CreatePoint(const std::pair<float, float>& pt) const;
    float TotalLength() const;
    static float GetDistance(const std::pair<float, float>& pt1, const std::pair<float, float>& pt2);
    std::pair<float, float> ConvertMousePosition(const wxPoint& pt) const;
    static constexpr int SAME_PLACE = 3;
    int GetMouseOverPoint(const std::pair<float, float>& pt, int start, int reach = 8) const;
    int GetMouseOverLine(const std::pair<float, float>& pt) const;
    static double DistanceFromLine(const wxPoint& pt, const wxPoint& from, const wxPoint& to);

	public:

		PathGenerationDialog(wxWindow* parent, const std::string& showFolder, wxWindowID id=wxID_ANY,const wxPoint& pos=wxDefaultPosition,const wxSize& size=wxDefaultSize);
		virtual ~PathGenerationDialog();

		wxButton* Button_Close;
		wxButton* Button_FlipX;
		wxButton* Button_FlipY;
		wxButton* Button_Generate;
		wxButton* Button_Load;
		wxButton* Button_Rotate;
		wxFilePickerCtrl* FilePickerCtrl1;
		wxPanel* Panel1;
		wxSlider* Slider_Brightness;

	private:

		void OnButton_LoadClick(wxCommandEvent& event);
		void OnButton_GenerateClick(wxCommandEvent& event);
		void OnButton_CloseClick(wxCommandEvent& event);
		void OnPanel1LeftDown(wxMouseEvent& event);
		void OnPanel1Paint(wxPaintEvent& event);
		void OnPanel1KeyDown(wxKeyEvent& event);
		void OnPanel1MouseMove(wxMouseEvent& event);
		void OnPanel1RightDown(wxMouseEvent& event);
		void OnPanel1LeftDClick(wxMouseEvent& event);
		void OnPanel1Resize(wxSizeEvent& event);
		void OnPanel1LeftUp1(wxMouseEvent& event);
		void OnFilePickerCtrl1FileChanged(wxFileDirPickerEvent& event);
		void OnSlider_BrightnessChanged(wxCommandEvent& event);
		void OnButton_FlipXClick(wxCommandEvent& event);
		void OnButton_FlipYClick(wxCommandEvent& event);
		void OnButton_RotateClick(wxCommandEvent& event);
};

