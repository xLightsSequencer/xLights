/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

//(*InternalHeaders(SeqSettingsDialog)
#include <wx/settings.h>
#include <wx/bitmap.h>
#include <wx/font.h>
#include <wx/image.h>
#include <wx/intl.h>
#include <wx/string.h>
//*)

#include <wx/artprov.h>
#include <wx/dcclient.h>
#include <wx/dcgraph.h>
#include <wx/graphics.h>
#include <wx/numdlg.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/treectrl.h>
#include <wx/dir.h>
#include <wx/listctrl.h>
#include <wx/textdlg.h>
#include <wx/grid.h>
#include <wx/bookctrl.h>
#include <wx/statbox.h>
#include <wx/statbmp.h>
#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <list>
#include <optional>
#include <sstream>

#include "SeqSettingsDialog.h"
#include "sequencer/NewTimingDialog.h"
#include "render/SequenceFile.h"
#include "render/DataLayer.h"
#include "import_export/FileConverter.h"
#include "import_export/LorConvertDialog.h"
#include "import_export/ConvertLogDialog.h"
#include "sequencer/VAMPPluginDialog.h"
#include "sequencer/CustomTimingDialog.h"
#include "import_export/VendorMusicDialog.h"
#include "xLightsMain.h"
#include "sequencer/MetronomeLabelDialog.h"
#include "sequencer/TimingDialogLayout.h"
#include "UtilFunctions.h"
#include "utils/ExternalHooks.h"
#include "import_export/ConvertDialog.h"
#include "media/ManageMediaPanel.h"
#include "sequencer/SequenceFacesPanel.h"
#include "render/SequenceElements.h"
#include "render/SequencePackage.h"
#include "shared/utils/wxUtilities.h"
#include "utils/SequencerDialogHelpers.h"


//(*IdInit(SeqSettingsDialog)
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_File = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Filename = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_XML_Type_Version = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_XML_Version = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Num_Models_Label = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Num_Models = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Seq_Type = wxNewId();
const wxWindowID SeqSettingsDialog::ID_CHOICE_Xml_Seq_Type = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_MediaFile = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Media_File = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BITMAPBUTTON_Xml_Media_File = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT2 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT3 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT1 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL1 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL2 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL3 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON1 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_AddMilliseconds = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Total_Length = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Seq_Duration = wxNewId();
const wxWindowID SeqSettingsDialog::ID_CHECKBOX_Overwrite_Tags = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_SeqTiming = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_ModifyTiming = wxNewId();
const wxWindowID SeqSettingsDialog::ID_CHECKBOX1 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_PANEL3 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Author = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Author = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Author_Email = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Author_Email = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON4 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Website = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Website = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON3 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Song = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Song = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Artist = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Artist = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Album = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Album = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Music_Url = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Music_Url = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON2 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Xml_Comment = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TEXTCTRL_Xml_Comment = wxNewId();
const wxWindowID SeqSettingsDialog::ID_LISTBOX_ImportedFrom = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_ImportedFrom_Add = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_ImportedFrom_Change = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_ImportedFrom_Remove = wxNewId();
const wxWindowID SeqSettingsDialog::ID_PANEL1 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_Xml_New_Timing = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_Xml_Import_Timing = wxNewId();
const wxWindowID SeqSettingsDialog::ID_PANEL2 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_CHOICE1 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_TREECTRL_Data_Layers = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_Layer_Import = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_Layer_Delete = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_Move_Up = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_Move_Down = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_Reimport = wxNewId();
const wxWindowID SeqSettingsDialog::ID_PANEL4 = wxNewId();
const wxWindowID SeqSettingsDialog::ID_NOTEBOOK_Seq_Settings = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Warning = wxNewId();
const wxWindowID SeqSettingsDialog::ID_STATICTEXT_Warn_No_Media = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_CANCEL = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_Close = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_SetDefaultDuration = wxNewId();
const wxWindowID SeqSettingsDialog::ID_BUTTON_SetDefaultTiming = wxNewId();
//*)

const long SeqSettingsDialog::ID_GRID_TIMING = wxNewId();
const long SeqSettingsDialog::ID_PANEL_Wizard = wxNewId();

const long SeqSettingsDialog::ID_PANEL_Audio = wxNewId();
const long SeqSettingsDialog::ID_LISTCTRL_AudioTracks = wxNewId();
const long SeqSettingsDialog::ID_BUTTON_AudioAdd = wxNewId();
const long SeqSettingsDialog::ID_BUTTON_AudioRemove = wxNewId();
const long SeqSettingsDialog::ID_BUTTON_AudioChangeFile = wxNewId();
const long SeqSettingsDialog::ID_BUTTON_AudioEditShortname = wxNewId();


wxDEFINE_EVENT(EVT_GRID_ROW_CLICKED, wxCommandEvent);
wxDEFINE_EVENT(EVT_NAME_CHANGE, wxCommandEvent);

BEGIN_EVENT_TABLE(SeqSettingsDialog,wxDialog)
	//(*EventTable(SeqSettingsDialog)
	//*)
    EVT_COMMAND(wxID_ANY, EVT_NAME_CHANGE, SeqSettingsDialog::OnButton_Xml_Rename_TimingClick)
    EVT_COMMAND(wxID_ANY, EVT_GRID_ROW_CLICKED, SeqSettingsDialog::OnButton_Xml_Delete_TimingClick)
END_EVENT_TABLE()

#define string_format wxString::Format

class LayerTreeItemData : public wxTreeItemData
{
public:
    LayerTreeItemData(DataLayer* layer_) : layer(layer_) { }

    DataLayer* GetLayer() const { return layer; }

private:
    DataLayer* layer;
};

namespace
{
    // White text is easy to read on all of them.
    const wxColour WIZARD_RED(0xC6, 0x28, 0x28);
    const wxColour WIZARD_GREEN(0x1D, 0x86, 0x46);
    const wxColour WIZARD_BLUE(0x1F, 0x5F, 0xBF);

    void NameForScreenReaders(wxWindow* window, const wxString& name)
    {
#ifdef __WXGTK__
        g_object_set(gtk_widget_get_accessible(window->GetHandle()), "accessible-name", static_cast<const char*>(name.utf8_str()), nullptr);
#else
        window->SetAccessibleName(name);
#endif
    }

    void SetFontAndSize(wxStaticText* text, const wxFont& font)
    {
        text->SetFont(font);
        // GTK still has the size for the old font here
        wxSize size = text->GetBestSize();
        size.IncTo(text->GetTextExtent(text->GetLabelText()));
        text->SetMinSize(size);
    }

    // A choice of the wizard: a picture, a name in bold and a short line that says what it is for. It is a real
    // button, for the keyboard and for screen readers, that shows a drawing of itself for each of its states.
    class WizardButton : public wxBitmapButton
    {
    public:
        // Without a colour it is plain, like a button of the system.
        WizardButton(wxWindow* parent, const wxString& icon, const wxString& name, const wxString& note, const wxColour& colour, const wxString& badge) :
            wxBitmapButton(parent, wxID_ANY, wxBitmapBundle(), wxDefaultPosition, wxDefaultSize, wxBORDER_NONE | wxBU_EXACTFIT),
            _picture(wxArtProvider::GetBitmapBundle(icon, wxART_BUTTON)),
            _name(name),
            _note(note),
            _badge(badge),
            _colour(colour)
        {
            const wxString words = name + "\n" + note + (badge.empty() ? badge : "\n" + badge);
            SetLabel(words); // not shown
            NameForScreenReaders(this, words);
#ifdef __WXGTK__
            GTKApplyCssStyle("* { background: none; border: none; box-shadow: none; outline: none; padding: 0; min-width: 0; min-height: 0; }");
#endif
            EnableVisibleFocus(false); // the drawing has a frame for it
            InvalidateBestSize();

            auto redraw = [this](wxEvent& event) {
                // macOS still names this button as the one with the focus while it loses it
                if (event.GetEventType() == wxEVT_SET_FOCUS || event.GetEventType() == wxEVT_KILL_FOCUS) {
                    _focused = event.GetEventType() == wxEVT_SET_FOCUS;
                }
                Draw();
                event.Skip();
            };
            Bind(wxEVT_SIZE, redraw);
            Bind(wxEVT_SET_FOCUS, redraw);
            Bind(wxEVT_KILL_FOCUS, redraw);
            Bind(wxEVT_SYS_COLOUR_CHANGED, redraw);
            Bind(wxEVT_DPI_CHANGED, redraw);
        }

        static constexpr int MARGIN = 4; // room for the frame of the keyboard focus

#ifdef __WXMSW__
        // For Enter, Windows looks up the default button by its id. It does not find one that wx gave a negative id
        // (wxID_ANY), and then sends the command even when the button is switched off.
        bool MSWCommand(WXUINT param, WXWORD id) override
        {
            return IsEnabled() && wxBitmapButton::MSWCommand(param, id);
        }
#endif

    protected:
        wxSize DoGetBestSize() const override
        {
            wxInfoDC dc(const_cast<WizardButton*>(this));
            const Text text = LayOut(dc, FromDIP(WIDTH));
            return wxSize(std::max(FromDIP(WIDTH), text.right), std::max(FromDIP(58), text.nameSize.y + text.noteSize.y + FromDIP(16)) + FromDIP(2 * MARGIN));
        }

    private:
        static constexpr int WIDTH = 394;

        struct Text
        {
            wxString name;
            wxString note;
            wxSize nameSize;
            wxSize noteSize;
            wxSize badgeSize;
            int right; // where the button must end to have room for it
        };

        wxFont NameFont() const { return GetFont().Bold().Scaled(1.15f); }
        wxFont BadgeFont() const { return GetFont().Bold().Scaled(0.92f); }

        // Puts the words on as many lines as they need in a button of this width.
        Text LayOut(wxReadOnlyDC& dc, int width) const
        {
            Text text;
            int right = FromDIP(MARGIN + 12);
            if (!_badge.empty()) {
                dc.SetFont(BadgeFont());
                text.badgeSize = dc.GetTextExtent(_badge) + FromDIP(wxSize(18, 5));
                right += text.badgeSize.x + FromDIP(8);
            }
            const int left = FromDIP(MARGIN + 86);
            auto fold = [&](const wxString& words, const wxFont& font, wxSize& size) {
                dc.SetFont(font);
                wxString lines, line;
                for (const wxString& word : wxSplit(words, ' ', '\0')) {
                    const wxString longer = line.empty() ? word : line + " " + word;
                    if (line.empty() || dc.GetTextExtent(longer).x <= width - left - right) {
                        line = longer;
                    } else {
                        lines += line + "\n";
                        line = word;
                    }
                }
                lines += line;
                size = dc.GetMultiLineTextExtent(lines);
                return lines;
            };
            text.name = fold(_name, NameFont(), text.nameSize);
            text.note = fold(_note, GetFont(), text.noteSize);
            text.right = left + std::max(text.nameSize.x, text.noteSize.x) + right;
            return text;
        }

        void Draw()
        {
            if (GetClientSize().x < FromDIP(WIDTH) / 2) {
                return; // before the first layout
            }
#ifdef __WXMSW__
            // Windows fills the corners, and the page of a notebook has a colour of its own
            if (const auto* book = dynamic_cast<wxNotebook*>(GetGrandParent()); book != nullptr) {
                SetBackgroundColour(book->GetThemeBackgroundColour());
            }
#endif
            SetBitmapLabel(DrawState(State_Normal));
            SetBitmapCurrent(DrawState(State_Current));
            SetBitmapPressed(DrawState(State_Pressed));
        }

        bool ShowsFocus() const
        {
            // On macOS no button can have the focus without the system setting for keyboard navigation. Return still
            // presses the default one.
            const auto* window = dynamic_cast<wxTopLevelWindow*>(wxGetTopLevelParent(const_cast<WizardButton*>(this)));
            return _focused || (!AcceptsFocus() && window != nullptr && window->GetDefaultItem() == this);
        }

        wxBitmap DrawState(State state) const
        {
            const wxColour window = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
            const wxColour text = _colour.IsOk() ? *wxWHITE : wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
            const bool dark = IsDarkMode();
            const int step = state == State_Pressed ? 2 : state == State_Current ? 1 : 0;
            const wxColour fill = _colour.IsOk() ? _colour.ChangeLightness(100 - 9 * step) : window.ChangeLightness(dark ? 110 + 5 * step : 100 - 5 * step);
            const wxColour edge = _colour.IsOk() ? fill : window.ChangeLightness(dark ? 135 : 77);

            // The bitmap says its scale, and its size is a whole one at 100 %: then no system scales it again
            const double scale = ToPhys(FromDIP(96)) / 96.0;
            const wxSize size = FromDIP(ToDIP(GetClientSize()));
            const wxSize pixels = ToPhys(size);
            wxImage image(pixels);
            image.InitAlpha();
            std::fill_n(image.GetAlpha(), pixels.x * pixels.y, 0);
            {
                wxGraphicsContext* gc = wxGraphicsContext::Create(image);
#ifdef __WXMSW__
                // Text in a picture has the scaling of the main screen; this window can be on another one
                wxDouble dpi = 0;
                gc->GetDPI(nullptr, &dpi);
                gc->SetContentScaleFactor(GetDPI().y / dpi);
#endif
                gc->EnableOffset(false); // the numbers below are the exact edges
                gc->Scale(double(pixels.x) / size.x, double(pixels.y) / size.y);
                wxGCDC dc(gc);
                const wxRect plate = wxRect(size).Deflate(FromDIP(MARGIN));
                if (ShowsFocus()) {
                    const int width = FromDIP(2);
                    gc->SetPen(wxPen(wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT), width));
                    gc->SetBrush(*wxTRANSPARENT_BRUSH);
                    gc->DrawRoundedRectangle(width / 2.0, width / 2.0, size.x - width, size.y - width, FromDIP(12));
                }
                const int width = FromDIP(1);
                gc->SetPen(wxPen(edge, width));
                gc->SetBrush(wxBrush(fill));
                gc->DrawRoundedRectangle(plate.x + width / 2.0, plate.y + width / 2.0, plate.width - width, plate.height - width, FromDIP(9));

                const wxSize picture = FromDIP(wxSize(64, 48));
                gc->DrawBitmap(_picture.GetBitmap(ToPhys(picture)), plate.x + FromDIP(10), plate.y + (plate.height - picture.y) / 2, picture.x, picture.y);

                const Text words = LayOut(dc, size.x);
                wxRect rect(wxPoint(plate.x + FromDIP(86), plate.y + (plate.height - words.nameSize.y - words.noteSize.y) / 2), words.nameSize);
                dc.SetTextForeground(text);
                dc.SetFont(NameFont());
                dc.DrawLabel(words.name, rect);
                rect = wxRect(rect.GetBottomLeft() + wxPoint(0, 1), words.noteSize);
                dc.SetFont(GetFont());
                dc.DrawLabel(words.note, rect);

                if (!_badge.empty()) {
                    const wxRect badge = wxRect(wxPoint(plate.GetRight() + 1 - FromDIP(12) - words.badgeSize.x, plate.y), words.badgeSize).CentreIn(plate, wxVERTICAL);
                    gc->SetPen(*wxTRANSPARENT_PEN);
                    gc->SetBrush(*wxWHITE_BRUSH);
                    gc->DrawRoundedRectangle(badge.x, badge.y, badge.width, badge.height, badge.height / 2.0);
                    dc.SetTextForeground(wxColour(0x22, 0x22, 0x22));
                    dc.SetFont(BadgeFont());
                    dc.DrawLabel(_badge, badge, wxALIGN_CENTER);
                }
            }
            wxBitmap bitmap(image, 32, scale);
            bitmap.SetScaleFactor(scale); // on Windows the line above ignores it
            return bitmap;
        }

        wxBitmapBundle _picture;
        wxString _name;
        wxString _note;
        wxString _badge;
        wxColour _colour;
        bool _focused = false;
    };
}

