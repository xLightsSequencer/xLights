#include "AIImageDialog.h"

#include <wx/button.h>
#include <wx/dcbuffer.h>
#include <wx/dcgraph.h>
#include <wx/display.h>
#include <wx/filedlg.h>
#include <wx/mstream.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/utils.h>
#include "../media/ResizeImageDialog.h"

//#define BYPASS_GEMINI // set this to use a local image for testing local functions

// CropPanel implementation
wxBEGIN_EVENT_TABLE(CropPanel, wxPanel)
    EVT_PAINT(CropPanel::OnPaint)
    EVT_LEFT_DOWN(CropPanel::OnLeftDown)
    EVT_LEFT_UP(CropPanel::OnLeftUp)
    EVT_MOTION(CropPanel::OnMouseMove)
    EVT_SIZE(CropPanel::OnSize)
wxEND_EVENT_TABLE()

CropPanel::CropPanel(wxWindow* parent, wxWindowID id, const wxPoint& pos,
                     const wxSize& size,
                     long style,
                     const wxString& name)
    : wxPanel(parent, id, pos, size, style, name)
    , _isDragging(false)
    , _hasSelection(false)
    , _scaleFactor(1.0)
    , _offset(0, 0)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) {
        _isDragging = false;
        Refresh();
    });
}

void CropPanel::SetImage(const wxImage& image)
{
    _image = image;
    _hasSelection = false;
    _isDragging = false;
    
    FitImage();
    Refresh();
}

// Shows the whole image as large as the panel allows.
void CropPanel::FitImage()
{
    const wxSize panel = GetClientSize();
    if (!_image.IsOk() || panel.GetWidth() < 1 || panel.GetHeight() < 1) {
        return;
    }

    _scaleFactor = std::min((double)panel.GetWidth() / _image.GetWidth(), (double)panel.GetHeight() / _image.GetHeight());
    _shownSize = wxSize(std::max(1, (int)(_image.GetWidth() * _scaleFactor)), std::max(1, (int)(_image.GetHeight() * _scaleFactor)));
    _offset.x = (panel.GetWidth() - _shownSize.GetWidth()) / 2;
    _offset.y = (panel.GetHeight() - _shownSize.GetHeight()) / 2;

    const double pixels = GetContentScaleFactor();
    _bitmap = wxBitmap(_image.Scale(std::max(1, (int)(_shownSize.GetWidth() * pixels)), std::max(1, (int)(_shownSize.GetHeight() * pixels)), wxIMAGE_QUALITY_HIGH), -1, pixels);
}

void CropPanel::OnSize(wxSizeEvent& event)
{
    // Keep the marked part on the same part of the image.
    const double oldScale = _scaleFactor;
    const wxPoint oldOffset = _offset;
    FitImage();
    auto move = [&](wxPoint& point) {
        point.x = _offset.x + (int)std::lround((point.x - oldOffset.x) * _scaleFactor / oldScale);
        point.y = _offset.y + (int)std::lround((point.y - oldOffset.y) * _scaleFactor / oldScale);
    };
    move(_startPoint);
    move(_endPoint);
    Refresh();
    event.Skip();
}

void CropPanel::ClearSelection()
{
    _hasSelection = false;
    _isDragging = false;
    Refresh();
    
    if (OnSelectionChanged) {
        OnSelectionChanged(false);
    }
}

