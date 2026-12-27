/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/stopwatch.h>
#include <wx/settings.h>
#include <wx/propgrid/propgrid.h>
#include <wx/propgrid/advprops.h>
#include <wx/wx.h>

#include "app-shell/Collaboration.h"
#include "ModelPropertyAdapter.h"
#include "PropertyGridHelpers.h"
#include "ScreenLocationPropertyHelper.h"
#include "models/Model.h"
#include "models/ModelManager.h"
#include "models/SubModel.h"
#include "models/RulerObject.h"
#include "models/OutputModelManager.h"
#include "../xLightsMain.h"
#include "../xLightsApp.h"
#include "outputs/OutputManager.h"
#include "outputs/Controller.h"
#include "outputs/ControllerSerial.h"
#include "controllers/ControllerCaps.h"
#include "layout/LayoutGroup.h"
#include "Color.h"
#include "utils/string_utils.h"
#include "models/ControllerConnection.h"
#include "UtilFunctions.h"
#include "models/Pixels.h"
#include "shared/utils/wxUtilities.h"

// Dialog adapters - these need to stay accessible for PopupDialogProperty etc.
#include "../model/StrandNodeNamesDialog.h"
#include "../model/ModelDefinitionsDialog.h"
#include "../model/ModelDimmingCurveDialog.h"
#include "../model/EditAliasesDialog.h"
#include "../model/ModelChainDialog.h"
#include "../model/StartChannelDialog.h"

#include <log.h>

#define MOST_STRINGS_WE_EXPECT 480
#define MOST_CONTROLLER_PORTS_WE_EXPECT 128

// Mutable statics for property grid choice lists
static wxArrayString LAYOUT_GROUPS;
static wxArrayString CONTROLLERS;
static wxArrayString OTHERMODELLIST;
static wxArrayString MOTIONPARENTLIST;
static wxArrayString MOTIONPARTLIST;

//--- Dialog adapter classes (moved from Model.cpp) ---

class StrandNodeNamesDialogAdapter : public wxPGEditorDialogAdapter {
public:
    StrandNodeNamesDialogAdapter(Model* model) : wxPGEditorDialogAdapter(), m_model(model) {}
    virtual bool DoShowDialog(wxPropertyGrid* propGrid, wxPGProperty* WXUNUSED(property)) override {
        CollabLayoutEditLock collabLock(m_model, "node names", propGrid);
        if (!collabLock.Granted()) {
            return false;
        }
        StrandNodeNamesDialog dlg(propGrid);
        dlg.Setup(m_model, m_model->GetNodeNames(), m_model->GetStrandNames());
        if (dlg.ShowModal() == wxID_OK) {
            m_model->SetNodeNames(dlg.GetNodeNames());
            m_model->SetStrandNames(dlg.GetStrandNames());
            wxVariant v(CLICK_TO_EDIT);
            SetValue(v);
            return true;
        }
        return false;
    }
protected:
    Model* m_model;
};

