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

#ifndef MOVINGHEADPANEL_H
#define MOVINGHEADPANEL_H

//(*Headers(MovingHeadPanel)
#include <wx/bmpbuttn.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/notebook.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/wrapsizer.h>
#include <wx/slider.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
//*)

#include "shared/controls/BulkEditControls.h"
#include "EffectPanelUtils.h"
#include "MovingHeadPanels/MHColorPanel.h"
#include "MovingHeadPanels/MovingHeadCanvasPanel.h"
#include "MovingHeadPanels/MovingHeadDimmerPanel.h"
#include "MovingHeadPanels/MHRgbPickerPanel.h"
#include "MovingHeadPanels/MHColorWheelPanel.h"
#include "assist/SketchCanvasPanel.h"
#include "effects/SketchEffectDrawing.h"

#include <wx/dir.h>
#include <wx/listbox.h>
#include <wx/choice.h>

#include <vector>

class Model;
class DmxMotor;
class DmxMovingHeadComm;
class MHPresetBitmapButton;
class MHPathPresetBitmapButton;
class MHDimmerPresetBitmapButton;
class MHPatternPresetBitmapButton;

class MovingHeadPanel: public xlEffectPanel,
                       public IMovingHeadCanvasParent,
                       public IMovingHeadDimmerParent,
                       public ISketchCanvasParent,
                       public IMHRgbPickerPanelParent,
                       public IMHColorWheelPanelParent
{
public:
    
    MovingHeadPanel(wxWindow* parent);
    virtual ~MovingHeadPanel();
    virtual void ValidateWindow() override;
    virtual void SetDefaultParameters() override;
    virtual void SetPanelStatus(Model* cls) override;
    virtual void SetEffectTimeRange(int startTimeMs, int endTimeMs) override;
    virtual void RefreshLayoutOnShow() override;
    virtual bool IsBulkEditAllowed() override;
    virtual bool BulkEditApplySetting(const std::string& rawId, const std::string& value, ValueCurve* vc, const std::string& vcid) override;
    // The panel holds the head settings itself, and a reload would uncheck a group's fixtures.
    virtual bool ReloadAfterBulkEdit() const override { return false; }
    std::list<Model*> GetActiveModels();
    void UpdateStatusPanel();
    void CheckAllFixtures(bool force = false);

    //(*Declarations(MovingHeadPanel)
    BulkEditCheckBox* CheckBox_MHIgnorePan;
    BulkEditCheckBox* CheckBox_MHIgnoreTilt;
    BulkEditSlider* Slider_MHGroupings;
    BulkEditSliderF1* Slider_MHCycles;
    BulkEditSliderF1* Slider_MHPan;
    BulkEditSliderF1* Slider_MHPanOffset;
    BulkEditSliderF1* Slider_MHPathScale;
    BulkEditSliderF1* Slider_MHTilt;
    BulkEditSliderF1* Slider_MHTiltOffset;
    BulkEditSliderF1* Slider_MHTimeOffset;
    BulkEditTextCtrlF1* TextCtrl_MHPathScale;
    BulkEditTextCtrlF1* TextCtrl_MHTimeOffset;
    BulkEditValueCurveButton* ValueCurve_MHGroupings;
    BulkEditValueCurveButton* ValueCurve_MHPan;
    BulkEditValueCurveButton* ValueCurve_MHPanOffset;
    BulkEditValueCurveButton* ValueCurve_MHPathScale;
    BulkEditValueCurveButton* ValueCurve_MHTilt;
    BulkEditValueCurveButton* ValueCurve_MHTiltOffset;
    BulkEditValueCurveButton* ValueCurve_MHTimeOffset;
    wxButton* ButtonDimmerOff;
    wxButton* ButtonDimmerOn;
    wxButton* ButtonSaveDimmerPreset;
    wxButton* ButtonSavePathPreset;
    wxButton* ButtonSavePreset;
    wxButton* Button_All;
    wxButton* Button_Evens;
    wxButton* Button_Left;
    wxButton* Button_MHPathClear;
    wxButton* Button_MHPathClose;
    wxButton* Button_MHPathContinue;
    wxButton* Button_None;
    wxButton* Button_Odds;
    wxButton* Button_Right;
    wxButton* Button_ResetToDefault;
    wxCheckBox* CheckBoxAutoShutter;
    wxCheckBox* CheckBox_MHLinkToNext;
    wxCheckBox* CheckBox_MHShutterEnable;
    wxCheckBox* CheckBox_MH1;
    wxCheckBox* CheckBox_MH2;
    wxCheckBox* CheckBox_MH3;
    wxCheckBox* CheckBox_MH4;
    wxCheckBox* CheckBox_MH5;
    wxCheckBox* CheckBox_MH6;
    wxCheckBox* CheckBox_MH7;
    wxCheckBox* CheckBox_MH8;
    wxFlexGridSizer* FlexGridSizerColor;
    wxFlexGridSizer* FlexGridSizerColorWheel;
    wxFlexGridSizer* FlexGridSizerDimmerCanvas;
    wxWrapSizer* FlexGridSizerDimmerPresets;
    wxFlexGridSizer* FlexGridSizerLink;
    wxFlexGridSizer* FlexGridSizerPathCanvas;
    wxWrapSizer* FlexGridSizerPathPresets;
    wxFlexGridSizer* FlexGridSizerPathing;
    wxFlexGridSizer* FlexGridSizerPosition;
    wxFlexGridSizer* FlexGridSizerPositionCanvas;
    wxWrapSizer* FlexGridSizerPresets;
    wxFlexGridSizer* FlexGridSizer_Main;
    wxNotebook* Notebook1;
    wxNotebook* Notebook2;
    wxScrolledWindow* PanelColor;
    wxScrolledWindow* PanelColorWheel;
    wxPanel* PanelControl;
    wxScrolledWindow* PanelDimmer;
    wxScrolledWindow* PanelLink;
    wxScrolledWindow* PanelPathing;
    wxScrolledWindow* PanelPosition;
    wxPanel* PanelStatus;
    wxStaticText* Label_Pan;
    wxStaticText* Label_PanOffset;
    wxStaticText* Label_PathScale;
    wxStaticText* Label_Tilt;
    wxStaticText* Label_TiltOffset;
    wxStaticText* Label_TimeOffset;
    wxStaticText* StaticTextFixtures;
    wxStaticText* StaticText_Groupings;
    wxStaticText* StaticText_MHLinkPreview;
    wxStaticText* StaticText_MHCycles;
    wxTextCtrl* TextCtrl_MH1_Settings;
    wxTextCtrl* TextCtrl_MH2_Settings;
    wxTextCtrl* TextCtrl_MH3_Settings;
    wxTextCtrl* TextCtrl_MH4_Settings;
    wxTextCtrl* TextCtrl_MH5_Settings;
    wxTextCtrl* TextCtrl_MH6_Settings;
    wxTextCtrl* TextCtrl_MH7_Settings;
    wxTextCtrl* TextCtrl_MH8_Settings;
    wxTextCtrl* TextCtrl_MHPathDef;
    wxTextCtrl* TextCtrl_Status;
    wxScrolledWindow* PanelPattern;
    wxCheckBox* CheckBox_MHPatternEnable;
    wxChoice* Choice_MHPattern;
    wxStaticText* StaticText_MHPatternShape;
    wxStaticText* StaticText_MHPatternWidth;
    wxStaticText* StaticText_MHPatternHeight;
    wxStaticText* StaticText_MHPatternXOffset;
    wxStaticText* StaticText_MHPatternYOffset;
    wxStaticText* StaticText_MHPatternRotation;
    wxStaticText* StaticText_MHPatternStartOffset;
    wxStaticText* StaticText_MHPatternPhaseOffset;
    wxStaticText* StaticText_MHPatternXFreq;
    wxStaticText* StaticText_MHPatternYFreq;
    wxStaticText* StaticText_MHPatternXPhase;
    wxStaticText* StaticText_MHPatternYPhase;
    BulkEditSlider* Slider_MHPatternWidth;
    BulkEditSlider* Slider_MHPatternHeight;
    BulkEditSlider* Slider_MHPatternXOffset;
    BulkEditSlider* Slider_MHPatternYOffset;
    BulkEditSlider* Slider_MHPatternRotation;
    BulkEditSlider* Slider_MHPatternStartOffset;
    BulkEditSlider* Slider_MHPatternPhaseOffset;
    BulkEditSlider* Slider_MHPatternXFreq;
    BulkEditSlider* Slider_MHPatternYFreq;
    BulkEditSlider* Slider_MHPatternXPhase;
    BulkEditSlider* Slider_MHPatternYPhase;
    BulkEditTextCtrl* TextCtrl_MHPatternWidth;
    BulkEditTextCtrl* TextCtrl_MHPatternHeight;
    BulkEditTextCtrl* TextCtrl_MHPatternXOffset;
    BulkEditTextCtrl* TextCtrl_MHPatternYOffset;
    BulkEditTextCtrl* TextCtrl_MHPatternRotation;
    BulkEditTextCtrl* TextCtrl_MHPatternStartOffset;
    BulkEditTextCtrl* TextCtrl_MHPatternPhaseOffset;
    BulkEditTextCtrl* TextCtrl_MHPatternXFreq;
    BulkEditTextCtrl* TextCtrl_MHPatternYFreq;
    BulkEditTextCtrl* TextCtrl_MHPatternXPhase;
    BulkEditTextCtrl* TextCtrl_MHPatternYPhase;
    BulkEditValueCurveButton* ValueCurve_MHPatternRotation;
    wxButton* ButtonSavePatternPreset;
    wxWrapSizer* FlexGridSizerPatternPresets;
    wxFlexGridSizer* FlexGridSizerPattern;
    wxFlexGridSizer* FlexGridSizerPatternShape;
    wxFlexGridSizer* FlexGridSizer_PatternWidth;
    wxFlexGridSizer* FlexGridSizer_PatternHeight;
    wxFlexGridSizer* FlexGridSizer_PatternXOffset;
    wxFlexGridSizer* FlexGridSizer_PatternYOffset;
    wxFlexGridSizer* FlexGridSizer_PatternRotation;
    wxFlexGridSizer* FlexGridSizer_PatternStartOffset;
    wxFlexGridSizer* FlexGridSizer_PatternPhaseOffset;
    wxFlexGridSizer* FlexGridSizer_PatternXFreq;
    wxFlexGridSizer* FlexGridSizer_PatternYFreq;
    wxFlexGridSizer* FlexGridSizer_PatternXPhase;
    wxFlexGridSizer* FlexGridSizer_PatternYPhase;
    //*)
    
protected:
    
    //(*Identifiers(MovingHeadPanel)
    static const wxWindowID ID_STATICTEXT_Fixtures;
    static const wxWindowID ID_BUTTON_All;
    static const wxWindowID ID_BUTTON_None;
    static const wxWindowID ID_BUTTON_Evens;
    static const wxWindowID ID_BUTTON_Odds;
    static const wxWindowID ID_BUTTON_Left;
    static const wxWindowID ID_BUTTON_Right;
    static const wxWindowID IDD_CHECKBOX_MH1;
    static const wxWindowID IDD_CHECKBOX_MH2;
    static const wxWindowID IDD_CHECKBOX_MH3;
    static const wxWindowID IDD_CHECKBOX_MH4;
    static const wxWindowID IDD_CHECKBOX_MH5;
    static const wxWindowID IDD_CHECKBOX_MH6;
    static const wxWindowID IDD_CHECKBOX_MH7;
    static const wxWindowID IDD_CHECKBOX_MH8;
    static const wxWindowID ID_STATICTEXT_Pan;
    static const wxWindowID ID_SLIDER_MHPan;
    static const wxWindowID ID_VALUECURVE_MHPan;
    static const wxWindowID IDD_TEXTCTRL_MHPan;
    static const wxWindowID ID_STATICTEXT_Tilt;
    static const wxWindowID ID_SLIDER_MHTilt;
    static const wxWindowID ID_VALUECURVE_MHTilt;
    static const wxWindowID IDD_TEXTCTRL_MHTilt;
    static const wxWindowID ID_STATICTEXT_PanOffset;
    static const wxWindowID ID_SLIDER_MHPanOffset;
    static const wxWindowID ID_VALUECURVE_MHPanOffset;
    static const wxWindowID IDD_TEXTCTRL_MHPanOffset;
    static const wxWindowID ID_STATICTEXT_TiltOffset;
    static const wxWindowID ID_SLIDER_MHTiltOffset;
    static const wxWindowID ID_VALUECURVE_MHTiltOffset;
    static const wxWindowID IDD_TEXTCTRL_MHTiltOffset;
    static const wxWindowID ID_STATICTEXT_Groupings;
    static const wxWindowID ID_SLIDER_MHGroupings;
    static const wxWindowID ID_VALUECURVE_MHGroupings;
    static const wxWindowID IDD_TEXTCTRL_MHGroupings;
    static const wxWindowID ID_STATICTEXT_MHCycles;
    static const wxWindowID ID_SLIDER_MHCycles;
    static const wxWindowID IDD_TEXTCTRL_MHCycles;
    static const wxWindowID ID_BUTTON_SavePreset;
    static const wxWindowID ID_PANEL_Position;
    static const wxWindowID ID_BUTTON_DimmerOn;
    static const wxWindowID ID_BUTTON_DimmerOff;
    static const wxWindowID ID_BUTTON_SaveDimmerPreset;
    static const wxWindowID ID_PANEL_Dimmer;
    static const wxWindowID ID_BUTTON_MHPathContinue;
    static const wxWindowID ID_BUTTON_MHPathClear;
    static const wxWindowID ID_BUTTON_MHPathClose;
    static const wxWindowID ID_TEXTCTRL_MHPathDef;
    static const wxWindowID ID_STATICTEXT_PathScale;
    static const wxWindowID ID_SLIDER_MHPathScale;
    static const wxWindowID ID_VALUECURVE_MHPathScale;
    static const wxWindowID IDD_TEXTCTRL_MHPathScale;
    static const wxWindowID ID_STATICTEXT_TimeOffset;
    static const wxWindowID ID_SLIDER_MHTimeOffset;
    static const wxWindowID ID_VALUECURVE_MHTimeOffset;
    static const wxWindowID IDD_TEXTCTRL_MHTimeOffset;
    static const wxWindowID ID_CHECKBOX_MHIgnorePan;
    static const wxWindowID ID_CHECKBOX_MHIgnoreTilt;
    static const wxWindowID ID_BUTTON_SavePathPreset;
    static const wxWindowID ID_PANEL_Pathing;
    static const wxWindowID ID_CHECKBOX_MHPatternEnable;
    static const wxWindowID ID_STATICTEXT_MHPatternShape;
    static const wxWindowID ID_CHOICE_MHPattern;
    static const wxWindowID ID_STATICTEXT_MHPatternWidth;
    static const wxWindowID ID_SLIDER_MHPatternWidth;
    static const wxWindowID IDD_TEXTCTRL_MHPatternWidth;
    static const wxWindowID ID_STATICTEXT_MHPatternHeight;
    static const wxWindowID ID_SLIDER_MHPatternHeight;
    static const wxWindowID IDD_TEXTCTRL_MHPatternHeight;
    static const wxWindowID ID_STATICTEXT_MHPatternXOffset;
    static const wxWindowID ID_SLIDER_MHPatternXOffset;
    static const wxWindowID IDD_TEXTCTRL_MHPatternXOffset;
    static const wxWindowID ID_STATICTEXT_MHPatternYOffset;
    static const wxWindowID ID_SLIDER_MHPatternYOffset;
    static const wxWindowID IDD_TEXTCTRL_MHPatternYOffset;
    static const wxWindowID ID_STATICTEXT_MHPatternRotation;
    static const wxWindowID ID_SLIDER_MHPatternRotation;
    static const wxWindowID ID_VALUECURVE_MHPatternRotation;
    static const wxWindowID IDD_TEXTCTRL_MHPatternRotation;
    static const wxWindowID ID_STATICTEXT_MHPatternStartOffset;
    static const wxWindowID ID_SLIDER_MHPatternStartOffset;
    static const wxWindowID IDD_TEXTCTRL_MHPatternStartOffset;
    static const wxWindowID ID_STATICTEXT_MHPatternPhaseOffset;
    static const wxWindowID ID_SLIDER_MHPatternPhaseOffset;
    static const wxWindowID IDD_TEXTCTRL_MHPatternPhaseOffset;
    static const wxWindowID ID_STATICTEXT_MHPatternXFreq;
    static const wxWindowID ID_SLIDER_MHPatternXFreq;
    static const wxWindowID IDD_TEXTCTRL_MHPatternXFreq;
    static const wxWindowID ID_STATICTEXT_MHPatternYFreq;
    static const wxWindowID ID_SLIDER_MHPatternYFreq;
    static const wxWindowID IDD_TEXTCTRL_MHPatternYFreq;
    static const wxWindowID ID_STATICTEXT_MHPatternXPhase;
    static const wxWindowID ID_SLIDER_MHPatternXPhase;
    static const wxWindowID IDD_TEXTCTRL_MHPatternXPhase;
    static const wxWindowID ID_STATICTEXT_MHPatternYPhase;
    static const wxWindowID ID_SLIDER_MHPatternYPhase;
    static const wxWindowID IDD_TEXTCTRL_MHPatternYPhase;
    static const wxWindowID ID_BUTTON_SavePatternPreset;
    static const wxWindowID ID_PANEL_Pattern;
    static const wxWindowID ID_PANEL_Color;
    static const wxWindowID ID_CHECKBOX_AUTO_SHUTTER;
    static const wxWindowID ID_CHECKBOX_MHShutterEnable;
    static const wxWindowID ID_PANEL_ColorWheel;
    static const wxWindowID ID_NOTEBOOK2;
    static const wxWindowID ID_PANEL_Control;
    static const wxWindowID ID_CHECKBOX_MHLinkToNext;
    static const wxWindowID ID_STATICTEXT_MHLinkPreview;
    static const wxWindowID ID_PANEL_Link;
    static const wxWindowID IDD_TEXTCTRL_Status;
    static const wxWindowID ID_BUTTON_ResetToDefault;
    static const wxWindowID ID_PANEL1;
    static const wxWindowID ID_NOTEBOOK1;
    static const wxWindowID ID_TEXTCTRL_MH1_Settings;
    static const wxWindowID ID_TEXTCTRL_MH2_Settings;
    static const wxWindowID ID_TEXTCTRL_MH3_Settings;
    static const wxWindowID ID_TEXTCTRL_MH4_Settings;
    static const wxWindowID ID_TEXTCTRL_MH5_Settings;
    static const wxWindowID ID_TEXTCTRL_MH6_Settings;
    static const wxWindowID ID_TEXTCTRL_MH7_Settings;
    static const wxWindowID ID_TEXTCTRL_MH8_Settings;
    //*)

    static void SetSliderValue(wxSlider* slider, int value);
private:
    
    //(*Handlers(MovingHeadPanel)
    void OnNotebook1PageChanged(wxNotebookEvent& event);
    void OnPaint(wxPaintEvent& event);
    void OnCheckBox_MHClick(wxCommandEvent& event);
    void OnButton_ApplyClick(wxCommandEvent& event);
    void OnButton_AllClick(wxCommandEvent& event);
    void OnButton_NoneClick(wxCommandEvent& event);
    void OnButton_EvensClick(wxCommandEvent& event);
    void OnButton_OddsClick(wxCommandEvent& event);
    void OnButton_LeftClick(wxCommandEvent& event);
    void OnButton_RightClick(wxCommandEvent& event);
    void OnButton_MHLeftClick(wxCommandEvent& event);
    void OnButton_MHRightClick(wxCommandEvent& event);
    void OnButton_MHPathContinueClick(wxCommandEvent& event);
    void OnButton_MHPathClearClick(wxCommandEvent& event);
    void OnButton_MHPathCloseClick(wxCommandEvent& event);
    void OnCheckBox_MHIgnorePanClick(wxCommandEvent& event);
    void OnCheckBox_MHIgnoreTiltClick(wxCommandEvent& event);
    void OnButtonSavePresetClick(wxCommandEvent& event);
    void OnButtonSavePathPresetClick(wxCommandEvent& event);
    void OnButton_ResetToDefaultClick(wxCommandEvent& event);
    void OnButtonSaveDimmerPresetClick(wxCommandEvent& event);
    void OnButtonSavePatternPresetClick(wxCommandEvent& event);
    void OnButtonDimmerOnClick(wxCommandEvent& event);
    void OnButtonDimmerOffClick(wxCommandEvent& event);
    void OnValueCurve_MHTiltOffsetClick(wxCommandEvent& event);
    void OnCheckBoxAutoShutterClick(wxCommandEvent& event);
    void OnCheckBox_MHShutterEnableClick(wxCommandEvent& event);
    void OnChoice_MHPatternSelect(wxCommandEvent& event);
    void OnCheckBox_MHPatternEnableClick(wxCommandEvent& event);
    void OnCheckBox_MHLinkToNextClick(wxCommandEvent& event);
    //*)
    
    DECLARE_EVENT_TABLE()

    void UncheckAllFixtures();
    void ResetPatternControls();
    void UpdatePatternControlState();
    void UpdateMHSettings();
    void UpdateColorSettings();
    void UpdatePathSettings();
    void UpdatePatternSettings();
    void UpdateDimmerSettings();
    void RemoveSettings(std::list<std::string>& settings);
    void AddSetting(const std::string& name, const std::string& ctrl_name, std::string& mh_settings);
    void AddPath(std::string& mh_settings);
    void AddValueCurve(ValueCurve* vc, const std::string& name, std::string& mh_settings);
    void AddTextbox(const std::string& ctrl_id, const std::string& name, std::string& mh_settings);
    void OnSliderUpdated(wxCommandEvent& event);
    void OnTextCtrlUpdated(wxCommandEvent& event);
    void OnVCChanged(wxCommandEvent& event);
    void UpdateTextbox(const std::string& ctrl_name, float pos);
    void UpdateValueCurve(const std::string& ctrl_name, const std::string& curve_settings);
    void UpdateCheckbox(const std::string& ctrl_name, bool value);
    bool GetPosition(const std::string& ctrl_name, float& pos);
    void UpdatePositionCanvas(float pan, float tilt);
    void RecallSettings(const std::string mh_settings);
    std::string GetCheckedHeadsCommonSettings(bool& all_same);
    bool IsHeadActive(int num);
    void GetFixturesGroups();
    void SyncLinkToNext();
    void UpdateLinkTabState();
    void UpdateLinkTabState(bool anyFixtureActive);
    void ApplyLinkedHeadPosition(int headNum, float pan, float tilt, const std::string& next_head_settings);
    void ForceNotebookPageResize(wxNotebook* nb);
    std::vector<int> GetCheckedFixtures() const;
    std::vector<int> GetSourceFixtures();
    bool HasActiveFixture();
    void EnableFixedValueControl(const std::string& ctrl_name);
    static std::string MergeMHSettingFragment(const std::string& blob, const std::list<std::string>& stripNames, const std::string& newFragment);
    
    // Preset Functions
    void PopulatePresets();
    void ProcessPresetDir(wxDir& directory, bool subdirs);
    std::string GetMHPresetFolder(const std::string& showFolder);
    void OnButtonPresetClick(wxCommandEvent& event);
    void OnButtonPathPresetClick(wxCommandEvent& event);
    void OnButtonDimmerPresetClick(wxCommandEvent& event);
    void OnButtonPatternPresetClick(wxCommandEvent& event);
    void SavePreset(const wxArrayString& preset, bool is_path = false, bool is_dimmer = false, bool is_pattern = false);
    void LoadMHPreset(const wxFileName& fn);
    void LoadMHPreset(const std::string& fn);
    std::string GetPatternDef();
    void ApplyPatternPreset(const std::string& pattern_def);
    void UpdateColorPanel();
    void OnResize(wxSizeEvent& event);
    void OnPresetRightClick(wxMouseEvent& event);
    void OnDeletePresetClick(wxCommandEvent& event);
    void RemovePresetButton(wxWindow* btn);

    // private variables
    bool recall {false};
    bool presets_loaded {false};
    std::vector<MHPresetBitmapButton*> presets;
    std::vector<MHPathPresetBitmapButton*> path_presets;
    std::vector<MHDimmerPresetBitmapButton*> dimmer_presets;
    std::vector<MHPatternPresetBitmapButton*> pattern_presets;
    wxWindow* m_presetToDelete {nullptr};

    MovingHeadCanvasPanel* m_movingHeadCanvasPanel = nullptr;
    MovingHeadDimmerPanel* m_movingHeadDimmerPanel = nullptr;
    MHRgbPickerPanel* m_rgbColorPanel = nullptr;
    MHColorWheelPanel* m_wheelColorPanel = nullptr;

    int startTimeMs_ {0};
    int endTimeMs_ {0};
    std::string mh_evens;
    std::string mh_odds;
    std::string mh_all;

//***************************************************
// Pathing support
//***************************************************

public:
    // ISketchCanvasParent impl
    SketchEffectSketch& GetSketch() override;
    int GetSelectedPathIndex() override;
    void NotifySketchUpdated() override;
    void NotifySketchPathsUpdated() override;
    void NotifyPathStateUpdated(SketchCanvasPathState state) override;
    void SelectLastPath() override;
    void SetSketchDef(const std::string& sketchDef);
    
    void NotifyPositionUpdated() override;
    DmxMotor* GetReferencePanMotor() override;
    DmxMotor* GetReferenceTiltMotor() override;
    DmxMovingHeadComm* GetReferenceFixture();
    void NotifyColorUpdated() override;
    void NotifyDimmerUpdated() override;
    const Element* GetDimmerTimingTrack() const override;

private:
    // Beam tab (zoom, iris, focus, frost, strobe). Built in code, outside the wxSmith block.
    void CreateBeamPanel();
    void UpdateBeamSettings();
    void ResetBeamControls();
    void OnCheckBox_MHBeamClick(wxCommandEvent& event);
    void OnComboBox_MHGobo(wxCommandEvent& event);
    // fills the gobo slot choices from the moving heads in `model`
    void UpdateGoboChoices(const Model* model);
    static bool IsBeamControlName(const wxString& name);
    wxScrolledWindow* PanelBeam = nullptr;

    bool canContinuePath() const;
    void OnCharHook(wxKeyEvent& event);
    void UpdatePathBehindWarning();

    SketchCanvasPanel* m_sketchCanvasPanel = nullptr;
    wxStaticText* m_pathWarningText = nullptr;

    std::string m_sketchDef;
    SketchEffectSketch m_sketch;
    wxListBox* m_pathsListBox = nullptr;
    int selected_path = -1;

    wxString m_bgImagePath;
    wxImage m_bgImage;
    unsigned char m_bitmapAlpha = 0x30;
    int m_pathIndexToDelete = -1;
    bool m_minSizeSet = false;
    bool m_isModelGroup = false;
};

#endif
