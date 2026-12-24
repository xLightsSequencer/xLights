/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "AboutDialog.h"

#include <wx/bmpbndl.h>
#include <wx/button.h>
#include <wx/hyperlink.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/stattext.h>
#include <wx/string.h>

AboutDialog::AboutDialog(wxWindow* parent, const wxString& title, const wxBitmapBundle& icon, const wxString& version, const wxString& legalText, const wxString& licenseUrl)
: wxDialog(parent, wxID_ANY, title)
{
    const int margin = FromDIP(16);
    auto* top = new wxBoxSizer(wxVERTICAL);

    auto* header = new wxBoxSizer(wxHORIZONTAL);
    header->Add(new wxStaticBitmap(this, wxID_ANY, icon), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    auto* product = new wxBoxSizer(wxVERTICAL);
    auto* name = new wxStaticText(this, wxID_ANY, L"xLights\u2122");
    name->SetFont(name->GetFont().Bold().Scaled(1.4f));
    product->Add(name, 0, wxBOTTOM, FromDIP(4));
    product->Add(new wxStaticText(this, wxID_ANY, version));
    header->Add(product, 0, wxALIGN_CENTER_VERTICAL);
    top->Add(header, 0, wxLEFT | wxRIGHT | wxTOP, margin);

    auto* legal = new wxStaticText(this, wxID_ANY, legalText);
    legal->Wrap(FromDIP(700));
    top->Add(legal, 0, wxLEFT | wxRIGHT | wxTOP, margin);

    auto* bottom = new wxBoxSizer(wxHORIZONTAL);
    auto addLink = [&](const wxString& label, const wxString& url) {
        bottom->Add(new wxHyperlinkCtrl(this, wxID_ANY, label, url), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    };
    addLink(_("Privacy Policy"), "https://xlights.org/privacy-policy/");
    if (!licenseUrl.empty()) {
        addLink(_("End User License Agreement"), licenseUrl);
    }
    bottom->AddStretchSpacer();
    bottom->Add(CreateStdDialogButtonSizer(wxCLOSE), 0, wxALIGN_CENTER_VERTICAL);
    top->Add(bottom, 0, wxALL | wxEXPAND, margin);

    if (auto* close = wxDynamicCast(FindWindow(wxID_CLOSE), wxButton)) {
        close->SetDefault();
        close->SetFocus();
    }

    SetSizerAndFit(top);
    CentreOnParent();
}

AboutDialog::~AboutDialog()
{
}
