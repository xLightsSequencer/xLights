/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "HousePreviewExportOptionsDialog.h"

#include <wx/bitmap.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/display.h>
#include <wx/image.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>

#include "preferences/PreferencesLayout.h"
#include "settings/XLightsConfigAdapter.h"

#include <log.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
    constexpr int CUSTOM_RESOLUTION_INDEX_SENTINEL = -1;
    const char* const LAST_EXPORT_WIDTH_KEY = "HousePreviewExportLastWidth";
    const char* const LAST_EXPORT_HEIGHT_KEY = "HousePreviewExportLastHeight";
    const char* const SHOWCASE_KEY = "HousePreviewExportShowcase";
    const char* const GLOW_STRENGTH_KEY = "HousePreviewExportGlowStrength";
    const char* const GLOW_SIZE_KEY = "HousePreviewExportGlowSize";
    const char* const GLOW_THRESHOLD_KEY = "HousePreviewExportGlowThreshold";
    const char* const EXPOSURE_KEY = "HousePreviewExportExposure";
    const char* const SATURATION_KEY = "HousePreviewExportSaturation";
    const char* const VIBRANCE_KEY = "HousePreviewExportVibrance";
    const char* const SOFT_HIGHLIGHTS_KEY = "HousePreviewExportSoftHighlights";
    const char* const LIGHT_SCALE_KEY = "HousePreviewExportLightScale";
    const char* const RANGE_KEY = "HousePreviewExportColorRange";

    constexpr int PREVIEW_MAX_W = 640; // DIP, 16:9
    constexpr int PREVIEW_MIN_W = 320;
    constexpr int UPDATE_INTERVAL_MS = 80;

    struct LookPreset {
        const char* name;
        VideoShowcaseSettings look;
    };

    VideoShowcaseSettings MakeLook(float strength, float size, float threshold, float exposure, float saturation, float vibrance)
    {
        VideoShowcaseSettings s;
        s.enabled = true;
        s.glowStrength = strength;
        s.glowSize = size;
        s.glowThreshold = threshold;
        s.exposure = exposure;
        s.saturation = saturation;
        s.vibrance = vibrance;
        s.softHighlights = true;
        return s;
    }

    const std::vector<LookPreset>& LookPresets()
    {
        static const std::vector<LookPreset> presets = {
            { "Subtle", MakeLook(0.5f, 1.0f, 0.30f, 0.0f, 1.05f, 0.15f) },
            { "Showcase", MakeLook(0.9f, 1.8f, 0.20f, 0.15f, 1.15f, 0.30f) },
            { "Vivid", MakeLook(1.4f, 2.5f, 0.12f, 0.30f, 1.25f, 0.45f) },
        };
        return presets;
    }
}

