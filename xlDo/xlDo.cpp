/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"

// for all others, include the necessary headers (this file is usually all you
// need because it includes almost all "standard" wxWidgets headers)
#ifndef WX_PRECOMP
    #include "wx/wx.h"
#endif

#include <wx/app.h>

#include "../src-ui-wx/automation/automation.h"
#include "../src-core/utils/LogFormat.h"

#include "spdlog/spdlog.h"
#include "spdlog/common.h"
#include "spdlog/sinks/stdout_color_sinks.h"

#ifdef _MSC_VER
    #pragma comment(lib, "libcurl.lib")
#endif

int main(int argc, char **argv)
{
    wxApp::CheckBuildOptions(WX_BUILD_OPTIONS_SIGNATURE, "program");

    // Messages go to stderr: stdout carries only xLights's reply, so a script
    // can read it as one JSON line.
    auto stderr_sink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();

    auto console_logger = std::make_shared<spdlog::logger>("xldo", stderr_sink);
    auto curl_logger = std::make_shared<spdlog::logger>("curl", stderr_sink);

    spdlog::register_logger(curl_logger);
    spdlog::initialize_logger(console_logger);
    spdlog::set_default_logger(console_logger);
    spdlog::set_formatter(MakeLogFormatter());
    spdlog::flush_on(spdlog::level::info);

    #ifdef __WXMSW__
    {
        // Turn on coloured console handling. When the output is redirected (a
        // script reading xlDo's output) there is no console mode to set: run
        // without colours instead of failing.
        HANDLE hOut = GetStdHandle(STD_ERROR_HANDLE);
        DWORD dwMode = 0;
        if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &dwMode)) {
            SetConsoleMode(hOut, dwMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
    #endif
    
    wxInitializer initializer;
    if (!initializer) {
        spdlog::error("Failed to initialize the wxWidgets library, aborting.");
        //fprintf(stderr, "\u001b[31;1mFailed to initialize the wxWidgets library, aborting.\u001b[0m\n");
        return 1;
    }

    spdlog::info("Start");

    return DoXLDoCommands(argc, argv);
}
