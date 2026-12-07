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

#include <functional>
#include <list>
#include <string>
#include <utility>

class xLightsFrame;

// Runs *.py scripts in an embedded interpreter. Scripts get an "xlights"
// module (import xlights) mirroring the Lua API; see resources/scripts/xlights.pyi.
class PythonRunner
{
public:
    explicit PythonRunner(xLightsFrame* frame);

    bool Run_Script(std::string const& filepath, std::function<void(std::string const& msg)> SendResponse);

    [[nodiscard]] std::string GetUserScriptFolder() const;
    [[nodiscard]] static std::string GetSystemScriptFolder();
    [[nodiscard]] std::string GetShowFolder() const;

    [[nodiscard]] std::string RunCommand(std::string const& jsonRequest) const;

    void ShowMessage(std::string const& text) const;
    [[nodiscard]] std::string PromptString(std::string const& message) const;
    [[nodiscard]] std::string PromptOption(std::string const& question, std::string const& title, std::string const& button1, std::string const& button2) const;
    [[nodiscard]] std::string PromptDirectory(std::string const& message, std::string const& defaultPath) const;
    [[nodiscard]] std::string PromptSelection(std::list<std::string> const& items, std::string const& message) const;
    [[nodiscard]] std::list<std::string> PromptMultiSelection(std::list<std::string> const& items, std::string const& message) const;
    [[nodiscard]] std::pair<std::list<std::string>, bool> PromptSequences() const;

    void Log(std::string const& msg) const;

private:
    xLightsFrame* _frame = nullptr;
    std::function<void(std::string const& msg)> _log;
};
