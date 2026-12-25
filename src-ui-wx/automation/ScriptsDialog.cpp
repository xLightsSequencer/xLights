/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ScriptsDialog.h"

#include <wx/button.h>
#include <wx/display.h>
#include <wx/intl.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/splitter.h>
#include <wx/stattext.h>
#include <wx/string.h>
#include <wx/textctrl.h>
#include <wx/utils.h>
#include <wx/wfstream.h>

#include "xLightsMain.h"

#include "automation/LuaRunner.h"

#if defined(PYTHON_RUNNER)
#include "automation/PythonRunner.h"
#endif
#include "utils/ExternalHooks.h"
#include "shared/utils/wxUtilities.h"

#include <log.h>
#include <wx/mimetype.h>
#include <wx/progdlg.h>
#include <wx/stdpaths.h>
#include <wx/txtstrm.h>
#include <utils/CurlManager.h>
#include <nlohmann/json.hpp>

ScriptsDialog::ScriptsDialog(wxWindow* parent, wxWindowID id, const wxPoint& pos, const wxSize& size) :
    wxDialog(parent, id, _("Run Scripts"), pos, size, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxMAXIMIZE_BOX | wxMINIMIZE_BOX)
{
    _frame = (xLightsFrame*)parent;

    const int gap = FromDIP(5);
    const int margin = FromDIP(12);

    SplitterWindow2 = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3DSASH | wxSP_LIVE_UPDATE);
    SplitterWindow2->SetSashGravity(0.5);
    SplitterWindow2->SetMinimumPaneSize(FromDIP(110));
    SplitterWindow2->SetMinSize(FromDIP(wxSize(440, 280)));
    SplitterWindow1 = new wxSplitterWindow(SplitterWindow2, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_3DSASH | wxSP_LIVE_UPDATE);
    SplitterWindow1->SetSashGravity(0.5);
    SplitterWindow1->SetMinimumPaneSize(FromDIP(200));

    auto* scriptsPane = new wxPanel(SplitterWindow1);
#if defined(PYTHON_RUNNER)
    StaticText1 = new wxStaticText(scriptsPane, wxID_ANY, _("Lua and Python scripts:"));
#else
    StaticText1 = new wxStaticText(scriptsPane, wxID_ANY, _("Lua scripts:"));
