/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LyricUserDictDialog.h"

#include "TimingDialogLayout.h"

#include <algorithm>
#include <functional>

#include <wx/intl.h>
#include <wx/panel.h>
#include <wx/string.h>

#include "lyrics/PhonemeDictionary.h"
#include <wx/file.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include <wx/msgdlg.h>
#include <log.h>
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"
#include "utils/ShowFileGuard.h"

namespace {
wxArrayString ToWxArrayString(const std::vector<std::string>& v)
{
    wxArrayString out;
    out.Alloc(v.size());
    for (const auto& s : v) {
        out.Add(wxString::FromUTF8(s));
    }
    return out;
}

// A dictionary entry starts with the word, which some files follow with an extra space.
std::vector<std::string> PhonemesOf(std::vector<std::string> entry)
{
    if (!entry.empty()) {
        entry.erase(entry.begin());
    }
    if (!entry.empty() && wxString(entry[0]).Trim().empty()) {
        entry.erase(entry.begin());
    }
    return entry;
}
}

void LyricUserDictDialog::ValidateWindow()
{
    if (GridUserLyricDict->GetSelectedRows().size() == 0)
    {
        ButtonDeleteRow->Disable();
    }
    else
    {
        ButtonDeleteRow->Enable();
    }
    if (UserDictionarySpelling(TextCtrlNewLyric->GetValue().utf8_string()).empty())
    {
        ButtonAddLyric->Disable();
    }
    else
    {
        ButtonAddLyric->Enable();
    }

    wxString invalid;
    for (auto i = 0; i < GridUserLyricDict->GetNumberRows(); i++)
    {
        if (GridUserLyricDict->GetCellValue(i, 1).IsEmpty() || !IsValidPhoneme(GridUserLyricDict->GetCellValue(i, 1).Upper()))
        {
            invalid = GridUserLyricDict->GetCellValue(i, 0);
            break;
        }
    }

    m_message->SetLabelText(invalid.empty() ? wxString(" ") : wxString::Format(_("Check the phonemes of %s."), invalid));
    ButtonLyricOK->Enable(invalid.empty());
}

