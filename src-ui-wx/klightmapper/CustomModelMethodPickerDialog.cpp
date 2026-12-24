// Method picker shown from OnMenu_GenerateCustomModel. Plain wx; the klbridge::
// backend is per-platform (KLightMapperBridge.mm on macOS,
// KLightMapperBridge_win.cpp on Windows + Linux). KLightMapper is a required,
// auto-fetched dependency on every desktop, so this compiles unconditionally —
// it's a desktop-only translation unit (not built for iPad).

#include "CustomModelMethodPickerDialog.h"

#include "model/ModelEditorLayout.h"

#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/button.h>
#include <wx/msgdlg.h>
#include <wx/utils.h>   // wxBusyCursor

CustomModelMethodPickerDialog::CustomModelMethodPickerDialog(
    wxWindow* parent,
    const std::vector<klbridge::CameraInfo>& cameras)
    : wxDialog(parent, wxID_ANY, _("Generate Custom Model")),
      cameras_(cameras) {

    const int margin = FromDIP(12);
    const int gap = FromDIP(6);
    const int indent = margin + FromDIP(18); // in line with the text of the radio buttons

    auto* top = new wxBoxSizer(wxVERTICAL);

    auto* question = new wxStaticText(this, wxID_ANY, _("How do you want to build the model?"));
    question->SetFont(question->GetFont().Bold());
    top->Add(question, 0, wxLEFT | wxRIGHT | wxTOP, margin);

    auto addMethod = [&](const wxString& name, const wxString& help, long style = 0) {
        auto* radio = new wxRadioButton(this, wxID_ANY, name, wxDefaultPosition, wxDefaultSize, style);
        top->Add(radio, 0, wxLEFT | wxRIGHT | wxTOP, margin);
        top->Add(ModelEditorLayout::NewHelpText(this, help), 0, wxLEFT | wxRIGHT, indent);
        return radio;
    };
    auto addFields = [&]() {
        auto* grid = new wxFlexGridSizer(0, 2, 0, FromDIP(10));
        grid->AddGrowableCol(1, 1);
        top->Add(grid, 0, wxEXPAND | wxLEFT | wxRIGHT, indent);
        return grid;
    };
    // The space is above each row, so that hidden fields leave none behind.
    auto addRow = [&](wxSizer* grid, const wxString& label, auto* control) {
        grid->Add(new wxStaticText(this, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL | wxTOP, gap);
        grid->Add(control, 1, wxEXPAND | wxTOP, gap);
    };

    classicRadio_ = addMethod(_("From a video or photo"),
        _("Record the lights running a test pattern, or take a photo of them lit. xLights then finds the lights in the picture."),
        wxRB_GROUP);
    classicRadio_->SetValue(true);

    // With no local camera, a camera on the network can still be used.
    cameraRadio_ = addMethod(_("Scan with a camera"),
        cameras_.empty() ? _("Not available: no camera was found on this computer.")
                         : _("xLights flashes the lights while a camera on this computer watches, and builds a new model by itself."));
    cameraRadio_->Enable(!cameras_.empty());
    wxArrayString cameraLabels;
    cameraLabels.reserve(cameras_.size());
    for (const auto& c : cameras_) {
        cameraLabels.Add(wxString::FromUTF8(c.localizedName));
    }
    cameraChoice_ = new wxChoice(this, wxID_ANY,
                                  wxDefaultPosition, wxDefaultSize,
                                  cameraLabels);
    if (!cameras_.empty()) cameraChoice_->SetSelection(0);
    cameraFields_ = addFields();
    addRow(cameraFields_, _("Camera"), cameraChoice_);

    // Lets a Mac scan from a networked camera (FFmpeg-free decode in
    // KLightMapper). Apple can't control a remote camera's exposure (see
    // docs/rtsp-remote-camera-plan.md), so the user has to fix it beforehand.
    rtspRadio_ = addMethod(_("Scan with a network camera"),
        _("The same scan with an IP camera that sends an RTSP stream. Set the camera to a fixed exposure first."));
    networkFields_ = addFields();
    // The first entry means "use the address below"; a discovered camera uses
    // its highest-resolution stream.
    auto* discRow = new wxBoxSizer(wxHORIZONTAL);
    netCameraChoice_ = new wxChoice(this, wxID_ANY);
    netCameraChoice_->Append(_("Enter the address"));
    netCameraChoice_->SetSelection(0);
    discRow->Add(netCameraChoice_, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    discoverButton_ = new wxButton(this, wxID_ANY, _("Find Cameras"));
    discoverButton_->SetToolTip(_("Looks for ONVIF cameras on your network."));
    discRow->Add(discoverButton_, 0, wxALIGN_CENTER_VERTICAL);
    addRow(networkFields_, _("Camera"), discRow);
    rtspURLLabel_ = new wxStaticText(this, wxID_ANY, _("Address"));
    networkFields_->Add(rtspURLLabel_, 0, wxALIGN_CENTER_VERTICAL | wxTOP, gap);
    rtspURLCtrl_ = new wxTextCtrl(this, wxID_ANY, "rtsp://");
    rtspURLCtrl_->SetMinSize(FromDIP(wxSize(340, -1)));
    networkFields_->Add(rtspURLCtrl_, 1, wxEXPAND | wxTOP, gap);
    rtspUserCtrl_ = new wxTextCtrl(this, wxID_ANY, "");
    addRow(networkFields_, _("Username"), rtspUserCtrl_);
    rtspPassCtrl_ = new wxTextCtrl(this, wxID_ANY, "",
                                   wxDefaultPosition, wxDefaultSize, wxTE_PASSWORD);
    addRow(networkFields_, _("Password"), rtspPassCtrl_);

#ifdef XLIGHTS_HAVE_LIVE_CAMERA
    // Re-scan/drag-correct an existing model's node positions live via a
    // local camera (#3791), rather than building a new model. Windows via
    // Media Foundation, macOS via AVFoundation - which also offers the
    // built-in camera and any paired iPhone (Continuity), so the text
    // doesn't say USB. This is a separate enumeration from the KLightMapper
    // cameras_ list above, because CustomModelBuilderDialog (the dialog this
    // feeds) uses its own platform capture.
    webcamCameras_ = EnumerateLiveCameras();
    webcamTouchUpRadio_ = addMethod(_("Map a model you already have"),
        webcamCameras_.empty() ? _("Not available: no camera was found on this computer.")
                               : _("Lights the nodes of the model one at a time while a camera finds where each one is. You can correct the result by hand."));
    webcamTouchUpRadio_->Enable(!webcamCameras_.empty());
    wxArrayString webcamLabels;
    webcamLabels.reserve(webcamCameras_.size());
    for (const auto& c : webcamCameras_) {
        webcamLabels.Add(wxString::FromUTF8(c.name));
    }
    webcamCameraChoice_ = new wxChoice(this, wxID_ANY,
                                        wxDefaultPosition, wxDefaultSize,
                                        webcamLabels);
    if (!webcamCameras_.empty()) webcamCameraChoice_->SetSelection(0);
    webcamFields_ = addFields();
    addRow(webcamFields_, _("Camera"), webcamCameraChoice_);
#endif

    top->AddSpacer(margin);
    if (auto* buttons = CreateSeparatedButtonSizer(wxOK | wxCANCEL)) {
        top->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, margin);
    }
    if (auto* next = FindWindow(wxID_OK)) {
        next->SetLabel(_("Next"));
    }

    SetSizer(top);
    ShowFields();

    Bind(wxEVT_RADIOBUTTON, &CustomModelMethodPickerDialog::OnRadioChanged, this, classicRadio_->GetId());
    Bind(wxEVT_RADIOBUTTON, &CustomModelMethodPickerDialog::OnRadioChanged, this, cameraRadio_->GetId());
    Bind(wxEVT_RADIOBUTTON, &CustomModelMethodPickerDialog::OnRadioChanged, this, rtspRadio_->GetId());
#ifdef XLIGHTS_HAVE_LIVE_CAMERA
    Bind(wxEVT_RADIOBUTTON, &CustomModelMethodPickerDialog::OnRadioChanged, this, webcamTouchUpRadio_->GetId());
#endif
    Bind(wxEVT_CHOICE,      &CustomModelMethodPickerDialog::OnRadioChanged, this, netCameraChoice_->GetId());
    Bind(wxEVT_BUTTON,      &CustomModelMethodPickerDialog::OnDiscover,     this, discoverButton_->GetId());
    Bind(wxEVT_BUTTON,      &CustomModelMethodPickerDialog::OnOK,           this, wxID_OK);
}

void CustomModelMethodPickerDialog::OnRadioChanged(wxCommandEvent& /*event*/) {
    ShowFields();
}

void CustomModelMethodPickerDialog::ShowFields() {
    wxSizer* top = GetSizer();
    top->Show(cameraFields_, cameraRadio_->GetValue());
    const bool network = rtspRadio_->GetValue();
    const bool typed = netCameraChoice_->GetSelection() <= 0;
    top->Show(networkFields_, network);
    networkFields_->Show(rtspURLLabel_, network && typed);
    networkFields_->Show(rtspURLCtrl_, network && typed);
#ifdef XLIGHTS_HAVE_LIVE_CAMERA
    top->Show(webcamFields_, webcamTouchUpRadio_->GetValue());
#endif
    top->SetSizeHints(this);
    Layout(); // two methods can need the same height
}

// Discover ONVIF cameras on the LAN and repopulate the dropdown. Blocks
// briefly (WS-Discovery wait) — wxBusyCursor covers it.
void CustomModelMethodPickerDialog::OnDiscover(wxCommandEvent& /*event*/) {
    wxBusyCursor busy;
    networkCameras_ = klbridge::DiscoverNetworkCameras(2500);
    netCameraChoice_->Clear();
    netCameraChoice_->Append(_("Enter the address"));
    for (const auto& c : networkCameras_) {
        netCameraChoice_->Append(wxString::FromUTF8(c.name + " (" + c.host + ")"));
    }
    if (!networkCameras_.empty()) {
        netCameraChoice_->SetSelection(1);   // first discovered camera
    } else {
        netCameraChoice_->SetSelection(0);
        wxMessageBox(_("No ONVIF camera answered on your network.\n"
                       "You can still enter the address of the camera's stream."),
                     _("Find Cameras"), wxOK | wxICON_INFORMATION, this);
    }
    ShowFields();
}

void CustomModelMethodPickerDialog::OnOK(wxCommandEvent& event) {
#ifdef XLIGHTS_HAVE_LIVE_CAMERA
    if (webcamTouchUpRadio_->GetValue()) {
        choice_ = Choice::WebcamTouchUp;
        int sel = webcamCameraChoice_->GetSelection();
        if (sel != wxNOT_FOUND && sel < static_cast<int>(webcamCameras_.size())) {
            webcamSymbolicLink_ = webcamCameras_[sel].symbolicLink;
        }
        event.Skip();
        return;
    }
#endif
    if (cameraRadio_->GetValue()) {
        choice_ = Choice::CameraScan;
        int sel = cameraChoice_->GetSelection();
        if (sel != wxNOT_FOUND && sel < static_cast<int>(cameras_.size())) {
            selectedCameraID_ = cameras_[sel].identifier;
        }
    } else if (rtspRadio_->GetValue()) {
        choice_ = Choice::RTSPScan;
        rtspUsername_ = rtspUserCtrl_->GetValue().ToStdString(wxConvUTF8);
        rtspPassword_ = rtspPassCtrl_->GetValue().ToStdString(wxConvUTF8);
        const int sel = netCameraChoice_->GetSelection();
        if (sel >= 1 && sel - 1 < static_cast<int>(networkCameras_.size())) {
            // Discovered camera → enumerate its streams and auto-pick the
            // highest resolution (profiles come back largest-first).
            wxBusyCursor busy;
            const auto& cam = networkCameras_[sel - 1];
            const auto profiles = klbridge::EnumerateCameraProfiles(
                cam.deviceService, rtspUsername_, rtspPassword_);
            if (profiles.empty()) {
                wxMessageBox(_("Could not read the camera's streams.\n"
                               "Check the username / password."),
                             _("Network Camera"), wxOK | wxICON_ERROR, this);
                return;   // keep the dialog open (do not Skip)
            }
            rtspURL_ = profiles.front().rtspUrl;
        } else {
            const wxString address = rtspURLCtrl_->GetValue().Strip(wxString::both);
            if (address.empty() || address == "rtsp://") {
                wxMessageBox(_("Enter the address of the camera's stream, for example\n"
                               "rtsp://192.168.1.20:554/stream1"),
                             _("Network Camera"), wxOK | wxICON_INFORMATION, this);
                rtspURLCtrl_->SetFocus();
                return;   // keep the dialog open (do not Skip)
            }
            rtspURL_ = address.ToStdString(wxConvUTF8);
        }
    } else {
        choice_ = Choice::Classic;
        selectedCameraID_.clear();
    }
    event.Skip();   // let the default OK handler close the dialog
}