void CropPanel::OnPaint(wxPaintEvent& event)
{
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(GetBackgroundColour()));
    dc.Clear();
    if (!_bitmap.IsOk()) {
        return;
    }

    // Draw the image centered
    dc.DrawBitmap(_bitmap, _offset.x, _offset.y, false);
    
    // Draw selection rectangle if exists
    if (_hasSelection || _isDragging) {
        wxPoint topLeft(std::min(_startPoint.x, _endPoint.x), std::min(_startPoint.y, _endPoint.y));
        wxPoint bottomRight(std::max(_startPoint.x, _endPoint.x), std::max(_startPoint.y, _endPoint.y));
        
        // Darken what the crop removes. Only wxGCDC draws see-through on Windows.
        const wxRect selectionRect(topLeft, bottomRight);
        const wxRect shown(_offset, _shownSize);
        {
            wxGCDC gdc(dc);
            gdc.SetBrush(wxBrush(wxColour(0, 0, 0, 128)));
            gdc.SetPen(*wxTRANSPARENT_PEN);
            const int below = selectionRect.GetBottom() + 1;
            const int after = selectionRect.GetRight() + 1;
            gdc.DrawRectangle(shown.x, shown.y, shown.width, selectionRect.y - shown.y);
            gdc.DrawRectangle(shown.x, below, shown.width, std::max(0, shown.y + shown.height - below));
            gdc.DrawRectangle(shown.x, selectionRect.y, selectionRect.x - shown.x, selectionRect.height);
            gdc.DrawRectangle(after, selectionRect.y, std::max(0, shown.x + shown.width - after), selectionRect.height);
        }

        // Draw selection border
        dc.SetPen(wxPen(*wxWHITE, FromDIP(2), wxPENSTYLE_SOLID));
        dc.SetBrush(*wxTRANSPARENT_BRUSH);
        dc.DrawRectangle(selectionRect);
        
        // Draw dashed inner line
        dc.SetPen(wxPen(*wxBLACK, 1, wxPENSTYLE_SHORT_DASH));
        dc.DrawRectangle(selectionRect);
    }
}

void CropPanel::OnLeftDown(wxMouseEvent& event)
{
    wxPoint pos = event.GetPosition();
    
    // Adjust for offset and clamp to bitmap bounds
    _startPoint.x = std::max(_offset.x, std::min(pos.x, _offset.x + _shownSize.GetWidth()));
    _startPoint.y = std::max(_offset.y, std::min(pos.y, _offset.y + _shownSize.GetHeight()));
    _endPoint = _startPoint;
    _isDragging = true;
    _hasSelection = false;
    CaptureMouse();
    Refresh();
}

void CropPanel::OnLeftUp(wxMouseEvent& event)
{
    if (_isDragging) {
        _isDragging = false;
        
        // Check if we have a valid selection (width and height > threshold)
        wxPoint topLeft(std::min(_startPoint.x, _endPoint.x), std::min(_startPoint.y, _endPoint.y));
        wxPoint bottomRight(std::max(_startPoint.x, _endPoint.x), std::max(_startPoint.y, _endPoint.y));
        wxRect rect(topLeft, bottomRight);
        
        // If the selection is too small (likely a click), clear any existing selection
        const int minSelectionSize = FromDIP(5);
        if (rect.GetWidth() < minSelectionSize || rect.GetHeight() < minSelectionSize) {
            _hasSelection = false;
        } else {
            _hasSelection = true;
        }
        
        ReleaseMouse();
        Refresh();
        
        if (OnSelectionChanged) {
            OnSelectionChanged(_hasSelection);
        }
    }
}

void CropPanel::OnMouseMove(wxMouseEvent& event)
{
    if (_isDragging) {
        wxPoint pos = event.GetPosition();
        
        // Clamp to bitmap bounds
        _endPoint.x = std::max(_offset.x, std::min(pos.x, _offset.x + _shownSize.GetWidth()));
        _endPoint.y = std::max(_offset.y, std::min(pos.y, _offset.y + _shownSize.GetHeight()));
        
        Refresh();
    }
}

bool CropPanel::GetCropRect(wxRect& rect) const
{
    if (!_hasSelection) {
        return false;
    }
    
    wxPoint topLeft(std::min(_startPoint.x, _endPoint.x), std::min(_startPoint.y, _endPoint.y));
    wxPoint bottomRight(std::max(_startPoint.x, _endPoint.x), std::max(_startPoint.y, _endPoint.y));
    
    // Convert from screen coordinates to original image coordinates
    topLeft.x = (int)((topLeft.x - _offset.x) / _scaleFactor);
    topLeft.y = (int)((topLeft.y - _offset.y) / _scaleFactor);
    bottomRight.x = (int)((bottomRight.x - _offset.x) / _scaleFactor);
    bottomRight.y = (int)((bottomRight.y - _offset.y) / _scaleFactor);
    
    // The far edges are one past the last pixel, which GetSubImage() refuses.
    rect = wxRect(topLeft, bottomRight).Intersect(wxRect(_image.GetSize()));
    
    // Ensure we have a valid rectangle
    return rect.GetWidth() > 0 && rect.GetHeight() > 0;
}

