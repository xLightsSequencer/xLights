
/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "CommandPaletteDialog.h"
#include "app-shell/KeyBindings.h"
#include "effects/EffectManager.h"
#include "effects/RenderableEffect.h"
#include "effectpanels/EffectIconCache.h"
#include "shared/utils/wxUtilities.h"

#include <wx/menu.h>
#include <wx/vlbox.h>
#include <wx/dcclient.h>
#include <wx/display.h>
#include <wx/settings.h>
#include <wx/stattext.h>

#ifdef __WXMAC__
#include <objc/objc.h>
#include <objc/message.h>
#endif

#include <algorithm>
#include <map>

// --- Colors, all mixed from the system's so they follow light and dark mode ---
namespace {
    wxColour Blend(const wxColour& over, const wxColour& under, double amount) {
        auto mix = [amount](unsigned char o, unsigned char u) { return wxColour::AlphaBlend(o, u, amount); };
        return wxColour(mix(over.Red(), under.Red()), mix(over.Green(), under.Green()), mix(over.Blue(), under.Blue()));
    }

    struct PaletteColours {
        const wxColour background = wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOX);
        const wxColour text = wxSystemSettings::GetColour(wxSYS_COLOUR_LISTBOXTEXT);
        const wxColour accent = wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHT);
        const wxColour match = CyanOrBlue();
        const wxColour dimText = Blend(text, background, 0.65);
        const wxColour border = Blend(text, background, 0.25);
        const wxColour field = Blend(text, background, 0.08); // the search box, badges and the row under the mouse
        const wxColour selected = Blend(accent, background, 0.3); // light enough to keep the normal text colors
    };

    constexpr int CP_ROW_HEIGHT = 34;
    constexpr int CP_H_PAD = 16;
}

// --- Fuzzy match position tracking ---
static std::vector<size_t> GetFuzzyMatchPositions(const wxString& text, const wxString& pattern)
{
    std::vector<size_t> positions;
    if (pattern.IsEmpty()) return positions;

    wxString lowerText = text.Lower();
    wxString lowerPattern = pattern.Lower();

    int pos = lowerText.Find(lowerPattern);
    if (pos != wxNOT_FOUND) {
        for (size_t i = 0; i < lowerPattern.length(); i++) {
            positions.push_back(static_cast<size_t>(pos) + i);
        }
        return positions;
    }

    size_t patIdx = 0;
    for (size_t i = 0; i < lowerText.length() && patIdx < lowerPattern.length(); i++) {
        if (lowerText[i] == lowerPattern[patIdx]) {
            positions.push_back(i);
            patIdx++;
        }
    }

    if (patIdx != lowerPattern.length()) {
        positions.clear();
    }
    return positions;
}

// --- Owner-drawn list box ---
class CommandPaletteListBox : public wxVListBox {
public:
    CommandPaletteListBox(wxWindow* parent, CommandPaletteDialog* dlg)
        : wxVListBox(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxBORDER_NONE)
        , _dialog(dlg)
    {
        SetBackgroundColour(_colours.background);
        Bind(wxEVT_MOTION, &CommandPaletteListBox::OnMouseMove, this);
        Bind(wxEVT_LEAVE_WINDOW, &CommandPaletteListBox::OnMouseLeave, this);
        Bind(wxEVT_LEFT_DOWN, &CommandPaletteListBox::OnLeftDown, this);
        Bind(wxEVT_LEFT_UP, &CommandPaletteListBox::OnLeftUp, this);
    }

    int GetHoveredRow() const { return _hoveredRow; }

protected:
    void OnDrawItem(wxDC& dc, const wxRect& rect, size_t n) const override
    {
        if (n >= _dialog->_filteredIndices.size()) return;
        const auto& cmd = _dialog->_allCommands[_dialog->_filteredIndices[n]];
        wxString searchText = _dialog->_searchCtrl->GetValue();

        wxFont nameFont = GetFont();
        wxFont boldFont = nameFont;
        boldFont.SetWeight(wxFONTWEIGHT_BOLD);
        wxFont dimFont = nameFont;
        dimFont.SetPointSize(std::max(dimFont.GetPointSize() - 1, 9));

        dc.SetFont(nameFont);
        int textH = dc.GetCharHeight();
        int y = rect.y + (rect.height - textH) / 2;

        // Accent bar on selected row
        if (IsSelected(n)) {
            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(_colours.accent));
            dc.DrawRectangle(rect.x, rect.y + FromDIP(6), FromDIP(3), rect.height - FromDIP(12));
        }

