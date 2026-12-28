#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

// The scripts in resources/scripts, run with the prompts and commands xLights
// gives them (LuaRunner) stood in for by Lua functions.

namespace {

struct Script {
    lua_State* L = luaL_newstate();
    std::string error;

    Script(const std::string& name, const std::string& standIns) {
        luaL_openlibs(L);
        const auto file = std::filesystem::path(__FILE__).parent_path() / "../../../resources/scripts" / name;
        if (luaL_dostring(L, standIns.c_str()) || luaL_dofile(L, file.string().c_str())) {
            error = lua_tostring(L, -1);
        }
    }
    ~Script() { lua_close(L); }

    // The value of a Lua expression, as text.
    std::string Eval(const std::string& expression) {
        REQUIRE_FALSE(luaL_dostring(L, ("return tostring(" + expression + ")").c_str()));
        return lua_tostring(L, -1);
    }
};

} // namespace

TEST_CASE("BatchCheckSequence goes on after a sequence that can't be checked", "[scripts]") {
    Script s("BatchCheckSequence.lua", R"(
        logged, opened = '', {}
        function PromptSequences() return { 'a.xsq', 'b.xsq', 'c.xsq' } end
        function Log(m) logged = logged .. tostring(m) .. '\n' end
        function RunCommand(cmd, p)
            if p.seq == 'b.xsq' then return { res = 409, msg = 'has unsaved changes' } end
            return { res = 200, msg = 'Sequence checked.', output = p.seq .. '.html' }
        end
        os.execute = function(c) opened[#opened + 1] = c end
    )");
    CHECK(s.error == "");
    CHECK(s.Eval("#opened") == "2");
    CHECK(s.Eval("opened[2]").find("c.xsq.html") != std::string::npos);
    CHECK(s.Eval("logged").find("has unsaved changes") != std::string::npos);
}

TEST_CASE("BatchImportSequences imports a sequence whose audio isn't there", "[scripts]") {
    Script s("BatchImportSequences.lua", R"(
        open, imported, logged = false, 0, ''
        function Log(m) logged = logged .. tostring(m) .. '\n' end
        function ShowMessage() end
        function PromptDirectory() return '/show' end
        function PromptSelection(choices) return choices[1] end
        function PromptMultiSelection(names) return names end
        commands = {
            listSequences = function() return { res = 200, sequences = { { name = 'a', type = 'xsq', path = '/a.xsq' } } } end,
            getSequenceInfo = function() return { res = 200, name = 'a', duration = 30000, frameRate = 20, mediaFile = '/gone.mp3' } end,
            newSequence = function(p)
                open = p.mediaFile == nil and p.durationSecs == '30'
                return { res = open and 200 or 503, msg = '' }
            end,
            importXLightsSequence = function()
                if open then imported = imported + 1 end
                return { res = open and 200 or 503, msg = '' }
            end,
        }
        function RunCommand(cmd, p)
            return commands[cmd] and commands[cmd](p) or { res = 200, msg = '' }
        end
    )");
    CHECK(s.error == "");
    CHECK(s.Eval("imported") == "1");
    CHECK(s.Eval("logged").find("/gone.mp3") != std::string::npos);
}

TEST_CASE("BatchImportSequences skips a sequence it can't make", "[scripts]") {
    Script s("BatchImportSequences.lua", R"(
        ran, message = '', ''
        function Log() end
        function ShowMessage(m) message = m end
        function PromptDirectory() return '/show' end
        function PromptSelection(choices) return choices[1] end
        function PromptMultiSelection(names) return names end
        commands = {
            listSequences = function() return { res = 200, sequences = { { name = 'a', type = 'xsq', path = '/a.xsq' }, { name = 'b', type = 'xsq', path = '/b.xsq' } } } end,
            getSequenceInfo = function(p) return { res = 200, name = p.filename, duration = 30000, frameRate = 20, mediaFile = '/a.mp3' } end,
            newSequence = function()
                made = (made or 0) + 1
                return { res = made <= 2 and 503 or 200, msg = '' }
            end,
        }
        function RunCommand(cmd, p)
            ran = ran .. cmd .. ' '
            return commands[cmd] and commands[cmd](p) or { res = 200, msg = '' }
        end
    )");
    CHECK(s.error == "");
    // Both tries for the first one are refused; importing would go into whatever is open.
    CHECK(s.Eval("ran") == "listSequences "
                           "getSequenceInfo changeShowFolder newSequence newSequence "
                           "getSequenceInfo changeShowFolder newSequence importXLightsSequence saveSequence closeSequence ");
    CHECK(s.Eval("message").find("1 succeeded, 1 failed") != std::string::npos);
}

TEST_CASE("BatchImportSequences skips a sequence when the show folder can't be changed", "[scripts]") {
    Script s("BatchImportSequences.lua", R"(
        ran, message, logged = '', '', ''
        function Log(m) logged = logged .. tostring(m) .. '\n' end
        function ShowMessage(m) message = m end
        function PromptDirectory() return '/show' end
        function PromptSelection(choices) return choices[1] end
        function PromptMultiSelection(names) return names end
        commands = {
            listSequences = function() return { res = 200, sequences = { { name = 'a', type = 'xsq', path = '/a.xsq' }, { name = 'b', type = 'xsq', path = '/b.xsq' } } } end,
            getSequenceInfo = function(p) return { res = 200, name = p.filename, duration = 30000, frameRate = 20, mediaFile = '/a.mp3' } end,
            changeShowFolder = function()
                changes = (changes or 0) + 1
                return changes == 1 and { res = 503, msg = 'A dialog is open' } or { res = 200, msg = '' }
            end,
        }
        function RunCommand(cmd, p)
            ran = ran .. cmd .. ' '
            return commands[cmd] and commands[cmd](p) or { res = 200, msg = '' }
        end
    )");
    CHECK(s.error == "");
    // The first one would be made with the models of the show that is still open.
    CHECK(s.Eval("ran") == "listSequences "
                           "getSequenceInfo changeShowFolder "
                           "getSequenceInfo changeShowFolder newSequence importXLightsSequence saveSequence closeSequence ");
    CHECK(s.Eval("message").find("1 succeeded, 1 failed") != std::string::npos);
    CHECK(s.Eval("logged").find("A dialog is open") != std::string::npos);
    CHECK(s.Eval("logged").find("Not imported: /a.xsq") != std::string::npos);
}

TEST_CASE("DeleteAllAliases says why nothing was deleted", "[scripts]") {
    Script s("DeleteAllAliases.lua", R"(
        message = ''
        function Log() end
        function ShowMessage(m) message = m end
        function PromptOption(_, _, yes) return yes end
        function RunCommand() return { res = 503, msg = 'A dialog is open' } end
    )");
    CHECK(s.error == "");
    CHECK(s.Eval("message") == "A dialog is open");
}