HousePreviewExportOptionsDialog::HousePreviewExportOptionsDialog(wxWindow* parent, int currentWidth, int currentHeight,
                                                                 int backgroundBrightness, HousePreviewFrameGrabber grabber,
                                                                 int numFrames, int frameTimeMs, int startFrame) :
    wxDialog(parent, wxID_ANY, _("Export House Preview Video"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    _currentWidth(currentWidth), _currentHeight(currentHeight),
    _grabber(std::move(grabber)),
    _numFrames(std::max(0, numFrames)), _frameTimeMs(std::max(1, frameTimeMs)),
    _updateTimer(this)
{
    _presets.push_back({ wxString::Format(_("Current House Preview size (%d x %d)"), currentWidth, currentHeight), currentWidth, currentHeight });
    _presets.push_back({ "1280 x 720 (HD)", 1280, 720 });
    _presets.push_back({ "1920 x 1080 (Full HD)", 1920, 1080 });
    _presets.push_back({ "2560 x 1440 (QHD)", 2560, 1440 });
    _presets.push_back({ "3840 x 2160 (4K UHD, best on YouTube)", 3840, 2160 });
    _presets.push_back({ _("Custom"), CUSTOM_RESOLUTION_INDEX_SENTINEL, CUSTOM_RESOLUTION_INDEX_SENTINEL });

    // The settings scroll, so the buttons stay on a small screen.
    auto* scrolled = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
    scrolled->SetScrollRate(0, FromDIP(10));
    auto* page = new wxPanel(scrolled);
    _resolutionChoice = new wxChoice(page, wxID_ANY);
    for (auto const& preset : _presets) {
        _resolutionChoice->Append(preset.label);
    }

    wxSize spinSize = wxSize(FromDIP(80), -1);
    _widthSpin = new wxSpinCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, spinSize, wxSP_ARROW_KEYS, 16, 7680, currentWidth);
    _heightSpin = new wxSpinCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, spinSize, wxSP_ARROW_KEYS, 16, 4320, currentHeight);

    _rangeChoice = new wxChoice(page, wxID_ANY);
    _rangeChoice->Append(_("Standard / TV (recommended: YouTube, phones, browsers)"));
    _rangeChoice->Append(_("Full / PC"));

    // Default to whatever resolution was chosen the last time this dialog was
    // used, rather than always resetting to the pane's current on-screen size.
    auto* config = GetXLightsConfig();
    int lastWidth = (int)config->Read(LAST_EXPORT_WIDTH_KEY, -1L);
    int lastHeight = (int)config->Read(LAST_EXPORT_HEIGHT_KEY, -1L);
    int initialSelection = 0;
    if (lastWidth > 0 && lastHeight > 0) {
        // currentWidth/currentHeight drive the spin controls below, which is
        // what GetExportWidth()/GetExportHeight() ultimately read -- these
        // must end up holding the *last-used* values whether or not they
        // matched a fixed preset, otherwise the dropdown shows the right
        // label but the spin controls (and thus the actual export) silently
        // fall back to the pane's current on-screen size.
        currentWidth = lastWidth;
        currentHeight = lastHeight;
        bool matchedPreset = false;
        for (size_t i = 0; i < _presets.size(); ++i) {
            if (_presets[i].width == lastWidth && _presets[i].height == lastHeight) {
                initialSelection = (int)i;
                matchedPreset = true;
                break;
            }
        }
        if (!matchedPreset) {
            // Didn't match a fixed preset (or the pane's current size) -- fall
            // back to Custom with the previously chosen dimensions.
            initialSelection = (int)_presets.size() - 1;
        }
    }
    spdlog::info("HousePreviewExportOptionsDialog: last saved {}x{}, selecting preset index {} ('{}'), spin values set to {}x{}",
                 lastWidth, lastHeight, initialSelection, _presets[initialSelection].label.ToStdString(), currentWidth, currentHeight);
    _resolutionChoice->SetSelection(initialSelection);
    _widthSpin->SetValue(currentWidth);
    _heightSpin->SetValue(currentHeight);

    _showcaseCheck = new wxCheckBox(page, wxID_ANY, _("Add glow and colour grade"));
    _presetChoice = new wxChoice(page, wxID_ANY);
    for (auto const& p : LookPresets()) {
        _presetChoice->Append(wxString(p.name));
    }
    _presetChoice->Append(_("Custom"));
    _glowStrength = AddSlider(page, 0, 300, 90, 0.01f, "%.2f");
    _glowSize = AddSlider(page, 2, 60, 18, 0.1f, "%.1f");
    _glowThreshold = AddSlider(page, 0, 90, 20, 0.01f, "%.2f");
    _exposure = AddSlider(page, -150, 150, 15, 0.01f, "%+.2f");
    _saturation = AddSlider(page, 0, 200, 115, 0.01f, "%.2f");
    _vibrance = AddSlider(page, 0, 100, 30, 0.01f, "%.2f");
    _softHighlightsCheck = new wxCheckBox(page, wxID_ANY, _("Soft highlights"));
    _lightScale = AddSlider(page, 50, 400, 100, 0.01f, "x%.2f");
    _background = AddSlider(page, 0, 100, backgroundBrightness >= 0 ? backgroundBrightness : 100, 1.0f, "%.0f%%");
    if (backgroundBrightness < 0) {
        _background.slider->Enable(false);
    }

    PreferencesLayout layout(page);
    layout.AddRow(_("Resolution"), _resolutionChoice);
    layout.AddRow(_("Width"), _widthSpin);
    layout.AddRow(_("Height"), _heightSpin);
    layout.AddRow(_("Colour range"), _rangeChoice);
    layout.AddText(_("The video gets this size, whatever the size of the House Preview on the screen.\n"
                     "In 3D, Square/Smooth lights are scaled so they keep their on-screen size."));
    layout.AddHeading(_("Showcase look"));
    layout.AddCheckBox(_showcaseCheck);
    layout.AddRow(_("Preset"), _presetChoice);
    layout.AddRow(_("Glow strength"), _glowStrength.row);
    layout.AddRow(_("Glow size (% of height)"), _glowSize.row);
    layout.AddRow(_("Glow threshold"), _glowThreshold.row);
    layout.AddRow(_("Exposure (stops)"), _exposure.row);
    layout.AddRow(_("Saturation"), _saturation.row);
    layout.AddRow(_("Vibrance"), _vibrance.row);
    layout.AddCheckBox(_softHighlightsCheck, _("Bright colours roll off instead of clipping."));
    layout.AddHeading(_("Scene"));
    layout.AddRow(_("Light size (Square/Smooth)"), _lightScale.row);
    layout.AddRow(_("Background image brightness (2D)"), _background.row);
    layout.Finish();

    auto* scrolledSizer = new wxBoxSizer(wxVERTICAL);
    scrolledSizer->Add(page, 1, wxEXPAND);
    scrolled->SetSizer(scrolledSizer);

    // Fit the dialog to the screen it opens on: the preview gets narrower, then
    // the settings scroll.
    const wxRect screen = wxDisplay(parent != nullptr ? parent : this).GetClientArea();
    const wxSize pageSize = page->GetBestSize();
    const int scrollbar = wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this);
    const int chrome = FromDIP(60); // borders, margins and the gap between the columns
    _previewW = std::clamp(screen.GetWidth() - pageSize.x - scrollbar - chrome, FromDIP(PREVIEW_MIN_W), FromDIP(PREVIEW_MAX_W));
    _previewH = _previewW * 9 / 16;
    const int buttonsAndTitle = FromDIP(110);
    scrolled->SetMinSize(wxSize(pageSize.x + scrollbar, std::min(pageSize.y, std::max(FromDIP(200), screen.GetHeight() - buttonsAndTitle))));

    auto* topSizer = new wxBoxSizer(wxHORIZONTAL);
    auto* mainSizer = new wxBoxSizer(wxVERTICAL);
    mainSizer->Add(scrolled, 1, wxEXPAND);
    mainSizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(8));
    FindWindow(wxID_OK)->SetLabel(_("Export..."));
    topSizer->Add(mainSizer, 0, wxEXPAND);

    // ---- Live preview of one frame
    wxBoxSizer* previewSizer = new wxBoxSizer(wxVERTICAL);
    previewSizer->Add(new wxStaticText(this, wxID_ANY, _("Preview (at the House Preview's size):")), 0, wxBOTTOM, 5);
    wxBitmap blank(_previewW, _previewH);
    _previewBitmap = new wxStaticBitmap(this, wxID_ANY, blank, wxDefaultPosition, wxSize(_previewW, _previewH));
    previewSizer->Add(_previewBitmap, 0);
    wxBoxSizer* timeSizer = new wxBoxSizer(wxHORIZONTAL);
    _timeSlider = new wxSlider(this, wxID_ANY, std::clamp(startFrame, 0, std::max(0, _numFrames - 1)), 0, std::max(1, _numFrames - 1),
                               wxDefaultPosition, wxSize(std::max(FromDIP(100), _previewW - FromDIP(90)), -1));
    _timeSlider->SetLineSize(1);
    _timeSlider->SetPageSize(std::max(1, 1000 / _frameTimeMs));
    _timeSlider->SetToolTip(_("Pick the moment to preview. Arrow keys step one frame, Page Up/Down about a second."));
    _timeSlider->Enable(_numFrames > 1 && (bool)_grabber);
    timeSizer->Add(_timeSlider, 1, wxALIGN_CENTER_VERTICAL);
    _timeLabel = new wxStaticText(this, wxID_ANY, "00:00.00", wxDefaultPosition, wxSize(FromDIP(85), -1));
    timeSizer->Add(_timeLabel, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 5);
    previewSizer->Add(timeSizer, 0, wxEXPAND | wxTOP, 5);
    _previewNote = new wxStaticText(this, wxID_ANY, wxEmptyString);
    previewSizer->Add(_previewNote, 0, wxTOP, 5);
    wxButton* refresh = new wxButton(this, wxID_ANY, _("Refresh preview"));
    previewSizer->Add(refresh, 0, wxTOP, 5);
    topSizer->Add(previewSizer, 0, wxALL, 10);

    SetSizerAndFit(topSizer);
    wxSize size = GetSize();
    size.DecTo(screen.GetSize());
    SetSize(size);
    CentreOnParent();
    _resolutionChoice->SetFocus();

    bool isCustom = _presets[initialSelection].width == CUSTOM_RESOLUTION_INDEX_SENTINEL;
    _widthSpin->Enable(isCustom);
    _heightSpin->Enable(isCustom);

    LoadSettings();
    UpdateLookEnables();
    UpdateValueLabels();

    _resolutionChoice->Bind(wxEVT_CHOICE, &HousePreviewExportOptionsDialog::OnResolutionChoice, this);
    _presetChoice->Bind(wxEVT_CHOICE, &HousePreviewExportOptionsDialog::OnPresetChoice, this);
    _showcaseCheck->Bind(wxEVT_CHECKBOX, &HousePreviewExportOptionsDialog::OnLookChanged, this);
    _softHighlightsCheck->Bind(wxEVT_CHECKBOX, &HousePreviewExportOptionsDialog::OnLookChanged, this);
    for (LookSlider* s : { &_glowStrength, &_glowSize, &_glowThreshold, &_exposure, &_saturation, &_vibrance }) {
        s->slider->Bind(wxEVT_SLIDER, &HousePreviewExportOptionsDialog::OnLookChanged, this);
    }
    for (LookSlider* s : { &_lightScale, &_background }) {
        s->slider->Bind(wxEVT_SLIDER, &HousePreviewExportOptionsDialog::OnFrameSettingChanged, this);
    }
    refresh->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        _updateTimer.Stop();
        _grabPending = false;
        GrabFrame();
        UpdatePreview();
    });
    _timeSlider->Bind(wxEVT_SLIDER, &HousePreviewExportOptionsDialog::OnTimeChanged, this);
    Bind(wxEVT_TIMER, &HousePreviewExportOptionsDialog::OnUpdateTimer, this, _updateTimer.GetId());
    UpdateTimeLabel();
    Bind(wxEVT_BUTTON, &HousePreviewExportOptionsDialog::OnOk, this, wxID_OK);

    GrabFrame();
    UpdatePreview();
}