        // --- Right side: shortcut badge, then category ---
        const int gap = FromDIP(12);
        int x = rect.x + FromDIP(CP_H_PAD);
        int rightEdge = rect.GetRight() - FromDIP(CP_H_PAD);
        dc.SetFont(dimFont);
        dc.SetTextForeground(_colours.dimText);

        if (!cmd.shortcut.IsEmpty()) {
            const wxSize size = dc.GetTextExtent(cmd.shortcut);
            const wxSize pad = FromDIP(wxSize(4, 2));
            int bx = rightEdge - size.x - 2 * pad.x;
            int by = rect.y + (rect.height - size.y) / 2 - pad.y;

            dc.SetPen(*wxTRANSPARENT_PEN);
            dc.SetBrush(wxBrush(Blend(_colours.text, _colours.background, 0.12)));
            dc.DrawRoundedRectangle(bx, by, size.x + 2 * pad.x, size.y + 2 * pad.y, FromDIP(3));
            dc.DrawText(cmd.shortcut, bx + pad.x, by + pad.y);
            rightEdge = bx - gap;
        }

        // The name matters most, so a long menu path gives way to it.
        const wxString category = wxControl::Ellipsize(cmd.category, dc, wxELLIPSIZE_MIDDLE, (rightEdge - x) * 2 / 5, wxELLIPSIZE_FLAGS_NONE);
        rightEdge -= dc.GetTextExtent(category).GetWidth();
        dc.DrawText(category, rightEdge, rect.y + (rect.height - dc.GetCharHeight()) / 2);
        rightEdge -= gap;

        // --- Left side: icon + name with highlights ---
        if (cmd.isEffect) {
            const int iconColW = FromDIP(28);
            wxBitmap icon = GetCachedBundle(cmd.effectName).GetBitmapFor(this);
            if (icon.IsOk()) {
                const wxSize size = icon.GetLogicalSize();
                dc.DrawBitmap(icon, x + (iconColW - size.x) / 2, rect.y + (rect.height - size.y) / 2, true);
            }
            x += iconColW;
        }

        dc.SetFont(boldFont); // the widest it can get
        const wxString name = wxControl::Ellipsize(cmd.name, dc, wxELLIPSIZE_END, rightEdge - x, wxELLIPSIZE_FLAGS_NONE);
        auto matchPositions = GetFuzzyMatchPositions(cmd.name, searchText);
        if (name != cmd.name) {
            size_t shown = 0;
            while (shown < name.length() && name[shown] == cmd.name[shown]) {
                ++shown;
            }
            matchPositions.erase(std::lower_bound(matchPositions.begin(), matchPositions.end(), shown), matchPositions.end());
        }
        size_t matchIdx = 0;
        size_t spanStart = 0;
        dc.SetFont(nameFont);

        while (spanStart < name.length()) {
            bool isMatch = (matchIdx < matchPositions.size() && matchPositions[matchIdx] == spanStart);
            size_t spanEnd = spanStart + 1;

            if (isMatch) {
                matchIdx++;
                while (spanEnd < name.length() &&
                       matchIdx < matchPositions.size() &&
                       matchPositions[matchIdx] == spanEnd) {
                    matchIdx++;
                    spanEnd++;
                }
            } else {
                size_t nextMatch = (matchIdx < matchPositions.size()) ? matchPositions[matchIdx] : name.length();
                spanEnd = nextMatch;
            }

            wxString span = name.Mid(spanStart, spanEnd - spanStart);
            if (isMatch) {
                dc.SetFont(boldFont);
                dc.SetTextForeground(_colours.match);
            } else {
                dc.SetFont(nameFont);
                dc.SetTextForeground(_colours.text);
            }
            dc.DrawText(span, x, y);
            x += dc.GetTextExtent(span).GetWidth();

            spanStart = spanEnd;
        }
    }

    wxCoord OnMeasureItem(size_t) const override
    {
        return std::max(FromDIP(CP_ROW_HEIGHT), GetCharHeight() + FromDIP(12));
    }

    void OnDrawBackground(wxDC& dc, const wxRect& rect, size_t n) const override
    {
        wxColour bg = _colours.background;
        if (IsSelected(n))
            bg = _colours.selected;
        else if (static_cast<int>(n) == _hoveredRow)
            bg = _colours.field;

        dc.SetPen(*wxTRANSPARENT_PEN);
        dc.SetBrush(wxBrush(bg));
        dc.DrawRectangle(rect);
    }

