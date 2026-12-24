
/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "KeyBindingEditDialog.h"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/display.h>
#include <wx/intl.h>
#include <wx/listctrl.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include <algorithm>

#include "effects/EffectManager.h"
#include "effects/RenderableEffect.h"
#include "xLightsMain.h"
#include "shared/utils/wxUtilities.h"

namespace {
    enum Column { COL_ACTION, COL_SHORTCUT, COL_WHERE };

    // The effect, preset and setting shortcuts are made by the user; the others are xLights commands, which can only lose their key.
    bool IsUserMade(const KeyBinding& b) {
        return b.GetType() == "EFFECT" || b.GetType() == "PRESET" || b.GetType() == "APPLYSETTING";
    }

    wxString ActionText(const KeyBinding& b) {
        if (b.GetType() == "EFFECT") {
            const wxString effect = _("Insert effect: ") + FromUTF8(b.GetEffectName());
            return b.GetEffectString().empty() ? effect : effect + " (" + FromUTF8(b.GetEffectString()) + ")";
        }
        if (b.GetType() == "PRESET") {
            return _("Insert preset: ") + FromUTF8(b.GetEffectName());
        }
        if (b.GetType() == "APPLYSETTING") {
            return _("Apply setting: ") + FromUTF8(b.GetEffectString());
        }
        wxString tip = b.GetTip();
        if (tip.EndsWith(".")) {
            tip.RemoveLast();
        }
        return tip.empty() ? wxString(b.GetType()) : tip;
    }

    wxString WhereText(const KeyBinding& b) {
        switch (b.GetScope()) {
        case KBSCOPE::Setup:
            return _("Controllers");
        case KBSCOPE::Layout:
            return _("Layout");
        case KBSCOPE::Sequence:
            return _("Sequencer");
        default:
            return _("Any tab");
        }
    }

    // In the order of Choice_Scope, whose first entry shows everything.
    constexpr KBSCOPE SCOPES[] = { KBSCOPE::Sequence, KBSCOPE::Layout, KBSCOPE::All };
}

