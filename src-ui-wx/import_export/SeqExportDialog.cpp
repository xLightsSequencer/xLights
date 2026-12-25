/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "SeqExportDialog.h"

#include "xLightsMain.h"
#include "settings/XLightsConfigAdapter.h"

#include <wx/button.h>
#include <wx/clntdata.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/intl.h>
#include <wx/listbox.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

#include <algorithm>

namespace {
    // The ids are stored in the settings and compared by DoExportModel, so they must not change.
    struct ExportFormat {
        const char* id;
        const char* name;
        bool needsBuffer; // not for groups or models without a rectangular buffer
    };
    constexpr ExportFormat EXPORT_FORMATS[] = {
        { "Compressed Video, *.mp4", wxTRANSLATE("Video, compressed (.mp4)"), true },
        { "High Quality Compressed Video, *.mp4", wxTRANSLATE("Video, high quality (.mp4)"), true },
        { "HD ProRes Video, *.mov", wxTRANSLATE("Video, HD ProRes (.mov)"), true },
        { "ProRes 4444 Video, *.mov", wxTRANSLATE("Video, ProRes 4444 (.mov)"), true },
        { "Lossless RGB Video, *.mov", wxTRANSLATE("Video, lossless RGB (.mov)"), true },
#ifndef __APPLE__
        { "Uncompressed Video, *.avi", wxTRANSLATE("Video, uncompressed (.avi)"), true },
#endif
        { "GIF Image, *.gif", wxTRANSLATE("GIF image (.gif)"), false },
        { "xLights/FPP, *.fseq", wxTRANSLATE("xLights and FPP sequence (.fseq)"), false },
        { "FPP Sub sequence. *.eseq", wxTRANSLATE("FPP sub-sequence (.eseq)"), false },
        { "FPP Compressed Sub sequence. *.eseq", wxTRANSLATE("FPP sub-sequence, compressed (.eseq)"), false },
        { "Lcb, LOR Clipboard *.lcb", wxTRANSLATE("LOR clipboard (.lcb)"), false },
        { "Lcb, LOR S5 Clipboard *.lcb", wxTRANSLATE("LOR S5 clipboard (.lcb)"), false },
        { "Vir, Vixen Routine file. *.vir", wxTRANSLATE("Vixen routine (.vir)"), false },
        { "HLS, Hinkle Lighte Sequencer *.hlsnc", wxTRANSLATE("Hinkle Lighting Sequencer (.hlsnc)"), false },
        { "LSP, Light Show Pro ", wxTRANSLATE("Light Show Pro"), false },
        { "Minleon Network Effects Controller, *.bin", wxTRANSLATE("Minleon Network Effects Controller (.bin)"), true },
    };
}

SeqExportDialog::SeqExportDialog(wxWindow* parent, const std::string& model) :
    wxDialog(parent, wxID_ANY, _("Export Model"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    _model(model)
{
    ListBoxFormat = new wxListBox(this, wxID_ANY);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(new wxStaticText(this, wxID_ANY, _("File format")), 0, wxALL, FromDIP(8));
    sizer->Add(ListBoxFormat, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(8));
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, FromDIP(8));
    SetSizer(sizer);
    ButtonOk = static_cast<wxButton*>(FindWindow(wxID_OK));
    ButtonOk->SetLabel(_("Export..."));
    ListBoxFormat->SetFocus();

    // Double-clicking a format is the same as picking it and clicking Export.
    ListBoxFormat->Bind(wxEVT_LISTBOX_DCLICK, &SeqExportDialog::OnButtonOkClick, this);
    ListBoxFormat->Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { ValidateWindow(); });
    ButtonOk->Bind(wxEVT_BUTTON, &SeqExportDialog::OnButtonOkClick, this);
    ValidateWindow();
}

