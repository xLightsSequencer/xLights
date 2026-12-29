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

#include <list>
#include <memory>
#include <string>

class wxPropertyGrid;
class wxPropertyGridEvent;
class wxPGProperty;
class wxPGChoices;
class Controller;
class ModelManager;
class OutputManager;
class OutputModelManager;

class ControllerPropertyAdapter {
public:
    explicit ControllerPropertyAdapter(Controller& controller);
    virtual ~ControllerPropertyAdapter() = default;

    // Full property grid population
    virtual void AddProperties(wxPropertyGrid* propertyGrid, ModelManager* modelManager, std::list<wxPGProperty*>& expandProperties);
    virtual void UpdateProperties(wxPropertyGrid* propertyGrid, ModelManager* modelManager, std::list<wxPGProperty*>& expandProperties, OutputModelManager* outputModelManager);
    virtual bool HandlePropertyEvent(wxPropertyGridEvent& event, OutputModelManager* outputModelManager);
    virtual void ValidateProperties(OutputManager* om, wxPropertyGrid* propGrid) const;
    virtual void HandleExpanded(wxPropertyGridEvent& event, bool expanded);
    // True when AddProperties would now add other rows than the ones shown
    bool NeedsRebuild() const { return _rowsKey != GetRowsKey(); }

    // Helpers
    static int EncodeChoices(const wxPGChoices& choices, const std::string& choice);
    static std::string DecodeChoices(const wxPGChoices& choices, int choice);

    Controller* GetController() { return &_controller; }
    Controller const* GetController() const { return &_controller; }

protected:
    void AddModels(wxPGProperty* property, wxPGProperty* vp);
    void AddVariants(wxPGProperty* property);
    // Everything that decides which rows AddProperties adds and that UpdateProperties does not handle
    virtual std::string GetRowsKey() const;

    Controller& _controller;

private:
    std::string _rowsKey; // what the rows shown were made for
};
