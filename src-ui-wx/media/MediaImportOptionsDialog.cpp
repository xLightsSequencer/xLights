/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "MediaImportOptionsDialog.h"

#include <wx/button.h>
#include <wx/filepicker.h>
#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/textctrl.h>

#include "preferences/PreferencesLayout.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"

MediaImportOptionsDialog::MediaImportOptionsDialog(wxWindow* parent, SeqPkgImportOptions* importOptions) :
    wxDialog(parent, wxID_ANY, _("Imported Media Folders"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    _importOptions(importOptions)
{
    auto* page = new wxPanel(this);
    PreferencesLayout layout(page);
    layout.AddText(_("Choose where to save the media files that come with the imported sequence. Only files used by the effects you map are saved."));

    auto addFolder = [this, page, &layout](MediaTargetDir type, const wxString& label, const wxString& prompt) {
        auto* picker = new wxDirPickerCtrl(page, wxID_ANY, wxEmptyString, prompt, wxDefaultPosition, wxDefaultSize, wxDIRP_DIR_MUST_EXIST | wxDIRP_USE_TEXTCTRL);
        picker->SetMinSize(wxSize(FromDIP(400), -1));
        if (picker->GetTextCtrl() != nullptr) {
            picker->GetTextCtrl()->SetEditable(false);
        }
        picker->Bind(wxEVT_DIRPICKER_CHANGED, [](wxFileDirPickerEvent& event) {
            ObtainAccessToURL(ToStdString(event.GetPath()), true);
            event.Skip();
        });
        layout.AddRow(label, picker);
        _folders[type] = picker;
    };
    addFolder(MediaTargetDir::FACES_DIR, _("Faces"), _("Choose a folder for faces"));
    addFolder(MediaTargetDir::GLEDIATORS_DIR, _("Glediators"), _("Choose a folder for Glediator files"));
    addFolder(MediaTargetDir::IMAGES_DIR, _("Images"), _("Choose a folder for images"));
    addFolder(MediaTargetDir::SHADERS_DIR, _("Shaders"), _("Choose a folder for shaders"));
    addFolder(MediaTargetDir::VIDEOS_DIR, _("Videos"), _("Choose a folder for videos"));
    layout.Finish();

    auto* restore = new wxButton(this, wxID_ANY, _("Restore Defaults"));
    restore->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        SeqPkgImportOptions defaults = *_importOptions;
        defaults.RestoreDefaults();
        ShowFolders(defaults);
    });
    Bind(wxEVT_BUTTON, &MediaImportOptionsDialog::OnButtonOKClick, this, wxID_OK);

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(restore, 0, wxALIGN_CENTER_VERTICAL);
    buttons->AddStretchSpacer();
    buttons->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALIGN_CENTER_VERTICAL);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(buttons, 0, wxEXPAND | wxALL, FromDIP(10));

    ShowFolders(*_importOptions);
    SetSizerAndFit(sizer);
    CenterOnParent();
}

MediaImportOptionsDialog::~MediaImportOptionsDialog()
{
}

void MediaImportOptionsDialog::ShowFolders(SeqPkgImportOptions options)
{
    for (const auto& [type, picker] : _folders) {
        picker->SetPath(options.GetDir(type));
    }
}

void MediaImportOptionsDialog::OnButtonOKClick(wxCommandEvent& event)
{
    for (const auto& [type, picker] : _folders) {
        _importOptions->SetDir(type, picker->GetPath());
    }
    EndDialog(wxID_OK);
}
