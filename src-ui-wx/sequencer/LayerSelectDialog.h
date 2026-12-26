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

#include <string>
#include <vector>

#include <wx/checklst.h>
#include <wx/dialog.h>
#include <wx/stattext.h>

class LayerSelectDialog : public wxDialog
{
public:
    LayerSelectDialog(wxWindow* parent, int startLayer, int endLayer, bool blendLayer, const std::string& layersSelected, const std::vector<int>& layerWithEffect);

    std::string GetSelectedLayers() const;
    void SelectAllLayers(bool incBlendingLayer = false);

    wxCheckListBox* CheckListBox_Layers;

private:
    static const long ID_MCU_SELECTALL;
    static const long ID_MCU_SELECTNONE;
    static const long ID_MCU_SELECTPOPULATED;

    void ValidateWindow();
    void OnListRClick(wxContextMenuEvent& event);
    void OnPopup(wxCommandEvent& event);
    void DeselectAllLayers();
    bool HasEffects(size_t item) const;
    void SelectLayersWithEffects();

    wxStaticText* _instruction;
    int _start;
    bool _blending;
    std::vector<int> _layerWithEffect;
};