// After the names or the order of the submodels changed, everything that lists them is filled again.
// They can be edited whichever page the window was opened on.
static void ReloadSubModelLists(const ModelDefinitionsDialog& dlg, Model* model)
{
    if (dlg.GetReloadLayout()) {
        wxCommandEvent eventForceRefresh(EVT_FORCE_SEQUENCER_REFRESH);
        wxPostEvent(xLightsApp::GetFrame(), eventForceRefresh);
        model->AddASAPWork(OutputModelManager::WORK_RELOAD_ALLMODELS |
                           OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                           OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Model::SubModelsDialog::SubModels");
    }
}

class FacesDialogAdapter : public wxPGEditorDialogAdapter {
public:
    FacesDialogAdapter(Model* model, OutputManager* om) : wxPGEditorDialogAdapter(), m_model(model), _outputManager(om) {}
    virtual bool DoShowDialog(wxPropertyGrid* propGrid, wxPGProperty* WXUNUSED(property)) override {
        CollabLayoutEditLock collabLock(m_model, "faces", propGrid);
        if (!collabLock.Granted()) {
            return false;
        }
        ModelDefinitionsDialog dlg(propGrid, _outputManager, m_model, TAB_FACES);
        bool const ok = dlg.ShowModal() == wxID_OK;
        ReloadSubModelLists(dlg, m_model);
        if (ok && dlg.HasContentChanged()) {
            if (xLightsApp::GetFrame() != nullptr) {
                for (const auto& [oldName, newName] : dlg.GetRenamedFaces()) {
                    xLightsApp::GetFrame()->GetSequenceElements().RenameModelFaceReferences(m_model->GetName(), oldName, newName);
                }
            }
            wxVariant v(CLICK_TO_EDIT);
            SetValue(v);
            return true;
        }
        return false;
    }
protected:
    Model* m_model = nullptr;
    OutputManager* _outputManager = nullptr;
};

class AliasDialogAdapter : public wxPGEditorDialogAdapter {
public:
    AliasDialogAdapter(Model* model) : wxPGEditorDialogAdapter(), m_model(model) {}
    virtual bool DoShowDialog(wxPropertyGrid* propGrid, wxPGProperty* WXUNUSED(property)) override {
        CollabLayoutEditLock collabLock(m_model, "aliases", propGrid);
        if (!collabLock.Granted()) {
            return false;
        }
        EditAliasesDialog dlg(propGrid, m_model);
        if (dlg.ShowModal() == wxID_OK) {
            wxVariant v(CLICK_TO_EDIT);
            SetValue(v);
            return true;
        }
        return false;
    }
protected:
    Model* m_model = nullptr;
};

class StatesDialogAdapter : public wxPGEditorDialogAdapter {
public:
    StatesDialogAdapter(Model* model, OutputManager* om) : wxPGEditorDialogAdapter(), m_model(model), _outputManager(om) {}
    virtual bool DoShowDialog(wxPropertyGrid* propGrid, wxPGProperty* WXUNUSED(property)) override {
        CollabLayoutEditLock collabLock(m_model, "states", propGrid);
        if (!collabLock.Granted()) {
            return false;
        }
        ModelDefinitionsDialog dlg(propGrid, _outputManager, m_model, TAB_STATES);
        bool const ok = dlg.ShowModal() == wxID_OK;
        ReloadSubModelLists(dlg, m_model);
        if (ok && dlg.HasContentChanged()) {
            wxVariant v(CLICK_TO_EDIT);
            SetValue(v);
            return true;
        }
        return false;
    }
protected:
    Model* m_model = nullptr;
    OutputManager* _outputManager = nullptr;
};

class DimmingCurveDialogAdapter : public wxPGEditorDialogAdapter {
public:
    DimmingCurveDialogAdapter(Model* model) : wxPGEditorDialogAdapter(), m_model(model) {}
    virtual bool DoShowDialog(wxPropertyGrid* propGrid, wxPGProperty* WXUNUSED(property)) override {
        CollabLayoutEditLock collabLock(m_model, "dimming curve", propGrid);
        if (!collabLock.Granted()) {
            return false;
        }
        ModelDimmingCurveDialog dlg(propGrid);
        dlg.SetTitle(wxString::Format(_("Dimming Curve - %s"), m_model->GetName()));
        auto di = m_model->GetDimmingInfo();
        if (di.empty()) {
            di["all"]["gamma"] = "1.0";
            di["all"]["brightness"] = "0";
        }
        dlg.Init(di);
        if (dlg.ShowModal() == wxID_OK) {
            di.clear();
            dlg.Update(di);
            m_model->SetDimmingInfo(di);
            wxVariant v(CLICK_TO_EDIT);
            SetValue(v);
            return true;
        }
        return false;
    }
protected:
    Model* m_model;
};

class SubModelsDialogAdapter : public wxPGEditorDialogAdapter {
public:
    SubModelsDialogAdapter(Model* model, OutputManager* om) : wxPGEditorDialogAdapter(), m_model(model), _outputManager(om) {}
    virtual bool DoShowDialog(wxPropertyGrid* propGrid, wxPGProperty* WXUNUSED(property)) override {
        CollabLayoutEditLock collabLock(m_model, "submodels", propGrid);
        if (!collabLock.Granted()) {
            return false;
        }
        ModelDefinitionsDialog dlg(propGrid, _outputManager, m_model, TAB_SUBMODELS);
        bool const ok = dlg.ShowModal() == wxID_OK;
        // Export SubModels To Other Models mutates other models immediately, so this
        // must fire regardless of OK/Cancel - not gated inside the OK branch.
        ReloadSubModelLists(dlg, m_model);
        if (ok && dlg.HasContentChanged()) {
            wxVariant v(CLICK_TO_EDIT);
            SetValue(v);
            return true;
        }
        return false;
    }
protected:
    Model* m_model = nullptr;
    OutputManager* _outputManager = nullptr;
};

class ModelChainDialogAdapter : public wxPGEditorDialogAdapter {
public:
    ModelChainDialogAdapter(Model* model) : wxPGEditorDialogAdapter(), m_model(model) {}
    virtual bool DoShowDialog(wxPropertyGrid* propGrid, wxPGProperty* property) override {
        ModelChainDialog dlg(propGrid);
        dlg.Set(m_model, m_model->GetModelManager());
        if (dlg.ShowModal() == wxID_OK) {
            wxVariant v(dlg.Get());
            SetValue(v);
            return true;
        }
        return false;
    }
protected:
    Model* m_model = nullptr;
};

class StartChannelDialogAdapter : public wxPGEditorDialogAdapter {
public:
    StartChannelDialogAdapter(Model* model, std::string preview) : wxPGEditorDialogAdapter(), m_model(model), _preview(preview) {}
    virtual bool DoShowDialog(wxPropertyGrid* propGrid, wxPGProperty* property) override {
        StartChannelDialog dlg(propGrid);
        dlg.Set(property->GetValue().GetString(), m_model->GetModelManager(), _preview, m_model);
        if (dlg.ShowModal() == wxID_OK) {
            wxVariant v(dlg.Get());
            SetValue(v);
            return true;
        }
        return false;
    }
protected:
    Model* m_model = nullptr;
    std::string _preview;
};

class PopupDialogProperty : public wxStringProperty {
public:
    PopupDialogProperty(Model* m, OutputManager* om, const wxString& label, const wxString& name,
                        const wxString& value, int type)
        : wxStringProperty(label, name, value), m_model(m), _outputManager(om), m_tp(type) {}
    virtual const wxPGEditor* DoGetEditorClass() const override { return wxPGEditor_TextCtrlAndButton; }
    virtual wxPGEditorDialogAdapter* GetEditorDialog() const override {
        switch (m_tp) {
        case 1: return new StrandNodeNamesDialogAdapter(m_model);
        case 2: return new FacesDialogAdapter(m_model, _outputManager);
        case 3: return new DimmingCurveDialogAdapter(m_model);
        case 4: return new StatesDialogAdapter(m_model, _outputManager);
        case 5: return new SubModelsDialogAdapter(m_model, _outputManager);
        case 6: return new AliasDialogAdapter(m_model);
        default: break;
        }
        return nullptr;
    }
protected:
    Model* m_model = nullptr;
    OutputManager* _outputManager = nullptr;
    int m_tp = 0;
};

namespace {
wxString FormatStrandNodeNamesLabel(const Model& m) {
    const auto nodes = m.GetNodeCount();
    return wxString::Format("Strand/Node Names (%u %s)",
                            nodes, nodes == 1 ? "node" : "nodes");
}
wxString FormatFacesLabel(const Model& m) {
    return wxString::Format("Faces (%zu)", m.GetFaceInfo().size());
}
wxString FormatStatesLabel(const Model& m) {
    return wxString::Format("States (%zu)", m.GetStateInfo().size());
}
wxString FormatSubModelsLabel(const Model& m) {
    return wxString::Format("SubModels (%d)", m.GetNumSubModels());
}
wxString FormatAliasesLabel(const Model& m) {
    return wxString::Format("Aliases (%zu)", m.GetAliases().size());
}
// Choice index for an enum property: the changed property's index comes from
// the event (the grid can still hold the old value, or not have the property at
// all, when the change is injected by automation, which may pass the label
// instead of the index). Other properties are read from the grid. -1 if unknown.
int GetChoiceIndex(wxPropertyGridInterface* grid, wxPropertyGridEvent& event, const wxString& name, const wxArrayString& choices) {
    long idx = -1;
    if (event.GetPropertyName() == name) {
        wxVariant v = event.GetValue();
        if (v.GetType() == "string") {
            idx = choices.Index(v.GetString());
            if (idx == wxNOT_FOUND && !v.GetString().ToLong(&idx)) {
                idx = -1;
            }
        } else {
            idx = v.GetLong();
        }
    } else if (wxPGProperty* p = grid->GetPropertyByName(name); p != nullptr) {
        idx = p->GetValue().GetLong();
    }
    return (idx >= 0 && (size_t)idx < choices.GetCount()) ? (int)idx : -1;
}
} // namespace

class StartChannelProperty : public wxStringProperty {
public:
    StartChannelProperty(Model* m, int strand, const wxString& label, const wxString& name,
                         const wxString& value, std::string preview)
        : wxStringProperty(label, name, value), m_model(m), _preview(preview), m_strand(strand) {}
    virtual const wxPGEditor* DoGetEditorClass() const override { return wxPGEditor_TextCtrlAndButton; }
    virtual wxPGEditorDialogAdapter* GetEditorDialog() const override {
        return new StartChannelDialogAdapter(m_model, _preview);
    }
protected:
    Model* m_model = nullptr;
    std::string _preview;
    int m_strand = 0;
};

class ModelChainProperty : public wxStringProperty {
public:
    ModelChainProperty(Model* m, const wxString& label, const wxString& name, const wxString& value)
        : wxStringProperty(label, name, value), m_model(m) {}
    virtual const wxPGEditor* DoGetEditorClass() const override { return wxPGEditor_TextCtrlAndButton; }
    virtual wxPGEditorDialogAdapter* GetEditorDialog() const override {
        return new ModelChainDialogAdapter(m_model);
    }
protected:
    Model* m_model = nullptr;
};

//--- ModelPropertyAdapter implementation ---

ModelPropertyAdapter::ModelPropertyAdapter(Model& model) : _model(model) {}

void ModelPropertyAdapter::AddProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) {
    
    wxStopWatch sw;

    auto layoutGroupsList = Model::GetLayoutGroups(_model.GetModelManager());
    LAYOUT_GROUPS.clear();
    for (const auto& g : layoutGroupsList) {
        LAYOUT_GROUPS.Add(wxString(g));
    }

    wxPGProperty* sp;
    wxPGProperty* p;
    grid->Append(new wxPropertyCategory(DisplayAsTypeToString(_model.GetDisplayAs()), "ModelType"));

    AddTypeProperties(grid, outputManager);

    if (_model.SupportsLowDefinitionRender()) {
        p = grid->Append(new wxUIntProperty("Low Definition Factor", "LowDefinition", _model.GetLowDefFactor()));
        p->SetAttribute("Min", 1);
        p->SetAttribute("Max", 100);
        p->SetEditor("SpinCtrl");
    }

    _model._controller = 0;
    CONTROLLERS.clear();
    CONTROLLERS.Add(USE_START_CHANNEL);
    CONTROLLERS.Add(NO_CONTROLLER);

    if (_model.GetControllerName() == NO_CONTROLLER) {
        _model._controller = 1;
    }

    for (const auto& it : outputManager->GetAutoLayoutControllerNames()) {
        if (_model.GetControllerName() == it) {
            _model._controller = CONTROLLERS.size();
        }
        CONTROLLERS.Add(it);
    }

    if (CONTROLLERS.size() > 1) {
        p = grid->Append(new wxEnumProperty("Controller", "Controller", CONTROLLERS, wxArrayInt(), _model._controller));
        p->Enable(CONTROLLERS.size() > 0);
    }

    if (_model.HasOneString(_model.GetDisplayAs())) {
        p = grid->Append(new StartChannelProperty(&_model, 0, "Start Channel", "ModelStartChannel",
            _model.GetModelStartChannel(), xLightsApp::GetFrame()->GetSelectedLayoutPanelPreview()));
        p->Enable(_model.GetControllerName() == "" || _model._controller == 0);
    } else {
        p = grid->Append(new wxBoolProperty("Indiv Start Chans", "ModelIndividualStartChannels", _model.HasIndividualStartChannels()));
        p->SetAttribute("UseCheckbox", true);
        p->Enable(_model.GetNumStrings() > 1 && (_model.GetControllerName() == "" || _model._controller == 0));
        if (_model.GetNumStrings() > 1 && (_model.GetControllerName() != "" && _model._controller != 0)) {
            p->SetHelpString("Individual start channels cannot be set if you have assigned a model to a controller rather than using start channels.");
        } else {
            p->SetHelpString("");
        }
        sp = grid->AppendIn(p, new StartChannelProperty(&_model, 0, "Start Channel", "ModelStartChannel",
            _model.GetModelStartChannel(), xLightsApp::GetFrame()->GetSelectedLayoutPanelPreview()));
        sp->Enable(_model.GetControllerName() == "" || _model._controller == 0);
        if (_model.HasIndividualStartChannels()) {
            int c = _model.GetNumStrings();
            while ((int)_model.IndivStartChannelCount() < c) {
                _model.AddIndivStartChannel(_model.ComputeStringStartChannel(_model.IndivStartChannelCount()));
            }
            while ((int)_model.IndivStartChannelCount() > c) {
                _model.PopIndivStartChannel();
            }
            for (int x = 0; x < c; ++x) {
                std::string nm = _model.StartChanAttrName(x);
                std::string val = _model.GetIndividualStartChannel(x);
                if (x == 0) {
                    sp->SetLabel(nm);
                    sp->SetValue(val);
                } else {
                    sp = grid->AppendIn(p, new StartChannelProperty(&_model, x, nm, nm, val,
                        xLightsApp::GetFrame()->GetSelectedLayoutPanelPreview()));
                }
            }
        } else {
            _model.ClearIndividualStartChannels();
        }
    }

    if (CONTROLLERS.size() > 1 && _model.GetControllerName() != "" && _model.GetControllerProtocol() != "" && _model.GetControllerPort() != 0 && _model._controller != 0) {
        p = grid->Append(new ModelChainProperty(&_model, "Model Chain", "ModelChain",
            _model.GetModelChain() == "" ? _("Beginning").ToStdString() : _model.GetModelChain()));
        p->Enable(_model.GetControllerName() != "" && _model.GetControllerProtocol() != "" && _model.GetControllerPort() != 0 && _model._controller != 0);
    }

    int shadowModelFor = 0;
    OTHERMODELLIST.clear();
    OTHERMODELLIST.Add("");

    for (const auto& it : _model.GetModelManager()) {
        auto da = it.second->GetDisplayAs();
        if (da != DisplayAsType::ModelGroup && it.first != _model.GetName()) {
            if (_model.GetShadowModelFor() == it.first) {
                shadowModelFor = OTHERMODELLIST.size();
            }
            OTHERMODELLIST.Add(it.first);
        }
    }

    grid->Append(new wxEnumProperty("Shadow Model For", "ShadowModelFor", OTHERMODELLIST, wxArrayInt(), shadowModelFor));

    int motionParent = 0;
    MOTIONPARENTLIST.clear();
    MOTIONPARENTLIST.Add("");
    for (const auto& it : _model.GetModelManager()) {
        if (it.first != _model.GetName() && !it.second->GetMotionParts().empty()) {
            if (_model.GetMotionParent() == it.first) {
                motionParent = MOTIONPARENTLIST.size();
            }
            MOTIONPARENTLIST.Add(it.first);
        }
    }
    p = grid->Append(new wxEnumProperty("Motion Parent", "MotionParent", MOTIONPARENTLIST, wxArrayInt(), motionParent));
    p->SetHelpString("Follow a moving part of a servo model in the preview. Lay this model out over the part at its rest position.");
    MOTIONPARTLIST.clear();
    if (motionParent > 0) {
        Model* parent = _model.GetModelManager().GetModel(_model.GetMotionParent());
        int motionPart = 0;
        if (parent != nullptr) {
            for (const auto& part : parent->GetMotionParts()) {
                if (part == _model.GetMotionParentPart()) {
                    motionPart = MOTIONPARTLIST.size();
                }
                MOTIONPARTLIST.Add(part);
            }
        }
        if (!MOTIONPARTLIST.empty()) {
            grid->Append(new wxEnumProperty("Motion Part", "MotionParentPart", MOTIONPARTLIST, wxArrayInt(), motionPart));
        }
    }

    int layout_group_number = 0;
    for (int grp = 0; grp < (int)LAYOUT_GROUPS.Count(); ++grp) {
        if (LAYOUT_GROUPS[grp] == _model.GetLayoutGroup()) {
            layout_group_number = grp;
            break;
        }
    }

    grid->Append(new wxStringProperty("Description", "Description", _model.GetDescription()));
    grid->Append(new wxEnumProperty("Preview", "ModelLayoutGroup", LAYOUT_GROUPS, wxArrayInt(), layout_group_number));

    p = grid->Append(new PopupDialogProperty(
        &_model, outputManager,
        FormatStrandNodeNamesLabel(_model),
        "ModelStrandNodeNames", CLICK_TO_EDIT, 1));
    grid->LimitPropertyEditing(p);
    p = grid->Append(new PopupDialogProperty(
        &_model, outputManager,
        FormatFacesLabel(_model),
        "ModelFaces", CLICK_TO_EDIT, 2));
    grid->LimitPropertyEditing(p);
    p = grid->Append(new PopupDialogProperty(&_model, outputManager, "Dimming Curves", "ModelDimmingCurves", CLICK_TO_EDIT, 3));
    grid->LimitPropertyEditing(p);
    p = grid->Append(new PopupDialogProperty(
        &_model, outputManager,
        FormatStatesLabel(_model),
        "ModelStates", CLICK_TO_EDIT, 4));
    grid->LimitPropertyEditing(p);
    p = grid->Append(new PopupDialogProperty(
        &_model, outputManager,
        FormatSubModelsLabel(_model),
        "SubModels", CLICK_TO_EDIT, 5));
    grid->LimitPropertyEditing(p);
    p = grid->Append(new PopupDialogProperty(
        &_model, outputManager,
        FormatAliasesLabel(_model),
        "Aliases", CLICK_TO_EDIT, 6));
    grid->LimitPropertyEditing(p);
    p->SetHelpString("Aliases are used in mapping to provide alternate names for this model which might match a model in a sequence you are importing from. To use it use the Auto Map button.");

    auto modelGroups = _model.GetModelManager().GetGroupsContainingModel(&_model);
    if (modelGroups.size() > 0) {
        std::string mgs;
        std::string mgscr;
        for (const auto& it : modelGroups) {
            if (mgs != "") {
                mgs += ", ";
                mgscr += "\n";
            }
            mgs += it;
            mgscr += it;
        }
        p = grid->Append(new wxStringProperty("In Model Groups", "MGS", mgs));
        p->SetHelpString(mgscr);
        p->SetTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
        p->ChangeFlag(wxPGFlags::ReadOnly, true);
    }

    // Model Set membership (read-only row). See plans/layout-group-move-lock.md.
    if (auto* set = _model.GetModelManager().GetSetManager().GetSetContaining(_model.GetName())) {
        p = grid->Append(new wxStringProperty(_("In Model Set"), "ModelSet", set->GetName()));
        p->SetHelpString(_("This model belongs to a Model Set. Dragging any member of the Set moves them all together.\n"
                           "Hold Alt/Option while dragging to move only this model and reposition it within the Set.\n"
                           "Manage Sets via the right-click menu on the Layout tab."));
        p->SetTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
        p->ChangeFlag(wxPGFlags::ReadOnly, true);
    }

    AddControllerProperties(grid);

    p = grid->Append(new wxPropertyCategory("String Properties", "ModelStringProperties"));
    int i = NODE_TYPES.Index(_model.GetStringType());
    if (i == wxNOT_FOUND) {
        i = NODE_TYPES.Index("Single Color");
    }
    grid->AppendIn(p, new wxEnumProperty("String Type", "ModelStringType", NODE_TYPES, wxArrayInt(), i));
    if (NODE_TYPES[i] == "Single Color" || NODE_TYPES[i] == "Single Color Intensity" || NODE_TYPES[i] == "Node Single Color") {
        wxColor v;
        std::string st = _model.GetStringType();
        if (st == "Single Color Red") {
            v = *wxRED;
        } else if (st == "Single Color Green" || st == "G") {
            v = *wxGREEN;
        } else if (st == "Single Color Blue" || st == "B") {
            v = *wxBLUE;
        } else if (st == "Single Color White" || st == "W") {
            v = *wxWHITE;
        } else if (st == "Single Color Custom" || st == "Single Color Intensity" || st == "Node Single Color") {
            v = xlColorToWxColour(_model.GetCustomColor());
        } else if (st[0] == '#') {
            v = xlColorToWxColour(xlColor(st));
        }
        grid->AppendIn(p, new wxColourProperty("Color", "ModelStringColor", v));
        if (NODE_TYPES[i] == "Node Single Color") {
            grid->GetPropertyByName("ModelStringType")->SetHelpString("This represents a string of single color LEDS which are individually controlled. These are very uncommon.");
        }
    } else if (NODE_TYPES[i] == "Superstring") {
        auto& ssc = _model.GetSuperStringColours();
        if (ssc.size() == 0) {
            _model.InitSuperStringColours();
        }
        auto& ssc2 = _model.GetSuperStringColours();
        sp = grid->AppendIn(p, new wxIntProperty("Colors", "SuperStringColours", ssc2.size()));
        sp->SetAttribute("Min", 1);
        sp->SetAttribute("Max", 32);
        sp->SetEditor("SpinCtrl");
        for (int j = 0; j < (int)ssc2.size(); ++j) {
            grid->AppendIn(p, new wxColourProperty(wxString::Format("Color %d", j + 1),
                wxString::Format("SuperStringColour%d", j), xlColorToWxColour(ssc2[j])));
        }
    } else {
        sp = grid->AppendIn(p, new wxColourProperty("Color", "ModelStringColor", *wxRED));
        sp->Enable(false);
    }
    sp = grid->AppendIn(p, new wxEnumProperty("RGBW Color Handling", "ModelRGBWHandling", RGBW_HANDLING, wxArrayInt(), _model.GetRGBWHandlingType()));
    if (_model.HasSingleChannel(_model.GetStringType()) || _model.GetNodeChannelCount(_model.GetStringType()) < 4) {
        sp->Enable(false);
    }

    p = grid->Append(new wxPropertyCategory("Appearance", "ModelAppearance"));
    sp = grid->AppendIn(p, new wxBoolProperty("Active", "Active", _model.IsActive()));
    sp->SetHelpString("If unchecked the model will not be shown in the layout screen.");
    sp->SetAttribute("UseCheckbox", true);
    sp = grid->AppendIn(p, new wxUIntProperty("Pixel Size", "ModelPixelSize", _model.GetPixelSize()));
    sp->SetAttribute("Min", 1);
    sp->SetAttribute("Max", 300);
    sp->SetEditor("SpinCtrl");
    sp->SetHelpString("By increasing the pixel size, the appearance of the element can be made to display a bigger size.");

    sp = grid->AppendIn(p, new wxEnumProperty("Pixel Style", "ModelPixelStyle", PIXEL_STYLES, wxArrayInt(), (int)_model.GetPixelStyle()));
    sp->SetHelpString("A visual representation of a pixel.");
    sp = grid->AppendIn(p, new wxUIntProperty("Transparency", "ModelPixelTransparency", _model.GetTransparency()));
    sp->SetHelpString("Adjust how opaque the element is on the display.");
    sp->SetAttribute("Min", 0);
    sp->SetAttribute("Max", 100);
    sp->SetEditor("SpinCtrl");
    sp = grid->AppendIn(p, new wxUIntProperty("Black Transparency", "ModelPixelBlackTransparency", _model.GetBlackTransparency()));
    sp->SetHelpString("Adjust how transparent the element is on the display.");
    sp->SetAttribute("Min", 0);
    sp->SetAttribute("Max", 100);
    sp->SetEditor("SpinCtrl");
    sp = grid->AppendIn(p, new wxColourProperty("Tag Color", "ModelTagColour", xlColorToWxColour(_model.GetTagColour())));
    sp->SetHelpString("A visual color assigned to the model in the model list.");
    UpdateControllerProperties(grid);
    DisableUnusedProperties(grid);

    if (sw.Time() > 500)
        spdlog::debug("        ModelPropertyAdapter::AddProperties took {}ms", sw.Time());
}

