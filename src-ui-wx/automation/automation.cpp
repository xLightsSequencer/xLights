/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "automation.h"

#include "wx/wx.h"
#include <wx/cmdline.h>

#include <wx/file.h>
#include <wx/filename.h>
#include <wx/stdpaths.h>
#include "utils/CurlManager.h"
#include <wx/sckaddr.h>
#include "utils/UtilFunctions.h"
#include "shared/utils/wxUtilities.h"
#include "render/AutomationReply.h"

#include <log.h>

#ifdef xlDO
static int GetxFadePort(int xfp)
{
    if (xfp == 0)
        return 0;
    return xfp + 49912;
}
#endif

void xlDo_Output(const std::string& script, const std::string& resp, bool verbose, bool isJson)
{
    if (script != "") {
        wxFile f(script, wxFile::write);

        if (f.IsOpened()) {
            if (isJson) {
                try { 
                nlohmann::json val = nlohmann::json::parse(resp);

                    for (const auto& [key, value] : val.items()) {
#ifdef __WXMSW__
                        const std::string c = XlDoScriptLine(key, value, true);
#else
                        const std::string c = XlDoScriptLine(key, value, false);
#endif
                        if (c.empty()) {
                            continue;
                        }
                        f.Write(c);
                        if (verbose) {
                            spdlog::info("{}", c);
                        }
                    }
                } catch (std::exception&) { 
                    spdlog::error("Failed to parse response {}.", resp);
                    //fprintf(stderr, "\u001b[31;1mFailed to parse response %s.\u001b[0m\n", (const char*)resp.c_str());
                }
            } else {
                f.Write(resp);
            }
        } else {
            spdlog::error("Failed to write to script file {}.", script);
            //fprintf(stderr, "\u001b[31;1mFailed to write to script file %s.\u001b[0m\n", (const char*)script.c_str());
        }
    }

    wxPrintf("%s\n", resp.c_str());
}

// Prints a failure xlDo found itself as the same JSON line an xLights error
// reply gets, so a caller always has something to read.
static int xlDo_Fail(const std::string& script, const std::string& msg, bool verbose)
{
    spdlog::error("{}", msg);
    xlDo_Output(script, XlDoErrorJson(msg), verbose, true);
    return 1;
}

// True when xLights answers on the port or at least takes the connection. An
// xLights that is busy takes it and answers late; it must not be taken for one
// that isn't running, or a second copy gets started.
static bool xLightsIsListening(const std::string& url)
{
    CurlManager::SyncRequestOptions options;
    options.timeoutSeconds = 5;
    options.disableSSLVerification = true;
    bool connected = false;
    options.connected = &connected;
    return CurlManager::INSTANCE.doRequest(url, options) != "" || connected;
}

