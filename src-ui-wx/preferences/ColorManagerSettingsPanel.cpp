/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ColorManagerSettingsPanel.h"
#include "PreferencesLayout.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"

#include <wx/intl.h>
#include <wx/string.h>

#include <wx/colourdata.h>
#include <wx/colordlg.h>

#include <wx/preferences.h>
#include "xLightsMain.h"
#include <array>
#include "UtilFunctions.h"
#include "color/xlColourData.h"
#include "XmlSerializer/XmlSerializingVisitor.h"

const wxWindowID ColorManagerSettingsPanel::ID_CHECKBOX1 = wxNewId();
const wxWindowID ColorManagerSettingsPanel::ID_BUTTON_IMPORT = wxNewId();
const wxWindowID ColorManagerSettingsPanel::ID_BUTTON_EXPORT = wxNewId();
const wxWindowID ColorManagerSettingsPanel::ID_BUTTON_RESET = wxNewId();

BEGIN_EVENT_TABLE(ColorManagerSettingsPanel,wxPanel)
END_EVENT_TABLE()

ColorManagerSettingsPanel::ColorManagerSettingsPanel(wxWindow* parent, xLightsFrame *f, wxWindowID id,const wxPoint& pos,const wxSize& size) : frame(f)
{
	Create(parent, id, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("id"));
	CheckBox_SuppressDarkMode = new wxCheckBox(this, ID_CHECKBOX1, _("Suppress Dark Mode"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
	CheckBox_SuppressDarkMode->SetValue(false);
	ButtonImport = new wxButton(this, ID_BUTTON_IMPORT, _("Import"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_IMPORT"));
	ButtonExport = new wxButton(this, ID_BUTTON_EXPORT, _("Export"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_EXPORT"));
	Button_Reset = new wxButton(this, ID_BUTTON_RESET, _("Reset Defaults"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_RESET"));

	Connect(ID_BUTTON_IMPORT, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ColorManagerSettingsPanel::OnButtonImportClick);
	Connect(ID_BUTTON_EXPORT, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ColorManagerSettingsPanel::OnButtonExportClick);
	Connect(ID_BUTTON_RESET, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&ColorManagerSettingsPanel::OnButton_ResetClick);
    #ifndef __WXMSW__
    CheckBox_SuppressDarkMode->Show(false);
    #endif

    #ifdef _MSC_VER
    MSWDisableComposited();
    #endif

    AddButtonsToDialog();

    UpdateButtonColors();
}

ColorManagerSettingsPanel::~ColorManagerSettingsPanel()
{
}

bool ColorManagerSettingsPanel::TransferDataToWindow() {
#ifdef __WXMSW__
    CheckBox_SuppressDarkMode->SetValue(IsSuppressDarkMode());
#endif
    return true;
}

bool ColorManagerSettingsPanel::TransferDataFromWindow() {
#ifdef __WXMSW__
    SetSuppressDarkMode(CheckBox_SuppressDarkMode->IsChecked());
#endif
    if (_colorsChanged) {
        _colorsChanged = false;
        frame->color_mgr.SetDirty();
    }
    return true;
}

void ColorManagerSettingsPanel::UpdateButtonColors()
{
    for (size_t i = 0; i < ColorManager::NUM_COLORS; ++i) {
        wxString name = "ID_BITMAPBUTTON_" + frame->color_mgr.xLights_color[i].name;
        wxBitmapButton* btn = (wxBitmapButton*)FindWindowByName(name);
        if (btn != nullptr) {
            xlColor c = frame->color_mgr.GetColor(frame->color_mgr.xLights_color[i].id);
            SetButtonColor(btn, c);
        }
    }
}

void ColorManagerSettingsPanel::AddButtonsToDialog()
{
    std::array<wxFlexGridSizer*, 4> grids{}; // one per ColorCategory
    for (size_t i = 0; i < ColorManager::NUM_COLORS; ++i) {
        wxString bitmapbutton_id_str = "ID_BITMAPBUTTON_" + frame->color_mgr.xLights_color[i].name;
        wxString static_text_id_str = "ID_STATICTEXT_" + frame->color_mgr.xLights_color[i].name;

        const long static_text_id = wxNewId();
        const long bitmapbutton_id = wxNewId();

        wxStaticText* txt = new wxStaticText(this, static_text_id, frame->color_mgr.xLights_color[i].display_name, wxDefaultPosition, wxDefaultSize, 0, static_text_id_str);
        wxBitmapButton* btn = new wxBitmapButton(this, bitmapbutton_id, wxNullBitmap, wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW, wxDefaultValidator, bitmapbutton_id_str);

        Connect(bitmapbutton_id,wxEVT_COMMAND_BUTTON_CLICKED,(wxObjectEventFunction)&ColorManagerSettingsPanel::ColorButtonSelected);

        auto* swatch = new wxBoxSizer(wxHORIZONTAL);
        swatch->Add(btn, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
        swatch->Add(txt, 1, wxALIGN_CENTER_VERTICAL);
        wxFlexGridSizer*& grid = grids[(size_t)frame->color_mgr.xLights_color[i].category];
        if (grid == nullptr) {
            grid = new wxFlexGridSizer(0, 3, FromDIP(4), FromDIP(12));
            for (int col = 0; col < 3; ++col) {
                grid->AddGrowableCol(col, 1);
            }
            grid->SetFlexibleDirection(wxVERTICAL);
        }
        grid->Add(swatch, 1, wxEXPAND);
    }

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(ButtonImport, 0, wxRIGHT, FromDIP(8));
    buttons->Add(ButtonExport, 0, wxRIGHT, FromDIP(8));
    buttons->Add(Button_Reset);

    PreferencesLayout layout(this);
    layout.AddHeading(_("Timing Tracks"));
    layout.AddWide(grids[(size_t)ColorManager::ColorCategory::COLOR_CAT_TIMINGS]);
    layout.AddHeading(_("Effect Grid"));
    layout.AddWide(grids[(size_t)ColorManager::ColorCategory::COLOR_CAT_EFFECT_GRID]);
    layout.AddHeading(_("Layout Tab"));
    layout.AddWide(grids[(size_t)ColorManager::ColorCategory::COLOR_CAT_LAYOUT_TAB]);
    layout.AddHeading(_("Import Compare"));
    layout.AddWide(grids[(size_t)ColorManager::ColorCategory::COLOR_CAT_IMPORT_COMPARE]);
    layout.AddHeading(_("Theme"));
#ifdef __WXMSW__
    layout.AddCheckBox(CheckBox_SuppressDarkMode);
#endif
    layout.AddWide(buttons);
    layout.Finish();
}

void ColorManagerSettingsPanel::SetButtonColor(wxBitmapButton* btn, const wxColour &c) {
#ifdef __WXOSX__
    SetButtonBackground(btn, c, 1);
#endif

    btn->SetBackgroundColour(c);
    btn->SetForegroundColour(c);
    wxImage image(30,10);
    image.SetRGB(wxRect(0,0,30,10), c.Red(), c.Green(), c.Blue());

    wxBitmap bmp(image);
    btn->SetBitmap(bmp);
}

void ColorManagerSettingsPanel::SetButtonColor(wxBitmapButton* btn, const xlColor &color) {
    SetButtonColor(btn, xlColorToWxColour(color));
}

// Colors show in the main window as they are picked. Where the dialog has a
// Cancel button, ShowPreferencesDialog puts them back, so the show only counts
// as changed once OK saves this page.
void ColorManagerSettingsPanel::ColorsChanged()
{
    frame->RefreshUIColors();
    _colorsChanged = true;
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}

void ColorManagerSettingsPanel::OnButtonImportClick(wxCommandEvent& event) {
    wxFileDialog dlg(this, "Import Theme", wxEmptyString, "Colors", "Theme Files (*.xtheme)|*.xtheme|All Files (*.)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK) {
        pugi::xml_document themeXml;
        pugi::xml_parse_result result = themeXml.load_file(ToStdString(dlg.GetPath()).c_str());
        if (result) {
            pugi::xml_node root = themeXml.document_element();
            if (std::string_view(root.name()) == "theme") {
                pugi::xml_node colorNode = root.first_child();
                if (std::string_view(colorNode.name()) == "colors") {
                    frame->color_mgr.Load(colorNode);
                    UpdateButtonColors();
                    ColorsChanged();
                }
            }
        }
    }
}
void ColorManagerSettingsPanel::OnButtonExportClick(wxCommandEvent& event) {
    wxFileDialog dlg(this, "Export Theme", wxEmptyString, "Colors", "Theme Files (*.xtheme)|*.xtheme|All Files (*.)|*.*", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() == wxID_OK) {
        pugi::xml_document themeXml;
        pugi::xml_node root = themeXml.append_child("theme");
        XmlSerializingVisitor v{root};
        frame->color_mgr.Save(v);
        themeXml.save_file(ToStdString(dlg.GetPath()).c_str());
    }
}
void ColorManagerSettingsPanel::OnButton_ResetClick(wxCommandEvent& event) {
    if (wxMessageBox("Are you sure you want to reset all colors to the defaults?", "Are you sure?", wxYES_NO | wxCENTER, this) == wxNO) {
        return;
    }
    frame->color_mgr.ResetDefaults();
    UpdateButtonColors();
    ColorsChanged();
}
void ColorManagerSettingsPanel::ColorButtonSelected(wxCommandEvent& event) {
    wxBitmapButton * button = (wxBitmapButton*)event.GetEventObject();
    wxString name = button->GetName();

    wxColour color = button->GetBackgroundColour();
    auto const& [res, newcolor] = xlColourData::INSTANCE.ShowColorDialog(this, color);
    if (res == wxID_OK) {
        SetButtonColor(button, newcolor);
        xlColor c = wxColourToXlColor(newcolor);
        frame->color_mgr.SetNewColor(name.ToStdString(), c);
        ColorsChanged();
    }

}

void ColorManagerSettingsPanel::OnCheckBox_SuppressDarkModeClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}