KeyBindingEditDialog::KeyBindingEditDialog(xLightsFrame* parent, KeyBindingMap* keyBindings, EffectManager* effectManager, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    wxDialog(parent, id, _("Edit Key Bindings"), pos, size, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _keyBindings(keyBindings), _edited(*keyBindings) {
    const int gap = FromDIP(5);
    const int margin = FromDIP(12);

    SearchCtrl = new wxSearchCtrl(this, wxID_ANY);
    SearchCtrl->SetDescriptiveText(_("Search actions and keys"));
#ifdef __WXOSX__
    SearchCtrl->ShowCancelButton(true); // the Mac hides it by itself while there is no text
#endif
    auto* scopeLabel = new wxStaticText(this, wxID_ANY, _("Show:"));
    Choice_Scope = new wxChoice(this, wxID_ANY);
    Choice_Scope->Append(_("All shortcuts"));
    Choice_Scope->Append(_("Sequencer tab"));
    Choice_Scope->Append(_("Layout tab"));
    Choice_Scope->Append(_("Any tab"));
    Choice_Scope->SetSelection(0);

    CreateList();

    Button_AddEffect = new wxButton(this, wxID_ANY, _("Add Effect"));
    Button_AddEffect->SetToolTip(_("Add a shortcut that inserts an effect"));
    ButtonAddPreset = new wxButton(this, wxID_ANY, _("Add Preset"));
    ButtonAddPreset->SetToolTip(_("Add a shortcut that inserts an effect preset"));
    ButtonAddApplySetting = new wxButton(this, wxID_ANY, _("Add Effect Setting"));
    ButtonAddApplySetting->SetToolTip(_("Add a shortcut that changes a setting of the selected effects"));
    Button_Remove = new wxButton(this, wxID_ANY, _("Clear Shortcut")); // the longer of its two names
    Button_Remove->SetMinSize(Button_Remove->GetBestSize());

    StaticText_Action = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
    StaticText_Action->SetFont(StaticText_Action->GetFont().Bold());

    auto* form = new wxFlexGridSizer(2, gap, FromDIP(10));
    form->AddGrowableCol(1);
    auto newLabel = [this](const wxString& text) {
#ifdef __WXOSX__
        return new wxStaticText(this, wxID_ANY, text + ":");
#else
        return new wxStaticText(this, wxID_ANY, text);
#endif
    };
    auto addLabel = [form](wxStaticText* label) {
#ifdef __WXOSX__
        form->Add(label, 0, wxALIGN_RIGHT | wxALIGN_CENTER_VERTICAL);
#else
        form->Add(label, 0, wxALIGN_LEFT | wxALIGN_CENTER_VERTICAL);
#endif
    };

    addLabel(newLabel(_("Shortcut")));
#ifdef __WXOSX__
    CheckBox_RawControl = new wxCheckBox(this, wxID_ANY, L"Control \u2303");
    CheckBox_Alt = new wxCheckBox(this, wxID_ANY, L"Option \u2325");
    CheckBox_Shift = new wxCheckBox(this, wxID_ANY, L"Shift \u21E7");
    CheckBox_Control = new wxCheckBox(this, wxID_ANY, L"Command \u2318");
    wxCheckBox* const modifiers[] = { CheckBox_RawControl, CheckBox_Alt, CheckBox_Shift, CheckBox_Control };
#else
    CheckBox_Control = new wxCheckBox(this, wxID_ANY, _("Ctrl"));
    CheckBox_RawControl = new wxCheckBox(this, wxID_ANY, _("Ctrl (Control on a Mac)"));
    CheckBox_Alt = new wxCheckBox(this, wxID_ANY, _("Alt"));
    CheckBox_Shift = new wxCheckBox(this, wxID_ANY, _("Shift"));
    wxCheckBox* const modifiers[] = { CheckBox_Control, CheckBox_RawControl, CheckBox_Alt, CheckBox_Shift };
#endif
    Choice_Key = new wxChoice(this, wxID_ANY);
    Choice_Key->Append(_("No key"));
    for (const auto& it : KeyBinding::GetPossibleKeys()) {
        Choice_Key->Append(KeyBinding::KeyName(it));
    }
    auto* shortcut = new wxBoxSizer(wxHORIZONTAL);
    for (auto* box : modifiers) {
        shortcut->Add(box, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));
        box->Bind(wxEVT_CHECKBOX, &KeyBindingEditDialog::OnShortcutChanged, this);
    }
    shortcut->Add(Choice_Key, 0, wxALIGN_CENTER_VERTICAL);
    form->Add(shortcut);

    StaticText_Preset = newLabel(_("Preset"));
    addLabel(StaticText_Preset);
    Choice_Preset = new wxChoice(this, wxID_ANY);
    for (const auto& it : parent->GetPresets()) {
        Choice_Preset->Append(FromUTF8(it));
    }
    Choice_Preset->SetMinSize(wxSize(FromDIP(200), -1));
    form->Add(Choice_Preset, 0, wxEXPAND);
    StaticText_Effect = newLabel(_("Effect"));
    addLabel(StaticText_Effect);
    Choice_Effect = new wxChoice(this, wxID_ANY);
    for (const auto& it : *effectManager) {
        Choice_Effect->Append(it->Name());
    }
    form->Add(Choice_Effect);
    StaticText_Settings = newLabel(_("Settings"));
    addLabel(StaticText_Settings);
    TextCtrl_Settings = new wxTextCtrl(this, wxID_ANY);
    TextCtrl_Settings->SetHint("T_TEXTCTRL_Fadein=1.00,T_TEXTCTRL_Fadeout=1.00");
    form->Add(TextCtrl_Settings, 0, wxEXPAND);

    // Room for the largest form, so the list keeps its size from one shortcut to the next.
    form->Show(StaticText_Preset, false);
    form->Show(Choice_Preset, false);
    form->SetMinSize(wxSize(-1, form->CalcMin().y));

    StaticText_Problem = new wxStaticText(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END | wxST_NO_AUTORESIZE);
    StaticText_Problem->SetForegroundColour(RedOrLightRed());

    auto* filter = new wxBoxSizer(wxHORIZONTAL);
    filter->Add(SearchCtrl, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    filter->Add(scopeLabel, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    filter->Add(Choice_Scope, 0, wxALIGN_CENTER_VERTICAL);
    auto* listButtons = new wxBoxSizer(wxHORIZONTAL);
    listButtons->Add(Button_AddEffect, 0, wxRIGHT, gap);
    listButtons->Add(ButtonAddPreset, 0, wxRIGHT, gap);
    listButtons->Add(ButtonAddApplySetting, 0, wxRIGHT, margin);
    listButtons->AddStretchSpacer();
    listButtons->Add(Button_Remove);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(filter, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(ListCtrl_Bindings, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(listButtons, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(StaticText_Action, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->AddSpacer(gap);
    sizer->Add(form, 0, wxEXPAND | wxLEFT | wxRIGHT, margin);
    sizer->Add(StaticText_Problem, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    if (auto* buttons = CreateSeparatedButtonSizer(wxOK | wxCANCEL)) {
        sizer->Add(buttons, 0, wxEXPAND | wxALL, margin);
    }
    if (auto* save = FindWindow(wxID_OK)) {
        save->SetLabel(_("Save"));
    }

    SearchCtrl->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { LoadList(); });
    SearchCtrl->Bind(wxEVT_SEARCH, [](wxCommandEvent&) {}); // so Enter does not press Save
    SearchCtrl->Bind(wxEVT_SEARCH_CANCEL, [this](wxCommandEvent&) { SearchCtrl->Clear(); });
    Choice_Scope->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { LoadList(); });
    Button_AddEffect->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        AddKey(KeyBinding(std::string(), false, "On", "", "2020.15", false, false, false));
    });
    ButtonAddPreset->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        AddKey(KeyBinding(false, std::string(), std::string(), false, false, false, false));
    });
    ButtonAddApplySetting->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        AddKey(KeyBinding(false, std::string(), std::string(), "2020.15", false, false, false, false));
    });
    Button_Remove->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { RemoveSelected(); });
    Choice_Key->Bind(wxEVT_CHOICE, &KeyBindingEditDialog::OnShortcutChanged, this);
    Choice_Effect->Bind(wxEVT_CHOICE, &KeyBindingEditDialog::OnShortcutChanged, this);
    Choice_Preset->Bind(wxEVT_CHOICE, &KeyBindingEditDialog::OnShortcutChanged, this);
    TextCtrl_Settings->Bind(wxEVT_TEXT, &KeyBindingEditDialog::OnShortcutChanged, this);
    Bind(wxEVT_BUTTON, &KeyBindingEditDialog::OnButtonSaveClick, this, wxID_OK);

    LoadList();

    SetSizerAndFit(sizer);
    wxSize start = FromDIP(wxSize(760, 640));
    start.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(start);
    CentreOnParent();
    SearchCtrl->SetFocus();
}

