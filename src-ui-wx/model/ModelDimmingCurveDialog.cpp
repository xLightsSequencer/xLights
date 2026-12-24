/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ModelDimmingCurveDialog.h"

#include <algorithm>

#include <wx/choicebk.h>
#include <wx/filepicker.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/valnum.h>

#include "UtilFunctions.h"
#include "color/DimmingCurvePanel.h"
#include "shared/utils/wxUtilities.h"

namespace {
constexpr const char* RGB_KEYS[] = { "red", "green", "blue" };
}

ModelDimmingCurveDialog::ModelDimmingCurveDialog(wxWindow* parent) {
    AdjustModalDialogParent(parent);
    Create(parent, wxID_ANY, _("Dimming Curve"));

    const wxString rgbNames[] = { _("Red"), _("Green"), _("Blue") };
    const wxString noName[] = { wxEmptyString };
    const wxString fileName[] = { _("File") };
    _type = new wxChoicebook(this, wxID_ANY);
    _type->SetFitToCurrentPage(true);
    AddValuesPage(_("Brightness and gamma"), noName, &_all, 1);
    AddFilesPage(_("Curve from a file"), fileName, &_file, 1);
    AddValuesPage(_("Brightness and gamma for each color"), rgbNames, _rgb, 3);
    AddFilesPage(_("Curve from a file for each color"), rgbNames, _rgbFiles, 3);

    _curves = new wxBoxSizer(wxHORIZONTAL);
    for (int i = 0; i < 3; ++i) {
        auto* box = new wxBoxSizer(wxVERTICAL);
        _curveNames[i] = new wxStaticText(this, wxID_ANY, rgbNames[i]);
        box->Add(_curveNames[i], 0, wxBOTTOM, FromDIP(4));
        _curvePanels[i] = new DimmingCurvePanel(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE);
        _curvePanels[i]->SetMinSize(FromDIP(wxSize(124, 124)));
        box->Add(_curvePanels[i]);
        _curves->Add(box, 0, wxLEFT, i == 0 ? 0 : FromDIP(12));
    }

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    const int margin = FromDIP(12);
    // As wide as three curves, so only the height changes with the type.
    sizer->SetMinSize(FromDIP(420), -1);
    sizer->Add(_type, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(_curves, 0, wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(8));
    SetSizer(sizer);

    _type->Bind(wxEVT_CHOICEBOOK_PAGE_CHANGED, [this](wxBookCtrlEvent& event) {
        UpdateType();
        event.Skip();
    });
    UpdateType();
    _type->SetFocus();
}

void ModelDimmingCurveDialog::AddValuesPage(const wxString& title, const wxString* names, Values* values, int count) {
    auto* page = new wxPanel(_type);
    const bool named = !names[0].empty();
    auto* grid = new wxFlexGridSizer(named ? 4 : 3, FromDIP(6), FromDIP(10));
    grid->AddGrowableCol(named ? 1 : 0);
    if (named) {
        grid->AddStretchSpacer(0);
    }
    for (const wxString& heading : { wxString(_("Brightness")), wxString(), wxString(_("Gamma")) }) {
        grid->Add(new wxStaticText(page, wxID_ANY, heading));
    }
    for (int i = 0; i < count; ++i) {
        Values& row = values[i];
        if (named) {
            grid->Add(new wxStaticText(page, wxID_ANY, names[i]), 0, wxALIGN_CENTER_VERTICAL);
        }
        row.slider = new wxSlider(page, wxID_ANY, 0, -100, 100, wxDefaultPosition, wxSize(FromDIP(200), -1));
        grid->Add(row.slider, 0, wxEXPAND);
        wxIntegerValidator<int> brightnessValidator;
        brightnessValidator.SetRange(-100, 100);
        row.brightness = new wxTextCtrl(page, wxID_ANY, "0", wxDefaultPosition, wxSize(FromDIP(56), -1), 0, brightnessValidator);
        row.brightness->SetMaxLength(4);
        grid->Add(row.brightness, 0, wxALIGN_CENTER_VERTICAL);
        wxFloatingPointValidator<float> gammaValidator;
        gammaValidator.SetRange(0.0, 50.0);
        gammaValidator.SetStyle(wxNUM_VAL_NO_TRAILING_ZEROES);
        row.gamma = new wxTextCtrl(page, wxID_ANY, "1.0", wxDefaultPosition, wxSize(FromDIP(56), -1), 0, gammaValidator);
#ifdef __WXOSX__
        // The frame is drawn just outside the field, where the page would cut it off.
        grid->Add(row.gamma, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(3));
#else
        grid->Add(row.gamma, 0, wxALIGN_CENTER_VERTICAL);
#endif

        row.slider->Bind(wxEVT_SLIDER, [this, row](wxCommandEvent&) {
            row.brightness->SetValue(wxString::Format("%d", row.slider->GetValue()));
        });
        row.brightness->Bind(wxEVT_TEXT, [this, row](wxCommandEvent&) {
            const int typed = wxAtoi(row.brightness->GetValue());
            const int value = std::clamp(typed, -100, 100);
            if (value != typed) {
                row.brightness->ChangeValue(wxString::Format("%d", value));
            }
            row.slider->SetValue(value);
            UpdateCurves();
        });
        row.gamma->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { UpdateCurves(); });
    }

    auto* help = new wxStaticText(page, wxID_ANY, _("Brightness 0 is unchanged and -100 is off. Gamma 1 is unchanged, and more than 1 makes the low levels darker."));
    help->Wrap(FromDIP(380));
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(grid, 0, wxEXPAND | wxTOP, FromDIP(10));
    sizer->Add(help, 0, wxTOP, FromDIP(10));
    page->SetSizer(sizer);
    _type->AddPage(page, title);
}