HousePreviewExportOptionsDialog::LookSlider HousePreviewExportOptionsDialog::AddSlider(wxWindow* parent, int minV, int maxV, int value, float scale, const char* format)
{
    LookSlider s;
    s.scale = scale;
    s.format = format;
    s.row = new wxPanel(parent);
    auto* sizer = new wxBoxSizer(wxHORIZONTAL);
    s.slider = new wxSlider(s.row, wxID_ANY, value, minV, maxV, wxDefaultPosition, wxSize(FromDIP(200), -1));
    sizer->Add(s.slider, 1, wxALIGN_CENTER_VERTICAL);
    s.value = new wxStaticText(s.row, wxID_ANY, "00000", wxDefaultPosition, wxSize(FromDIP(50), -1));
    sizer->Add(s.value, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(5));
    s.row->SetSizer(sizer);
    return s;
}

void HousePreviewExportOptionsDialog::SetSlider(LookSlider& s, float v)
{
    s.slider->SetValue((int)std::lround(v / s.scale));
}

float HousePreviewExportOptionsDialog::SliderValue(const LookSlider& s) const
{
    return s.slider->GetValue() * s.scale;
}

VideoShowcaseSettings HousePreviewExportOptionsDialog::LookFromControls() const
{
    VideoShowcaseSettings s;
    s.enabled = _showcaseCheck->GetValue();
    s.glowStrength = SliderValue(_glowStrength);
    s.glowSize = SliderValue(_glowSize);
    s.glowThreshold = SliderValue(_glowThreshold);
    s.exposure = SliderValue(_exposure);
    s.saturation = SliderValue(_saturation);
    s.vibrance = SliderValue(_vibrance);
    s.softHighlights = _softHighlightsCheck->GetValue();
    return s;
}