SeqSettingsDialog::SeqSettingsDialog(wxWindow* parent, SequenceFile* file_to_handle_, SequenceElements *se, const std::list<std::string>& media_dirs, const wxString& warning, const wxString& defaultView, bool wizard_active_, const std::string& media, uint32_t durationMS) :
    xml_file(file_to_handle_),
    sequenceElements(se),
    media_directories(media_dirs),
    selected_view("All Models"),
    xLightsParent((xLightsFrame*)parent),
    selected_branch_index(-1),
    wizard_active(wizard_active_)
{
    _plog = nullptr;
    Button_WizardDone = nullptr;
    Button_QuickStart = nullptr;

    //(*Initialize(SeqSettingsDialog)
    wxFlexGridSizer* FlexGridSizer10;
    wxFlexGridSizer* FlexGridSizer11;
    wxFlexGridSizer* FlexGridSizer12;
    wxFlexGridSizer* FlexGridSizer13;
    wxFlexGridSizer* FlexGridSizer14;
    wxFlexGridSizer* FlexGridSizer15;
    wxFlexGridSizer* FlexGridSizer16;
    wxFlexGridSizer* FlexGridSizer1;
    wxFlexGridSizer* FlexGridSizer2;
    wxFlexGridSizer* FlexGridSizer3;
    wxFlexGridSizer* FlexGridSizer4;
    wxFlexGridSizer* FlexGridSizer5;
    wxFlexGridSizer* FlexGridSizer6;
    wxFlexGridSizer* FlexGridSizer7;
    wxFlexGridSizer* FlexGridSizer8;
    wxFlexGridSizer* FlexGridSizer9;
    wxFlexGridSizer* FlexGridSizer_Timing_Grid;
    wxBoxSizer* BoxSizer_ImportedFrom;
    wxBoxSizer* BoxSizer_ImportedFromButtons;
    wxFlexGridSizer* FlexGridSizer_Timing_Page;
    wxGridBagSizer* GridBagSizer1;
    wxStaticText* StaticText2;
    wxStaticText* StaticText_Xml_Seq_Timing;

    Create(parent, wxID_ANY, _("Sequence Settings"), wxDefaultPosition, wxDefaultSize, wxCAPTION|wxSYSTEM_MENU|wxBORDER_STATIC, _T("wxID_ANY"));
    FlexGridSizer1 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer1->AddGrowableRow(0);
    Notebook_Seq_Settings = new wxNotebook(this, ID_NOTEBOOK_Seq_Settings, wxDefaultPosition, wxDefaultSize, 0, _T("ID_NOTEBOOK_Seq_Settings"));
    PanelInfo = new wxPanel(Notebook_Seq_Settings, ID_PANEL3, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL3"));
    FlexGridSizer4 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer4->AddGrowableCol(0);
    GridBagSizer1 = new wxGridBagSizer(0, 0);
    StaticText_File = new wxStaticText(PanelInfo, ID_STATICTEXT_File, _("Filename:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_File"));
    GridBagSizer1->Add(StaticText_File, wxGBPosition(0, 0), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    StaticText_Filename = new wxStaticText(PanelInfo, ID_STATICTEXT_Filename, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE, _T("ID_STATICTEXT_Filename"));
    GridBagSizer1->Add(StaticText_Filename, wxGBPosition(0, 1), wxGBSpan(1, 4), wxALL|wxEXPAND, 5);
    StaticText_XML_Type_Version = new wxStaticText(PanelInfo, ID_STATICTEXT_XML_Type_Version, _("XML Version:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_XML_Type_Version"));
    GridBagSizer1->Add(StaticText_XML_Type_Version, wxGBPosition(1, 0), wxDefaultSpan, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    StaticText_XML_Version = new wxStaticText(PanelInfo, ID_STATICTEXT_XML_Version, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelInfo,wxSize(50,-1)), 0, _T("ID_STATICTEXT_XML_Version"));
    GridBagSizer1->Add(StaticText_XML_Version, wxGBPosition(1, 1), wxDefaultSpan, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    wxSize __SpacerSize_1 = wxDLG_UNIT(PanelInfo,wxSize(25,-1));
    GridBagSizer1->Add(__SpacerSize_1.GetWidth(),__SpacerSize_1.GetHeight(),1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL|wxFIXED_MINSIZE, 5);
    StaticText_Num_Models_Label = new wxStaticText(PanelInfo, ID_STATICTEXT_Num_Models_Label, _("Models:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Num_Models_Label"));
    GridBagSizer1->Add(StaticText_Num_Models_Label, wxGBPosition(1, 3), wxDefaultSpan, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    StaticText_Num_Models = new wxStaticText(PanelInfo, ID_STATICTEXT_Num_Models, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelInfo,wxSize(50,-1)), 0, _T("ID_STATICTEXT_Num_Models"));
    GridBagSizer1->Add(StaticText_Num_Models, wxGBPosition(1, 4), wxDefaultSpan, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer4->Add(GridBagSizer1, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer5 = new wxFlexGridSizer(0, 3, 0, 0);
    StaticText_Xml_Seq_Type = new wxStaticText(PanelInfo, ID_STATICTEXT_Xml_Seq_Type, _("Sequence Type:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Seq_Type"));
    FlexGridSizer5->Add(StaticText_Xml_Seq_Type, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Choice_Xml_Seq_Type = new wxChoice(PanelInfo, ID_CHOICE_Xml_Seq_Type, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE_Xml_Seq_Type"));
    Choice_Xml_Seq_Type->Append(_("Media"));
    Choice_Xml_Seq_Type->Append(_("Animation"));
    Choice_Xml_Seq_Type->Append(_("Effect"));
    FlexGridSizer5->Add(Choice_Xml_Seq_Type, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer4->Add(FlexGridSizer5, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer10 = new wxFlexGridSizer(0, 5, 0, 0);
    FlexGridSizer10->AddGrowableCol(1);
    StaticText_Xml_MediaFile = new wxStaticText(PanelInfo, ID_STATICTEXT_Xml_MediaFile, _("Media:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_MediaFile"));
    FlexGridSizer10->Add(StaticText_Xml_MediaFile, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Xml_Media_File = new wxTextCtrl(PanelInfo, ID_TEXTCTRL_Xml_Media_File, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_READONLY, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Media_File"));
    FlexGridSizer10->Add(TextCtrl_Xml_Media_File, 1, wxALL|wxEXPAND, 5);
    BitmapButton_Xml_Media_File = new wxBitmapButton(PanelInfo, ID_BITMAPBUTTON_Xml_Media_File, wxArtProvider::GetBitmapBundle("wxART_CDROM",wxART_BUTTON), wxDefaultPosition, wxDefaultSize, wxBU_AUTODRAW, wxDefaultValidator, _T("ID_BITMAPBUTTON_Xml_Media_File"));
    BitmapButton_Xml_Media_File->Disable();
    BitmapButton_Xml_Media_File->SetToolTip(_("Choose the media file"));
    FlexGridSizer10->Add(BitmapButton_Xml_Media_File, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    StaticText3 = new wxStaticText(PanelInfo, ID_STATICTEXT2, _("Add Before (ms):"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT2"));
    FlexGridSizer10->Add(StaticText3, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    StaticText4 = new wxStaticText(PanelInfo, ID_STATICTEXT3, _("Add After (ms):"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT3"));
    FlexGridSizer10->Add(StaticText4, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    StaticText1 = new wxStaticText(PanelInfo, ID_STATICTEXT1, _("Hash:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT1"));
    FlexGridSizer10->Add(StaticText1, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Hash = new wxTextCtrl(PanelInfo, ID_TEXTCTRL1, _("N/A"), wxDefaultPosition, wxDefaultSize, wxTE_READONLY, wxDefaultValidator, _T("ID_TEXTCTRL1"));
    FlexGridSizer10->Add(TextCtrl_Hash, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer10->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Premilliseconds = new wxTextCtrl(PanelInfo, ID_TEXTCTRL2, _T("0"), wxDefaultPosition, wxDLG_UNIT(PanelInfo,wxSize(50,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL2"));
    TextCtrl_Premilliseconds->SetMaxLength(6);
    TextCtrl_Premilliseconds->SetToolTip(_("Milliseconds of silence to add before the music. A negative number cuts that much off the start."));
    FlexGridSizer10->Add(TextCtrl_Premilliseconds, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Postmilliseconds = new wxTextCtrl(PanelInfo, ID_TEXTCTRL3, _T("0"), wxDefaultPosition, wxDLG_UNIT(PanelInfo,wxSize(50,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL3"));
    TextCtrl_Postmilliseconds->SetMaxLength(6);
    TextCtrl_Postmilliseconds->SetToolTip(_("Milliseconds of silence to add after the music. A negative number cuts that much off the end."));
    FlexGridSizer10->Add(TextCtrl_Postmilliseconds, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer10->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Download = new wxButton(PanelInfo, ID_BUTTON1, _("Download Sequence and Lyrics"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON1"));
    FlexGridSizer10->Add(Button_Download, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer10->Add(-1,-1,1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer16 = new wxFlexGridSizer(0, 2, 0, 0);
    Button_AddMilliseconds = new wxButton(PanelInfo, ID_BUTTON_AddMilliseconds, _("Adjust Milliseconds"), wxDefaultPosition, wxDLG_UNIT(PanelInfo,wxSize(80,-1)), 0, wxDefaultValidator, _T("ID_BUTTON_AddMilliseconds"));
    FlexGridSizer16->Add(Button_AddMilliseconds, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer10->Add(FlexGridSizer16, 1, wxLEFT, 5);
    FlexGridSizer4->Add(FlexGridSizer10, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer6 = new wxFlexGridSizer(0, 4, 0, 0);
    StaticText_Xml_Total_Length = new wxStaticText(PanelInfo, ID_STATICTEXT_Xml_Total_Length, _("Sequence Duration (seconds):"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Total_Length"));
    FlexGridSizer6->Add(StaticText_Xml_Total_Length, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Xml_Seq_Duration = new wxTextCtrl(PanelInfo, ID_TEXTCTRL_Xml_Seq_Duration, wxEmptyString, wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Seq_Duration"));
    TextCtrl_Xml_Seq_Duration->SetMinSize(wxDLG_UNIT(PanelInfo,wxSize(50,-1)));
    FlexGridSizer6->Add(TextCtrl_Xml_Seq_Duration, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_SetDefaultDuration = new wxButton(PanelInfo, ID_BUTTON_SetDefaultDuration, _("Set Default"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SetDefaultDuration"));
    Button_SetDefaultDuration->SetToolTip(_("Save current duration as the default for new sequences"));
    FlexGridSizer6->Add(Button_SetDefaultDuration, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    CheckBox_Overwrite_Tags = new wxCheckBox(PanelInfo, ID_CHECKBOX_Overwrite_Tags, _("Overwrite Media Tags"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX_Overwrite_Tags"));
    CheckBox_Overwrite_Tags->SetValue(false);
    CheckBox_Overwrite_Tags->SetToolTip(_("When you choose a media file, replace the song, artist and album with the ones stored in it"));
    FlexGridSizer6->Add(CheckBox_Overwrite_Tags, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer4->Add(FlexGridSizer6, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer3 = new wxFlexGridSizer(0, 4, 0, 0);
    StaticText_Xml_Seq_Timing = new wxStaticText(PanelInfo, wxID_ANY, _("Sequence Timing:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
    FlexGridSizer3->Add(StaticText_Xml_Seq_Timing, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_SeqTiming = new wxTextCtrl(PanelInfo, ID_TEXTCTRL_SeqTiming, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_READONLY, wxDefaultValidator, _T("ID_TEXTCTRL_SeqTiming"));
    TextCtrl_SeqTiming->SetMinSize(wxDLG_UNIT(PanelInfo,wxSize(65,-1)));
    FlexGridSizer3->Add(TextCtrl_SeqTiming, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_ModifyTiming = new wxButton(PanelInfo, ID_BUTTON_ModifyTiming, _("Change..."), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_ModifyTiming"));
    Button_ModifyTiming->SetToolTip(_("Change the frame interval"));
    FlexGridSizer3->Add(Button_ModifyTiming, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_SetDefaultTiming = new wxButton(PanelInfo, ID_BUTTON_SetDefaultTiming, _("Set Default"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_SetDefaultTiming"));
    Button_SetDefaultTiming->SetToolTip(_("Save current timing as the default for new sequences"));
    FlexGridSizer3->Add(Button_SetDefaultTiming, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer4->Add(FlexGridSizer3, 1, wxALL|wxEXPAND, 5);
    BlendingCheckBox = new wxCheckBox(PanelInfo, ID_CHECKBOX1, _("Allow Blending Between Models"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_CHECKBOX1"));
    BlendingCheckBox->SetValue(false);
    FlexGridSizer4->Add(BlendingCheckBox, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 10);
    PanelInfo->SetSizer(FlexGridSizer4);
    PanelMetaData = new wxPanel(Notebook_Seq_Settings, ID_PANEL1, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL1"));
    FlexGridSizer_Timing_Page = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer_Timing_Page->AddGrowableCol(1);
    FlexGridSizer_Timing_Page->AddGrowableRow(7);
    StaticText_Xml_Author = new wxStaticText(PanelMetaData, ID_STATICTEXT_Xml_Author, _("Author:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Author"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_Author, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Xml_Author = new wxTextCtrl(PanelMetaData, ID_TEXTCTRL_Xml_Author, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Author"));
    FlexGridSizer_Timing_Page->Add(TextCtrl_Xml_Author, 1, wxALL|wxEXPAND, 5);
    StaticText_Xml_Author_Email = new wxStaticText(PanelMetaData, ID_STATICTEXT_Xml_Author_Email, _("Email:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Author_Email"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_Author_Email, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer13 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer13->AddGrowableCol(0);
    TextCtrl_Xml_Author_Email = new wxTextCtrl(PanelMetaData, ID_TEXTCTRL_Xml_Author_Email, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Author_Email"));
    FlexGridSizer13->Add(TextCtrl_Xml_Author_Email, 1, wxALL|wxEXPAND, 5);
    Button_EmailSend = new wxButton(PanelMetaData, ID_BUTTON4, _("Send"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON4"));
    FlexGridSizer13->Add(Button_EmailSend, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer_Timing_Page->Add(FlexGridSizer13, 1, wxEXPAND, 0);
    StaticText_Xml_Website = new wxStaticText(PanelMetaData, ID_STATICTEXT_Xml_Website, _("Website:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Website"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_Website, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer14 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer14->AddGrowableCol(0);
    TextCtrl_Xml_Website = new wxTextCtrl(PanelMetaData, ID_TEXTCTRL_Xml_Website, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Website"));
    FlexGridSizer14->Add(TextCtrl_Xml_Website, 1, wxALL|wxEXPAND, 5);
    Button_WebsiteOpen = new wxButton(PanelMetaData, ID_BUTTON3, _("Open"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON3"));
    FlexGridSizer14->Add(Button_WebsiteOpen, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer_Timing_Page->Add(FlexGridSizer14, 1, wxEXPAND, 0);
    StaticText_Xml_Song = new wxStaticText(PanelMetaData, ID_STATICTEXT_Xml_Song, _("Song:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Song"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_Song, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Xml_Song = new wxTextCtrl(PanelMetaData, ID_TEXTCTRL_Xml_Song, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Song"));
    FlexGridSizer_Timing_Page->Add(TextCtrl_Xml_Song, 1, wxALL|wxEXPAND, 5);
    StaticText_Xml_Artist = new wxStaticText(PanelMetaData, ID_STATICTEXT_Xml_Artist, _("Artist:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Artist"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_Artist, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Xml_Artist = new wxTextCtrl(PanelMetaData, ID_TEXTCTRL_Xml_Artist, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Artist"));
    FlexGridSizer_Timing_Page->Add(TextCtrl_Xml_Artist, 1, wxALL|wxEXPAND, 5);
    StaticText_Xml_Album = new wxStaticText(PanelMetaData, ID_STATICTEXT_Xml_Album, _("Album:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Album"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_Album, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    TextCtrl_Xml_Album = new wxTextCtrl(PanelMetaData, ID_TEXTCTRL_Xml_Album, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Album"));
    FlexGridSizer_Timing_Page->Add(TextCtrl_Xml_Album, 1, wxALL|wxEXPAND, 5);
    StaticText_Xml_Music_Url = new wxStaticText(PanelMetaData, ID_STATICTEXT_Xml_Music_Url, _("Music URL:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Music_Url"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_Music_Url, 1, wxALL|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer15 = new wxFlexGridSizer(0, 2, 0, 0);
    FlexGridSizer15->AddGrowableCol(0);
    TextCtrl_Xml_Music_Url = new wxTextCtrl(PanelMetaData, ID_TEXTCTRL_Xml_Music_Url, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,-1)), 0, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Music_Url"));
    FlexGridSizer15->Add(TextCtrl_Xml_Music_Url, 1, wxALL|wxEXPAND, 5);
    Button_MusicOpen = new wxButton(PanelMetaData, ID_BUTTON2, _("Open"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON2"));
    FlexGridSizer15->Add(Button_MusicOpen, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer_Timing_Page->Add(FlexGridSizer15, 1, wxEXPAND, 0);
    StaticText_Xml_Comment = new wxStaticText(PanelMetaData, ID_STATICTEXT_Xml_Comment, _("Comment:"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Xml_Comment"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_Comment, 1, wxALL|wxALIGN_RIGHT|wxALIGN_TOP, 5);
    TextCtrl_Xml_Comment = new wxTextCtrl(PanelMetaData, ID_TEXTCTRL_Xml_Comment, wxEmptyString, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,-1)), wxTE_MULTILINE, wxDefaultValidator, _T("ID_TEXTCTRL_Xml_Comment"));
    FlexGridSizer_Timing_Page->Add(TextCtrl_Xml_Comment, 1, wxALL|wxEXPAND, 5);
    StaticText_Xml_ImportedFrom = new wxStaticText(PanelMetaData, wxID_ANY, _("Imported From:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
    FlexGridSizer_Timing_Page->Add(StaticText_Xml_ImportedFrom, 1, wxALL|wxALIGN_RIGHT|wxALIGN_TOP, 5);
    BoxSizer_ImportedFrom = new wxBoxSizer(wxHORIZONTAL);
    ListBox_Xml_ImportedFrom = new wxListBox(PanelMetaData, ID_LISTBOX_ImportedFrom, wxDefaultPosition, wxDLG_UNIT(PanelMetaData,wxSize(150,40)), 0, 0, wxLB_SINGLE|wxLB_HSCROLL, wxDefaultValidator, _T("ID_LISTBOX_ImportedFrom"));
    ListBox_Xml_ImportedFrom->SetToolTip(_("Sequences effects were imported from, most recent first"));
    BoxSizer_ImportedFrom->Add(ListBox_Xml_ImportedFrom, 1, wxRIGHT|wxEXPAND, 5);
    BoxSizer_ImportedFromButtons = new wxBoxSizer(wxVERTICAL);
    Button_ImportedFrom_Add = new wxButton(PanelMetaData, ID_BUTTON_ImportedFrom_Add, _("Add"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_ImportedFrom_Add"));
    BoxSizer_ImportedFromButtons->Add(Button_ImportedFrom_Add, 0, wxBOTTOM|wxEXPAND, 2);
    Button_ImportedFrom_Remove = new wxButton(PanelMetaData, ID_BUTTON_ImportedFrom_Remove, _("Remove"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_ImportedFrom_Remove"));
    BoxSizer_ImportedFromButtons->Add(Button_ImportedFrom_Remove, 0, wxBOTTOM|wxEXPAND, 2);
    Button_ImportedFrom_Change = new wxButton(PanelMetaData, ID_BUTTON_ImportedFrom_Change, _("Change File"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_ImportedFrom_Change"));
    BoxSizer_ImportedFromButtons->Add(Button_ImportedFrom_Change, 0, wxEXPAND, 0);
    BoxSizer_ImportedFrom->Add(BoxSizer_ImportedFromButtons, 0, wxALIGN_TOP, 0);
    FlexGridSizer_Timing_Page->Add(BoxSizer_ImportedFrom, 1, wxALL|wxEXPAND, 5);
    PanelMetaData->SetSizer(FlexGridSizer_Timing_Page);
    PanelTimings = new wxPanel(Notebook_Seq_Settings, ID_PANEL2, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL2"));
    FlexGridSizer8 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer8->AddGrowableCol(0);
    FlexGridSizer8->AddGrowableRow(0);
    FlexGridSizer_Timing_Grid = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer_Timing_Grid->AddGrowableCol(0);
    FlexGridSizer_Timing_Grid->AddGrowableRow(0);
    FlexGridSizer8->Add(FlexGridSizer_Timing_Grid, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer2 = new wxFlexGridSizer(0, 2, 0, 0);
    Button_Xml_New_Timing = new wxButton(PanelTimings, ID_BUTTON_Xml_New_Timing, _("New"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Xml_New_Timing"));
    FlexGridSizer2->Add(Button_Xml_New_Timing, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Xml_Import_Timing = new wxButton(PanelTimings, ID_BUTTON_Xml_Import_Timing, _("Import"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Xml_Import_Timing"));
    FlexGridSizer2->Add(Button_Xml_Import_Timing, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer8->Add(FlexGridSizer2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    PanelTimings->SetSizer(FlexGridSizer8);
    Panel_DataLayers = new wxPanel(Notebook_Seq_Settings, ID_PANEL4, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL4"));
    FlexGridSizer9 = new wxFlexGridSizer(0, 1, 0, 0);
    FlexGridSizer9->AddGrowableCol(0);
    FlexGridSizer9->AddGrowableRow(1);
    FlexGridSizer12 = new wxFlexGridSizer(0, 3, 0, 0);
    StaticText2 = new wxStaticText(Panel_DataLayers, wxID_ANY, _("Render Mode:"), wxDefaultPosition, wxDefaultSize, 0, _T("wxID_ANY"));
    FlexGridSizer12->Add(StaticText2, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    RenderModeChoice = new wxChoice(Panel_DataLayers, ID_CHOICE1, wxDefaultPosition, wxDefaultSize, 0, 0, 0, wxDefaultValidator, _T("ID_CHOICE1"));
    RenderModeChoice->SetSelection( RenderModeChoice->Append(_("Erase")) );
    RenderModeChoice->Append(_("Canvas"));
    FlexGridSizer12->Add(RenderModeChoice, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer9->Add(FlexGridSizer12, 1, wxALL|wxALIGN_LEFT|wxALIGN_CENTER_VERTICAL, 5);
    TreeCtrl_Data_Layers = new wxTreeCtrl(Panel_DataLayers, ID_TREECTRL_Data_Layers, wxDefaultPosition, wxDLG_UNIT(Panel_DataLayers,wxSize(300,100)), wxTR_EDIT_LABELS|wxTR_DEFAULT_STYLE, wxDefaultValidator, _T("ID_TREECTRL_Data_Layers"));
    FlexGridSizer9->Add(TreeCtrl_Data_Layers, 1, wxALL|wxEXPAND, 5);
    FlexGridSizer11 = new wxFlexGridSizer(0, 5, 0, 0);
    Button_Layer_Import = new wxButton(Panel_DataLayers, ID_BUTTON_Layer_Import, _("Import"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Layer_Import"));
    FlexGridSizer11->Add(Button_Layer_Import, 1, wxALL|wxEXPAND, 5);
    Button_Layer_Delete = new wxButton(Panel_DataLayers, ID_BUTTON_Layer_Delete, _("Delete"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Layer_Delete"));
    Button_Layer_Delete->Disable();
    FlexGridSizer11->Add(Button_Layer_Delete, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Move_Up = new wxButton(Panel_DataLayers, ID_BUTTON_Move_Up, _("Move Up"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Move_Up"));
    Button_Move_Up->Disable();
    FlexGridSizer11->Add(Button_Move_Up, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Move_Down = new wxButton(Panel_DataLayers, ID_BUTTON_Move_Down, _("Move Down"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Move_Down"));
    Button_Move_Down->Disable();
    FlexGridSizer11->Add(Button_Move_Down, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Reimport = new wxButton(Panel_DataLayers, ID_BUTTON_Reimport, _("Re-Import"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Reimport"));
    Button_Reimport->Disable();
    FlexGridSizer11->Add(Button_Reimport, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer9->Add(FlexGridSizer11, 1, wxALL|wxALIGN_CENTER_HORIZONTAL, 5);
    Panel_DataLayers->SetSizer(FlexGridSizer9);
    Notebook_Seq_Settings->AddPage(PanelInfo, _("Info / Media"), false);
    Notebook_Seq_Settings->AddPage(PanelMetaData, _("Meta Data"), false);
    Notebook_Seq_Settings->AddPage(PanelTimings, _("Timings"), false);
    Notebook_Seq_Settings->AddPage(Panel_DataLayers, _("Data Layers"), false);
    FlexGridSizer1->Add(Notebook_Seq_Settings, 1, wxTOP|wxLEFT|wxRIGHT|wxEXPAND, 5);
    StaticText_Warning = new wxStaticText(this, ID_STATICTEXT_Warning, _("Show Warning Here"), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Warning"));
    StaticText_Warning->Hide();
    StaticText_Warning->SetForegroundColour(wxColour(255,0,0));
    wxFont StaticText_WarningFont(wxDEFAULT,wxFONTFAMILY_DEFAULT,wxFONTSTYLE_NORMAL,wxFONTWEIGHT_BOLD,false,wxEmptyString,wxFONTENCODING_DEFAULT);
    StaticText_Warning->SetFont(StaticText_WarningFont);
    FlexGridSizer1->Add(StaticText_Warning, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    StaticText_Warn_No_Media = new wxStaticText(this, ID_STATICTEXT_Warn_No_Media, _("Choose a media file, or change the sequence type to Animation."), wxDefaultPosition, wxDefaultSize, 0, _T("ID_STATICTEXT_Warn_No_Media"));
    StaticText_Warn_No_Media->Hide();
    StaticText_Warn_No_Media->SetForegroundColour(wxColour(255,0,0));
    wxFont StaticText_Warn_No_MediaFont(wxDEFAULT,wxFONTFAMILY_DEFAULT,wxFONTSTYLE_NORMAL,wxFONTWEIGHT_BOLD,false,wxEmptyString,wxFONTENCODING_DEFAULT);
    StaticText_Warn_No_Media->SetFont(StaticText_Warn_No_MediaFont);
    FlexGridSizer1->Add(StaticText_Warn_No_Media, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer7 = new wxFlexGridSizer(0, 2, 0, 0);
    Button_Cancel = new wxButton(this, ID_BUTTON_CANCEL, _("Don\'t Create Sequence"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_CANCEL"));
    Button_Cancel->Hide();
    FlexGridSizer7->Add(Button_Cancel, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    Button_Close = new wxButton(this, ID_BUTTON_Close, _("Done"), wxDefaultPosition, wxDefaultSize, 0, wxDefaultValidator, _T("ID_BUTTON_Close"));
    FlexGridSizer7->Add(Button_Close, 1, wxALL|wxALIGN_CENTER_HORIZONTAL|wxALIGN_CENTER_VERTICAL, 5);
    FlexGridSizer1->Add(FlexGridSizer7, 1, wxBOTTOM|wxLEFT|wxALIGN_RIGHT|wxALIGN_CENTER_VERTICAL, 5);
    SetSizer(FlexGridSizer1);
    FlexGridSizer1->SetSizeHints(this);

    Connect(ID_CHOICE_Xml_Seq_Type, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&SeqSettingsDialog::OnChoice_Xml_Seq_TypeSelect);
    Connect(ID_BITMAPBUTTON_Xml_Media_File, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnBitmapButton_Xml_Media_FileClick);
    Connect(ID_BUTTON1, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_DownloadClick);
    Connect(ID_BUTTON_AddMilliseconds, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_AddMillisecondsClick);
    Connect(ID_BUTTON_SetDefaultDuration, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_SetDefaultDurationClick);
    Connect(ID_BUTTON_SetDefaultTiming, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_SetDefaultTimingClick);
    Connect(ID_TEXTCTRL_Xml_Seq_Duration, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_Seq_DurationText);
    Connect(ID_BUTTON_ModifyTiming, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_ModifyTimingClick);
    Connect(ID_CHECKBOX1, wxEVT_COMMAND_CHECKBOX_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnCheckBox1Click);
    Connect(ID_TEXTCTRL_Xml_Author, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_AuthorText);
    Connect(ID_TEXTCTRL_Xml_Author_Email, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_Author_EmailText);
    Connect(ID_BUTTON4, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_EmailSendClick);
    Connect(ID_TEXTCTRL_Xml_Website, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_WebsiteText);
    Connect(ID_BUTTON3, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_WebsiteOpenClick);
    Connect(ID_TEXTCTRL_Xml_Song, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_SongText);
    Connect(ID_TEXTCTRL_Xml_Artist, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_ArtistText);
    Connect(ID_TEXTCTRL_Xml_Album, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_AlbumText);
    Connect(ID_TEXTCTRL_Xml_Music_Url, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_Music_UrlText);
    Connect(ID_BUTTON2, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_MusicOpenClick);
    Connect(ID_TEXTCTRL_Xml_Comment, wxEVT_COMMAND_TEXT_UPDATED, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_CommentText);
    Connect(ID_LISTBOX_ImportedFrom, wxEVT_COMMAND_LISTBOX_SELECTED, (wxObjectEventFunction)&SeqSettingsDialog::OnListBox_ImportedFromSelect);
    Connect(ID_LISTBOX_ImportedFrom, wxEVT_COMMAND_LISTBOX_DOUBLECLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnListBox_ImportedFromDClick);
    Connect(ID_BUTTON_ImportedFrom_Add, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_ImportedFrom_AddClick);
    Connect(ID_BUTTON_ImportedFrom_Change, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_ImportedFrom_ChangeClick);
    Connect(ID_BUTTON_ImportedFrom_Remove, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_ImportedFrom_RemoveClick);
    Connect(ID_BUTTON_Xml_New_Timing, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_Xml_New_TimingClick);
    Connect(ID_BUTTON_Xml_Import_Timing, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_Xml_Import_TimingClick);
    Connect(ID_CHOICE1, wxEVT_COMMAND_CHOICE_SELECTED, (wxObjectEventFunction)&SeqSettingsDialog::OnRenderModeChoiceSelect);
    Connect(ID_TREECTRL_Data_Layers, wxEVT_COMMAND_TREE_BEGIN_DRAG, (wxObjectEventFunction)&SeqSettingsDialog::OnTreeCtrl_Data_LayersBeginDrag);
    Connect(ID_TREECTRL_Data_Layers, wxEVT_COMMAND_TREE_BEGIN_LABEL_EDIT, (wxObjectEventFunction)&SeqSettingsDialog::OnTreeCtrl_Data_LayersBeginLabelEdit);
    Connect(ID_TREECTRL_Data_Layers, wxEVT_COMMAND_TREE_END_LABEL_EDIT, (wxObjectEventFunction)&SeqSettingsDialog::OnTreeCtrl_Data_LayersEndLabelEdit);
    Connect(ID_TREECTRL_Data_Layers, wxEVT_COMMAND_TREE_SEL_CHANGED, (wxObjectEventFunction)&SeqSettingsDialog::OnTreeCtrl_Data_LayersSelectionChanged);
    Connect(ID_BUTTON_Layer_Import, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_Layer_ImportClick);
    Connect(ID_BUTTON_Layer_Delete, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_Layer_DeleteClick);
    Connect(ID_BUTTON_Move_Up, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_Move_UpClick);
    Connect(ID_BUTTON_Move_Down, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_Move_DownClick);
    Connect(ID_BUTTON_Reimport, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_ReimportClick);
    Connect(ID_BUTTON_CANCEL, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_CancelClick);
    Connect(ID_BUTTON_Close, wxEVT_COMMAND_BUTTON_CLICKED, (wxObjectEventFunction)&SeqSettingsDialog::OnButton_CloseClick);
    //*)

    StaticText_Warning->SetForegroundColour(RedOrLightRed());
    StaticText_Warn_No_Media->SetForegroundColour(RedOrLightRed());

    StaticText_DurationProblem = new wxStaticText(PanelInfo, wxID_ANY, wxEmptyString);
    StaticText_DurationProblem->SetForegroundColour(RedOrLightRed());
    StaticText_DurationProblem->Hide();
    FlexGridSizer4->Insert(4, StaticText_DurationProblem, 0, wxLEFT | wxRIGHT | wxEXPAND, 10);

    for (wxWindow* window : std::initializer_list<wxWindow*>{ this, PanelInfo, PanelMetaData, PanelTimings, Panel_DataLayers }) {
        TimingDialogLayout::ScaleBorders(window->GetSizer(), this);
    }

    if (!wizard_active) {
        Panel_ManageMedia = new ManageMediaPanel(Notebook_Seq_Settings,
                                             sequenceElements ? &sequenceElements->GetSequenceMedia() : nullptr,
                                             sequenceElements,
                                             xLightsParent ? xLightsParent->GetShowDirectory() : std::string{},
                                             xLightsParent);
        Notebook_Seq_Settings->InsertPage(3, Panel_ManageMedia, _("Media"), false);
        Panel_SequenceFaces = new SequenceFacesPanel(Notebook_Seq_Settings,
                                             sequenceElements,
                                             xLightsParent ? xLightsParent->GetShowDirectory() : std::string{},
                                             xLightsParent);
        Notebook_Seq_Settings->InsertPage(4, Panel_SequenceFaces, _("Faces"), false);
        GetSizer()->SetSizeHints(this);
    }

    // Audio Tracks tab — added programmatically (not wxSmith-generated), only in non-wizard mode
    if (!wizard_active) {
        PanelAudio = new wxPanel(Notebook_Seq_Settings, ID_PANEL_Audio, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL);
        wxFlexGridSizer* audioSizer = new wxFlexGridSizer(0, 1, 0, 0);
        audioSizer->AddGrowableCol(0);
        audioSizer->AddGrowableRow(0);

        ListCtrl_AudioTracks = new wxListCtrl(PanelAudio, ID_LISTCTRL_AudioTracks,
                                              wxDefaultPosition, wxDLG_UNIT(PanelAudio, wxSize(400, 120)),
                                              wxLC_REPORT | wxLC_SINGLE_SEL | wxBORDER_SIMPLE);
        ListCtrl_AudioTracks->AppendColumn(_("Track"), wxLIST_FORMAT_LEFT, wxDLG_UNIT(PanelAudio, wxSize(80, -1)).GetWidth());
        ListCtrl_AudioTracks->AppendColumn(_("File"), wxLIST_FORMAT_LEFT, wxDLG_UNIT(PanelAudio, wxSize(280, -1)).GetWidth());
        audioSizer->Add(ListCtrl_AudioTracks, 1, wxALL | wxEXPAND, 5);
        ListCtrl_AudioTracks->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
            const int room = ListCtrl_AudioTracks->GetClientSize().x - ListCtrl_AudioTracks->GetColumnWidth(0);
            ListCtrl_AudioTracks->SetColumnWidth(1, std::max(room, FromDIP(300)));
            event.Skip();
        });

        wxFlexGridSizer* audioBtnSizer = new wxFlexGridSizer(0, 4, 0, 0);
        Button_AudioAdd = new wxButton(PanelAudio, ID_BUTTON_AudioAdd, _("Add"));
        Button_AudioRemove = new wxButton(PanelAudio, ID_BUTTON_AudioRemove, _("Remove"));
        Button_AudioRemove->Disable();
        Button_AudioChangeFile = new wxButton(PanelAudio, ID_BUTTON_AudioChangeFile, _("Change File"));
        Button_AudioChangeFile->Disable();
        Button_AudioEditShortname = new wxButton(PanelAudio, ID_BUTTON_AudioEditShortname, _("Edit Name"));
        Button_AudioEditShortname->Disable();
        audioBtnSizer->Add(Button_AudioAdd, 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);
        audioBtnSizer->Add(Button_AudioRemove, 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);
        audioBtnSizer->Add(Button_AudioChangeFile, 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);
        audioBtnSizer->Add(Button_AudioEditShortname, 0, wxALL | wxALIGN_CENTER_VERTICAL, 5);
        audioSizer->Add(audioBtnSizer, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, 5);
        TimingDialogLayout::ScaleBorders(audioSizer, this);

        PanelAudio->SetSizer(audioSizer);
        Notebook_Seq_Settings->AddPage(PanelAudio, _("Audio Tracks"), false);

        // Wire up Audio Tracks tab events
        Button_AudioAdd->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_AudioAddClick, this);
        Button_AudioRemove->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_AudioRemoveClick, this);
        Button_AudioChangeFile->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_AudioChangeFileClick, this);
        Button_AudioEditShortname->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_AudioEditShortnameClick, this);
        ListCtrl_AudioTracks->Bind(wxEVT_LIST_ITEM_ACTIVATED, &SeqSettingsDialog::OnListCtrl_AudioTracksActivated, this);
        ListCtrl_AudioTracks->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent& evt) {
            long sel = ListCtrl_AudioTracks->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
            bool isAlt = (sel > 0);
            Button_AudioRemove->Enable(isAlt);
            Button_AudioChangeFile->Enable(isAlt);
            Button_AudioEditShortname->Enable(sel >= 0);
            evt.Skip();
        });
        ListCtrl_AudioTracks->Bind(wxEVT_LIST_ITEM_DESELECTED, [this](wxListEvent& evt) {
            Button_AudioRemove->Disable();
            Button_AudioChangeFile->Disable();
            Button_AudioEditShortname->Disable();
            evt.Skip();
        });
    }

    TextCtrl_Xml_Seq_Duration->Connect(wxEVT_KILL_FOCUS, (wxObjectEventFunction)&SeqSettingsDialog::OnTextCtrl_Xml_Seq_DurationLoseFocus, nullptr, this);

    m_defaultSavedTimer.SetOwner(this);
    Connect(m_defaultSavedTimer.GetId(), wxEVT_TIMER, (wxObjectEventFunction)&SeqSettingsDialog::OnDefaultSavedTimer);

    TreeCtrl_Data_Layers->AddRoot("Layers to Render");
    Button_Close->SetDefault();

    if (wizard_active) {
        WizardPage1();
        Button_Cancel->Show();
    }

    if (warning != "") {
        StaticText_Warning->SetLabelText(warning);
        StaticText_Warning->Show();
    }

    xml_file->AcknowledgeConversion();

    // A long path is cut in the middle, so it does not widen the window.
    StaticText_Filename->SetLabelText(xml_file->GetFullPath());
    StaticText_Filename->SetToolTip(xml_file->GetFullPath());
    StaticText_Filename->SetMinSize(wxSize(std::min(StaticText_Filename->GetBestSize().x, FromDIP(450)), -1));
    ProcessSequenceType();

    // Setup Grid
    Grid_Timing = new tmGrid(PanelTimings, ID_GRID_TIMING, wxDefaultPosition, wxDLG_UNIT(PanelTimings, wxSize(300, 100)), wxBORDER_SIMPLE, _T("ID_GRID_TIMING"));
    FlexGridSizer_Timing_Grid->Add(Grid_Timing, 1, wxEXPAND);

    FlexGridSizer8->Fit(PanelTimings);
    FlexGridSizer8->SetSizeHints(PanelTimings);
    Grid_Timing->DisableDragGridSize();
    Grid_Timing->DisableDragRowSize();
    Grid_Timing->DisableDragColSize();
    Grid_Timing->CreateGrid(0, 2);
    Grid_Timing->GetSize().GetWidth();
    Grid_Timing->HideRowLabels();

    Grid_Timing->SetColLabelSize(FromDIP(24));
    Grid_Timing->SetColSize(0, FromDIP(342));
    Grid_Timing->SetColSize(1, FromDIP(25));
    Grid_Timing->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        Grid_Timing->SetColSize(0, std::max(FromDIP(200), Grid_Timing->GetClientSize().x - Grid_Timing->GetColSize(1)));
        event.Skip();
    });
    //wxGridCellButtonRenderer* btn1 = new wxGridCellButtonRenderer("");
    //Grid_Timing->SetCellRenderer(0,0, btn1);
    Grid_Timing->SetColLabelValue(0, "Timing Tracks");
    Grid_Timing->SetColLabelValue(1, "");
    PopulateTimingGrid();

    StaticText_XML_Version->SetLabelText(xml_file->GetVersion());
    StaticText_Num_Models->SetLabelText(string_format("%d", xml_file->GetNumModels()));
    TextCtrl_Xml_Author->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::AUTHOR));
    TextCtrl_Xml_Author_Email->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::AUTHOR_EMAIL));
    TextCtrl_Xml_Website->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::WEBSITE));
    TextCtrl_Xml_Song->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::SONG));
    TextCtrl_Xml_Artist->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::ARTIST));
    TextCtrl_Xml_Album->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::ALBUM));
    TextCtrl_Xml_Music_Url->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::URL));
    TextCtrl_Xml_Comment->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::COMMENT));
    PopulateImportedFrom();
    Choice_Xml_Seq_Type->SetSelection(Choice_Xml_Seq_Type->FindString(xml_file->GetSequenceType()));
    SetTimingDisplay(xml_file->GetSequenceTiming());
    if (xml_file->GetMedia() == nullptr) {
        TextCtrl_Xml_Media_File->SetValue("");
    } else {
        TextCtrl_Xml_Media_File->SetValue(xml_file->GetMedia()->FileName());
    }
    SetHash();
    TextCtrl_Xml_Seq_Duration->ChangeValue(xml_file->GetSequenceDurationString());
    BlendingCheckBox->SetValue(xml_file->supportsModelBlending());

    if (xml_file->GetSequenceType() == "Media") {
        TextCtrl_Xml_Seq_Duration->Enable(false);
    }

    DataLayerSet& data_layers = xml_file->GetDataLayers();
    wxTreeItemId root = TreeCtrl_Data_Layers->GetRootItem();

    for (int i = 0; i < data_layers.GetNumLayers(); ++i) {
        DataLayer* layer = data_layers.GetDataLayer(i);
        wxTreeItemId branch = TreeCtrl_Data_Layers->AppendItem(root, layer->GetName(), -1, -1, new LayerTreeItemData(layer));
        TreeCtrl_Data_Layers->AppendItem(branch, "Source: " + layer->GetSource());
        TreeCtrl_Data_Layers->AppendItem(branch, "Data: " + layer->GetDataSource());
        TreeCtrl_Data_Layers->AppendItem(branch, wxString::Format("Number of Channels: %d", layer->GetNumChannels()));
        TreeCtrl_Data_Layers->AppendItem(branch, wxString::Format("Channel Offset: %d", layer->GetChannelOffset()));
    }
    TreeCtrl_Data_Layers->Expand(root);

    RenderModeChoice->SetStringSelection(xml_file->GetRenderMode());
    PopulateAudioTrackList();

    // The wizard does not offer the master view: it has no models until another view or all models are put in it
    if (!defaultView.IsEmpty() && !(wizard_active && defaultView == "Master View")) {
        if (xLightsParent->GetViewsManager()->GetViewIndex(defaultView) != -1) {
            selected_view = defaultView;
        }
    }

    UpdateDataLayer();
    needs_render = false;

    _initialSettingsSignature = BuildSettingsSignature();

    _plog = new ConvertLogDialog(this);
    // Changes apply at once and there is no Cancel outside the wizard, so Escape means Done.
    SetEscapeId(wizard_active ? Button_Cancel->GetId() : Button_Close->GetId());
    // The dialog sees Escape before a name that is being edited does; there it only cancels the edit.
    Bind(wxEVT_CHAR_HOOK, [this](wxKeyEvent& event) {
        if (event.GetKeyCode() == WXK_ESCAPE && IsEditingInPlace()) {
            event.DoAllowNextEvent();
            return;
        }
#ifdef __WXOSX__
        // There Return presses the default button, even when another one has the focus. Without the system setting
        // for keyboard navigation no button can have it: the page has the focus and Return does nothing.
        if (wizard_active && (event.GetKeyCode() == WXK_RETURN || event.GetKeyCode() == WXK_NUMPAD_ENTER) &&
            !event.HasAnyModifiers()) {
            wxWindow* const focus = FindFocus();
            if (auto* button = dynamic_cast<wxButton*>(dynamic_cast<wxPanel*>(focus) != nullptr ? GetDefaultItem() : focus);
                button != nullptr && button->IsThisEnabled()) {
                // A key that is held down must not run through the next pages.
                if (event.IsAutoRepeat()) {
                    return;
                }
                wxCommandEvent click(wxEVT_BUTTON, button->GetId());
                click.SetEventObject(button);
                button->Command(click);
                return;
            }
        }
#endif
        event.Skip();
    });
    ValidateWindow();
    Notebook_Seq_Settings->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, &SeqSettingsDialog::OnNotebook_Seq_SettingsPageChanged, this);

    // this is handles automation
    if (media != "") {
        Choice_Xml_Seq_Type->SetSelection(0);
        xml_file->SetSequenceType("Media");
        ProcessSequenceType();
        ObtainAccessToURL(media);

        MediaLoad(media);
        if (wizard_active) {
            EndModal(wxID_OK);
        }

    } else if (durationMS != 0) {
        float d = (float)(durationMS) / 1000.0f;
        TextCtrl_Xml_Seq_Duration->SetValue(wxString::Format("%f", d));
        UpdateSequenceTiming();
        if (wizard_active) {
            EndModal(wxID_OK);
        }
    }
}

void SeqSettingsDialog::OnTextCtrl_Xml_Seq_DurationLoseFocus(wxFocusEvent& event)
{
    UpdateSequenceTiming();
    event.Skip();
}

SeqSettingsDialog::~SeqSettingsDialog()
{
    // GTK can report page changes while the notebook is being destroyed
    Notebook_Seq_Settings->Unbind(wxEVT_NOTEBOOK_PAGE_CHANGED, &SeqSettingsDialog::OnNotebook_Seq_SettingsPageChanged, this);
    if (_plog != nullptr)
    {
        _plog->Show(false);
        _plog->Close();
        delete _plog;
        _plog = nullptr;
    }
	//(*Destroy(SeqSettingsDialog)
	//*)
}

std::string SeqSettingsDialog::BuildSettingsSignature() const
{
    std::ostringstream sig;
    sig << xml_file->GetSequenceType() << "|"
        << xml_file->GetMediaFile() << "|"
        << xml_file->GetSequenceDurationMS() << "|"
        << (int)xml_file->supportsModelBlending() << "|"
        << xml_file->GetRenderMode() << "|";

    for (int i = 0; i < (int)HEADER_INFO_TYPES::NUM_TYPES; ++i) {
        sig << xml_file->GetHeaderInfo((HEADER_INFO_TYPES)i) << "|";
    }
    for (auto const& donor : xml_file->GetImportedFrom()) {
        sig << donor << ";";
    }
    sig << "|";

    auto timings = xml_file->GetSequenceLoaded() ? xml_file->GetTimingList(xLightsParent->GetSequenceElements()) : xml_file->GetTimingList();
    for (const auto& t : timings) {
        sig << t << ",";
    }
    sig << "|";

    DataLayerSet& data_layers = xml_file->GetDataLayers();
    for (int i = 0; i < data_layers.GetNumLayers(); ++i) {
        DataLayer* layer = data_layers.GetDataLayer(i);
        sig << layer->GetName() << ":" << layer->GetSource() << ":" << layer->GetDataSource() << ":"
            << layer->GetNumChannels() << ":" << layer->GetChannelOffset() << ",";
    }

    return sig.str();
}

bool SeqSettingsDialog::IsEditingInPlace() const
{
    if (TreeCtrl_Data_Layers->GetEditControl() != nullptr) {
        return true;
    }
    for (wxWindow* window = wxWindow::FindFocus(); window != nullptr && window != this; window = window->GetParent()) {
        if (auto* grid = dynamic_cast<wxGrid*>(window)) {
            return grid->IsCellEditControlEnabled();
        }
    }
    return false;
}

// Clears the wizard and puts a heading and maybe a help text on it. Returns the column for the choices.
wxSizer* SeqSettingsDialog::StartWizardPage(const wxString& heading, const wxString& help)
{
    Button_QuickStart = nullptr;
    Button_WizardDone = nullptr;
    _wizardDoneHint = nullptr;
    _wizardDuration = nullptr;
    for (wxWindow* old : Panel_Wizard->GetChildren()) {
        // Destroyed later: this runs in the click of one of them. A hidden one is already on its way out.
        if (old->IsShown()) {
            old->Hide();
            CallAfter([old] { old->Destroy(); });
        }
    }

    const int width = FromDIP(386); // two logos of the import page
    const int side = FromDIP(WizardButton::MARGIN); // the other things on a page line up with the drawn buttons
    auto* column = new wxBoxSizer(wxVERTICAL);
    column->SetMinSize(width + 2 * side, -1);
    AddWizardHeading(column, heading);
    if (!help.empty()) {
        auto* text = new wxStaticText(Panel_Wizard, wxID_ANY, help);
        text->Wrap(width);
        column->Add(text, 0, wxLEFT | wxRIGHT, side);
        column->AddSpacer(FromDIP(12));
    }

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(column, 0, wxALL | wxALIGN_CENTER_HORIZONTAL, FromDIP(20));
    Panel_Wizard->SetSizer(sizer);
    return column;
}

void SeqSettingsDialog::AddWizardHeading(wxSizer* page, const wxString& heading)
{
    auto* title = new wxStaticText(Panel_Wizard, wxID_ANY, heading);
    SetFontAndSize(title, title->GetFont().Bold().Scaled(1.4f));
    page->Add(title, 0, wxLEFT | wxRIGHT, FromDIP(WizardButton::MARGIN));
    page->AddSpacer(FromDIP(6));
}

wxButton* SeqSettingsDialog::AddWizardButton(wxSizer* page, const wxString& picture, const wxString& name, const wxString& note, const wxColour& colour, const wxString& badge)
{
    auto* button = new WizardButton(Panel_Wizard, "xlART_wizard_" + picture, name, note, colour, badge);
    page->Add(button, 0, wxEXPAND);
    return button;
}

// mainButton is the one that Enter presses.
void SeqSettingsDialog::FinishWizardPage(wxButton* mainButton)
{
    _wizardMainButton = mainButton;
    mainButton->SetDefault();
    ValidateWindow();
    Panel_Wizard->Layout();
    Fit();
    Refresh();
    // Later, because an import comes back from another page, and the dialog may not be shown yet
    CallAfter([this] {
        if (_wizardMainButton && _wizardMainButton->IsShownOnScreen()) {
            if (_wizardMainButton->IsThisEnabled()) {
                _wizardMainButton->SetFocus();
            } else if (_wizardDuration != nullptr) {
                // The page opened with a wrong length, for example the 0 of a damaged song
                _wizardDuration->SetFocus();
                _wizardDuration->SelectAll();
            } else {
                Notebook_Seq_Settings->SetFocus(); // the arrow keys lead to the other tabs
            }
        }
    });
}

void SeqSettingsDialog::WizardPage1()
{
    Panel_Wizard = new wxPanel(Notebook_Seq_Settings, ID_PANEL_Wizard, wxDefaultPosition, wxDefaultSize, wxTAB_TRAVERSAL, _T("ID_PANEL_Wizard"));
    Notebook_Seq_Settings->InsertPage(0, Panel_Wizard, _("Wizard"), true);

    wxSizer* page = StartWizardPage(_("What kind of sequence?"), _("For a musical sequence you choose the audio file next."));
    auto* music = AddWizardButton(page, "musical", _("Musical sequence"), _("Lights in time with a song"), WIZARD_RED);
    music->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnWizardMusicClick, this);
    AddWizardButton(page, "animation", _("Animation"), _("No music, a length you choose"), WIZARD_GREEN)->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnWizardAnimationClick, this);
    AddWizardButton(page, "effect", _("Effect sequence"), _("An overlay to play over other sequences"), WIZARD_BLUE)->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnWizardEffectClick, this);
    FinishWizardPage(music);
}

void SeqSettingsDialog::WizardPage2()
{
    wxSizer* page = nullptr;
    if (xml_file->GetSequenceType() == "Media") {
        page = StartWizardPage(_("Frame rate"), _("A higher frame rate looks smoother but makes larger files."));
    } else {
        page = StartWizardPage(_("Duration"));
        AddWizardDuration(page);
        page->AddSpacer(FromDIP(14));
        AddWizardHeading(page, _("Frame rate"));
    }
    wxButton* mainButton = nullptr;
    const int defaultMS = GetDefaultSeqTimingMS();
    const int markedMS = SequencerDialogs::WizardDefaultFrameRate(defaultMS);
    auto addRate = [&](const wxString& picture, int ms, const wxString& name, const wxString& note, const wxColour& colour) {
        auto* button = AddWizardButton(page, picture, name, note, colour, ms == markedMS ? _("Default") : wxString());
        if (ms == markedMS) {
            mainButton = button;
        }
        return button;
    };
    auto rateText = [](int ms) { return wxString::Format(_("%s fps (%d ms)"), SequencerDialogs::FramesPerSecondText(ms), ms); };
    addRate("fps40", 25, rateText(25), _("For smooth movement"), WIZARD_RED)->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ChooseWizardTiming(25); });
    addRate("fps20", 50, rateText(50), _("Good for most sequences"), WIZARD_GREEN)->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ChooseWizardTiming(50); });
    addRate("custom", 0, _("Custom..."),
            markedMS == 0 ? wxString::Format(_("%s, or any other"), rateText(defaultMS)) : _("Any frame interval from 10 to 1000 ms"),
            WIZARD_BLUE)->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnWizardCustomTimingClick, this);
    page->AddSpacer(FromDIP(10));
    _wizardDoneHint = new wxBoxSizer(wxHORIZONTAL);
    page->Add(_wizardDoneHint, 0, wxLEFT | wxRIGHT, FromDIP(WizardButton::MARGIN + 2));
    ValidateWindow();
    FillWizardDoneHint();
    FinishWizardPage(mainButton);
}

// A musical sequence is as long as its audio. The others are asked for their length, in a second view of the field on
// the Info / Media tab.
void SeqSettingsDialog::AddWizardDuration(wxSizer* page)
{
    const wxString name = _("Duration (seconds)");
    TextCtrl_Xml_Seq_Duration->ChangeValue(SequencerDialogs::WizardDurationText(ToStdString(TextCtrl_Xml_Seq_Duration->GetValue())));
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new wxStaticText(Panel_Wizard, wxID_ANY, name), 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    _wizardDuration = new wxTextCtrl(Panel_Wizard, wxID_ANY, TextCtrl_Xml_Seq_Duration->GetValue(), wxDefaultPosition, wxDefaultSize, wxTE_RIGHT);
    _wizardDuration->SetMinSize(wxSize(std::max(FromDIP(86), _wizardDuration->GetSizeFromText("00000.000").x), -1));
    NameForScreenReaders(_wizardDuration, name);
    _wizardDuration->Bind(wxEVT_TEXT, &SeqSettingsDialog::OnWizardDurationText, this);
    row->Add(_wizardDuration, 0, wxALIGN_CENTER_VERTICAL);
    page->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(WizardButton::MARGIN));
}

void SeqSettingsDialog::OnWizardDurationText(wxCommandEvent& event)
{
    const wxString text = _wizardDuration->GetValue();
    const auto before = WizardDoneMakes();
    TextCtrl_Xml_Seq_Duration->ChangeValue(text);
    ValidateWindow();
    if (WizardDoneMakes() != before) {
        RefreshWizardDoneHint();
    }
    // At once, for the other tabs. More than an hour is stored after the question, on the way to the next page.
    if (Button_Close->IsThisEnabled() && wxAtof(text) <= 3600) {
        UpdateSequenceTiming();
    }
}

SequencerDialogs::WizardDone SeqSettingsDialog::WizardDoneMakes() const
{
    return SequencerDialogs::WhatWizardDoneMakes(xml_file->GetSequenceType(), ToStdString(TextCtrl_Xml_Seq_Duration->GetValue()),
                                                 xml_file->GetFrameMS(), !xml_file->GetMediaFile().empty(), selected_view);
}

void SeqSettingsDialog::RefreshWizardDoneHint()
{
    FillWizardDoneHint();
    Panel_Wizard->Layout();
    Fit();
}

// Says what the Done at the bottom of the dialog makes of the sequence without any more choices, or why it is off.
void SeqSettingsDialog::FillWizardDoneHint()
{
    using SequencerDialogs::WizardDone;
    const wxString frameRate = SequencerDialogs::FramesPerSecondText(xml_file->GetFrameMS());
    const int width = FromDIP(350);
    wxString icon = "ready";
    wxString first = _("In a hurry? Click <b>Done</b> to create the sequence now");
    wxString second;
    switch (WizardDoneMakes()) {
    case WizardDone::NoAudio:
        icon = "problem";
        first = _("The audio file could not be read.");
        second = _("Choose another one on the Info / Media tab.");
        break;
    case WizardDone::NoAudioFile:
        icon = "problem";
        first = _("A musical sequence needs an audio file.");
        second = _("Choose one on the Info / Media tab.");
        break;
    case WizardDone::WrongDuration:
        icon = "problem";
        first = _("Enter a duration of at least 0.05 seconds.");
        second = _("Use a point for decimals, such as 45.5.");
        break;
    case WizardDone::ShorterThanFrame:
        icon = "problem";
        first = _("The sequence is shorter than one frame.");
        second = _wizardDuration == nullptr ? _("Choose a higher frame rate.")
                                            : wxString::Format(_("Enter at least %s s, or choose a higher frame rate."), SequencerDialogs::WizardSecondsText(xml_file->GetFrameMS()));
        break;
    case WizardDone::NoModels:
        second = wxString::Format(_("with %s fps."), frameRate);
        break;
    case WizardDone::AllModels:
        second = wxString::Format(_("with %s fps and all models."), frameRate);
        break;
    case WizardDone::View:
        second = wxString::Format(_("with %s fps and the view \"%s\"."), frameRate,
                                  wxControl::Ellipsize(selected_view, wxInfoDC(Panel_Wizard), wxELLIPSIZE_END, width - FromDIP(20), wxELLIPSIZE_FLAGS_NONE));
        break;
    }

    _wizardDoneHint->Clear(true);
    auto* picture = new wxStaticBitmap(Panel_Wizard, wxID_ANY, wxArtProvider::GetBitmapBundle("xlART_wizard_" + icon, wxART_OTHER, wxSize(26, 26)));
    auto* top = new wxStaticText(Panel_Wizard, wxID_ANY, wxEmptyString);
    if (icon == "problem") {
        // A bold font, not bold words: macOS measures those as if they were not bold and cuts off the end.
        top->SetLabel(first);
        SetFontAndSize(top, top->GetFont().Bold());
    } else {
        top->SetLabelMarkup(first);
        top->SetMinSize(top->GetBestSize() + wxSize(FromDIP(8), 0)); // the same, but with only one bold word
    }
    NameForScreenReaders(top, top->GetLabelText()); // Windows draws bold words itself and reads out nothing
    auto* bottom = new wxStaticText(Panel_Wizard, wxID_ANY, wxControl::EscapeMnemonics(second));
    bottom->Wrap(width);
    auto* text = new wxBoxSizer(wxVERTICAL);
    text->Add(top);
    text->Add(bottom);
    _wizardDoneHint->Add(picture, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(10));
    _wizardDoneHint->Add(text, 0, wxALIGN_CENTER_VERTICAL);
}

void SeqSettingsDialog::WizardPage3()
{
    wxSizer* page = StartWizardPage(_("View"), _("The view sets which models the new sequence starts with."));

    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(new wxStaticText(Panel_Wizard, wxID_ANY, _("Start with:")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    ModelsChoice = new wxChoice(Panel_Wizard, wxID_ANY);
    ModelsChoice->Append(_("All Models"));
    ModelsChoice->Append(_("Empty"));
    auto views = xLightsParent->GetViewsManager()->GetViews();
    for (auto it = views.begin(); it != views.end(); ++it) {
        // dont add the master view
        if ((*it)->GetName() != "Master View") {
            ModelsChoice->Append((*it)->GetName());
        }
    }
    ModelsChoice->SetSelection(0);
    if (selected_view != "All Models") {
        ModelsChoice->SetStringSelection(selected_view);
    }
    ModelsChoice->Bind(wxEVT_CHOICE, &SeqSettingsDialog::OnViewSelect, this);
    row->Add(ModelsChoice, 1, wxALIGN_CENTER_VERTICAL);
    page->Add(row, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(WizardButton::MARGIN));
    page->AddSpacer(FromDIP(10));

    Button_QuickStart = AddWizardButton(page, "quickstart", _("Quick Start"), _("Create the sequence now"), WIZARD_GREEN);
    Button_QuickStart->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_QuickStartClick, this);
    AddWizardButton(page, "more", _("More Options"), _("First import data, edit metadata or add timings"))->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_ModelsChoiceNext, this);
    FinishWizardPage(Button_QuickStart);
}

void SeqSettingsDialog::WizardPage4()
{
    wxSizer* page = StartWizardPage(_("Import data"), _("Optional. Adds an imported sequence as a data layer."));

    auto* programs = new wxGridSizer(2, FromDIP(wxSize(8, 8)));
    auto addProgram = [&](const wxString& art, const wxString& name, void (SeqSettingsDialog::*handler)(wxCommandEvent&)) {
        auto* button = new wxBitmapButton(Panel_Wizard, wxID_ANY, wxArtProvider::GetBitmapBundle(art, wxART_BUTTON));
        NameForScreenReaders(button, name);
        button->SetToolTip(name);
        button->Bind(wxEVT_BUTTON, handler, this);
        programs->Add(button, 0, wxEXPAND);
    };
    addProgram("xlART_lightorama", "Light-O-Rama", &SeqSettingsDialog::OnBitmapButton_lorClick);
    addProgram("xlART_hls", "HLS", &SeqSettingsDialog::OnBitmapButton_hlsClick);
    addProgram("xlART_xlights_logo", "xLights", &SeqSettingsDialog::OnBitmapButton_xlightsClick);
    addProgram("xlART_vixen", "Vixen", &SeqSettingsDialog::OnBitmapButton_vixenClick);
    addProgram("xlART_glediator", "Glediator", &SeqSettingsDialog::OnBitmapButton_gledClick);
    addProgram("xlART_lynx", "Lynx Conductor", &SeqSettingsDialog::OnBitmapButton_lynxClick);
    page->Add(programs, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(WizardButton::MARGIN));
    page->AddSpacer(FromDIP(10));

    auto* skip = AddWizardButton(page, "skip", _("Skip"), _("Go on without importing"));
    skip->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_skip_importClick, this);
    FinishWizardPage(skip);
}

void SeqSettingsDialog::WizardPage5()
{
    wxSizer* page = StartWizardPage(_("Other tasks"), _("Optional. You can also do these later in Sequence Settings."));
    AddWizardButton(page, "metadata", _("Edit Metadata"), _("Song, artist, author and more"))->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_EditMetadataClick, this);
    AddWizardButton(page, "timings", _("Import Timings"), _("Add timing tracks"))->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_ImportTimingsClick, this);
    Button_WizardDone = AddWizardButton(page, "done", _("Done"), _("Create the sequence"), WIZARD_GREEN);
    Button_WizardDone->Bind(wxEVT_BUTTON, &SeqSettingsDialog::OnButton_Button_WizardDoneClick, this);
    FinishWizardPage(Button_WizardDone);
}

void SeqSettingsDialog::AddTimingCell(const wxString& name)
{
	wxGridCellButtonRenderer* new_renderer = new wxGridCellButtonRenderer("");
	mCellRenderers.push_back(new_renderer);
	int num_rows = Grid_Timing->GetNumberRows();
	Grid_Timing->AppendRows();
	Grid_Timing->SetCellRenderer(num_rows,1, new_renderer);
    Grid_Timing->SetCellValue(num_rows, 0, name);
}

void SeqSettingsDialog::ProcessSequenceType()
{
    wxString type = xml_file->GetSequenceType();
    bool isMedia = (type == "Media");
    BitmapButton_Xml_Media_File->Enable(isMedia);
    TextCtrl_Xml_Media_File->Enable(isMedia);
    CheckBox_Overwrite_Tags->Enable(isMedia);
    Button_AddMilliseconds->Enable(isMedia && xml_file->HasAudioMedia());
    TextCtrl_Premilliseconds->Enable(isMedia && xml_file->HasAudioMedia());
    TextCtrl_Postmilliseconds->Enable(isMedia && xml_file->HasAudioMedia());
    TextCtrl_Xml_Seq_Duration->Enable(!isMedia);
    if( !wizard_active && type == "Media" && !xml_file->HasAudioMedia() )
    {
        StaticText_Warn_No_Media->Show();
    }
    else
    {
        StaticText_Warn_No_Media->Hide();
    }
    Fit();
    ValidateWindow();
}

void SeqSettingsDialog::SetHash()
{
    if (Notebook_Seq_Settings->GetPageText(Notebook_Seq_Settings->GetSelection()) == "Info / Media")
    {
        if (xml_file->GetMedia() != nullptr)
        {
            TextCtrl_Hash->SetValue(xml_file->GetMedia()->Hash());
            Button_Download->Enable();
        }
        else
        {
            TextCtrl_Hash->SetValue("N/A");
            Button_Download->Disable();
        }
    }
}

void SeqSettingsDialog::OnNotebook_Seq_SettingsPageChanged(wxBookCtrlEvent& event)
{
    event.Skip();
    if (event.GetEventObject() != Notebook_Seq_Settings) {
        return; // from a notebook inside one of the pages
    }
    SetHash();
    if (wizard_active) {
        ValidateWindow();
    }
    if (_wizardMainButton) {
        // Not a button on a page that is hidden
        (event.GetSelection() == 0 ? _wizardMainButton.get() : Button_Close)->SetDefault();
        // Later: the notebook still has to show the page. The tabs keep the focus while the arrow keys walk through them.
        CallAfter([this] {
            if (_wizardMainButton && _wizardMainButton->IsShownOnScreen() && _wizardMainButton->IsThisEnabled() && !Notebook_Seq_Settings->HasFocus()) {
                _wizardMainButton->SetFocus();
            }
        });
    }
    if (_wizardDoneHint != nullptr && event.GetSelection() == 0) {
        // The other tabs can change the type, the audio file and the length
        if ((_wizardDuration != nullptr) == (xml_file->GetSequenceType() == "Media")) {
            WizardPage2();
        } else {
            if (_wizardDuration != nullptr) {
                _wizardDuration->ChangeValue(TextCtrl_Xml_Seq_Duration->GetValue());
            }
            RefreshWizardDoneHint();
        }
    }
    // Expand the media tree groups when the Media tab becomes visible.  We can't
    // do this during Populate() because GTK's FindNode() asserts if Expand() is
    // called before the widget is shown on screen.
    if (Panel_ManageMedia != nullptr && event.GetSelection() == 3) {
        // pick up images the Faces tab registered since the last visit
        if (Panel_SequenceFaces != nullptr && Panel_SequenceFaces->TakeMediaDirty()) {
            Panel_ManageMedia->Populate();
        }
        Panel_ManageMedia->RequestExpandGroups();
    }
}

void SeqSettingsDialog::OnChoice_Xml_Seq_TypeSelect(wxCommandEvent& event)
{
    int selection = Choice_Xml_Seq_Type->GetSelection();
    wxString type = Choice_Xml_Seq_Type->GetString(selection);
    if (type != xml_file->GetSequenceType())
    {
        xLightsParent->ReleaseAudio(xml_file->GetMedia());
        xml_file->SetSequenceType(type);
        ProcessSequenceType();
    }

    wxString path = "";
    if (type != "Animation" && type != "Effect")
    {
        path = TextCtrl_Xml_Media_File->GetValue();
        if (FileExists(path))
        {
            MediaLoad(path);
        }
    }
    SetHash();
    xLightsFrame *pFrame = dynamic_cast<xLightsFrame *>(GetParent());
    wxASSERT(pFrame != nullptr);
    if (pFrame != nullptr)
        pFrame->UpdateSequenceVideoPanel(path);
    ValidateWindow();
}

void SeqSettingsDialog::OnBitmapButton_Xml_Media_FileClick(wxCommandEvent& event)
{
    MediaChooser();
    ValidateWindow();
}

void SeqSettingsDialog::OnTextCtrl_Xml_AuthorText(wxCommandEvent& event)
{
    xml_file->SetHeaderInfo(HEADER_INFO_TYPES::AUTHOR, TextCtrl_Xml_Author->GetValue());
}

void SeqSettingsDialog::OnTextCtrl_Xml_Author_EmailText(wxCommandEvent& event)
{
    xml_file->SetHeaderInfo(HEADER_INFO_TYPES::AUTHOR_EMAIL, TextCtrl_Xml_Author_Email->GetValue());
}

void SeqSettingsDialog::OnTextCtrl_Xml_WebsiteText(wxCommandEvent& event)
{
    xml_file->SetHeaderInfo(HEADER_INFO_TYPES::WEBSITE, TextCtrl_Xml_Website->GetValue());
}

void SeqSettingsDialog::OnTextCtrl_Xml_SongText(wxCommandEvent& event)
{
    xml_file->SetHeaderInfo(HEADER_INFO_TYPES::SONG, TextCtrl_Xml_Song->GetValue());
}

void SeqSettingsDialog::OnTextCtrl_Xml_ArtistText(wxCommandEvent& event)
{
    xml_file->SetHeaderInfo(HEADER_INFO_TYPES::ARTIST, TextCtrl_Xml_Artist->GetValue());
}

void SeqSettingsDialog::OnTextCtrl_Xml_AlbumText(wxCommandEvent& event)
{
    xml_file->SetHeaderInfo(HEADER_INFO_TYPES::ALBUM, TextCtrl_Xml_Album->GetValue());
}

void SeqSettingsDialog::OnTextCtrl_Xml_Music_UrlText(wxCommandEvent& event)
{
    xml_file->SetHeaderInfo(HEADER_INFO_TYPES::URL, TextCtrl_Xml_Music_Url->GetValue());
}

void SeqSettingsDialog::OnTextCtrl_Xml_CommentText(wxCommandEvent& event)
{
    xml_file->SetHeaderInfo(HEADER_INFO_TYPES::COMMENT, TextCtrl_Xml_Comment->GetValue());
}

void SeqSettingsDialog::SetTimingDisplay(const wxString& timing)
{
    int ms = wxAtoi(timing);
    if (ms > 0) {
        TextCtrl_SeqTiming->SetValue(wxString::Format("%s / %s fps", timing, SequencerDialogs::FramesPerSecondText(ms)));
    } else {
        TextCtrl_SeqTiming->SetValue(timing);
    }
}

bool SeqSettingsDialog::UpdateSequenceTiming()
{
    double duration = wxAtof(TextCtrl_Xml_Seq_Duration->GetValue());
    // The length of audio is not typed and stays as it is
    if (duration < 0.05 && xml_file->GetSequenceType() != "Media") duration = 0.05;

    bool cont = true;
    if (std::lround(duration * 1000.0) != xml_file->GetSequenceDurationMS()) {
        if (duration > 3600) {
            if (wxMessageBox("Are you sure you want a sequence longer than an hour. This will consume a large amount of memory and is likely to crash xLights.", "Excessively long sequence detected.", wxYES_NO, this) == wxNO) {
                cont = false;
            }
        }
        if (cont) {
            if (wizard_active) {
                xml_file->SetSequenceDuration(duration);
            } else {
                xml_file->SetSequenceDuration(TextCtrl_Xml_Seq_Duration->GetValue());
            }
            xLightsParent->UpdateSequenceLength();
            xLightsParent->SetSequenceEnd(xml_file->GetSequenceDurationMS());
        }
    }

    return cont;
}

void SeqSettingsDialog::OnTextCtrl_Xml_Seq_DurationText(wxCommandEvent& event)
{
    ValidateWindow();
}

void SeqSettingsDialog::PopulateTimingGrid()
{
    wxArrayString timings;
    if( xml_file->GetSequenceLoaded() )
    {
        timings = xml_file->GetTimingList(xLightsParent->GetSequenceElements());
    }
    else
    {
        timings = xml_file->GetTimingList();
    }

    for(size_t i = 0; i < timings.GetCount(); ++i)
    {
        AddTimingCell(timings[i]);
    }
}

std::vector<std::string> SeqSettingsDialog::ParseTags(const wxString& tagString) {
    std::vector<std::string> tags;
    if (!tagString.empty()) {
        wxArrayString splitTags = wxSplit(tagString, ',');
        for (auto& tag : splitTags) {
            wxString trimmedTag = tag.Trim().Trim(false);
            if (!trimmedTag.empty()) {
                tags.push_back(trimmedTag.ToStdString());
            }
        }
    }
    return tags;
}

void SeqSettingsDialog::OnButton_Xml_New_TimingClick(wxCommandEvent& event)
{
    NewTimingDialog dialog(this);
    dialog.Fit();
    if(xml_file->GetFrequency() < 40)
    {
        dialog.RemoveChoice("25ms");
    }
    if(xml_file->GetFrequency() < 20)
    {
        dialog.RemoveChoice("50ms");
    }


    VAMPPluginDialog vamp(this);
    std::list<std::string> plugins;
    if (xml_file->HasAudioMedia())
	{
        plugins = xml_file->GetMedia()->GetVamp()->GetAvailablePlugins(xml_file->GetMedia());
        if (plugins.size() == 0)
        {
            dialog.Choice_New_Fixed_Timing->Append("Download Queen Mary Vamp plugins for audio analysis");
        }
        else
        {
            for (const auto& it : plugins)
            {
                dialog.Choice_New_Fixed_Timing->Append(it);
            }
        }
    }

    dialog.Fit();

    if (dialog.ShowModal() == wxID_OK)
    {
        std::string selected_timing = dialog.GetTiming().ToStdString();
        selected_timing = RemoveUnsafeXmlChars(selected_timing);

        if (selected_timing == "Download Queen Mary Vamp plugins for audio analysis")
        {
            DownloadVamp();
        }
        else
        {
            if (std::find(plugins.begin(), plugins.end(), selected_timing) != plugins.end())
            {
                wxString name = vamp.ProcessPlugin(xml_file, xLightsParent, selected_timing, xml_file->GetMedia());
                if (name != "") {
                    AddTimingCell(name);
                }
            }
            else if (selected_timing == "Empty") {
                bool first = true;
                wxTextEntryDialog te(this, "Enter a name for the timing track", wxGetTextFromUserPromptStr, selected_timing);

                OptimiseDialogPosition(&te);
                while (first || xml_file->TimingAlreadyExists(selected_timing, xLightsParent) || selected_timing == "") {
                    first = false;

                    auto base = selected_timing;

                    int suffix = 2;
                    while (xml_file->TimingAlreadyExists(selected_timing, xLightsParent)) {
                        selected_timing = wxString::Format("%s_%d", base, suffix++);
                    }

                    te.SetValue(selected_timing);
                    if (te.ShowModal() == wxID_OK) {
                        selected_timing = te.GetValue();
                        selected_timing = RemoveUnsafeXmlChars(selected_timing);
                    }
                    else {
                        selected_timing = "";
                        break;
                    }
                }

                if (selected_timing != "") {
                    xml_file->AddFixedTimingSection(selected_timing, xLightsParent);
                    AddTimingCell(selected_timing);
                }
            }
            else if (!xml_file->TimingAlreadyExists(selected_timing, xLightsParent))
            {
                if (selected_timing == "Metronome")
                {
                    int base_timing = xml_file->GetFrameMS();
                    wxNumberEntryDialog dlg(this, "Enter metronome timing", "Milliseconds", "Metronome timing", base_timing, base_timing, 60000);
                    if (dlg.ShowModal() == wxID_OK)
                    {
                        int ms = (dlg.GetValue() + base_timing / 2) / base_timing * base_timing;

                        if (ms != dlg.GetValue())
                        {
                            wxString msg = wxString::Format("Timing adjusted to match sequence timing %dms -> %dms", dlg.GetValue(), ms);
                            wxMessageBox(msg);
                        }
                        wxString ttn = wxString::Format("%dms Metronome", ms);
                        // Ensure suggested name is unique
                        if (xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsParent)) {
                            int suffix = 2;
                            wxString base_ttn = ttn;
                            do {
                                ttn = wxString::Format("%s_%d", base_ttn, suffix++);
                            } while (xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsParent));
                        }
                        wxTextEntryDialog te(this, "Enter a name for the timing track", wxGetTextFromUserPromptStr, ttn);
                        if (te.ShowModal() == wxID_OK)
                        {
                            ttn = RemoveUnsafeXmlChars(te.GetValue().ToStdString());
                            if (!ttn.empty() && !xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsParent))
                            {
                                xml_file->AddFixedTimingSection(ttn.ToStdString(), ms, xLightsParent);
                                AddTimingCell(ttn);
                            }
                        }
                    }
                } else if (selected_timing == "Metronome w/ Tags") {
                    int base_timing = xml_file->GetFrameMS();
                    MetronomeLabelDialog dlg(base_timing, this);
                    if (dlg.ShowModal() == wxID_OK) {
                        int ms = (dlg.GetTiming() + base_timing / 2) / base_timing * base_timing;

                        if (ms != dlg.GetTiming()) {
                            DisplayWarning(wxString::Format("Timing adjusted to match sequence timing %dms -> %dms", dlg.GetTiming(), ms).ToStdString());
                        }
                        wxString ttn = wxString::Format("%s%dms Metronome %d Tag", dlg.IsRandomTiming() || dlg.IsRandomTags() ? "Random " : "", ms, dlg.GetTagCount());

                        // Ensure suggested name is unique
                        if (xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsParent)) {
                            int copyNum = 1;
                            wxString new_ttn = ttn;
                            do {
                                new_ttn = ttn + wxString::Format("_%d", copyNum++);
                            } while (xml_file->TimingAlreadyExists(new_ttn.ToStdString(), xLightsParent));
                            ttn = new_ttn;
                        }

                        wxTextEntryDialog te(this, "Enter a name for the timing track", wxGetTextFromUserPromptStr, ttn);
                        if (te.ShowModal() == wxID_OK) {
                            ttn = RemoveUnsafeXmlChars(te.GetValue().ToStdString());
                            if (!ttn.empty() && !xml_file->TimingAlreadyExists(ttn.ToStdString(), xLightsParent)) {
                                std::vector<std::string> customTags = ParseTags(dlg.GetTextLabels());

                                if (customTags.empty()) {
                                    for (int i = 1; i <= dlg.GetTagCount(); ++i) {
                                        customTags.push_back(std::to_string(i));
                                    }
                                }

                                xml_file->AddMetronomeLabelTimingSection(ttn.ToStdString(), ms, customTags, xLightsParent, dlg.GetMinRandomTiming(), dlg.IsRandomTags());
                                AddTimingCell(ttn);
                            }
                        }
                    }
                } else
                {
                    xml_file->AddFixedTimingSection(selected_timing, xLightsParent);
                    AddTimingCell(selected_timing);
                }
            }
            else
            {
                DisplayError(string_format("Fixed Timing section %s already exists!", selected_timing), this);
            }
        }
    }
    dialog.Destroy();
}

void SeqSettingsDialog::OnButton_Xml_Import_TimingClick(wxCommandEvent& event)
{
    xLightsParent->ImportTimingElement();
    int num_rows = Grid_Timing->GetNumberRows();
    if( num_rows > 0 ) {
        Grid_Timing->DeleteRows(0, num_rows);
    }
    PopulateTimingGrid();
}

void SeqSettingsDialog::OnButton_Xml_Rename_TimingClick(wxCommandEvent& event)
{
    int selection = event.GetId();
    std::string new_name = Grid_Timing->GetCellValue(selection, 0).ToStdString();
    if( xml_file->TimingAlreadyExists(new_name, xLightsParent) )
    {
        DisplayError(string_format("Timing section %s already exists!", new_name), this);
        new_name += "_1";
        Grid_Timing->SetCellValue(selection, 0, new_name);
    }
    wxArrayString timing_list;
    if( xml_file->GetSequenceLoaded() )
    {
        timing_list = xml_file->GetTimingList(xLightsParent->GetSequenceElements());
    }
    else
    {
        timing_list = xml_file->GetTimingList();
    }
    xLightsParent->RenameTimingElement(timing_list[selection].ToStdString(), new_name);
}

void SeqSettingsDialog::OnButton_Xml_Delete_TimingClick(wxCommandEvent& event)
{
    if( Grid_Timing->GetGridCursorCol() == 1 )
    {
        int row = Grid_Timing->GetGridCursorRow();
        if (wxMessageBox(string_format("Delete the timing track \"%s\" and all its marks?", Grid_Timing->GetCellValue(row, 0)), "Delete Timing Track", wxYES_NO | wxICON_QUESTION, this) != wxYES)
        {
            return;
        }
        wxArrayString timing_list;
        if( xml_file->GetSequenceLoaded() )
        {
            timing_list = xml_file->GetTimingList(xLightsParent->GetSequenceElements());
            if (timing_list.size() > (size_t)row)
                xLightsParent->DeleteTimingElement(timing_list[row].ToStdString());
        }
        else
        {
            timing_list = xml_file->GetTimingList();
        }

        if ((int)timing_list.size() > row)
        {
            xml_file->DeleteTimingSection(timing_list[row].ToStdString());
            Grid_Timing->DeleteRows(row);
        }
        Refresh();
    }
}

void SeqSettingsDialog::OnButton_Layer_ImportClick(wxCommandEvent& event)
{
    bool modified = ImportDataLayer(strSupportedFileTypes, _plog);
    if( modified )
    {
        needs_render = true;
    }
    _plog->Done();
}

bool SeqSettingsDialog::ImportDataLayer(const wxString& filetypes, ConvertLogDialog* plog)
{
    bool return_val = false;
    wxFileDialog* ImportDialog = new wxFileDialog( this, "Choose file to import as data layer", wxEmptyString, wxEmptyString, filetypes, wxFD_OPEN, wxDefaultPosition);
    Button_Close->Enable(false);
    Button_Layer_Import->Enable(false);
    bool proceed = ImportDialog->ShowModal() == wxID_OK;
    const wxString ext = wxFileName(ImportDialog->GetFilename()).GetExt();
    const bool isLor = ext == "lms" || ext == "las";
    LorConvertDialog lorDialog(this);
    if (proceed && isLor) {
        proceed = lorDialog.ShowModal() == wxID_OK;
    }
    if (proceed)
    {
        _plog->ShowBesideParent();
        wxString fDir = ImportDialog->GetDirectory();
        wxString filename = ImportDialog->GetFilename();
        ObtainAccessToURL(fDir.ToStdString());
        ObtainAccessToURL(filename.ToStdString());

        wxFileName full_name(filename);
        full_name.SetPath(fDir);
        wxFileName data_file(full_name);
        data_file.SetExt("iseq");
        if( full_name.GetExt() != "iseq" ) {
            data_file.SetPath(xLightsParent->GetShowDirectory());
        }
        DataLayerSet& data_layers = xml_file->GetDataLayers();
        DataLayer* new_data_layer = data_layers.AddDataLayer(full_name.GetName(), full_name.GetFullPath(), data_file.GetFullPath() );
        wxTreeItemId root = TreeCtrl_Data_Layers->GetRootItem();
        wxTreeItemId branch1 = TreeCtrl_Data_Layers->AppendItem(root, filename, -1, -1, new LayerTreeItemData(new_data_layer) );
        TreeCtrl_Data_Layers->AppendItem(branch1, "Source: " + full_name.GetFullPath());
        wxTreeItemId branch_data = TreeCtrl_Data_Layers->AppendItem(branch1, "Data: <waiting for file conversion>");
        wxTreeItemId branch_num_channels = TreeCtrl_Data_Layers->AppendItem(branch1, "Number of Channels: <waiting for file conversion>");
        TreeCtrl_Data_Layers->AppendItem(branch1, "Channel Offset: 0");
        TreeCtrl_Data_Layers->Expand(branch1);


        {

        }

        std::string media_filename;
        ConvertParameters conv_params(full_name.GetFullPath(),                                  // input filename
                                      new_data_layer->GetSequenceData(),                        // sequence data object
                                      xLightsParent->GetOutputManager(),                        // global network info
                                      ConvertParameters::READ_MODE_IMPORT,                      // file read mode
                                      xLightsParent,                                            // xLights main frame
                                      nullptr,
                                      _plog,
                                      &media_filename,                                          // media filename
                                      new_data_layer,                                           // data layer to fill in header info
                                      data_file.GetFullPath(),                                  // output filename
                                      atoi(xml_file->GetSequenceTiming().c_str()),              // sequence timing
                                      false,                                                    // turn off all channels at end
                                      false,                                                    // map empty channels (mainly LOR)
                                      false );                                                  // map no network channels (mainly LOR)
        std::string problem;
        std::optional<xLightsFrame::ConversionScope> scope(std::in_place, xLightsParent, &problem);

        if( isLor )
        {
            conv_params.channels_off_at_end = lorDialog.CheckBoxOffAtEnd->IsChecked();
            conv_params.map_empty_channels = lorDialog.CheckBoxMapEmptyChannels->IsChecked();
            conv_params.map_no_network_channels = lorDialog.MapLORChannelsWithNoNetwork->IsChecked();
            new_data_layer->SetLORConvertParams( (int)conv_params.channels_off_at_end | ((int)conv_params.map_empty_channels << 1) | ((int)conv_params.map_no_network_channels << 2) );
            FileConverter::ReadLorFile(conv_params);
        }
        else if( full_name.GetExt() == "hlsIdata" )
        {
            conv_params.channels_off_at_end = (wxYES == wxMessageBox("Turn off all channels at the end?", "Conversion Options", wxICON_QUESTION | wxYES_NO));
            new_data_layer->SetLORConvertParams((int)conv_params.channels_off_at_end);
            FileConverter::ReadHLSFile(conv_params);
        }
        else if( full_name.GetExt() == "vix" )
        {
            conv_params.channels_off_at_end = (wxYES == wxMessageBox("Turn off all channels at the end?", "Conversion Options", wxICON_QUESTION | wxYES_NO));
            new_data_layer->SetLORConvertParams((int)conv_params.channels_off_at_end);
            FileConverter::ReadVixFile(conv_params);
        }
        else if( full_name.GetExt() == "gled" )
        {
            conv_params.channels_off_at_end = (wxYES == wxMessageBox("Turn off all channels at the end?", "Conversion Options", wxICON_QUESTION | wxYES_NO));
            new_data_layer->SetLORConvertParams((int)conv_params.channels_off_at_end);
            FileConverter::ReadGlediatorFile(conv_params);
        }
        else if( full_name.GetExt() == "seq" )
        {
            conv_params.channels_off_at_end = (wxYES == wxMessageBox("Turn off all channels at the end?", "Conversion Options", wxICON_QUESTION | wxYES_NO));
            new_data_layer->SetLORConvertParams((int)conv_params.channels_off_at_end);
            FileConverter::ReadConductorFile(conv_params);
        }
        else if( full_name.GetExt() == "fseq")
        {
            FileConverter::ReadFalconFile(conv_params);
        }
        else if( full_name.GetExt() == "iseq" )
        {
            // we read only the header to fill in the channel count info
            conv_params.read_mode = ConvertParameters::READ_MODE_HEADER_ONLY;
            conv_params.media_filename = nullptr;
            FileConverter::ReadFalconFile(conv_params);
        }
        if (problem.empty())
        {
            problem = conv_params.load_problem;
        }
        if (problem.empty() && full_name.GetExt() != "iseq")
        {
            FileConverter::WriteFalconPiFile(conv_params);
        }
        scope.reset();
        if (!problem.empty())
        {
            // No iseq was made, and every render would look for it.
            TreeCtrl_Data_Layers->Delete(branch1);
            data_layers.RemoveDataLayer(data_layers.GetNumLayers() - 1);
            conv_params.PlayerError(wxString::FromUTF8(problem + "\n\nThe data layer was not added."));
        }
        else
        {
            TreeCtrl_Data_Layers->SetItemText(branch_data, "Data: " + data_file.GetFullPath());
            TreeCtrl_Data_Layers->SetItemText(branch_num_channels, wxString::Format("Number of Channels: %d", new_data_layer->GetNumChannels()));
            UpdateDataLayer();
            return_val = true;
        }
    }

    ImportDialog->Destroy();
    Button_Close->Enable(true);
    Button_Layer_Import->Enable(true);
    return return_val;
}

void SeqSettingsDialog::OnButton_ReimportClick(wxCommandEvent& event)
{
    _plog->ShowBesideParent();
    LayerTreeItemData* data = (LayerTreeItemData*)TreeCtrl_Data_Layers->GetItemData(selected_branch);
    DataLayer* layer = data->GetLayer();
    Button_Close->Enable(false);
    std::string media_filename;
    wxFileName full_name(layer->GetSource());
    ConvertParameters conv_params(layer->GetSource(),                                       // input filename
                                  layer->GetSequenceData(),                                 // sequence data object
                                  xLightsParent->GetOutputManager(),                              // global network info
                                  ConvertParameters::READ_MODE_IMPORT,                      // file read mode
                                  xLightsParent,                                            // xLights main frame
                                  nullptr,
                                  _plog,
                                  &media_filename,                                          // media filename
                                  layer,                                                    // data layer to fill in header info
                                  layer->GetDataSource(),                                   // output filename
                                  atoi(xml_file->GetSequenceTiming().c_str()),              // sequence timing
                                  layer->GetLORConvertParams() & 0x1,                       // turn off all channels at end
                                  (layer->GetLORConvertParams() >> 1) & 0x1,                // map empty channels (mainly LOR)
                                  (layer->GetLORConvertParams() >> 2) & 0x1 );              // map no network channels (mainly LOR)
    std::string problem;
    std::optional<xLightsFrame::ConversionScope> scope(std::in_place, xLightsParent, &problem);
    if( full_name.GetExt() == "lms" || full_name.GetExt() == "las")
    {
        FileConverter::ReadLorFile(conv_params);
    }
    else if( full_name.GetExt() == "hlsIdata" )
    {
        FileConverter::ReadHLSFile(conv_params);
    }
    else if( full_name.GetExt() == "vix" )
    {
        FileConverter::ReadVixFile(conv_params);
    }
    else if( full_name.GetExt() == "gled" )
    {
        FileConverter::ReadGlediatorFile(conv_params);
    }
    else if( full_name.GetExt() == "seq" )
    {
        FileConverter::ReadConductorFile(conv_params);
    }
    else if( full_name.GetExt() == "fseq")
    {
        FileConverter::ReadFalconFile(conv_params);
    }
    else if( full_name.GetExt() == "iseq" )
    {
        // we read only the header to fill in the channel count info
        conv_params.read_mode = ConvertParameters::READ_MODE_HEADER_ONLY;
        conv_params.media_filename = nullptr;
        FileConverter::ReadFalconFile(conv_params);
    }
    if (problem.empty())
    {
        problem = conv_params.load_problem;
    }
    if (problem.empty() && full_name.GetExt() != "iseq")
    {
        FileConverter::WriteFalconPiFile( conv_params );
    }
    scope.reset();
    if (!problem.empty())
    {
        conv_params.PlayerError(wxString::FromUTF8(problem + "\n\nThe data layer was not updated."));
    }
    //TreeCtrl_Data_Layers->SetItemText(branch_num_channels, wxString::Format("Number of Channels: %d", new_data_layer->GetNumChannels()));  FIXME update in case channel number changes
    Button_Close->Enable(true);
    _plog->Done();
}

void SeqSettingsDialog::UpdateDataLayer()
{
    // update buttons
    Button_Layer_Delete->Enable(false);
    Button_Reimport->Enable(false);
    Button_Move_Up->Enable(false);
    Button_Move_Down->Enable(false);
    wxTreeItemId root = TreeCtrl_Data_Layers->GetRootItem();
    selected_branch = TreeCtrl_Data_Layers->GetFocusedItem();
    if( !selected_branch.IsOk() ) return;
    wxTreeItemIdValue cookie;
    wxString selected_branch_name = TreeCtrl_Data_Layers->GetItemText(selected_branch);
    bool valid_branch = false;
    int num_branches = 0;
    for(wxTreeItemId branch = TreeCtrl_Data_Layers->GetFirstChild(root, cookie); branch.IsOk(); branch = TreeCtrl_Data_Layers->GetNextChild(root, cookie) )
    {
        num_branches++;
        if( branch == selected_branch )
        {
            valid_branch = true;
            selected_branch_index = num_branches-1;
        }
    }

    if( valid_branch )
    {
        if( selected_branch_name != "Nutcracker" )
        {
            Button_Layer_Delete->Enable(true);
            Button_Reimport->Enable(true);
        }
        if( selected_branch_index > 0 )
        {
            Button_Move_Up->Enable(true);
        }
        if( selected_branch_index < num_branches-1 )
        {
            Button_Move_Down->Enable(true);
        }
    }
}

void SeqSettingsDialog::OnTreeCtrl_Data_LayersBeginDrag(wxTreeEvent& event)
{
}

void SeqSettingsDialog::OnButton_Layer_DeleteClick(wxCommandEvent& event)
{
    DataLayerSet& data_layers = xml_file->GetDataLayers();
    data_layers.RemoveDataLayer(selected_branch_index);
    TreeCtrl_Data_Layers->Delete(selected_branch);
    UpdateDataLayer();
    needs_render = true;
}

void SeqSettingsDialog::OnButton_Move_UpClick(wxCommandEvent& event)
{
    wxTreeItemId prev_item = TreeCtrl_Data_Layers->GetPrevSibling(selected_branch);
    LayerTreeItemData* data = (LayerTreeItemData*)TreeCtrl_Data_Layers->GetItemData(prev_item);
    DataLayer* prev_item_layer = data->GetLayer();
    bool prev_expanded = TreeCtrl_Data_Layers->IsExpanded(prev_item);
    wxTreeItemId root = TreeCtrl_Data_Layers->GetRootItem();
    wxTreeItemId new_branch = TreeCtrl_Data_Layers->InsertItem(root, selected_branch, TreeCtrl_Data_Layers->GetItemText(prev_item), -1, -1, new LayerTreeItemData(prev_item_layer));
    wxTreeItemIdValue cookie;
    for( wxTreeItemId node = TreeCtrl_Data_Layers->GetFirstChild(prev_item, cookie); node.IsOk(); node = TreeCtrl_Data_Layers->GetNextChild(prev_item, cookie))
    {
        TreeCtrl_Data_Layers->AppendItem(new_branch, TreeCtrl_Data_Layers->GetItemText(node));
    }
    TreeCtrl_Data_Layers->Delete(prev_item);
    if( prev_expanded ) TreeCtrl_Data_Layers->Expand(new_branch);
    DataLayerSet& data_layers = xml_file->GetDataLayers();
    data_layers.MoveLayerUp(selected_branch_index);
    UpdateDataLayer();
    needs_render = true;
}

void SeqSettingsDialog::OnButton_Move_DownClick(wxCommandEvent& event)
{
    wxTreeItemId next_item = TreeCtrl_Data_Layers->GetNextSibling(selected_branch);
    LayerTreeItemData* data = (LayerTreeItemData*)TreeCtrl_Data_Layers->GetItemData(selected_branch);
    DataLayer* selected_layer = data->GetLayer();
    bool sel_expanded = TreeCtrl_Data_Layers->IsExpanded(selected_branch);
    wxTreeItemId root = TreeCtrl_Data_Layers->GetRootItem();
    wxTreeItemId new_branch = TreeCtrl_Data_Layers->InsertItem(root, next_item, TreeCtrl_Data_Layers->GetItemText(selected_branch), -1, -1, new LayerTreeItemData(selected_layer));
    wxTreeItemIdValue cookie;
    for( wxTreeItemId node = TreeCtrl_Data_Layers->GetFirstChild(selected_branch, cookie); node.IsOk(); node = TreeCtrl_Data_Layers->GetNextChild(selected_branch, cookie))
    {
        TreeCtrl_Data_Layers->AppendItem(new_branch, TreeCtrl_Data_Layers->GetItemText(node));
    }
    const int layer_index = selected_branch_index; // Delete can select another layer
    TreeCtrl_Data_Layers->Delete(selected_branch);
    if( sel_expanded ) TreeCtrl_Data_Layers->Expand(new_branch);
    DataLayerSet& data_layers = xml_file->GetDataLayers();
    data_layers.MoveLayerDown(layer_index);
    UpdateDataLayer();
    needs_render = true;
}

void SeqSettingsDialog::OnTreeCtrl_Data_LayersSelectionChanged(wxTreeEvent& event)
{
    UpdateDataLayer();
}

void SeqSettingsDialog::SetReadOnly(const wxString& reason)
{
    _readOnly = true;
    std::function<void(wxWindow*)> walk = [&](wxWindow* w) {
        for (wxWindow* child : w->GetChildren()) {
            if (child == Button_Close || child->IsTopLevel()) {
                continue;
            }
            if (wxDynamicCast(child, wxBookCtrlBase) != nullptr || wxDynamicCast(child, wxStaticText) != nullptr ||
                wxDynamicCast(child, wxStaticBox) != nullptr || wxDynamicCast(child, wxStaticBitmap) != nullptr) {
                walk(child);
                continue;
            }
            if (wxDynamicCast(child, wxControl) != nullptr || wxDynamicCast(child, wxGrid) != nullptr) {
                child->Enable(false);
                child->SetToolTip(reason);
                continue;
            }
            walk(child);
        }
    };
    walk(this);
    Button_Close->SetLabel(_("Close"));
    Button_Close->SetToolTip(reason);
    SetTitle(GetTitle() + " - " + reason);
}

void SeqSettingsDialog::OnButton_CloseClick(wxCommandEvent& event)
{
    if (_readOnly) {
        EndModal(wxID_CANCEL);
        return;
    }
    if (UpdateSequenceTiming()) {
        if (Panel_SequenceFaces != nullptr) {
            Panel_SequenceFaces->ApplyPendingRenders();
        }
        if (needs_render) {
            if (!xLightsParent->IsSequenceDataValid()) {
                EndModal(NEEDS_RENDER);
            }
            else {
                EndModal(wxID_OK);
                xLightsParent->RenderAll();
            }
        }
        else {
            EndModal(wxID_OK);
        }
    }
}

void SeqSettingsDialog::OnTreeCtrl_Data_LayersBeginLabelEdit(wxTreeEvent& event)
{
    wxTreeItemId itemId = event.GetItem();
    wxString item_text = TreeCtrl_Data_Layers->GetItemText(itemId);

    if( item_text.Contains("Data:") )
    {
        wxTreeItemId parent = TreeCtrl_Data_Layers->GetItemParent(itemId);
        LayerTreeItemData* data = (LayerTreeItemData*)TreeCtrl_Data_Layers->GetItemData(parent);
        DataLayer* layer = data->GetLayer();
        if( layer->GetName() == "Nutcracker" )
        {
            if( xml_file->GetRenderMode() == SequenceFile::CANVAS_MODE )
            {
                xml_file->SetRenderMode(SequenceFile::ERASE_MODE);
            }
            else
            {
                xml_file->SetRenderMode(SequenceFile::CANVAS_MODE);
            }
            TreeCtrl_Data_Layers->SetItemText(itemId, wxString::Format("Data: %s", xml_file->GetRenderMode()));
        }
    }

    if( !item_text.Contains("Channel Offset:") )
    {
        event.Veto();
    }
}

void SeqSettingsDialog::OnTreeCtrl_Data_LayersEndLabelEdit(wxTreeEvent& event)
{
    wxTreeItemId itemId = event.GetItem();
    wxString item_text = event.GetLabel();
    wxString val = item_text.AfterLast(' ');

    try
    {
        int channel_offset = atoi(val.c_str());
        wxTreeItemId parent = TreeCtrl_Data_Layers->GetItemParent(itemId);
        LayerTreeItemData* data = (LayerTreeItemData*)TreeCtrl_Data_Layers->GetItemData(parent);
        DataLayer* layer = data->GetLayer();
        layer->SetChannelOffset(channel_offset);
        TreeCtrl_Data_Layers->SetItemText(itemId, wxString::Format("Channel Offset: %d", channel_offset));
        event.Veto();  // text was overwritten with original change if not vetoed
    }
    catch(...)
    {
        event.Veto();
    }
}

void SeqSettingsDialog::MediaLoad(const wxString& filename)
{
    xLightsParent->ReleaseAudio(xml_file->GetMedia());
    xml_file->SetMediaFile(xLightsParent->GetShowDirectory(), ToStdString(filename), CheckBox_Overwrite_Tags->IsChecked());
    TextCtrl_Xml_Media_File->SetValue(filename);
    TextCtrl_Xml_Song->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::SONG));
    TextCtrl_Xml_Album->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::ALBUM));
    TextCtrl_Xml_Artist->SetValue(xml_file->GetHeaderInfo(HEADER_INFO_TYPES::ARTIST));
    int length_ms = 0;
    if (xml_file->GetMedia() != nullptr) length_ms = xml_file->GetMedia()->LengthMS(); // shouldnt happen but maybe if media load failed
    double length = length_ms / 1000.0f;
    xml_file->SetSequenceDuration(length);
    TextCtrl_Xml_Seq_Duration->ChangeValue(string_format("%.3f", length));
    TextCtrl_Xml_Seq_Duration->Enable(false);
    if (xml_file->GetSequenceLoaded())
    {
        xLightsParent->LoadAudioData(*xml_file);
    }
    xLightsParent->SetSequenceEnd(xml_file->GetSequenceDurationMS());
    StaticText_Warning->Hide();
    ProcessSequenceType();
    xLightsParent->UpdateSequenceLength();
    SetHash();
    ValidateWindow();
}

void SeqSettingsDialog::MediaChooser()
{
    wxFileDialog OpenDialog(this, "Choose Audio file", wxEmptyString, wxEmptyString,
        "FPP Audio Files|*.mp3;*.ogg;*.m4p;*.mp4;*.m4a;*.aac;*.wav;*.flac;*.wma;*.au;*.mkv;*.mov|"
        "xLights Audio Files|*.mp3;*.ogg;*.m4p;*.mp4;*.avi;*.wma;*.au;*.wav;*.m4a;*.mid;*.mkv;*.mov;*.mpg;*.asf;*.flv;*.mpeg;*.wmv;*.flac|"
        "xLights Sequence Package (*.zip;*.piz;*.xsqz)|*.zip;*.piz;*.xsqz",
        wxFD_OPEN | wxFD_FILE_MUST_EXIST, wxDefaultPosition);

    std::string media_directory = media_directories.empty() ? "" : media_directories.front();

    if (wxDir::Exists(media_directory))
    {
        OpenDialog.SetDirectory(media_directory);
    }
    if (!xml_file->GetMediaFile().empty())
    {
        OpenDialog.SetFilename(wxFileName(xml_file->GetMediaFile()).GetFullName());
    }
    if (!TextCtrl_Xml_Media_File->GetValue().empty())
    {
        OpenDialog.SetPath(TextCtrl_Xml_Media_File->GetValue());
    }
    if (OpenDialog.ShowModal() == wxID_OK)
    {
        wxString fDir = OpenDialog.GetDirectory();
        wxString filename = OpenDialog.GetFilename();

        wxFileName name_and_path(filename);
        name_and_path.SetPath(fDir);

        auto wxStringToFsPath = [](const wxString& pathStr) -> std::filesystem::path {
#ifdef __WXMSW__
            return std::filesystem::path(pathStr.ToStdWstring());
#else
            return std::filesystem::path(pathStr.utf8_string());
#endif
        };
        auto fsPathToWxString = [](const std::filesystem::path& path) -> wxString {
#ifdef __WXMSW__
            return wxString(path.wstring());
#else
            return wxString::FromUTF8(path.string());
#endif
        };

        wxString ext = name_and_path.GetExt().Lower();
        if (ext == "zip" || ext == "piz" || ext == "xsqz") {
            // extract audio from a sequence package
            std::filesystem::path importDir = std::filesystem::path(xLightsParent->GetShowDirectory())
                                              / "ImportedMedia" / wxStringToFsPath(name_and_path.GetName());
            ObtainAccessToURL(std::string(name_and_path.GetFullPath().utf8_string()));
            ObtainAccessToURL(std::string(fsPathToWxString(importDir).utf8_string()));
            SetCursor(wxCURSOR_WAIT);
            SequencePackage pkg(wxStringToFsPath(name_and_path.GetFullPath()),
                                xLightsParent->GetShowDirectory(),
                                std::string(xLightsParent->GetSeqXmlFileName().utf8_string()),
                                &xLightsParent->AllModels);
            pkg.Extract();
            std::filesystem::path audioFile = pkg.FindAndCopyAudio(importDir);
            SetCursor(wxCURSOR_DEFAULT);
            if (audioFile.empty()) {
                wxMessageBox("No audio file found in the selected package.", "No Audio Found", wxICON_WARNING | wxOK);
                return;
            }
            ObtainAccessToURL(std::string(fsPathToWxString(audioFile).utf8_string()));
            SetCursor(wxCURSOR_WAIT);
            MediaLoad(fsPathToWxString(audioFile));
            SetCursor(wxCURSOR_DEFAULT);

            // The package is where this sequence's effects will most likely be
            // imported from, so offer it under Import -> Open Original File.
            xml_file->RecordImportedFrom(std::string(name_and_path.GetFullPath().utf8_string()));
            PopulateImportedFrom();

            // Import any alternate audio tracks bundled in the package.
            // Tracks referenced in the XSQ but absent from the package become
            // placeholder entries (empty path, audio == nullptr) so the user can
            // see and resolve them in the Audio Tracks tab.
            auto altTracks = pkg.FindAndCopyAltAudioTracks(importDir);
            if (!altTracks.empty()) {
                std::string showDir = xLightsParent ? xLightsParent->GetShowDirectory() : std::string{};
                for (const auto& [shortname, path] : altTracks) {
                    if (!path.empty()) {
                        ObtainAccessToURL(path);
                    }
                    xml_file->AddAltTrack(showDir, path, shortname);
                }
                PopulateAudioTrackList();
            }
        } else {
            ObtainAccessToURL(std::string(fDir.utf8_string()));
            ObtainAccessToURL(std::string(name_and_path.GetFullPath().utf8_string()));
            SetCursor(wxCURSOR_WAIT);
            MediaLoad(name_and_path.GetFullPath());
            SetCursor(wxCURSOR_DEFAULT);
        }
    }
}

void SeqSettingsDialog::OnWizardMusicClick(wxCommandEvent& event)
{
    const std::string typeBefore = xml_file->GetSequenceType();
    Choice_Xml_Seq_Type->SetSelection(0);
    xml_file->SetSequenceType("Media");
    ProcessSequenceType();
    CheckBox_Overwrite_Tags->SetValue(true);
    MediaChooser();
    if (xml_file->GetMediaFile().empty()) {
        // Cancelled: stay on the choice of what to make, and Done still makes what it did before.
        Choice_Xml_Seq_Type->SetSelection(Choice_Xml_Seq_Type->FindString(typeBefore));
        xml_file->SetSequenceType(typeBefore);
        ProcessSequenceType();
        return;
    }
    WizardPage2();
}

void SeqSettingsDialog::OnWizardAnimationClick(wxCommandEvent& event)
{
    Choice_Xml_Seq_Type->SetSelection(1);
    xLightsParent->ReleaseAudio(xml_file->GetMedia());
    xml_file->SetSequenceType("Animation");
    const double defaultDur = GetDefaultSeqDurationSeconds();
    TextCtrl_Xml_Seq_Duration->ChangeValue(wxString::Format("%.3f", defaultDur));
    xml_file->SetSequenceDuration(defaultDur);
    xLightsParent->SetSequenceEnd(xml_file->GetSequenceDurationMS());
    ProcessSequenceType();
    WizardPage2();
}

void SeqSettingsDialog::OnWizardEffectClick(wxCommandEvent& event)
{
    Choice_Xml_Seq_Type->SetSelection(Choice_Xml_Seq_Type->FindString("Effect"));
    xLightsParent->ReleaseAudio(xml_file->GetMedia());
    xml_file->SetSequenceType("Effect");
    const double defaultDur = GetDefaultSeqDurationSeconds();
    TextCtrl_Xml_Seq_Duration->ChangeValue(wxString::Format("%.3f", defaultDur));
    xml_file->SetSequenceDuration(defaultDur);
    xLightsParent->SetSequenceEnd(xml_file->GetSequenceDurationMS());
    ProcessSequenceType();
    WizardPage2();
}

void SeqSettingsDialog::OnWizardCustomTimingClick(wxCommandEvent& event)
{
    CustomTimingDialog dialog(this);
    if (const int ms = GetDefaultSeqTimingMS(); ms > 0) {
        dialog.SetTiming(ms);
    }

    if (dialog.ShowModal() != wxID_OK) {
        return;
    }

    ChooseWizardTiming(dialog.GetValue());
}

void SeqSettingsDialog::ChooseWizardTiming(int ms)
{
    if (_wizardDuration != nullptr && !UpdateSequenceTiming()) {
        return;
    }
    SetWizardTiming(ms);
    if (!Button_Close->IsThisEnabled()) {
        // Shorter than one frame: stay here, the line below the frame rates says it
        RefreshWizardDoneHint();
        return;
    }
    AdvanceAfterTiming();
}

void SeqSettingsDialog::SetWizardTiming(int ms)
{
    const std::string timing = std::to_string(ms) + " ms";
    xml_file->SetSequenceTiming(timing);
    if (xml_file->HasAudioMedia()) {
        xml_file->GetMedia()->SetFrameInterval(ms);
    }
    SetTimingDisplay(timing);
    ValidateWindow();
}

void SeqSettingsDialog::AdvanceAfterTiming()
{
    if (xml_file->GetSequenceType() == "Effect") {
        if (UpdateSequenceTiming()) EndModal(wxID_OK);
    } else {
        WizardPage3();
    }
}

void SeqSettingsDialog::OnBitmapButton_lorClick(wxCommandEvent& event)
{
    Notebook_Seq_Settings->SetSelection(4);
    const wxString strFileTypes = "LOR Sequences (*.lms,*.las)|*.lms;*.las";
    if (ImportDataLayer(strFileTypes, _plog)) { _plog->Done();  WizardPage5(); }
    Notebook_Seq_Settings->SetSelection(0);
}

void SeqSettingsDialog::OnBitmapButton_vixenClick(wxCommandEvent& event)
{
    Notebook_Seq_Settings->SetSelection(4);
    const wxString strFileTypes = "Vixen Sequences (*.vix)|*.vix";
    if (ImportDataLayer(strFileTypes, _plog)) { _plog->Done(); WizardPage5(); }
    Notebook_Seq_Settings->SetSelection(0);
}

void SeqSettingsDialog::OnBitmapButton_gledClick(wxCommandEvent& event)
{
    Notebook_Seq_Settings->SetSelection(4);
    const wxString strFileTypes = "Glediator Record File (*.gled)|*.gled";
    if( ImportDataLayer(strFileTypes, _plog) ) { WizardPage5(); }
    Notebook_Seq_Settings->SetSelection(0);
}

void SeqSettingsDialog::OnBitmapButton_hlsClick(wxCommandEvent& event)
{
    Notebook_Seq_Settings->SetSelection(4);
    const wxString strFileTypes = "HLS hlsIdata Sequences(*.hlsIdata)|*.hlsIdata";
    if (ImportDataLayer(strFileTypes, _plog)) { _plog->Done(); WizardPage5(); }
    Notebook_Seq_Settings->SetSelection(0);
}

void SeqSettingsDialog::OnBitmapButton_lynxClick(wxCommandEvent& event)
{
    Notebook_Seq_Settings->SetSelection(4);
    const wxString strFileTypes = "Lynx Conductor Sequences (*.seq)|*.seq";
    if (ImportDataLayer(strFileTypes, _plog)) { _plog->Done(); WizardPage5(); }
    Notebook_Seq_Settings->SetSelection(0);
}

void SeqSettingsDialog::OnBitmapButton_xlightsClick(wxCommandEvent& event)
{
    Notebook_Seq_Settings->SetSelection(4);
    const wxString strFileTypes = "xLights/FPP Sequences(*.iseq, *.fseq)|*.iseq;*.fseq";
    if (ImportDataLayer(strFileTypes, _plog)) { _plog->Done(); WizardPage5(); }
    Notebook_Seq_Settings->SetSelection(0);
}

void SeqSettingsDialog::OnButton_QuickStartClick(wxCommandEvent& event)
{
    if (UpdateSequenceTiming()) {
        EndModal(wxID_OK);
    }
}

void SeqSettingsDialog::OnButton_skip_importClick(wxCommandEvent& event)
{
    WizardPage5();
}

void SeqSettingsDialog::OnButton_ModelsChoiceNext(wxCommandEvent& event)
{
    WizardPage4();
}

void SeqSettingsDialog::OnButton_EditMetadataClick(wxCommandEvent& event)
{
    Notebook_Seq_Settings->SetSelection(2);
}

void SeqSettingsDialog::OnButton_ImportTimingsClick(wxCommandEvent& event)
{
    Notebook_Seq_Settings->SetSelection(3);
}

void SeqSettingsDialog::OnButton_Button_WizardDoneClick(wxCommandEvent& event)
{
    if (UpdateSequenceTiming()) {
        EndModal(wxID_OK);
    }
}

void SeqSettingsDialog::OnButton_CancelClick(wxCommandEvent& event)
{
    EndModal(wxID_CANCEL);
}

void SeqSettingsDialog::OnViewSelect(wxCommandEvent& event)
{
    selected_view = (ModelsChoice->GetString(ModelsChoice->GetSelection())).ToStdString();
}

void SeqSettingsDialog::OnCheckBox1Click(wxCommandEvent& event)
{
    xml_file->setSupportsModelBlending(BlendingCheckBox->GetValue());
    xLightsParent->GetSequenceElements().SetSupportsModelBlending(BlendingCheckBox->GetValue());
}

void SeqSettingsDialog::OnButton_ModifyTimingClick(wxCommandEvent& event)
{
    if (wizard_active) {
        // Nothing to save, close or move yet: the sequence is still being made
        CustomTimingDialog dialog(this);
        dialog.SetTiming(xml_file->GetFrameMS());
        if (dialog.ShowModal() == wxID_OK) {
            SetWizardTiming(dialog.GetValue());
        }
        return;
    }

    if (wxMessageBox("Are you sure?  Modifying the timing interval will cause the sequence to be Saved, Closed, then Re-Opened.  Effects will be moved to the nearest interval", "Are you sure?", wxYES_NO | wxCENTER, this) == wxNO)
    {
        return;
    }

    CustomTimingDialog dialog(this);
    int start_ms = xml_file->GetFrameMS();
    dialog.SetTiming(start_ms);

    if( dialog.ShowModal() == wxID_OK )
    {
        if( start_ms < dialog.GetValue() )
        {
            if (wxMessageBox("Are you sure? Moving to a larger timing interval may truncate small effects?", "Are you sure?", wxYES_NO | wxCENTER, this) == wxNO)
            {
                return;
            }
        }

        SetTimingDisplay(dialog.GetTiming());
        xml_file->SetSequenceTiming(dialog.GetTiming());
        xLightsParent->SetSequenceTiming(wxAtoi(dialog.GetTiming()));
        xLightsParent->SaveSequence();
        wxString name = xml_file->GetFullPath();
        xLightsParent->CloseSequence();
        xLightsParent->OpenSequence( name, nullptr );
        xml_file = xLightsParent->CurrentSeqXmlFile;
    }
}

void SeqSettingsDialog::OnButton_DownloadClick(wxCommandEvent& event)
{
    if (xLightsParent->CurrentDir == "") {
        wxMessageBox("Show folder invalid. Download aborted.");
        return;
    }

    VendorMusicDialog dlg(this);
    if (dlg.DlgInit(TextCtrl_Hash->GetValue().ToStdString(), ToStdString(xLightsParent->CurrentDir)))
    {
        dlg.ShowModal();
    }
    else
    {
        DisplayError("Nothing available for this song.", this);
    }
}

void SeqSettingsDialog::OnRenderModeChoiceSelect(wxCommandEvent& event)
{
    xml_file->SetRenderMode(RenderModeChoice->GetStringSelection());
    UpdateDataLayer();
}

void SeqSettingsDialog::ValidateWindow()
{
    bool ok = true;
    wxString problem;
    double duration = wxAtof(TextCtrl_Xml_Seq_Duration->GetValue());
    if (duration <= 0.0) {
        ok = false;
        problem = "Enter a duration longer than 0 seconds.";
    }
    else if (duration > 3600.0) {
        problem = "Longer than an hour: xLights can run out of memory and crash.";
    }
    bool canChooseRate = ok;
    if (wizard_active) {
        using SequencerDialogs::WizardDone;
        const WizardDone done = WizardDoneMakes();
        ok = SequencerDialogs::WizardCanCreate(done);
        canChooseRate = ok || done == WizardDone::ShorterThanFrame;
        if (done == WizardDone::NoAudioFile) {
            problem = _("A musical sequence needs an audio file.");
        } else if (done == WizardDone::NoAudio) {
            problem = _("The audio file could not be read.");
        } else if (done == WizardDone::WrongDuration) {
            problem = _("Enter at least 0.05 seconds, with a point for decimals (45.5).");
        } else if (done == WizardDone::ShorterThanFrame) {
            problem = wxString::Format(_("Shorter than one frame (%d ms)."), xml_file->GetFrameMS());
        }
    }
    StaticText_DurationProblem->SetLabelText(problem);
    if (StaticText_DurationProblem->IsShown() == problem.empty()) {
        StaticText_DurationProblem->Show(!problem.empty());
        PanelInfo->Layout();
    }

    if (Button_WizardDone != nullptr) Button_WizardDone->Enable(ok);
    Button_Close->Enable(ok);
    if (Button_QuickStart != nullptr) Button_QuickStart->Enable(ok);
    if (_wizardDoneHint != nullptr) {
        // The frame rates lead to the next page or create the sequence. The line below them says what is wrong.
        // A higher one can make room for a frame.
        for (wxWindow* window : Panel_Wizard->GetChildren()) {
            if (dynamic_cast<wxButton*>(window) != nullptr) {
                window->Enable(canChooseRate);
            }
        }
    }
}

void SeqSettingsDialog::OnButton_EmailSendClick(wxCommandEvent& event)
{
    auto link = TextCtrl_Xml_Author_Email->GetValue().Trim();
    if (!link.Lower().StartsWith("mailto")) {
        link = "mailto://" + link;
    }
    ::wxLaunchDefaultBrowser(link);
}

void SeqSettingsDialog::OnButton_WebsiteOpenClick(wxCommandEvent& event)
{
    auto link = TextCtrl_Xml_Website->GetValue().Trim();
    if (!link.Lower().StartsWith("http")) {
        link = "http://" + link;
    }
    ::wxLaunchDefaultBrowser(link);
}

void SeqSettingsDialog::OnButton_MusicOpenClick(wxCommandEvent& event)
{
    auto link = TextCtrl_Xml_Music_Url->GetValue().Trim();
    if (!link.Lower().StartsWith("http"))
    {
        link = "http://" + link;
    }
    ::wxLaunchDefaultBrowser(link);
}

void SeqSettingsDialog::OnButton_AddMillisecondsClick(wxCommandEvent& event) {
    const std::string inputFile = TextCtrl_Xml_Media_File->GetValue();
    wxFileName inFile(inputFile);
    const std::string mp3dur = TextCtrl_Xml_Seq_Duration->GetValue();
    const std::string pre = TextCtrl_Premilliseconds->GetValue().Trim(true).Trim(false);
    const std::string post = TextCtrl_Postmilliseconds->GetValue().Trim(true).Trim(false);

    if (pre.empty() || post.empty()) {
        wxMessageBox("Enter a number in Add Before and in Add After. It can be 0.");
        return;
    }
    auto const f_mp3dur = std::strtof(mp3dur.c_str(), nullptr);
    if (fp_equal(0.0F, std::strtof(pre.c_str(), nullptr)) && fp_equal(0.0F, std::strtof(post.c_str(), nullptr))) {
        wxMessageBox("Add Before and Add After are both 0, so there is nothing to change.");
        return;
    }
    if (fp_equal(0.0F, f_mp3dur)) {
        wxMessageBox("Audio duration is invalid.");
        return;
    }

    std::string outputFile;
    size_t const lastDot = inputFile.find_last_of('.');
    // If there is an extension, insert "silence" before the extension, else after
    if (lastDot != std::string::npos) {
        outputFile = inputFile.substr(0, lastDot) + "_" + pre + "_" + post + inputFile.substr(lastDot);
    } else {
        outputFile = inputFile + "_" + pre + "_" + post;
    }
    wxFileName targetFile(outputFile);

    struct musicEdit {
        std::string file;
        double start;
        double length;
        double sourceoffset;
        double fadein;
        double fadeout;
        double volume;
        bool crossfadein;
        bool crossfadeout;
        musicEdit(const std::string& f, double s, double l, double so, double fi, double fo, double v, bool cfi, bool cfo) :
            file(f), start(s), length(l), sourceoffset(so), fadein(fi), fadeout(fo), volume(v), crossfadein(cfi), crossfadeout(cfo) {
        }
    };
    std::list<musicEdit> edits;
    AudioManager* firstAudio = nullptr;
    double pre_sec = std::strtod(pre.c_str(), nullptr) / 1000.0;
    double post_sec = std::strtod(post.c_str(), nullptr) / 1000.0;
    std::string filename = inFile.GetFullName();

    if (pre_sec >= 0 && post_sec >= 0) {                                                                //Add silence at both front and back
        edits.push_back(musicEdit(filename, 0, pre_sec, 0, 0, 0, 0, false, false));
        edits.push_back(musicEdit(filename, pre_sec, f_mp3dur, 0, 0, 0, 1, false, false));
        edits.push_back(musicEdit(filename, pre_sec + f_mp3dur, post_sec, 0, 0, 0, 0, false, false));
    } else if (pre_sec >= 0 && post_sec < 0) {                                                          //Add silence at front and trim from the end
        edits.push_back(musicEdit(filename, 0, pre_sec, 0, 0, 0, 0, false, false));
        double main_length = f_mp3dur + post_sec;
        if (main_length > 0) {
            edits.push_back(musicEdit(filename, pre_sec, main_length, 0, 0, 0, 1, false, false));
        }
    } else if (pre_sec < 0 && post_sec >= 0) {                                                          //Trim from front and add silence at back
        double source_offset = -pre_sec;
        double main_length = f_mp3dur - source_offset;
        if (main_length > 0) {
            edits.push_back(musicEdit(filename, 0, main_length, source_offset, 0, 0, 1, false, false));
            edits.push_back(musicEdit(filename, main_length, post_sec, 0, 0, 0, 0, false, false));
        }
    } else {                                                                                            //Trim from both front and back
        double source_offset = -pre_sec;
        double trim_end = -post_sec;
        double main_length = f_mp3dur - source_offset - trim_end;
        if (main_length > 0) {
            edits.push_back(musicEdit(filename, 0, main_length, source_offset, 0, 0, 1, false, false));
        }
    }

    wxString music = inputFile;

    std::map<std::string, std::unique_ptr<AudioManager>> sourceSongs;
    double outputLength{ 0.0 };
    long sampleRate{ -1 };
    for (const auto& it : edits) {
        outputLength = std::max(outputLength, it.start + it.length);
        auto& song = sourceSongs[it.file];
        if (song == nullptr) {
            song = std::make_unique<AudioManager>(music);
        }
        if (firstAudio == nullptr) {
            firstAudio = song.get();
        }
    }
    for (const auto& it : sourceSongs) {
        sampleRate = it.second->GetRate();
    }

    long const totalSamples = sampleRate * outputLength;
    std::vector<float> left(totalSamples);
    std::vector<float> right(totalSamples);

    for (const auto& it : edits) {
        // silence edits contribute nothing; the output is already zeroed
        if (it.volume == 0) {
            continue;
        }
        auto* audio = sourceSongs[it.file].get();
        if (audio != nullptr) {
            if (audio->GetFrameInterval() < 0) {
                audio->SetFrameInterval(20);
            }
            audio->GetRawLeftData(audio->GetTrackSize() - 1);

            long const startOutput = sampleRate * it.start;
            long const outputSamples = sampleRate * it.length;
            wxASSERT(startOutput + outputSamples - 1 <= totalSamples);
            long const startSample = audio->GetRate() * it.sourceoffset;
            // The edit length comes from the sequence duration field, which can be longer than the decoded track
            long const inputSamples = std::min({ (long)(audio->GetRate() * it.length),
                                                 (long)audio->GetTrackSize() - startSample,
                                                 totalSamples - startOutput });
            if (inputSamples <= 0 || startSample < 0 || startOutput < 0) {
                continue;
            }

            float* lsource = audio->GetRawLeftDataPtr(startSample);
            float* rsource = audio->GetRawRightDataPtr(startSample);
            if (lsource == nullptr) {
                continue;
            }
            long const fadeinsamples = it.fadein * audio->GetRate();
            long const fadeoutsamples = it.fadeout * audio->GetRate();
            long const fadeoutstart = inputSamples - fadeoutsamples;

            for (long i = 0; i < inputSamples; i++) {
                float l = lsource[i] * it.volume;
                float r;
                if (rsource != nullptr) {
                    r = rsource[i] * it.volume;
                } else {
                    r = l;
                }
                if (i < fadeinsamples) {
                    if (it.crossfadein) {
                        double f = log10((double)i / fadeinsamples + 0.1) * 10.0 / 11.0;
                        if (f < 0) {
                            f = 0.0;
                        }
                        if (f > 1) {
                            f = 1.0;
                        }
                        l *= f;
                        r *= f;
                    } else {
                        double f = pow(10.0, ((double)i / fadeinsamples - 1.0) - 0.1) * 1.1;
                        if (f < 0) {
                            f = 0.0;
                        }
                        if (f > 1) {
                            f = 1.0;
                        }
                        l *= f;
                        r *= f;
                    }
                }
                if (i > fadeoutstart) {
                    if (it.crossfadeout) {
                        double f = 1.0 - log10((double)(inputSamples - i) / fadeinsamples + 0.1) * 10.0 / 11.0;
                        if (f < 0) {
                            f = 0.0;
                        }
                        if (f > 1) {
                            f = 1.0;
                        }
                        l *= f;
                        r *= f;
                    } else {
                        double f = 1.0 - pow(10.0, ((double)(inputSamples - i) / fadeinsamples - 1.0) - 0.1) * 1.1;
                        if (f < 0) {
                            f = 0.0;
                        }
                        if (f > 1) {
                            f = 1.0;
                        }
                        l *= f;
                        r *= f;
                    }
                }
                left[startOutput + i] += l;
                right[startOutput + i] += r;
            }
        }
    }

    // Clip it
    for (auto& it : left) {
        if (it > 1.0) {
            it = 1.0;
        }
    }
    for (auto& it : right) {
        if (it > 1.0) {
            it = 1.0;
        }
    }

#ifdef __WXOSX__
    // Cannot generate MP3's, change to AAC/m4a (which has better quality anyway)
    wxFileName fn = targetFile;
    if (fn.GetExt() == "mp3") {
        fn.SetExt("m4a");
        targetFile = fn.GetFullPath();
    }
#endif

    if (!AudioManager::EncodeAudio(left,
                                    right,
                                    sampleRate,
                                    targetFile.GetFullPath(),
                                    firstAudio)) {
        wxMessageBox("Error creating audio file. See log for details.");
    } else {
        wxMessageBox("Audio file created successfully, " + targetFile.GetFullPath() + " Please choose the new media file for your sequence.");
    }
}

// ---------------------------------------------------------------------------
// Audio Tracks tab
// ---------------------------------------------------------------------------

void SeqSettingsDialog::PopulateAudioTrackList()
{
    if (ListCtrl_AudioTracks == nullptr) return;

    ListCtrl_AudioTracks->DeleteAllItems();

    // Row 0: main track (always present)
    {
        wxListItem item;
        item.SetId(0);
        item.SetText(_("Main"));
        ListCtrl_AudioTracks->InsertItem(item);
        std::string mainPath = xml_file->GetMedia() ? xml_file->GetMedia()->FileName() : xml_file->GetMediaFile();
        ListCtrl_AudioTracks->SetItem(0, 1, mainPath.empty() ? _("(none)") : wxString(mainPath));
    }

    // Alt tracks
    for (int i = 0; i < xml_file->GetAltTrackCount(); i++) {
        const AlternateAudioTrack& t = xml_file->GetAltTrack(i);
        wxString displayName = xml_file->GetAltTrackDisplayName(i);
        long row = ListCtrl_AudioTracks->InsertItem(i + 1, displayName);
        wxString pathLabel = t.path.empty() ? _("(not found)") : wxString(t.path);
        if (t.audio == nullptr && !t.path.empty()) pathLabel = wxString("\u26A0 ") + pathLabel;
        ListCtrl_AudioTracks->SetItem(row, 1, pathLabel);
        ListCtrl_AudioTracks->SetItemData(row, i + 1);
    }

    Button_AudioRemove->Disable();
    Button_AudioChangeFile->Disable();
    Button_AudioEditShortname->Disable();
}

void SeqSettingsDialog::OnButton_AudioAddClick(wxCommandEvent& /*event*/)
{
    wxString filter = _("Audio Files|*.mp3;*.ogg;*.flac;*.wav;*.m4a;*.aac;*.wma;*.aiff;*.aif|All Files|*.*");
    wxString startDir;
    auto* cfg = GetXLightsConfig();
    if (!cfg->Read("LastAudioDir", &startDir) || startDir.empty()) {
        startDir = xLightsParent ? wxString(xLightsParent->GetShowDirectory()) : wxString{};
    }
    wxFileDialog dlg(this, _("Choose Audio File"), startDir, wxEmptyString, filter, wxFD_OPEN | wxFD_MULTIPLE | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) {
        return;
    }

    cfg->Write("LastAudioDir", dlg.GetDirectory());
    wxArrayString paths;
    dlg.GetPaths(paths);
    std::string const showDir = xLightsParent ? xLightsParent->GetShowDirectory() : std::string{};
    for (auto const& path : paths) {
        ObtainAccessToURL(path.ToStdString());
        xml_file->AddAltTrack(showDir, path.ToStdString());
    }
    PopulateAudioTrackList();
}

void SeqSettingsDialog::OnButton_AudioRemoveClick(wxCommandEvent& /*event*/)
{
    long sel = ListCtrl_AudioTracks->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (sel <= 0) return; // row 0 is Main, not removable
    int idx = (int)sel - 1;
    if (xLightsParent != nullptr) {
        xLightsParent->ReleaseAltAudioTrack(idx, true);
    }
    xml_file->RemoveAltTrack(idx);
    PopulateAudioTrackList();
}

void SeqSettingsDialog::OnButton_AudioChangeFileClick(wxCommandEvent& /*event*/)
{
    long sel = ListCtrl_AudioTracks->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (sel <= 0) return;
    int idx = (int)sel - 1;

    wxString filter = _("Audio Files|*.mp3;*.ogg;*.flac;*.wav;*.m4a;*.aac;*.wma;*.aiff;*.aif|All Files|*.*");
    wxString startDir;
    auto* cfg = GetXLightsConfig();
    if (!cfg->Read("LastAudioDir", &startDir) || startDir.empty())
        startDir = xLightsParent ? wxString(xLightsParent->GetShowDirectory()) : wxString{};
    wxFileDialog dlg(this, _("Choose Audio File"), startDir, wxEmptyString, filter, wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) return;

    cfg->Write("LastAudioDir", dlg.GetDirectory());
    wxString newPath = dlg.GetPath();
    ObtainAccessToURL(newPath.ToStdString());
    std::string showDir = xLightsParent ? xLightsParent->GetShowDirectory() : std::string{};
    if (xLightsParent != nullptr) {
        xLightsParent->ReleaseAltAudioTrack(idx, false);
    }
    xml_file->SetAltTrackPath(showDir, idx, newPath.ToStdString());
    PopulateAudioTrackList();
}

void SeqSettingsDialog::OnButton_AudioEditShortnameClick(wxCommandEvent& /*event*/)
{
    long sel = ListCtrl_AudioTracks->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (sel < 0) return;

    if (sel == 0) {
        // Main track: no shortname to edit
        wxMessageBox(_("The main track label cannot be changed."), _("Audio Tracks"), wxOK | wxICON_INFORMATION, this);
        return;
    }

    int idx = (int)sel - 1;
    wxString current = xml_file->GetAltTrack(idx).shortname;
    wxTextEntryDialog dlg(this, _("Enter a short name for this track (leave empty for auto-name):"),
                          _("Edit Track Name"), current);
    if (dlg.ShowModal() != wxID_OK) return;

    xml_file->SetAltTrackShortname(idx, dlg.GetValue().ToStdString());
    PopulateAudioTrackList();
}

void SeqSettingsDialog::OnButton_SetDefaultDurationClick(wxCommandEvent& /*event*/)
{
    // Refuse a duration that would make every new sequence unusable: 0 frames
    // reads as "no sequence loaded", which disables Sequence Settings and Save
    // and so cannot be undone from the UI.
    if (wxAtof(TextCtrl_Xml_Seq_Duration->GetValue()) <= 0.0) {
        wxMessageBox(_("A default duration must be greater than zero."),
                     _("Set Default"), wxOK | wxICON_WARNING, this);
        return;
    }
    auto* cfg = GetXLightsConfig();
    cfg->Write("DefaultSeqDuration", TextCtrl_Xml_Seq_Duration->GetValue());
    if (m_activeDefaultBtn) {
        m_activeDefaultBtn->SetLabel(_("Set Default"));
    }
    m_activeDefaultBtn = Button_SetDefaultDuration;
    Button_SetDefaultDuration->SetLabel(_("Saved!"));
    m_defaultSavedTimer.StartOnce(1500);
}

void SeqSettingsDialog::OnButton_SetDefaultTimingClick(wxCommandEvent& /*event*/)
{
    if (wxAtoi(xml_file->GetSequenceTiming()) <= 0) {
        wxMessageBox(_("A default timing must be greater than zero."),
                     _("Set Default"), wxOK | wxICON_WARNING, this);
        return;
    }
    auto* cfg = GetXLightsConfig();
    cfg->Write("DefaultSeqTiming", xml_file->GetSequenceTiming());
    if (m_activeDefaultBtn) {
        m_activeDefaultBtn->SetLabel(_("Set Default"));
    }
    m_activeDefaultBtn = Button_SetDefaultTiming;
    Button_SetDefaultTiming->SetLabel(_("Saved!"));
    m_defaultSavedTimer.StartOnce(1500);
}

void SeqSettingsDialog::OnDefaultSavedTimer(wxTimerEvent& /*event*/)
{
    if (m_activeDefaultBtn) {
        m_activeDefaultBtn->SetLabel(_("Set Default"));
        m_activeDefaultBtn = nullptr;
    }
}

void SeqSettingsDialog::OnListCtrl_AudioTracksActivated(wxListEvent& event)
{
    // Double-click → edit shortname
    long sel = event.GetIndex();
    if (sel < 0) return;
    wxCommandEvent dummy;
    if (sel == 0) {
        // For Main row activation, allow browsing for a new main media file
        MediaChooser();
        return;
    }
    OnButton_AudioEditShortnameClick(dummy);
}

void SeqSettingsDialog::PopulateImportedFrom()
{
    const int sel = ListBox_Xml_ImportedFrom->GetSelection();
    ListBox_Xml_ImportedFrom->Clear();
    for (auto const& donor : xml_file->GetImportedFrom()) {
        ListBox_Xml_ImportedFrom->Append(wxString::FromUTF8(donor));
    }
    if (sel != wxNOT_FOUND && sel < (int)ListBox_Xml_ImportedFrom->GetCount()) {
        ListBox_Xml_ImportedFrom->SetSelection(sel);
    }
    UpdateImportedFromButtons();
}

void SeqSettingsDialog::UpdateImportedFromButtons()
{
    const bool selected = ListBox_Xml_ImportedFrom->GetSelection() != wxNOT_FOUND;
    Button_ImportedFrom_Change->Enable(selected);
    Button_ImportedFrom_Remove->Enable(selected);
}

bool SeqSettingsDialog::PickImportedFromFile(wxString& path)
{
    wxString dir = path.IsEmpty() ? wxString::FromUTF8(xLightsParent->GetShowDirectory()) : wxFileName(path).GetPath();
    wxFileDialog dlg(this, _("Choose the sequence effects were imported from"), dir, wxFileName(path).GetFullName(),
                     _("xLights Sequences (*.xsq)|*.xsq|All files (*.*)|*.*"), wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dlg.ShowModal() != wxID_OK) {
        return false;
    }
    path = dlg.GetPath();
    ObtainAccessToURL(path.utf8_string());
    return true;
}

void SeqSettingsDialog::OnListBox_ImportedFromSelect(wxCommandEvent& event)
{
    UpdateImportedFromButtons();
}

void SeqSettingsDialog::OnListBox_ImportedFromDClick(wxCommandEvent& event)
{
    OnButton_ImportedFrom_ChangeClick(event);
}

void SeqSettingsDialog::OnButton_ImportedFrom_AddClick(wxCommandEvent& event)
{
    wxString path;
    if (!PickImportedFromFile(path)) {
        return;
    }
    xml_file->RecordImportedFrom(path.utf8_string());
    PopulateImportedFrom();
    ListBox_Xml_ImportedFrom->SetSelection(0);
    UpdateImportedFromButtons();
}

void SeqSettingsDialog::OnButton_ImportedFrom_ChangeClick(wxCommandEvent& event)
{
    const int sel = ListBox_Xml_ImportedFrom->GetSelection();
    auto donors = xml_file->GetImportedFrom();
    if (sel == wxNOT_FOUND || sel >= (int)donors.size()) {
        return;
    }
    wxString path = wxString::FromUTF8(donors[sel]);
    if (!PickImportedFromFile(path)) {
        return;
    }
    donors[sel] = path.utf8_string();
    xml_file->SetImportedFrom(donors);
    PopulateImportedFrom();
}

void SeqSettingsDialog::OnButton_ImportedFrom_RemoveClick(wxCommandEvent& event)
{
    const int sel = ListBox_Xml_ImportedFrom->GetSelection();
    auto donors = xml_file->GetImportedFrom();
    if (sel == wxNOT_FOUND || sel >= (int)donors.size()) {
        return;
    }
    donors.erase(donors.begin() + sel);
    xml_file->SetImportedFrom(donors);
    PopulateImportedFrom();
    if (ListBox_Xml_ImportedFrom->GetCount() > 0) {
        ListBox_Xml_ImportedFrom->SetSelection(std::min(sel, (int)ListBox_Xml_ImportedFrom->GetCount() - 1));
    }
    UpdateImportedFromButtons();
}
