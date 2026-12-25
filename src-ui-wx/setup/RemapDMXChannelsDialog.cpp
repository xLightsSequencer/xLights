/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "RemapDMXChannelsDialog.h"

#include <wx/button.h>
#include <wx/display.h>
#include <wx/intl.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/string.h>

#include <wx/file.h>
#include <wx/filedlg.h>
#include <wx/wfstream.h>
#include <wx/txtstrm.h>


RemapDMXChannelsDialog::RemapDMXChannelsDialog(wxWindow* parent, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    wxDialog(parent, id, _("Remap DMX Channels"), pos, size, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    auto* help = new wxStaticText(this, wxID_ANY,
        _("The value of each channel is multiplied by Scale, Offset is added, and the result goes to the channel in Map to. "
          "Invert takes that channel's Invert tick along (Copy), turns it on (Check) or turns it off (Uncheck)."));

    Grid1 = new wxGrid(this, wxID_ANY);
    Grid1->CreateGrid(48, 5);
    Grid1->HideRowLabels();
    Grid1->SetColLabelValue(DMXMappingColumns::From, _("Map from"));
    Grid1->SetColLabelValue(DMXMappingColumns::To, _("Map to"));
    Grid1->SetColLabelValue(DMXMappingColumns::Scale, _("Scale"));
    Grid1->SetColLabelValue(DMXMappingColumns::Offset, _("Offset"));
    Grid1->SetColLabelValue(DMXMappingColumns::Invert, _("Invert"));
    Grid1->SetColLabelSize(wxGRID_AUTOSIZE);

    wxGridCellAttr *ca = new wxGridCellAttr();
    ca->SetKind(wxGridCellAttr::wxAttrKind::Col);
    ca->SetReadOnly();
    Grid1->SetColAttr(DMXMappingColumns::From, ca);

    for (int col : { DMXMappingColumns::Scale, DMXMappingColumns::Offset }) {
        auto* centred = new wxGridCellAttr();
        centred->SetAlignment(wxALIGN_CENTRE, wxALIGN_TOP);
        Grid1->SetColAttr(col, centred);
    }
    Grid1->SetColFormatFloat(DMXMappingColumns::Scale, 3, 2);
    Grid1->SetColFormatNumber(DMXMappingColumns::Offset);
    Grid1->SetColSize(DMXMappingColumns::From, FromDIP(110));
    Grid1->SetColSize(DMXMappingColumns::To, FromDIP(130));
    Grid1->SetColSize(DMXMappingColumns::Scale, FromDIP(80));
    Grid1->SetColSize(DMXMappingColumns::Offset, FromDIP(80));
    Grid1->SetColSize(DMXMappingColumns::Invert, FromDIP(110));

    wxArrayString invert_options{ "Copy", "Check", "Uncheck" };

    wxArrayString mapTo;
    for (int i = 0; i < 48; i++)
    {
        mapTo.push_back(wxString::Format("Channel %d", i + 1));
        Grid1->SetCellValue(i, DMXMappingColumns::From, mapTo[i]);
        wxGridCellChoiceEditor* invert_editor = new wxGridCellChoiceEditor(invert_options);
        Grid1->SetCellEditor(i, DMXMappingColumns::Invert, invert_editor);
    }
    ResetMappings();
    wxGridCellChoiceEditor *editor = new wxGridCellChoiceEditor(mapTo);
    Grid1->SetDefaultEditor(editor);

    int gridWidth = wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this) + FromDIP(4);
    for (int i = 0; i < Grid1->GetNumberCols(); i++) {
        gridWidth += Grid1->GetColSize(i);
    }
    Grid1->SetMinSize(wxSize(gridWidth, FromDIP(200)));
    help->Wrap(gridWidth);

    auto* loadButton = new wxButton(this, wxID_ANY, _("Load..."));
    loadButton->SetToolTip(_("Load a mapping from a file"));
    loadButton->Bind(wxEVT_BUTTON, &RemapDMXChannelsDialog::OnButton_LoadMappingClick, this);
    auto* saveButton = new wxButton(this, wxID_ANY, _("Save..."));
    saveButton->SetToolTip(_("Save this mapping to a file"));
    saveButton->Bind(wxEVT_BUTTON, &RemapDMXChannelsDialog::OnButton_SaveMappingClick, this);
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(loadButton, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(5));
    buttons->Add(saveButton, 0, wxALIGN_CENTER_VERTICAL);
    buttons->AddStretchSpacer();
    buttons->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALIGN_CENTER_VERTICAL);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent& event) {
        Grid1->DisableCellEditControl(); // keeps the value still being typed
        event.Skip();
    }, wxID_OK);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(help, 0, wxALL, FromDIP(10));
    sizer->Add(Grid1, 1, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(10));
    sizer->Add(buttons, 0, wxEXPAND | wxALL, FromDIP(10));
    SetSizerAndFit(sizer);

    wxSize initial(GetSize().x, FromDIP(560));
    initial.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(initial);

    Grid1->SetGridCursor(0, DMXMappingColumns::To);
    Grid1->SetFocus();
}

