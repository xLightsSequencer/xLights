#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/listctrl.h>

#include "wxUtilities.h"

// On macOS wxListCtrl writes the selected row in black on grey while another control
// has the focus, which can't be read in dark mode. There this one always draws the
// row as it does with the focus: white on the accent colour.
class xlListCtrl : public wxListCtrl {
public:
    using wxListCtrl::wxListCtrl;

#ifdef __WXOSX__
    bool HasFocus() const override { return wxListCtrl::HasFocus() || IsDarkMode(); }
#endif
};
