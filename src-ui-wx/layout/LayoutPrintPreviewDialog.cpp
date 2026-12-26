/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LayoutPrintPreviewDialog.h"

#include <algorithm>
#include <cmath>
#include <tuple>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/clrpicker.h>
#include <wx/dcmemory.h>
#include <wx/event.h>
#include <wx/panel.h>
#include <wx/print.h>
#include <wx/scrolwin.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/statbmp.h>

#include "layout/ModelPreview.h"
#include "model/ModelEditorLayout.h"
#include "preferences/PreferencesLayout.h"
#include "settings/XLightsConfigAdapter.h"
#include "shared/utils/wxUtilities.h"
#include "utils/NodeLabelLayout.h"
#include "xLightsMain.h"

#include <log.h>

namespace
{
    constexpr int CUSTOM_RESOLUTION_INDEX_SENTINEL = -1;
    const char* const LAST_WIDTH_KEY = "LayoutPrintPreviewLastWidth";
    const char* const LAST_HEIGHT_KEY = "LayoutPrintPreviewLastHeight";
    // Replaces LayoutPrintPreviewLabelSize, which was in capture pixels.
    const char* const LABEL_SIZE_KEY = "LayoutPrintPreviewLabelPoints";
    const char* const LABEL_COLOR_KEY = "LayoutPrintPreviewLabelColor";
    // Reuses the keys the Layout tab's own Show Names/Show Start Channel
    // checkboxes used to write before they were removed in favor of this
    // dialog's controls -- this dialog is now their sole owner.
    const char* const SHOW_NAMES_KEY = "LayoutShowNames";
    const char* const SHOW_INFO_KEY = "LayoutShowStartChannel";
    constexpr int DEFAULT_LABEL_POINTS = 8;
    // Label points are true to size when the page's long side prints 10 inches
    // long (Letter or A4 landscape).
    constexpr double NOMINAL_PAGE_INCHES = 10.0;
    // Pages with labels are composed at least this big (300 dpi) so the text
    // prints sharp even from a small capture.
    constexpr int MIN_PAGE_LONG_SIDE = 3000;
    // Rendering the layout again can take a while, so wait until typing stops.
    constexpr int REFRESH_DELAY_MS = 400;

    wxRect scaledRect(int srcWidth, int srcHeight, int dstWidth, int dstHeight)
    {
        wxRect r;
        float srcAspectRatio = float(srcWidth) / srcHeight;
        float dstAspectRatio = float(dstWidth) / dstHeight;

        if (srcAspectRatio > dstAspectRatio) {
            r.SetWidth(dstWidth);
            r.SetHeight(int(dstWidth / srcAspectRatio));
            r.SetTopLeft(wxPoint(0, (dstHeight - r.GetHeight()) / 2));
        } else {
            r.SetHeight(dstHeight);
            r.SetWidth(int(dstHeight * srcAspectRatio));
            r.SetTopLeft(wxPoint((dstWidth - r.GetWidth()) / 2, 0));
        }
        return r;
    }