void ModelDimmingCurveDialog::AddFilesPage(const wxString& title, const wxString* names, wxFilePickerCtrl** files, int count) {
    auto* page = new wxPanel(_type);
    auto* grid = new wxFlexGridSizer(2, FromDIP(6), FromDIP(10));
    grid->AddGrowableCol(1);
    for (int i = 0; i < count; ++i) {
        grid->Add(new wxStaticText(page, wxID_ANY, names[i]), 0, wxALIGN_CENTER_VERTICAL);
        files[i] = new wxFilePickerCtrl(page, wxID_ANY, wxEmptyString, wxEmptyString, wxFileSelectorDefaultWildcardStr, wxDefaultPosition, wxDefaultSize, wxFLP_FILE_MUST_EXIST | wxFLP_OPEN | wxFLP_USE_TEXTCTRL);
        grid->Add(files[i], 0, wxEXPAND);
        files[i]->Bind(wxEVT_FILEPICKER_CHANGED, [this](wxFileDirPickerEvent&) { UpdateCurves(); });
    }

    auto* help = new wxStaticText(page, wxID_ANY, _("A text file with 256 numbers from 0 to 255, one on each line: what to use for level 0, level 1 and so on."));
    help->Wrap(FromDIP(380));
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(grid, 0, wxEXPAND | wxTOP, FromDIP(10));
    sizer->Add(help, 0, wxTOP, FromDIP(10));
    page->SetSizer(sizer);
    _type->AddPage(page, title);
}

void ModelDimmingCurveDialog::SetValues(const Values& values, std::map<std::string, std::string>& info) {
    values.gamma->ChangeValue(wxAtof(info["gamma"]) > 50.0 ? std::string("50.0") : info["gamma"]);
    values.brightness->SetValue(info["brightness"]);
}

void ModelDimmingCurveDialog::GetValues(const Values& values, std::map<std::string, std::string>& info) {
    info["brightness"] = values.brightness->IsEmpty() ? "0" : values.brightness->GetValue().ToStdString();
    info["gamma"] = values.gamma->IsEmpty() ? "1.0" : values.gamma->GetValue().ToStdString();
}

void ModelDimmingCurveDialog::Init(std::map<std::string, std::map<std::string, std::string>>& dimmingInfo) {
    if (dimmingInfo.find("all") != dimmingInfo.end()) {
        if (dimmingInfo["all"].find("filename") != dimmingInfo["all"].end()) {
            _type->ChangeSelection(CURVE_FILE);
            _file->SetPath(dimmingInfo["all"]["filename"]);
        } else {
            _type->ChangeSelection(VALUES);
            SetValues(_all, dimmingInfo["all"]);
        }
    } else {
        const bool fromFiles = dimmingInfo["red"].find("filename") != dimmingInfo["red"].end();
        _type->ChangeSelection(fromFiles ? RGB_CURVE_FILES : RGB_VALUES);
        for (int i = 0; i < 3; ++i) {
            if (fromFiles) {
                _rgbFiles[i]->SetPath(dimmingInfo[RGB_KEYS[i]]["filename"]);
            } else {
                SetValues(_rgb[i], dimmingInfo[RGB_KEYS[i]]);
            }
        }
    }
    UpdateType();
}

void ModelDimmingCurveDialog::Update(std::map<std::string, std::map<std::string, std::string>>& dimmingInfo) {
    switch (_type->GetSelection()) {
    case VALUES:
        GetValues(_all, dimmingInfo["all"]);
        break;
    case CURVE_FILE:
        dimmingInfo["all"]["filename"] = _file->GetPath();
        break;
    case RGB_VALUES:
        for (int i = 0; i < 3; ++i) {
            GetValues(_rgb[i], dimmingInfo[RGB_KEYS[i]]);
        }
        break;
    case RGB_CURVE_FILES:
        for (int i = 0; i < 3; ++i) {
            dimmingInfo[RGB_KEYS[i]]["filename"] = _rgbFiles[i]->GetPath();
        }
        break;
    }
}

bool ModelDimmingCurveDialog::IsRgb() const {
    return _type->GetSelection() == RGB_VALUES || _type->GetSelection() == RGB_CURVE_FILES;
}

void ModelDimmingCurveDialog::UpdateType() {
    const bool rgb = IsRgb();
    _curves->Show(size_t(1), rgb);
    _curves->Show(size_t(2), rgb);
    _curveNames[0]->SetLabel(rgb ? _("Red") : _("All colors"));
    _type->InvalidateBestSize();
    GetSizer()->SetSizeHints(this);
    Layout(); // two types can need the same window size
    UpdateCurves();
}

void ModelDimmingCurveDialog::UpdateCurves() {
    const int type = _type->GetSelection();
    const bool rgb = IsRgb();
    for (int i = 0; i < (rgb ? 3 : 1); ++i) {
        DimmingCurve* curve;
        if (type == CURVE_FILE || type == RGB_CURVE_FILES) {
            const auto* file = rgb ? _rgbFiles[i] : _file;
            curve = DimmingCurve::createFromFile(FixFile("", file->GetPath()));
        } else {
            std::map<std::string, std::string> info;
            GetValues(rgb ? _rgb[i] : _all, info);
            curve = DimmingCurve::createBrightnessGamma(wxAtoi(info["brightness"]), wxAtof(info["gamma"]));
        }
        _curvePanels[i]->SetDimmingCurve(curve, 0);
    }
}