private:
    void OnMouseMove(wxMouseEvent& event)
    {
        int row = VirtualHitTest(event.GetPosition().y);
        if (row != _hoveredRow) {
            _hoveredRow = row;
            Refresh();
        }
        event.Skip();
    }

    void OnMouseLeave(wxMouseEvent& event)
    {
        if (_hoveredRow != -1) {
            _hoveredRow = -1;
            Refresh();
        }
        event.Skip();
    }

    void OnLeftDown(wxMouseEvent& event)
    {
        _pressedRow = VirtualHitTest(event.GetPosition().y);
        event.Skip();
    }

    void OnLeftUp(wxMouseEvent& event)
    {
        const int row = VirtualHitTest(event.GetPosition().y);
        if (row != wxNOT_FOUND && row == _pressedRow && row == GetSelection()) {
            _dialog->ActivateSelection();
        } else {
            event.Skip();
        }
        _pressedRow = wxNOT_FOUND;
    }

    CommandPaletteDialog* _dialog;
    const PaletteColours _colours;
    int _hoveredRow = -1;
    int _pressedRow = wxNOT_FOUND;

    mutable std::map<wxString, wxBitmapBundle> _iconBundleCache;

    const wxBitmapBundle& GetCachedBundle(const wxString& effectName) const
    {
        auto it = _iconBundleCache.find(effectName);
        if (it != _iconBundleCache.end()) return it->second;

        wxBitmapBundle bundle;
        if (_dialog->_effectManager) {
            auto* eff = _dialog->_effectManager->GetEffect(effectName.ToStdString());
            if (eff)
                bundle = EffectIconCache::GetEffectIcon(eff, 16);
        }
        return _iconBundleCache.emplace(effectName, std::move(bundle)).first->second;
    }
};

// --- CommandPaletteDialog ---