#include "utils/CurlManager.h"
#include "../xLightsMain.h"
#include "../xLightsApp.h"
#include "../sequencer/MainSequencer.h"
#include "ai/aiBase.h"
#include "ai/ServiceManager.h"
#include "ai/PropertyGridBuilder.h"
#include "TempFileManager.h"
#include "UtilFunctions.h"
#include "shared/controls/DialogParts.h"
#include "shared/utils/wxUtilities.h"

#include <wx/propgrid/propgrid.h>

#include <log.h>


AIImageDialog::AIImageDialog(wxWindow* parent, aiBase* service, wxWindowID id) :
    wxDialog(parent, id, _("Generate Image"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    const int gap = FromDIP(10);
    const int smallGap = FromDIP(5);
#ifdef __WXOSX__
    const int labelAlign = wxALIGN_TOP | wxALIGN_RIGHT;
    const wxString colon = ":";
#else
    const int labelAlign = wxALIGN_TOP | wxALIGN_LEFT;
    const wxString colon;
#endif

    PromptBox = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(300, 70)), wxTE_MULTILINE);
    GenerateButton = new wxButton(this, wxID_ANY, _("Generate"));
    auto* rows = new wxFlexGridSizer(2, gap, gap);
    rows->AddGrowableCol(1);
    auto* promptRow = new wxBoxSizer(wxHORIZONTAL);
    promptRow->Add(PromptBox, 1, wxEXPAND);
    promptRow->Add(GenerateButton, 0, wxALIGN_BOTTOM | wxLEFT, gap);
    rows->Add(new wxStaticText(this, wxID_ANY, _("Prompt") + colon), 0, labelAlign);
    rows->Add(promptRow, 0, wxEXPAND);

    generator = service != nullptr ? service->createAIImageGenerator() : nullptr;
    if (generator != nullptr) {
        auto generatorProps = generator->GetProperties();
        if (!generatorProps.empty()) {
            aiBase::AIImageGenerator* gen = generator;
            auto* grid = new wxPropertyGrid(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                            wxPG_SPLITTER_AUTO_CENTER | wxPG_DEFAULT_STYLE);
            grid->SetPropertyAttributeAll(wxPG_BOOL_USE_CHECKBOX, true);
            PropertyGridBuilder::Append(grid, generatorProps);
            // Tall enough for every row, so none needs scrolling to.
            grid->SetMinSize(wxSize(FromDIP(200), (int)generatorProps.size() * (grid->GetRowHeight() + 1) + smallGap));
            grid->Bind(wxEVT_PG_CHANGED, [gen](wxPropertyGridEvent& e) {
                PropertyGridBuilder::Dispatch(e,
                    [gen](const std::string& id, bool v)               { gen->SetProperty(id, v); },
                    [gen](const std::string& id, int v)                { gen->SetProperty(id, v); },
                    [gen](const std::string& id, const std::string& v) { gen->SetProperty(id, v); });
            });
            rows->Add(new wxStaticText(this, wxID_ANY, _("Options") + colon), 0, labelAlign);
            rows->Add(grid, 0, wxEXPAND);
        }
    }

    ImagePanel = new wxPanel(this);
    cropPanel = new CropPanel(ImagePanel);
    cropPanel->SetMinSize(FromDIP(wxSize(240, 180)));
    auto* cropHelp = CreateHelpText(ImagePanel, _("To crop, drag over the part of the image to keep, then press Crop."));
    cropHelp->Wrap(FromDIP(400));
    SizeLabel = new wxStaticText(ImagePanel, wxID_ANY, wxEmptyString);
    ResizeButton = new wxButton(ImagePanel, wxID_ANY, _("Resize..."));
    CropButton = new wxButton(ImagePanel, wxID_ANY, _("Crop"));
    ResetButton = new wxButton(ImagePanel, wxID_ANY, _("Reset"));
    ResetButton->SetToolTip(_("Go back to the image as it was generated."));
    auto* tools = new wxBoxSizer(wxVERTICAL);
    tools->Add(SizeLabel);
    for (auto* button : { ResizeButton, CropButton, ResetButton }) {
        tools->Add(button, 0, wxEXPAND | wxTOP, smallGap);
    }
    auto* imageRow = new wxBoxSizer(wxHORIZONTAL);
    imageRow->Add(cropPanel, 1, wxEXPAND);
    imageRow->Add(tools, 0, wxLEFT, gap);
    auto* imageSizer = new wxBoxSizer(wxVERTICAL);
    imageSizer->Add(imageRow, 1, wxEXPAND);
    imageSizer->Add(cropHelp, 0, wxTOP, smallGap);
    ImagePanel->SetSizer(imageSizer);

    ErrorText = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
    ErrorText->SetMinSize(FromDIP(wxSize(300, 180)));

    auto* buttons = new wxStdDialogButtonSizer();
    SaveButton = new wxButton(this, wxID_ANY, _("Save..."));
    CloseButton = new wxButton(this, wxID_CANCEL, _("Close"));
    buttons->SetAffirmativeButton(SaveButton);
    buttons->SetCancelButton(CloseButton);
    buttons->Realize();

    MainSizer = new wxBoxSizer(wxVERTICAL);
    MainSizer->Add(rows, 0, wxEXPAND | wxALL, gap);
    MainSizer->Add(ImagePanel, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    MainSizer->Add(ErrorText, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    MainSizer->Add(CreateSeparatedSizer(buttons), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(MainSizer);

    GenerateButton->Bind(wxEVT_BUTTON, &AIImageDialog::OnGenerateButtonClick, this);
    ResizeButton->Bind(wxEVT_BUTTON, &AIImageDialog::OnResizeButtonClick, this);
    CropButton->Bind(wxEVT_BUTTON, &AIImageDialog::OnCropButtonClick, this);
    ResetButton->Bind(wxEVT_BUTTON, &AIImageDialog::OnResetButtonClick, this);
    SaveButton->Bind(wxEVT_BUTTON, &AIImageDialog::OnSaveButtonClicked, this);
    cropPanel->OnSelectionChanged = [this](bool hasSelection) {
        CropButton->Enable(hasSelection);
    };

    GenerateButton->Enable(generator != nullptr);
    GenerateButton->SetDefault();
    PromptBox->SetFocus();

    wxSize size = FromDIP(wxSize(620, 620));
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    ShowMessage(generator != nullptr ? _("Type what the image should show, then press Generate.") : _("This AI service can't generate images."));
    CentreOnParent();
}

AIImageDialog::~AIImageDialog()
{
    delete generator;
}

void AIImageDialog::ShowMessage(const wxString& message)
{
    ImagePanel->Hide();
    ErrorText->ChangeValue(message);
    ErrorText->Show();
    SaveButton->Disable();
    ResizeButton->Disable();
    CropButton->Disable();
    ResetButton->Disable();
    RelayoutGrowOnly();
}

void AIImageDialog::OnGenerateButtonClick(wxCommandEvent& event)
{
    GenerateButton->Disable();
    ShowMessage(_("Generating the image. This can take a minute..."));
    // Most services answer before generateImage() returns, so show this first.
    Update();

    wxBusyCursor wait;
    generator->generateImage(PromptBox->GetValue().utf8_string(), [this, alive = std::weak_ptr<bool>(_alive)](aiBase::AIImageResult res) {
        wxTheApp->CallAfter([this, alive, res = std::move(res)]() {
            if (!alive.expired()) {
                OnImageReady(res);
            }
        });
    });
}

void AIImageDialog::OnImageReady(aiBase::AIImageResult res)
{
    GenerateButton->Enable();

    wxImage decoded;
    if (res.error.empty()) {
        if (!res.pngBytes.empty()) {
            wxMemoryInputStream memStream(res.pngBytes.data(), res.pngBytes.size());
            decoded.LoadFile(memStream, wxBITMAP_TYPE_ANY);
        }
        if (!decoded.IsOk()) {
            res.error = "Failed to decode generated image";
        }
    }
    if (!res.error.empty()) {
        ShowMessage(_("The image could not be generated.") + "\n\n" + wxString::FromUTF8(res.error));
        return;
    }

    _originalImage = std::move(decoded);
    _currentImage = _originalImage.Copy();
    cropPanel->SetImage(_currentImage);
    cropPanel->ClearSelection(); // turns Crop off until a part is marked
    UpdateSizeLabel();
    ImagePanel->Show();
    ErrorText->Hide();
    SaveButton->Enable();
    ResizeButton->Enable();
    ResetButton->Enable();
    RelayoutGrowOnly();
}

void AIImageDialog::RelayoutGrowOnly() {
    // Re-flow children at the current size, then enlarge the dialog only if the
    // content needs more room.  The handlers used to call
    // MainSizer->SetSizeHints(this), which resizes the window down to the
    // minimum fit every time — so each Generate (which first hides the image
    // panel) snapped the dialog smaller.  Growing-only keeps whatever size the
    // user/last-image established and never shrinks on generate.
    Layout();
    const wxSize fit = MainSizer->ComputeFittingWindowSize(this);
    const wxSize cur = GetSize();
    SetMinSize(fit);  // floor for manual resizing; doesn't force a shrink
    const wxSize target(std::max(cur.GetWidth(), fit.GetWidth()),
                        std::max(cur.GetHeight(), fit.GetHeight()));
    if (target != cur) {
        SetSize(target);
    }
    Layout();
}

void AIImageDialog::UpdateSizeLabel() {
    if (_currentImage.IsOk()) {
        SizeLabel->SetLabel(wxString::Format("%d x %d", _currentImage.GetWidth(), _currentImage.GetHeight()));
    } else {
        SizeLabel->SetLabel(wxEmptyString);
    }
}


wxImage RemoveBlackBackground(const wxImage& src) {
    if (!src.IsOk()) {
        return src;  // Return invalid image as-is
    }
    wxImage result = src.Copy();

    // Ensure we have an alpha channel
    if (!result.HasAlpha()) {
        result.InitAlpha();
        // Initialize alpha to fully opaque by default
        memset(result.GetAlpha(), 255, result.GetWidth() * result.GetHeight());
    }

    int width = result.GetWidth();
    int height = result.GetHeight();

    std::vector<bool> visited(width * height, false);
    std::queue<std::pair<int, int>> q;

    // 4-directional neighbors
    const int dx[4] = {0, 0, -1, 1};
    const int dy[4] = {-1, 1, 0, 0};

    auto isBlack = [&](int x, int y) -> bool {
        unsigned char r = result.GetRed(x, y);
        unsigned char g = result.GetGreen(x, y);
        unsigned char b = result.GetBlue(x, y);

        const unsigned char tolerance = 25;

        return r <= tolerance && g <= tolerance && b <= tolerance;
    };

    // Seed flood fill from all black pixels on the image borders
    for (int x = 0; x < width; ++x) {
        if (isBlack(x, 0)) {               // Top row
            q.push({x, 0});
            visited[x] = true;
            result.SetAlpha(x, 0, 0);
        }
        if (isBlack(x, height - 1)) {      // Bottom row
            q.push({x, height - 1});
            visited[x + (height - 1) * width] = true;
            result.SetAlpha(x, height - 1, 0);
        }
    }
    for (int y = 0; y < height; ++y) {
        if (isBlack(0, y)) {               // Left column
            q.push({0, y});
            visited[y * width] = true;
            result.SetAlpha(0, y, 0);
        }
        if (isBlack(width - 1, y)) {       // Right column
            q.push({width - 1, y});
            visited[(width - 1) + y * width] = true;
            result.SetAlpha(width - 1, y, 0);
        }
    }
    for (int y = 0; y < height; ++y) {
        if (isBlack(0, y)) {               // Left column
            q.push({0, y});
            visited[y * width] = true;
            result.SetAlpha(0, y, 0);
        }
        if (isBlack(width - 1, y)) {       // Right column
            q.push({width - 1, y});
            visited[(width - 1) + y * width] = true;
            result.SetAlpha(width - 1, y, 0);
        }
    }

    while (!q.empty()) {
        auto [cx, cy] = q.front();
        q.pop();

        for (int d = 0; d < 4; ++d) {
            int nx = cx + dx[d];
            int ny = cy + dy[d];

            if (nx >= 0 && nx < width && ny >= 0 && ny < height) {
                int idx = nx + ny * width;
                if (!visited[idx] && isBlack(nx, ny)) {
                    visited[idx] = true;
                    result.SetAlpha(nx, ny, 0);
                    q.push({nx, ny});
                }
            }
        }
    }
    return result;
}

void AIImageDialog::OnResizeButtonClick(wxCommandEvent& event)
{
    if (!_currentImage.IsOk()) {
        return;
    }

    int currentWidth = _currentImage.GetWidth();
    int currentHeight = _currentImage.GetHeight();

    ResizeImageDialog dlg(this);
    dlg.WidthSpinCtrl->SetRange(1, 10000);
    dlg.WidthSpinCtrl->SetValue(currentWidth);
    dlg.HeightSpinCtrl->SetRange(1, 10000);
    dlg.HeightSpinCtrl->SetValue(currentHeight);
    
    if (dlg.ShowModal() != wxID_OK) {
        return; // User cancelled
    }

    int newWidth = dlg.WidthSpinCtrl->GetValue();
    int newHeight = dlg.HeightSpinCtrl->GetValue();
    int scalingType = dlg.ResizeChoice->GetSelection();

    if (scalingType == 4) {
        // Crop, or add a black border
        _currentImage.Resize(wxSize(newWidth, newHeight),
                             wxPoint((newWidth - currentWidth) / 2, (newHeight - currentHeight) / 2),
                             0, 0, 0);
        cropPanel->SetImage(_currentImage);
        cropPanel->ClearSelection();
        UpdateSizeLabel();
        RelayoutGrowOnly();
        return;
    }

    // Map scaling type to wxImageResizeQuality
    wxImageResizeQuality quality = wxIMAGE_QUALITY_HIGH;
    switch (scalingType) {
        case 0: // Normal
            quality = wxIMAGE_QUALITY_NORMAL;
            break;
        case 1: // Bilinear
            quality = wxIMAGE_QUALITY_BILINEAR;
            break;
        case 2: // Bicubic
            quality = wxIMAGE_QUALITY_BICUBIC;
            break;
        case 3: // Box Average
            quality = wxIMAGE_QUALITY_BOX_AVERAGE;
            break;
        default:
            quality = wxIMAGE_QUALITY_HIGH;
            break;
    }

    // Resize the image
    _currentImage = _currentImage.Scale(newWidth, newHeight, quality);
    
    // Update the display
    cropPanel->SetImage(_currentImage);
    cropPanel->ClearSelection();
    UpdateSizeLabel();
    RelayoutGrowOnly();
}

void AIImageDialog::OnCropButtonClick(wxCommandEvent& event)
{
    if (!_currentImage.IsOk() || !cropPanel->HasSelection()) {
        return;
    }

    wxRect cropRect;
    if (cropPanel->GetCropRect(cropRect)) {
        // Crop the image
        _currentImage = _currentImage.GetSubImage(cropRect);
        
        // Update the display
        cropPanel->SetImage(_currentImage);
        cropPanel->ClearSelection();
        UpdateSizeLabel();
        RelayoutGrowOnly();
    }
}

void AIImageDialog::OnResetButtonClick(wxCommandEvent& event)
{
    if (_originalImage.IsOk()) {
        _currentImage = _originalImage.Copy();
        cropPanel->SetImage(_currentImage);
        cropPanel->ClearSelection();
        UpdateSizeLabel();
        RelayoutGrowOnly();
    }
}

void AIImageDialog::SetEmbeddedMode(bool embedded)
{
    _embeddedMode = embedded;
    SaveButton->SetLabel(embedded ? _("Use Image") : _("Save..."));
    CloseButton->SetLabel(embedded ? _("Cancel") : _("Close"));
    RelayoutGrowOnly();
}

void AIImageDialog::OnSaveButtonClicked(wxCommandEvent& event)
{
    if (_embeddedMode) {
        // In embedded mode just close with OK; the caller retrieves GetCurrentImage()
        EndModal(wxID_OK);
        return;
    }
    wxImage img = RemoveBlackBackground(_currentImage);
    if (img.IsOk()) {
        wxFileDialog dlg(this, "Save Image", wxEmptyString, "Image.png", "*.png", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (dlg.ShowModal() == wxID_OK) {
            img.SaveFile(dlg.GetPath());
        }
    }
}