void SeqExportDialog::ModelExportTypes(bool noVideo, bool isGroup)
{
    wxString last;
    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        config->Read("xLightsLastExportType", &last, "");
    }

    ListBoxFormat->Clear();
    int selection = 0;
    for (const auto& format : EXPORT_FORMATS) {
        // A group has no single buffer to export; only its channels in a sparse fseq.
        if (isGroup ? wxString(format.id) != "xLights/FPP, *.fseq" : (noVideo && format.needsBuffer)) {
            continue;
        }
        const int item = ListBoxFormat->Append(wxGetTranslation(format.name), new wxStringClientData(format.id));
        if (last == format.id) {
            selection = item;
        }
    }
    ListBoxFormat->SetSelection(selection);

    // Grow the listbox so every format is visible without scrolling. The item
    // count isn't known until here, so size it now and re-fit the dialog.
    const int rowHeight = ListBoxFormat->GetCharHeight() + FromDIP(6);
    ListBoxFormat->SetMinSize(wxSize(FromDIP(340), std::max((int)ListBoxFormat->GetCount(), 5) * rowHeight + FromDIP(8)));
    GetSizer()->SetSizeHints(this);
    CenterOnParent();

    ValidateWindow();
}

void SeqExportDialog::SetExportType(bool selectedEffects, bool render)
{
    wxString title;
    if (render && selectedEffects) {
        title = _("Render and Export Selected Effects");
    } else if (render) {
        title = _("Render and Export Model");
    } else if (selectedEffects) {
        title = _("Export Selected Effects");
    } else {
        title = _("Export Model");
    }
    SetTitle(title + " - " + _model);
}

wxString SeqExportDialog::GetExportFormat() const
{
    const int selection = ListBoxFormat->GetSelection();
    if (selection == wxNOT_FOUND) {
        return wxEmptyString;
    }
    return static_cast<wxStringClientData*>(ListBoxFormat->GetClientObject(selection))->GetData();
}

// Build the default output path (show/fseq dir + model name + format extension)
// used to seed the native Save As dialog.
wxString SeqExportDialog::GetDefaultName() const
{
    wxString fmt = GetExportFormat();
    wxString cwd = xLightsFrame::CurrentDir;
    wxString fsd = ((xLightsFrame*)GetParent())->GetFseqDirectory();
    if (fsd == "") {
        fsd = cwd;
    }
    wxFileName name(cwd, _model);
    if (fmt == "Lcb, LOR Clipboard *.lcb" || fmt == "Lcb, LOR S5 Clipboard *.lcb") {
        name.SetExt("lcb");
    } else if (fmt == "Vir, Vixen Routine file. *.vir") {
        name.SetExt("vir");
    } else if (fmt == "LSP, Light Show Pro ") {
        name.SetExt("");
    } else if (fmt == "HLS, Hinkle Lighte Sequencer *.hlsnc") {
        name.SetExt("hlsnc");
    } else if (fmt == "FPP Sub sequence. *.eseq") {
        name.SetPath(fsd);
        name.SetExt("eseq");
    } else if (fmt == "FPP Compressed Sub sequence. *.eseq") {
        name.SetPath(fsd);
        name.SetExt("eseq");
    } else if (fmt == "xLights/FPP, *.fseq") {
        name.SetPath(fsd);
        name.SetExt("fseq");
    } else if (fmt == "Compressed Video, *.mp4") {
        name.SetExt("mp4");
    } else if (fmt == "High Quality Compressed Video, *.mp4") {
        name.SetExt("mp4");
    } else if (fmt == "HD ProRes Video, *.mov") {
        name.SetExt("mov");
    } else if (fmt == "Uncompressed Video, *.avi") {
        name.SetExt("avi");
    } else if (fmt == "Lossless RGB Video, *.mov") {
        name.SetExt("mov");
    } else if (fmt == "ProRes 4444 Video, *.mov") {
        name.SetExt("mov");
    } else if (fmt == "Minleon Network Effects Controller, *.bin") {
        name.SetExt("bin");
    } else if (fmt == "GIF Image, *.gif") {
        name.SetExt("gif");
    }
    return name.GetFullPath();
}