#endif
    ListBoxScripts = new wxListBox(scriptsPane, wxID_ANY);
    Button_ViewScript = new wxButton(scriptsPane, wxID_ANY, _("View Script"));
    Button_OpenFolder = new wxButton(scriptsPane, wxID_ANY, _("Open Folder"));
    auto* scriptButtons = new wxBoxSizer(wxHORIZONTAL);
    scriptButtons->Add(Button_ViewScript, 0, wxRIGHT, gap);
    scriptButtons->Add(Button_OpenFolder);
    auto* scriptsSizer = new wxBoxSizer(wxVERTICAL);
    scriptsSizer->Add(StaticText1, 0, wxBOTTOM, gap);
    scriptsSizer->Add(ListBoxScripts, 1, wxEXPAND | wxBOTTOM | wxRIGHT, gap);
    scriptsSizer->Add(scriptButtons, 0, wxBOTTOM, gap);
    scriptsPane->SetSizer(scriptsSizer);

    auto* aboutPane = new wxPanel(SplitterWindow1);
    TextCtrlAbout = new wxTextCtrl(aboutPane, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
    auto* aboutSizer = new wxBoxSizer(wxVERTICAL);
    aboutSizer->Add(new wxStaticText(aboutPane, wxID_ANY, _("Description:")), 0, wxLEFT | wxBOTTOM, gap);
    aboutSizer->Add(TextCtrlAbout, 1, wxEXPAND | wxLEFT | wxBOTTOM, gap);
    aboutPane->SetSizer(aboutSizer);

    auto* outputPane = new wxPanel(SplitterWindow2);
    auto* outputLabel = new wxStaticText(outputPane, wxID_ANY, _("Output:"));
    Button_Clear = new wxButton(outputPane, wxID_ANY, _("Clear Output"));
    TextCtrl_Log = new wxTextCtrl(outputPane, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY);
    auto* outputTop = new wxBoxSizer(wxHORIZONTAL);
    outputTop->Add(outputLabel, 0, wxALIGN_BOTTOM);
    outputTop->AddStretchSpacer();
    outputTop->Add(Button_Clear, 0, wxALIGN_CENTER_VERTICAL);
    auto* outputSizer = new wxBoxSizer(wxVERTICAL);
    outputSizer->Add(outputTop, 0, wxEXPAND | wxTOP | wxBOTTOM, gap);
    outputSizer->Add(TextCtrl_Log, 1, wxEXPAND);
    outputPane->SetSizer(outputSizer);

    SplitterWindow1->SplitVertically(scriptsPane, aboutPane);
    SplitterWindow2->SplitHorizontally(SplitterWindow1, outputPane);

    Button_Download = new wxButton(this, wxID_ANY, _("Download Scripts..."));
    Button_Refresh = new wxButton(this, wxID_ANY, _("Refresh List"));
    Button_Run = new wxButton(this, wxID_ANY, _("Run"));
    Button_Run->SetDefault();
    auto* mainButtons = new wxStdDialogButtonSizer();
    mainButtons->SetAffirmativeButton(Button_Run);
    mainButtons->SetCancelButton(new wxButton(this, wxID_CLOSE));
    mainButtons->Realize();
    SetEscapeId(wxID_CLOSE);
    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    buttons->Add(Button_Download, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, gap);
    buttons->Add(Button_Refresh, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, margin);
    buttons->AddStretchSpacer();
    buttons->Add(mainButtons, 0, wxALIGN_CENTER_VERTICAL);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(SplitterWindow2, 1, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
    sizer->Add(buttons, 0, wxEXPAND | wxALL, margin);
    SetSizerAndFit(sizer);

    ListBoxScripts->Bind(wxEVT_LISTBOX, &ScriptsDialog::OnListBoxScriptsSelect, this);
    ListBoxScripts->Bind(wxEVT_LISTBOX_DCLICK, &ScriptsDialog::OnListBoxScriptsDClick, this);
    ListBoxScripts->Bind(wxEVT_CONTEXT_MENU, &ScriptsDialog::OnListRClick, this);
    Button_ViewScript->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { ViewScript(); });
    Button_OpenFolder->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OpenFolder(); });
    Button_Clear->Bind(wxEVT_BUTTON, &ScriptsDialog::OnButton_ClearClick, this);
    Button_Download->Bind(wxEVT_BUTTON, &ScriptsDialog::OnButton_DownloadClick, this);
    Button_Refresh->Bind(wxEVT_BUTTON, &ScriptsDialog::OnButton_RefreshClick, this);
    Button_Run->Bind(wxEVT_BUTTON, &ScriptsDialog::OnButton_RunClick, this);

    wxSize start = FromDIP(wxSize(720, 620));
    start.DecTo(wxDisplay(this).GetClientArea().GetSize());
    SetSize(start);
    CentreOnParent();
    Layout();

    // Only now do the splitters have their real size to halve.
    SplitterWindow2->SetSashPosition(SplitterWindow2->GetClientSize().GetHeight() / 2);
    SplitterWindow1->SetSashPosition(SplitterWindow1->GetClientSize().GetWidth() / 2);

    _runner = std::make_unique<LuaRunner>(_frame);
#if defined(PYTHON_RUNNER)
    _pyrunner = std::make_unique<PythonRunner>(_frame);
#endif

    LoadScriptDir();
}

ScriptsDialog::~ScriptsDialog()
{
}

void ScriptsDialog::OnButton_RefreshClick(wxCommandEvent& event)
{
    LoadScriptDir();
}

void ScriptsDialog::OnButton_RunClick(wxCommandEvent& event)
{
    Run_Selected_Script();
}

void ScriptsDialog::OnButton_ClearClick(wxCommandEvent& event)
{
    TextCtrl_Log->Clear();
}

void ScriptsDialog::OnListRClick(wxContextMenuEvent& event)
{
    wxMenu mnu;
    const int view = mnu.Append(wxID_ANY, _("View Script"))->GetId();
    mnu.Enable(view, ListBoxScripts->GetSelection() != wxNOT_FOUND);
    const int folder = mnu.Append(wxID_ANY, _("Open Folder"))->GetId();

    const int chosen = GetPopupMenuSelectionFromUser(mnu);
    if (chosen == view) {
        ViewScript();
    } else if (chosen == folder) {
        OpenFolder();
    }
}

