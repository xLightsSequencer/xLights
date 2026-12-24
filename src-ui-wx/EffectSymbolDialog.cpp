/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "EffectSymbolDialog.h"
#include "render/SequenceElements.h"
#include "render/EffectSymbol.h"
#include "render/EffectSymbolManager.h"
#include "render/Effect.h"
#include "render/SequenceElementCommands.h"
#include "shared/utils/xlListCtrl.h"

#include <wx/sizer.h>
#include <wx/button.h>
#include <wx/settings.h>
#include <wx/stattext.h>
#include <wx/textdlg.h>
#include <wx/msgdlg.h>

#include <algorithm>

enum {
    ID_SYMBOL_LIST = wxID_HIGHEST + 1,
    ID_DELETE_BUTTON,
    ID_RENAME_BUTTON
};

BEGIN_EVENT_TABLE(EffectSymbolDialog, wxDialog)
    EVT_BUTTON(ID_DELETE_BUTTON, EffectSymbolDialog::OnDeleteClick)
    EVT_BUTTON(ID_RENAME_BUTTON, EffectSymbolDialog::OnRenameClick)
    EVT_LIST_ITEM_ACTIVATED(ID_SYMBOL_LIST, EffectSymbolDialog::OnSymbolActivated)
    EVT_LIST_ITEM_SELECTED(ID_SYMBOL_LIST, EffectSymbolDialog::OnSymbolSelected)
    EVT_LIST_ITEM_DESELECTED(ID_SYMBOL_LIST, EffectSymbolDialog::OnSymbolDeselected)
END_EVENT_TABLE()

EffectSymbolDialog::EffectSymbolDialog(wxWindow* parent, SequenceElements* sequenceElements)
    : wxDialog(parent, wxID_ANY, "Effect Symbol Library", wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
    , m_sequenceElements(sequenceElements)
{
    const int margin = FromDIP(12);
    wxBoxSizer* mainSizer = new wxBoxSizer(wxVERTICAL);

    auto* help = new wxStaticText(this, wxID_ANY,
                                  "Effects linked to a symbol all change together. To make a symbol, right-click an effect "
                                  "in the sequencer and choose Create Symbol from Effect.");
    help->Wrap(FromDIP(476));
    mainSizer->Add(help, 0, wxLEFT | wxRIGHT | wxTOP, margin);

    // Create list control
    m_symbolList = new xlListCtrl(this, ID_SYMBOL_LIST, wxDefaultPosition, FromDIP(wxSize(400, 140)),
                                  wxLC_REPORT | wxLC_SINGLE_SEL);
    m_symbolList->InsertColumn(0, "Symbol Name", wxLIST_FORMAT_LEFT, FromDIP(180));
    m_symbolList->InsertColumn(1, "Effect Type", wxLIST_FORMAT_LEFT, FromDIP(120));
    m_symbolList->InsertColumn(2, "Linked Effects", wxLIST_FORMAT_CENTER, FromDIP(110));
    m_symbolList->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
        SizeColumns();
        event.Skip();
    });

    mainSizer->Add(m_symbolList, 1, wxEXPAND | wxALL, margin);

    // Button sizer
    wxBoxSizer* buttonSizer = new wxBoxSizer(wxHORIZONTAL);

    m_renameButton = new wxButton(this, ID_RENAME_BUTTON, "Rename...");
    m_deleteButton = new wxButton(this, ID_DELETE_BUTTON, "Delete");
    auto* closeButton = new wxButton(this, wxID_CLOSE);
    closeButton->SetDefault();
    SetEscapeId(wxID_CLOSE);

    buttonSizer->Add(m_renameButton, 0, wxRIGHT, FromDIP(5));
    buttonSizer->Add(m_deleteButton, 0, wxRIGHT, margin);
    buttonSizer->AddStretchSpacer();
    buttonSizer->Add(closeButton, 0);

    mainSizer->Add(buttonSizer, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, margin);

    SetSizerAndFit(mainSizer);
    wxSize start = FromDIP(wxSize(500, 400));
    start.IncTo(GetSize());
    SetSize(start);

    PopulateSymbolList();
    UpdateButtonStates();

    Center();
}

EffectSymbolDialog::~EffectSymbolDialog()
{
}

void EffectSymbolDialog::SizeColumns()
{
    const int others = m_symbolList->GetColumnWidth(1) + m_symbolList->GetColumnWidth(2);
    const int width = m_symbolList->GetSize().x - others - wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this) - FromDIP(6);
    m_symbolList->SetColumnWidth(0, std::max(width, FromDIP(120)));
}