    // Crops away uniform-background margin around the actual content, in
    // place. Reusing the live canvas means the capture includes whatever
    // pan/zoom margin the user happens to have set up for comfortable
    // editing -- this trims that back down to just the layout. Background
    // color is sampled from the top-left corner pixel (assumed empty); a
    // small tolerance absorbs anti-aliasing noise along edges. No-ops if the
    // whole image is uniform (nothing to trim) or the sampled corner isn't
    // actually background (unusual layouts where content reaches a corner).
    // Returns the trimmed image's offset in the original.
    wxPoint TrimImageToContent(wxImage& img)
    {
        if (!img.IsOk()) {
            return wxPoint(0, 0);
        }
        const int w = img.GetWidth();
        const int h = img.GetHeight();
        if (w < 8 || h < 8) {
            return wxPoint(0, 0);
        }

        unsigned char* data = img.GetData();
        const unsigned char bgR = data[0], bgG = data[1], bgB = data[2];
        constexpr int THRESHOLD = 12;
        auto differs = [&](int x, int y) {
            const unsigned char* p = data + (size_t(y) * w + x) * 3;
            return std::abs(p[0] - bgR) > THRESHOLD || std::abs(p[1] - bgG) > THRESHOLD || std::abs(p[2] - bgB) > THRESHOLD;
        };

        int top = -1, bottom = -1, left = -1, right = -1;
        for (int y = 0; y < h && top < 0; ++y) {
            for (int x = 0; x < w; ++x) {
                if (differs(x, y)) { top = y; break; }
            }
        }
        if (top < 0) {
            return wxPoint(0, 0); // uniform image, nothing to trim
        }
        for (int y = h - 1; y >= 0 && bottom < 0; --y) {
            for (int x = 0; x < w; ++x) {
                if (differs(x, y)) { bottom = y; break; }
            }
        }
        for (int x = 0; x < w && left < 0; ++x) {
            for (int y = 0; y < h; ++y) {
                if (differs(x, y)) { left = x; break; }
            }
        }
        for (int x = w - 1; x >= 0 && right < 0; --x) {
            for (int y = 0; y < h; ++y) {
                if (differs(x, y)) { right = x; break; }
            }
        }

        // Padding so trimmed content isn't flush against the new edge.
        const int padX = std::max(4, (right - left) / 40);
        const int padY = std::max(4, (bottom - top) / 40);
        left = std::max(0, left - padX);
        top = std::max(0, top - padY);
        right = std::min(w - 1, right + padX);
        bottom = std::min(h - 1, bottom + padY);

        const int newW = right - left + 1;
        const int newH = bottom - top + 1;
        if (newW < w || newH < h) {
            img = img.GetSubImage(wxRect(left, top, newW, newH));
            return wxPoint(left, top);
        }
        return wxPoint(0, 0);
    }

    // GrabImage()'s own size-scaling only reliably renders at a size that
    // differs from the canvas's actual current widget size once that size has
    // taken effect -- the render viewport is driven off the widget's own
    // mWindowWidth/mWindowHeight, not the requested FBO size. Grow the canvas
    // to the exact target size, grab, then shrink it back to restoreSize. Same
    // workaround xLightsFrame::ExportVideoPreview uses for the House Preview
    // pane (issue #3763); also pins min/max size during the resize, matching
    // that function's defensive comment: a stray Layout() pass during the
    // wxYield() below (e.g. from an unrelated event) would otherwise snap the
    // canvas straight back to its normal sizer-driven size mid-capture.
    wxImage* GrabPreviewImage(ModelPreview* canvas, const wxSize& captureSize, const wxSize& restoreSize, glm::mat4& projView)
    {
        if (canvas == nullptr || captureSize.GetWidth() <= 0 || captureSize.GetHeight() <= 0) {
            return nullptr;
        }
        // Drawing converts the 2D view to the size it draws at. Put the camera back afterwards rather
        // than have it converted back.
        if (!canvas->Is3D()) {
            canvas->Fit2DViewToWindow();
        }
        const PreviewCamera originalCamera = canvas->GetActiveCamera();
        wxSize originalMin = canvas->GetMinSize();
        wxSize originalMax = canvas->GetMaxSize();
        canvas->SetMinSize(captureSize);
        canvas->SetMaxSize(captureSize);
        canvas->SetSize(captureSize);
        wxYield();
        const bool viewCube = canvas->GetShowViewCube();
        canvas->SetShowViewCube(false);
        wxImage* img = canvas->GrabImage(wxSize(canvas->getWidth(), canvas->getHeight()));
        canvas->SetShowViewCube(viewCube);
        projView = canvas->GetProjViewMatrix(); // before the restore below redraws at another size
        canvas->SetActiveCamera(originalCamera);
        canvas->SetMinSize(originalMin);
        canvas->SetMaxSize(originalMax);
        canvas->SetSize(restoreSize);
        return img;
    }

