/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LuaRunner.h"
#include "xLightsMain.h"
#include "sequencer/BatchRenderDialog.h"
#include "shared/dialogs/CheckboxSelectDialog.h"
#include "UtilFunctions.h"
#include "utils/ExternalHooks.h"
#include "shared/utils/wxUtilities.h"

#include <log.h>

#include <wx/dirdlg.h>
#include <wx/stdpaths.h>

#include <cmath>

LuaRunner::LuaRunner(xLightsFrame* frame) :
    _frame(frame)
{}

std::string LuaRunner::GetUserScriptFolder() const
{
    return _frame->GetShowDirectory() + GetPathSeparator() + "scripts" + GetPathSeparator();
}

std::string LuaRunner::GetSystemScriptFolder()
{
#ifndef __WXMSW__
    return wxStandardPaths::Get().GetResourcesDir() + GetPathSeparator() + "scripts";
#else
    return wxFileName(wxStandardPaths::Get().GetExecutablePath()).GetPath() + GetPathSeparator() + "scripts";
#endif
}

void LuaRunner::ShowMessage(std::string const& text) const
{
    wxMessageBox(text, text, wxOK);
}

std::string LuaRunner::PromptOption(std::string const& question, std::string const& title, std::string const& button1, std::string const& button2) const
{
    wxMessageDialog dlg(_frame, question, title, wxYES_NO | wxICON_QUESTION);
    dlg.SetYesNoLabels(button1.c_str(), button2.c_str());
    return dlg.ShowModal() == wxID_YES ? button1 : button2;
}

std::string LuaRunner::PromptString(std::string const& message) const
{
    wxTextEntryDialog dialog(_frame, message, message);
    if (dialog.ShowModal() == wxID_OK) {
        return dialog.GetValue();
    }
    return {};
}

std::string LuaRunner::PromptDirectory(std::string const& message, std::string const& defaultPath) const
{
    wxDirDialog dialog(_frame, message, defaultPath, wxDD_DEFAULT_STYLE | wxDD_DIR_MUST_EXIST);
    if (dialog.ShowModal() == wxID_OK) {
        return dialog.GetPath();
    }
    return {};
}

std::string LuaRunner::PromptSelection(sol::object const& items, std::string const& message) const
{
    wxArrayString itemList = getArrayString(items);

    itemList.Sort();
    wxSingleChoiceDialog dlg(_frame, message, message, itemList);

    if (dlg.ShowModal() == wxID_OK) {
        return dlg.GetStringSelection();
    }
    return {};
}

std::list<std::string> LuaRunner::PromptMultiSelection(sol::object const& items, std::string const& message) const
{
    wxArrayString itemList = getArrayString(items);

    // pre-select all items
    CheckboxSelectDialog dlg(_frame, _("Select Items"), itemList, itemList, message);

    std::list<std::string> result;
    if (dlg.ShowModal() == wxID_OK) {
        for (auto const& item : dlg.GetSelectedItems()) {
            result.push_back(ToStdString(item));
        }
    }
    return result;
}

std::pair<std::list<std::string>, bool> LuaRunner::PromptSequences() const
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

std::list<std::string> LuaRunner::SplitString(std::string const& text, char const& delimiter) const
{
    auto items = wxSplit(text, delimiter);
    std::list<std::string> itemList;

    std::transform(items.begin(), items.end(), std::back_inserter(itemList),
                   [](auto const& str) { return str; });
    return itemList;
}

std::string LuaRunner::JoinString(sol::object const& list, char const& delimiter) const
{
    wxArrayString const itemList = getArrayString(list);

    return wxJoin(itemList, delimiter);
}