void ModelPropertyAdapter::UpdateProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) {
    UpdateTypeProperties(grid);

    if (auto* pp = grid->GetPropertyByName("ModelStrandNodeNames")) {
        pp->SetLabel(FormatStrandNodeNamesLabel(_model));
        grid->RefreshProperty(pp);
    }
    if (auto* pp = grid->GetPropertyByName("ModelFaces")) {
        pp->SetLabel(FormatFacesLabel(_model));
        grid->RefreshProperty(pp);
    }
    if (auto* pp = grid->GetPropertyByName("ModelStates")) {
        pp->SetLabel(FormatStatesLabel(_model));
        grid->RefreshProperty(pp);
    }
    if (auto* pp = grid->GetPropertyByName("SubModels")) {
        pp->SetLabel(FormatSubModelsLabel(_model));
        grid->RefreshProperty(pp);
    }
    if (auto* pp = grid->GetPropertyByName("Aliases")) {
        pp->SetLabel(FormatAliasesLabel(_model));
        grid->RefreshProperty(pp);
    }

    if (grid->GetPropertyByName("Controller") != nullptr) {
        grid->GetPropertyByName("Controller")->Enable(outputManager->GetAutoLayoutControllerNames().size() > 0);
    }

    if (_model.HasOneString(_model.GetDisplayAs()) && grid->GetPropertyByName("ModelStartChannel") != nullptr) {
        grid->GetPropertyByName("ModelStartChannel")->Enable(_model.GetControllerName() == "" || _model._controller == 0);
    } else {
        if (grid->GetPropertyByName("ModelIndividualStartChannels") != nullptr) {
            grid->GetPropertyByName("ModelIndividualStartChannels")->Enable(_model.GetNumStrings() > 1 && (_model.GetControllerName() == "" || _model._controller == 0));
            if (_model.GetNumStrings() > 1 && (_model.GetControllerName() != "" && _model._controller != 0)) {
                grid->GetPropertyByName("ModelIndividualStartChannels")->SetHelpString("Individual start channels cannot be set if you have assigned a model to a controller rather than using start channels.");
            } else {
                grid->GetPropertyByName("ModelIndividualStartChannels")->SetHelpString("");
            }
        }
        if (grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel") != nullptr) {
            grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->Enable(_model.GetControllerName() == "" || _model._controller == 0);
        }
    }

    if (grid->GetPropertyByName("ModelChain") != nullptr) {
        grid->GetPropertyByName("ModelChain")->Enable(_model.GetControllerName() != "" && _model.GetControllerProtocol() != "" && _model.GetControllerPort() != 0 && _model._controller != 0);
    }

    UpdateControllerProperties(grid);

    if (grid->GetPropertyByName("ModelStringType") != nullptr) {
        int i = grid->GetPropertyByName("ModelStringType")->GetValue().GetLong();
        if (NODE_TYPES[i] == "Single Color" || NODE_TYPES[i] == "Single Color Intensity" || NODE_TYPES[i] == "Node Single Color") {
            if (grid->GetPropertyByName("ModelStringColor") != nullptr) {
                grid->GetPropertyByName("ModelStringColor")->Enable();
            }
            if (NODE_TYPES[i] == "Node Single Color") {
                grid->GetPropertyByName("ModelStringType")->SetHelpString("This represents a string of single color LEDS which are individually controlled. These are very uncommon.");
            } else {
                grid->GetPropertyByName("ModelStringType")->SetHelpString("");
            }
        } else {
            if (grid->GetPropertyByName("ModelStringColor") != nullptr) {
                grid->GetPropertyByName("ModelStringColor")->Enable(false);
            }
        }
    }

    if (grid->GetPropertyByName("ModelRGBWHandling") != nullptr) {
        grid->GetPropertyByName("ModelRGBWHandling")->Enable(!(_model.HasSingleChannel(_model.GetStringType()) || _model.GetNodeChannelCount(_model.GetStringType()) != 4));
    }
}

void ModelPropertyAdapter::AddTypeProperties(wxPropertyGridInterface* grid, OutputManager* outputManager) {
}

void ModelPropertyAdapter::UpdateTypeProperties(wxPropertyGridInterface* grid) {
}