    // Where a model's lights land in an image rendered with projView.
    std::vector<std::pair<float, float>> ProjectModel(Model* m, const glm::mat4& projView, bool is3d, float imgW, float imgH)
    {
        std::vector<std::pair<float, float>> res;
        auto add = [&](float x, float y, float z) {
            const glm::vec4 p = projView * glm::vec4(x, y, z, 1.0f);
            if (p.w > 0.0f) {
                res.emplace_back((p.x / p.w + 1.0f) * imgW / 2.0f, (1.0f - p.y / p.w) * imgH / 2.0f);
            }
        };

        // Two- and three-point locations build the transform TranslatePoint uses here.
        m->GetModelScreenLocation().PrepareToDraw(is3d, false);
        std::vector<std::tuple<float, float, float>> coords;
        const uint32_t count = m->GetNodeCount();
        for (uint32_t n = 0; n < count; ++n) {
            coords.clear();
            m->GetNode3DScreenCoords((int)n, coords);
            for (auto [x, y, z] : coords) {
                m->GetModelScreenLocation().TranslatePoint(x, y, z);
                add(x, y, z);
            }
        }

        // DMX fixtures draw a body, not their nodes, which can all share one spot.
        const bool spread = std::any_of(res.begin(), res.end(), [&res](const auto& p) {
            return std::abs(p.first - res.front().first) > 1.0f || std::abs(p.second - res.front().second) > 1.0f;
        });
        if (!spread) {
            res.clear();
            constexpr int STEPS = 8;
            for (int i = 0; i <= STEPS; ++i) {
                for (int j = 0; j <= STEPS; ++j) {
                    add(m->GetLeft() + (m->GetRight() - m->GetLeft()) * i / STEPS,
                        m->GetBottom() + (m->GetTop() - m->GetBottom()) * j / STEPS, m->GetDcenterPos());
                }
            }
        }
        return res;
    }

    std::string ModelInfo(Model* m, OutputManager* om)
    {
        const std::string controller = m->GetControllerName();
        if (controller.empty() || controller == "No Controller") {
            return m->GetStartChannelInDisplayFormat(om);
        }
        const std::string ports = m->GetControllerConnectionPortRangeString();
        return ports.empty() ? controller : controller + ": " + ports;
    }

    // Prints exactly the page the dialog is previewing (issue #7370).
    class Printout : public wxPrintout
    {
    public:
        explicit Printout(const wxImage& page) : _page(page) {}

        bool OnPrintPage(int page) override
        {
            wxDC* dc = GetDC();
            if (dc == nullptr || !_page.IsOk()) {
                return false;
            }
            const wxRect rect = GetLogicalPageRect();
            const wxRect r = scaledRect(_page.GetWidth(), _page.GetHeight(), rect.GetWidth(), rect.GetHeight());
            wxAffineMatrix2D mtx;
            mtx.Translate(rect.GetX() + r.GetX(), rect.GetY() + r.GetY());
            mtx.Scale(r.GetWidth() / double(_page.GetWidth()), r.GetHeight() / double(_page.GetHeight()));
            dc->SetTransformMatrix(mtx);
            dc->DrawBitmap(wxBitmap(_page), 0, 0);
            return true;
        }

    private:
        wxImage _page;
    };
}