CommandPaletteDialog::CommandPaletteDialog(wxWindow* parent, wxMenuBar* menuBar, EffectManager* effectManager)
    : wxDialog(parent, wxID_ANY, "Command Palette", wxDefaultPosition, wxDefaultSize, wxBORDER_NONE)
{
    const PaletteColours colours;
    SetBackgroundColour(colours.border);
    const wxRect screen = wxDisplay(parent != nullptr ? parent : this).GetClientArea();
    wxSize size = FromDIP(wxSize(650, 420));
    size.DecTo(screen.GetSize());
    SetSize(size);

    // Position top-center of parent, ~20% from top
    if (parent) {
        wxPoint pp = parent->GetScreenPosition();
        wxSize ps = parent->GetSize();
        wxPoint pos(pp.x + (ps.x - size.x) / 2, pp.y + ps.y / 5);
        pos.x = std::max(screen.x, std::min(pos.x, screen.GetRight() + 1 - size.x));
        pos.y = std::max(screen.y, std::min(pos.y, screen.GetBottom() + 1 - size.y));
        SetPosition(pos);
    }

    // Outer sizer with 1px margin creates the border effect
    auto* outerSizer = new wxBoxSizer(wxVERTICAL);
    auto* mainPanel = new wxPanel(this, wxID_ANY);
    mainPanel->SetBackgroundColour(colours.background);
    outerSizer->Add(mainPanel, 1, wxEXPAND | wxALL, 1);
    SetSizer(outerSizer);

#ifdef __WXMAC__
    // Round the window corners via NSWindow/NSView layer
    {
        id contentView = (id)GetHandle();
        if (contentView) {
            id window = ((id (*)(id, SEL))objc_msgSend)(contentView, sel_registerName("window"));
            if (window) {
                ((void (*)(id, SEL, BOOL))objc_msgSend)(window, sel_registerName("setOpaque:"), NO);
                ((void (*)(id, SEL, id))objc_msgSend)(window, sel_registerName("setBackgroundColor:"),
                    ((id (*)(id, SEL))objc_msgSend)((id)objc_getClass("NSColor"), sel_registerName("clearColor")));
                ((void (*)(id, SEL, BOOL))objc_msgSend)(window, sel_registerName("setHasShadow:"), YES);
            }
            ((void (*)(id, SEL, BOOL))objc_msgSend)(contentView, sel_registerName("setWantsLayer:"), YES);
            id layer = ((id (*)(id, SEL))objc_msgSend)(contentView, sel_registerName("layer"));
            if (layer) {
                ((void (*)(id, SEL, double))objc_msgSend)(layer, sel_registerName("setCornerRadius:"), 12.0);
                ((void (*)(id, SEL, BOOL))objc_msgSend)(layer, sel_registerName("setMasksToBounds:"), YES);
            }
        }
    }
#endif

    auto* innerSizer = new wxBoxSizer(wxVERTICAL);

    // Search container - provides padding and vertical centering
    auto* searchContainer = new wxPanel(mainPanel, wxID_ANY);
    searchContainer->SetBackgroundColour(colours.field);

    _searchCtrl = new wxTextCtrl(searchContainer, wxID_ANY, wxEmptyString,
                                  wxDefaultPosition, wxDefaultSize,
                                  wxTE_PROCESS_ENTER | wxBORDER_NONE);
    _searchCtrl->SetBackgroundColour(colours.field);
    _searchCtrl->SetForegroundColour(colours.text);
    wxFont searchFont = _searchCtrl->GetFont();
    searchFont.SetPointSize(searchFont.GetPointSize() + 2);
    _searchCtrl->SetFont(searchFont);
    _searchCtrl->SetHint("Search commands and effects...");

#ifdef __WXMAC__
    // Remove the macOS focus ring
    id nsView = (id)_searchCtrl->GetHandle();
    if (nsView) {
        ((void (*)(id, SEL, long))objc_msgSend)(nsView, sel_registerName("setFocusRingType:"), 1L);
    }
#endif

    auto* searchSizer = new wxBoxSizer(wxHORIZONTAL);
    searchSizer->Add(_searchCtrl, 1, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRIGHT, FromDIP(12));
    searchContainer->SetSizer(searchSizer);
    searchContainer->SetMinSize(wxSize(-1, FromDIP(48)));

#ifdef __WXMAC__
    // Round the search input container corners
    {
        id searchView = (id)searchContainer->GetHandle();
        if (searchView) {
            ((void (*)(id, SEL, BOOL))objc_msgSend)(searchView, sel_registerName("setWantsLayer:"), YES);
            id layer = ((id (*)(id, SEL))objc_msgSend)(searchView, sel_registerName("layer"));
            if (layer) {
                ((void (*)(id, SEL, double))objc_msgSend)(layer, sel_registerName("setCornerRadius:"), 8.0);
                ((void (*)(id, SEL, BOOL))objc_msgSend)(layer, sel_registerName("setMasksToBounds:"), YES);
            }
        }
    }
#endif

    innerSizer->Add(searchContainer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, FromDIP(8));

    // Separator
    auto* sep = new wxPanel(mainPanel, wxID_ANY, wxDefaultPosition, wxSize(-1, 1));
    sep->SetBackgroundColour(colours.border);
    innerSizer->Add(sep, 0, wxEXPAND | wxTOP, FromDIP(4));

    // Results list
    _listBox = new CommandPaletteListBox(mainPanel, this);
    innerSizer->Add(_listBox, 1, wxEXPAND | wxTOP, FromDIP(4));

    _noMatches = new wxStaticText(mainPanel, wxID_ANY, "No commands match your search");
    _noMatches->SetForegroundColour(colours.dimText);
    _noMatches->Hide();
    innerSizer->Add(_noMatches, 1, wxALL, FromDIP(CP_H_PAD));

    mainPanel->SetSizer(innerSizer);

    _effectManager = effectManager;
    BuildCommandList(menuBar);
    AddEffectEntries(effectManager);
    UpdateResults();

    _searchCtrl->Bind(wxEVT_TEXT, &CommandPaletteDialog::OnSearchTextChanged, this);
    _searchCtrl->Bind(wxEVT_KEY_DOWN, &CommandPaletteDialog::OnSearchKeyDown, this);
    _listBox->Bind(wxEVT_KEY_DOWN, &CommandPaletteDialog::OnListKeyDown, this);

    Layout();
    _searchCtrl->SetFocus();
}

