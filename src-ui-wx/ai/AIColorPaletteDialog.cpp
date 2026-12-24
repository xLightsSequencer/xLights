#include "AIColorPaletteDialog.h"

#include <wx/button.h>
#include <wx/choice.h>
#include <wx/display.h>
#include <wx/html/htmlwin.h>
#include <wx/radiobut.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/utils.h>

#include "../xLightsMain.h"
#include "../xLightsApp.h"
#include "../sequencer/MainSequencer.h"
#include "shared/utils/wxUtilities.h"

// The reply is text from outside, so none of it may be read as HTML. XmlSafe()
// would show &apos; for quotes, which wxHtmlWindow doesn't know.
static wxString Escape(const std::string& text) {
    wxString html = wxString::FromUTF8(text);
    html.Replace("&", "&amp;");
    html.Replace("<", "&lt;");
    html.Replace(">", "&gt;");
    html.Replace("\"", "&quot;");
    return html;
}

AIColorPaletteDialog::AIColorPaletteDialog(wxWindow* parent, wxWindowID id) :
    wxDialog(parent, id, _("Generate Color Palette"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
    AIServiceChoice = new wxChoice(this, wxID_ANY);
    SongRadioButton = new wxRadioButton(this, wxID_ANY, _("A song"), wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
    SongRadioButton->SetValue(true);
    FreeFormRadioButton = new wxRadioButton(this, wxID_ANY, _("Your own description"));
    SongTextCtrl = new wxTextCtrl(this, wxID_ANY);
    SongTextCtrl->SetMaxLength(250);
    SongTextCtrl->SetHint(_("Title by artist"));
    FreeFormText = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(-1, 70)), wxTE_MULTILINE);
    GenerateButton = new wxButton(this, wxID_ANY, _("Generate"));
    ResultHTMLCtrl = new wxHtmlWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHW_SCROLLBAR_AUTO | wxBORDER_THEME);
    ResultHTMLCtrl->SetMinSize(FromDIP(wxSize(400, 120)));
    ResultHTMLCtrl->SetStandardFonts(GetFont().GetPointSize(), GetFont().GetFaceName());

    const int gap = FromDIP(10);
#ifdef __WXOSX__
    const int labelAlign = wxALIGN_CENTER_VERTICAL | wxALIGN_RIGHT;
    const wxString colon = ":";
#else
    const int labelAlign = wxALIGN_CENTER_VERTICAL | wxALIGN_LEFT;
    const wxString colon;
#endif
    auto* source = new wxBoxSizer(wxHORIZONTAL);
    source->Add(SongRadioButton, 0, wxALIGN_CENTER_VERTICAL);
    source->Add(FreeFormRadioButton, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, gap);
    auto* prompt = new wxBoxSizer(wxHORIZONTAL);
    prompt->Add(SongTextCtrl, 1, wxALIGN_CENTER_VERTICAL);
    prompt->Add(FreeFormText, 1, wxALIGN_CENTER_VERTICAL);
    prompt->Add(GenerateButton, 0, wxALIGN_BOTTOM | wxLEFT, gap);

    auto* rows = new wxFlexGridSizer(2, gap, gap);
    rows->AddGrowableCol(1);
    rows->Add(new wxStaticText(this, wxID_ANY, _("AI service") + colon), 0, labelAlign);
    rows->Add(AIServiceChoice, 0, wxALIGN_CENTER_VERTICAL);
    rows->Add(new wxStaticText(this, wxID_ANY, _("Colors for") + colon), 0, labelAlign);
    rows->Add(source, 0, wxALIGN_CENTER_VERTICAL);
    rows->Add(0, 0);
    rows->Add(prompt, 0, wxEXPAND);

    auto* buttons = new wxStdDialogButtonSizer();
    UseButton = new wxButton(this, wxID_OK, _("Use Palette"));
    UseButton->Disable();
    buttons->AddButton(UseButton);
    buttons->AddButton(new wxButton(this, wxID_CANCEL));
    buttons->Realize();

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(rows, 0, wxEXPAND | wxALL, gap);
    sizer->Add(ResultHTMLCtrl, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    sizer->Add(CreateSeparatedSizer(buttons), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, gap);
    SetSizer(sizer);

    SongRadioButton->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent&) { ShowSource(); });
    FreeFormRadioButton->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent&) { ShowSource(); });
    // Enter asks for new colors once the question changed, not for the old ones.
    SongTextCtrl->Bind(wxEVT_TEXT, [this](wxCommandEvent&) {
        DescribeSong();
        GenerateButton->SetDefault();
    });
    FreeFormText->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { GenerateButton->SetDefault(); });
    GenerateButton->Bind(wxEVT_BUTTON, &AIColorPaletteDialog::OnGenerate, this);

    auto* sequence = xLightsFrame::CurrentSeqXmlFile;
    if (sequence != nullptr && sequence->GetMedia() != nullptr) {
        auto title = sequence->GetMedia()->Title();
        auto artist = sequence->GetMedia()->Artist();
        if (!artist.empty()) {
            title = title + " by " + artist;
        }
        SongTextCtrl->SetValue(title);
    }

    for (auto s : xLightsApp::GetFrame()->GetAIServices(aiType::COLORPALETTES)) {
        AIServiceChoice->Append(s->GetLLMName());
    }
    if (AIServiceChoice->IsEmpty()) {
        GenerateButton->Disable();
        AIServiceChoice->Disable();
        ShowPage(_("No AI service for color palettes is turned on. Set one up in the Preferences, on the Services page."));
    } else {
        AIServiceChoice->SetSelection(0);
        ShowPage(_("Press Generate to ask for colors. They are not used until you press Use Palette."));
    }

    // Leave room for the taller of the two text boxes.
    SongTextCtrl->Hide();
    sizer->SetSizeHints(this);
    wxSize size = FromDIP(wxSize(640, 480));
    size.IncTo(GetMinSize());
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    ShowSource();
    GenerateButton->SetDefault();
    CentreOnParent();
}