void HousePreviewExportOptionsDialog::LookToControls(const VideoShowcaseSettings& look)
{
    _updatingControls = true;
    SetSlider(_glowStrength, look.glowStrength);
    SetSlider(_glowSize, look.glowSize);
    SetSlider(_glowThreshold, look.glowThreshold);
    SetSlider(_exposure, look.exposure);
    SetSlider(_saturation, look.saturation);
    SetSlider(_vibrance, look.vibrance);
    _softHighlightsCheck->SetValue(look.softHighlights);
    _updatingControls = false;
}

void HousePreviewExportOptionsDialog::UpdateValueLabels()
{
    for (LookSlider* s : { &_glowStrength, &_glowSize, &_glowThreshold, &_exposure, &_saturation, &_vibrance, &_lightScale, &_background }) {
        s->value->SetLabel(wxString::Format(s->format, SliderValue(*s)));
    }
}

void HousePreviewExportOptionsDialog::UpdateLookEnables()
{
    bool on = _showcaseCheck->GetValue();
    _presetChoice->Enable(on);
    for (LookSlider* s : { &_glowStrength, &_glowSize, &_glowThreshold, &_exposure, &_saturation, &_vibrance }) {
        s->slider->Enable(on);
    }
    _softHighlightsCheck->Enable(on);
}

