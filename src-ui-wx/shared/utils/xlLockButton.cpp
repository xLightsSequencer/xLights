/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "xlLockButton.h"
#include <wx/settings.h>

#include "effectpanels/EffectPanelUtils.h"
#include "shared/utils/BitmapCache.h"

xlSizedBitmapButton::xlSizedBitmapButton(wxWindow *parent, wxWindowID id, const wxBitmapBundle &bitmap,
                           const wxPoint &pos, const wxSize &size,
                           long style, const wxValidator &validator,
                           const wxString &name)
: wxBitmapButton(parent, id, bitmap, pos, parent->FromDIP(size), style, validator, name)
{
}

xlSizedBitmapButton::~xlSizedBitmapButton()
{
}


xlLockButton::xlLockButton(wxWindow *parent, wxWindowID id, const wxBitmapBundle &bitmap,
                           const wxPoint &pos, const wxSize &size,
                           long style, const wxValidator &validator,
                           const wxString &name)
: xlSizedBitmapButton(parent, id, BitmapCache::GetLockIcon(false), pos, size, style, validator, name)
{
    SetToolTip(_("Lock/Unlock. If Locked then a \"Create Random Effects\" will NOT change this value."));
    Bind(wxEVT_SYS_COLOUR_CHANGED, &xlLockButton::OnSysColourChanged, this);
}

void xlLockButton::OnSysColourChanged(wxSysColourChangedEvent& event)
{
    event.Skip();
    SetBitmapLabel(BitmapCache::GetLockIcon(EffectPanelUtils::IsLocked(this)));
}

xlLockButton::~xlLockButton()
{
}