// cmd is UTF-8.
int Automation(bool verbose, const std::string& ip, int ab, const std::string& templateFile, const std::string& cmd, const std::vector<wxString>& parameters, const std::string& script)
{
    wxString command = wxString::FromUTF8(cmd);

    if (templateFile != "") {
        if (!wxFile::Exists(templateFile)) {
            return xlDo_Fail(script, "Template file " + templateFile + " not found.", verbose);
        }

        wxFile f;
        if (f.Open(templateFile)) {
            f.ReadAll(&command);
            if (verbose) {
                spdlog::info("Command read from template file: {}.", command.ToStdString());
                //fprintf(stderr, "\u001b[36;1mCommand read from template file: %s.\u001b[0m\n", (const char*)command.c_str());
            }
        } else {
            return xlDo_Fail(script, "Unable to open template file " + templateFile + ".", verbose);
        }
    } else if (command == "") {
        // All of it: a piped JSON command may span several lines.
        std::string in;
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), stdin)) > 0) {
            in.append(buf, n);
        }
        if (in.rfind("\xEF\xBB\xBF", 0) == 0) {
            in.erase(0, 3);
        }
        command = wxString::FromUTF8(in);
        if (command.empty() && !in.empty()) {
            command = wxString(in);
        }
        if (verbose) {
            spdlog::info("Command read from stdin: {}.", command.ToStdString());
            //fprintf(stderr, "\u001b[36;1mCommand read from stdin: %s.\u001b[0m\n", (const char*)command.c_str());
        }
    }

    // A trailing newline from stdin or leading space in a template would
    // otherwise turn a JSON command into a URL.
    command.Trim(true).Trim(false);
    if (command == "") {
        return xlDo_Fail(script, "No command found to execute.", verbose);
    }

    // In a JSON command the parameters land inside JSON strings, so escape them:
    // a Windows path such as C:\show\new.xsq would otherwise make the request
    // invalid (\s) or quietly change it (\n becomes a newline).
    const bool jsonCommand = command.Strip(wxString::both).StartsWith("{");
    for (uint8_t i = 0; i < 9; i++) {
        if (i >= parameters.size()) {
            break;
        }
        wxString value = parameters[i];
        if (jsonCommand) {
            std::string quoted = nlohmann::json(value.utf8_string()).dump();
            value = wxString::FromUTF8(quoted.substr(1, quoted.size() - 2));
        }
        command.Replace(wxString::Format("%%P%d", i + 1), value, true);
    }

    if (verbose) {
        spdlog::info("Command after parameter replacement: {}.", command.ToStdString());
        //fprintf(stderr, "\u001b[32;1mCommand after parameter replacement: %s.\u001b[0m\n", (const char*)command.c_str());
    }

    {
        try {
            nlohmann::json val = nlohmann::json::parse(command.utf8_string());

            if (val["cmd"].get<std::string>() == "startxLights") {
                std::string params = " -a";
                if (ab == 1)
                    params = " -b";

                std::string url = "http://" + ip + ":" + std::to_string(::GetxFadePort(ab + 1)) + "/getVersion";
                const nlohmann::json ifNotRunning = val.contains("ifNotRunning") ? val["ifNotRunning"] : nlohmann::json();
                if ((ifNotRunning.is_boolean() && ifNotRunning.get<bool>()) || (ifNotRunning.is_string() && ifNotRunning.get<std::string>() == "true")) {
                    if (xLightsIsListening(url)) {
                        xlDo_Output(script, "{\"res\":200,\"msg\":\"xLights was already running.\"}", verbose, true);
                        return 0;
                    }
                }

#ifdef LINUX
                wxFileName f(wxStandardPaths::Get().GetExecutablePath());
                wxString appPath(f.GetPath());
                wxString cmdline(appPath + wxT("/xLights") + params + " &");

                if (system((const char*)cmdline.c_str()) < 0) {
                    return xlDo_Fail(script, "Unable to start xLights.", verbose);
                }
#elif defined(__WXOSX__)
                std::string p = ToUTF8(wxStandardPaths::Get().GetExecutablePath());
                int idx = p.find_last_of('/');
                p = p.substr(0, idx);
                idx = p.find_last_of('/');
                p = p.substr(0, idx);
                idx = p.find_last_of('/');
                p = p.substr(0, idx);
                wxString s = "open -a " + p + " --args " + params;
                if (system(s.c_str()) < 0) {
                    return xlDo_Fail(script, "Unable to start xLights.", verbose);
                }
#else
                long pid = wxExecute("xLights.exe" + params);
                if (pid == 0) {
                    return xlDo_Fail(script, "Unable to start xLights.", verbose);
                }
#endif

                // dont wait more than a minute
                std::string resp = CurlManager::HTTPSGet(url, "", "", 5);
                for (int loop = 0; resp == "" && loop < 60; loop++) {
                    wxSleep(1);
                    resp = CurlManager::HTTPSGet(url, "", "", 5);
                }

                if (resp == "") {
                    return xlDo_Fail(script, "Timeout waiting for xLights to start.", verbose);
                }

                xlDo_Output(script, "{\"res\":200,\"msg\":\"xLights started.\"}", verbose, true);

                wxSleep(5); // sleep briefly to give xLights a chance to start properly so any subsequent commands work ok

                return 0;
            }
        } catch (const std::exception& /*e*/) {
            // not json, ignore
        }
    }
    
    const std::string where = ip + ":" + std::to_string(::GetxFadePort(ab + 1));
    std::string url = "http://" + where + "/";
    std::string mime = "text/plain";
    bool isJsonResp = false;
    if (command[0] == '{') {
        url += "xlDoAutomation";
        mime = "application/json";
        isJsonResp = true;
    } else {
        url += ToUTF8(command);
        command = "";
    }
    //30 minute timeout?  Some of the automations like batchRender may take a LONG time
    int responseCode = 0;
    std::string error;
    std::string resp = command.empty() ? CurlManager::HTTPSGet(url, "", "", 30 * 60, {}, &responseCode, false, &error)
        : CurlManager::HTTPSPost(url, command.utf8_string(), "", "", mime, 30*60, {}, &responseCode, &error);

    XlDoReply reply = XlDoReplyFor(resp, responseCode, isJsonResp, error, where);
    if (reply.exitCode != 0) {
        spdlog::error("xLights request failed: {}", reply.text);
    }
    xlDo_Output(script, reply.text, verbose, reply.isJson);
    return reply.exitCode;
}