void ScriptsDialog::ViewScript()
{
    int sel = ListBoxScripts->GetSelection();
    if (sel == wxNOT_FOUND) {
        return;
    }

    auto const filePath = _scripts.at(sel);
    wxFileName fn(filePath);

    wxFileType* ft = wxTheMimeTypesManager->GetFileTypeFromExtension(fn.GetExt());
    wxString command;
    if (ft != nullptr) {
        command = ft->GetOpenCommand(fn.GetFullPath());
    }
    // if there is no LUA file handler or no command to open them, treat them as text files
    if (ft == nullptr || command.empty()) {
        ft = wxTheMimeTypesManager->GetFileTypeFromExtension("txt");
        if (ft != nullptr) {
            command = ft->GetOpenCommand(fn.GetFullPath());
        }
    }
#ifdef __APPLE__
    if (command.empty()) {
        // just bail to the standard open in editor command
        command = "open -e " + fn.GetFullPath().ToStdString();
    }
#endif

    if (!command.empty()) {
        wxUnsetEnv("LD_PRELOAD");
        spdlog::info("Opening script '{}' via '{}'", (const char*)filePath.c_str(), command.ToStdString().c_str());
        wxExecute(command);
    } else {
        spdlog::warn("Unable to open script as no program can open the file {}.", (const char*)filePath.c_str());
    }
}

void ScriptsDialog::OpenFolder()
{
    int sel = ListBoxScripts->GetSelection();
    if (sel == wxNOT_FOUND) {
        const wxString folder = _runner->GetUserScriptFolder();
        if (!wxDir::Exists(folder)) {
            wxDir::Make(folder);
        }
        wxLaunchDefaultApplication(folder);
        return;
    }
    wxLaunchDefaultApplication(wxPathOnly(_scripts.at(sel)));
}

void ScriptsDialog::OnListBoxScriptsDClick(wxCommandEvent& event)
{
    Run_Selected_Script();
}


void ScriptsDialog::LoadScriptDir()
{
    wxLogNull logNo; //kludge: avoid "error 0" message from wxWidgets
    

    wxString scriptFolder = _runner->GetUserScriptFolder();
    const int oldSelection = ListBoxScripts->GetSelection();
    const wxString selected = oldSelection == wxNOT_FOUND ? wxString() : _scripts.at(oldSelection);

    while ((int)ListBoxScripts->GetCount() > 0) {
        ListBoxScripts->Delete(0);
    }
    _scripts.clear();

    spdlog::info("Scanning User Script folder: {}", (const char*)scriptFolder.c_str());
    if (wxDir::Exists(scriptFolder)) {
        ProcessScriptDir(scriptFolder);
    }

    spdlog::info("Scanning System Script folder: {}", (const char*)scriptFolder.c_str());
    scriptFolder = LuaRunner::GetSystemScriptFolder();
    if (wxDir::Exists(scriptFolder)) {
        ProcessScriptDir(scriptFolder);
    }

    if (!selected.empty()) {
        ListBoxScripts->SetSelection(_scripts.Index(selected));
    }
    ShowSelected();
}

void ScriptsDialog::ProcessScriptDir(wxString const& dir)
{
    wxDir directory;
    directory.Open(dir);

    wxArrayString files;
    GetAllFilesInDir(dir, files, "*.lua");
    for (auto & file : files) {
        wxFileName fn(file);
        wxString path = fn.GetFullPath();
        _scripts.push_back(path);
        ListBoxScripts->Append(fn.GetFullName());
    }

#if defined(PYTHON_RUNNER)
    files.clear();
    GetAllFilesInDir(dir, files, "*.py");
    for (auto & file : files) {
        wxFileName fn(file);
        wxString path = fn.GetFullPath();
        _scripts.push_back(path);
        ListBoxScripts->Append(fn.GetFullName());
    }
#endif
}