wxString SeqExportDialog::GetWildcardForFormat() const
{
    wxString fmt = GetExportFormat();

    if (fmt == "Lcb, LOR Clipboard *.lcb" || fmt == "Lcb, LOR S5 Clipboard *.lcb") {
        return "LOR Clipboard (*.lcb)|*.lcb";
    } else if (fmt == "Vir, Vixen Routine file. *.vir") {
        return "Vixen Routine File (*.vir)|*.vir";
    } else if (fmt == "LSP, Light Show Pro ") {
        return "Light Show Pro (*.*)|*.*";
    } else if (fmt == "HLS, Hinkle Lighte Sequencer *.hlsnc") {
        return "Hinkle Light Sequencer (*.hlsnc)|*.hlsnc";
    } else if (fmt == "FPP Sub sequence. *.eseq") {
        return "FPP Sub Sequence (*.eseq)|*.eseq";
    } else if (fmt == "FPP Compressed Sub sequence. *.eseq") {
        return "FPP Compressed Sub Sequence (*.eseq)|*.eseq";
    } else if (fmt == "xLights/FPP, *.fseq") {
        return "xLights/FPP (*.fseq)|*.fseq";
    } else if (fmt == "Compressed Video, *.mp4") {
        return "Video (*.mp4)|*.mp4";
    } else if (fmt == "HD ProRes Video, *.mov") {
        return "HD ProRes Video (*.mov)|*.mov";
    } else if (fmt == "Uncompressed Video, *.avi") {
        return "Video (*.avi)|*.avi";
    } else if (fmt == "High Quality Compressed Video, *.mp4") {
        return "Video (*.mp4)|*.mp4";
    } else if (fmt == "Lossless RGB Video, *.mov") {
        return "Lossless RGB Video (*.mov)|*.mov";
    } else if (fmt == "ProRes 4444 Video, *.mov") {
        return "ProRes 4444 Video (*.mov)|*.mov";
    } else if (fmt == "Minleon Network Effects Controller, *.bin") {
        return "Minleon Network Effects Controller (*.bin)|*.bin";
    } else if (fmt == "GIF Image, *.gif") {
        return "GIF Image (*.gif)|*.gif";
    }
    return wxEmptyString;
}

// Open the native Save As dialog seeded with the default name. On macOS this is
// the only way to obtain a writable security scope for a user-chosen location;
// a path the user merely typed has no powerbox grant and ObtainAccessToURL()
// can't create a bookmark for a not-yet-existing file.
bool SeqExportDialog::PromptForFilename()
{
    wxFileName fn(GetDefaultName());
    wxString result = wxFileSelector(_("Choose output file"), fn.GetPath(), fn.GetFullName(), wxEmptyString, GetWildcardForFormat(), wxFD_SAVE | wxFD_OVERWRITE_PROMPT, this);
    if (result.IsEmpty()) {
        return false;
    }
    _filename = result.ToStdString();
    return true;
}

void SeqExportDialog::OnButtonOkClick(wxCommandEvent& event)
{
    if (ListBoxFormat->GetSelection() == wxNOT_FOUND) {
        return;
    }

    // Warn if the user picked the deprecated uncompressed AVI format. Modern
    // macOS AVFoundation has dropped its AVI decoder, so the resulting file
    // can't be read back on a Mac. The "lossless RGB" option gives the same
    // bit-exact RGB output and decodes natively on all platforms.
    if (GetExportFormat() == "Uncompressed Video, *.avi") {
        wxString msg =
            "Uncompressed .avi files cannot be opened on a Mac, and later versions of xLights will not play them.\n\n"
            "\"Video, lossless RGB (.mov)\" has the same quality and works on every platform.\n\n"
            "Export as .avi anyway?";
        int answer = wxMessageBox(msg, "Export Uncompressed Video",
                                  wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this);
        if (answer != wxYES) {
            // Leave the dialog open so the user can pick a different format.
            return;
        }
    }

    if (!PromptForFilename()) {
        // User cancelled the Save As dialog; keep the export dialog open.
        return;
    }

    auto* config = GetXLightsConfig();
    if (config != nullptr) {
        config->Write("xLightsLastExportType", GetExportFormat());
        config->Flush();
    }
    EndDialog(wxID_OK);
}

void SeqExportDialog::ValidateWindow()
{
    ButtonOk->Enable(ListBoxFormat->GetSelection() != wxNOT_FOUND);
}