static const wxCmdLineEntryDesc cmdLineDesc[] =
{
    { wxCMD_LINE_SWITCH, "h", "help", "show this help message",
        wxCMD_LINE_VAL_NONE, wxCMD_LINE_OPTION_HELP },
    { wxCMD_LINE_SWITCH, "v", "verbose", "Verbose messages to stderr.",
      wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL },
    { wxCMD_LINE_SWITCH, "A", "xLightsA", "Connect to xLights listening on the A port.",
      wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL },
    { wxCMD_LINE_SWITCH, "B", "xLightsB", "Connect to xLights listening on the B port.",
      wxCMD_LINE_VAL_NONE, wxCMD_LINE_PARAM_OPTIONAL },

    { wxCMD_LINE_OPTION, "i", "IPAddress", "IP address of the machine running xLights.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },

    { wxCMD_LINE_OPTION, "t", "TemplateFile", "File containing the template for the request.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },

    { wxCMD_LINE_OPTION, "c", "Command", "The command to send.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },

    { wxCMD_LINE_OPTION, "s", "script", "Output a script file to access values.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },

    { wxCMD_LINE_OPTION, "p1", "Parameter1", "First template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },
    { wxCMD_LINE_OPTION, "p2", "Parameter2", "Second template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },
    { wxCMD_LINE_OPTION, "p3", "Parameter3", "Third template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },
    { wxCMD_LINE_OPTION, "p4", "Parameter4", "Fourth template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },
    { wxCMD_LINE_OPTION, "p5", "Parameter5", "Fifth template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },
    { wxCMD_LINE_OPTION, "p6", "Parameter6", "Sixth template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },
    { wxCMD_LINE_OPTION, "p7", "Parameter7", "Seventh template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },
    { wxCMD_LINE_OPTION, "p8", "Parameter8", "Eighth template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },
    { wxCMD_LINE_OPTION, "p9", "Parameter9", "Ninth template substitution parameter.",
      wxCMD_LINE_VAL_STRING, wxCMD_LINE_PARAM_OPTIONAL | wxCMD_LINE_NEEDS_SEPARATOR },

    wxCMD_LINE_DESC_END
};



int DoXLDoCommands(int argc, char **argv) {
    bool verbose = false;
    wxString ip = "127.0.0.1";
    int ab = 0; // A
    wxString templateFile;
    wxString command;
    std::vector<wxString> parameters;
    parameters.resize(9);
    wxString script;
    
    wxMessageOutput::Set(new wxMessageOutputStderr);
    wxCmdLineParser parser(cmdLineDesc, argc, argv);
    switch ( parser.Parse() )
    {
        case -1:
            // help was given, terminating
            return 0;

        case 0:
            // everything is ok; proceed
            if (parser.Found("v")) {
                verbose = true;
            }
            if (parser.Found("s", &script)) {
                if (verbose) {
                    spdlog::info("Creating script: {}.", script.ToStdString());
                    //fprintf(stderr, "\u001b[36;1mCreating script: %s.\u001b[0m\n", (const char*)script.c_str());
                }
            }

            if (parser.Found("A") && parser.Found("B")) {
                return xlDo_Fail(script.ToStdString(), "Cannot specify both -A and -B.", verbose);
            }

            if (parser.Found("A")) {
                ab = 0;
                if (verbose) {
                    spdlog::info("Connecting to xLights A.");
                    //fprintf(stderr, "\u001b[36;1mConnecting to xLights A.\u001b[0m\n");
                }
            }
            else if (parser.Found("B")) {
                ab = 1;
                if (verbose) {
                    spdlog::info("Connecting to xLights B.");
                    //fprintf(stderr, "\u001b[36;1mConnecting to xLights B.\u001b[0m\n");
                }
            }

            if (parser.Found("i", &ip)) {
                if (verbose) {
                    spdlog::info("Connecting to xLights on ip: {}.", UrlForLog(ip.ToStdString()));
                    //fprintf(stderr, "\u001b[36;1mConnecting to xLights on ip: %s.\u001b[0m\n", (const char*)ip.c_str());
                }
            }

            if (parser.Found("t") && parser.Found("c")) {
                return xlDo_Fail(script.ToStdString(), "Cannot specify both -t and -c.", verbose);
            }

            if (parser.Found("t", &templateFile)) {
                if (verbose) {
                    spdlog::info("Template file: {}.", templateFile.ToStdString());
                    //fprintf(stderr, "\u001b[36;1mTemplate file: %s.\u001b[0m\n", (const char*)templateFile.c_str());
                }
            }
            else if (parser.Found("c", &command)) {
                if (verbose) {
                    spdlog::info("Command: {}.", command.ToStdString());
                    //fprintf(stderr, "\u001b[36;1mCommand: %s.\u001b[0m\n", (const char*)command.c_str());
                }
            } else {
                if (verbose) {
                    spdlog::info("Reading command from stdin.");
                    //fprintf(stderr, "\u001b[36;1mReading command from stdin.\u001b[0m\n");
                }
            }

            for (uint8_t i = 0; i < 9; i++) {
                if (parser.Found(wxString::Format("p%d", i + 1), &parameters[i])) {
                    if (verbose) {
                        spdlog::info("Parameter {}: {}.", i + 1, parameters[i].ToStdString());
                        //fprintf(stderr, "\u001b[36;1mParameter %d: %s.\u001b[0m\n", i + 1, (const char*)parameters[i].c_str());
                    }
                }
            }

            break;

        default:
            // wx has already printed what was wrong to stderr.
            return xlDo_Fail("", "Invalid xlDo arguments; run xlDo -h for the options.", verbose);
    }

    return Automation(verbose, ip.ToStdString(), ab, templateFile.ToStdString(), command.utf8_string(), parameters, script.ToStdString());
}
