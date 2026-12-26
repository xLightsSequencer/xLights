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

#include <wx/dialog.h>

class wxChoice;
class wxSpinCtrl;
class wxStaticText;
class wxTextCtrl;

class SubModelGenerateDialog : public wxDialog {
public:
    SubModelGenerateDialog(wxWindow* parent, int modelWidth, int modelHeight, int modelNodes);

    int GetCount() const;
    wxString GetBaseName() const;
    wxString GetType() const;

private:
    // How many columns or rows the parts are arranged in; the number of parts is a multiple of it.
    int GetStep() const;
    void UpdateRange();
    void UpdateResult();

    int _modelWidth;
    int _modelHeight;
    int _modelNodes;
    int _lastCount = 0;

    wxChoice* _type;
    wxSpinCtrl* _count;
    wxTextCtrl* _name;
    wxStaticText* _result;
};