void KeyBindingEditDialog::CreateList() {
    ListCtrl_Bindings = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, FromDIP(wxSize(480, 120)), wxLC_REPORT | wxLC_SINGLE_SEL);
    ListCtrl_Bindings->AppendColumn(_("Action"), wxLIST_FORMAT_LEFT, FromDIP(240));
    ListCtrl_Bindings->AppendColumn(_("Shortcut"), wxLIST_FORMAT_LEFT, FromDIP(170));
    ListCtrl_Bindings->AppendColumn(_("Works In"), wxLIST_FORMAT_LEFT, FromDIP(90));

    ListCtrl_Bindings->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        SizeColumns();
        event.Skip();
    });
    ListCtrl_Bindings->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent&) { ShowSelected(); });
    // Also sent when another row is about to be selected, so look only once that is done.
    ListCtrl_Bindings->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent&) { CallAfter(&KeyBindingEditDialog::ShowSelected); });
    ListCtrl_Bindings->Bind(wxEVT_LIST_ITEM_ACTIVATED, [this](wxListEvent&) { Choice_Key->SetFocus(); });
    ListCtrl_Bindings->Bind(wxEVT_LIST_KEY_DOWN, &KeyBindingEditDialog::OnListCtrl_BindingsKeyDown, this);
    ListCtrl_Bindings->Bind(wxEVT_LIST_COL_CLICK, &KeyBindingEditDialog::OnListCtrl_BindingsColClick, this);
}