void ScriptsDialog::Run_Selected_Script()
{
    int sel = ListBoxScripts->GetSelection();
    if (sel == wxNOT_FOUND) {
        return;
    }
    SetCursor(wxCURSOR_WAIT);

    ListBoxScripts->Disable();
    Button_Run->Disable();
    Button_Refresh->Disable();
    Button_Download->Disable();

    auto filePath = _scripts.at(sel);

    if (filePath.EndsWith(".lua")) {
        Run_Lua_Script(filePath);
    } else if (filePath.EndsWith(".py")) {
        Run_Python_Script(filePath);
    }

    ListBoxScripts->Enable();
    Button_Run->Enable();
    Button_Refresh->Enable();
    Button_Download->Enable();
    SetCursor(wxCURSOR_ARROW);
}

void ScriptsDialog::Run_Lua_Script(wxString const& filepath) const
{
    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets
    


    auto LogMessage = [&](std::string const& message) {
        TextCtrl_Log->AppendText(wxString::FromUTF8(message));
        TextCtrl_Log->AppendText("\n");
        spdlog::info("{}", message);
    };
    _runner->Run_Script(filepath, LogMessage);
}

void ScriptsDialog::Run_Python_Script(wxString const& filepath) const
{
#if defined(PYTHON_RUNNER)
    wxLogNull logNo; // kludge: avoid "error 0" message from wxWidgets
    


    auto LogMessage = [&](std::string const& message) {
        TextCtrl_Log->AppendText(wxString::FromUTF8(message));
        TextCtrl_Log->AppendText("\n");
        spdlog::info("{}", message);
    };
    _pyrunner->Run_Script(filepath, LogMessage);
#endif
}

void ScriptsDialog::OnButton_DownloadClick(wxCommandEvent& event)
{
    //https://api.github.com/repos/xLightsSequencer/xLights/contents/resources/scripts
    std::string json_data;
    std::string error;
    {
        wxBusyCursor busy;
        json_data = CurlManager::HTTPSGet(R"(https://api.github.com/repos/xLightsSequencer/xLights/contents/resources/scripts)", "", "", 10, {}, nullptr, false, &error);
    }
    std::vector<std::pair<wxString, wxString>> scripts = std::vector<std::pair<wxString, wxString>>();

    try {
        nlohmann::json val = nlohmann::json::parse(json_data);
        if (val.is_array()) {
            for (const auto& item : val) {
                if (item.is_object() && item.contains("name") && item.contains("download_url") && item.contains("type")) {
                    auto name = item.at("name").get<std::string>();
                    auto link = item.at("download_url").get<std::string>();
                    auto type = item.at("type").get<std::string>();

                    if (type == "file" && !name.empty() && !link.empty()) {
                        scripts.emplace_back(name, link);
                    }
                }
            }
        }
        
    } catch (std::exception&)
    {}
    if (scripts.empty()) {
        wxString message = _("The list of scripts could not be downloaded. Check your internet connection and try again.");
        if (!error.empty()) {
            message += "\n\n" + FromUTF8(error);
        }
        DisplayError(ToUTF8(message), this);
        return;
    }
    wxArrayString itemList;
    std::transform(scripts.begin(), scripts.end(),
                           std::back_inserter(itemList), [](auto const& str) { return str.first; });

    wxMultiChoiceDialog dlg(this, _("Choose the scripts to download:"), _("Download Scripts"), itemList);
    //OptimiseDialogPosition(&dlg);
    wxString scriptFolder = _runner->GetUserScriptFolder();
    if (dlg.ShowModal() == wxID_OK ) {
        if (!wxDir::Exists(scriptFolder)) {
            wxDir::Make(scriptFolder);
        }
        wxString failed;
        { // the progress window goes away with this block: hiding it does nothing on Windows
            wxProgressDialog prog = wxProgressDialog(_("Download Scripts"), _("Downloading..."), 100, this, wxPD_APP_MODAL | wxPD_AUTO_HIDE);
            prog.Show();
            prog.CenterOnParent();
            for (auto const& idx : dlg.GetSelections()) {
                auto name = scripts[idx].first;
                auto progress = [&prog](int pos) {
                    int uiPos = pos / 10;
                    if (uiPos < 0) {
                        uiPos = 0;
                    }
                    if (uiPos > 99) {
                        uiPos = 99;
                    }
                    return prog.Update(uiPos);
                };
                if (!CurlManager::HTTPSGetFile(scripts[idx].second.ToStdString(), scriptFolder + wxFileName::GetPathSeparator() + name, "", "", 600, progress)) {
                    failed += "\n" + name;
                }
            }
        }
        LoadScriptDir();
        if (!failed.empty()) {
            DisplayError(ToUTF8(_("These scripts could not be downloaded:") + failed), this);
        }
    }
}