LayoutPrintPreviewDialog::LayoutPrintPreviewDialog(wxWindow* parent, xLightsFrame* xlights, ModelPreview* liveCanvas,
                                                     const std::string& initialLayoutGroup,
                                                     int currentPreviewWidth, int currentPreviewHeight) :
    wxDialog(parent, wxID_ANY, _("Print Layout"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _xlights(xlights),
    _previewCanvas(liveCanvas)
{
    // Cheap insurance against any in-flight model-list reload not yet
    // reflected in xlights->PreviewModels/AllModels -- matches the pattern in
    // xLightsFrame::ExportVideoPreview ("Ensure all pending work is done
    // before we do anything"). Only needed once, not on every refresh.
    xlights->DoAllWork();

    _presets.push_back({ wxString::Format(_("Same as Layout tab (%d x %d)"), currentPreviewWidth, currentPreviewHeight), currentPreviewWidth, currentPreviewHeight });
    _presets.push_back({ "1280 x 720 (HD)", 1280, 720 });
    _presets.push_back({ "1920 x 1080 (Full HD)", 1920, 1080 });
    _presets.push_back({ "2560 x 1440 (QHD)", 2560, 1440 });
    _presets.push_back({ "3840 x 2160 (4K UHD)", 3840, 2160 });
    _presets.push_back({ _("Custom"), CUSTOM_RESOLUTION_INDEX_SENTINEL, CUSTOM_RESOLUTION_INDEX_SENTINEL });

    auto* options = new wxPanel(this, wxID_ANY);

    _groupChoice = new wxChoice(options, wxID_ANY);
    PopulateGroupChoice(initialLayoutGroup);
    _groupChoice->SetToolTip(_("Choose one preview to print, or \"All Models\" for the whole layout."));

    _resolutionChoice = new wxChoice(options, wxID_ANY);
    for (auto const& preset : _presets) {
        _resolutionChoice->Append(preset.label);
    }
    _resolutionChoice->SetToolTip(_("The size of the picture in pixels. It is scaled to fit the paper."));

    const wxSize spinSize = wxSize(FromDIP(80), -1);
    _widthSpin = new wxSpinCtrl(options, wxID_ANY, wxEmptyString, wxDefaultPosition, spinSize, wxSP_ARROW_KEYS, 16, 7680, currentPreviewWidth);
    _heightSpin = new wxSpinCtrl(options, wxID_ANY, wxEmptyString, wxDefaultPosition, spinSize, wxSP_ARROW_KEYS, 16, 4320, currentPreviewHeight);
    ModelEditorLayout::ConfirmOnEnter(_widthSpin);
    ModelEditorLayout::ConfirmOnEnter(_heightSpin);

    auto* config = GetXLightsConfig();
    _originalShowNames = config->ReadBool(SHOW_NAMES_KEY, false);
    _originalShowInfo = config->ReadBool(SHOW_INFO_KEY, false);
    _originalGroup = initialLayoutGroup;
    _originalSize = _previewCanvas->GetSize();
    _originalMinSize = _previewCanvas->GetMinSize();
    _originalMaxSize = _previewCanvas->GetMaxSize();

    int lastWidth = (int)config->Read(LAST_WIDTH_KEY, -1L);
    int lastHeight = (int)config->Read(LAST_HEIGHT_KEY, -1L);

    int initialSelection = 0;
    int initialWidth = currentPreviewWidth;
    int initialHeight = currentPreviewHeight;
    if (lastWidth > 0 && lastHeight > 0) {
        initialWidth = lastWidth;
        initialHeight = lastHeight;
        bool matchedPreset = false;
        for (size_t i = 0; i < _presets.size(); ++i) {
            if (_presets[i].width == lastWidth && _presets[i].height == lastHeight) {
                initialSelection = (int)i;
                matchedPreset = true;
                break;
            }
        }
        if (!matchedPreset) {
            initialSelection = (int)_presets.size() - 1;
        }
    }
    _resolutionChoice->SetSelection(initialSelection);
    _widthSpin->SetValue(initialWidth);
    _heightSpin->SetValue(initialHeight);
    bool isCustom = _presets[initialSelection].width == CUSTOM_RESOLUTION_INDEX_SENTINEL;
    _widthSpin->Enable(isCustom);
    _heightSpin->Enable(isCustom);

    _showNamesCheck = new wxCheckBox(options, wxID_ANY, _("Show model names"));
    _showNamesCheck->SetValue(_originalShowNames);

    _showInfoCheck = new wxCheckBox(options, wxID_ANY, _("Show controllers and ports"));
    _showInfoCheck->SetToolTip(_("Models without a controller show their start channel."));
    _showInfoCheck->SetValue(_originalShowInfo);

    _labelSizeSpin = new wxSpinCtrl(options, wxID_ANY, wxEmptyString, wxDefaultPosition, spinSize, wxSP_ARROW_KEYS, 4, 72,
                                     (int)config->Read(LABEL_SIZE_KEY, (long)DEFAULT_LABEL_POINTS));
    _labelSizeSpin->SetToolTip(_("Text size in points when printed on Letter or A4 paper."));
    ModelEditorLayout::ConfirmOnEnter(_labelSizeSpin);

    wxString colorStr = wxBLACK->GetAsString(wxC2S_HTML_SYNTAX);
    config->Read(LABEL_COLOR_KEY, &colorStr, colorStr);
    wxColour initialLabelColor;
    initialLabelColor.Set(colorStr);
    // Invert starts on, so the paper is white. White was also the old default,
    // saved whether or not the user had picked it.
    if (!initialLabelColor.IsOk() || initialLabelColor == *wxWHITE) {
        initialLabelColor = *wxBLACK;
    }
    _labelColorPicker = new wxColourPickerCtrl(options, wxID_ANY, initialLabelColor);

    _invertCheck = new wxCheckBox(options, wxID_ANY, _("White background (saves ink)"));
    _invertCheck->SetToolTip(_("Prints the colors inverted, so that the black background becomes white."));
    _invertCheck->SetValue(true);

    PreferencesLayout layout(options);
    layout.AddHeading(_("Picture"));
    layout.AddRow(_("Preview"), _groupChoice);
    layout.AddRow(_("Resolution"), _resolutionChoice);
    layout.AddRow(_("Width"), _widthSpin);
    layout.AddRow(_("Height"), _heightSpin);
    layout.AddCheckBox(_invertCheck);
    layout.AddHeading(_("Labels"));
    layout.AddCheckBox(_showNamesCheck);
    layout.AddCheckBox(_showInfoCheck);
    layout.AddRow(_("Text size"), _labelSizeSpin);
    layout.AddRow(_("Text color"), _labelColorPicker);
    layout.Finish();
    // A long preview name must not push the page off the window.
    _groupChoice->SetMinSize(wxSize(std::min(_groupChoice->GetMinSize().x, FromDIP(250)), -1));

    _canvas = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_SUNKEN);
    _canvas->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_APPWORKSPACE));
    _canvas->SetMinSize(FromDIP(wxSize(240, 240)));
    _bitmapCtrl = new wxStaticBitmap(_canvas, wxID_ANY, wxBitmap());
    wxBoxSizer* canvasSizer = new wxBoxSizer(wxVERTICAL);
    canvasSizer->AddStretchSpacer();
    canvasSizer->Add(_bitmapCtrl, 0, wxALIGN_CENTER_HORIZONTAL | wxALL, FromDIP(10));
    canvasSizer->AddStretchSpacer();
    _canvas->SetSizer(canvasSizer);
    _canvas->SetScrollRate(20, 20);

    auto* columns = new wxBoxSizer(wxHORIZONTAL);
    columns->Add(options, 0, wxEXPAND);
    columns->Add(_canvas, 1, wxEXPAND | wxTOP | wxRIGHT | wxBOTTOM, FromDIP(10));

    auto* buttonSizer = new wxStdDialogButtonSizer();
    auto* printButton = new wxButton(this, wxID_PRINT, _("Print..."));
    buttonSizer->SetAffirmativeButton(printButton);
    buttonSizer->SetCancelButton(new wxButton(this, wxID_CANCEL, _("Close")));
    buttonSizer->Realize();
    printButton->SetDefault();

    auto* mainSizer = new wxBoxSizer(wxVERTICAL);
    mainSizer->Add(columns, 1, wxEXPAND);
    mainSizer->Add(buttonSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(10));
    SetSizer(mainSizer);
    mainSizer->SetSizeHints(this);
    SetSize(FromDIP(wxSize(1000, 700)));
    ModelEditorLayout::LimitToScreen(this);
    CentreOnParent();
    EnableLabelOptions();

    _groupChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { RefreshPreview(); });
    _resolutionChoice->Bind(wxEVT_CHOICE, &LayoutPrintPreviewDialog::OnResolutionChoice, this);
    _widthSpin->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { _refreshTimer.StartOnce(REFRESH_DELAY_MS); });
    _widthSpin->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { _refreshTimer.StartOnce(REFRESH_DELAY_MS); });
    _heightSpin->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { _refreshTimer.StartOnce(REFRESH_DELAY_MS); });
    _heightSpin->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { _refreshTimer.StartOnce(REFRESH_DELAY_MS); });
    _refreshTimer.Bind(wxEVT_TIMER, [this](wxTimerEvent&) { RefreshPreview(); });
    _showNamesCheck->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { EnableLabelOptions(); ComposePage(); });
    _showInfoCheck->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { EnableLabelOptions(); ComposePage(); });
    _labelSizeSpin->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { ComposePage(); });
    _labelSizeSpin->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { ComposePage(); });
    _labelColorPicker->Bind(wxEVT_COLOURPICKER_CHANGED, [this](wxColourPickerEvent&) { ComposePage(); });
    _invertCheck->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { OnInvertChanged(); });
    printButton->Bind(wxEVT_BUTTON, &LayoutPrintPreviewDialog::OnPrint, this);
    _canvas->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) { event.Skip(); UpdateDisplayBitmap(); });
    _xlights->Bind(wxEVT_ACTIVATE, &LayoutPrintPreviewDialog::OnOwnerActivate, this);

    RefreshPreview();
}