void ModelPropertyAdapter::AddControllerProperties(wxPropertyGridInterface* grid) {
    auto caps = _model.GetControllerCaps();

    wxString protocol = _model.GetControllerProtocol();

    wxPGProperty* p = grid->Append(new wxPropertyCategory("Controller Connection", "ModelControllerConnectionProperties"));

    wxPGProperty* sp = nullptr;
    if (caps != nullptr && protocol != "" && _model.IsSerialProtocol() && caps->SupportsExtraSerialPorts()) {
        // The controller's own ports and the adapters it can drive, by name: the adapters'
        // port numbers mean nothing to a user.
        int const port = _model.GetControllerPort(1);
        wxPGChoices choices;
        choices.Add("Not Set", 0);
        for (int i = 1; i <= caps->GetMaxSerialPort(); i++) {
            choices.Add(caps->GetSerialPortLabel(i), i);
        }
        for (int i : caps->GetExtraSerialPorts()) {
            choices.Add(caps->GetSerialPortLabel(i), i);
        }
        if (choices.Index(port) == wxNOT_FOUND) {
            choices.Add(wxString::Format("Serial Port %d", port), port);
        }
        sp = grid->AppendIn(p, new wxEnumProperty("Port", "ModelControllerConnectionPort", choices, port));
    } else {
        sp = grid->AppendIn(p, new wxUIntProperty("Port", "ModelControllerConnectionPort", _model.GetControllerPort(1)));
        sp->SetAttribute("Min", 0);
        if (caps == nullptr || protocol == "") {
            sp->SetAttribute("Max", MOST_CONTROLLER_PORTS_WE_EXPECT);
        } else {
            if (_model.IsSerialProtocol()) {
                sp->SetAttribute("Max", caps->GetMaxSerialPort());
            } else if (_model.IsPixelProtocol()) {
                sp->SetAttribute("Max", caps->GetMaxPixelPort());
            } else if (_model.IsLEDPanelMatrixProtocol()) {
                sp->SetAttribute("Max", caps->GetMaxLEDPanelMatrixPort());
            } else if (_model.IsVirtualMatrixProtocol()) {
                sp->SetAttribute("Max", caps->GetMaxVirtualMatrixPort());
            } else if (_model.IsPWMProtocol()) {
                sp->SetAttribute("Max", caps->GetMaxPWMPort());
            } else {
                sp->SetAttribute("Max", MOST_CONTROLLER_PORTS_WE_EXPECT);
            }
        }
        sp->SetEditor("SpinCtrl");
    }

    std::vector<std::string> cp;
    int idx = -1;
    _model.GetControllerProtocols(cp, idx);

    std::vector<std::string> cs;
    int idxs = -1;
    if (idx >= 0 && idx < (int)cp.size()) {
        _model.GetSerialProtocolSpeeds(cp[idx], cs, idxs);
    }

    if (_model.IsPixelProtocol()) {
        int smartRemoteCount = 15;
        if (caps != nullptr) {
            smartRemoteCount = caps->GetSmartRemoteCount();
        }
        if (smartRemoteCount != 0) {
            int sr = _model.GetSmartRemote();

            sp = grid->AppendIn(p, new wxBoolProperty("Use Smart Remote", "UseSmartRemote", _model.IsCtrlPropertySet(CtrlProps::USE_SMART_REMOTE)));
            sp->SetAttribute("UseCheckbox", true);
            p->SetHelpString("Enable Smart Remote for this Model.");

            if (_model.IsCtrlPropertySet(CtrlProps::USE_SMART_REMOTE)) {
                if (_model.GetSmartRemote() != 0) {
                    auto const& srTypes = _model.GetSmartRemoteTypes();
                    if (srTypes.size() > 1) {
                        wxArrayString srlist;
                        for (auto const& typ : srTypes) {
                            srlist.Add(typ);
                        }
                        grid->AppendIn(p, new wxEnumProperty("Smart Remote Type", "SmartRemoteType", srlist, wxArrayInt(), _model.GetSmartRemoteTypeIndex(_model.GetSmartRemoteType())));
                    } else {
                        std::string type = _model.GetSmartRemoteType();
                        auto smt = grid->AppendIn(p, new wxStringProperty("Smart Remote Type", "SmartRemoteType", type));
                        smt->ChangeFlag(wxPGFlags::ReadOnly, true);
                        smt->SetTextColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
                    }
                }

                wxArrayString srv;
                for (const auto& v : _model.GetSmartRemoteValues(smartRemoteCount)) srv.Add(wxString(v));
                grid->AppendIn(p, new wxEnumProperty("Smart Remote", "SmartRemote", srv, wxArrayInt(), sr - 1));

                if (_model.GetNumPhysicalStrings() > 1) {
                    sp = grid->AppendIn(p, new wxUIntProperty("Max Cascade Remotes", "MaxCascadeRemotes", _model.GetSRMaxCascade()));
                    sp->SetAttribute("Min", 1);
                    sp->SetAttribute("Max", smartRemoteCount);
                    p->SetHelpString("This is the number of smart remotes on a chain to use so if start is B and this is 2 then B and C remotes will be used.");
                    sp->SetEditor("SpinCtrl");

                    sp = grid->AppendIn(p, new wxBoolProperty("Cascade On Port", "CascadeOnPort", _model.GetSRCascadeOnPort()));
                    sp->SetAttribute("UseCheckbox", true);
                    p->SetHelpString("When selected order is 1A 1B 1C etc. When not selected order is 1A 2A 3A 4A 1B etc.");
                }
            }
        }
    }

    if (cp.size() > 0) {
        wxArrayString cpWx;
        for (const auto& s : cp) cpWx.Add(wxString(s));
        sp = grid->AppendIn(p, new wxEnumProperty("Protocol", "ModelControllerConnectionProtocol", cpWx, wxArrayInt(), idx));
        if (cp.size() == 1 && idx == 0) {
            grid->DisableProperty(sp);
        }
    }

    if (_model.IsSerialProtocol() && IsLOREnhancedProtocol(protocol)) {
        // Stored as the DMX channel: each LOR unit ID takes 510 channels of the port.
        int ch = _model.GetControllerDMXChannel();
        sp = grid->AppendIn(p, new wxUIntProperty("Unit ID", "ModelControllerConnectionLORUnitId", LOREnhancedUnitFromChannel(ch)));
        sp->SetAttribute("Min", 1);
        sp->SetAttribute("Max", LOR_ENHANCED_MAX_UNIT);
        sp->SetEditor("SpinCtrl");
        sp->SetHelpString("The LOR unit ID the model starts on. A string with more pixels than the rest of the unit carries on into the next unit ID, and each further string of the model starts on the next port's unit ID.");
        sp = grid->AppendIn(p, new wxUIntProperty("Start Pixel", "ModelControllerConnectionLORStartPixel", LOREnhancedPixelFromChannel(ch)));
        sp->SetAttribute("Min", 1);
        sp->SetAttribute("Max", LOR_ENHANCED_PIXELS_PER_UNIT);
        sp->SetEditor("SpinCtrl");
        sp->SetHelpString("The pixel on the LOR unit where the model starts.");
        sp = grid->AppendIn(p, new wxBoolProperty("340 Pixels Per Port", "ModelControllerConnectionLOR340", _model.GetControllerLORPortPixels() == 340));
        sp->SetAttribute("UseCheckbox", true);
        sp->SetHelpString("The controller's ports are set for 340 pixels, so each port answers to two unit IDs and each string of the model starts two unit IDs after the one before.");
        if (_model.GetNumPhysicalStrings() > 1) {
            // the unit IDs each string lands on, as the upload configures them
            std::string ids;
            int string = -1;
            for (const auto& r : _model.GetLOREnhancedRuns(ch)) {
                ids += r.string == string ? "+" : (ids.empty() ? "" : ", ");
                ids += std::to_string(r.unit);
                string = r.string;
            }
            sp = grid->AppendIn(p, new wxStringProperty("String Unit IDs", "ModelControllerConnectionLORStringUnits", ids));
            sp->ChangeFlag(wxPGFlags::ReadOnly, true);
            sp->SetHelpString("The unit ID each string of the model is on, in string order. A string that carries on into another unit ID shows it after a +.");
        }
        wxArrayString csWx;
        for (const auto& s : cs) csWx.Add(wxString(s));
        sp = grid->AppendIn(p, new wxEnumProperty("Speed", "ModelControllerConnectionSpeed", csWx, wxArrayInt(), idxs));
    } else if (_model.IsSerialProtocol()) {
        sp = grid->AppendIn(p, new wxUIntProperty(protocol + " Channel", "ModelControllerConnectionDMXChannel", _model.GetControllerDMXChannel()));
        sp->SetAttribute("Min", 1);
        if (caps == nullptr) {
            sp->SetAttribute("Max", 512);
        } else {
            sp->SetAttribute("Max", caps->GetMaxSerialPortChannels());
        }
        sp->SetEditor("SpinCtrl");
        if (idx >= 0 && idx < (int)cp.size() && (cp[idx] != "dmx" || Contains(protocol, "DMX"))) {
            // non dmx protocols support speeds
            wxArrayString csWx;
            for (const auto& s : cs) csWx.Add(wxString(s));
            sp = grid->AppendIn(p, new wxEnumProperty("Speed", "ModelControllerConnectionSpeed", csWx, wxArrayInt(), idxs));
            if (cs.size() == 1 && idxs == 0) {
                grid->DisableProperty(sp);
            }
        }

    } else if (_model.IsPWMProtocol()) {
        if (!IsDmxDisplayType(_model.GetDisplayAs())) { //DMX models handle this themselves
            auto sp2 = grid->AppendIn(sp, new wxFloatProperty("Gamma", "ModelControllerConnectionPixelGamma", _model.GetControllerGamma()));
            sp2->SetAttribute("Min", 0.1);
            sp2->SetAttribute("Max", 5.0);
            sp2->SetAttribute("Precision", 1);
            sp2->SetAttribute("Step", 0.1);
            sp2->SetEditor("SpinCtrl");

            sp2 = grid->AppendIn(sp, new wxUIntProperty("Brightness", "ModelControllerConnectionPixelBrightness", _model.GetControllerBrightness()));
            sp2->SetAttribute("Min", 0);
            sp2->SetAttribute("Max", 100);
            sp2->SetEditor("SpinCtrl");
        }
    } else if (_model.IsPixelProtocol()) {
        if (caps == nullptr || caps->SupportsPixelPortNullPixels()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set Start Null Pixels", "ModelControllerConnectionPixelSetNullNodes", _model.IsCtrlPropertySet(CtrlProps::START_NULLS_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            auto sp2 = grid->AppendIn(sp, new wxUIntProperty("Start Null Pixels", "ModelControllerConnectionPixelNullNodes", _model.GetControllerStartNulls()));
            sp2->SetAttribute("Min", 0);
            sp2->SetAttribute("Max", 100);
            sp2->SetEditor("SpinCtrl");
            if (!_model.IsCtrlPropertySet(CtrlProps::START_NULLS_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }

        if (caps == nullptr || caps->SupportsPixelPortEndNullPixels()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set End Null Pixels", "ModelControllerConnectionPixelSetEndNullNodes", _model.IsCtrlPropertySet(CtrlProps::END_NULLS_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            auto sp2 = grid->AppendIn(sp, new wxUIntProperty("End Null Pixels", "ModelControllerConnectionPixelEndNullNodes", _model.GetControllerEndNulls()));
            sp2->SetAttribute("Min", 0);
            sp2->SetAttribute("Max", 100);
            sp2->SetEditor("SpinCtrl");
            if (!_model.IsCtrlPropertySet(CtrlProps::END_NULLS_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }

        if (caps == nullptr || caps->SupportsPixelPortBrightness()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set Brightness", "ModelControllerConnectionPixelSetBrightness", _model.IsCtrlPropertySet(CtrlProps::BRIGHTNESS_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            auto sp2 = grid->AppendIn(sp, new wxUIntProperty("Brightness", "ModelControllerConnectionPixelBrightness", _model.GetControllerBrightness()));
            sp2->SetAttribute("Min", 0);
            sp2->SetAttribute("Max", 100);
            sp2->SetEditor("SpinCtrl");
            if (!_model.IsCtrlPropertySet(CtrlProps::BRIGHTNESS_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }

        if (caps == nullptr || caps->SupportsPixelPortGamma()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set Gamma", "ModelControllerConnectionPixelSetGamma", _model.IsCtrlPropertySet(CtrlProps::GAMMA_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            auto sp2 = grid->AppendIn(sp, new wxFloatProperty("Gamma", "ModelControllerConnectionPixelGamma", _model.GetControllerGamma()));
            sp2->SetAttribute("Min", 0.1);
            sp2->SetAttribute("Max", 5.0);
            sp2->SetAttribute("Precision", 1);
            sp2->SetAttribute("Step", 0.1);
            sp2->SetEditor("SpinCtrl");
            if (!_model.IsCtrlPropertySet(CtrlProps::GAMMA_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }

        if (caps == nullptr || caps->SupportsPixelPortColourOrder()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set Color Order", "ModelControllerConnectionPixelSetColorOrder", _model.IsCtrlPropertySet(CtrlProps::COLOR_ORDER_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            wxArrayString colorOrderChoices;
            for (const auto& co : Model::CONTROLLER_COLORORDER) colorOrderChoices.Add(wxString(co));
            int cidx = colorOrderChoices.Index(_model.GetControllerColorOrder());
            auto sp2 = grid->AppendIn(sp, new wxEnumProperty("Color Order", "ModelControllerConnectionPixelColorOrder", colorOrderChoices, wxArrayInt(), cidx < 0 ? 0 : cidx));
            if (!_model.IsCtrlPropertySet(CtrlProps::COLOR_ORDER_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }

        if (caps == nullptr || caps->SupportsPixelPortDirection()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set Pixel Direction", "ModelControllerConnectionPixelSetDirection", _model.IsCtrlPropertySet(CtrlProps::REVERSE_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            auto sp2 = grid->AppendIn(sp, new wxEnumProperty("Direction", "ModelControllerConnectionPixelDirection", CONTROLLER_DIRECTION, wxArrayInt(), _model.GetControllerReverse()));
            if (!_model.IsCtrlPropertySet(CtrlProps::REVERSE_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }

        if (caps == nullptr || caps->SupportsPixelPortGrouping()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set Group Count", "ModelControllerConnectionPixelSetGroupCount", _model.IsCtrlPropertySet(CtrlProps::GROUP_COUNT_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            auto sp2 = grid->AppendIn(sp, new wxUIntProperty("Group Count", "ModelControllerConnectionPixelGroupCount", _model.GetControllerGroupCount()));
            sp2->SetAttribute("Min", 1);
            sp2->SetAttribute("Max", 500);
            sp2->SetEditor("SpinCtrl");
            if (!_model.IsCtrlPropertySet(CtrlProps::GROUP_COUNT_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }

        if (caps == nullptr || caps->SupportsPixelZigZag()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set Zig Zag", "ModelControllerConnectionPixelSetZigZag", _model.IsCtrlPropertySet(CtrlProps::ZIG_ZAG_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            auto sp2 = grid->AppendIn(sp, new wxUIntProperty("Zig Zag", "ModelControllerConnectionPixelZigZag", _model.GetControllerZigZag()));
            sp2->SetAttribute("Min", 0);
            sp2->SetAttribute("Max", 1000);
            sp2->SetEditor("SpinCtrl");
            if (!_model.IsCtrlPropertySet(CtrlProps::ZIG_ZAG_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }

        if (caps == nullptr || caps->SupportsTs()) {
            sp = grid->AppendIn(p, new wxBoolProperty("Set Smart Ts", "ModelControllerConnectionPixelSetTs", _model.IsCtrlPropertySet(CtrlProps::TS_ACTIVE)));
            sp->SetAttribute("UseCheckbox", true);
            auto sp2 = grid->AppendIn(sp, new wxUIntProperty("Smart Ts", "ModelControllerConnectionPixelTs", _model.GetSmartTs()));
            sp2->SetAttribute("Min", 0);
            sp2->SetAttribute("Max", 20);
            sp2->SetEditor("SpinCtrl");
            if (!_model.IsCtrlPropertySet(CtrlProps::TS_ACTIVE)) {
                grid->DisableProperty(sp2);
                grid->Collapse(sp);
            }
        }
    }
}

void ModelPropertyAdapter::UpdateControllerProperties(wxPropertyGridInterface* grid) {
    auto caps = _model.GetControllerCaps();

    auto p = grid->GetPropertyByName("ModelControllerConnectionPort");
    if (p != nullptr) {
        if (_model.GetControllerName() != "" && _model._controller != 0 && _model.GetControllerPort(1) == 0) {
            if (caps != nullptr && caps->GetMaxPixelPort() == 0 && caps->GetMaxSerialPort() == 0) {
                // we let this be 0
            } else {
                p->SetHelpString("When using controller name instead of start channels then port must be specified if the controller has ports.");
                p->SetBackgroundColour(*wxRED);
            }
        } else {
            p->SetHelpString("");
            p->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX));
        }
    }

    p = grid->GetPropertyByName("ModelControllerConnectionProtocol");
    if (p != nullptr) {
        if (_model.GetControllerName() != "" && _model._controller != 0 && (_model.GetControllerPort() == 0 || _model.GetControllerProtocol() == "")) {
            p->SetHelpString("When using controller name instead of start channels then protocol must be specified.");
            p->SetBackgroundColour(*wxRED);
        } else {
            p->SetHelpString("");
            grid->GetPropertyByName("ModelControllerConnectionProtocol")->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX));
        }
    }

    if (grid->GetPropertyByName("ModelChain") != nullptr) {
        ColourClashingChains(grid->GetPropertyByName("ModelChain"));
    }

    if (_model.IsPixelProtocol()) {
        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetNullNodes") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::START_NULLS_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetNullNodes")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetNullNodes.ModelControllerConnectionPixelNullNodes")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetNullNodes")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetNullNodes.ModelControllerConnectionPixelNullNodes")->Enable();
            }
        }

        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetEndNullNodes") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::END_NULLS_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetEndNullNodes")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetEndNullNodes.ModelControllerConnectionPixelEndNullNodes")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetEndNullNodes")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetEndNullNodes.ModelControllerConnectionPixelEndNullNodes")->Enable();
            }
        }

        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetBrightness") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::BRIGHTNESS_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetBrightness")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetBrightness.ModelControllerConnectionPixelBrightness")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetBrightness")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetBrightness.ModelControllerConnectionPixelBrightness")->Enable();
            }
        }

        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetGamma") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::GAMMA_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetGamma")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetGamma.ModelControllerConnectionPixelGamma")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetGamma")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetGamma.ModelControllerConnectionPixelGamma")->Enable();
            }
        }

        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetColorOrder") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::COLOR_ORDER_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetColorOrder")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetColorOrder.ModelControllerConnectionPixelColorOrder")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetColorOrder")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetColorOrder.ModelControllerConnectionPixelColorOrder")->Enable();
            }
        }

        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetDirection") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::REVERSE_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetDirection")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetDirection.ModelControllerConnectionPixelDirection")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetDirection")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetDirection.ModelControllerConnectionPixelDirection")->Enable();
            }
        }

        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetGroupCount") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::GROUP_COUNT_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetGroupCount")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetGroupCount.ModelControllerConnectionPixelGroupCount")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetGroupCount")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetGroupCount.ModelControllerConnectionPixelGroupCount")->Enable();
            }
        }

        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetZigZag") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::ZIG_ZAG_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetZigZag")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetZigZag.ModelControllerConnectionPixelZigZag")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetZigZag")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetZigZag.ModelControllerConnectionPixelZigZag")->Enable();
            }
        }

        if (grid->GetPropertyByName("ModelControllerConnectionPixelSetTs") != nullptr) {
            if (!_model.IsCtrlPropertySet(CtrlProps::TS_ACTIVE)) {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetTs")->SetExpanded(false);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetTs.ModelControllerConnectionPixelTs")->Enable(false);
            } else {
                grid->GetPropertyByName("ModelControllerConnectionPixelSetTs")->SetExpanded(true);
                grid->GetPropertyByName("ModelControllerConnectionPixelSetTs.ModelControllerConnectionPixelTs")->Enable();
            }
        }
    }
    grid->RefreshGrid();
}