void HousePreviewExportOptionsDialog::OnPresetChoice(wxCommandEvent& event)
{
    int idx = _presetChoice->GetSelection();
    auto const& presets = LookPresets();
    if (idx < 0 || (size_t)idx >= presets.size()) {
        return;
    }
    LookToControls(presets[idx].look);
    UpdateValueLabels();
    ScheduleUpdate(false);
}

void HousePreviewExportOptionsDialog::OnLookChanged(wxCommandEvent& event)
{
    if (_updatingControls) {
        return;
    }
    if (event.GetEventObject() != _showcaseCheck) {
        _presetChoice->SetSelection((int)LookPresets().size()); // Custom
    }
    UpdateLookEnables();
    UpdateValueLabels();
    ScheduleUpdate(false);
}

void HousePreviewExportOptionsDialog::OnFrameSettingChanged(wxCommandEvent& event)
{
    UpdateValueLabels();
    ScheduleUpdate(true);
}

void HousePreviewExportOptionsDialog::OnTimeChanged(wxCommandEvent& event)
{
    UpdateTimeLabel();
    ScheduleUpdate(true);
}

void HousePreviewExportOptionsDialog::ScheduleUpdate(bool grab)
{
    _grabPending = _grabPending || grab;
    if (!_updateTimer.IsRunning()) {
        _updateTimer.StartOnce(UPDATE_INTERVAL_MS);
    }
}

void HousePreviewExportOptionsDialog::OnUpdateTimer(wxTimerEvent& event)
{
    if (_grabPending) {
        _grabPending = false;
        GrabFrame();
    }
    UpdatePreview();
}

void HousePreviewExportOptionsDialog::UpdateTimeLabel()
{
    long ms = (long)_timeSlider->GetValue() * _frameTimeMs;
    _timeLabel->SetLabel(wxString::Format("%ld:%02ld.%02ld", ms / 60000, (ms / 1000) % 60, (ms % 1000) / 10));
}

