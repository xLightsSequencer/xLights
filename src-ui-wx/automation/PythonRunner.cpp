/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "PythonRunner.h"
#include "xLightsMain.h"
#include "sequencer/BatchRenderDialog.h"
#include "shared/dialogs/CheckboxSelectDialog.h"
#include "UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "utils/ExternalHooks.h"

#include <log.h>

#include <wx/dirdlg.h>
#include <wx/stdpaths.h>

#include <stdexcept>

#if __has_include("Python.h") && __has_include(<pybind11/pybind11.h>)
#include <pybind11/embed.h>
#include <pybind11/pytypes.h>
#include <pybind11/stl.h>

namespace py = pybind11;
using namespace py::literals;
#define PYTHON_RUNNER
#endif

PythonRunner::PythonRunner(xLightsFrame* frame) :
    _frame(frame)
{}

std::string PythonRunner::GetUserScriptFolder() const
{
    return _frame->GetShowDirectory() + GetPathSeparator() + "scripts" + GetPathSeparator();
}

std::string PythonRunner::GetSystemScriptFolder()
{
#ifndef __WXMSW__
    return (wxStandardPaths::Get().GetResourcesDir() + GetPathSeparator() + "scripts").utf8_string();
#else
    return (wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath() + GetPathSeparator() + "scripts").utf8_string();
#endif
}

std::string PythonRunner::GetShowFolder() const
{
    return _frame->GetShowDirectory();
}

std::string PythonRunner::RunCommand(std::string const& jsonRequest) const
{
    return _frame->ProcessxlDoAutomation(jsonRequest);
}

void PythonRunner::Log(std::string const& msg) const
{
    if (_log) {
        _log(msg);
    } else {
        spdlog::info("PythonRunner: {}", msg);
    }
}

void PythonRunner::ShowMessage(std::string const& text) const
{
    wxMessageBox(text, text, wxOK);
}

std::string PythonRunner::PromptString(std::string const& message) const
{
    wxTextEntryDialog dialog(_frame, message, message);
    if (dialog.ShowModal() == wxID_OK) {
        return dialog.GetValue().utf8_string();
    }
    return {};
}

std::string PythonRunner::PromptOption(std::string const& question, std::string const& title, std::string const& button1, std::string const& button2) const
{
    wxMessageDialog dlg(_frame, question, title, wxYES_NO | wxICON_QUESTION);
    dlg.SetYesNoLabels(button1.c_str(), button2.c_str());
    return dlg.ShowModal() == wxID_YES ? button1 : button2;
}

std::string PythonRunner::PromptDirectory(std::string const& message, std::string const& defaultPath) const
{
    wxDirDialog dialog(_frame, message, defaultPath, wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) {
        return dialog.GetPath().utf8_string();
    }
    return {};
}

std::string PythonRunner::PromptSelection(std::list<std::string> const& items, std::string const& message) const
{
    wxArrayString itemList;
    for (auto const& item : items) {
        itemList.Add(wxString::FromUTF8(item));
    }
    itemList.Sort();
    wxSingleChoiceDialog dlg(_frame, message, message, itemList);

    if (dlg.ShowModal() == wxID_OK) {
        return dlg.GetStringSelection().utf8_string();
    }
    return {};
}

std::list<std::string> PythonRunner::PromptMultiSelection(std::list<std::string> const& items, std::string const& message) const
{
    wxArrayString itemList;
    for (auto const& item : items) {
        itemList.Add(wxString::FromUTF8(item));
    }

    // pre-select all items, as the Lua version does
    CheckboxSelectDialog dlg(_frame, _("Select Items"), itemList, itemList, message);

    std::list<std::string> result;
    if (dlg.ShowModal() == wxID_OK) {
        for (auto const& item : dlg.GetSelectedItems()) {
            result.push_back(ToStdString(item));
        }
    }
    return result;
}