void ModelPropertyAdapter::AddSizeLocationProperties(wxPropertyGridInterface* grid) {
    ScreenLocationPropertyHelper::AddSizeLocationProperties(_model.GetModelScreenLocation(), grid);
}

void ModelPropertyAdapter::AddDimensionProperties(wxPropertyGridInterface* grid) {
    ScreenLocationPropertyHelper::AddDimensionProperties(_model.GetModelScreenLocation(), grid);
}

void ModelPropertyAdapter::ColourClashingChains(wxPGProperty* p) {
    if (p == nullptr)
        return;

    std::string tip;
    if (_model.GetControllerName() != "" && _model._controller != 0 && _model.GetControllerProtocol() != "" && _model.GetControllerPort() != 0 && p->IsEnabled()) {
        if (!_model.GetModelManager().IsValidControllerModelChain(&_model, tip)) {
            p->SetHelpString(tip);
            p->SetBackgroundColour(*wxRED);
        } else {
            p->SetHelpString("");
            p->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX));
        }
    } else {
        p->SetHelpString("");
        p->SetBackgroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX));
    }
}

void ModelPropertyAdapter::AdjustStringProperties(wxPropertyGridInterface* grid, int newNum) {
    wxPropertyGrid* pg = static_cast<wxPropertyGrid*>(grid);
    wxPGProperty* p = grid->GetPropertyByName("ModelIndividualStartChannels");
    if (p != nullptr) {
        pg->Freeze();
        p->Enable(_model.GetControllerName() == "" || _model._controller == 0);
        bool adv = p->GetValue().GetBool();
        if (adv) {
            int count = p->GetChildCount();
            while (count > newNum) {
                count--;
                wxString nm = _model.StartChanAttrName(count);
                wxPGProperty* sp = grid->GetPropertyByName("ModelIndividualStartChannels." + nm);
                if (sp != nullptr) {
                    grid->DeleteProperty(sp);
                }
                _model.PopIndivStartChannel();
            }
            while (count < newNum) {
                wxString nm = _model.StartChanAttrName(count);
                std::string val = _model.ComputeStringStartChannel(count);
                _model.SetIndividualStartChannel(count, val);
                grid->AppendIn(p, new StartChannelProperty(&_model, count, nm, nm, val, xLightsApp::GetFrame()->GetSelectedLayoutPanelPreview()));
                p->Enable(_model.GetControllerName() == "" || _model._controller == 0);
                count++;
            }
        } else if (p->GetChildCount() > 1) {
            int count = p->GetChildCount();
            for (int x = 1; x < count; ++x) {
                wxString nm = _model.StartChanAttrName(x);
                wxPGProperty* sp = grid->GetPropertyByName("ModelIndividualStartChannels." + nm);
                if (sp != nullptr) {
                    grid->DeleteProperty(sp);
                }
            }
        }
        wxPGProperty* sp = grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel");
        if (sp != nullptr) {
            if (adv) {
                sp->SetLabel(_model.StartChanAttrName(0));
            } else {
                sp->SetLabel("Start Channel");
            }
        }
        p->Enable(_model.GetNumStrings() > 1 && (_model.GetControllerName() == "" || _model._controller == 0 || _model.GetModelChain() == ""));
        pg->Thaw();
        pg->RefreshGrid();
    }
}