void KeyBindingEditDialog::SizeColumns() {
    const int others = ListCtrl_Bindings->GetColumnWidth(COL_SHORTCUT) + ListCtrl_Bindings->GetColumnWidth(COL_WHERE);
    const int scrollBar = wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this);
    const int width = ListCtrl_Bindings->GetSize().x - others - scrollBar - FromDIP(6);
    ListCtrl_Bindings->SetColumnWidth(COL_ACTION, std::max(width, FromDIP(150)));
}

KeyBinding* KeyBindingEditDialog::GetSelectedKeyBinding() {
    const long row = ListCtrl_Bindings->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    return row < 0 ? nullptr : &_edited.GetBinding((int)ListCtrl_Bindings->GetItemData(row));
}

void KeyBindingEditDialog::LoadList() {
#ifndef __WXOSX__
    SearchCtrl->ShowCancelButton(!SearchCtrl->IsEmpty());
#endif
    const KeyBinding* selected = GetSelectedKeyBinding();
    const int selectedId = selected == nullptr ? -1 : selected->GetId();

    struct Row {
        wxString text[3];
        int id;
    };
    std::vector<Row> rows;
    const wxString search = SearchCtrl->GetValue().Trim().Trim(false).Lower();
    const int scope = Choice_Scope->GetSelection();
    for (const auto& it : _edited.GetBindings()) {
        if (it.InScope(KBSCOPE::Invalid) || (scope > 0 && !it.InScope(SCOPES[scope - 1]))) {
            continue;
        }
        Row row{ { ActionText(it), it.ShortcutText(), WhereText(it) }, it.GetId() };
        if (!search.empty() && !(row.text[COL_ACTION] + "\n" + row.text[COL_SHORTCUT] + "\n" + it.GetType()).Lower().Contains(search)) {
            continue;
        }
        rows.push_back(row);
    }
    std::stable_sort(rows.begin(), rows.end(), [this](const Row& a, const Row& b) {
        const wxString& ta = a.text[_sortColumn];
        const wxString& tb = b.text[_sortColumn];
        if (ta.empty() != tb.empty()) {
            return tb.empty(); // actions without a shortcut always come last
        }
        const int order = ta.CmpNoCase(tb);
        return _sortAscending ? order < 0 : order > 0;
    });

    ListCtrl_Bindings->Freeze();
    ListCtrl_Bindings->DeleteAllItems();
    for (const auto& row : rows) {
        const long item = ListCtrl_Bindings->InsertItem(ListCtrl_Bindings->GetItemCount(), row.text[COL_ACTION]);
        ListCtrl_Bindings->SetItemData(item, row.id);
    }
    UpdateRows();
    ListCtrl_Bindings->ShowSortIndicator(_sortColumn, _sortAscending);
    ListCtrl_Bindings->Thaw();
    SelectKey(selectedId);
}

void KeyBindingEditDialog::UpdateRows() {
    for (int i = 0; i < ListCtrl_Bindings->GetItemCount(); ++i) {
        const KeyBinding& b = _edited.GetBinding((int)ListCtrl_Bindings->GetItemData(i));
        const bool duplicate = b.GetKey() != WXK_NONE && _edited.IsDuplicateKey(b);
        const wxString text[] = { ActionText(b), duplicate ? b.ShortcutText() + _(" (duplicate)") : b.ShortcutText(), WhereText(b) };
        for (int col = COL_ACTION; col <= COL_WHERE; ++col) {
            if (ListCtrl_Bindings->GetItemText(i, col) != text[col]) {
                ListCtrl_Bindings->SetItem(i, col, text[col]);
            }
        }
        if (duplicate) {
            ListCtrl_Bindings->SetItemTextColour(i, RedOrLightRed());
        } else if (ListCtrl_Bindings->GetItemTextColour(i) == RedOrLightRed()) {
            ListCtrl_Bindings->SetItemTextColour(i, ListCtrl_Bindings->GetTextColour());
        }
    }
}

