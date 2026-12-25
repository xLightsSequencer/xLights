/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/
 
#include <wx/button.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/string.h>

#include "settings/XLightsConfigAdapter.h"

#include "UpdaterDialog.h"

#include "utils/CurlManager.h"
#include "utils/ExternalHooks.h"

#include <wx/progdlg.h>
#include <wx/stdpaths.h>
#include <wx/filename.h>
#include <wx/filefn.h>
#include <wx/msgdlg.h>
#include <wx/utils.h>
#include <wx/app.h>

#include <atomic>
#include <thread>

#include <log.h>

UpdaterDialog::UpdaterDialog(wxWindow* parent, const wxString& currentVersion, const wxString& newVersion, const wxString& url)
: wxDialog(parent, wxID_ANY, _("xLights Update")), urlVersion(newVersion), downloadUrl(url)
{
    auto* top = new wxBoxSizer(wxVERTICAL);

    auto* heading = new wxStaticText(this, wxID_ANY, wxString::Format(_("xLights %s is available"), newVersion));
    heading->SetFont(heading->GetFont().Bold());
    top->Add(heading, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(16));
    StaticTextUpdateLabel = new wxStaticText(this, wxID_ANY, wxString::Format(_("You have %s."), currentVersion));
    top->Add(StaticTextUpdateLabel, 0, wxLEFT | wxRIGHT | wxTOP, FromDIP(16));

    auto* download = new wxButton(this, wxID_OK, _("Download"));
    ButtonUpdateIgnore = new wxButton(this, wxID_NO, _("Skip This Version"));
    auto* later = new wxButton(this, wxID_CANCEL, _("Remind Me Later"));
    auto* buttons = new wxStdDialogButtonSizer();
    buttons->AddButton(download);
    buttons->AddButton(ButtonUpdateIgnore);
    buttons->AddButton(later);
    buttons->Realize();
    top->Add(buttons, 0, wxALL | wxEXPAND, FromDIP(12));

    download->Bind(wxEVT_BUTTON, &UpdaterDialog::OnButtonDownloadNewRelease, this);
    ButtonUpdateIgnore->Bind(wxEVT_BUTTON, &UpdaterDialog::OnButtonUpdateIgnoreClick, this);
    later->Bind(wxEVT_BUTTON, &UpdaterDialog::OnButtonUpdateSkipClick, this);

    SetSizerAndFit(top);
    Center();
    SetEscapeId(wxID_CANCEL);
    // This opens by itself after startup, so a stray Enter or Space must not start the download.
    later->SetDefault();
    later->SetFocus();
}

UpdaterDialog::~UpdaterDialog()
{
}

void UpdaterDialog::DisableIgnore()
{
    ButtonUpdateIgnore->Hide();
    StaticTextUpdateLabel->SetLabel(StaticTextUpdateLabel->GetLabel() + "\n\n" + _("The new version is more than 6 months newer than yours."));
    StaticTextUpdateLabel->Wrap(FromDIP(400));
    GetSizer()->SetSizeHints(this);
    Center();
}

void UpdaterDialog::OnButtonDownloadNewRelease(wxCommandEvent& event)
{
    spdlog::debug("User has chosen to upgrade to version {}. URL: {}",
        urlVersion.ToStdString(), downloadUrl.ToStdString());

    // Download the release installer to the temp dir, named after the asset.
    wxString fname = downloadUrl.AfterLast('/');
    if (fname.empty()) {
        fname = "xLights-" + urlVersion + (downloadUrl.EndsWith("AppImage") ? ".AppImage" : ".exe");
    }
    const wxString localPath = wxFileName(wxStandardPaths::Get().GetTempDir(), fname).GetFullPath();
    const std::string url = downloadUrl.ToStdString();
    const std::string out = localPath.ToStdString();

    // Download on a worker thread and poll progress on the UI thread so the
    // dialog stays responsive/cancellable (mirrors Waveform.cpp's model
    // download). The CurlManager progress callback reports per-mille (0..1000).
    wxProgressDialog prog("Downloading update",
        "Downloading xLights " + urlVersion + " ...", 1000, this,
        wxPD_APP_MODAL | wxPD_AUTO_HIDE | wxPD_CAN_ABORT | wxPD_ELAPSED_TIME | wxPD_REMAINING_TIME);

    std::atomic<bool> dlDone(false), dlOk(false), dlAbort(false);
    std::atomic<int> dlPct(0);
    std::thread worker([&] {
        auto cb = [&dlPct, &dlAbort](int pos) -> bool {
            dlPct.store(pos);
            return !dlAbort.load();
        };
        dlOk = CurlManager::HTTPSGetFile(url, out, {}, {}, 600, cb);
        dlDone.store(true);
    });

    bool cancelled = false;
    while (!dlDone.load()) {
        if (!prog.Update(dlPct.load())) {
            dlAbort.store(true);
            cancelled = true;
            break;
        }
        wxMilliSleep(50);
        wxTheApp->Yield(true);
    }
    worker.join();
    prog.Hide();

    if (cancelled) {
        spdlog::debug("Update download cancelled by the user.");
        if (FileExists(out)) {
            ::wxRemoveFile(localPath);
        }
        return; // leave the updater dialog open
    }

    if (!dlOk.load() || !FileExists(out)) {
        spdlog::warn("Update download failed; opening the download page in a browser instead.");
        wxMessageBox("Download failed. Opening the download page in your browser instead.",
            "Update", wxOK | wxICON_WARNING, this);
        ::wxLaunchDefaultBrowser(downloadUrl);
        GetXLightsConfig()->Write("SkipVersion", "");
        EndDialog(wxID_OK);
        return;
    }

    GetXLightsConfig()->Write("SkipVersion", "");

#ifdef __WXMSW__
    if (wxMessageBox(
            "Download complete.\n\nxLights will now close and the installer will launch to finish the update.",
            "Update ready", wxOK | wxCANCEL | wxICON_INFORMATION, this) == wxOK) {
        // Launch the installer detached, then ask xLights to close so the
        // installer can replace the running files (normal save prompts apply).
        if (::wxExecute("\"" + localPath + "\"", wxEXEC_ASYNC) == 0) {
            wxMessageBox("Could not launch the installer.\nIt was saved to:\n" + localPath,
                "Update", wxOK | wxICON_ERROR, this);
            return;
        }
        EndDialog(wxID_OK);
        if (GetParent() != nullptr) {
            GetParent()->Close();
        }
    }
#else
    // Non-Windows: the asset is not a self-running Windows installer, so just
    // tell the user where it was saved.
    wxMessageBox("Downloaded to:\n" + localPath, "Update downloaded", wxOK | wxICON_INFORMATION, this);
    EndDialog(wxID_OK);
#endif
}

void UpdaterDialog::OnButtonUpdateSkipClick(wxCommandEvent& event)
{
    spdlog::debug("User has chosen to skip upgrade to version {}.", urlVersion.ToStdString());
    auto* config = GetXLightsConfig();
    config->Write("SkipVersion","");
    EndDialog(wxID_CANCEL);
}

void UpdaterDialog::OnButtonUpdateIgnoreClick(wxCommandEvent& event)
{
    spdlog::debug("User has chosen to ignore upgrade to version {}.", urlVersion.ToStdString());
    auto* config = GetXLightsConfig();
    config->Write("SkipVersion", urlVersion);
    EndDialog(wxID_CLOSE);
}