void CommandPaletteDialog::EndModal(int retCode)
{
#ifdef __WXMAC__
    // Immediately yank the window off screen to avoid flash from transparent backing
    id contentView = (id)GetHandle();
    if (contentView) {
        id window = ((id (*)(id, SEL))objc_msgSend)(contentView, sel_registerName("window"));
        if (window) {
            ((void (*)(id, SEL, double))objc_msgSend)(window, sel_registerName("setAlphaValue:"), 0.0);
        }
    }
#endif
    wxDialog::EndModal(retCode);
}

void CommandPaletteDialog::BuildCommandList(wxMenuBar* menuBar)
{
    if (!menuBar) return;

    for (size_t i = 0; i < menuBar->GetMenuCount(); ++i) {
        wxString label = menuBar->GetMenuLabelText(i);
        CollectMenuItems(menuBar->GetMenu(i), label);
    }
}

// Menus spell shortcuts in several ways, such as CTRL-s and Ctrl+Shift+K.
static wxString GetAccelText(const wxMenuItem* item)
{
    wxString key;
    const wxString label = item->GetItemLabel();
    const int tabPos = label.Find('\t');
    if (tabPos != wxNOT_FOUND) {
        key = label.Mid(tabPos + 1);
    }
    if (key.empty()) {
        return key;
    }

    bool control = false, alt = false, shift = false, rawControl = false;
    const std::pair<const char*, bool*> modifiers[] = { { "rawctrl", &rawControl }, { "ctrl", &control }, { "cmd", &control }, { "alt", &alt }, { "shift", &shift } };
    for (bool found = true; found;) {
        found = false;
        for (const auto& [name, pressed] : modifiers) {
            wxString rest;
            const wxString lower = key.Lower();
            if ((lower.StartsWith(wxString(name) + "+", &rest) || lower.StartsWith(wxString(name) + "-", &rest)) && !rest.empty()) {
                *pressed = true;
                key = key.Right(rest.length());
                found = true;
                break;
            }
        }
    }
    return KeyBinding::ShortcutText(control, alt, shift, rawControl, key.length() == 1 ? key.Upper() : key);
}

void CommandPaletteDialog::CollectMenuItems(wxMenu* menu, const wxString& category)
{
    if (!menu) return;

    for (size_t i = 0; i < menu->GetMenuItemCount(); ++i) {
        wxMenuItem* item = menu->FindItemByPosition(i);
        if (!item) continue;
        if (item->IsSeparator()) continue;
        if (!item->IsEnabled()) continue;

        if (item->GetSubMenu()) {
            wxString subCategory = category + " > " + item->GetItemLabelText();
            CollectMenuItems(item->GetSubMenu(), subCategory);
            continue;
        }

        CommandEntry entry;
        entry.name = item->GetItemLabelText();
        entry.category = category;
        entry.id = item->GetId();
        entry.shortcut = GetAccelText(item);

        if (!entry.name.IsEmpty()) {
            _allCommands.push_back(entry);
        }
    }
}

void CommandPaletteDialog::AddEffectEntries(EffectManager* effectManager)
{
    if (!effectManager) return;

    for (size_t i = 0; i < effectManager->size(); ++i) {
        const std::string& name = effectManager->GetEffectName(i);
        if (name.empty()) continue;

        CommandEntry entry;
        entry.name = name;
        entry.category = "Add Effect";
        entry.id = wxID_NONE;
        entry.isEffect = true;
        entry.effectName = name;
        _allCommands.push_back(entry);
    }

}

bool CommandPaletteDialog::FuzzyMatch(const wxString& text, const wxString& pattern, int& score) const
{
    if (pattern.IsEmpty()) {
        score = 0;
        return true;
    }

    wxString lowerText = text.Lower();
    wxString lowerPattern = pattern.Lower();

    int pos = lowerText.Find(lowerPattern);
    if (pos != wxNOT_FOUND) {
        score = (pos == 0) ? 100 : 50;
        return true;
    }

    size_t patIdx = 0;
    int matchScore = 0;
    bool prevMatched = false;

    for (size_t i = 0; i < lowerText.length() && patIdx < lowerPattern.length(); ++i) {
        if (lowerText[i] == lowerPattern[patIdx]) {
            patIdx++;
            matchScore += prevMatched ? 5 : 1;
            if (i == 0 || lowerText[i - 1] == ' ' || lowerText[i - 1] == '_' ||
                lowerText[i - 1] == '-' || lowerText[i - 1] == '>' || lowerText[i - 1] == '/') {
                matchScore += 10;
            }
            prevMatched = true;
        } else {
            prevMatched = false;
        }
    }

    if (patIdx == lowerPattern.length()) {
        score = matchScore;
        return true;
    }

    score = 0;
    return false;
}