LayoutPrintPreviewDialog::~LayoutPrintPreviewDialog()
{
    _xlights->Unbind(wxEVT_ACTIVATE, &LayoutPrintPreviewDialog::OnOwnerActivate, this);

    auto* config = GetXLightsConfig();
    config->Write(LAST_WIDTH_KEY, GetPreviewWidth());
    config->Write(LAST_HEIGHT_KEY, GetPreviewHeight());
    config->Write(LABEL_SIZE_KEY, (long)_labelSizeSpin->GetValue());
    config->Write(LABEL_COLOR_KEY, _labelColorPicker->GetColour().GetAsString(wxC2S_HTML_SYNTAX));
    config->Write(SHOW_NAMES_KEY, (bool)_showNamesCheck->GetValue());
    config->Write(SHOW_INFO_KEY, (bool)_showInfoCheck->GetValue());

    if (_previewCanvas != nullptr) {
        _previewCanvas->SetActiveLayoutGroup(_originalGroup);
        _previewCanvas->SetMinSize(_originalMinSize);
        _previewCanvas->SetMaxSize(_originalMaxSize);
        _previewCanvas->SetSize(_originalSize);
        _previewCanvas->Refresh();
    }
}

void LayoutPrintPreviewDialog::PopulateGroupChoice(const std::string& initialLayoutGroup)
{
    _groupChoice->Append("Default");
    _groupChoice->Append("All Models");
    _groupChoice->Append("Unassigned");
    for (const auto& [name, grp] : _xlights->LayoutGroups) {
        _groupChoice->Append(name);
    }
    int sel = _groupChoice->FindString(initialLayoutGroup);
    _groupChoice->SetSelection(sel >= 0 ? sel : 1 /* All Models */);
}

