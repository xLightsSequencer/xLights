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

#include <vector>

#include <wx/dialog.h>

#include "import_export/MovingHeadImport.h"

class wxCheckBox;
class wxChoice;
class wxStaticText;

// Which of the other sequence's heads each of the user's heads follows.
class MovingHeadImportDialog : public wxDialog {
    const MovingHeadImport::ScanResult& _scan;
    std::vector<MovingHeadImport::Fill> _patterns; // as listed; "By hand" comes after them
    wxChoice* _pattern = nullptr;
    wxStaticText* _patternNote = nullptr;
    std::vector<wxChoice*> _heads;
    wxCheckBox* _oneRow = nullptr;
    wxStaticText* _oneRowNote = nullptr;
    wxCheckBox* _waits = nullptr;
    wxCheckBox* _report = nullptr;

    void ApplyPattern();
    void ShowMatchingPattern();
    void ShowNotes();
    void OnOk(wxCommandEvent& event);

public:
    MovingHeadImportDialog(wxWindow* parent, const MovingHeadImport::ScanResult& scan, const std::vector<int>& mapping,
                           const MovingHeadImport::Options& options);

    // For each of scan.heads, an index into scan.sourceHeads or -1 for none.
    [[nodiscard]] std::vector<int> GetMapping() const;
    [[nodiscard]] MovingHeadImport::Options GetOptions() const;
    // Whether the user wants the report after the import; remembered between imports.
    [[nodiscard]] static bool WantsReport();
};
