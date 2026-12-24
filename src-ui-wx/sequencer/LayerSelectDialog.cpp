/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LayerSelectDialog.h"

#include <algorithm>

#include <wx/button.h>
#include <wx/intl.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>

#include "preferences/PreferencesLayout.h"

const long LayerSelectDialog::ID_MCU_SELECTALL = wxNewId();
const long LayerSelectDialog::ID_MCU_SELECTNONE = wxNewId();
const long LayerSelectDialog::ID_MCU_SELECTPOPULATED = wxNewId();

LayerSelectDialog::LayerSelectDialog(wxWindow* parent, int startLayer, int endLayer, bool blendLayer, const std::string& layersSelected, const std::vector<int>& layerWithEffect) :
    wxDialog(parent, wxID_ANY, _("Canvas Layers"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    _start(startLayer), _blending(blendLayer), _layerWithEffect(layerWithEffect)
{
    auto* page = new wxPanel(this);
    CheckListBox_Layers = new wxCheckListBox(page, wxID_ANY);
    for (int i = startLayer; i <= endLayer; i++) {
        CheckListBox_Layers->Append(wxString::Format("Layer %d", i));
    }
    if (_blending) {
        CheckListBox_Layers->Append("Model Blending");
    }
    const int rows = std::clamp((int)CheckListBox_Layers->GetCount() + 1, 5, 12);
    CheckListBox_Layers->SetMinSize(wxSize(FromDIP(260), rows * (GetCharHeight() + FromDIP(5))));

    auto* all = new wxButton(page, ID_MCU_SELECTALL, _("All"));
    auto* none = new wxButton(page, ID_MCU_SELECTNONE, _("None"));
    auto* withEffects = new wxButton(page, ID_MCU_SELECTPOPULATED, _("With Effects"));
    withEffects->SetToolTip(_("Only the layers that have an effect at the same time as this one"));
    auto* select = new wxBoxSizer(wxHORIZONTAL);
    select->Add(all, 0, wxRIGHT, FromDIP(5));
    select->Add(none, 0, wxRIGHT, FromDIP(5));
    select->Add(withEffects);

    _instruction = new wxStaticText(page, wxID_ANY, _("Tick the layers this effect draws on top of."));

    PreferencesLayout layout(page);
    layout.AddWide(_instruction);
    layout.AddWide(CheckListBox_Layers, true);
    layout.AddWide(select);
    layout.Finish();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(page, 1, wxEXPAND);
    sizer->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, FromDIP(12));
    SetSizerAndFit(sizer);

    CheckListBox_Layers->Bind(wxEVT_CHECKLISTBOX, [this](wxCommandEvent&) { ValidateWindow(); });
    CheckListBox_Layers->Bind(wxEVT_CONTEXT_MENU, &LayerSelectDialog::OnListRClick, this);
    for (auto* button : { all, none, withEffects }) {
        button->Bind(wxEVT_BUTTON, &LayerSelectDialog::OnPopup, this);
    }

    bool anyEffects = false;
    for (size_t i = 0; i < CheckListBox_Layers->GetCount(); i++) {
        anyEffects = anyEffects || HasEffects(i);
    }
    withEffects->Enable(anyEffects);

    if (layersSelected == "") {
        SelectAllLayers(false);
    } else {
        wxArrayString layers = wxSplit(layersSelected, '|');
        for (const auto& it : layers) {
            int l = 99999;
            if (it == "Blend" && _blending) {
                l = CheckListBox_Layers->GetCount() - 1;
            } else {
                l = wxAtoi(it);
            }
            if (l < (int)CheckListBox_Layers->GetCount()) {
                CheckListBox_Layers->Check(l);
            }
        }
    }

    ValidateWindow();
    CheckListBox_Layers->SetFocus();
}

std::string LayerSelectDialog::GetSelectedLayers() const
{
    std::string res;
    wxArrayInt items;
    CheckListBox_Layers->GetCheckedItems(items);
    for (auto it = items.begin(); it != items.end(); ++it) {
        if (res != "")
            res += "|";
        std::string s = std::to_string(*it);
        if (_blending && (*it == (int)CheckListBox_Layers->GetCount() - 1)) {
            s = "Blend";
        }
        res += s;
    }

    return res;
}

void LayerSelectDialog::SelectAllLayers(bool incBlendingLayer)
{
    for (size_t i = 0; i < CheckListBox_Layers->GetCount(); i++) {
        if (_blending && (i == CheckListBox_Layers->GetCount() - 1)) {
            if (incBlendingLayer) {
                CheckListBox_Layers->Check(i);
            }
        } else {
            CheckListBox_Layers->Check(i);
        }
    }
}

void LayerSelectDialog::ValidateWindow()
{
    wxArrayInt items;
    CheckListBox_Layers->GetCheckedItems(items);
    FindWindow(wxID_OK)->Enable(items.Count() != 0);
    _instruction->SetLabel(items.IsEmpty() ? _("Tick at least one layer to draw on top of.") : _("Tick the layers this effect draws on top of."));
}

void LayerSelectDialog::OnListRClick(wxContextMenuEvent& event)
{
    wxMenu mnu;
    mnu.Append(ID_MCU_SELECTALL, "Select All");
    mnu.Append(ID_MCU_SELECTNONE, "Deselect All");
    mnu.Append(ID_MCU_SELECTPOPULATED, "Select Layers With Effects");

    mnu.Bind(wxEVT_MENU, &LayerSelectDialog::OnPopup, this);
    PopupMenu(&mnu);
}

void LayerSelectDialog::OnPopup(wxCommandEvent& event)
{
    if (event.GetId() == ID_MCU_SELECTALL) {
        SelectAllLayers(true);
    } else if (event.GetId() == ID_MCU_SELECTNONE) {
        DeselectAllLayers();
    } else if (event.GetId() == ID_MCU_SELECTPOPULATED) {
        SelectLayersWithEffects();
    }
    ValidateWindow();
}

void LayerSelectDialog::DeselectAllLayers()
{
    for (size_t i = 0; i < CheckListBox_Layers->GetCount(); i++) {
        CheckListBox_Layers->Check(i, false);
    }
}

bool LayerSelectDialog::HasEffects(size_t item) const
{
    if (_blending && item == CheckListBox_Layers->GetCount() - 1) {
        return false;
    }
    const int layer = _start + (int)item - 1; // zero based index
    return std::find(_layerWithEffect.begin(), _layerWithEffect.end(), layer) != _layerWithEffect.end();
}

void LayerSelectDialog::SelectLayersWithEffects()
{
    for (size_t i = 0; i < CheckListBox_Layers->GetCount(); i++) {
        CheckListBox_Layers->Check(i, HasEffects(i));
    }
}
