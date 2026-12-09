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
#include <memory>
#include <string>
#include <vector>

#include <pugixml.hpp>

#include "import_export/DmxMovingHeadConverter.h"

class wxButton;
class wxGrid;
class wxStaticText;
class wxTextCtrl;

class xLightsFrame;
class Model;
class Effect;
class SequenceElements;
class DmxMovingHeadComm;

// Standalone Tools-menu dialog: pick a donor vendor sequence (.xsq/.xsqz/.zip,
// or a loose .xsq next to its xlights_rgbeffects.xml), find its "old style"
// DMXEffect placements on moving-head models - either a single DMXEffect
// directly on the head model, or (vendor-conversion-tool shows) a DMXEffect
// per physical head spread across small per-ability "control" models that
// alias into the head's own channel block (see
// DmxMovingHeadConverter::ParseChannelAlias) - map each donor model to one of
// the user's own moving-head models, and convert into equivalent "new style"
// MovingHeadEffect(s) - decoded using the DONOR model's own
// pan/tilt/color/shutter channel layout (only the donor's own rgbeffects
// file records how its model was wired).
class ImportConvertDmxMovingHeadDialog : public wxDialog
{
public:
    ImportConvertDmxMovingHeadDialog(wxWindow* parent, xLightsFrame* xlights);
    virtual ~ImportConvertDmxMovingHeadDialog();

private:
    // One donor time window already decoded into a Moving Head settings string
    // (or a warning explaining why not) - built eagerly in LoadDonor(), from
    // either a single donor DMXEffect or a merged proxy-channel-track window.
    struct DonorOccurrence
    {
        long startMS = 0;
        long endMS = 0;
        DmxMhConversionResult result;
    };

    struct DonorModelInfo
    {
        std::string name;
        std::unique_ptr<Model> model; // owns the deserialised donor Model
        std::vector<DonorOccurrence> occurrences;
    };

    xLightsFrame* _xlights;
    std::unique_ptr<SequenceElements> _donorSequence;
    std::vector<DonorModelInfo> _donorModels;
    std::vector<std::string> _destChoices; // live moving-head model names, "(skip)" first

    wxStaticText* _pathLabel = nullptr;
    wxGrid* _grid = nullptr;
    wxButton* _convertButton = nullptr;
    wxTextCtrl* _log = nullptr;

    void OnChooseFile(wxCommandEvent& event);
    void OnConvert(wxCommandEvent& event);

    void LoadDonor(const wxString& path);
    // Vendor-conversion-tool fallback: scans modelNodes for the "@Name:Channel"
    // wiring convention on small per-ability control models, and for every
    // referenced head not already covered by the plain single-model scan,
    // builds its merged-window DonorModelInfo.
    void FindProxyChannelDonorModels(const std::map<std::string, pugi::xml_node>& modelNodes);
    void PopulateGrid();
    void LogLine(const wxString& line);
};