void ModelPropertyAdapter::AddLayerSizeProperty(wxPropertyGridInterface* grid) {
    wxPGProperty* psn = grid->Append(new wxUIntProperty("Layers", "Layers", _model.GetLayerSizeCount()));
    psn->SetAttribute("Min", 1);
    psn->SetAttribute("Max", 100);
    psn->SetEditor("SpinCtrl");

    if (_model.GetLayerSizeCount() > 1) {
        for (int i = 0; i < (int)_model.GetLayerSizeCount(); ++i) {
            wxString id = wxString::Format("Layer%d", i);
            wxString nm = wxString::Format("Layer %d", i + 1);
            if (i == 0)
                nm = "Inside";
            else if (i == (int)_model.GetLayerSizeCount() - 1)
                nm = "Outside";

            wxPGProperty* pls = grid->AppendIn(psn, new wxUIntProperty(nm, id, _model.GetLayerSize(i)));
            pls->SetAttribute("Min", 1);
            pls->SetAttribute("Max", 1000);
            pls->SetEditor("SpinCtrl");
        }
    }
}

bool ModelPropertyAdapter::HandleLayerSizePropertyChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    if ("Layers" == event.GetPropertyName()) {
        _model.SetLayerSizeCount(event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::HandleLayerSizePropertyChange::Layers");
        _model.IncrementChangeCount();
        _model.OnLayerSizesChange(true);
        return true;
    } else if (event.GetPropertyName().StartsWith("Layers.Layer")) {
        int layer = wxAtoi(event.GetPropertyName().AfterLast('r'));
        _model.SetLayerSize(layer, event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "Model::HandleLayerSizePropertyChange::Layer");
        _model.IncrementChangeCount();
        _model.OnLayerSizesChange(false);
        return true;
    }
    return false;
}

void ModelPropertyAdapter::DisableUnusedProperties(wxPropertyGridInterface* grid) {
}


