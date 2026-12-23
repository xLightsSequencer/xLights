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