void HousePreviewExportOptionsDialog::GrabFrame()
{
    _grabbedFrame.clear();
    _grabbedWidth = _grabbedHeight = 0;
    _grabProblem.clear();
    if (!_grabber) {
        return;
    }
    int bg = _background.slider->IsEnabled() ? (int)SliderValue(_background) : -1;
    if (!_grabber(_timeSlider->GetValue(), SliderValue(_lightScale), bg, _grabbedFrame, _grabbedWidth, _grabbedHeight, _grabProblem)) {
        _grabbedFrame.clear();
        _grabbedWidth = _grabbedHeight = 0;
    }
}

void HousePreviewExportOptionsDialog::UpdatePreview()
{
    if (_grabbedFrame.empty() || _grabbedWidth <= 0 || _grabbedHeight <= 0 ||
        _grabbedFrame.size() < (size_t)_grabbedWidth * _grabbedHeight * 3) {
        wxString note;
        if (!_grabProblem.empty()) {
            note = wxString::FromUTF8(_grabProblem);
        } else if (_grabber) {
            note = _("No frame to preview (open and render a sequence first).");
        }
        _previewNote->SetLabel(note);
        _previewNote->Wrap(_previewW);
        _previewBitmap->SetBitmap(wxBitmap(_previewW, _previewH));
        return;
    }
    wxImage img(_grabbedWidth, _grabbedHeight, false);
    std::memcpy(img.GetData(), _grabbedFrame.data(), (size_t)_grabbedWidth * _grabbedHeight * 3);

    VideoShowcase showcase;
    showcase.SetSettings(LookFromControls());
    showcase.Process(img.GetData(), _grabbedWidth, _grabbedHeight);

    int maxW = _previewW;
    int maxH = _previewH;
    // In the display's own pixels, so it isn't stretched on a high-DPI Mac.
    const double displayScale = GetContentScaleFactor();
    maxW = (int)std::lround(maxW * displayScale);
    maxH = (int)std::lround(maxH * displayScale);
    double k = std::min((double)maxW / _grabbedWidth, (double)maxH / _grabbedHeight);
    int pw = std::max(1, (int)(_grabbedWidth * k));
    int ph = std::max(1, (int)(_grabbedHeight * k));
    img.Rescale(pw, ph, wxIMAGE_QUALITY_HIGH);

    // Letterbox into the fixed-size preview so the dialog layout doesn't jump.
    wxImage framed(maxW, maxH, true);
    framed.Paste(img, (maxW - pw) / 2, (maxH - ph) / 2);
    _previewBitmap->SetBitmap(wxBitmap(framed, wxBITMAP_SCREEN_DEPTH, displayScale));
    _previewNote->SetLabel(wxString::Format(_("Frame %d x %d"), _grabbedWidth, _grabbedHeight));
}

void HousePreviewExportOptionsDialog::LoadSettings()
{
    auto* config = GetXLightsConfig();
    _updatingControls = true;
    _showcaseCheck->SetValue(config->ReadBool(SHOWCASE_KEY, false));
    _glowStrength.slider->SetValue((int)config->Read(GLOW_STRENGTH_KEY, (long)_glowStrength.slider->GetValue()));
    _glowSize.slider->SetValue((int)config->Read(GLOW_SIZE_KEY, (long)_glowSize.slider->GetValue()));
    _glowThreshold.slider->SetValue((int)config->Read(GLOW_THRESHOLD_KEY, (long)_glowThreshold.slider->GetValue()));
    _exposure.slider->SetValue((int)config->Read(EXPOSURE_KEY, (long)_exposure.slider->GetValue()));
    _saturation.slider->SetValue((int)config->Read(SATURATION_KEY, (long)_saturation.slider->GetValue()));
    _vibrance.slider->SetValue((int)config->Read(VIBRANCE_KEY, (long)_vibrance.slider->GetValue()));
    _softHighlightsCheck->SetValue(config->ReadBool(SOFT_HIGHLIGHTS_KEY, true));
    _lightScale.slider->SetValue((int)config->Read(LIGHT_SCALE_KEY, (long)_lightScale.slider->GetValue()));
    _rangeChoice->SetSelection((int)config->Read(RANGE_KEY, 0L) == 1 ? 1 : 0);
    _updatingControls = false;

    // Show the preset name when the saved values are exactly one of them.
    VideoShowcaseSettings cur = LookFromControls();
    int sel = (int)LookPresets().size();
    for (size_t i = 0; i < LookPresets().size(); ++i) {
        const auto& p = LookPresets()[i].look;
        auto same = [](float a, float b) { return std::fabs(a - b) < 0.005f; };
        if (same(p.glowStrength, cur.glowStrength) && same(p.glowSize, cur.glowSize) && same(p.glowThreshold, cur.glowThreshold) &&
            same(p.exposure, cur.exposure) && same(p.saturation, cur.saturation) && same(p.vibrance, cur.vibrance) &&
            p.softHighlights == cur.softHighlights) {
            sel = (int)i;
            break;
        }
    }
    _presetChoice->SetSelection(sel);
}

