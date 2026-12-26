/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "CharMapDialog.h"

#include <algorithm>
#include <functional>

#include <wx/choice.h>
#include <wx/dcbuffer.h>
#include <wx/display.h>
#include <wx/intl.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/window.h>

namespace {
    constexpr int COLS = 16;
    constexpr int ROWS = 8;
    constexpr int PAGE_SIZE = COLS * ROWS;
    constexpr int LAST_CODE = 0x10FFFF;
    constexpr int LAST_PAGE = LAST_CODE / PAGE_SIZE + 1;

    struct Block {
        const char* name;
        int first;
        int last;
    };
    const Block BLOCKS[] = {
        { "Letters and numbers", 0x20, 0x24F },
        { "Arrows", 0x2190, 0x21FF },
        { "Math symbols", 0x2200, 0x22FF },
        { "Shapes", 0x2580, 0x25FF },
        { "Symbols", 0x2600, 0x26FF },
        { "Dingbats", 0x2700, 0x27BF },
        { "Emoji: pictures", 0x1F300, 0x1F5FF },
        { "Emoji: faces", 0x1F600, 0x1F64F },
        { "Emoji: transport", 0x1F680, 0x1F6FF },
        { "Emoji: people and animals", 0x1F900, 0x1F9FF },
        { "Emoji: more", 0x1FA70, 0x1FAFF },
    };

    bool IsValidUnicode(int c) {
        return c >= 32 && c <= LAST_CODE && (c < 0xD800 || c > 0xDFFF);
    }
}

class CharMapGrid : public wxWindow
{
public:
    std::function<void()> onSelect;
    std::function<void()> onAccept;

    CharMapGrid(wxWindow* parent, const wxFont& font) :
        wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_THEME | wxFULL_REPAINT_ON_RESIZE),
        _font(font.IsOk() ? font : parent->GetFont())
    {
        SetBackgroundStyle(wxBG_STYLE_PAINT);
        SetMinClientSize(FromDIP(wxSize(COLS * 28, ROWS * 28)));
        Bind(wxEVT_PAINT, &CharMapGrid::OnPaint, this);
        Bind(wxEVT_CHAR_HOOK, &CharMapGrid::OnKey, this);
        Bind(wxEVT_LEFT_DOWN, [this](wxMouseEvent& event) {
            SetFocus();
            Select(CodeAt(event.GetPosition()));
        });
        Bind(wxEVT_LEFT_DCLICK, [this](wxMouseEvent& event) {
            if (IsValidUnicode(CodeAt(event.GetPosition()))) {
                onAccept();
            }
        });
        auto redraw = [this](wxFocusEvent& event) { Refresh(); event.Skip(); };
        Bind(wxEVT_SET_FOCUS, redraw);
        Bind(wxEVT_KILL_FOCUS, redraw);
    }

    int GetSelected() const { return _selected; }
    int GetPage() const { return _selected / PAGE_SIZE; }

    void Select(int code)
    {
        if (!IsValidUnicode(code)) {
            return;
        }
        _selected = code;
        Refresh();
        onSelect();
    }

private:
    wxRect CellRect(int cell) const
    {
        const wxSize size = GetClientSize();
        const int col = cell % COLS;
        const int row = cell / COLS;
        const int left = size.x * col / COLS;
        const int top = size.y * row / ROWS;
        return wxRect(left, top, size.x * (col + 1) / COLS - left, size.y * (row + 1) / ROWS - top);
    }

    int CodeAt(const wxPoint& pos) const
    {
        for (int i = 0; i < PAGE_SIZE; ++i) {
            if (CellRect(i).Contains(pos)) {
                return GetPage() * PAGE_SIZE + i;
            }
        }
        return -1;
    }

    void OnPaint(wxPaintEvent&)
    {
        wxAutoBufferedPaintDC dc(this);
        const wxColour bg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOW);
        const wxColour fg = wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT);
        dc.SetBackground(wxBrush(bg));
        dc.Clear();

        const wxSize cell = CellRect(0).GetSize();
        wxFont font = _font;
        font.SetPixelSize(wxSize(0, std::max(1, std::min(cell.x, cell.y) * 6 / 10)));
        dc.SetFont(font);
        dc.SetPen(*wxTRANSPARENT_PEN);
        for (int i = 0; i < PAGE_SIZE; ++i) {
            const int code = GetPage() * PAGE_SIZE + i;
            if (!IsValidUnicode(code)) {
                continue;
            }
            const wxRect rect = CellRect(i);
            if (code == _selected) {
                dc.SetBrush(wxBrush(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT)));
                dc.DrawRectangle(rect);
            }
            dc.SetTextForeground(code == _selected ? wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHTTEXT) : fg);
            dc.DrawLabel(wxString(wxUniChar(code)), rect, wxALIGN_CENTER);
        }
    }

    void OnKey(wxKeyEvent& event)
    {
        int code = _selected;
        switch (event.GetKeyCode()) {
        case WXK_LEFT:
            --code;
            break;
        case WXK_RIGHT:
            ++code;
            break;
        case WXK_UP:
            code -= COLS;
            break;
        case WXK_DOWN:
            code += COLS;
            break;
        case WXK_PAGEUP:
            code -= PAGE_SIZE;
            break;
        case WXK_PAGEDOWN:
            code += PAGE_SIZE;
            break;
        case WXK_HOME:
            code = std::max(32, GetPage() * PAGE_SIZE);
            break;
        case WXK_END:
            code = GetPage() * PAGE_SIZE + PAGE_SIZE - 1;
            break;
        default:
            event.Skip();
            return;
        }
        if (code >= 0xD800 && code <= 0xDFFF) {
            code = code > _selected ? 0xE000 : 0xD7FF;
        }
        Select(code);
    }

    wxFont _font;
    int _selected = 32;
};

