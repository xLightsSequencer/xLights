/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "BufferSizeDialog.h"

#include <algorithm>
#include <string_view>

#include <wx/artprov.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/msgdlg.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textdlg.h>

#include <log.h>
#include <pugixml.hpp>

#include "UtilFunctions.h"
#include "preferences/PreferencesLayout.h"
#include "render/ValueCurveConsts.h"
#include "shared/dialogs/ValueCurveDialog.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"
#include "xLightsMain.h"

const long BufferSizeDialog::ID_VALUECURVE_BufferTop = wxNewId();
const long BufferSizeDialog::ID_VALUECURVE_BufferLeft = wxNewId();
const long BufferSizeDialog::ID_VALUECURVE_BufferBottom = wxNewId();
const long BufferSizeDialog::ID_VALUECURVE_BufferRight = wxNewId();
const long BufferSizeDialog::ID_VALUECURVE_BufferXC = wxNewId();
const long BufferSizeDialog::ID_VALUECURVE_BufferYC = wxNewId();

BufferSizeDialog::BufferSizeDialog(wxWindow* parent, bool usevc) :
    wxDialog(parent, wxID_ANY, _("Sub-Buffer")), _usevc(usevc)
{
    auto* page = new wxPanel(this);
    PreferencesLayout layout(page);

    auto* presets = new wxPanel(page);
    ComboBoxBufferPresets = new wxComboBox(presets, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxCB_SORT | wxCB_READONLY);
    ComboBoxBufferPresets->SetMinSize(wxSize(FromDIP(180), -1));
    auto* saveAs = new wxButton(presets, wxID_ANY, _("Save As..."));
    Button_DeletePreset = new wxButton(presets, wxID_ANY, _("Delete"));
    auto* presetSizer = new wxBoxSizer(wxHORIZONTAL);
    presetSizer->Add(ComboBoxBufferPresets, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    presetSizer->Add(saveAs, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    presetSizer->Add(Button_DeletePreset, 0, wxALIGN_CENTER_VERTICAL);
    presets->SetSizer(presetSizer);
    layout.AddRow(_("Preset"), presets);

    layout.AddText(_("The part of the model that the effect uses, in percent from its bottom left corner."));

    auto addSide = [&](const wxString& label, wxSpinCtrlDouble*& spin, ValueCurveButton*& curve, long curveId, const char* curveName, int min, int max, double value) {
        auto* side = new wxPanel(page);
        spin = new wxSpinCtrlDouble(side, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, min, max, value, 1);
        spin->SetDigits(2);
        curve = new ValueCurveButton(side, curveId, wxArtProvider::GetBitmapBundle("xlART_valuecurve_notselected", wxART_BUTTON), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW | wxBORDER_NONE, wxDefaultValidator, curveName);
        curve->SetToolTip(_("Use a value curve"));
        curve->GetValue()->SetLimits(min, max);
        curve->Show(_usevc);
        curve->SetMinSize(curve->GetBestSize()); // the picture of a curve can be smaller
        curve->Bind(wxEVT_BUTTON, &BufferSizeDialog::OnValueCurve_Click, this);
        auto* sideSizer = new wxBoxSizer(wxHORIZONTAL);
        sideSizer->Add(spin, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
        sideSizer->Add(new wxStaticText(side, wxID_ANY, "%"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
        sideSizer->Add(curve, 0, wxALIGN_CENTER_VERTICAL);
        side->SetSizer(sideSizer);
        layout.AddRow(label, side);
    };
    addSide(_("Top"), SpinCtrl_Top, ValueCurve_Top, ID_VALUECURVE_BufferTop, "ID_VALUECURVE_BufferTop", SB_RIGHT_TOP_MIN, SB_RIGHT_TOP_MAX, 100);
    addSide(_("Bottom"), SpinCtrl_Bottom, ValueCurve_Bottom, ID_VALUECURVE_BufferBottom, "ID_VALUECURVE_BufferBottom", SB_LEFT_BOTTOM_MIN, SB_LEFT_BOTTOM_MAX, 0);
    addSide(_("Left"), SpinCtrl_Left, ValueCurve_Left, ID_VALUECURVE_BufferLeft, "ID_VALUECURVE_BufferLeft", SB_LEFT_BOTTOM_MIN, SB_LEFT_BOTTOM_MAX, 0);
    addSide(_("Right"), SpinCtrl_Right, ValueCurve_Right, ID_VALUECURVE_BufferRight, "ID_VALUECURVE_BufferRight", SB_RIGHT_TOP_MIN, SB_RIGHT_TOP_MAX, 100);
    // Added to both sides, so they move the whole area.
    addSide(_("Move right"), SpinCtrl_XC, ValueCurve_XC, ID_VALUECURVE_BufferXC, "ID_VALUECURVE_BufferXC", SB_CENTRE_MIN, SB_CENTRE_MAX, 0);
    addSide(_("Move up"), SpinCtrl_YC, ValueCurve_YC, ID_VALUECURVE_BufferYC, "ID_VALUECURVE_BufferYC", SB_CENTRE_MIN, SB_CENTRE_MAX, 0);
    // The best width depends on the range, which would leave the rows ragged.
    const auto spins = { SpinCtrl_Top, SpinCtrl_Bottom, SpinCtrl_Left, SpinCtrl_Right, SpinCtrl_XC, SpinCtrl_YC };
    int spinWidth = 0;
    for (const auto* spin : spins) {
        spinWidth = std::max(spinWidth, spin->GetBestSize().x);
    }
    for (auto* spin : spins) {
        spin->SetMinSize(wxSize(spinWidth, -1));
    }
    SpinCtrl_XC->SetToolTip(_("Moves the whole area. A negative number moves it left."));
    SpinCtrl_YC->SetToolTip(_("Moves the whole area. A negative number moves it down."));
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizerAndFit(sizer);

    auto validate = [this](wxCommandEvent&) { ValidateWindow(); };
    SpinCtrl_Top->Bind(wxEVT_SPINCTRLDOUBLE, &BufferSizeDialog::OnSpinCtrl_TopChange, this);
    SpinCtrl_Left->Bind(wxEVT_SPINCTRLDOUBLE, &BufferSizeDialog::OnSpinCtrl_LeftChange, this);
    SpinCtrl_Bottom->Bind(wxEVT_SPINCTRLDOUBLE, &BufferSizeDialog::OnSpinCtrl_BottomChange, this);
    SpinCtrl_Right->Bind(wxEVT_SPINCTRLDOUBLE, &BufferSizeDialog::OnSpinCtrl_RightChange, this);
    SpinCtrl_XC->Bind(wxEVT_SPINCTRLDOUBLE, validate);
    SpinCtrl_YC->Bind(wxEVT_SPINCTRLDOUBLE, validate);
    Bind(EVT_VC_CHANGED, validate);
    ComboBoxBufferPresets->Bind(wxEVT_COMBOBOX, &BufferSizeDialog::OnPresetSelect, this);
    saveAs->Bind(wxEVT_BUTTON, &BufferSizeDialog::OnPresetSaveAs, this);
    Button_DeletePreset->Bind(wxEVT_BUTTON, &BufferSizeDialog::OnPresetDelete, this);

    LoadAllBufferPresets();
    ValidateWindow();
    SpinCtrl_Top->SetFocus();
}

void BufferSizeDialog::SetSizes(double top, double left, double bottom, double right, const std::string& topvc, const std::string& leftvc, const std::string& bottomvc, const std::string& rightvc, double xc, double yc, const std::string& xvc, const std::string& yvc)
{
    SpinCtrl_Top->SetValue(top);
    SpinCtrl_Bottom->SetValue(bottom);
    if (SpinCtrl_Top->GetValue() <= SpinCtrl_Bottom->GetValue()) SpinCtrl_Bottom->SetValue(SpinCtrl_Bottom->GetValue() - 1);

    SpinCtrl_Left->SetValue(left);
    SpinCtrl_Right->SetValue(right);
    if (SpinCtrl_Left->GetValue() >= SpinCtrl_Right->GetValue()) SpinCtrl_Right->SetValue(SpinCtrl_Left->GetValue() + 1);

    SpinCtrl_XC->SetValue(xc);
    SpinCtrl_YC->SetValue(yc);

    ValueCurve_Top->SetValue(topvc);
    ValueCurve_Bottom->SetValue(bottomvc);
    ValueCurve_Left->SetValue(leftvc);
    ValueCurve_Right->SetValue(rightvc);
    ValueCurve_XC->SetValue(xvc);
    ValueCurve_YC->SetValue(yvc);
    ValueCurve_Top->GetValue()->SetLimits(SB_RIGHT_TOP_MIN, SB_RIGHT_TOP_MAX);
    ValueCurve_Bottom->GetValue()->SetLimits(SB_LEFT_BOTTOM_MIN, SB_LEFT_BOTTOM_MAX);
    ValueCurve_Left->GetValue()->SetLimits(SB_LEFT_BOTTOM_MIN, SB_LEFT_BOTTOM_MAX);
    ValueCurve_Right->GetValue()->SetLimits(SB_RIGHT_TOP_MIN, SB_RIGHT_TOP_MAX);
    ValueCurve_XC->GetValue()->SetLimits(SB_CENTRE_MIN, SB_CENTRE_MAX);
    ValueCurve_YC->GetValue()->SetLimits(SB_CENTRE_MIN, SB_CENTRE_MAX);

    ValidateWindow();
}

void BufferSizeDialog::OnSpinCtrl_TopChange(wxSpinDoubleEvent& event)
{
    if (SpinCtrl_Top->GetValue() <= SpinCtrl_Bottom->GetValue()) SpinCtrl_Bottom->SetValue(SpinCtrl_Top->GetValue() - 1);
    ValidateWindow();
}

void BufferSizeDialog::OnSpinCtrl_LeftChange(wxSpinDoubleEvent& event)
{
    if (SpinCtrl_Left->GetValue() >= SpinCtrl_Right->GetValue()) SpinCtrl_Right->SetValue(SpinCtrl_Left->GetValue() + 1);
    ValidateWindow();
}

void BufferSizeDialog::OnSpinCtrl_BottomChange(wxSpinDoubleEvent& event)
{
    if (SpinCtrl_Top->GetValue() <= SpinCtrl_Bottom->GetValue()) SpinCtrl_Top->SetValue(SpinCtrl_Bottom->GetValue() + 1);
    ValidateWindow();
}

void BufferSizeDialog::OnSpinCtrl_RightChange(wxSpinDoubleEvent& event)
{
    if (SpinCtrl_Left->GetValue() >= SpinCtrl_Right->GetValue()) SpinCtrl_Left->SetValue(SpinCtrl_Right->GetValue() - 1);
    ValidateWindow();
}

void BufferSizeDialog::OnValueCurve_Click(wxCommandEvent& event)
{
    ValueCurveButton* vc = (ValueCurveButton*)event.GetEventObject();
    int id = event.GetId();
    wxSpinCtrlDouble* spin = nullptr;
    if (id == ID_VALUECURVE_BufferTop) {
        spin = SpinCtrl_Top;
    }
    else if (id == ID_VALUECURVE_BufferBottom) {
        spin = SpinCtrl_Bottom;
    }
    else if (id == ID_VALUECURVE_BufferLeft) {
        spin = SpinCtrl_Left;
    }
    else if (id == ID_VALUECURVE_BufferRight) {
        spin = SpinCtrl_Right;
    }
    else if (id == ID_VALUECURVE_BufferXC) {
        spin = SpinCtrl_XC;
    }
    else if (id == ID_VALUECURVE_BufferYC) {
        spin = SpinCtrl_YC;
    }

    vc->ToggleActive();
    if (vc->GetValue()->IsActive()) {
        ValueCurveDialog vcd(this, vc->GetValue(), true, ValueCurve::GetSequenceElements());
        OptimiseDialogPosition(&vcd);
        if (vcd.ShowModal() != wxOK) {
            vc->SetActive(false);
        }
        else {
            if (vc->GetValue()->GetType() == "Flat") {
                spin->SetValue(vc->GetValue()->GetParameter1());
            }
        }
        vc->UpdateState();
    }

    ValidateWindow();
}

void BufferSizeDialog::ValidateWindow()
{
    if (ValueCurve_Top->GetValue()->IsActive()) {
        SpinCtrl_Top->Enable(false);
    }
    else {
        SpinCtrl_Top->Enable();
    }
    if (ValueCurve_Bottom->GetValue()->IsActive()) {
        SpinCtrl_Bottom->Enable(false);
    }
    else {
        SpinCtrl_Bottom->Enable();
    }
    if (ValueCurve_Left->GetValue()->IsActive()) {
        SpinCtrl_Left->Enable(false);
    }
    else {
        SpinCtrl_Left->Enable();
    }
    if (ValueCurve_Right->GetValue()->IsActive()) {
        SpinCtrl_Right->Enable(false);
    }
    else {
        SpinCtrl_Right->Enable();
    }
    if (ValueCurve_XC->GetValue()->IsActive()) {
        SpinCtrl_XC->Enable(false);
    }
    else {
        SpinCtrl_XC->Enable();
    }
    if (ValueCurve_YC->GetValue()->IsActive()) {
        SpinCtrl_YC->Enable(false);
    }
    else {
        SpinCtrl_YC->Enable();
    }

    if (ValueCurve_Top->GetValue()->GetType() == "Flat") {
        ValueCurve_Top->GetValue()->SetParameter1(SpinCtrl_Top->GetValue());
    }
    if (ValueCurve_Bottom->GetValue()->GetType() == "Flat") {
        ValueCurve_Bottom->GetValue()->SetParameter1(SpinCtrl_Bottom->GetValue());
    }
    if (ValueCurve_Left->GetValue()->GetType() == "Flat") {
        ValueCurve_Left->GetValue()->SetParameter1(SpinCtrl_Left->GetValue());
    }
    if (ValueCurve_Right->GetValue()->GetType() == "Flat") {
        ValueCurve_Right->GetValue()->SetParameter1(SpinCtrl_Right->GetValue());
    }
    if (ValueCurve_XC->GetValue()->GetType() == "Flat") {
        ValueCurve_XC->GetValue()->SetParameter1(SpinCtrl_XC->GetValue());
    }
    if (ValueCurve_YC->GetValue()->GetType() == "Flat") {
        ValueCurve_YC->GetValue()->SetParameter1(SpinCtrl_YC->GetValue());
    }

    Button_DeletePreset->Enable(ComboBoxBufferPresets->GetSelection() >= 0);
}

bool BufferSizeDialog::SaveBufferPreset(wxString const& name)
{
    wxLogNull logNo; //kludge: avoid "error 0" message from wxWidgets after new file is written

    // A preset can also be in the show folder itself, and that one is loaded first.
    wxString filename = FindBufferPreset(name);
    if (filename.IsEmpty()) {
        const wxString folder = xLightsFrame::CurrentDir + wxFileName::GetPathSeparator() + "buffers";
        if (!wxDir::Exists(folder)) {
            wxDir::Make(folder);
        }
        filename = folder + wxFileName::GetPathSeparator() + name + ".xbuffer";
    }

    pugi::xml_document doc;
    pugi::xml_node n = doc.append_child("Buffer");

    n.append_attribute("Left").set_value(SpinCtrl_Left->GetValue(), 6);
    n.append_attribute("Right").set_value(SpinCtrl_Right->GetValue(), 6);
    n.append_attribute("Top").set_value(SpinCtrl_Top->GetValue(), 6);
    n.append_attribute("Bottom").set_value(SpinCtrl_Bottom->GetValue(), 6);
    n.append_attribute("XC").set_value(SpinCtrl_XC->GetValue(), 6);
    n.append_attribute("YC").set_value(SpinCtrl_YC->GetValue(), 6);

    // Without value curves the buttons are hidden, so a replaced preset keeps the curves it has.
    pugi::xml_document replaced;
    if (!_usevc) {
        replaced.load_file(filename.ToStdString().c_str());
    }
    auto addCurve = [&](const char* name, ValueCurveButton* curve) {
        if (const auto kept = replaced.document_element().attribute(name)) {
            n.append_copy(kept);
        } else {
            n.append_attribute(name) = curve->GetValue()->Serialise();
        }
    };
    addCurve("VCLeft", ValueCurve_Left);
    addCurve("VCRight", ValueCurve_Right);
    addCurve("VCTop", ValueCurve_Top);
    addCurve("VCBottom", ValueCurve_Bottom);
    addCurve("VCX", ValueCurve_XC);
    addCurve("VCY", ValueCurve_YC);

    if (!doc.save_file(filename.ToStdString().c_str())) {
        DisplayError(("Unable to save " + filename).ToStdString(), this);
        return false;
    }
    return true;
}

void BufferSizeDialog::LoadBufferPreset(wxString const& name)
{
    if (name.IsEmpty())
        return;

    const wxString filename = FindBufferPreset(name);

    spdlog::debug("Loading buffer file {}.", (const char*)filename.c_str());

    pugi::xml_document doc;
    if (FileExists(filename) && doc.load_file(filename.ToStdString().c_str())) {
        pugi::xml_node n = doc.document_element();
        if (n && std::string_view(n.name()) == "Buffer") {
            SpinCtrl_Left->SetValue(n.attribute("Left").as_double(0.0));
            SpinCtrl_Right->SetValue(n.attribute("Right").as_double(100.0));
            SpinCtrl_Top->SetValue(n.attribute("Top").as_double(100.0));
            SpinCtrl_Bottom->SetValue(n.attribute("Bottom").as_double(0.0));
            SpinCtrl_XC->SetValue(n.attribute("XC").as_double(0.0));
            SpinCtrl_YC->SetValue(n.attribute("YC").as_double(0.0));
            if (_usevc) {
                ValueCurve_Left->GetValue()->Deserialise(n.attribute("VCLeft").as_string("Active=FALSE|"), true);
                ValueCurve_Right->GetValue()->Deserialise(n.attribute("VCRight").as_string("Active=FALSE|"), true);
                ValueCurve_Top->GetValue()->Deserialise(n.attribute("VCTop").as_string("Active=FALSE|"), true);
                ValueCurve_Bottom->GetValue()->Deserialise(n.attribute("VCBottom").as_string("Active=FALSE|"), true);
                ValueCurve_XC->GetValue()->Deserialise(n.attribute("VCX").as_string("Active=FALSE|"), true);
                ValueCurve_YC->GetValue()->Deserialise(n.attribute("VCY").as_string("Active=FALSE|"), true);
                ValueCurve_Left->UpdateBitmap();
                ValueCurve_Right->UpdateBitmap();
                ValueCurve_Top->UpdateBitmap();
                ValueCurve_Bottom->UpdateBitmap();
                ValueCurve_XC->UpdateBitmap();
                ValueCurve_YC->UpdateBitmap();
                ValueCurve_Left->NotifyChange();
                ValueCurve_Right->NotifyChange();
                ValueCurve_Top->NotifyChange();
                ValueCurve_Bottom->NotifyChange();
                ValueCurve_XC->NotifyChange();
                ValueCurve_YC->NotifyChange();
            }
            ValidateWindow();
            spdlog::debug("buffer file loaded.");
            return;
        }
    }
    spdlog::warn("buffer file load failed.");
    DisplayError("Unable to load buffer file.", this);
}

void BufferSizeDialog::OnPresetSelect(wxCommandEvent& event)
{
    LoadBufferPreset(ComboBoxBufferPresets->GetStringSelection());
    ValidateWindow();
}

void BufferSizeDialog::OnPresetSaveAs(wxCommandEvent& event)
{
    const wxString name = wxGetTextFromUser(_("Preset name"), _("Save Sub-Buffer Preset"), ComboBoxBufferPresets->GetStringSelection(), this).Trim().Trim(false);
    if (name.IsEmpty()) {
        return;
    }
    if (ComboBoxBufferPresets->FindString(name) != wxNOT_FOUND &&
        wxMessageBox(wxString::Format(_("Replace the preset \"%s\"?"), name), _("Save Sub-Buffer Preset"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) {
        return;
    }
    if (SaveBufferPreset(name)) {
        LoadAllBufferPresets();
        ComboBoxBufferPresets->SetStringSelection(name);
        ValidateWindow();
    }
}

void BufferSizeDialog::OnPresetDelete(wxCommandEvent& event)
{
    const wxString name = ComboBoxBufferPresets->GetStringSelection();
    if (name.IsEmpty() ||
        wxMessageBox(wxString::Format(_("Delete the preset \"%s\"?"), name), _("Delete Sub-Buffer Preset"), wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) {
        return;
    }
    ::wxRemoveFile(FindBufferPreset(name));
    LoadAllBufferPresets();
    ValidateWindow();
}

void BufferSizeDialog::LoadAllBufferPresets()
{
    _loadedBufferPresets.clear();
    wxDir dir;
    if (wxDir::Exists(xLightsFrame::CurrentDir)) {
        dir.Open(xLightsFrame::CurrentDir);
        CreateBufferPresetsList(dir, false);
    }

    wxString d = xLightsFrame::CurrentDir + wxFileName::GetPathSeparator() + "buffers";
    if (wxDir::Exists(d)) {
        dir.Open(d);
        CreateBufferPresetsList(dir, true);
    }

    ComboBoxBufferPresets->Clear();
    for (const auto& it : _loadedBufferPresets) {
        ComboBoxBufferPresets->Append(it);
    }
}

void BufferSizeDialog::CreateBufferPresetsList(wxDir& directory, bool subdirs)
{
    wxArrayString files;
    GetAllFilesInDir(directory.GetNameWithSep(), files, "*.xbuffer");
    for (auto &filename : files) {
        wxFileName fn(filename);
        const wxString name = fn.GetName();

        if (!name.IsEmpty() && std::find(_loadedBufferPresets.begin(), _loadedBufferPresets.end(), name) == _loadedBufferPresets.end()) {
            _loadedBufferPresets.push_back(name.ToStdString());
        }
    }
}

wxString BufferSizeDialog::FindBufferPreset(const wxString& name) const
{
    if (FileExists(xLightsFrame::CurrentDir + wxFileName::GetPathSeparator() + name + ".xbuffer")) {
        return xLightsFrame::CurrentDir + wxFileName::GetPathSeparator() + name + ".xbuffer";
    }

    if (FileExists(xLightsFrame::CurrentDir + wxFileName::GetPathSeparator() + "buffers" + wxFileName::GetPathSeparator() + name + ".xbuffer")) {
        return xLightsFrame::CurrentDir + wxFileName::GetPathSeparator() + "buffers" + wxFileName::GetPathSeparator() + name + ".xbuffer";
    }

    return "";
}
