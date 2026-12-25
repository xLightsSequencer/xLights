/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/
 
#include <wx/button.h>
#include <wx/choice.h>
#include <wx/display.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/wfstream.h>
#include <wx/txtstrm.h>
#include <wx/msgdlg.h>

#include <algorithm>

#include "VsaImportDialog.h"
#include "render/SequenceElements.h"
#include "xLightsMain.h"
#include "models/Model.h"
#include "import_export/VSAFile.h"
#include "../support/FastComboEditor.h"
#include "../support/GridCellChoiceRenderer.h"
#include "../support/EzGrid.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"

static wxArrayString Convert(const std::vector<std::string> arr) {
    wxArrayString ret;
    for (auto it = arr.begin(); it != arr.end(); ++it) {
        ret.push_back(*it);
    }
    return ret;
}

VsaImportDialog::VsaImportDialog(wxWindow* parent) :
    wxDialog(parent, wxID_ANY, _("Import VSA Sequence"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    allowAddModels(false), _dirty(false), _file(nullptr), _num_tracks(0)
{
    const int gap = FromDIP(8);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(new wxStaticText(this, wxID_ANY, _("Choose the model, channel and layer for each VSA track.")), 0, wxALL, gap);

    auto* top = new wxBoxSizer(wxHORIZONTAL);
    top->Add(new wxStaticText(this, wxID_ANY, _("Model for all tracks")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    ChoiceSetModels = new wxChoice(this, wxID_ANY);
    ChoiceSetModels->SetMinSize(FromDIP(wxSize(220, -1)));
    top->Add(ChoiceSetModels, 0, wxALIGN_CENTER_VERTICAL);
    sizer->Add(top, 0, wxLEFT | wxRIGHT | wxBOTTOM, gap);

    ChannelMapGrid = new EzGrid(this, wxID_ANY);
    ChannelMapGrid->CreateGrid(0, 4);
    ChannelMapGrid->SetColLabelValue(0, _("Track"));
    ChannelMapGrid->SetColLabelValue(1, _("Model"));
    ChannelMapGrid->SetColLabelValue(2, _("Channel"));
    ChannelMapGrid->SetColLabelValue(3, _("Layer"));
    ChannelMapGrid->SetDefaultCellFont( ChannelMapGrid->GetFont() );
    ChannelMapGrid->SetDefaultCellTextColour( ChannelMapGrid->GetForegroundColour() );
    ChannelMapGrid->SetRowLabelSize(0);
    ChannelMapGrid->SetColSize(0, FromDIP(180));
    ChannelMapGrid->SetColSize(1, FromDIP(220));
    ChannelMapGrid->SetColSize(2, FromDIP(180));
    ChannelMapGrid->SetColSize(3, FromDIP(60));
    ChannelMapGrid->SetMinSize(FromDIP(wxSize(500, 160)));
    sizer->Add(ChannelMapGrid, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);

    auto* load = new wxButton(this, wxID_ANY, _("Load Mapping..."));
    auto* save = new wxButton(this, wxID_ANY, _("Save Mapping..."));
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(load, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    buttons->Add(save, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    buttons->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 1, wxALIGN_CENTER_VERTICAL);
    Button_Ok = static_cast<wxButton*>(FindWindow(wxID_OK));
    Button_Ok->SetLabel(_("Import"));
    sizer->Add(buttons, 0, wxEXPAND | wxALL, gap);
    SetSizerAndFit(sizer);
    wxSize s = FromDIP(wxSize(700, 560));
    s.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(s);
    CentreOnParent();

    ChannelMapGrid->Bind(wxEVT_GRID_CELL_CHANGED, &VsaImportDialog::OnChannelMapGridCellChange, this);
    ChoiceSetModels->Bind(wxEVT_CHOICE, &VsaImportDialog::OnChoiceSetModelsSelect, this);
    Button_Ok->Bind(wxEVT_BUTTON, &VsaImportDialog::OnButton_OkClick, this);
    FindWindow(wxID_CANCEL)->Bind(wxEVT_BUTTON, &VsaImportDialog::OnButton_CancelClick, this);
    load->Bind(wxEVT_BUTTON, &VsaImportDialog::LoadMapping, this);
    save->Bind(wxEVT_BUTTON, &VsaImportDialog::SaveMapping, this);
}

void VsaImportDialog::Init(VSAFile* file, bool allModels) {
    _file = file;
    const std::vector< VSAFile::vsaTrackRecord > &tracks = _file->GetTrackInfo();

    ChannelMapGrid->DisableDragRowSize();

    wxGridCellAttr *ca = new wxGridCellAttr();
    ca->SetKind(wxGridCellAttr::wxAttrKind::Col);
    ca->SetReadOnly();
    ChannelMapGrid->SetColAttr(0, ca);

    allowAddModels = allModels;

    modelNames.push_back("");
    if (allModels) {
        for (auto it = xlights->AllModels.begin(); it != xlights->AllModels.end(); ++it) {
            modelNames.push_back(it->first);
        }
    } else {
        for (size_t i=0;i<mSequenceElements->GetElementCount();i++) {
            if (mSequenceElements->GetElement(i)->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
                modelNames.push_back(mSequenceElements->GetElement(i)->GetName());
            }
        }
    }

    for (size_t x = 0; x <  modelNames.size(); x++) {
        ChoiceSetModels->Append(modelNames[x]);
    }

    // populate the grid data
    _num_tracks = 0;
    for( size_t i = 0; i < tracks.size(); ++i ) {
        if( tracks[i].enable ) {
            ChannelMapGrid->AppendRows(1);
            ChannelMapGrid->SetCellValue(_num_tracks, 0, tracks[i].name);
            ChannelMapGrid->SetCellValue(_num_tracks, 3, wxString::Format("%d", (int)_num_tracks));
            ChannelMapGrid->SetCellRenderer(_num_tracks, 1, new xlGridCellChoiceRenderer);
            ChannelMapGrid->SetCellEditor(_num_tracks, 1, new wxFastComboEditor(Convert(modelNames)));
            ChannelMapGrid->SetCellValue(_num_tracks, 1, modelNames[0]);
            ChannelMapGrid->SetCellRenderer(_num_tracks, 2, new xlGridCellChoiceRenderer);
            trackNames.push_back(tracks[i].name);
            trackIndex.push_back(i);
            selectedModels.push_back(modelNames[0]);
            selectedLayers.push_back(_num_tracks);
            selectedChannels.push_back("");
            UpdateChannels(_num_tracks);
            _num_tracks++;
        }
    }
}

extern wxString FindTab(wxString &line);  // defined in LMSImportChannelMappingDialog.cpp

void VsaImportDialog::LoadMapping(wxCommandEvent& event)
{
    if (_dirty)
    {
        if (wxMessageBox("Your mapping changes are not saved in a mapping file.\n\nLoad another mapping anyway?", "Load Mapping", wxYES_NO | wxCENTER, this) == wxNO)
        {
            return;
        }
    }

    wxFileDialog dlg(this, "Load Mapping", wxEmptyString, wxEmptyString, "Mapping Files (*.xmap)|*.xmap|All Files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK) {
        wxFileInputStream input(dlg.GetPath());
        wxTextInputStream text(input, "\t");
        int count = wxAtoi(text.ReadLine());
        if( (size_t)count != _num_tracks ) {
            if (wxMessageBox("The mapping file has a different number of tracks than the VSA file.\n\nLoad it anyway?", "Load Mapping", wxICON_WARNING | wxYES_NO, this) == wxNO) {
                return;
            }
        }
        ChannelMapGrid->BeginBatch();
        for( size_t i = 0; i < _num_tracks; ++i ) {
            selectedModels[i] = modelNames[0];
            selectedLayers[i] = i;
            selectedChannels[i] = "";
            UpdateChannels(i);
        }

        wxString line = text.ReadLine();
        while (line != "") {
            wxString track = FindTab(line);
            wxString model = FindTab(line);
            wxString channel = FindTab(line);
            wxString layer = FindTab(line);

            int row = -1;
            for( int x = 0; x < (int)trackNames.size(); ++x ) {
                if( trackNames[x] == track ) {
                    row = x;
                    break;
                }
            }
            if( row != -1 ) {
                if (std::find(modelNames.begin(), modelNames.end(), model) != modelNames.end())
                {
                    ChannelMapGrid->SetCellValue(row, 1, model);
                } else {
                    DisplayWarning("The model " + model + " was not found.", this);
                    ChannelMapGrid->SetCellValue(row, 1, "");
                }
                UpdateChannels(row, channel);
                ChannelMapGrid->SetCellValue(row, 3, layer);
                selectedModels[row] = ChannelMapGrid->GetCellValue(row, 1).ToStdString();
                selectedChannels[row] = ChannelMapGrid->GetCellValue(row, 2).ToStdString();
                selectedLayers[row] = wxAtoi(ChannelMapGrid->GetCellValue(row, 3));
            } else {
                DisplayWarning("The track " + track + " was not found.", this);
            }

            line = text.ReadLine();
        }
        ChannelMapGrid->EndBatch();
        _dirty = false;
    }
}

void VsaImportDialog::SaveMapping(wxCommandEvent& event)
{
    wxFileDialog dlg(this, "Save Mapping", wxEmptyString, "mapping", "Mapping Files (*.xmap)|*.xmap|All Files (*.*)|*.*", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() == wxID_OK) {
        wxFileOutputStream output(dlg.GetPath());
        wxTextOutputStream text(output);
        text.WriteString(wxString::Format("%d\n", (int)trackNames.size()));
        for (int x = 0; x < ChannelMapGrid->GetNumberRows(); x++) {
            text.WriteString(ChannelMapGrid->GetCellValue(x, 0)
                             + "\t" + ChannelMapGrid->GetCellValue(x, 1)
                             + "\t" + ChannelMapGrid->GetCellValue(x, 2)
                             + "\t" + ChannelMapGrid->GetCellValue(x, 3) + "\n");
        }
        _dirty = false;
    }
}

void VsaImportDialog::OnButton_OkClick(wxCommandEvent& event)
{
    if (_dirty)
    {
        if (wxMessageBox("Your mapping is not saved in a mapping file for future imports.\n\nImport anyway?", "Import", wxYES_NO | wxCENTER, this) == wxYES)
        {
            EndDialog(wxID_OK);
        }

    }
    else
    {
        EndDialog(wxID_OK);
    }
}

void VsaImportDialog::OnButton_CancelClick(wxCommandEvent& event)
{
    if (_dirty)
    {
        if (wxMessageBox("Your mapping is not saved in a mapping file for future imports.\n\nClose without importing?", "Cancel Import", wxYES_NO | wxCENTER, this) == wxYES)
        {
            EndDialog(wxID_CANCEL);
        }

    }
    else
    {
        EndDialog(wxID_CANCEL);
    }
}

void VsaImportDialog::OnChoiceSetModelsSelect(wxCommandEvent& event)
{
    const bool mapped = std::any_of(selectedModels.begin(), selectedModels.end(), [](const std::string& model) { return !model.empty(); });
    if (mapped && wxMessageBox("This replaces the models and channels you have chosen.\n\nContinue?", "Model for All Tracks", wxYES_NO | wxCENTER, this) == wxNO) {
        ChoiceSetModels->SetSelection(wxNOT_FOUND);
        return;
    }
    ChannelMapGrid->BeginBatch();
    wxString selection = event.GetString();
    for( size_t i = 0; i < (size_t)ChannelMapGrid->GetNumberRows(); ++i ) {
        ChannelMapGrid->SetCellValue(i, 1, selection);
        selectedModels[i] = selection;
        UpdateChannels(i);
    }
    ChannelMapGrid->EndBatch();
    _dirty = true;
}

void VsaImportDialog::OnChannelMapGridCellChange(wxGridEvent& event)
{
    int row = event.GetRow();
    int col = event.GetCol();
    ChannelMapGrid->BeginBatch();
    if( col == 1 ) {
        selectedModels[row] = ChannelMapGrid->GetCellValue(row, col);
        UpdateChannels(row);
    } else if( col == 2 ) {
        selectedChannels[row] = ChannelMapGrid->GetCellValue(row, col);
    } else if( col == 3 ) {
        selectedLayers[row] = wxAtoi(ChannelMapGrid->GetCellValue(row, col));
    }
    ChannelMapGrid->EndBatch();
    _dirty = true;
}

void VsaImportDialog::UpdateChannels(int row, const wxString& match_channel )
{
    Model *cls = xlights->GetModel(selectedModels[row]);
    wxArrayString nodes;
    wxString match = match_channel;
    nodes.push_back("");
    if( cls != nullptr ) {
        for (size_t x = 0; x < cls->GetNodeCount(); x++) {
            std::string name = cls->GetNodeName(x);
            if( name != "" && name[0] != '-' ) {
                nodes.push_back(name);
                if( (match_channel == "") && (name == trackNames[row]) ) {
                    match = name;
                }
            }
        }
    }
    ChannelMapGrid->SetCellEditor(row, 2, new wxFastComboEditor(nodes));
    selectedChannels[row] = match;
    ChannelMapGrid->SetCellValue(row, 2, match);
}
