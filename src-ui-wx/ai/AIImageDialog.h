#ifndef HEADER_85D1CC366A7F7DAE
#define HEADER_85D1CC366A7F7DAE

#pragma once

#include <functional>
#include <memory>

#include <wx/bitmap.h>
#include <wx/dialog.h>
#include <wx/image.h>
#include <wx/panel.h>
#include <wx/textctrl.h>

#include "ai/aiBase.h"

class CropPanel;
class wxBoxSizer;
class wxButton;
class wxStaticText;

class AIImageDialog: public wxDialog
{
    public:

        AIImageDialog(wxWindow* parent, aiBase* service, wxWindowID id = wxID_ANY);
        virtual ~AIImageDialog();

        // Returns the current (possibly cropped/resized) image after the dialog closes.
        const wxImage& GetCurrentImage() const { return _currentImage; }

        // In embedded mode the Save button is relabelled "Use Image" and closes
        // the dialog with wxID_OK instead of prompting for a file path. Any other
        // way to close it returns wxID_CANCEL.
        void SetEmbeddedMode(bool embedded);

        CropPanel* cropPanel;
        wxButton* CloseButton;
        wxButton* CropButton;
        wxButton* GenerateButton;
        wxButton* ResetButton;
        wxButton* ResizeButton;
        wxButton* SaveButton;
        wxBoxSizer* MainSizer;
        wxPanel* ImagePanel;
        wxStaticText* SizeLabel;
        wxTextCtrl* ErrorText;
        wxTextCtrl* PromptBox;

    private:

        void OnGenerateButtonClick(wxCommandEvent& event);
        void OnResizeButtonClick(wxCommandEvent& event);
        void OnCropButtonClick(wxCommandEvent& event);
        void OnResetButtonClick(wxCommandEvent& event);
        void OnSaveButtonClicked(wxCommandEvent& event);

        aiBase::AIImageGenerator *generator = nullptr;
        // Gone once the dialog is, for an answer that arrives later.
        std::shared_ptr<bool> _alive = std::make_shared<bool>(true);
        wxImage _originalImage;
        wxImage _currentImage;
        bool _embeddedMode = false;

        void OnImageReady(aiBase::AIImageResult res);
        // Shown in place of the image.
        void ShowMessage(const wxString& message);
        void UpdateSizeLabel();
        // Re-lay-out children, growing the dialog only when content needs more
        // room — never shrinking it (replaces SetSizeHints(), which snapped the
        // dialog down to its minimum fit on every generate).
        void RelayoutGrowOnly();
};

// Helper class for interactive crop selection
class CropPanel : public wxPanel
{
public:
    CropPanel(wxWindow* parent, wxWindowID id = wxID_ANY,
              const wxPoint& pos = wxDefaultPosition,
              const wxSize& size = wxDefaultSize,
              long style = wxTAB_TRAVERSAL | wxNO_BORDER,
              const wxString& name = wxASCII_STR(wxPanelNameStr));
    
    void SetImage(const wxImage& image);
    bool GetCropRect(wxRect& rect) const;
    bool HasSelection() const { return _hasSelection; }
    void ClearSelection();
    
    std::function<void(bool)> OnSelectionChanged;
    
private:
    void OnPaint(wxPaintEvent& event);
    void OnLeftDown(wxMouseEvent& event);
    void OnLeftUp(wxMouseEvent& event);
    void OnMouseMove(wxMouseEvent& event);
    void OnSize(wxSizeEvent& event);
    void FitImage();
    
    wxImage _image;
    wxBitmap _bitmap;
    wxPoint _startPoint;
    wxPoint _endPoint;
    bool _isDragging;
    bool _hasSelection;
    double _scaleFactor;
    wxSize _shownSize;
    wxPoint _offset;
    
    wxDECLARE_EVENT_TABLE();
};
#endif // header guard 

