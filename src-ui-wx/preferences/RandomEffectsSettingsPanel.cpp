/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "RandomEffectsSettingsPanel.h"
#include "PreferencesLayout.h"

#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/string.h>

#include <wx/preferences.h>
#include <wx/statbmp.h>
#include "effectpanels/EffectIconCache.h"
#include "effects/RenderableEffect.h"
#include "xLightsMain.h"


BEGIN_EVENT_TABLE(RandomEffectsSettingsPanel,wxPanel)
END_EVENT_TABLE()

RandomEffectsSettingsPanel::RandomEffectsSettingsPanel(wxWindow* parent, xLightsFrame *f, wxWindowID id,const wxPoint& pos,const wxSize& size) : frame(f)
{
	Create(parent, id, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("id"));
    auto* effects = new wxFlexGridSizer(0, 4, FromDIP(8), FromDIP(20));
    const wxArrayString &selected = frame->RandomEffectsToUse();
    for (int i = 0; i < (int)frame->GetEffectManager().size(); i++) {
        RenderableEffect* eff = frame->GetEffectManager()[i];
        wxString n = eff->Name();
        bool checked = selected.Index(n) >= 0;
        wxWindowID id = wxNewId();

        auto* rowSizer = new wxBoxSizer(wxHORIZONTAL);
        rowSizer->Add(new wxStaticBitmap(this, wxID_ANY, EffectIconCache::GetEffectIcon(eff, 16)), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(6));
        auto* cb = new wxCheckBox(this, id, n, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, n);
        cb->SetValue(checked);
        rowSizer->Add(cb, 0, wxALIGN_CENTER_VERTICAL);

        _effectCheckBoxes.push_back(cb);
        effects->Add(rowSizer, 0, wxALIGN_CENTER_VERTICAL);
        Connect(id,wxEVT_COMMAND_CHECKBOX_CLICKED,(wxObjectEventFunction)&RandomEffectsSettingsPanel::OnEffectCheckBoxClick);
    }

    PreferencesLayout layout(this);
    layout.AddHeading(_("Effects Used by Generate Random"));
    layout.AddWide(effects);
    layout.Finish();
}

RandomEffectsSettingsPanel::~RandomEffectsSettingsPanel()
{
}

bool RandomEffectsSettingsPanel::TransferDataToWindow() {
    return true;
}
bool RandomEffectsSettingsPanel::TransferDataFromWindow() {
    wxArrayString selected;
    for (wxCheckBox* cb : _effectCheckBoxes) {
        if (cb->IsChecked()) {
            selected.push_back(cb->GetName());
        }
    }
    frame->SetRandomEffectsToUse(selected);
    return true;
}
void RandomEffectsSettingsPanel::OnEffectCheckBoxClick(wxCommandEvent& event)
{
    if (wxPreferencesEditor::ShouldApplyChangesImmediately()) {
        TransferDataFromWindow();
    }
}
