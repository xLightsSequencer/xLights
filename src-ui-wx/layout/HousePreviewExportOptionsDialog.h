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

#include "media/VideoShowcase.h"

#include <cstdint>
#include <functional>
#include <vector>

class wxChoice;
class wxSpinCtrl;
class wxCommandEvent;
class wxCheckBox;
class wxSlider;
class wxStaticText;
class wxStaticBitmap;
class wxPanel;

struct HousePreviewExportOptions {
    int width = -1;
    int height = -1;
    VideoShowcaseSettings look;
    bool limitedRange = true;      // tag/convert as TV-range BT.709 (plays the same everywhere)
    double lightScale = 1.0;       // extra size for Square/Smooth lights
    int backgroundBrightness = -1; // 0..100, -1 leaves the layout's setting alone
};

// Renders one frame of the sequence in the House Preview at its on-screen size with
// the given light scale and background brightness into rgb (RGB24, top row
// first). Used for the dialog's live preview of the look.
typedef std::function<bool(int frame, double lightScale, int backgroundBrightness, std::vector<uint8_t>& rgb, int& width, int& height)> HousePreviewFrameGrabber;

// Lets the user pick the pixel resolution to render the House Preview video
// export at, instead of always being tied to the House Preview pane's
// current on-screen size (see GitHub issue #3763), plus the "Showcase" look
// (glow, grade, light size) and the colour range of the encoded video.
class HousePreviewExportOptionsDialog : public wxDialog
{
public:
    HousePreviewExportOptionsDialog(wxWindow* parent, int currentWidth, int currentHeight,
                                    int backgroundBrightness = -1,
                                    HousePreviewFrameGrabber grabber = nullptr,
                                    int numFrames = 0, int frameTimeMs = 50, int startFrame = 0);
    virtual ~HousePreviewExportOptionsDialog() = default;

    int GetExportWidth() const;
    int GetExportHeight() const;
    HousePreviewExportOptions GetOptions() const;

private:
    struct ResolutionPreset {
        wxString label;
        int width;
        int height;
    };

    struct LookSlider {
        wxPanel* row = nullptr; // holds the slider and its value text
        wxSlider* slider = nullptr;
        wxStaticText* value = nullptr;
        float scale = 1.0f; // slider int -> setting
        const char* format = "%.2f";
    };

    void OnResolutionChoice(wxCommandEvent& event);
    void OnOk(wxCommandEvent& event);
    void OnLookChanged(wxCommandEvent& event);
    void OnFrameSettingChanged(wxCommandEvent& event);
    void OnPresetChoice(wxCommandEvent& event);
    void OnTimeChanged(wxCommandEvent& event);
    void UpdateTimeLabel();

    LookSlider AddSlider(wxWindow* parent, int minV, int maxV, int value, float scale, const char* format);
    void SetSlider(LookSlider& s, float v);
    float SliderValue(const LookSlider& s) const;
    VideoShowcaseSettings LookFromControls() const;
    void LookToControls(const VideoShowcaseSettings& look);
    void UpdateValueLabels();
    void UpdateLookEnables();
    void GrabFrame();
    void UpdatePreview();
    void LoadSettings();
    void SaveSettings() const;

    std::vector<ResolutionPreset> _presets;
    int _currentWidth;
    int _currentHeight;
    HousePreviewFrameGrabber _grabber;

    wxChoice* _resolutionChoice = nullptr;
    wxSpinCtrl* _widthSpin = nullptr;
    wxSpinCtrl* _heightSpin = nullptr;

    wxCheckBox* _showcaseCheck = nullptr;
    wxChoice* _presetChoice = nullptr;
    LookSlider _glowStrength;
    LookSlider _glowSize;
    LookSlider _glowThreshold;
    LookSlider _exposure;
    LookSlider _saturation;
    LookSlider _vibrance;
    wxCheckBox* _softHighlightsCheck = nullptr;
    LookSlider _lightScale;
    LookSlider _background;
    wxChoice* _rangeChoice = nullptr;
    wxStaticBitmap* _previewBitmap = nullptr;
    wxStaticText* _previewNote = nullptr;
    wxSlider* _timeSlider = nullptr;
    wxStaticText* _timeLabel = nullptr;
    int _numFrames = 0;
    int _frameTimeMs = 50;

    std::vector<uint8_t> _grabbedFrame;
    int _grabbedWidth = 0;
    int _grabbedHeight = 0;
    bool _updatingControls = false;
};