RemapDMXChannelsDialog::~RemapDMXChannelsDialog()
{
}

void RemapDMXChannelsDialog::ResetMappings()
{
    for (int i = 0; i < Grid1->GetNumberRows(); i++) {
        Grid1->SetCellValue(i, DMXMappingColumns::To, Grid1->GetCellValue(i, DMXMappingColumns::From));
        Grid1->SetCellValue(i, DMXMappingColumns::Scale, "1.00");
        Grid1->SetCellValue(i, DMXMappingColumns::Offset, "0");
        Grid1->SetCellValue(i, DMXMappingColumns::Invert, "Copy");
    }
}

void RemapDMXChannelsDialog::OnButton_SaveMappingClick(wxCommandEvent& event)
{
	Grid1->DisableCellEditControl();
	wxFileDialog dlg(this, "Save mapping", wxEmptyString, "DMXMapping", "Mapping Files (*.xdmxmap)|*.xdmxmap|All Files (*.*)|*.*", wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
	if (dlg.ShowModal() == wxID_OK) {
		wxFileOutputStream output(dlg.GetPath());
		if (output.IsOk()) {
			wxTextOutputStream text(output);
			for (int i = 0; i < Grid1->GetNumberRows(); i++) {
				text.WriteString(wxString::Format("%s,%s,%s,%s,%s\n", 
					Grid1->GetCellValue(i, DMXMappingColumns::From),
					Grid1->GetCellValue(i, DMXMappingColumns::To),
					Grid1->GetCellValue(i, DMXMappingColumns::Scale), 
					Grid1->GetCellValue(i, DMXMappingColumns::Offset),
					Grid1->GetCellValue(i, DMXMappingColumns::Invert)));
			}
			output.Close();
		}
	}
}

bool RemapDMXChannelsDialog::IsValidRemapping(const wxString& value)
{
	for (int ii = 0; ii < Grid1->GetNumberRows(); ii++) {
		if (Grid1->GetCellValue(ii, DMXMappingColumns::From) == value) {
			return true;
		}
	}
	return false;
}

double RemapDMXChannelsDialog::GetChanScale(int idx)
{
	return wxAtof(Grid1->GetCellValue(idx, DMXMappingColumns::Scale));
}

int RemapDMXChannelsDialog::GetChanOffset(int idx)
{
	return wxAtoi(Grid1->GetCellValue(idx, DMXMappingColumns::Offset));
}

std::string RemapDMXChannelsDialog::GetChanInvert(int idx) {
    return Grid1->GetCellValue(idx, DMXMappingColumns::Invert).ToStdString();
}

bool RemapDMXChannelsDialog::DoMapping(int idx)
{
	return Grid1->GetCellValue(idx, DMXMappingColumns::From) != Grid1->GetCellValue(idx, DMXMappingColumns::To)
		|| GetChanOffset(idx) != 0 
		|| abs(GetChanScale(idx) - 1.0) > 0.0001 
		|| GetChanInvert(idx) != "Copy";
}

int RemapDMXChannelsDialog::GetToChannel(int idx)
{
	return wxAtoi(Grid1->GetCellValue(idx,  DMXMappingColumns::To).AfterLast(' '));
}

void RemapDMXChannelsDialog::OnButton_LoadMappingClick(wxCommandEvent& event)
{
	wxFileDialog dlg(this, "Load mapping", wxEmptyString, wxEmptyString, "Mapping Files (*.xdmxmap)|*.xdmxmap|All Files (*.*)|*.*", wxFD_OPEN | wxFD_FILE_MUST_EXIST);
	if (dlg.ShowModal() == wxID_OK) {
		wxFileInputStream input(dlg.GetPath());
		if (input.IsOk()) {
			ResetMappings();

			int i = 0;
			wxTextInputStream text(input, ",");
			auto line = text.ReadLine();
			while (line != "" && i < Grid1->GetNumberRows()) {
				auto const ll = wxSplit(line, ',');
                if (ll.size() == 2 || ll.size() == 4 || ll.size() == 5) {
                    for (int ii = 0; ii < Grid1->GetNumberRows(); ii++) {
                        if (Grid1->GetCellValue(ii, DMXMappingColumns::From) == ll[0]) {
                            if (IsValidRemapping(ll[1])) {
                                Grid1->SetCellValue(ii, DMXMappingColumns::To, ll[1]);
                                if (ll.size() == 4 || ll.size() == 5) {
                                    Grid1->SetCellValue(ii, DMXMappingColumns::Scale, ll[2]);
                                    Grid1->SetCellValue(ii, DMXMappingColumns::Offset, ll[3]);
                                }
                                if (ll.size() == 5) {
                                    Grid1->SetCellValue(ii, DMXMappingColumns::Invert, ll[4]);
                                }
                            }
                            break;
                        }
                    }
                }

				line = text.ReadLine();
				i++;
			}
		}
	}
}
