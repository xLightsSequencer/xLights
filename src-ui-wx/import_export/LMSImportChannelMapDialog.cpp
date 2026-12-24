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
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/display.h>
#include <wx/grid.h>
#include <wx/intl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/wfstream.h>
#include <wx/txtstrm.h>
#include <wx/msgdlg.h>
#include <wx/colordlg.h>

#include "LMSImportChannelMapDialog.h"
#include "render/SequenceElements.h"
#include "xLightsMain.h"
#include "models/Model.h"
#include "color/xlColourData.h"
#include "shared/utils/wxUtilities.h"

LMSImportChannelMapDialog::LMSImportChannelMapDialog(wxWindow* parent, const wxFileName &filename) :
    wxDialog(parent, wxID_ANY, _("Import Sequence"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    _filename = filename;
    _dirty = false;
    if (_filename != "")
    {
        SetTitle(GetTitle() + " - " + _filename.GetFullName());
    }

    const int gap = FromDIP(8);
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    auto* text = new wxStaticText(this, wxID_ANY, _("Add the models to import to, then choose a channel for each row. Double-click a color to change it."));
    text->Wrap(FromDIP(620));
    sizer->Add(text, 0, wxALL, gap);

    auto* top = new wxBoxSizer(wxHORIZONTAL);
    ModelsChoice = new wxChoice(this, wxID_ANY);
    ModelsChoice->SetMinSize(FromDIP(wxSize(220, -1)));
    AddModelButton = new wxButton(this, wxID_ANY, _("Add Model"));
    MapByStrand = new wxCheckBox(this, wxID_ANY, _("Map whole strands (CCR ribbons)"));
    top->Add(ModelsChoice, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    top->Add(AddModelButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(16));
    top->Add(MapByStrand, 0, wxALIGN_CENTER_VERTICAL);
    sizer->Add(top, 0, wxLEFT | wxRIGHT | wxBOTTOM, gap);

    ChannelMapGrid = new wxGrid(this, wxID_ANY);
    ChannelMapGrid->CreateGrid(0, 5);
    ChannelMapGrid->SetColLabelValue(0, _("Model"));
    ChannelMapGrid->SetColLabelValue(1, _("Strand"));
    ChannelMapGrid->SetColLabelValue(2, _("Node"));
    ChannelMapGrid->SetColLabelValue(3, _("Channel"));
    ChannelMapGrid->SetColLabelValue(4, _("Color"));
    ChannelMapGrid->SetDefaultCellFont( ChannelMapGrid->GetFont() );
    ChannelMapGrid->SetDefaultCellTextColour( ChannelMapGrid->GetForegroundColour() );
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

    ModelsChoice->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { UpdateAddButton(); });
    AddModelButton->Bind(wxEVT_BUTTON, &LMSImportChannelMapDialog::OnAddModelButtonClick, this);
    MapByStrand->Bind(wxEVT_CHECKBOX, &LMSImportChannelMapDialog::OnMapByStrandClick, this);
    ChannelMapGrid->Bind(wxEVT_GRID_CELL_LEFT_DCLICK, &LMSImportChannelMapDialog::OnChannelMapGridCellLeftDClick, this);
    ChannelMapGrid->Bind(wxEVT_GRID_CELL_CHANGED, &LMSImportChannelMapDialog::OnChannelMapGridCellChange, this);
    ChannelMapGrid->Bind(wxEVT_GRID_EDITOR_HIDDEN, &LMSImportChannelMapDialog::OnChannelMapGridEditorHidden, this);
    ChannelMapGrid->Bind(wxEVT_GRID_EDITOR_SHOWN, &LMSImportChannelMapDialog::OnChannelMapGridEditorShown, this);
    Button_Ok->Bind(wxEVT_BUTTON, &LMSImportChannelMapDialog::OnButton_OkClick, this);
    FindWindow(wxID_CANCEL)->Bind(wxEVT_BUTTON, &LMSImportChannelMapDialog::OnButton_CancelClick, this);
    load->Bind(wxEVT_BUTTON, &LMSImportChannelMapDialog::LoadMapping, this);
    save->Bind(wxEVT_BUTTON, &LMSImportChannelMapDialog::SaveMapping, this);
    UpdateAddButton();
    ModelsChoice->SetFocus();

    wxSize s = FromDIP(wxSize(900, 700));
    s.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(s);
    wxPoint loc = wxDefaultPosition;
    wxSize sz;
    LoadWindowPosition("xLightsImportDialogPosition", sz, loc);
    if (loc.x != -1)
    {
        sz.IncTo(GetMinSize());
        SetPosition(loc);
        SetSize(sz);
        Layout();
    }
    else
    {
        CentreOnParent();
    }
    EnsureWindowHeaderIsOnScreen(this);
}

LMSImportChannelMapDialog::~LMSImportChannelMapDialog()
{
    SaveWindowPosition("xLightsImportDialogPosition", this);
}


static wxArrayString Convert(const std::vector<std::string> arr) {
    wxArrayString ret;
    for (auto it = arr.begin(); it != arr.end(); ++it) {
        ret.push_back(*it);
    }
    return ret;
}
void LMSImportChannelMapDialog::Init(bool allModels) {
    allowAddModels = allModels;
    if (allModels) {
        for (auto it = xlights->AllModels.begin(); it != xlights->AllModels.end(); ++it) {
            ModelsChoice->Append(it->first);
        }
    } else {
        for (size_t i=0;i<mSequenceElements->GetElementCount();i++) {
            if (mSequenceElements->GetElement(i)->GetType() == ElementType::ELEMENT_TYPE_MODEL) {
                ModelsChoice->Append(mSequenceElements->GetElement(i)->GetName());
            }
        }
    }
    wxGridCellAttr *ca = new wxGridCellAttr();
    ca->SetKind(wxGridCellAttr::wxAttrKind::Col);
    ca->SetReadOnly();
    ChannelMapGrid->SetColAttr(0, ca);
    ca = new wxGridCellAttr();
    ca->SetKind(wxGridCellAttr::wxAttrKind::Col);
    ca->SetReadOnly();
    ChannelMapGrid->SetColAttr(1, ca);
    ca = new wxGridCellAttr();
    ca->SetKind(wxGridCellAttr::wxAttrKind::Col);
    ca->SetReadOnly();
    ChannelMapGrid->SetColAttr(2, ca);
    ca = new wxGridCellAttr();
    ca->SetKind(wxGridCellAttr::wxAttrKind::Col);
    ca->SetReadOnly();
    ChannelMapGrid->SetColAttr(4, ca);

    ChannelMapGrid->SetColSize(0, FromDIP(170));
    ChannelMapGrid->SetColSize(1, FromDIP(150));
    ChannelMapGrid->SetColSize(2, FromDIP(120));
    ChannelMapGrid->SetColSize(3, FromDIP(330));
    ChannelMapGrid->SetColSize(4, FromDIP(60));

    ChannelMapGrid->SetRowLabelSize(0);
    wxGridCellChoiceEditor *editor = new wxGridCellChoiceEditor(Convert(MapByStrand->GetValue() ? ccrNames : channelNames));
    ChannelMapGrid->SetDefaultEditor(editor);
    UpdateAddButton();
}

void LMSImportChannelMapDialog::SetupByNode() {
    MapByStrand->SetValue(false);
    if (ChannelMapGrid->GetNumberRows()) {
        ChannelMapGrid->DeleteRows(0, ChannelMapGrid->GetNumberRows());
    }
    for (size_t x = 0; x < modelNames.size(); x++) {
        Model* m = xlights->GetModel(modelNames[x]);
        if (m != nullptr)
        {
            AddModel(*m);
        }
    }
}
void LMSImportChannelMapDialog::SetupByStrand() {
    MapByStrand->SetValue(true);
    if (ChannelMapGrid->GetNumberRows()) {
        ChannelMapGrid->DeleteRows(0, ChannelMapGrid->GetNumberRows());
    }
    for (size_t x = 0; x < modelNames.size(); x++) {
        Model* m = xlights->GetModel(modelNames[x]);
        if (m != nullptr)
        {
            AddModel(*m);
        }
    }
}


void LMSImportChannelMapDialog::UpdateAddButton()
{
    if (ModelsChoice->GetSelection() == wxNOT_FOUND && !ModelsChoice->IsEmpty()) {
        ModelsChoice->SetSelection(0);
    }
    AddModelButton->Enable(ModelsChoice->GetSelection() != wxNOT_FOUND);
}

void LMSImportChannelMapDialog::OnMapByStrandClick(wxCommandEvent& event)
{
    bool mapped = false;
    for (int row = 0; row < ChannelMapGrid->GetNumberRows() && !mapped; row++) {
        mapped = !ChannelMapGrid->GetCellValue(row, 3).empty();
    }
    if (mapped && wxMessageBox("This removes the channels you have chosen.\n\nContinue?", MapByStrand->GetLabel(), wxYES_NO | wxCENTER, this) == wxNO) {
        MapByStrand->SetValue(!MapByStrand->GetValue());
        return;
    }
    ChannelMapGrid->BeginBatch();
    wxGridCellChoiceEditor *editor = new wxGridCellChoiceEditor(Convert(MapByStrand->GetValue() ? ccrNames : channelNames));
    ChannelMapGrid->SetDefaultEditor(editor);
    if (MapByStrand->GetValue()) {
        SetupByStrand();
    } else {
        SetupByNode();
    }
    ChannelMapGrid->EndBatch();
}
void LMSImportChannelMapDialog::AddModel(Model &cls) {
    ChannelMapGrid->BeginBatch();
    int i = ChannelMapGrid->GetNumberRows();
    ChannelMapGrid->AppendRows(cls.GetNumStrands() + 1);
    ChannelMapGrid->SetCellValue(i, 0, cls.name);
    i++;
    if (!MapByStrand->GetValue() && cls.GetNumSubModels() > 0) {
        ChannelMapGrid->AppendRows(cls.GetNumSubModels());
        for (int s = 0; s < cls.GetNumSubModels(); s++) {
            ChannelMapGrid->SetCellValue(i, 0, cls.name);
            Model *sm = cls.GetSubModel(s);
            ChannelMapGrid->SetCellValue(i, 1, sm->GetName());
            i++;
        }
    }
    for (int s = 0; s < cls.GetNumStrands(); s++) {
        ChannelMapGrid->SetCellValue(i, 0, cls.name);
        wxString sn = cls.GetStrandName(s);
        if ("" == sn) {
            sn = wxString::Format("Strand %d", s + 1);
        }
        ChannelMapGrid->SetCellValue(i, 1, sn);
        i++;
        if (!MapByStrand->GetValue()) {
            ChannelMapGrid->AppendRows(cls.GetStrandLength(s));
            for (int n = 0; n < cls.GetStrandLength(s); n++) {
                ChannelMapGrid->SetCellValue(i, 0, cls.name);
                ChannelMapGrid->SetCellValue(i, 1, sn);
                wxString nn = cls.GetNodeName(cls.MapToNodeIndex(s, n));
                if ("" == nn) {
                    nn = wxString::Format("Node %d", n + 1);
                }
                ChannelMapGrid->SetCellValue(i, 2, nn);
                i++;
            }
        }
    }
    ChannelMapGrid->EndBatch();
}

void LMSImportChannelMapDialog::OnAddModelButtonClick(wxCommandEvent& event)
{
    std::string name = ModelsChoice->GetStringSelection().ToStdString();
    if (name == "") {
        return;
    }
    ModelsChoice->Delete(ModelsChoice->GetSelection());
    UpdateAddButton();
    Element * model = nullptr;
    for (size_t i=0;i<mSequenceElements->GetElementCount();i++) {
        if (mSequenceElements->GetElement(i)->GetType() == ElementType::ELEMENT_TYPE_MODEL
            && name == mSequenceElements->GetElement(i)->GetName()) {
            model = mSequenceElements->GetElement(i);
        }
    }
    if (model == nullptr && allowAddModels) {
        model = mSequenceElements->AddElement(name, "model", false, false, false, false, false);
        model->AddEffectLayer();
    }
    if (model == nullptr) {
        return;
    }
    modelNames.push_back(name);
    Model *cls = xlights->GetModel(name);
    if (cls != nullptr)
    {
        AddModel(*cls);
    }
    Refresh();
    _dirty = true;
}

void LMSImportChannelMapDialog::OnChannelMapGridCellChange(wxGridEvent& event)
{
    int row = event.GetRow();
    int col = event.GetCol();
    std::string s = ChannelMapGrid->GetCellValue(row, col).ToStdString();
    ChannelMapGrid->SetCellBackgroundColour(row, 4, xlColorToWxColour(channelColors[s]));
    ChannelMapGrid->Refresh();
    _dirty = true;
}

void LMSImportChannelMapDialog::OnChannelMapGridCellLeftDClick(wxGridEvent& event)
{
    if (event.GetCol() == 4) {
        wxColor c = ChannelMapGrid->GetCellBackgroundColour(event.GetRow(), 4);
        auto const& [res, color] = xlColourData::INSTANCE.ShowColorDialog(this, c); 
        if (res == wxID_OK)
        {
            ChannelMapGrid->SetCellBackgroundColour(event.GetRow(), 4, color);
            ChannelMapGrid->Refresh();
            _dirty = true;
        }
    } else {
        event.Skip();
    }
}

void LMSImportChannelMapDialog::OnChannelMapGridEditorShown(wxGridEvent& event)
{
    ModelsChoice->Enable(false);
    AddModelButton->Enable(false);
    MapByStrand->Enable(false);
}

void LMSImportChannelMapDialog::OnChannelMapGridEditorHidden(wxGridEvent& event)
{
    ModelsChoice->Enable(true);
    UpdateAddButton();
    MapByStrand->Enable(true);
}

wxString FindTab(wxString &line) {
    for (size_t x = 0; x < line.size(); x++) {
        if (line[x] == '\t') {
            wxString first = line.SubString(0, x - 1);
            line = line.SubString(x+1, line.size());
            return first;
        }
    }
    return line;
}

void LMSImportChannelMapDialog::LoadMapping(wxCommandEvent& event)
{
    bool strandwarning = false;
    bool modelwarning = false;
    if (_dirty)
    {
        if (wxMessageBox("Your mapping changes are not saved in a mapping file.\n\nLoad another mapping anyway?", "Load Mapping", wxYES_NO | wxCENTER, this) == wxNO)
        {
            return;
        }
    }

    wxFileDialog dlg(this, "Load Mapping", wxEmptyString, wxEmptyString, "Mapping Files (*.xmap)|*.xmap|All Files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() == wxID_OK) {
        for (size_t x = 0; x <  modelNames.size(); x++) {
            ModelsChoice->Append(modelNames[x]);
        }
        ChannelMapGrid->BeginBatch();
        wxFileInputStream input(dlg.GetPath());
        wxTextInputStream text(input, "\t");
        MapByStrand->SetValue("true" == text.ReadLine());
        int count = wxAtoi(text.ReadLine());
        modelNames.clear();
        for (int x = 0; x < count; x++) {
            std::string mn = text.ReadLine().ToStdString();
            int idx = ModelsChoice->FindString(mn);
            if (idx == wxNOT_FOUND) {
                if (!modelwarning)
                {
                    if (wxMessageBox("The model " + mn + " is not in this sequence, so its channels are not mapped.\n\nShow this message for other models too?", "Load Mapping", wxICON_WARNING | wxYES_NO, this) == wxNO)
                    {
                        modelwarning = true;
                    }
                }
            } else {
                ModelsChoice->Delete(idx);
                modelNames.push_back(mn);
            }
        }
        if (MapByStrand->GetValue()) {
            SetupByStrand();
        } else {
            SetupByNode();
        }
        wxString line = text.ReadLine();
        int r = 0;
        while (line != "") {

            wxString model = FindTab(line);
            wxString strand = FindTab(line);
            wxString node = FindTab(line);
            wxString mapping = FindTab(line);
            xlColor color(FindTab(line));

            Element *modelEl = mSequenceElements->GetElement(model.ToStdString());
            if (modelEl == nullptr && allowAddModels) {
                modelEl = mSequenceElements->AddElement(model.ToStdString(), "model", false, false, false, false, false);
                modelEl->AddEffectLayer();
            }
            if (modelEl != nullptr) {
                while (model != ChannelMapGrid->GetCellValue(r, 0)
                       && r < ChannelMapGrid->GetNumberRows()) {
                    r++;
                }

                if (model != ChannelMapGrid->GetCellValue(r, 0)
                    || strand != ChannelMapGrid->GetCellValue(r, 1)
                    || node !=  ChannelMapGrid->GetCellValue(r, 2)) {
                    if (!strandwarning)
                    {
                        if (wxMessageBox(model + "/" + strand + "/" + node + " was not found. The model may have changed since the mapping was saved.\n\nShow this message for other rows too?", "Load Mapping", wxICON_WARNING | wxYES_NO, this) == wxNO)
                        {
                            strandwarning = true;
                        }
                    }
                } else {
                    ChannelMapGrid->SetCellValue(r, 3, mapping);
                    ChannelMapGrid->SetCellBackgroundColour(r, 4, xlColorToWxColour(color));
                }
                r++;
            }
            line = text.ReadLine();
        }
        ChannelMapGrid->EndBatch();
        UpdateAddButton();
        _dirty = false;
    }
}

void LMSImportChannelMapDialog::SaveMapping(wxCommandEvent& event)
{
    wxFileDialog dlg(this, "Save Mapping", wxEmptyString, "mapping", "Mapping Files (*.xmap)|*.xmap|All Files (*.*)|*.*", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() == wxID_OK) {
        wxFileOutputStream output(dlg.GetPath());
        wxTextOutputStream text(output);
        text.WriteString(MapByStrand->GetValue()?"true\n":"false\n");
        text.WriteString(wxString::Format("%d\n", (int)modelNames.size()));
        for (size_t x = 0; x <  modelNames.size(); x++) {
            text.WriteString(modelNames[x] + "\n");
        }
        for (int x = 0; x < ChannelMapGrid->GetNumberRows(); x++) {
            wxColor wxc = ChannelMapGrid->GetCellBackgroundColour(x, 4);
            xlColor c = wxColourToXlColor(wxc);
            text.WriteString(ChannelMapGrid->GetCellValue(x, 0)
                             + "\t" + ChannelMapGrid->GetCellValue(x, 1)
                             + "\t" + ChannelMapGrid->GetCellValue(x, 2)
                             + "\t" + ChannelMapGrid->GetCellValue(x, 3)
                             + "\t" + std::string(c) + "\n");
        }
        _dirty = false;
    }
}

void LMSImportChannelMapDialog::OnButton_OkClick(wxCommandEvent& event)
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

void LMSImportChannelMapDialog::OnButton_CancelClick(wxCommandEvent& event)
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