std::string LayoutPrintPreviewDialog::GetSelectedGroupName() const
{
    return _groupChoice->GetStringSelection().ToStdString();
}

int LayoutPrintPreviewDialog::GetPreviewWidth() const
{
    return _widthSpin->GetValue();
}

int LayoutPrintPreviewDialog::GetPreviewHeight() const
{
    return _heightSpin->GetValue();
}

void LayoutPrintPreviewDialog::OnResolutionChoice(wxCommandEvent& event)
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
    RefreshPreview();
}

void LayoutPrintPreviewDialog::EnableLabelOptions()
{
    const bool labels = _showNamesCheck->GetValue() || _showInfoCheck->GetValue();
    _labelSizeSpin->Enable(labels);
    _labelColorPicker->Enable(labels);
}

void LayoutPrintPreviewDialog::RefreshPreview()
{
    _refreshTimer.Stop();
    if (_previewCanvas == nullptr) {
        return;
    }

    _previewCanvas->SetActiveLayoutGroup(GetSelectedGroupName());

    glm::mat4 projView(1.0f);
    wxImage* img = GrabPreviewImage(_previewCanvas, wxSize(GetPreviewWidth(), GetPreviewHeight()), _originalSize, projView);
    if (img == nullptr) {
        spdlog::warn("LayoutPrintPreviewDialog::RefreshPreview - problem grabbing preview image");
        return;
    }
    _capture = *img;
    delete img;

    const float w = _capture.GetWidth();
    const float h = _capture.GetHeight();
    const wxPoint trimmed = TrimImageToContent(_capture);

    _capturedModels.clear();
    for (Model* m : _previewCanvas->GetModels()) {
        CapturedModel cm;
        cm.labelled = m->GetDisplayAs() != DisplayAsType::SubModel;
        if (cm.labelled) {
            cm.name = m->GetName();
            cm.info = ModelInfo(m, _xlights->GetOutputManager());
        }
        cm.points = ProjectModel(m, projView, _previewCanvas->Is3D(), w, h);
        for (auto& [x, y] : cm.points) {
            x -= trimmed.x;
            y -= trimmed.y;
        }
        _capturedModels.push_back(std::move(cm));
    }
    ComposePage();
}

