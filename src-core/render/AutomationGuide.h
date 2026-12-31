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

// The text that tells an AI client how to work with xLights: the MCP server
// instructions, the MCP prompts, and the design guide listEffectTypes answers
// with (clients differ in which of these they show their model). It only
// describes what the commands do; every tool it names must exist
// (test_automation_guide.cpp).

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace AutomationGuide {

// Whether this host offers a tool: the desktop can open and create sequences,
// the iPad can't.
using HasTool = std::function<bool(const std::string& name)>;

// MCP "instructions". Older versions of some clients cut them at 2,048 characters, so they stay
// below that.
std::string Instructions(const HasTool& hasTool);

// Defaults for a good looking sequence, one advice per entry.
const std::vector<std::string>& DesignGuide();

struct PromptArgument {
    std::string name;
    std::string description;
};
struct Prompt {
    std::string name;
    std::string title;
    std::string description;
    std::vector<PromptArgument> arguments; // all optional
};
const std::vector<Prompt>& Prompts();
const Prompt* FindPrompt(const std::string& name);

// The message of one of Prompts(). Arguments that are missing or empty take
// the prompt's default.
std::string PromptText(const Prompt& prompt, const std::map<std::string, std::string>& arguments, const HasTool& hasTool);

} // namespace AutomationGuide