std::pair<std::list<std::string>, bool> PythonRunner::PromptSequences() const
{
    std::list<std::string> sequenceList;
    bool forceHighDefinitionRender = false;

    BatchRenderDialog dlg(_frame, _frame->GetOutputManager());
    dlg.SetTitle("Select Sequences");
    dlg.Button_Ok->SetLabel("OK"); // the script decides what to do with the sequences
    if (dlg.Prepare(_frame->GetShowDirectory()) && dlg.ShowModal() == wxID_OK) {
        wxArrayString files = dlg.GetFileList();

        for (auto const& f : files) {
            wxFileName fname(_frame->GetShowDirectory() + GetPathSeparator() + f);
            if (FileExists(fname)) {
                sequenceList.push_back(fname.GetFullPath().utf8_string());
            } else {
                spdlog::info("PromptSequences: Sequence File not Found: {}.", fname.GetFullPath().utf8_string());
            }
        }
        if (dlg.CheckBox_ForceHighDefinition->IsChecked()) {
            forceHighDefinitionRender = true;
        }
    }
    return std::make_pair(sequenceList, forceHighDefinitionRender);
}

#if defined(PYTHON_RUNNER)

namespace {

PythonRunner* s_activeRunner = nullptr;

PythonRunner const& ActiveRunner()
{
    if (s_activeRunner == nullptr) {
        throw std::runtime_error("xlights functions can only be called while xLights is running a script");
    }
    return *s_activeRunner;
}

std::list<std::string> ToStringList(py::handle items)
{
    std::list<std::string> result;
    for (auto item : py::iter(items)) {
        result.push_back(py::str(item).cast<std::string>());
    }
    return result;
}

// Values keep their JSON types (True -> true, lists -> arrays); anything json
// can't encode is passed as its str().
std::string BuildRequest(std::string const& cmd, py::object const& params, py::dict const& kwargs)
{
    py::dict request = params.is_none() ? py::dict() : py::dict(params);
    request.attr("update")(kwargs);
    request["cmd"] = cmd;
    auto dumps = py::module_::import("json").attr("dumps");
    return dumps(request, "default"_a = py::module_::import("builtins").attr("str")).cast<std::string>();
}

py::object ParseResponse(std::string const& response)
{
    try {
        return py::module_::import("json").attr("loads")(response);
    } catch (py::error_already_set&) {
        return py::str(response);
    }
}

std::string FormatException(py::error_already_set& e, bool withTraceback)
{
    try {
        auto traceback = py::module_::import("traceback");
        py::object trace = e.trace() ? py::reinterpret_borrow<py::object>(e.trace()) : py::none();
        py::object lines = withTraceback ? traceback.attr("format_exception")(e.type(), e.value(), trace)
                                         : traceback.attr("format_exception_only")(e.type(), e.value());
        return py::str("").attr("join")(lines).cast<std::string>();
    } catch (...) {
        return e.what();
    }
}

const char* const HELPER_SOURCE = R"PY(
class _LogWriter:
    """File-like object that sends whole lines to the script log."""

    def __init__(self, prefix=""):
        self._buffer = ""
        self._prefix = prefix

    def write(self, text):
        self._buffer += text
        while "\n" in self._buffer:
            line, self._buffer = self._buffer.split("\n", 1)
            Log(self._prefix + line)
        return len(text)

    def flush(self):
        if self._buffer:
            Log(self._prefix + self._buffer)
            self._buffer = ""

    def isatty(self):
        return False


def _forget_script_modules(before, folders):
    """Drop modules imported from the script folders so edits are picked up next run."""
    import os
    import sys
    roots = [os.path.join(os.path.normcase(os.path.abspath(f)), "") for f in folders if f]
    for name in [n for n in sys.modules if n not in before]:
        path = getattr(sys.modules[name], "__file__", None)
        if path and any(os.path.normcase(os.path.abspath(path)).startswith(r) for r in roots):
            del sys.modules[name]
)PY";

} // namespace