void LayoutPrintPreviewDialog::OnInvertChanged()
{
    // Don't leave a black or white label color the same as the new background.
    const bool invert = _invertCheck->GetValue();
    if (_labelColorPicker->GetColour() == (invert ? *wxWHITE : *wxBLACK)) {
        _labelColorPicker->SetColour(invert ? *wxBLACK : *wxWHITE);
    }
    ComposePage();
}

void LayoutPrintPreviewDialog::ComposePage()
{
    if (!_capture.IsOk()) {
        return;
    }
    const bool names = _showNamesCheck->GetValue();
    const bool info = _showInfoCheck->GetValue();

    wxImage page = _capture.Copy();
    if (_invertCheck->GetValue()) {
        InvertImageRGB(page);
    }
    if (!names && !info) {
        _page = page;
        UpdateDisplayBitmap();
        return;
    }

    const double scale = std::max(1.0, double(MIN_PAGE_LONG_SIDE) / std::max(page.GetWidth(), page.GetHeight()));
    if (scale > 1.0) {
        page.Rescale(std::max(1, int(std::lround(page.GetWidth() * scale))), std::max(1, int(std::lround(page.GetHeight() * scale))), wxIMAGE_QUALITY_BICUBIC);
    }

    const int textPx = std::max(6, int(std::lround(_labelSizeSpin->GetValue() / 72.0 * std::max(page.GetWidth(), page.GetHeight()) / NOMINAL_PAGE_INCHES)));

    // The capture is trimmed to the models, so leave the outer ones room for
    // their labels. Not around a background picture, which fills the image.
    int margin = 0;
    {
        const int w = page.GetWidth(), h = page.GetHeight();
        const int r = page.GetRed(0, 0), g = page.GetGreen(0, 0), b = page.GetBlue(0, 0);
        auto same = [&](int x, int y) {
            return std::abs(page.GetRed(x, y) - r) < 12 && std::abs(page.GetGreen(x, y) - g) < 12 && std::abs(page.GetBlue(x, y) - b) < 12;
        };
        if (same(w - 1, 0) && same(0, h - 1) && same(w - 1, h - 1)) {
            margin = textPx * 4;
            page.Resize(wxSize(w + margin * 2, h + margin * 2), wxPoint(margin, margin), r, g, b);
        }
    }

    wxBitmap bmp(page);
    {
        wxMemoryDC dc(bmp);
        const wxFont infoFont(wxSize(0, textPx), wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);
        const wxFont nameFont = infoFont.Bold();
        const int lineGap = std::max(1, textPx / 10);

        struct Line {
            wxString text;
            bool bold;
            wxSize size;
        };
        std::vector<std::vector<Line>> lines(_capturedModels.size());
        std::vector<xlnodelabels::ModelLabelInput> in(_capturedModels.size());
        for (size_t i = 0; i < _capturedModels.size(); ++i) {
            const CapturedModel& m = _capturedModels[i];
            in[i].points.reserve(m.points.size());
            for (const auto& [x, y] : m.points) {
                in[i].points.emplace_back(float(x * scale) + margin, float(y * scale) + margin);
            }
            if (!m.labelled) {
                continue;
            }
            if (names) {
                lines[i].push_back({ wxString::FromUTF8(m.name), true, {} });
            }
            if (info && !m.info.empty()) {
                lines[i].push_back({ wxString::FromUTF8(m.info), false, {} });
            }
            for (auto& line : lines[i]) {
                dc.SetFont(line.bold ? nameFont : infoFont);
                line.size = dc.GetTextExtent(line.text);
                in[i].width = std::max(in[i].width, float(line.size.GetWidth()));
                in[i].height += line.size.GetHeight() + (in[i].height > 0.0f ? lineGap : 0);
            }
        }

        const auto placed = xlnodelabels::PlaceModelLabels(in, page.GetWidth(), page.GetHeight(), textPx * 0.4f);

        const wxColour color = _labelColorPicker->GetColour();
        const wxColour halo = color.GetLuminance() < 0.5 ? *wxWHITE : *wxBLACK;

        dc.SetPen(wxPen(color, std::max(1, textPx / 16)));
        for (size_t i = 0; i < placed.size(); ++i) {
            const auto& p = placed[i];
            if (p.placed && p.leader) {
                const float x = std::clamp(p.anchorX, p.x, p.x + in[i].width);
                const float y = std::clamp(p.anchorY, p.y, p.y + in[i].height);
                dc.DrawLine(int(x), int(y), int(p.anchorX), int(p.anchorY));
            }
        }

        // A contrasting outline keeps text readable where it has to cross lights.
        const int outline = std::max(1, textPx / 10);
        dc.SetBackgroundMode(wxBRUSHSTYLE_TRANSPARENT);
        for (size_t i = 0; i < placed.size(); ++i) {
            if (!placed[i].placed) {
                continue;
            }
            int y = int(placed[i].y);
            for (const auto& line : lines[i]) {
                const int x = int(placed[i].x + (in[i].width - line.size.GetWidth()) / 2.0f);
                dc.SetFont(line.bold ? nameFont : infoFont);
                dc.SetTextForeground(halo);
                for (int dx = -1; dx <= 1; ++dx) {
                    for (int dy = -1; dy <= 1; ++dy) {
                        if (dx != 0 || dy != 0) {
                            dc.DrawText(line.text, x + dx * outline, y + dy * outline);
                        }
                    }
                }
                dc.SetTextForeground(color);
                dc.DrawText(line.text, x, y);
                y += line.size.GetHeight() + lineGap;
            }
        }
    }
    _page = bmp.ConvertToImage();
    UpdateDisplayBitmap();
}