void EffectSymbolDialog::PopulateSymbolList()
{
    m_symbolList->DeleteAllItems();

    if (m_sequenceElements == nullptr) return;

    EffectSymbolManager& symbolMgr = m_sequenceElements->GetEffectSymbolManager();
    std::vector<EffectSymbol*> symbols = symbolMgr.GetAllSymbols();

    for (size_t i = 0; i < symbols.size(); i++) {
        EffectSymbol* symbol = symbols[i];
        if (symbol == nullptr) continue;

        long itemIndex = m_symbolList->InsertItem(i, symbol->GetName());
        m_symbolList->SetItem(itemIndex, 1, symbol->GetEffectType());

        size_t linkedCount = symbolMgr.GetLinkedEffectCount(symbol->GetId());
        m_symbolList->SetItem(itemIndex, 2, wxString::Format("%zu", linkedCount));

        // Store the symbol's index into the symbols vector — the list is
        // rebuilt from scratch on every change, so the index is stable for
        // the lifetime of any single user interaction.
        m_symbolList->SetItemData(itemIndex, i);
    }
}

void EffectSymbolDialog::OnDeleteClick(wxCommandEvent& event)
{
    long selectedIndex = m_symbolList->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (selectedIndex == -1) return;

    EffectSymbolManager& symbolMgr = m_sequenceElements->GetEffectSymbolManager();
    std::vector<EffectSymbol*> symbols = symbolMgr.GetAllSymbols();

    long dataIndex = m_symbolList->GetItemData(selectedIndex);
    if (dataIndex < 0 || dataIndex >= static_cast<long>(symbols.size())) return;

    EffectSymbol* symbol = symbols[dataIndex];
    if (symbol == nullptr) return;

    std::string symbolId = symbol->GetId();
    std::string symbolName = symbol->GetName();
    size_t linkedCount = symbolMgr.GetLinkedEffectCount(symbolId);

    // Confirm deletion
    wxString message;
    if (linkedCount > 0) {
        message = wxString::Format(
            linkedCount == 1 ? "Delete the symbol '%s'?\n\nIts %zu linked effect keeps its current settings and becomes an ordinary effect."
                             : "Delete the symbol '%s'?\n\nIts %zu linked effects keep their current settings and become ordinary effects.",
            symbolName.c_str(), linkedCount);
    } else {
        message = wxString::Format(
            "Delete the symbol '%s'?",
            symbolName.c_str());
    }

    if (wxMessageBox(message, "Delete Symbol",
                     wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) {
        return;
    }

    // Linked effects keep their current settings.
    SymbolEdits::Delete(*m_sequenceElements, symbolId);

    // Refresh the list
    PopulateSymbolList();
    UpdateButtonStates();
}

void EffectSymbolDialog::OnRenameClick(wxCommandEvent& event)
{
    long selectedIndex = m_symbolList->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    if (selectedIndex == -1) return;

    EffectSymbolManager& symbolMgr = m_sequenceElements->GetEffectSymbolManager();
    std::vector<EffectSymbol*> symbols = symbolMgr.GetAllSymbols();

    long dataIndex = m_symbolList->GetItemData(selectedIndex);
    if (dataIndex < 0 || dataIndex >= static_cast<long>(symbols.size())) return;

    EffectSymbol* symbol = symbols[dataIndex];
    if (symbol == nullptr) return;

    wxTextEntryDialog dlg(this, "Enter new name for the symbol:",
                          "Rename Symbol", symbol->GetName());

    if (dlg.ShowModal() != wxID_OK) return;

    std::string newName = dlg.GetValue().ToStdString();
    if (newName.empty()) {
        wxMessageBox("Symbol name cannot be empty.", "Error", wxOK | wxICON_ERROR, this);
        return;
    }

    if (newName == symbol->GetName()) return; // No change

    // Check if name already exists
    if (symbolMgr.SymbolNameExists(newName)) {
        wxMessageBox("A symbol with this name already exists. Please choose a different name.",
                     "Error", wxOK | wxICON_ERROR, this);
        return;
    }

    // Rename the symbol
    SymbolEdits::Rename(*m_sequenceElements, symbol->GetId(), newName);

    // Refresh the list
    PopulateSymbolList();
    if (selectedIndex < m_symbolList->GetItemCount()) {
        m_symbolList->SetItemState(selectedIndex, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
    }
    UpdateButtonStates();
}

void EffectSymbolDialog::OnSymbolActivated(wxListEvent& event)
{
    OnRenameClick(event);
}

void EffectSymbolDialog::OnSymbolSelected(wxListEvent& event)
{
    UpdateButtonStates();
}

void EffectSymbolDialog::OnSymbolDeselected(wxListEvent& event)
{
    UpdateButtonStates();
}

void EffectSymbolDialog::UpdateButtonStates()
{
    long selectedIndex = m_symbolList->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);
    bool hasSelection = (selectedIndex != -1);

    m_deleteButton->Enable(hasSelection);
    m_renameButton->Enable(hasSelection);
}