PYBIND11_EMBEDDED_MODULE(xlights, m)
{
    m.doc() = "Access to xLights from scripts run in Tools > Run Script.";

    m.attr("ShowFolder") = "";
    m.attr("UserScriptsFolder") = "";
    m.attr("SystemScriptsFolder") = "";

    m.def(
        "RunCommand", [](std::string const& cmd, py::object const& params, py::kwargs const& kwargs) {
            return ParseResponse(ActiveRunner().RunCommand(BuildRequest(cmd, params, kwargs)));
        },
        "cmd"_a, "params"_a = py::none(),
        "Run an xLights automation command and return the decoded JSON response. Parameters can be given as a dict, as keyword arguments, or both.");

    m.def(
        "Log", [](py::args const& args) {
            std::string text;
            for (auto arg : args) {
                if (!text.empty()) {
                    text += " ";
                }
                text += py::str(arg).cast<std::string>();
            }
            ActiveRunner().Log(text);
        },
        "Write a line to the script log.");

    m.def(
        "ShowMessage", [](std::string const& text) { ActiveRunner().ShowMessage(text); }, "text"_a);
    m.def(
        "PromptString", [](std::string const& message) { return ActiveRunner().PromptString(message); }, "message"_a);
    m.def(
        "PromptOption", [](std::string const& question, std::string const& title, std::string const& button1, std::string const& button2) {
            return ActiveRunner().PromptOption(question, title, button1, button2);
        },
        "question"_a, "title"_a = "Question", "button1"_a = "Yes", "button2"_a = "No",
        "Ask a two-button question and return the label of the button pressed.");
    m.def(
        "PromptDirectory", [](std::string const& message, std::string const& defaultPath) {
            return ActiveRunner().PromptDirectory(message, defaultPath);
        },
        "message"_a, "default_path"_a = "", "Return the chosen folder, or an empty string if cancelled.");
    m.def(
        "PromptSelection", [](py::object const& items, std::string const& message) {
            return ActiveRunner().PromptSelection(ToStringList(items), message);
        },
        "items"_a, "message"_a, "Return the chosen item, or an empty string if cancelled.");
    m.def(
        "PromptMultiSelection", [](py::object const& items, std::string const& message) {
            return ActiveRunner().PromptMultiSelection(ToStringList(items), message);
        },
        "items"_a, "message"_a, "Return the list of checked items.");
    m.def(
        "PromptSequences", []() { return ActiveRunner().PromptSequences(); },
        "Return (sequence_paths, force_high_definition) from the batch-render sequence picker.");

    py::exec(HELPER_SOURCE, m.attr("__dict__"));
}

