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

#include <string>

class Model;
class wxButton;
class wxListBox;

// Edits the aliases of a model, a group or a submodel.
class EditAliasesDialog : public wxDialog {
public:
    EditAliasesDialog(wxWindow* parent, Model* m);

private:
    void ValidateWindow();
    // Asks for a name that is not in the list yet. row is the one it will replace, or -1.
    wxString AskForAlias(const wxString& title, int row);
    void AddAlias();
    void EditAlias();
    void DeleteAlias();
    void MoveAlias(int offset);

    Model* _m = nullptr;
    wxListBox* _list;
    wxButton* _edit;
    wxButton* _delete;
    wxButton* _up;
    wxButton* _down;
};