LyricUserDictDialog::LyricUserDictDialog(PhonemeDictionary* dictionary, const wxString &showDirectory, wxWindow* parent,wxWindowID id,const wxPoint& pos,const wxSize& size) :
    wxDialog(parent, id, _("Lyric Dictionary"), pos, size, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX)
{
    m_dictionary = dictionary;
    m_showDirectory = showDirectory;

    auto* page = new wxPanel(this);
    TextCtrlNewLyric = new wxTextCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    TextCtrlOldLyric = new wxTextCtrl(page, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_PROCESS_ENTER);
    TextCtrlOldLyric->SetHint(_("snow globe"));
    auto* add = new wxPanel(page);
    m_newPhonemes = new wxStaticText(add, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    ButtonAddLyric = new wxButton(add, wxID_ANY, _("Add"));
    auto* addSizer = new wxBoxSizer(wxHORIZONTAL);
    addSizer->Add(m_newPhonemes, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(8));
    addSizer->Add(ButtonAddLyric, 0, wxALIGN_CENTER_VERTICAL);
    add->SetSizer(addSizer);

    GridUserLyricDict = new wxGrid(page, wxID_ANY);
    GridUserLyricDict->CreateGrid(0, 2);
    GridUserLyricDict->SetMinSize(FromDIP(wxSize(400, 100)));
    GridUserLyricDict->HideRowLabels();
    GridUserLyricDict->SetSelectionMode(wxGrid::wxGridSelectRows);
    GridUserLyricDict->SetColLabelValue(0, _("Word"));
    GridUserLyricDict->SetColLabelValue(1, _("Phonemes"));
    GridUserLyricDict->SetColLabelSize(FromDIP(24));
    GridUserLyricDict->SetColSize(0, FromDIP(160));
    ButtonDeleteRow = new wxButton(page, wxID_ANY, _("Delete"));
    m_message = TimingDialogLayout::NewMessage(page);
    auto* gridButtons = new wxBoxSizer(wxHORIZONTAL);
    gridButtons->Add(ButtonDeleteRow, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, FromDIP(12));
    gridButtons->Add(m_message, 1, wxALIGN_CENTER_VERTICAL);

    PreferencesLayout layout(page);
    layout.AddHeading(_("Add a word"));
    TimingDialogLayout::AddGrowingRow(layout, _("Word"), TextCtrlNewLyric);
    TimingDialogLayout::AddGrowingRow(layout, _("Sounds like"), TextCtrlOldLyric);
    TimingDialogLayout::AddGrowingRow(layout, _("Phonemes"), add);
    layout.AddHeading(_("Your words"));
    layout.AddWide(TimingDialogLayout::NewHelpText(page, _("Phonemes are the sounds of a word with a space between them: SLEIGH is S L EY1.\nDouble-click the phonemes of a word to change them."), 510));
    layout.AddWide(GridUserLyricDict, true);
    layout.AddWide(gridButtons);
    layout.Finish();
    ButtonLyricOK = TimingDialogLayout::AddButtons(this, page, _("Save"));
    TimingDialogLayout::SetOpeningSize(this, 560, 520);

    TextCtrlNewLyric->Bind(wxEVT_TEXT, &LyricUserDictDialog::OnTextCtrlNewLyricText, this);
    TextCtrlNewLyric->Bind(wxEVT_TEXT_ENTER, &LyricUserDictDialog::OnButtonAddLyricClick, this);
    TextCtrlOldLyric->Bind(wxEVT_TEXT, &LyricUserDictDialog::OnTextCtrlOldLyricText, this);
    TextCtrlOldLyric->Bind(wxEVT_TEXT_ENTER, &LyricUserDictDialog::OnButtonAddLyricClick, this);
    ButtonAddLyric->Bind(wxEVT_BUTTON, &LyricUserDictDialog::OnButtonAddLyricClick, this);
    GridUserLyricDict->Bind(wxEVT_GRID_CELL_CHANGED, &LyricUserDictDialog::OnGridUserLyricDictCellChanged, this);
    GridUserLyricDict->Bind(wxEVT_GRID_SELECT_CELL, &LyricUserDictDialog::OnGridUserLyricDictCellSelect, this);
    GridUserLyricDict->Bind(wxEVT_GRID_RANGE_SELECTED, &LyricUserDictDialog::OnGridUserLyricDictRangeSelected, this);
    GridUserLyricDict->Bind(wxEVT_SIZE, &LyricUserDictDialog::OnGridUserLyricDictSize, this);
    ButtonDeleteRow->Bind(wxEVT_BUTTON, &LyricUserDictDialog::OnButtonDeleteRowClick, this);
    ButtonLyricOK->Bind(wxEVT_BUTTON, &LyricUserDictDialog::OnButtonLyricOKClick, this);

    TextCtrlOldLyric->AutoComplete(ToWxArrayString(m_dictionary->GetPhonemeList()));
    LoadUserDictionary();
    ShowNewPhonemes(wxEmptyString);
    ValidateWindow();
    TextCtrlNewLyric->SetFocus();
}

LyricUserDictDialog::~LyricUserDictDialog()
{
}


void LyricUserDictDialog::OnButtonAddLyricClick(wxCommandEvent& event)
{
    const wxString word = wxString::FromUTF8(UserDictionarySpelling(UpperLyricWord(TextCtrlNewLyric->GetValue().utf8_string())));
    if (word.IsEmpty()) {
        return;
    }

    //check if word is "marked" to be removed from main dictionary
    const bool found = (std::find(m_removeList.begin(), m_removeList.end(), word) != m_removeList.end());

    //only error if word is in main dictionary and not marked to be deleted on close
    // or its already populated in the dialog
    if (DoesGridContain(word)) {
        DisplayError(wxString::Format(_("\"%s\" is already in your words."), word), this);
        return;
    }

    if (m_dictionary->ContainsPhoneme(word.ToStdString()) && !found) {
        if (wxMessageBox(wxString::Format(_("xLights already knows the word \"%s\". Use your own phonemes instead?"), word), _("Add Word"), wxYES_NO | wxICON_QUESTION, this) == wxNO) {
            return;
        }
    }

    const auto& str_list = wxSplit(TextCtrlOldLyric->GetValue().Upper(), ' ');
    std::vector<std::vector<std::string>> phonemeList;
    for (const auto& str : str_list) {
        phonemeList.push_back(m_dictionary->GetPhoneme(str.ToStdString()));
    }

    InsertRow(word, phonemeList);
    GridUserLyricDict->SelectRow(GridUserLyricDict->GetNumberRows() - 1);
    GridUserLyricDict->GoToCell(GridUserLyricDict->GetNumberRows() - 1, 1);
    TextCtrlNewLyric->Clear();
    TextCtrlOldLyric->Clear();
    ValidateWindow();
    TextCtrlNewLyric->SetFocus();
}

void LyricUserDictDialog::OnButtonDeleteRowClick(wxCommandEvent& event)
{
    wxArrayInt indexs = GridUserLyricDict->GetSelectedRows();
    const int answer = wxMessageBox(_("Delete the selected words from your dictionary?"), _("Delete Words"), wxYES_NO | wxICON_QUESTION, this);

    if (answer == wxNO) {
        return;
    }

    // From the bottom up: deleting a row moves the ones below it.
    std::sort(indexs.begin(), indexs.end(), std::greater<int>());
    for (auto x = 0; x < (int)indexs.size(); x++) {
        auto i = indexs[x];
        wxString name = GridUserLyricDict->GetCellValue(i, 0);

        //"marked" removeds word so they can be removed from the main dictionary on dialog ok event
        const bool found = (std::find(m_removeList.begin(), m_removeList.end(), name) != m_removeList.end());
        if (!found) {
            m_removeList.Add(name);
        }

        GridUserLyricDict->DeleteRows(i);
    }
    ValidateWindow();
}

void LyricUserDictDialog::OnButtonLyricOKClick(wxCommandEvent& event)
{
    //check for valid Phonemes..
    for (auto i = 0; i < GridUserLyricDict->GetNumberRows(); i++) {
        if (GridUserLyricDict->GetCellValue(i, 1).IsEmpty() || !IsValidPhoneme(GridUserLyricDict->GetCellValue(i, 1).Upper())) {
            DisplayError(wxString::Format(_("Check the phonemes of %s."), GridUserLyricDict->GetCellValue(i, 0)), this);
            return;
        }
    }
    // Stays open when it could not be saved, so the words aren't lost.
    if (WriteUserDictionary()) {
        EndDialog(wxID_OK);
    }
}

void LyricUserDictDialog::LoadUserDictionary()
{
    
    const wxString filename = "user_dictionary";
    wxFileName phonemeFile = wxFileName::DirName(m_showDirectory);
    phonemeFile.SetFullName(filename);
    if (!FileExists(phonemeFile.GetFullPath())) {
        phonemeFile = wxFileName::FileName(wxStandardPaths::Get().GetExecutablePath());
        phonemeFile.SetFullName(filename);
    }
    if (!FileExists(phonemeFile.GetFullPath())) {
        phonemeFile = wxFileName(wxStandardPaths::Get().GetResourcesDir(), filename);
    }

    if (!FileExists(phonemeFile.GetFullPath())) {
        spdlog::error("Could Not Find user_dictionary file");
        return;
    }

    wxFile f(phonemeFile.GetFullPath());
    std::string bytes;
    bool read = f.IsOpened() && f.Length() >= 0;
    if (read) {
        bytes.resize(f.Length());
        read = static_cast<size_t>(f.Read(bytes.data(), bytes.size())) == bytes.size();
    }
    const auto text = read ? DecodeUserDictionary(bytes) : std::nullopt;
    if (!text) {
        spdlog::error("Could Not Read user_dictionary file");
        m_unreadable = true;
        return;
    }
    m_fileText = *text;

    for (const auto& word : ReadUserDictionary(m_fileText)) {
        std::vector<std::string> entry = { word.word };
        entry.insert(entry.end(), word.phonemes.begin(), word.phonemes.end());
        InsertRow(wxString::FromUTF8(word.word), { entry });
    }
}

bool LyricUserDictDialog::WriteUserDictionary()
{
    
    const wxString filename = "user_dictionary";
    wxFileName phonemeFile = wxFileName::DirName(m_showDirectory);
    phonemeFile.SetFullName(filename);

    // Its words are not in the list, so they would be lost.
    if (m_unreadable && FileExists(phonemeFile.GetFullPath())) {
        DisplayError(wxString::Format(_("%s could not be read, so it was not changed."), phonemeFile.GetFullPath()), this);
        return false;
    }

    std::vector<UserDictionaryWord> words;
    for (auto i = 0; i < GridUserLyricDict->GetNumberRows(); i++) {
        UserDictionaryWord word;
        word.word = UpperLyricWord(GridUserLyricDict->GetCellValue(i, 0).utf8_string());
        for (const auto& phoneme : wxSplit(GridUserLyricDict->GetCellValue(i, 1).Upper(), ' ')) {
            word.phonemes.push_back(phoneme.utf8_string());
        }
        words.push_back(std::move(word));
    }
    const std::string text = UpdateUserDictionary(m_fileText, words);

    // A failed save can still have emptied the file where no temporary copy can be made,
    // so it is written again even with the old text.
    if (m_saveFailed || text != m_fileText) {
        if (!ShowFileGuard::WriteFileAtomically(phonemeFile.GetFullPath().utf8_string(), text)) {
            spdlog::error("Could Not Save user_dictionary file");
            m_saveFailed = true;
            DisplayError(wxString::Format(_("The dictionary could not be saved to %s."), phonemeFile.GetFullPath()), this);
            return false;
        }
    }
    for (const auto& str : m_removeList) {
        m_dictionary->RemovePhoneme(str.ToStdString());
    }
    for (const auto& word : words) {
        std::vector<std::string> entry = { word.word };
        entry.insert(entry.end(), word.phonemes.begin(), word.phonemes.end());
        m_dictionary->InsertPhoneme(entry);
    }
    return true;
}

void LyricUserDictDialog::InsertRow(const wxString & text, std::vector<std::vector<std::string>> phonemeList) const
{
    const int row = GridUserLyricDict->GetNumberRows();
    GridUserLyricDict->InsertRows(row);
    GridUserLyricDict->SetCellValue(row, 0, text);
    GridUserLyricDict->SetReadOnly(row, 0);

    wxArrayString all_phonemes;

    for (const auto& entry : phonemeList) {
        for (const auto& p : PhonemesOf(entry)) {
            all_phonemes.Add(wxString::FromUTF8(p));
        }
    }
    GridUserLyricDict->SetCellValue(row, 1, wxJoin(all_phonemes, ' '));
}

bool LyricUserDictDialog::DoesGridContain(const wxString & text) const
{
    for(auto i = 0; i < GridUserLyricDict->GetNumberRows(); i++) {
        if (GridUserLyricDict->GetCellValue(i, 0) == text) {
            return true;
        }
    }
    return false;
}

bool LyricUserDictDialog::IsValidPhoneme(const wxString & text) const
{
    const auto& str_list = wxSplit(text, ' ');

    for (const auto& str : str_list) {
        if (!m_dictionary->ContainsPhonemeMap(str.ToStdString())) {
            return false;
        }
    }
    return true;
}

void LyricUserDictDialog::OnTextCtrlOldLyricText(wxCommandEvent& event)
{
    const auto& words = wxSplit(TextCtrlOldLyric->GetValue().Upper(), ' ');
    wxArrayString phenoms;
    //loop through for multiple words
    for (const auto& word : words) {
        const auto word_phenoms = m_dictionary->GetPhoneme(word.ToStdString());
        // The word comes first, then an empty item for the user's own words.
        for (size_t i = 1; i < word_phenoms.size(); ++i) {
            if (!word_phenoms[i].empty()) {
                phenoms.Add(wxString::FromUTF8(word_phenoms[i]));
            }
        }
    }

    ShowNewPhonemes(wxJoin(phenoms, ' '));
    ValidateWindow();
}

void LyricUserDictDialog::ShowNewPhonemes(const wxString& phonemes)
{
    m_newPhonemes->SetLabelText(phonemes.empty() ? _("From the words above, or type them in the list.") : phonemes);
}

void LyricUserDictDialog::OnGridUserLyricDictCellSelect(wxGridEvent& event)
{
    GridUserLyricDict->SelectRow(event.GetRow());
    ValidateWindow();
}

void LyricUserDictDialog::OnGridUserLyricDictRangeSelected(wxGridRangeSelectEvent& event)
{
    ValidateWindow();
    event.Skip();
}

void LyricUserDictDialog::OnGridUserLyricDictSize(wxSizeEvent& event)
{
    GridUserLyricDict->SetColSize(1, std::max(FromDIP(200), GridUserLyricDict->GetClientSize().x - GridUserLyricDict->GetColSize(0)));
    event.Skip();
}

void LyricUserDictDialog::OnGridUserLyricDictCellChanged(wxGridEvent& event)
{
    ValidateWindow();
}

void LyricUserDictDialog::OnTextCtrlNewLyricText(wxCommandEvent& event)
{
    ValidateWindow();
}