void LayoutPrintPreviewDialog::UpdateDisplayBitmap()
{
    if (!_page.IsOk()) {
        return;
    }

    // Show a scaled copy: the full-size bitmap would become the scrolled
    // window's minimum size and push the buttons off the dialog.
    // Fill the scrolled area's current viewport, as the print fills the paper.
    wxSize avail = _canvas->GetClientSize();
    int maxW = std::max(FromDIP(100), avail.GetWidth() - 2 * FromDIP(10));
    int maxH = std::max(FromDIP(100), avail.GetHeight() - 2 * FromDIP(10));

    wxImage displayImg = _page;
    const double scale = std::min(double(maxW) / displayImg.GetWidth(), double(maxH) / displayImg.GetHeight());
    displayImg.Rescale(std::max(1, int(displayImg.GetWidth() * scale)), std::max(1, int(displayImg.GetHeight() * scale)),
                       scale < 1.0 ? wxIMAGE_QUALITY_BOX_AVERAGE : wxIMAGE_QUALITY_BILINEAR);
    _bitmapCtrl->SetBitmap(wxBitmap(displayImg));
    _canvas->SetVirtualSize(_bitmapCtrl->GetBitmap().GetSize());
    _canvas->FitInside();
    _canvas->Layout();
    _canvas->Refresh();
}

void LayoutPrintPreviewDialog::OnOwnerActivate(wxActivateEvent& event)
{
    event.Skip();
    if (event.GetActive() && IsShown()) {
        Raise();
    }
}

void LayoutPrintPreviewDialog::OnPrint(wxCommandEvent& event)
{
    // On macOS a click on a button leaves the focus in a number box, which has then not reported its new number.
    for (auto* box : { _widthSpin, _heightSpin, _labelSizeSpin }) {
        ModelEditorLayout::ConfirmNumber(box);
    }
    if (_refreshTimer.IsRunning()) {
        RefreshPreview(); // print the size just typed
    }
    if (!_page.IsOk()) {
        DisplayError("Problem grabbing ModelPreview image for printing", this);
        return;
    }
    Printout printout(_page);

    static wxPrintDialogData printDialogData;
    printDialogData.GetPrintData().SetOrientation(_page.GetWidth() >= _page.GetHeight() ? wxLANDSCAPE : wxPORTRAIT);
    wxPrinter printer(&printDialogData);

    if (!printer.Print(this, &printout, true)) {
        if (wxPrinter::GetLastError() == wxPRINTER_ERROR) {
            DisplayError(wxString::Format("Problem printing. %d", wxPrinter::GetLastError()).ToStdString(), this);
        }
    } else {
        printDialogData = printer.GetPrintDialogData();
    }
}
