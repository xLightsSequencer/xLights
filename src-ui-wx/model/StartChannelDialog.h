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

#include <map>
#include <string>

class Model;
class ModelManager;
class OutputManager;
class wxCheckBox;
class wxChoice;
class wxFlexGridSizer;
class wxSpinCtrl;
class wxStaticText;

class StartChannelDialog : public wxDialog {
public:
    StartChannelDialog(wxWindow* parent);

    void Set(const wxString& start, const ModelManager& models, const std::string& preview, Model* model);
    std::string Get();

private:
    // In the order of the list.
    enum class StartFrom {
        CHANNEL,
        CONTROLLER,
        UNIVERSE,
        MODEL_END,
        MODEL_START
    };

    StartFrom GetStartFrom() const;
    bool UsesModel() const;
    void AddLabel(const wxString& label);
    wxChoice* AddChoice(const wxString& label);
    void UpdateModels();
    void UpdateUniverses();
    // Shows the fields of the chosen kind of start.
    void UpdateFields();
    void ValidateWindow();

    OutputManager* _outputManager = nullptr;
    std::map<std::string, std::string> _modelsPreview;
    std::string _preview;
    Model* _model = nullptr;
    wxString _missing; // the controller or model that the start channel refers to, when it does not exist

    wxFlexGridSizer* _form;
    wxChoice* _startFrom;
    wxChoice* _controller;
    wxChoice* _ip;
    wxChoice* _universe;
    wxChoice* _otherModel;
    wxCheckBox* _thisPreviewOnly;
    wxSpinCtrl* _channel;
    wxStaticText* _help;
    wxStaticText* _problem;
};