void AIColorPaletteDialog::ShowSource() {
    const bool song = SongRadioButton->GetValue();
    SongTextCtrl->Show(song);
    FreeFormText->Show(!song);
    Layout();
    (song ? SongTextCtrl : FreeFormText)->SetFocus();
}

// Starts the description off, until the user writes their own.
void AIColorPaletteDialog::DescribeSong() {
    if (!FreeFormText->IsModified()) {
        const wxString song = SongTextCtrl->GetValue();
        FreeFormText->ChangeValue(song.empty() ? song : "from the song " + song);
    }
}

void AIColorPaletteDialog::OnGenerate(wxCommandEvent& event) {
    const auto services = xLightsApp::GetFrame()->GetAIServices(aiType::COLORPALETTES);
    const int service = AIServiceChoice->GetSelection();
    if (service < 0 || service >= (int)services.size()) {
        return;
    }

    wxString prompt = FreeFormText->GetValue();
    if (SongRadioButton->GetValue()) {
        const wxString song = SongTextCtrl->GetValue();
        prompt = song.empty() ? song : "from the song " + song;
    }

    // The answer takes a while and this waits for it, so say so first.
    GenerateButton->Disable();
    ShowPage(_("Generating..."));
    Update();
    aiBase::AIColorPalette palette;
    {
        wxBusyCursor wait;
        palette = services[service]->GenerateColorPalette(prompt.utf8_string());
    }
    GenerateButton->Enable();
    ShowPalette(palette);
}

void AIColorPaletteDialog::ShowPalette(const aiBase::AIColorPalette& palette) {
    colors.clear();
    wxString html;
    if (!palette.error.empty()) {
        html = "<b>" + _("The colors could not be generated.") + "</b><br>" + Escape(palette.error);
    } else if (palette.colors.empty()) {
        html = _("The answer had no colors. Try again, or describe the colors in other words.");
    } else {
        html = Escape(palette.description) + "<br><br><table cellspacing=0 cellpadding=4>";
        // The outer table shows as a thin border, or white is lost on a white page.
        // wxHtmlWindow scales the sizes itself.
        const wxString border = LightOrMediumGrey().GetAsString(wxC2S_HTML_SYNTAX);
        for (const auto& color : palette.colors) {
            html += wxString::Format("<tr><td><table cellspacing=1 cellpadding=0 bgcolor=\"%s\"><tr><td width=40 bgcolor=\"%s\">&nbsp;</td></tr></table></td><td><b>%s</b> %s</td><td>%s</td></tr>",
                                     border, Escape(color.hexValue), Escape(color.name), Escape(color.hexValue), Escape(color.description));
            colors.push_back(color.hexValue);
        }
        html += "</table>";
    }
    ShowPage(html);
    UseButton->Enable(!colors.empty());
    (colors.empty() ? GenerateButton : UseButton)->SetDefault();
}

void AIColorPaletteDialog::ShowPage(const wxString& html) {
    ResultHTMLCtrl->SetPage(wxString::Format("<html><body bgcolor=\"%s\" text=\"%s\">%s</body></html>",
                                             wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW).GetAsString(wxC2S_HTML_SYNTAX),
                                             wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT).GetAsString(wxC2S_HTML_SYNTAX), html));
}
