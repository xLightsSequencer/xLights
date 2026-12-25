/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "NoteRangeDialog.h"
#include "TimingDialogLayout.h"
#include "media/AudioManager.h"

#include <wx/intl.h>
#include <wx/string.h>

NoteRangeDialog::NoteRangeDialog(wxWindow* parent,int& lowNote, int& highNote, wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Custom Filtered Waveform"), pos, size), _lowNote(lowNote), _highNote(highNote)
{
    auto* page = new wxPanel(this);
    auto* low = CreateNoteControls(page, _lowNote, Slider_Low, TextCtrl_Low, StaticText_LowHz);
    auto* high = CreateNoteControls(page, _highNote, Slider_High, TextCtrl_High, StaticText_HighHz);
    _message = TimingDialogLayout::NewMessage(page);

    PreferencesLayout layout(page);
    layout.AddText(_("The waveform shows only the sounds between these MIDI notes (0 to 127)."));
    TimingDialogLayout::AddGrowingRow(layout, _("Lowest note"), low);
    TimingDialogLayout::AddGrowingRow(layout, _("Highest note"), high);
    layout.AddWide(_message);
    layout.Finish();
    Button_Ok = TimingDialogLayout::AddButtons(this, page);

    Slider_Low->Bind(wxEVT_SLIDER, &NoteRangeDialog::OnSlider_LowCmdScroll, this);
    Slider_High->Bind(wxEVT_SLIDER, &NoteRangeDialog::OnSlider_HighCmdScroll, this);
    TextCtrl_Low->Bind(wxEVT_TEXT, &NoteRangeDialog::OnTextCtrl_LowText, this);
    TextCtrl_High->Bind(wxEVT_TEXT, &NoteRangeDialog::OnTextCtrl_HighText, this);
    Button_Ok->Bind(wxEVT_BUTTON, &NoteRangeDialog::OnButton_OkClick, this);
    UpdateNotes();
    Slider_Low->SetFocus();
}

NoteRangeDialog::~NoteRangeDialog()
{
}

wxPanel* NoteRangeDialog::CreateNoteControls(wxWindow* page, int note, wxSlider*& slider, wxTextCtrl*& text, wxStaticText*& frequency)
{
    auto* panel = new wxPanel(page);
    slider = new wxSlider(panel, wxID_ANY, note, 0, 127, wxDefaultPosition, FromDIP(wxSize(240, -1)));
    text = new wxTextCtrl(panel, wxID_ANY, wxString::Format("%d", note));
    text->SetMaxLength(3);
    text->SetMinSize(text->GetSizeFromTextSize(text->GetTextExtent("0000").x));
    frequency = new wxStaticText(panel, wxID_ANY, wxEmptyString);
    frequency->SetMinSize(wxSize(frequency->GetTextExtent("G#-1, 12543 Hz").x, -1));

    auto* sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(slider, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    sizer->Add(text, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    sizer->Add(frequency, 0, wxALIGN_CENTER_VERTICAL);
    panel->SetSizer(sizer);
    return panel;
}

void NoteRangeDialog::UpdateNotes()
{
    StaticText_LowHz->SetLabel(wxString::Format("%s, %d Hz", AudioManager::MidiToNote(Slider_Low->GetValue()), (int)AudioManager::MidiToFrequency(Slider_Low->GetValue())));
    StaticText_HighHz->SetLabel(wxString::Format("%s, %d Hz", AudioManager::MidiToNote(Slider_High->GetValue()), (int)AudioManager::MidiToFrequency(Slider_High->GetValue())));

    const bool ok = Slider_Low->GetValue() <= Slider_High->GetValue();
    _message->SetLabel(ok ? wxString(" ") : _("The lowest note is above the highest note."));
    Button_Ok->Enable(ok);
}

void NoteRangeDialog::OnSlider_LowCmdScroll(wxCommandEvent& event)
{
    if (Slider_Low->GetValue() > Slider_High->GetValue())
    {
        Slider_High->SetValue(Slider_Low->GetValue());
        TextCtrl_High->SetValue(wxString::Format("%d", Slider_High->GetValue()));
    }
    TextCtrl_Low->SetValue(wxString::Format("%d", Slider_Low->GetValue()));
    UpdateNotes();
}

void NoteRangeDialog::OnSlider_HighCmdScroll(wxCommandEvent& event)
{
    if (Slider_High->GetValue() < Slider_Low->GetValue())
    {
        Slider_Low->SetValue(Slider_High->GetValue());
        TextCtrl_Low->SetValue(wxString::Format("%d", Slider_Low->GetValue()));
    }
    TextCtrl_High->SetValue(wxString::Format("%d", Slider_High->GetValue()));
    UpdateNotes();
}

void NoteRangeDialog::OnTextCtrl_HighText(wxCommandEvent& event)
{
    Slider_High->SetValue(wxAtoi(TextCtrl_High->GetValue()));
    UpdateNotes();
}

void NoteRangeDialog::OnTextCtrl_LowText(wxCommandEvent& event)
{
    Slider_Low->SetValue(wxAtoi(TextCtrl_Low->GetValue()));
    UpdateNotes();
}

void NoteRangeDialog::OnButton_OkClick(wxCommandEvent& event)
{
    _lowNote = Slider_Low->GetValue();
    _highNote = Slider_High->GetValue();
    EndDialog(wxID_OK);
}