void ScriptsDialog::OnListBoxScriptsSelect(wxCommandEvent& event)
{
    ShowSelected();
}

void ScriptsDialog::ShowSelected()
{
    int sel = ListBoxScripts->GetSelection();
    Button_Run->Enable(sel != wxNOT_FOUND);
    Button_ViewScript->Enable(sel != wxNOT_FOUND);
    if (sel == wxNOT_FOUND) {
        TextCtrlAbout->SetValue(_scripts.empty() ? _("No scripts yet. Choose Download Scripts to get some, or Open Folder to add your own.") : _("Choose a script to see what it does."));
        return;
    }

    auto filePath = _scripts.at(sel);
    wxString about;
    if (filePath.EndsWith(".lua")) {
        about = ReadLuaHeader(filePath);
    } else if (filePath.EndsWith(".py")) {
        about = ReadPythonHeader(filePath);
    }
    about.Trim().Trim(false);
    TextCtrlAbout->SetValue(about.empty() ? _("This script has no description.") : about);
}

wxString ScriptsDialog::ReadLuaHeader(wxString const& filepath)
{
    wxString help_text;
    bool comment_block = false;
    if (FileExists(filepath)) {
        wxFileInputStream input(filepath);
        if (input.IsOk()) {
            wxTextInputStream text(input);
            while (!input.Eof()) {
                wxString s = text.ReadLine();
                if (s.StartsWith("--[[")) {
                    wxString temp_text = s.substr(4).Trim().Trim(false);
                    if (temp_text.Contains("--]]")) {
                        temp_text.Replace("--]]", "");
                        help_text += temp_text;
                        help_text += "\n";
                        break;
                    }
                    help_text += temp_text;
                    help_text += "\n";
                    comment_block = true;
                } else if (s.Contains("--]]")) {
                    auto idx = s.find_last_of("--]]");
                    help_text += s.substr(0,idx - 3).Trim().Trim(false);
                    help_text += "\n";
                    break;
                } else if (s.StartsWith("--")) {
                    help_text += s.substr(2).Trim().Trim(false);
                    help_text += "\n";
                } else if (comment_block) {
                    help_text += s.Trim().Trim(false);
                    help_text += "\n";
                } else {
                    break;
                }
            }
        }
    }
    return help_text;
}

// The module docstring, or else the leading # comment lines.
wxString ScriptsDialog::ReadPythonHeader(wxString const& filepath)
{
    wxString help_text;
    if (!FileExists(filepath)) {
        return help_text;
    }
    wxFileInputStream input(filepath);
    if (!input.IsOk()) {
        return help_text;
    }
    wxTextInputStream text(input);
    wxString quote;
    while (!input.Eof()) {
        wxString line = text.ReadLine();
        line.Trim().Trim(false);
        if (!quote.empty()) {
            if (line.Contains(quote)) {
                help_text += line.Left(line.Find(quote)) + "\n";
                break;
            }
            help_text += line + "\n";
        } else if (line.StartsWith("#")) {
            if (!line.StartsWith("#!") && !line.Contains("coding:") && !line.Contains("coding=")) {
                help_text += line.Mid(1).Trim(false) + "\n";
            }
        } else if (line.StartsWith("\"\"\"") || line.StartsWith("'''")) {
            quote = line.Left(3);
            wxString const rest = line.Mid(3);
            if (rest.Contains(quote)) {
                help_text += rest.Left(rest.Find(quote)) + "\n";
                break;
            }
            if (!rest.empty()) {
                help_text += rest + "\n";
            }
        } else if (!line.empty() || !help_text.empty()) {
            break;
        }
    }
    return help_text;
}
