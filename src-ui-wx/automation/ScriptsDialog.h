#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <wx/dialog.h>
#include <wx/arrstr.h>

#include <map>
#include <memory>
#include <string>

#if __has_include("Python.h") && __has_include(<pybind11/pybind11.h>)
#define PYTHON_RUNNER
#endif

class wxButton;
class wxContextMenuEvent;
class wxListBox;
class wxSplitterWindow;
class wxStaticText;
class wxTextCtrl;

class LuaRunner;
#if defined(PYTHON_RUNNER)
class PythonRunner;
#endif
class xLightsFrame;

class ScriptsDialog : public wxDialog
{
	xLightsFrame* _frame = nullptr;
    wxArrayString _scripts;
    std::unique_ptr<LuaRunner> _runner;
	#if defined(PYTHON_RUNNER)
    std::unique_ptr<PythonRunner> _pyrunner;
	#endif

public:

	ScriptsDialog(wxWindow* parent, wxWindowID id = wxID_ANY, const wxPoint& pos = wxDefaultPosition, const wxSize& size = wxDefaultSize);
	virtual ~ScriptsDialog();

	wxButton* Button_Clear = nullptr;
	wxButton* Button_Download = nullptr;
	wxButton* Button_Refresh = nullptr;
	wxButton* Button_Run = nullptr;
	wxButton* Button_ViewScript = nullptr;
	wxButton* Button_OpenFolder = nullptr;
	wxListBox* ListBoxScripts = nullptr;
	wxSplitterWindow* SplitterWindow1 = nullptr;
	wxSplitterWindow* SplitterWindow2 = nullptr;
	wxStaticText* StaticText1 = nullptr;
	wxTextCtrl* TextCtrlAbout = nullptr;
	wxTextCtrl* TextCtrl_Log = nullptr;

private:

	void OnButton_RefreshClick(wxCommandEvent& event);
	void OnButton_RunClick(wxCommandEvent& event);
	void OnButton_ClearClick(wxCommandEvent& event);
	void OnListBoxScriptsDClick(wxCommandEvent& event);
	void OnButton_DownloadClick(wxCommandEvent& event);
	void OnListBoxScriptsSelect(wxCommandEvent& event);

	void OnListRClick(wxContextMenuEvent& event);
	void ViewScript();
	void OpenFolder();
	void ShowSelected();

	void Run_Selected_Script();
	void LoadScriptDir();
    void ProcessScriptDir(wxString const& dir);
    void Run_Lua_Script(wxString const& filepath) const;
	void Run_Python_Script(wxString const& filepath) const;
	wxString ReadLuaHeader(wxString const& filepath);
	wxString ReadPythonHeader(wxString const& filepath);
};