int ModelPropertyAdapter::OnPropertyGridChange(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    

    auto caps = _model.GetControllerCaps();

    xLightsApp::GetFrame()->AddTraceMessage("Model::OnPropertyGridChange : " + event.GetPropertyName() + " : " + (event.GetValue().GetType() == "string" ? event.GetValue().GetString() : "N/A") + " : " + (event.GetValue().GetType() == "long" ? std::to_string(event.GetValue().GetLong()) : "N/A"));

    if (HandleLayerSizePropertyChange(grid, event)) {
        return 0;
    }

    if (event.GetPropertyName() == "ModelPixelSize") {
        _model.SetPixelSize(event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "Model::OnPropertyGridChange::ModelPixelSize");
        _model.IncrementChangeCount();
        return 0;
    } else if (event.GetPropertyName() == "ModelPixelStyle") {
        _model.SetPixelStyle((Model::PIXEL_STYLE)event.GetValue().GetLong());
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "Model::OnPropertyGridChange::ModelPixelStyle");
        return 0;
    } else if (event.GetPropertyName() == "ModelPixelTransparency") {
        _model.SetTransparency(event.GetValue().GetLong());
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "Model::OnPropertyGridChange::ModelPixelTransparency");
        return 0;
    } else if (event.GetPropertyName() == "ModelPixelBlackTransparency") {
        _model.SetBlackTransparency(event.GetValue().GetLong());
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_VISUAL_CHANGE, "Model::OnPropertyGridChange::ModelPixelBlackTransparency");
        return 0;
    } else if (event.GetPropertyName() == "LowDefinition") {
        _model.SetLowDefFactor(event.GetValue().GetLong());
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE, "Model::OnPropertyGridChange::LowDefinition");
        return 0;
    } else if (event.GetPropertyName() == "ModelTagColour") {
        wxColour wxc;
        wxc << event.GetProperty()->GetValue();
        xlColor xc = wxColourToXlColor(wxc);
        _model.SetModelTagColour(xc);
        // Rewrite with a fresh non-lossy wxColour so the grid's text display
        // shows normalized RGB instead of NSCalibratedRGBColorSpace drift.
        event.GetProperty()->SetValue(WXVARIANT(xlColorToWxColour(xc)));
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Model::OnPropertyGridChange::ModelTagColour");
        return 0;
    } else if (event.GetPropertyName() == "ModelStrandNodeNames") {
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODEL_FROM_XML, "Model::OnPropertyGridChange::ModelStrandNames");
        return 0;
    } else if (event.GetPropertyName() == "ModelDimmingCurves") {
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODEL_FROM_XML, "Model::OnPropertyGridChange::ModelDimmingCurves");
        return 0;
    } else if (event.GetPropertyName() == "ModelChain") {
        std::string modelChain = event.GetValue().GetString();
        if (modelChain == "Beginning") {
            modelChain = "";
        }
        _model.SetModelChain(modelChain);
        if (modelChain != "") {
            _model.SetHasIndividualStartChannels(false);
            AdjustStringProperties(grid, _model.GetNumStrings());
            if (grid->GetPropertyByName("ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelStartChannel")->SetValue(_model.ModelStartChannel);
                grid->GetPropertyByName("ModelStartChannel")->Enable(false);
            } else if (grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->Enable(false);
                grid->GetPropertyByName("ModelIndividualStartChannels")->Enable(false);
                grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->SetValue(_model.ModelStartChannel);
            }
        } else {
            _model.SetStartChannel("1");
            if (grid->GetPropertyByName("ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelStartChannel")->Enable();
            } else if (grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->Enable();
                grid->GetPropertyByName("ModelIndividualStartChannels")->Enable();
            }
        }
        UpdateControllerProperties(grid);
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                    OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                    OutputModelManager::WORK_RESEND_CONTROLLER_CONFIG, "Model::OnPropertyGridChange::ModelChain");
        return 0;
    } else if (event.GetPropertyName() == "ShadowModelFor") {
        int idx = event.GetValue().GetInteger();
        if (idx >= 0 && idx < (int)OTHERMODELLIST.size()) {
            const std::string newVal = OTHERMODELLIST[idx].ToStdString();
            if (_model.GetShadowModelFor() != newVal) {
                _model.SetShadowModelFor(newVal);
            }
        }
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::OnPropertyGridChange::ShadowModelFor");
        return 0;
    } else if (event.GetPropertyName() == "MotionParent") {
        int idx = event.GetValue().GetInteger();
        if (idx >= 0 && idx < (int)MOTIONPARENTLIST.size()) {
            const std::string newVal = MOTIONPARENTLIST[idx].ToStdString();
            if (_model.GetMotionParent() != newVal) {
                std::string part;
                if (Model* parent = _model.GetModelManager().GetModel(newVal); parent != nullptr) {
                    auto parts = parent->GetMotionParts();
                    if (!parts.empty()) {
                        part = parts.front();
                    }
                }
                _model.SetMotionParent(newVal, part);
                _model.IncrementChangeCount();
            }
        }
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                    OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "Model::OnPropertyGridChange::MotionParent");
        return 0;
    } else if (event.GetPropertyName() == "MotionParentPart") {
        int idx = event.GetValue().GetInteger();
        if (idx >= 0 && idx < (int)MOTIONPARTLIST.size()) {
            _model.SetMotionParent(_model.GetMotionParent(), MOTIONPARTLIST[idx].ToStdString());
            _model.IncrementChangeCount();
        }
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Model::OnPropertyGridChange::MotionParentPart");
        return 0;
    } else if (event.GetPropertyName() == "Controller") {
        if (_model.GetControllerName() != CONTROLLERS[event.GetValue().GetInteger()]) {
            _model.SetControllerName(CONTROLLERS[event.GetValue().GetInteger()]);
            if (_model.GetControllerPort() != 0 && _model.IsPixelProtocol()) {
                _model.SetModelChain(">" + _model.GetModelManager().GetLastModelOnPort(CONTROLLERS[event.GetValue().GetInteger()], _model.GetControllerPort(), _model.GetName(), _model.GetControllerProtocol()));
            } else {
                _model.SetModelChain("");
            }
        }
        if (_model.GetControllerName() == "") {
            _model.SetModelChain("");
            if (grid->GetPropertyByName("ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelStartChannel")->Enable();
            } else if (grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->Enable();
                grid->GetPropertyByName("ModelIndividualStartChannels")->Enable();
            }
        } else {
            _model.SetHasIndividualStartChannels(false);
            AdjustStringProperties(grid, _model.GetNumStrings());
            if (grid->GetPropertyByName("ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelStartChannel")->SetValue(_model.ModelStartChannel);
                grid->GetPropertyByName("ModelStartChannel")->Enable(false);
            } else if (grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->Enable(false);
                grid->GetPropertyByName("ModelIndividualStartChannels")->Enable(false);
                grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->SetValue(_model.ModelStartChannel);
            }
        }
        if (grid->GetPropertyByName("ModelChain") != nullptr) {
            grid->GetPropertyByName("ModelChain")->Enable(_model.GetControllerName() != "" && _model._controller != 0);
        }
        UpdateControllerProperties(grid);
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::OnPropertyGridChange::Controller");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPort") {
        bool protocolChanged = false;
        if (_model.GetControllerPort() != event.GetValue().GetLong()) {
            _model.SetControllerPort(event.GetValue().GetLong());

            if (_model.GetControllerPort(1) > 0 && _model.GetControllerProtocol() == "") {
                if (caps == nullptr) {
                    _model.SetControllerProtocol(GetAllPixelTypes()[1]);
                } else {
                    if (caps->GetPixelProtocols().size() > 0) {
                        _model.SetControllerProtocol(caps->GetPixelProtocols().front());
                    } else if (caps->GetSerialProtocols().size() > 0) {
                        _model.SetControllerProtocol(caps->GetSerialProtocols().front());
                    } else if (caps->SupportsVirtualMatrix()) {
                        _model.SetControllerProtocol("Virtual Matrix");
                    } else if (caps->SupportsLEDPanelMatrix()) {
                        _model.SetControllerProtocol("LED Panel Matrix");
                    } else if (caps->SupportsPWM()) {
                        _model.SetControllerProtocol("PWM");
                    }
                }
                protocolChanged = true;
            }

            if (_model.GetControllerName() != "" && _model._controller != 0) {
                if (grid->GetPropertyByName("ModelStartChannel") != nullptr) {
                    grid->GetPropertyByName("ModelStartChannel")->SetValue(_model.ModelStartChannel);
                } else if (grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel") != nullptr) {
                    grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->SetValue(_model.ModelStartChannel);
                }
                if (_model.IsPixelProtocol()) {
                    _model.SetModelChain(">" + _model.GetModelManager().GetLastModelOnPort(_model.GetControllerName(), event.GetValue().GetLong(), _model.GetName(), _model.GetControllerProtocol()));
                } else {
                    _model.SetModelChain("Beginning");
                }
            }
        }

        if (grid->GetPropertyByName("ModelChain") != nullptr) {
            grid->GetPropertyByName("ModelChain")->Enable(_model.GetControllerName() != "" && _model.GetControllerProtocol() != "" && _model.GetControllerPort() != 0 && _model._controller != 0);
        }

        UpdateControllerProperties(grid);
        if (protocolChanged) {
            _model.AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::OnPropertyGridChange::ModelControllerConnectionPort");
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::OnPropertyGridChange::ModelControllerConnectionPort");
        return 0;
    } else if (event.GetPropertyName() == "Active") {
        _model.SetActive(event.GetValue().GetBool());
        _model.IncrementChangeCount();
        return 0;
    } else if (event.GetPropertyName() == "UseSmartRemote") {
        auto usr = event.GetValue().GetBool();
        if (!usr) {
            _model.ClearControllerProperty(CtrlProps::USE_SMART_REMOTE);
            _model.SetSmartRemote(0);
        } else {
            _model.SetControllerProperty(CtrlProps::USE_SMART_REMOTE);
            _model.SetSmartRemote(1);
        }
        return 0;
    } else if (event.GetPropertyName() == "SmartRemote") {
        int sr = wxAtoi(event.GetValue().GetString());
        _model.SetSmartRemote(sr + 1);
        return 0;
    } else if (event.GetPropertyName() == "CascadeOnPort") {
        _model.SetSRCascadeOnPort(event.GetValue().GetBool());
        return 0;
    } else if (event.GetPropertyName() == "MaxCascadeRemotes") {
        _model.SetSRMaxCascade(event.GetValue().GetLong());
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionSpeed") {
        int sel = -1;
        std::vector<std::string> cs;
        _model.GetSerialProtocolSpeeds(_model.GetControllerProtocol(), cs, sel);
        // The Speed choices were built for whatever protocol was current when the
        // page was created, but a protocol change only rebuilds the grid on the
        // next deferred WORK_RELOAD_PROPERTYGRID. A selection made in between can
        // index past the shorter list the new protocol offers (dmx has one speed,
        // renard four, the default six).
        long speedIdx = event.GetValue().GetLong();
        if (speedIdx < 0 || speedIdx >= (long)cs.size()) {
            spdlog::critical("Speed being set is not in the protocol speeds which has {} speeds.", (int)cs.size());
            return 0;
        }
        _model.SetControllerSerialProtocolSpeed((int)std::strtol(cs[speedIdx].c_str(), nullptr, 10));
        return 0;
    } else if (event.GetPropertyName() == "SmartRemoteType") {
        std::string newType = _model.GetSmartRemoteTypeName(wxAtoi(event.GetValue().GetString()));
        _model.SetSmartRemoteType(newType);
        if (caps != nullptr && caps->AllSmartRemoteTypesPerPortMustBeSame()) {
            int port = _model.GetControllerPort();
            if (port > 0) {
                int block = (port - 1) / 4;
                for (const auto& it : _model.GetModelManager()) {
                    Model* other = it.second;
                    if (other == &_model || other->GetControllerName() != _model.GetControllerName()) {
                        continue;
                    }
                    int otherPort = other->GetControllerPort();
                    if (otherPort <= 0 || (otherPort - 1) / 4 != block || other->GetSmartRemote() == 0) {
                        continue;
                    }
                    other->SetSmartRemoteType(newType);
                }
            }
        }
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionProtocol") {
        std::vector<std::string> cp;
        int idx;
        _model.GetControllerProtocols(cp, idx);
        std::string oldProtocol = _model.GetControllerProtocol();

        if (event.GetValue().GetLong() >= (long)cp.size()) {
            spdlog::critical("Protocol being set is not in the controller protocols which has {} protocols.", (int)cp.size());
            return 0;
        }

        _model.SetControllerProtocol(cp[event.GetValue().GetLong()]);

        if (_model.GetControllerName() != "" && _model._controller != 0) {
            if (grid->GetPropertyByName("ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelStartChannel")->SetValue(_model.ModelStartChannel);
            } else if (grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel") != nullptr) {
                grid->GetPropertyByName("ModelIndividualStartChannels.ModelStartChannel")->SetValue(_model.ModelStartChannel);
            }
        }
        if (grid->GetPropertyByName("ModelChain") != nullptr) {
            grid->GetPropertyByName("ModelChain")->Enable(_model.GetControllerName() != "" && _model.GetControllerProtocol() != "" && _model.GetControllerPort() != 0 && _model._controller != 0);
        }

        UpdateControllerProperties(grid);
        std::string newProtocol = _model.GetControllerProtocol();

        if (!IsPixelProtocol(newProtocol)) {
            if (_model.GetControllerDMXChannel() <= 0) {
                _model.SetControllerDMXChannel(1);
            }
        }
        if (
            (IsSerialProtocol(newProtocol) && IsPixelProtocol(oldProtocol)) ||
            (IsSerialProtocol(oldProtocol) && IsPixelProtocol(newProtocol)) ||
            (IsLOREnhancedProtocol(oldProtocol) != IsLOREnhancedProtocol(newProtocol)) ||
            (oldProtocol == "" && newProtocol != "") ||
            (newProtocol == "" && oldProtocol != "")) {
            _model.AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::OnPropertyGridChange::ModelControllerConnectionProtocol");
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionProtocol");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionDMXChannel") {
        _model.SetControllerDMXChannel((int)event.GetValue().GetLong());
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionLORUnitId") {
        _model.SetControllerDMXChannel(LOREnhancedChannel((int)event.GetValue().GetLong(), LOREnhancedPixelFromChannel(_model.GetControllerDMXChannel())));
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionLORUnitId");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionLOR340") {
        _model.SetControllerLORPortPixels(event.GetValue().GetBool() ? 340 : 170);
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionLOR340");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionLORStartPixel") {
        _model.SetControllerDMXChannel(LOREnhancedChannel(LOREnhancedUnitFromChannel(_model.GetControllerDMXChannel()), (int)event.GetValue().GetLong()));
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionLORStartPixel");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetBrightness") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::BRIGHTNESS_ACTIVE);
            prop->SetValueFromInt(_model.GetControllerBrightness());
            grid->Expand(event.GetProperty());
        } else {
            _model.ClearControllerProperty(CtrlProps::BRIGHTNESS_ACTIVE);
            grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetBrightness");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetBrightness.ModelControllerConnectionPixelBrightness") {
        _model.SetControllerBrightness((int)event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelBrightness");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetGamma") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::GAMMA_ACTIVE);
            prop->SetValue(_model.GetControllerGamma());
            grid->Expand(event.GetProperty());
        } else {
           _model.ClearControllerProperty(CtrlProps::GAMMA_ACTIVE);
           grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetGamma");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetGamma.ModelControllerConnectionPixelGamma") {
        _model.SetControllerGamma((float)event.GetValue().GetDouble());
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelGamma");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetDirection") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::REVERSE_ACTIVE);
            prop->SetValueFromInt(_model.GetControllerReverse());
            grid->Expand(event.GetProperty());
        } else {
            _model.ClearControllerProperty(CtrlProps::REVERSE_ACTIVE);
            grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetDirection");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetDirection.ModelControllerConnectionPixelDirection") {
        _model.SetControllerReverse((int)event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelDirection");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetColorOrder") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::COLOR_ORDER_ACTIVE);
            prop->SetValueFromString(_model.GetControllerColorOrder());
            grid->Expand(event.GetProperty());
        } else {
            _model.ClearControllerProperty(CtrlProps::COLOR_ORDER_ACTIVE);
            grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetColorOrder");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetColorOrder.ModelControllerConnectionPixelColorOrder") {
        _model.SetControllerColorOrder(Model::CONTROLLER_COLORORDER[event.GetValue().GetLong()]);
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelColorOrder");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetNullNodes") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::START_NULLS_ACTIVE);
            prop->SetValueFromInt(_model.GetControllerStartNulls());
            grid->Expand(event.GetProperty());
        } else {
            _model.ClearControllerProperty(CtrlProps::START_NULLS_ACTIVE);
            grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetNullNodes");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetEndNullNodes") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::END_NULLS_ACTIVE);
            prop->SetValueFromInt(_model.GetControllerEndNulls());
            grid->Expand(event.GetProperty());
        } else {
            _model.ClearControllerProperty(CtrlProps::END_NULLS_ACTIVE);
            grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetEndNullNodes");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetNullNodes.ModelControllerConnectionPixelNullNodes") {
        _model.SetControllerStartNulls((int)event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelNullNodes");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetEndNullNodes.ModelControllerConnectionPixelEndNullNodes") {
        _model.SetControllerEndNulls((int)event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelEndNullNodes");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetGroupCount") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::GROUP_COUNT_ACTIVE);
            prop->SetValueFromInt(_model.GetControllerGroupCount());
            grid->Expand(event.GetProperty());
        } else {
            _model.ClearControllerProperty(CtrlProps::GROUP_COUNT_ACTIVE);
            grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetGroupCount");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetGroupCount.ModelControllerConnectionPixelGroupCount") {
        _model.SetControllerGroupCount((int)event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelGroupCount");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetZigZag") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::ZIG_ZAG_ACTIVE);
            prop->SetValueFromInt(_model.GetControllerZigZag());
            grid->Expand(event.GetProperty());
        } else {
            _model.ClearControllerProperty(CtrlProps::ZIG_ZAG_ACTIVE);
            grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetZigZag");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetZigZag.ModelControllerConnectionPixelZigZag") {
        _model.SetControllerZigZag((int)event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelZigZag");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetTs") {
        wxPGProperty* prop = grid->GetFirstChild(event.GetProperty());
        grid->EnableProperty(prop, event.GetValue().GetBool());
        if (event.GetValue().GetBool()) {
            _model.SetControllerProperty(CtrlProps::TS_ACTIVE);
            prop->SetValueFromInt(_model.GetSmartTs());
            grid->Expand(event.GetProperty());
        } else {
            _model.ClearControllerProperty(CtrlProps::TS_ACTIVE);
            grid->Collapse(event.GetProperty());
        }
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelSetTs");
        return 0;
    } else if (event.GetPropertyName() == "ModelControllerConnectionPixelSetTs.ModelControllerConnectionPixelTs") {
        _model.SetSmartRemoteTs((int)event.GetValue().GetLong());
        _model.AddASAPWork(OutputModelManager::WORK_CONTROLLER_CONFIG_CHANGE, "Model::OnPropertyGridChange::ModelControllerConnectionPixelTs");
        return 0;
    } else if (event.GetPropertyName() == "SubModels") {
        for (auto& it : _model.GetSubModels()) {
            it->IncrementChangeCount();
        }
        _model.IncrementChangeCount();
        // SubModelsDialogAdapter asks for more when the names or the order changed.
        _model.AddASAPWork(OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER |
                    OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "Model::OnPropertyGridChange::SubModels");
        if (auto* pp = grid->GetPropertyByName("SubModels")) {
            pp->SetLabel(FormatSubModelsLabel(_model));
            grid->RefreshProperty(pp);
        }
        return GRIDCHANGE_SUPPRESS_HOLDSIZE; // the window has saved everything, no need to set the model up again
    } else if (event.GetPropertyName() == "Description") {
        _model.description = event.GetValue().GetString();
        _model.SetDescription(_model.description);
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Model::OnPropertyGridChange::Description");
        return 0;
    } else if (event.GetPropertyName() == "ModelFaces") {
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Model::OnPropertyGridChange::ModelFaces");
        if (auto* pp = grid->GetPropertyByName("ModelFaces")) {
            pp->SetLabel(FormatFacesLabel(_model));
            grid->RefreshProperty(pp);
        }
        return GRIDCHANGE_SUPPRESS_HOLDSIZE;
    } else if (event.GetPropertyName() == "ModelStates") {
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Model::OnPropertyGridChange::ModelStates");
        if (auto* pp = grid->GetPropertyByName("ModelStates")) {
            pp->SetLabel(FormatStatesLabel(_model));
            grid->RefreshProperty(pp);
        }
        return GRIDCHANGE_SUPPRESS_HOLDSIZE;
    } else if (event.GetPropertyName() == "Aliases") {
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Model::OnPropertyGridChange::Aliases");
        if (auto* pp = grid->GetPropertyByName("Aliases")) {
            pp->SetLabel(FormatAliasesLabel(_model));
            grid->RefreshProperty(pp);
        }
        return 0;
    } else if (event.GetPropertyName().StartsWith("SuperStringColours")) {
        _model.IncrementChangeCount();
        _model.SetSuperStringColours(event.GetValue().GetLong());
        return 0;
    } else if (event.GetPropertyName().StartsWith("SuperStringColour")) {
        int index = wxAtoi(event.GetPropertyName().substr(17));
        wxColor wc;
        wc << event.GetValue();
        xlColor xc = wxColourToXlColor(wc);
        _model.IncrementChangeCount();
        _model.SetSuperStringColour(index, xc);
        event.GetProperty()->SetValue(WXVARIANT(xlColorToWxColour(xc)));
        return 0;
    } else if (event.GetPropertyName() == "ModelStringColor" || event.GetPropertyName() == "ModelStringType" || event.GetPropertyName() == "ModelRGBWHandling") {
        int i = GetChoiceIndex(grid, event, "ModelStringType", NODE_TYPES);
        if (i < 0) {
            return 0;
        }
        if (NODE_TYPES[i] == "Single Color" || NODE_TYPES[i] == "Single Color Intensity" || NODE_TYPES[i] == "Node Single Color") {
            wxPGProperty* p = grid->GetPropertyByName("ModelStringColor");
            xlColor c;
            wxString tp = GetColorString(p, c);
            if (NODE_TYPES[i] == "Single Color Intensity") {
                tp = "Single Color Intensity";
            } else if (NODE_TYPES[i] == "Node Single Color" && p != nullptr) {
                tp = "Node Single Color";
                wxColor cc;
                cc << p->GetValue();
                c = wxColourToXlColor(cc);
                p->SetValue(WXVARIANT(xlColorToWxColour(c)));
            }
            if (p != nullptr)
                p->Enable();
            if (tp == "Single Color Custom" || tp == "Single Color Intensity" || tp == "Node Single Color") {
                xlColor xc = c;
                _model.SetCustomColor(xc);
            }
            _model.SetStringType(tp);
        } else {
            _model.SetStringType(NODE_TYPES[i]);
            _model.AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::OnPropertyGridChange::ModelStringType");
        }
        if (_model.GetNodeChannelCount(_model.GetStringType()) > 3) {
            int rgbw = GetChoiceIndex(grid, event, "ModelRGBWHandling", RGBW_HANDLING);
            if (rgbw >= 0) {
                _model.SetRGBWHandling(RGBW_HANDLING[rgbw]);
            }
        }
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_FROM_XML |
                    OutputModelManager::WORK_RGBEFFECTS_CHANGE, "Model::OnPropertyGridChange::ModelStringType");
        if (event.GetPropertyName() == "ModelStringType") {
            _model.AddASAPWork(OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                        OutputModelManager::WORK_RELOAD_MODELLIST |
                        OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                        OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS |
                        OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Model::OnPropertyGridChange::ModelStringType");

            // Warn if a non-RGB color order is set via String Type when the controller
            // supports hardware colour order — the controller property is preferred.
            std::string nodeType = NODE_TYPES[i].ToStdString();
            static const std::string nodesSuffix = " Nodes";
            if (EndsWith(nodeType, nodesSuffix)) {
                std::string colorOrder = nodeType.substr(0, nodeType.size() - nodesSuffix.size());
                if (colorOrder != "RGB") {
                    auto it = std::find(Model::CONTROLLER_COLORORDER.begin(), Model::CONTROLLER_COLORORDER.end(), colorOrder);
                    if (it != Model::CONTROLLER_COLORORDER.end()) {
                        auto caps = _model.GetControllerCaps();
                        if (caps != nullptr && caps->SupportsPixelPortColourOrder()) {
                            wxMessageBox(
                                "Your controller supports setting color order as a controller property.\n\n"
                                "Consider using the 'Set Color Order' setting in the Controller Connections section\n"
                                "instead of changing the String Type. This keeps your sequence data in standard\n"
                                "RGB format and lets the controller hardware handle the reordering.",
                                "Consider Using Controller Color Order",
                                wxICON_INFORMATION | wxOK
                            );
                        }
                    }
                }
            }
        }
        return 0;
    } else if (event.GetPropertyName() == "ModelStartChannel" || event.GetPropertyName() == "ModelIndividualStartChannels.ModelStartChannel") {
        wxString val = event.GetValue().GetString();

        if ((val.StartsWith("@") || val.StartsWith("#") || val.StartsWith(">") || val.StartsWith("!")) && !val.Contains(":")) {
            val = val + ":1";
            event.GetProperty()->SetValue(val);
        }

        _model.SetStartChannelAndString1(val.ToStdString());
        _model.SetControllerName("");
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                    OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Model::OnPropertyGridChange::ModelStartChannel");
        return 0;
    } else if (event.GetPropertyName() == "ModelIndividualStartChannels") {
        int c = _model.GetNumStrings();
        _model.SetHasIndividualStartChannels(event.GetValue().GetBool());
        if (_model.HasIndividualStartChannels()) {
            _model.ResizeIndivStartChannels(c);
            for (int x = 0; x < c; ++x) {
                _model.SetIndividualStartChannel(x, _model.ComputeStringStartChannel(x));
            }
        } else {
            _model.ClearIndivStartChannels();
        }
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID |
                    OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                    OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Model::OnPropertyGridChange::ModelIndividualStartChannels");
        return 0;
    } else if (event.GetPropertyName().StartsWith("ModelIndividualStartChannels.")) {
        wxString str = event.GetPropertyName();
        str = str.SubString(str.Find(".") + 1, str.length());

        wxString val = event.GetValue().GetString();
        if ((val.StartsWith("@") || val.StartsWith("#") || val.StartsWith(">") || val.StartsWith("!")) && !val.Contains(":")) {
            val = val + ":1";
            event.GetProperty()->SetValue(val);
        }
        std::string text = str.ToStdString();
        int s = ExtractTrailingInt(text);
        if (s < 1) s = 1;
        if (s > _model.GetNumStrings()) s = _model.GetNumStrings();
        if (s >= 1 && (s - 1) < (int)_model.IndivStartChannelCount()) {
            _model.SetIndividualStartChannel(s-1, val.ToStdString());
        }
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_CALCULATE_START_CHANNELS |
                    OutputModelManager::WORK_MODELS_CHANGE_REQUIRING_RERENDER, "Model::OnPropertyGridChange::ModelIndividualStartChannels2");
        return 0;
    } else if (event.GetPropertyName() == "ModelLayoutGroup") {
        _model.SetLayoutGroup(LAYOUT_GROUPS[event.GetValue().GetLong()]);
        _model.IncrementChangeCount();
        _model.AddASAPWork(OutputModelManager::WORK_RGBEFFECTS_CHANGE |
                    OutputModelManager::WORK_RELOAD_ALLMODELS |
                    OutputModelManager::WORK_RELOAD_MODELLIST |
                    OutputModelManager::WORK_REDRAW_LAYOUTPREVIEW, "Model::OnPropertyGridChange::ModelLayoutGroup");
        return 0;
    }

    int i = ScreenLocationPropertyHelper::OnPropertyGridChange(_model.GetModelScreenLocation(), grid, event);
    _model.IncrementChangeCount();
    _model.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_FROM_XML, "Model::OnPropertyGridChange::ModelLayoutGroup");

    return i;
}