bool LuaRunner::Run_Script(std::string const& filepath, std::function<void(std::string const& msg)> SendResponse)
{ 
    
    sol::state lua;
    // open some common libraries
    lua.open_libraries(sol::lib::base, sol::lib::package, sol::lib::table, sol::lib::os, sol::lib::io, sol::lib::string, sol::lib::math );

    std::string const path = lua["package"]["path"];

    std::string const user_scripts_folder = GetUserScriptFolder();
    std::string const system_scripts_folder = GetSystemScriptFolder() + GetPathSeparator();
    lua["package"]["path"] = path + ";" + user_scripts_folder + "?.lua;" + system_scripts_folder + "?.lua";

    lua.set("userscriptsfolder", user_scripts_folder);
    lua.set("systemscriptsfolder", system_scripts_folder);
    // the original names, kept so existing scripts still run
    lua.set("userscripsfolder", user_scripts_folder);
    lua.set("systemscripsfolder", system_scripts_folder);
    lua.set("showfolder", _frame->GetShowDirectory());
    lua.set_function("RunCommand", &LuaRunner::RunCommand, this);

    lua.set_function("PromptSequences", &LuaRunner::PromptSequences, this);
    lua.set_function("ShowMessage", &LuaRunner::ShowMessage, this);
    lua.set_function("PromptOption", &LuaRunner::PromptOption, this);
    lua.set_function("PromptString", &LuaRunner::PromptString, this);
    lua.set_function("PromptDirectory", &LuaRunner::PromptDirectory, this);
    lua.set_function("PromptSelection", &LuaRunner::PromptSelection, this);
    lua.set_function("PromptMultiSelection", &LuaRunner::PromptMultiSelection, this);
    lua.set_function("SplitString", &LuaRunner::SplitString, this);
    lua.set_function("JoinString", &LuaRunner::JoinString, this);
    lua.set_function("JSONToTable", &LuaRunner::JSONToTable, this);
    lua.set_function("TableToJSON", &LuaRunner::TableToJSON, this);

    auto SendObjectResponse = [&](sol::object const& val) {
        SendObjResponse(val, SendResponse);
    };

    lua.set_function("Log", SendObjectResponse);

    try {
        sol::load_result lr = lua.load_file(filepath);

        // check if it's successfully loaded
        if (!lr.valid()) {
            sol::error err = lr;
            spdlog::info("LuaRunner: Script is Invalid: {}.", filepath);
            spdlog::info("LuaRunner: Error: {}.", err.what());
            wxMessageBox("Script is Invalid: " + filepath + "\n\n" + err.what(), "Load Script Error", wxOK);
            return false;
        }
        auto result2 = lr();

        // check if it was done properly
        if (!result2.valid()) {
            sol::error err2 = result2;
            spdlog::info("LuaRunner: Error Running Script: {}.", filepath);
            spdlog::info("LuaRunner: Error: {}.", err2.what());
            SendResponse(err2.what());
            wxMessageBox("Error Running Script: " + filepath + "\n\n" + err2.what(), "Script Error", wxOK);
            return false;
        }
    } catch (std::exception& e) {
        spdlog::info("LuaRunner: Throw Running Script: {}.", filepath);
        spdlog::info("LuaRunner: Error: {}.", e.what());
        SendResponse(e.what());
        wxMessageBox(e.what(), "Error", wxOK);
        return false;
    }
    return true;
}

void LuaRunner::SendObjResponse(sol::object const& val, std::function<void(std::string const& msg)> SendResponse) const
{
    if (val.is<bool>()) {
        return SendResponse(toStr(val.as<bool>()));
    }
    if (val.is<int>()) {
        return SendResponse(std::to_string(val.as<int>()));
    }
    if (val.is<double>()) {
        return SendResponse(std::to_string(val.as<double>()));
    }
    if (val.is<std::string>()) {
        return SendResponse(val.as<std::string>());
    }
    if (val.get_type() == sol::type::table) {
        for (auto const& it : val.as<sol::table>()) {
            SendObjResponse(it.first, SendResponse);
            SendObjResponse(it.second, SendResponse);
        }
        return;
    } 
    if (val.get_type() == sol::type::userdata) {
        if (val.is<std::list<std::string>>()) {
            auto const str_item = val.as<std::list<std::string>>();
            for (auto const& str : str_item) {
                SendResponse(str);
            }
            return;
        }
    }
    SendResponse("UnkownType");
}

sol::object LuaRunner::RunCommand(std::string const& cmd, sol::object const& parms, sol::this_state thislua)
{
    // Strings and numbers; "" for anything else
    auto text = [](sol::object const& o) {
        lua_State* L = o.lua_state();
        o.push();
        size_t len = 0;
        const char* s = lua_tolstring(L, -1, &len);
        std::string res = s != nullptr ? std::string(s, len) : std::string();
        lua_pop(L, 1);
        return res;
    };
    std::map<std::string, std::string> values;
    if (parms.get_type() == sol::type::table) {
        for (auto const& [key, value] : parms.as<sol::table>()) {
            // lua_tolstring gives nothing for a boolean
            values[text(key)] = value.get_type() == sol::type::boolean ? std::string(value.as<bool>() ? "true" : "false") : text(value);
        }
    } else if (parms.is<std::map<std::string, std::string>>()) {
        values = parms.as<std::map<std::string, std::string>>();
    }
    return JSONToTable(_frame->ProcessxlDoAutomation(CommandtoString(cmd, values)), thislua);
}