void HousePreviewExportOptionsDialog::SaveSettings() const
{
    auto* config = GetXLightsConfig();
    config->Write(LAST_EXPORT_WIDTH_KEY, GetExportWidth());
    config->Write(LAST_EXPORT_HEIGHT_KEY, GetExportHeight());
    config->Write(SHOWCASE_KEY, _showcaseCheck->GetValue());
    config->Write(GLOW_STRENGTH_KEY, (long)_glowStrength.slider->GetValue());
    config->Write(GLOW_SIZE_KEY, (long)_glowSize.slider->GetValue());
    config->Write(GLOW_THRESHOLD_KEY, (long)_glowThreshold.slider->GetValue());
    config->Write(EXPOSURE_KEY, (long)_exposure.slider->GetValue());
    config->Write(SATURATION_KEY, (long)_saturation.slider->GetValue());
    config->Write(VIBRANCE_KEY, (long)_vibrance.slider->GetValue());
    config->Write(SOFT_HIGHLIGHTS_KEY, _softHighlightsCheck->GetValue());
    config->Write(LIGHT_SCALE_KEY, (long)_lightScale.slider->GetValue());
    config->Write(RANGE_KEY, (long)_rangeChoice->GetSelection());
}

void HousePreviewExportOptionsDialog::OnResolutionChoice(wxCommandEvent& event)
{
    int idx = _resolutionChoice->GetSelection();
    if (idx < 0 || (size_t)idx >= _presets.size()) {
        return;
    }
    auto const& preset = _presets[idx];
    bool isCustom = preset.width == CUSTOM_RESOLUTION_INDEX_SENTINEL;
    _widthSpin->Enable(isCustom);
    _heightSpin->Enable(isCustom);
    if (!isCustom) {
        _widthSpin->SetValue(preset.width);
        _heightSpin->SetValue(preset.height);
    }
}

void HousePreviewExportOptionsDialog::EndModal(int retCode)
{
    // However it closes, no preview frame may be drawn once it has.
    _updateTimer.Stop();
    _grabPending = false;
    wxDialog::EndModal(retCode);
}

void HousePreviewExportOptionsDialog::OnOk(wxCommandEvent& event)
{
    SaveSettings();
    EndModal(wxID_OK);
}

int HousePreviewExportOptionsDialog::GetExportWidth() const
{
    return _widthSpin->GetValue();
}

int HousePreviewExportOptionsDialog::GetExportHeight() const
{
    return _heightSpin->GetValue();
}

HousePreviewExportOptions HousePreviewExportOptionsDialog::GetOptions() const
{
    HousePreviewExportOptions o;
    o.width = GetExportWidth();
    o.height = GetExportHeight();
    o.look = LookFromControls();
    o.limitedRange = _rangeChoice->GetSelection() != 1;
    o.lightScale = SliderValue(_lightScale);
    o.backgroundBrightness = _background.slider->IsEnabled() ? (int)SliderValue(_background) : -1;
    return o;
}