void CommandPaletteDialog::UpdateResults()
{
    _filteredIndices.clear();

    wxString searchText = _searchCtrl->GetValue();

    struct ScoredIndex {
        size_t index;
        int nameScore;
        int catScore;
    };
    std::vector<ScoredIndex> scored;

    for (size_t i = 0; i < _allCommands.size(); ++i) {
        int nameScore = 0;
        int catScore = 0;
        bool nameMatch = FuzzyMatch(_allCommands[i].name, searchText, nameScore);
        bool catMatch = FuzzyMatch(_allCommands[i].category, searchText, catScore);

        if (nameMatch || catMatch) {
            scored.push_back({ i, nameScore, catScore });
        }
    }

    std::sort(scored.begin(), scored.end(), [](const ScoredIndex& a, const ScoredIndex& b) {
        int scoreA = std::max(a.nameScore, a.catScore);
        int scoreB = std::max(b.nameScore, b.catScore);
        if (scoreA != scoreB) return scoreA > scoreB;
        if (a.nameScore != b.nameScore) return a.nameScore > b.nameScore;
        return a.index < b.index;
    });

    for (const auto& s : scored) {
        _filteredIndices.push_back(s.index);
    }

    if (_noMatches->IsShown() != _filteredIndices.empty()) {
        _noMatches->Show(_filteredIndices.empty());
        _listBox->Show(!_filteredIndices.empty());
        _listBox->GetParent()->Layout();
    }
    _listBox->SetItemCount(_filteredIndices.size());
    if (!_filteredIndices.empty()) {
        _listBox->SetSelection(0);
    }
    _listBox->Refresh();
}

void CommandPaletteDialog::ActivateSelection()
{
    int sel = _listBox->GetSelection();
    if (sel != wxNOT_FOUND && sel < static_cast<int>(_filteredIndices.size())) {
        const auto& cmd = _allCommands[_filteredIndices[sel]];
        _selectedCommandId = cmd.id;
        _isEffectSelected = cmd.isEffect;
        _selectedEffectName = cmd.effectName;
        _selectedCommandName = cmd.name;
        EndModal(wxID_OK);
    }
}

void CommandPaletteDialog::OnSearchTextChanged(wxCommandEvent& event)
{
    UpdateResults();
}

void CommandPaletteDialog::OnSearchKeyDown(wxKeyEvent& event)
{
    int key = event.GetKeyCode();

    if (key == WXK_DOWN) {
        int count = static_cast<int>(_filteredIndices.size());
        if (count > 0) {
            int sel = _listBox->GetSelection();
            int next = (sel < 0) ? 0 : std::min(sel + 1, count - 1);
            _listBox->SetSelection(next);
        }
    } else if (key == WXK_UP) {
        int count = static_cast<int>(_filteredIndices.size());
        if (count > 0) {
            int sel = _listBox->GetSelection();
            int next = (sel <= 0) ? 0 : sel - 1;
            _listBox->SetSelection(next);
        }
    } else if (key == WXK_RETURN || key == WXK_NUMPAD_ENTER) {
        ActivateSelection();
    } else if (key == WXK_ESCAPE) {
        EndModal(wxID_CANCEL);
    } else {
        event.Skip();
    }
}

void CommandPaletteDialog::OnListKeyDown(wxKeyEvent& event)
{
    int key = event.GetKeyCode();
    if (key == WXK_RETURN || key == WXK_NUMPAD_ENTER) {
        ActivateSelection();
    } else if (key == WXK_ESCAPE) {
        EndModal(wxID_CANCEL);
    } else if (key >= 32 && key < 127) {
        _searchCtrl->SetFocus();
        _searchCtrl->SetInsertionPointEnd();
        _searchCtrl->WriteText(wxString(static_cast<wxChar>(key)));
    } else {
        event.Skip();
    }
}