namespace {

// Where a packaged build ships its own Python, or empty to use the system's.
// Windows: <exe dir>/python holds the embeddable distribution (stdlib zip and
// .pyd modules; python3XY.dll itself sits beside the exe so the loader finds it).
// macOS: the app embeds Python.framework, whose Versions/3.Y is the prefix.
// Elsewhere: <resources>/python is a standard prefix with lib/python3.Y.
std::string BundledPythonHome()
{
#ifdef __WXMSW__
    std::string const home = (wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath() + "\\python").utf8_string();
    std::string const marker = home + "\\python" + std::to_string(PY_MAJOR_VERSION) + std::to_string(PY_MINOR_VERSION) + ".zip";
#elif defined(__WXOSX__)
    wxFileName contents(wxStandardPaths::Get().GetExecutablePath());
    contents.RemoveLastDir();
    std::string const version = std::to_string(PY_MAJOR_VERSION) + "." + std::to_string(PY_MINOR_VERSION);
    std::string const home = (contents.GetPath() + "/Frameworks/Python.framework/Versions/").utf8_string() + version;
    std::string const marker = home + "/lib/python" + version + "/os.py";
#else
    std::string const home = (wxStandardPaths::Get().GetResourcesDir() + "/python").utf8_string();
    std::string const marker = home + "/lib/python" + std::to_string(PY_MAJOR_VERSION) + "." + std::to_string(PY_MINOR_VERSION) + "/os.py";
#endif
    return FileExists(marker, false) ? home : std::string();
}

void CheckStatus(PyStatus const& status, PyConfig& config)
{
    if (PyStatus_Exception(status)) {
        PyConfig_Clear(&config);
        throw std::runtime_error(std::string("Could not configure Python: ") + (status.err_msg ? status.err_msg : "unknown error"));
    }
}

void StartInterpreter()
{
    PyConfig config;
    std::string const home = BundledPythonHome();
    if (home.empty()) {
        // System Python: keep the user's site-packages and environment.
        PyConfig_InitPythonConfig(&config);
        config.install_signal_handlers = 0;
        config.parse_argv = 0;
    } else {
        // Bundled Python: ignore PYTHONHOME/PYTHONPATH and any other Python
        // installed on the machine, which would otherwise mix in a different
        // version's stdlib.
        PyConfig_InitIsolatedConfig(&config);
#ifdef __WXOSX__
        // .pyc files written into the signed app bundle would break its
        // signature, and the bundled stdlib already ships compiled.
        config.write_bytecode = 0;
#endif
        std::wstring const whome = wxString::FromUTF8(home).ToStdWstring();
        CheckStatus(PyConfig_SetString(&config, &config.home, whome.c_str()), config);
#ifdef __WXMSW__
        std::wstring const zip = whome + L"\\python" + std::to_wstring(PY_MAJOR_VERSION) + std::to_wstring(PY_MINOR_VERSION) + L".zip";
        std::wstring const sitePackages = whome + L"\\Lib\\site-packages";
        config.module_search_paths_set = 1;
        CheckStatus(PyWideStringList_Append(&config.module_search_paths, zip.c_str()), config);
        CheckStatus(PyWideStringList_Append(&config.module_search_paths, whome.c_str()), config);
        CheckStatus(PyWideStringList_Append(&config.module_search_paths, sitePackages.c_str()), config);
#endif
    }
    spdlog::info("PythonRunner: starting Python {} ({}).", PY_VERSION, home.empty() ? "system" : home);
    py::initialize_interpreter(&config, 0, nullptr, false);
}

// Names from the original Python API, kept so existing scripts still run.
void AddLegacyNames(py::dict& globals, py::module_& xl)
{
    globals["showfolder"] = xl.attr("ShowFolder");
    globals["userscriptsfolder"] = xl.attr("UserScriptsFolder");
    globals["systemscriptsfolder"] = xl.attr("SystemScriptsFolder");
    globals["userscripsfolder"] = xl.attr("UserScriptsFolder");
    globals["systemscripsfolder"] = xl.attr("SystemScriptsFolder");
    globals["showmessage"] = xl.attr("ShowMessage");
    globals["PromptString"] = xl.attr("PromptString");
    globals["PromptSelection"] = xl.attr("PromptSelection");
    globals["log"] = xl.attr("Log");
    globals["promptsequences"] = py::cpp_function([]() { return ActiveRunner().PromptSequences().first; });
    globals["runcommand"] = py::cpp_function(
        [](std::string const& cmd, py::object const& params) {
            return ActiveRunner().RunCommand(BuildRequest(cmd, params, py::dict()));
        },
        "cmd"_a, "params"_a = py::none());
}

// Puts sys.path / stdout / stderr / argv back however the script ends.
class ScriptEnvironment
{
public:
    ScriptEnvironment(py::module_& sys, py::module_& xl, std::string const& filepath, std::list<std::string> const& searchPaths) :
        _sys(sys), _xl(xl)
    {
        _modules = py::set(sys.attr("modules"));
        _folders = py::cast(searchPaths);
        _path = sys.attr("path").attr("copy")();
        _stdout = sys.attr("stdout");
        _stderr = sys.attr("stderr");
        _argv = py::getattr(sys, "argv", py::none());

        py::list path = sys.attr("path");
        for (auto it = searchPaths.rbegin(); it != searchPaths.rend(); ++it) {
            path.insert(0, *it);
        }
        _out = xl.attr("_LogWriter")();
        _err = xl.attr("_LogWriter")("ERROR: ");
        sys.attr("stdout") = _out;
        sys.attr("stderr") = _err;
        py::list argv;
        argv.append(filepath);
        sys.attr("argv") = argv;
    }

