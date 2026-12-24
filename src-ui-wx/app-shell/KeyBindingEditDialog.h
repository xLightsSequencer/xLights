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

#include <vector>

#include "KeyBindings.h"

class wxButton;
class wxCheckBox;
class wxChoice;
class wxListCtrl;
class wxListEvent;
class wxSearchCtrl;
class wxStaticText;
class wxTextCtrl;

class EffectManager;
class xLightsFrame;

class KeyBindingEditDialog : public wxDialog
{
    KeyBindingMap* _keyBindings = nullptr;
    KeyBindingMap _edited; // what Save writes and Cancel drops

    int _sortColumn = 0;
    bool _sortAscending = true;

    void CreateList();
    void SizeColumns();
    void LoadList();
    void UpdateRows();
    void SelectKey(int id);
    void ShowSelected();
    void ShowProblem(const KeyBinding* binding);
    void AddKey(const KeyBinding& binding);
    void RemoveSelected();
    KeyBinding* GetSelectedKeyBinding();

public:
    KeyBindingEditDialog(xLightsFrame* parent, KeyBindingMap* keyBindings, EffectManager* effectManager, wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize);

    wxSearchCtrl* SearchCtrl = nullptr;
    wxChoice* Choice_Scope = nullptr;
    wxListCtrl* ListCtrl_Bindings = nullptr;
    wxButton* Button_AddEffect = nullptr;
    wxButton* ButtonAddPreset = nullptr;
    wxButton* ButtonAddApplySetting = nullptr;
    wxButton* Button_Remove = nullptr;
    wxStaticText* StaticText_Action = nullptr;
    wxCheckBox* CheckBox_Control = nullptr;
    wxCheckBox* CheckBox_RawControl = nullptr;
    wxCheckBox* CheckBox_Alt = nullptr;
    wxCheckBox* CheckBox_Shift = nullptr;
    wxChoice* Choice_Key = nullptr;
    wxStaticText* StaticText_Effect = nullptr;
    wxChoice* Choice_Effect = nullptr;
    wxStaticText* StaticText_Preset = nullptr;
    wxChoice* Choice_Preset = nullptr;
    wxStaticText* StaticText_Settings = nullptr;
    wxTextCtrl* TextCtrl_Settings = nullptr;
    wxStaticText* StaticText_Problem = nullptr;

private:
    void OnListCtrl_BindingsKeyDown(wxListEvent& event);
    void OnListCtrl_BindingsColClick(wxListEvent& event);
    void OnShortcutChanged(wxCommandEvent& event);
    void OnButtonSaveClick(wxCommandEvent& event);
};
