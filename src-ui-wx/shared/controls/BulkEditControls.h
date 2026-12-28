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

#include <functional>

#include <wx/slider.h>
#include <wx/textctrl.h>
#include <wx/spinctrl.h>
#include <wx/choice.h>
#include <wx/combobox.h>
#include <wx/checkbox.h>
#include <wx/fontpicker.h>
#include "shared/controls/ValueCurveButton.h"
#include "shared/utils/xlLockButton.h"
#include <wx/filepicker.h>

class wxRadioButton;
#include <wx/clrpicker.h>
#include "color/xlColourPickerButton.h"
#include "UtilClasses.h"

class wxStaticText;
class xlEffectPanel;

typedef enum
{
    BE_INT,
    BE_FLOAT1,
    BE_FLOAT2,
    BE_FLOAT360
}
BESLIDERTYPE;

class BulkEditSlider : public wxSlider
{
protected:
    long ID_SLIDER_BULKEDIT;
    BESLIDERTYPE _type;
    bool _supportsBulkEdit;
    int _default;

    public:

    BulkEditSlider(wxWindow *parent, wxWindowID id, int value, int minValue, int maxValue, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditSlider() {}
    void OnRightDown(wxMouseEvent& event);
    void OnDClick(wxMouseEvent& event);
    void OnSliderPopup(wxCommandEvent &event);
    void OnSlider_SliderUpdated(wxScrollEvent& event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
    void BulkEdit();
#ifdef __WXMSW__
    bool MSWOnNotify(int idCtrl, WXLPARAM lParam, WXLPARAM* result) override;
#endif
};

class BulkEditFontPicker : public wxFontPickerCtrl
{
protected:
    long ID_FONTPICKER_BULKEDIT;
    bool _supportsBulkEdit;

public:

    BulkEditFontPicker(wxWindow* parent,
        wxWindowID id,
        const wxFont& initial = wxNullFont,
        const wxPoint& pos = wxDefaultPosition,
        const wxSize& size = wxDefaultSize,
        long style = wxFNTP_DEFAULT_STYLE,
        const wxValidator& validator = wxDefaultValidator,
        const wxString& name = wxFontPickerCtrlNameStr);
        virtual ~BulkEditFontPicker() {}
    void OnRightDown(wxMouseEvent& event);
    void OnFontPickerPopup(wxCommandEvent& event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
    std::string GetValue() const;
};

class BulkEditColourPickerCtrl : public xlColourPickerButton
{
protected:
    long ID_COLOURPICKER_BULKEDIT;
    bool _supportsBulkEdit;

public:

    BulkEditColourPickerCtrl(wxWindow* parent,
        wxWindowID id,
        const wxColour& initial = *wxBLACK,
        const wxPoint& pos = wxDefaultPosition,
        const wxSize& size = wxDefaultSize,
        long style = 0,
        const wxValidator& validator = wxDefaultValidator,
        const wxString& name = wxPanelNameStr);
    virtual ~BulkEditColourPickerCtrl() {}
    void OnRightDown(wxMouseEvent& event);
    void OnColourPickerPopup(wxCommandEvent& event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
    wxColour GetValue() const;
    std::string GetStringValue() const;
};

class BulkEditSliderF1 : public BulkEditSlider
{
public:
    BulkEditSliderF1(wxWindow *parent, wxWindowID id, int value, int minValue, int maxValue, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditSliderF1() {}
};

class BulkEditSliderF2 : public BulkEditSlider
{
public:
    BulkEditSliderF2(wxWindow *parent, wxWindowID id, int value, int minValue, int maxValue, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditSliderF2() {}
};

class BulkEditSliderF360 : public BulkEditSlider
{
public:
    BulkEditSliderF360(wxWindow *parent, wxWindowID id, int value, int minValue, int maxValue, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditSliderF360() {}
};

class BulkEditTextCtrl : public wxTextCtrl
{
protected:
    long ID_TEXTCTRL_BULKEDIT;
    BESLIDERTYPE _type;
    bool _supportsBulkEdit;

    public:

    BulkEditTextCtrl(wxWindow *parent, wxWindowID id, wxString value, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditTextCtrl() {}
    void OnRightDown(wxMouseEvent& event);
    void OnTextCtrlPopup(wxCommandEvent &event);
    void OnTextCtrl_TextUpdated(wxCommandEvent& event);
    void OnTextCtrl_TextLoseFocus(wxFocusEvent& event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
    BESLIDERTYPE GetBESliderType() const { return _type; }
    void TextUpdate(bool force);
};

class BulkEditFilePickerCtrl : public wxFilePickerCtrl
{
protected:
    long ID_FILEPICKERCTRL_BULKEDIT_FN;
    long ID_FILEPICKERCTRL_BULKEDIT_PN;
    long ID_FILEPICKERCTRL_BULKEDIT_SF;
    bool _supportsBulkEdit;
    wxString _wildcard;

    virtual void ValidateControl();

    public:

    BulkEditFilePickerCtrl(wxWindow *parent, wxWindowID id, const wxString& path, const wxString& message, const wxString& wildcard, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditFilePickerCtrl() {}
    void OnRightDown(wxMouseEvent& event);
    void OnFilePickerCtrlPopup(wxCommandEvent &event);
    void OnFilePickerCtrl_TextLoseFocus(wxFocusEvent& event);
    void OnFilePickerCtrl_FileChanged(wxFileDirPickerEvent& event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
    virtual bool Enable(bool enable = true) override;
};

class BulkEditTextCtrlF1 : public BulkEditTextCtrl
{
public:
    BulkEditTextCtrlF1(wxWindow *parent, wxWindowID id, wxString value, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditTextCtrlF1() {}
};

class BulkEditTextCtrlF2 : public BulkEditTextCtrl
{
public:
    BulkEditTextCtrlF2(wxWindow *parent, wxWindowID id, wxString value, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditTextCtrlF2() {}
};

class BulkEditTextCtrlF360 : public BulkEditTextCtrl
{
public:
    BulkEditTextCtrlF360(wxWindow *parent, wxWindowID id, wxString value, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSL_HORIZONTAL, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxSliderNameStr);
    virtual ~BulkEditTextCtrlF360() {}
};

class BulkEditSpinCtrl : public wxSpinCtrl
{
protected:
    long ID_SPINCTRL_BULKEDIT;
    bool _supportsBulkEdit;

public:

    BulkEditSpinCtrl(wxWindow *parent, wxWindowID id = wxID_ANY, const wxString &value = wxEmptyString, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = wxSP_ARROW_KEYS, int min = 0, int max = 100, int initial = 0, const wxString &name = "wxSpinCtrl");
    virtual ~BulkEditSpinCtrl() {}
    void OnRightDown(wxMouseEvent& event);
    void OnSpinCtrlPopup(wxCommandEvent &event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
};

class BulkEditChoice : public wxChoice
{
protected:
    long ID_CHOICE_BULKEDIT;
    bool _supportsBulkEdit;

public:

    BulkEditChoice(wxWindow *parent, wxWindowID id, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, int n = 0, const wxString choices[] = NULL, long style = 0, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxChoiceNameStr);
    virtual ~BulkEditChoice() {}
    void OnRightDown(wxMouseEvent& event);
    virtual void OnChoicePopup(wxCommandEvent &event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
#ifdef __WXMSW__
    bool MSWCommand(WXUINT param, WXWORD id) override;
#endif
};

class BulkEditComboBox : public wxComboBox
{
protected:
    long ID_COMBOBOX_BULKEDIT;
    bool _supportsBulkEdit;
    BESLIDERTYPE _numericType = BE_INT;
    std::vector<std::string> _defaultOptions;

public:
    BulkEditComboBox(wxWindow* parent, wxWindowID id, const wxString& value, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize, int n = 0, const wxString choices[] = NULL, long style = 0, const wxValidator& validator = wxDefaultValidator, const wxString& name = wxChoiceNameStr);
    virtual ~BulkEditComboBox()
    {}
    void OnRightDown(wxMouseEvent& event);
    virtual void OnComboBoxPopup(wxCommandEvent& event);
    void SetSupportsBulkEdit(bool supportsBulkEdit)
    {
        _supportsBulkEdit = supportsBulkEdit;
    }
    bool SupportsBulkEdit() const
    {
        return _supportsBulkEdit;
    }
    BESLIDERTYPE GetBESliderType() const { return _numericType; }
    void SetBESliderType(BESLIDERTYPE t) { _numericType = t; }
    void PopulateComboBox();
    void AppendDefault(const std::string& def);
};

class BulkEditFaceChoice : public BulkEditChoice
{
public:

    BulkEditFaceChoice(wxWindow *parent, wxWindowID id, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, int n = 0, const wxString choices[] = NULL, long style = 0, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxChoiceNameStr);
    virtual ~BulkEditFaceChoice() {}
    void OnRightDown(wxMouseEvent& event);
};

class BulkEditStateChoice : public BulkEditChoice
{
public:
    BulkEditStateChoice(wxWindow* parent, wxWindowID id, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize, int n = 0, const wxString choices[] = NULL, long style = 0, const wxValidator& validator = wxDefaultValidator, const wxString& name = wxChoiceNameStr);
    virtual ~BulkEditStateChoice()
    {}
    void OnRightDown(wxMouseEvent& event);
};

class BulkEditValueCurveButton : public ValueCurveButton
{
protected:
    long ID_VALUECURVE_BULKEDIT;
    bool _supportsBulkEdit;

public:

    BulkEditValueCurveButton(wxWindow *parent, wxWindowID id, const wxBitmapBundle& bitmap, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize, long style = wxBU_AUTODRAW, const wxValidator& validator = wxDefaultValidator, const wxString& name = wxButtonNameStr);
    virtual ~BulkEditValueCurveButton() {}
    void OnRightDown(wxMouseEvent& event);
    void OnValueCurvePopup(wxCommandEvent &event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
};

class BulkEditCheckBox : public wxCheckBox
{
protected:
    long ID_CHECKBOX_BULKEDIT_CHECKED;
    long ID_CHECKBOX_BULKEDIT_UNCHECKED;
    bool _supportsBulkEdit;

public:

    BulkEditCheckBox(wxWindow *parent, wxWindowID id, const wxString &label, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = 0, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxCheckBoxNameStr);
    virtual ~BulkEditCheckBox() {}
    void OnRightDown(wxMouseEvent& event);
    void OnCheckBoxPopup(wxCommandEvent &event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
};

class BulkEditButton : public wxButton
{
protected:
    long ID_BUTTON_BULKEDIT;
    bool _supportsBulkEdit;

public:

    BulkEditButton(wxWindow *parent, wxWindowID id, const wxString &label, const wxPoint &pos = wxDefaultPosition, const wxSize &size = wxDefaultSize, long style = 0, const wxValidator &validator = wxDefaultValidator, const wxString &name = wxCheckBoxNameStr);
    virtual ~BulkEditButton() {}
    void OnRightDown(wxMouseEvent& event);
    void OnButtonPopup(wxCommandEvent &event);
    void SetSupportsBulkEdit(bool supportsBulkEdit) { _supportsBulkEdit = supportsBulkEdit; }
    bool SupportsBulkEdit() const { return  _supportsBulkEdit; }
};


// Helper functions
wxWindow* GetPanel(wxWindow* w);
std::string GetPanelName(wxWindow* w);
std::string FixIdForPanel(std::string panel, std::string id);
// Bulk-edit helper for effects whose source is one of two mutually exclusive keys
// (State: state vs timing track, Faces: phoneme vs timing track). Sets key on every
// selected effect of effectName and removes clearKey, matching what the panel writes.
void BulkEditSetExclusiveSetting(const std::string& effectName, const std::string& key, const std::string& value, const std::string& clearKey);
// Bulk-edit helper for a control whose panel forces other settings when it changes:
// runs edit on the settings of every selected effect of effectName.
void BulkEditApplyToSettings(const std::string& effectName, const std::function<void(SettingsMap&)>& edit);
// Right-click "Bulk Edit" menu for the source radio of such a pair: switches the panel's
// radio, then every selected effect, to that source using the value shown in choice.
void ShowExclusiveSourceBulkEditMenu(wxWindow* panel, wxRadioButton* radio, wxChoice* choice, const std::string& effectName,
                                     const std::string& key, const std::string& clearKey, const std::function<void()>& onSwitched);
bool IsAssociatedControl(wxWindow* source, wxWindow* target);
wxWindow* GetAssociatedWindow(wxWindow* w, wxString ourName, wxString ourType, wxString desiredType);
BulkEditValueCurveButton* GetSettingValueCurveButton(wxWindow* w, std::string ourName, std::string ourType);
wxStaticText* GetSettingLabelControl(wxWindow* w, std::string ourName, std::string ourType);
BulkEditTextCtrl* GetSettingTextControl(wxWindow* w, std::string ourName, std::string ourType);
BulkEditSlider* GetSettingSliderControl(wxWindow* w, std::string ourName, std::string ourType);
bool IsSliderTextPair(wxWindow* w, wxString ourName, wxString ourType);
bool IsBulkEditAvailable(wxWindow* w, bool requireOneElement = false);
xlEffectPanel* GetOwningEffectPanel(wxWindow* w);

