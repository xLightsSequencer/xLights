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

//(*Headers(EffectsPanel)
#include <wx/choicebk.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/sizer.h>
//*)

class AudioManager;
class SequenceElements;
class Model;
class wxSlider;
class EffectManager;
class EffectPanelManager;
class xlLockButton;
class wxTimer;

class wxStaticText;

// The list of effects with one page of settings each. A size change goes to the
// page on show only: wxWidgets sizes every page, and laying out the hidden ones
// takes longer than all other work when a docked panel is resized. A hidden page
// gets its size when it is shown (wxBookCtrlBase::DoSetSelection), so until then
// the size it reports can be out of date.
class EffectBook : public wxChoicebook
{
public:
    using wxChoicebook::wxChoicebook;

protected:
    void DoSize() override;
};

class EffectsPanel: public wxPanel
{
public:
    bool EffectChanged;
    wxString* CurrentDir;
    bool _suppressChangeEvent = false;

    EffectsPanel(wxWindow *parent, EffectManager *effects, EffectPanelManager *panelManager, wxTimer *timer);
    virtual ~EffectsPanel();

    void SetDefaultEffectValues(const wxString &name = "");
    void SetEffectPanelStatus(Model *cls, const wxString &name, int startTimeMs, int endTimeMs);
    wxString GetEffectString(int effectId);
    void SetSequenceElements(SequenceElements *els);
    void SetEffectType(int effectId);
    void ValidateWindow();
    
    // onlyRandom leaves out the settings that would keep their current value
    wxString GetRandomEffectString(int effidx, bool onlyRandom = false);
    bool isRandom_() const;
    bool WantOverlayBkg() const; //selectable clear canvas before render -DJ
    wxWindow* GetSelectedPanel() const;
    // Live collaboration: "<name> is editing this effect" above the
    // settings; empty hides it.
    void SetCollabNotice(const wxString& text);

    //(*Declarations(EffectsPanel)
    EffectBook* EffectChoicebook;
    //*)

protected:
    EffectManager *effectManager;
    EffectPanelManager *effectPanelManager;

    //(*Identifiers(EffectsPanel)
    static const wxWindowID ID_CHOICEBOOK1;
    //*)

private:
    wxTimer *effectChangeTimer;
    wxStaticText* _collabNotice = nullptr;
    
    //(*Handlers(EffectsPanel)
    void EffectSelected(wxChoicebookEvent& event);
    void OnLockButtonClick(wxCommandEvent& event);
    //*)

    void OnRightDownChoice(wxMouseEvent& event);
    void OnChoicePopup(wxCommandEvent& event);
    int GetRandomSliderValue(wxSlider* slider) const;
    wxString GetRandomEffectStringFromWindow(wxWindow *ParentWin, const wxString &prefix, bool onlyRandom);
    wxWindow* GetWindowPanel(wxWindow* w) const;

    //add lock/unlock/random state flags -DJ
    //these could be used to make fields read-only, but initially they are just used for partially random effects
    bool isRandom_(wxControl* ctl, const char*debug) const;
#define isRandom(ctl)  isRandom_(ctl, #ctl) //(buttonState[std::string(ctl->GetName())] == Random)
    void setlock(wxButton* button); //, EditState& islocked);

    DECLARE_EVENT_TABLE()
};