std::string LuaRunner::JSONtoString(nlohmann::json const& json) const {
    return json.dump(3, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string LuaRunner::CommandtoString(std::string const& cmd, std::map<std::string, std::string> const& parms) const
{
    nlohmann::json cmds;
    cmds["cmd"] = cmd;
    for (auto const&[key, value] : parms) {
        cmds[key] = value;
    }
    return JSONtoString(cmds);
}

sol::object LuaRunner::JSONToTable(std::string const& json, sol::this_state s) const
{
    
    sol::state_view lua = s;
    try {
        nlohmann::json val = nlohmann::json::parse(json);
        return getObjectType(val, lua);
    } catch (std::exception&) {
    }
    spdlog::info("LuaRunner: Could not Parse JSON: {}.", (const char*)json.c_str());
    return sol::make_object(lua, json);
}

std::string LuaRunner::TableToJSON(sol::object const& item) const
{
    nlohmann::json json;
    ObjectToJSON(item, json);
    return json.dump(3, ' ', false, nlohmann::json::error_handler_t::replace);
}

void LuaRunner::ObjectToJSON(sol::object const& items, nlohmann::json& json) const
{
    if (items.get_type() == sol::type::table) {
        for (auto const& it : items.as<sol::table>()) {
            auto key = it.first.as<std::string>();
            if (it.second.get_type() == sol::type::table) {
                ObjectToJSON(it.second, json[key]);
            } else if(it.second.get_type() == sol::type::string) {
                json[key] = it.second.as<std::string>();
            } else if (it.second.get_type() == sol::type::boolean) {
                json[key] = toStr(it.second.as<bool>());
            } else if (it.second.get_type() == sol::type::number) {
                if (is_integer(it.second.as<double>())) {
                    json[key] = std::to_string(it.second.as<int>());
                } else {
                    json[key] = std::to_string(it.second.as<double>());
                }
            }
        }
    } else if (items.get_type() == sol::type::userdata) {
        if (items.is<std::map<std::string, std::string>>()) {
            for (auto const& [key, val] : items.as<std::map<std::string, std::string>>()) {
                json[key] = val;
            }
        }
    }
}

sol::object LuaRunner::getObjectType( nlohmann::json const& val, sol::state_view lua) const
{
    if (val.is_string()) {
        return sol::make_object(lua, val.get<std::string>());
    }
    if (val.is_number_integer()) {
        return sol::make_object(lua, val.get<int>());
    }

    if (val.is_number_float()) {
        return sol::make_object(lua, val.get<float>());
    }
    if (val.is_boolean()) {
        return sol::make_object(lua, val.get<bool>());
    }
    if (val.is_array()) {
        sol::table arry = lua.create_table();
        for (size_t x = 0; x < val.size(); x++) {
            arry[x + 1] = getObjectType(val.at(x), lua);
        }
        return arry;
    }
    if (val.is_object()) {
        sol::table obj = lua.create_table();
        for (auto [nn, item] : val.items()) {
            obj[nn] = getObjectType(item, lua);
        }
        return obj;
    }
    return sol::make_object(lua, nullptr);
}

std::vector <std::string> LuaRunner::getArrayString(sol::object const& items) const
{
    std::vector<std::string> itemList;
    if (items.get_type() == sol::type::table) {
        for (auto const& it : items.as<sol::table>()) {
            if (it.second.get_type() == sol::type::string) {
                itemList.emplace_back(it.second.as<std::string>());
            }
        }
    } else if (items.get_type() == sol::type::userdata) {
        if (items.is<std::list<std::string>>()) {
            auto const str_item = items.as<std::list<std::string>>();
            std::transform(str_item.begin(), str_item.end(),
                           std::back_inserter(itemList), [](auto const& str) { return str; });
        }
    }
    return itemList;
}

bool LuaRunner::is_integer(double n) const
{
    int c = std::ceil(n);
    int f = std::floor(n);
    return f == c;
}