void ModelPropertyAdapter::OnPropertyGridChanging(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
}

int ModelPropertyAdapter::OnPropertyGridSelection(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
    return 0;
}

void ModelPropertyAdapter::OnPropertyGridItemCollapsed(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
}

void ModelPropertyAdapter::OnPropertyGridItemExpanded(wxPropertyGridInterface* grid, wxPropertyGridEvent& event) {
}

void ModelPropertyAdapter::HandlePropertyGridRightClick(wxPropertyGridEvent& event, wxMenu& mnu) {
    wxString name = event.GetPropertyName();

    if (name.StartsWith("Layers.")) {
        _model.layerSizeMenu = wxAtoi(event.GetPropertyName().AfterLast('r'));
        if (_model.GetLayerSizeCount() != 1) {
            mnu.Append(Model::ID_LAYERSIZE_DELETE, "Delete");
        }
        mnu.Append(Model::ID_LAYERSIZE_INSERT, "Insert");
    }
}

void ModelPropertyAdapter::HandlePropertyGridContextMenu(wxCommandEvent& event) {
    if (event.GetId() == Model::ID_LAYERSIZE_DELETE) {
        _model.DeleteLayerSize(_model.layerSizeMenu);
        _model.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::HandlePropertyGridContextMenu::Delete");
        _model.IncrementChangeCount();
        _model.OnLayerSizesChange(true);
    } else if (event.GetId() == Model::ID_LAYERSIZE_INSERT) {
        _model.InsertLayerSizeBefore(_model.layerSizeMenu);
        _model.AddASAPWork(OutputModelManager::WORK_RELOAD_MODEL_CHANGE |
                    OutputModelManager::WORK_RELOAD_PROPERTYGRID, "Model::HandlePropertyGridContextMenu::Insert");
        _model.IncrementChangeCount();
        _model.OnLayerSizesChange(true);
    }
}