CharMapDialog::CharMapDialog(wxWindow* parent, wxFont font, int charCode) :
    wxDialog(parent, wxID_ANY, _("Choose a Character"), wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX),
    _charCode(charCode)
{
    const int gap = FromDIP(10);
    const int halfGap = FromDIP(5);

    auto* top = new wxBoxSizer(wxHORIZONTAL);
    top->Add(new wxStaticText(this, wxID_ANY, _("Go to")), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, halfGap);
    Choice_Block = new wxChoice(this, wxID_ANY);
    for (const auto& block : BLOCKS) {
        Choice_Block->Append(wxGetTranslation(block.name));
    }
    top->Add(Choice_Block, 0, wxALIGN_CENTER_VERTICAL);
    top->AddStretchSpacer();
    top->Add(new wxStaticText(this, wxID_ANY, _("Page")), 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, halfGap);
    SpinCtrl_Page = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS | wxTE_PROCESS_ENTER, 1, LAST_PAGE, 1);
    top->Add(SpinCtrl_Page, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, halfGap);
    top->Add(new wxStaticText(this, wxID_ANY, wxString::Format(_("of %d"), LAST_PAGE)), 0, wxALIGN_CENTER_VERTICAL);

    _grid = new CharMapGrid(this, font);

    auto* bottom = new wxBoxSizer(wxHORIZONTAL);
    StaticText_Character = new wxStaticText(this, wxID_ANY, "W", wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxALIGN_CENTRE_HORIZONTAL);
    wxFont large = font.IsOk() ? font : GetFont();
    large.SetPixelSize(wxSize(0, FromDIP(32)));
    StaticText_Character->SetFont(large);
    StaticText_Character->SetMinSize(FromDIP(wxSize(56, 48)));
    bottom->Add(StaticText_Character, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, halfGap);
    StaticText_Code = new wxStaticText(this, wxID_ANY, "U+10FFFF (1114111)");
    StaticText_Code->SetMinSize(StaticText_Code->GetBestSize());
    bottom->Add(StaticText_Code, 0, wxALIGN_CENTER_VERTICAL);
    bottom->AddStretchSpacer();
    bottom->Add(CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxALIGN_CENTER_VERTICAL);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(top, 0, wxEXPAND | wxALL, gap);
    sizer->Add(_grid, 1, wxEXPAND | wxLEFT | wxRIGHT, gap);
    sizer->Add(bottom, 0, wxEXPAND | wxALL, gap);

    _grid->onSelect = [this]() { UpdateSelection(); };
    _grid->onAccept = [this]() {
        _charCode = _grid->GetSelected();
        EndModal(wxID_OK);
    };
    Choice_Block->Bind(wxEVT_CHOICE, [this](wxCommandEvent& event) { _grid->Select(BLOCKS[event.GetSelection()].first); });
    auto changePage = [this]() {
        const int page = SpinCtrl_Page->GetValue() - 1;
        if (page != _grid->GetPage()) {
            ShowPage(page);
        }
    };
    SpinCtrl_Page->Bind(wxEVT_SPINCTRL, [changePage](wxSpinEvent&) { changePage(); });
    // Enter goes to the typed page and does not close the dialog.
    SpinCtrl_Page->Bind(wxEVT_TEXT_ENTER, [changePage](wxCommandEvent&) { changePage(); });
    Bind(wxEVT_BUTTON, [this](wxCommandEvent& event) {
        _charCode = _grid->GetSelected();
        event.Skip();
    }, wxID_OK);

    _grid->Select(IsValidUnicode(charCode) ? charCode : 32);

    SetSizerAndFit(sizer);
    wxSize size = FromDIP(wxSize(700, 480));
    size.IncTo(GetSize());
    size.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(size);
    CenterOnParent();
    _grid->SetFocus();
}

CharMapDialog::~CharMapDialog()
{
}

void CharMapDialog::ShowPage(int page)
{
    // The same place on the new page, or the nearest character that can be used.
    int code = page * PAGE_SIZE + _grid->GetSelected() % PAGE_SIZE;
    if (code < 32) {
        code += 32;
    }
    if (code >= 0xD800 && code <= 0xDFFF) {
        code = page > _grid->GetPage() ? 0xE000 : 0xD7FF;
    }
    _grid->Select(code);
}

void CharMapDialog::UpdateSelection()
{
    const int code = _grid->GetSelected();
    const int page = _grid->GetPage();
    if (SpinCtrl_Page->GetValue() != page + 1) {
        SpinCtrl_Page->SetValue(page + 1);
    }
    int selected = wxNOT_FOUND;
    for (size_t i = 0; i < WXSIZEOF(BLOCKS); ++i) {
        if (code >= BLOCKS[i].first && code <= BLOCKS[i].last) {
            selected = (int)i;
        }
    }
    Choice_Block->SetSelection(selected);
    StaticText_Character->SetLabelText(wxString(wxUniChar(code)));
    StaticText_Code->SetLabelText(wxString::Format("U+%04X (%d)", code, code));
}
