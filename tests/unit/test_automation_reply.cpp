/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <catch2/catch_test_macros.hpp>

#include "render/AutomationReply.h"

using nlohmann::json;

namespace {
json Parsed(const std::string& text) {
    json j;
    REQUIRE_NOTHROW(j = json::parse(text));
    REQUIRE(j.is_object());
    return j;
}
}

TEST_CASE("Automation text replies escape paths and quotes", "[automation_reply]") {
    const std::string msg = "Sequence not found 'C:\\show\\new \"test\".xsq'";
    json j = Parsed(BuildAutomationResponseJson(503, "msg", msg, false));
    CHECK(j["res"] == 503);
    CHECK(j["msg"] == msg);

    json unknown = Parsed(BuildAutomationResponseJson(504, "msg", "Unknown command: 'a\"b'.", false));
    CHECK(unknown["msg"] == "Unknown command: 'a\"b'.");
}

TEST_CASE("Automation text replies survive invalid UTF-8", "[automation_reply]") {
    std::string text;
    REQUIRE_NOTHROW(text = BuildAutomationResponseJson(503, "msg", std::string("bad \xff byte"), false));
    Parsed(text);
}

TEST_CASE("Automation JSON replies get the result code", "[automation_reply]") {
    json j = Parsed(BuildAutomationResponseJson(200, "", "{\"worked\":true}", true));
    CHECK(j["res"] == 200);
    CHECK(j["worked"] == true);

    CHECK(Parsed(BuildAutomationResponseJson(200, "", "{}", true)) == json{ { "res", 200 } });
    CHECK(Parsed(BuildAutomationResponseJson(200, "", "{ }", true)) == json{ { "res", 200 } });

    json keyed = Parsed(BuildAutomationResponseJson(200, "models", "[\"A\",\"B\"]", true));
    CHECK(keyed["models"].size() == 2);
}

TEST_CASE("xlDo reports that xLights did not answer", "[automation_reply]") {
    auto r = XlDoReplyFor("", 0, true, "Couldn't connect to server", "127.0.0.1:49913");
    CHECK(r.exitCode == 1);
    CHECK(r.isJson);
    json j = Parsed(r.text);
    CHECK(j["res"] == -1);
    const std::string msg = j["msg"].get<std::string>();
    CHECK(msg.find("127.0.0.1:49913") != std::string::npos);
    CHECK(msg.find("Couldn't connect to server") != std::string::npos);

    auto timedOut = XlDoReplyFor("", 0, false, "Timeout was reached", "10.0.0.2:49914");
    CHECK(timedOut.exitCode == 1);
    CHECK(Parsed(timedOut.text)["msg"].get<std::string>().find("Timeout was reached") != std::string::npos);
}

TEST_CASE("xlDo prints an xLights error reply as it came", "[automation_reply]") {
    const std::string body = "{\"res\":409,\"msg\":\"The sequence has unsaved changes.\"}";
    auto r = XlDoReplyFor(body, 409, true, "", "127.0.0.1:49913");
    CHECK(r.exitCode == 2);
    CHECK(r.isJson);
    CHECK(r.text == body);

    // The result code in the reply wins over the HTTP status.
    auto ok = XlDoReplyFor("{\"res\":200,\"msg\":\"Saved.\"}", 503, true, "", "x");
    CHECK(ok.exitCode == 0);
    CHECK(ok.text == "{\"res\":200,\"msg\":\"Saved.\"}");
    CHECK(XlDoReplyFor("{\"res\":503,\"msg\":\"No.\"}", 200, true, "", "x").exitCode == 2);
}

TEST_CASE("xlDo adds the HTTP status to a reply without a result code", "[automation_reply]") {
    auto r = XlDoReplyFor("{\"msg\":\"Consent refused.\"}", 403, true, "", "x");
    CHECK(r.exitCode == 2);
    CHECK(r.text == "{\"res\":403,\"msg\":\"Consent refused.\"}");

    auto ok = XlDoReplyFor("{}", 200, true, "", "x");
    CHECK(ok.exitCode == 0);
    CHECK(Parsed(ok.text) == json{ { "res", 200 } });
}

TEST_CASE("xlDo explains a reply that is not JSON", "[automation_reply]") {
    const std::string page = "<html><title>404 - Not Found</title></html>";
    auto r = XlDoReplyFor(page, 404, true, "", "x");
    CHECK(r.exitCode == 2);
    json j = Parsed(r.text);
    CHECK(j["res"] == 404);
    CHECK(j["reply"] == page);
    CHECK_FALSE(j["msg"].get<std::string>().empty());

    auto garbled = XlDoReplyFor("not json", 200, true, "", "x");
    CHECK(garbled.exitCode == 1);
    CHECK(Parsed(garbled.text)["res"] == -1);

    auto array = XlDoReplyFor("[1,2]", 200, true, "", "x");
    CHECK(array.exitCode == 1);

    auto badCode = XlDoReplyFor("{\"res\":\"ok\"}", 200, true, "", "x");
    CHECK(badCode.exitCode == 1);
    CHECK(Parsed(badCode.text)["res"] == -1);

    auto big = XlDoReplyFor(std::string(5000, 'x'), 500, true, "", "x");
    CHECK(Parsed(big.text)["reply"].get<std::string>().size() < 1100);
}