void KeyBindingEditDialog::SelectKey(int id) {
    long row = ListCtrl_Bindings->FindItem(-1, (wxUIntPtr)id);
    if (row < 0 && ListCtrl_Bindings->GetItemCount() > 0) {
        row = 0;
    }
    if (row >= 0) {
        ListCtrl_Bindings->SetItemState(row, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
        ListCtrl_Bindings->EnsureVisible(row);
    }
    ShowSelected();
}

void KeyBindingEditDialog::ShowSelected() {
    const KeyBinding* b = GetSelectedKeyBinding();
    const std::string type = b == nullptr ? "" : b->GetType();

    CheckBox_Control->SetValue(b != nullptr && b->RequiresControl());
    CheckBox_RawControl->SetValue(b != nullptr && b->RequiresRawControl());
    CheckBox_Alt->SetValue(b != nullptr && b->RequiresAlt());
    CheckBox_Shift->SetValue(b != nullptr && b->RequiresShift());
    int key = b == nullptr ? (int)WXK_NONE : (int)b->GetKey();
    if (key >= 'A' && key <= 'Z') {
        key += 'a' - 'A';
    }
    const auto& keys = KeyBinding::GetPossibleKeys();
    const auto it = std::find(keys.begin(), keys.end(), (wxKeyCode)key);
    if (it != keys.end()) {
        Choice_Key->SetSelection(1 + (int)(it - keys.begin()));
    } else {
        Choice_Key->SetSelection(key == WXK_NONE ? 0 : wxNOT_FOUND);
    }
    for (wxWindow* w : { (wxWindow*)CheckBox_Control, (wxWindow*)CheckBox_RawControl, (wxWindow*)CheckBox_Alt, (wxWindow*)CheckBox_Shift, (wxWindow*)Choice_Key }) {
        w->Enable(b != nullptr);
    }
#ifndef __WXOSX__
    // Only differs from Ctrl on a Mac, but some default shortcuts have it, and a shared show folder can too.
    CheckBox_RawControl->Show(b != nullptr && b->RequiresRawControl());
#endif

    if (type == "EFFECT" && !Choice_Effect->SetStringSelection(FromUTF8(b->GetEffectName()))) {
        Choice_Effect->SetSelection(wxNOT_FOUND);
    }
    if (type == "PRESET") {
        Choice_Preset->SetSelection(Choice_Preset->FindString(FromUTF8(b->GetEffectName()), true)); // presets can differ only in case
    }
    TextCtrl_Settings->ChangeValue(b == nullptr ? wxString() : FromUTF8(b->GetEffectString()));
    StaticText_Effect->Show(type == "EFFECT");
    Choice_Effect->Show(type == "EFFECT");
    StaticText_Preset->Show(type == "PRESET");
    Choice_Preset->Show(type == "PRESET");
    StaticText_Settings->Show(type == "EFFECT" || type == "APPLYSETTING");
    TextCtrl_Settings->Show(type == "EFFECT" || type == "APPLYSETTING");

    ShowProblem(b);
    Layout();
}

void KeyBindingEditDialog::ShowProblem(const KeyBinding* binding) {
    wxString problem;
    if (binding != nullptr) {
        if (binding->GetKey() != WXK_NONE) {
            const auto& all = _edited.GetBindings();
            const auto other = std::find_if(all.begin(), all.end(), [binding](const KeyBinding& b) { return b.IsDuplicateKey(*binding); });
            if (other != all.end()) {
                problem = wxString::Format(_("Only one can work: this shortcut is also set for \"%s\"."), ActionText(*other));
            }
        }
        if (binding->GetType() == "PRESET" && Choice_Preset->IsEmpty()) {
            problem = _("There are no effect presets yet. Save one in the Effect Presets panel of the sequencer first.");
        } else if (binding->GetType() == "PRESET" && Choice_Preset->GetSelection() == wxNOT_FOUND) {
            problem = _("Choose a preset, or this shortcut does nothing.");
        } else if (binding->GetType() == "APPLYSETTING" && binding->GetEffectString().empty()) {
            problem = _("Enter at least one setting, or this shortcut is not kept.");
        }
    }
    if (binding != nullptr) {
        StaticText_Action->SetLabelText(ActionText(*binding));
    } else {
        StaticText_Action->SetLabelText(ListCtrl_Bindings->GetItemCount() == 0 ? _("Nothing matches your search") : _("Choose an action to change its shortcut"));
    }
    StaticText_Problem->SetLabelText(problem);
    const bool userMade = binding != nullptr && IsUserMade(*binding);
    Button_Remove->SetLabel(userMade ? _("Remove") : _("Clear Shortcut"));
    Button_Remove->Enable(userMade || (binding != nullptr && binding->GetKey() != WXK_NONE));
}

void KeyBindingEditDialog::AddKey(const KeyBinding& binding) {
    const int id = _edited.AddKey(binding);
    SearchCtrl->ChangeValue(wxEmptyString);
    Choice_Scope->SetSelection(0);
    LoadList();
    SelectKey(id);
    Choice_Key->SetFocus();
}

void KeyBindingEditDialog::RemoveSelected() {
    KeyBinding* b = GetSelectedKeyBinding();
    if (b == nullptr) {
        return;
    }
    if (IsUserMade(*b)) {
        const long row = ListCtrl_Bindings->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
        _edited.DeleteKey(b->GetId());
        ListCtrl_Bindings->DeleteItem(row);
        UpdateRows();
        const int count = ListCtrl_Bindings->GetItemCount();
        SelectKey(count == 0 ? -1 : (int)ListCtrl_Bindings->GetItemData(std::min(row, (long)count - 1)));
    } else {
        b->SetKey("");
        b->SetShift(false);
        b->SetAlt(false);
        b->SetControl(false);
        b->SetRawControl(false);
        UpdateRows();
        ShowSelected();
    }
}

void KeyBindingEditDialog::OnShortcutChanged(wxCommandEvent& event) {
    KeyBinding* b = GetSelectedKeyBinding();
    if (b == nullptr) {
        return;
    }
    const int key = Choice_Key->GetSelection();
    if (key == 0) {
        b->SetKey(WXK_NONE);
    } else if (key != wxNOT_FOUND) {
        b->SetKey(KeyBinding::GetPossibleKeys()[key - 1]);
    }
    if (KeyBinding::IsShiftedKey(b->GetKey())) {
        CheckBox_Shift->SetValue(true); // such a key can't be typed without it
    }
    b->SetControl(CheckBox_Control->GetValue());
    b->SetRawControl(CheckBox_RawControl->GetValue());
    b->SetAlt(CheckBox_Alt->GetValue());
    b->SetShift(CheckBox_Shift->GetValue());
    if (b->GetType() == "EFFECT" && Choice_Effect->GetSelection() != wxNOT_FOUND) {
        b->SetEffectName(ToUTF8(Choice_Effect->GetStringSelection()));
    }
    if (b->GetType() == "PRESET" && Choice_Preset->GetSelection() != wxNOT_FOUND) {
        b->SetEffectName(ToUTF8(Choice_Preset->GetStringSelection()));
    }
    if (b->GetType() == "EFFECT" || b->GetType() == "APPLYSETTING") {
        b->SetEffectString(ToUTF8(TextCtrl_Settings->GetValue()));
    }
    UpdateRows();
    ShowProblem(b);
}

void KeyBindingEditDialog::OnListCtrl_BindingsColClick(wxListEvent& event) {
    if (event.GetColumn() < 0) {
        return;
    }
    _sortAscending = _sortColumn != event.GetColumn() || !_sortAscending;
    _sortColumn = event.GetColumn();
    LoadList();
}

void KeyBindingEditDialog::OnListCtrl_BindingsKeyDown(wxListEvent& event) {
    // The main delete key of a Mac keyboard is a backspace.
    if (event.GetKeyCode() == WXK_DELETE || event.GetKeyCode() == WXK_BACK) {
        RemoveSelected();
    } else {
        event.Skip();
    }
}

void KeyBindingEditDialog::OnButtonSaveClick(wxCommandEvent& event) {
    *_keyBindings = _edited;
    _keyBindings->Save();
    EndModal(wxID_OK);
}