    ~ScriptEnvironment()
    {
        try {
            _out.attr("flush")();
            _err.attr("flush")();
            _sys.attr("stdout") = _stdout;
            _sys.attr("stderr") = _stderr;
            _sys.attr("path") = _path;
            _xl.attr("_forget_script_modules")(_modules, _folders);
            if (_argv.is_none()) {
                if (py::hasattr(_sys, "argv")) {
                    _sys.attr("__delattr__")("argv");
                }
            } else {
                _sys.attr("argv") = _argv;
            }
        } catch (std::exception& e) {
            spdlog::warn("PythonRunner: could not restore interpreter state: {}", e.what());
        }
    }

private:
    py::module_& _sys;
    py::module_& _xl;
    py::object _modules;
    py::object _folders;
    py::object _path;
    py::object _stdout;
    py::object _stderr;
    py::object _argv;
    py::object _out;
    py::object _err;
};

} // namespace

#endif

bool PythonRunner::Run_Script(std::string const& filepath, std::function<void(std::string const& msg)> SendResponse)
{
    _log = SendResponse;
#if defined(PYTHON_RUNNER)
    // The interpreter is started once and kept for the life of the app:
    // restarting it per script breaks extension modules such as numpy.
    // The main thread keeps the GIL, and scripts only run on the main thread.
    // A script can run another one with the runScript command.
    PythonRunner* const outerRunner = s_activeRunner;
    s_activeRunner = this;
    bool ok = true;
    try {
        if (!Py_IsInitialized()) {
            StartInterpreter();
        }
        auto sys = py::module_::import("sys");
        auto xl = py::module_::import("xlights");
        xl.attr("ShowFolder") = GetShowFolder();
        xl.attr("UserScriptsFolder") = GetUserScriptFolder();
        xl.attr("SystemScriptsFolder") = GetSystemScriptFolder();

        std::string const scriptFolder = wxFileName(wxString::FromUTF8(filepath)).GetPath().utf8_string();
        ScriptEnvironment env(sys, xl, filepath, { scriptFolder, GetUserScriptFolder(), GetSystemScriptFolder() });

        // Each run gets fresh globals, so names don't leak between scripts and
        // functions defined in the script can see the API.
        py::dict globals;
        globals["__builtins__"] = py::module_::import("builtins");
        globals["__name__"] = "__main__";
        globals["__file__"] = filepath;
        globals["xlights"] = xl;
        AddLegacyNames(globals, xl);

        try {
            py::eval_file(filepath, globals);
        } catch (py::error_already_set& e) {
            if (e.matches(PyExc_SystemExit)) {
                py::object code = e.value().attr("code");
                if (!code.is_none() && !(py::isinstance<py::int_>(code) && code.cast<long>() == 0)) {
                    Log("Script exited with code " + py::str(code).cast<std::string>());
                    ok = false;
                }
            } else {
                std::string const details = FormatException(e, true);
                spdlog::info("PythonRunner: Error Running Script: {}.", filepath);
                spdlog::info("PythonRunner: Error: {}.", details);
                Log(details);
                wxMessageBox("Error Running Script: " + filepath + "\n\n" + FormatException(e, false), "Script Error", wxOK);
                ok = false;
            }
        }
    } catch (std::exception& e) {
        spdlog::info("PythonRunner: Throw Running Script: {}.", filepath);
        spdlog::info("PythonRunner: Error: {}.", e.what());
        Log(e.what());
        wxMessageBox(e.what(), "Error", wxOK);
        ok = false;
    }
    s_activeRunner = outerRunner;
    return ok;
#else
    Log("This build of xLights does not include Python support.");
    return false;
#endif
}