TEST_CASE("xlDo URL-style commands", "[automation_reply]") {
    auto ok = XlDoReplyFor("2026.22", 200, false, "", "x");
    CHECK(ok.exitCode == 0);
    CHECK_FALSE(ok.isJson);
    CHECK(ok.text == "2026.22");

    // Answered in plain text: the text is the message.
    auto failed = XlDoReplyFor("Sequence not found 'C:\\show\\a.xsq'\n", 503, false, "", "x");
    CHECK(failed.exitCode == 2);
    CHECK(failed.isJson);
    json j = Parsed(failed.text);
    CHECK(j["res"] == 503);
    CHECK(j["msg"] == "Sequence not found 'C:\\show\\a.xsq'");

    // An HTML error page is not a message.
    json page = Parsed(XlDoReplyFor("<html>404</html>", 404, false, "", "x").text);
    CHECK(page["res"] == 404);
    CHECK(page["reply"] == "<html>404</html>");

    auto jsonFailed = XlDoReplyFor("{\"msg\":\"No sequence open.\"}", 503, false, "", "x");
    CHECK(jsonFailed.exitCode == 2);
    CHECK(jsonFailed.text == "{\"res\":503,\"msg\":\"No sequence open.\"}");
}

TEST_CASE("xlDo's own errors are JSON", "[automation_reply]") {
    json j = Parsed(XlDoErrorJson("Template file C:\\x\\t.json not found."));
    CHECK(j["res"] == -1);
    CHECK(j["msg"] == "Template file C:\\x\\t.json not found.");
}

TEST_CASE("xlDo reports a transfer that failed after the status line", "[automation_reply]") {
    // curl reports the status code even when the body never finished arriving.
    auto r = XlDoReplyFor("", 200, false, "Timeout was reached", "127.0.0.1:49913");
    CHECK(r.exitCode == 1);
    CHECK(r.isJson);
    json j = Parsed(r.text);
    CHECK(j["res"] == -1);
    CHECK(j["msg"].get<std::string>().find("Timeout was reached") != std::string::npos);
    // Only a request that got no answer at all suggests xLights isn't running.
    CHECK(j["msg"].get<std::string>().find("Is xLights running") == std::string::npos);
}

TEST_CASE("xlDo accepts a result code written as a float", "[automation_reply]") {
    CHECK(XlDoReplyFor("{\"res\":200.0}", 200, true, "", "x").exitCode == 0);
    CHECK(XlDoReplyFor("{\"res\":503.0,\"msg\":\"No.\"}", 503, true, "", "x").exitCode == 2);
}

TEST_CASE("xlDo reports no reply even without curl's reason", "[automation_reply]") {
    auto r = XlDoReplyFor("", 0, true, "", "127.0.0.1:49913");
    CHECK(r.exitCode == 1);
    json j = Parsed(r.text);
    CHECK(j["res"] == -1);
    CHECK(j["msg"].get<std::string>().find("Is xLights running") != std::string::npos);
}

TEST_CASE("Automation text replies escape control characters", "[automation_reply]") {
    const std::string msg = std::string("tab\there, bell\a, line\nbreak");
    json j = Parsed(BuildAutomationResponseJson(503, "msg", msg, false));
    CHECK(j["msg"] == msg);
    json member = Parsed(AutomationTextMemberJson("folder", "C:\\show\\\"fseq\""));
    CHECK(member["folder"] == "C:\\show\\\"fseq\"");
}

TEST_CASE("xlDo script lines for cmd", "[automation_reply]") {
    CHECK(XlDoScriptLine("res", json(503), true) == "@set \"res=503\"\n");
    CHECK(XlDoScriptLine("msg", json("Sequence not found 'C:\\R&B.xsq'"), true) == "@set \"msg=Sequence not found 'C:\\R&B.xsq'\"\n");
    CHECK(XlDoScriptLine("msg", json("100% <done> | ok"), true) == "@set \"msg=100%% <done> | ok\"\n");
    CHECK(XlDoScriptLine("msg", json("say \"hi\" & exit"), true) == "@set \"msg=say 'hi' & exit\"\n");
    CHECK(XlDoScriptLine("msg", json("two\r\nlines"), true) == "@set \"msg=two  lines\"\n");
}

TEST_CASE("xlDo script lines for sh", "[automation_reply]") {
    CHECK(XlDoScriptLine("res", json(-1), false) == "export res='-1'\n");
    CHECK(XlDoScriptLine("msg", json("it's $(rm -rf ~) `x`"), false) == "export msg='it'\\''s $(rm -rf ~) `x`'\n");
}

TEST_CASE("xlDo script lines skip what a shell can't set", "[automation_reply]") {
    CHECK(XlDoScriptLine("worked", json(true), true).empty());
    CHECK(XlDoScriptLine("list", json::array({ 1, 2 }), false).empty());
    CHECK(XlDoScriptLine("bad name", json("x"), true).empty());
    CHECK(XlDoScriptLine("a=b", json("x"), true).empty());
    CHECK(XlDoScriptLine("1st", json("x"), false).empty());
    CHECK(XlDoScriptLine("", json("x"), false).empty());
}
