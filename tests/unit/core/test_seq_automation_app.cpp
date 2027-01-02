/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// The app-level commands both apps answer (SeqAutomationApp.cpp): show folder,
// open sequence, controllers, save, render and output to the lights.

#include "test_seq_automation_common.h"

#include "outputs/ControllerEthernet.h"
#include "outputs/OutputManager.h"
#include "render/SeqAutomationConsent.h"
#include "support/TempDir.h"

#include <filesystem>

using namespace seqauto_test;

namespace {

AutomationCaller Remote() {
    AutomationCaller c;
    c.kind = AutomationCaller::Kind::Remote;
    c.id = "host:192.168.1.50";
    c.description = "The computer at 192.168.1.50";
    return c;
}

std::string ApprovedSession(AutoFixture& f, SeqAutomationSessions& table) {
    auto asked = f.Run("requestEditSession", { { "client", "Claude" }, { "purpose", "test" } });
    REQUIRE(asked.code == 200);
    const std::string id = asked.body["request"];
    REQUIRE(table.Approve(id, f.host.now));
    return f.Run("getEditSession", { { "request", id } }).body["session"];
}

} // namespace

TEST_CASE("App commands: show folder, open sequence and controllers", "[automation][app]") {
    AutoFixture f;
    auto folder = f.Run("getShowFolder");
    REQUIRE(folder.code == 200);
    CHECK(folder.body["folder"] == f.host.ctx.GetShowDirectory());

    auto seq = f.Run("getOpenSequence");
    REQUIRE(seq.code == 200);
    CHECK(seq.body["seq"] == "Test");
    CHECK(seq.body["fullseq"] == "/show/Test.xsq");
    CHECK(seq.body["len"] == f.host.durationMS);
    CHECK(seq.body["framems"].get<int>() > 0);

    auto controllers = f.Run("getControllers");
    REQUIRE(controllers.code == 200);
    CHECK(controllers.body["controllers"].is_array());

    auto* ctl = new ControllerEthernet(f.host.ctx.GetOutputManager());
    ctl->SetName("Yard");
    f.host.ctx.GetOutputManager()->AddController(ctl);
    auto last = f.Run("getControllers").body["controllers"].back();
    CHECK(last["name"] == "Yard");
    CHECK_FALSE(last.contains("uploadStatus"));
    f.host.uploadStatus = "needsUpload";
    CHECK(f.Run("getControllers").body["controllers"].back()["uploadStatus"] == "needsUpload");

    // These answer with nothing open (getOpenSequence says so).
    f.host.open = false;
    CHECK(f.Run("getShowFolder").code == 200);
    auto none = f.Run("getOpenSequence");
    CHECK(none.code == 503);
    CHECK(none.body["msg"] == "Sequence not open.");
}

TEST_CASE("App commands: saveSequence", "[automation][app]") {
    AutoFixture f;
    REQUIRE(f.Run("saveSequence").code == 200);
    REQUIRE(f.host.sequenceSaves == std::vector<std::string>{ "" });

    // A bare name lands in the show folder.
    REQUIRE(f.Run("saveSequence", { { "seq", "Copy.xsq" } }).code == 200);
    CHECK(f.host.sequenceSaves.back() == (std::filesystem::path(f.host.ctx.GetShowDirectory()) / "Copy.xsq").string());

    CHECK(f.Run("saveSequence").body["msg"] == "Sequence Saved.");
    f.host.saveLeftOut = "The FSEQ file was not updated.";
    CHECK(f.Run("saveSequence").body["msg"] == "Sequence Saved. The FSEQ file was not updated.");

    f.host.saveRefusal = "The file is read-only.";
    auto refused = f.Run("saveSequence");
    CHECK(refused.code == 503);
    CHECK(refused.body["msg"] == "The file is read-only.");
    f.host.saveRefusal.clear();

    f.host.open = false;
    CHECK(f.Run("saveSequence").code == 503);
}

TEST_CASE("App commands: saveSequence without the fseq", "[automation][app]") {
    AutoFixture f;
    auto plain = f.Run("saveSequence");
    CHECK(f.host.savedFseq);
    CHECK_FALSE(plain.body.contains("fseqWritten"));

    auto quick = f.Run("saveSequence", { { "fseq", false } });
    REQUIRE(quick.code == 200);
    CHECK_FALSE(f.host.savedFseq);
    CHECK(quick.body["fseqWritten"] == false);

    CHECK_FALSE(f.Run("saveSequence", { { "fseq", true } }).body.contains("fseqWritten"));
    CHECK(f.host.savedFseq);

    quick = f.Run("saveSequence", { { "seq", "Copy.xsq" }, { "fseq", "false" } }); // REST callers send strings
    CHECK_FALSE(f.host.savedFseq);
    CHECK(quick.body["fseqWritten"] == false);

    for (const char* unset : { "", "null" }) {
        CHECK(f.Run("saveSequence", { { "fseq", unset } }).code == 200);
        CHECK(f.host.savedFseq);
        f.host.savedFseq = false;
    }

    const size_t saves = f.host.sequenceSaves.size();
    CHECK(f.Run("saveSequence", { { "fseq", "sometimes" } }).code == 400);
    CHECK(f.host.sequenceSaves.size() == saves);
}

TEST_CASE("App commands: saving, rendering and the lights need approval from other computers only", "[automation][app]") {
    AutoFixture f;
    SeqAutomationSessions table;
    f.host.sessions = &table;
    f.host.requireConsent = true;

    // A program on this computer: no session, as the desktop's commands never needed one.
    AutomationCaller local;
    local.kind = AutomationCaller::Kind::Local;
    local.id = "local";
    f.host.SetCaller(local);
    CHECK(f.Run("saveSequence").code == 200);
    CHECK(f.Run("renderAll").code == 200);
    CHECK(f.Run("lightsOn").code == 200);

    // Another computer needs an approved session, and may only name a file inside the show folder.
    const std::string token = ApprovedSession(f, table);
    f.host.SetCaller(Remote());
    const size_t saves = f.host.sequenceSaves.size();
    CHECK(f.Run("saveSequence").code == 401);
    CHECK(f.Run("renderAll").code == 401);
    CHECK(f.Run("lightsOff").code == 401);
    CHECK(f.host.sequenceSaves.size() == saves);
    CHECK(f.Run("saveSequence", { { "session", token } }).code == 200);
    CHECK(f.Run("saveSequence", { { "session", token }, { "seq", "/etc/elsewhere.xsq" } }).code == 403);
    CHECK(f.Run("saveSequence", { { "session", token }, { "seq", "../outside.xsq" } }).code == 403);
    CHECK(f.Run("saveSequence", { { "session", token }, { "seq", "Inside.xsq" } }).code == 200);
    CHECK(f.host.sequenceSaves.size() == saves + 2);
}

TEST_CASE("App commands: renderAll and the lights", "[automation][app]") {
    AutoFixture f;
    auto r = f.Run("renderAll", { { "highdef", "true" } }); // REST callers send strings
    REQUIRE(r.code == 200);
    CHECK(f.host.renderHighDef);
    CHECK(r.body["finished"] == true);
    CHECK(r.body["msg"] == "Rendered.");

    CHECK(r.body["incomplete"] == false);

    f.host.lastRenderIncomplete = true;
    auto dark = f.Run("renderAll");
    REQUIRE(dark.code == 200);
    CHECK(dark.body["finished"] == true);
    CHECK(dark.body["incomplete"] == true);
    CHECK(dark.body["msg"] != "Rendered.");
    auto status = f.Run("getRenderStatus");
    CHECK(status.body["incomplete"] == true);
    CHECK(status.body["msg"] != "Everything is rendered.");
    f.host.lastRenderIncomplete = false;
    CHECK(f.Run("getRenderStatus").body["incomplete"] == false);

    f.host.renderFinishes = false; // the iPad renders in the background
    auto bg = f.Run("renderAll");
    CHECK(bg.body["finished"] == false);
    CHECK_FALSE(bg.body.contains("incomplete")); // not known yet
    CHECK(f.host.renders == 3);

    f.host.open = false;
    CHECK(f.Run("renderAll").code == 503);
    CHECK(f.Run("lightsOn").code == 200); // no sequence needed
    CHECK(f.Run("lightsOff").code == 200);
    CHECK(f.host.lights == std::vector<bool>{ true, false });
}

TEST_CASE("newSequence needs audio or a length", "[automation][app]") {
    std::string why;
    // Neither: the app would show its New Sequence wizard and hold the request.
    CHECK_FALSE(CheckNewSequenceArgs("", 0, why));
    CHECK(why.find("durationSecs") != std::string::npos);
    CHECK_FALSE(CheckNewSequenceArgs("", -1000, why));

    why.clear();
    CHECK(CheckNewSequenceArgs("", 30000, why));
    CHECK(why.empty());
}

TEST_CASE("newSequence reports audio that isn't there", "[automation][app]") {
    TempDir show;
    const std::string song = show.Write("newseq_song.mp3", "audio");
    std::string why;

    std::string media = show.File("newseq_sogn.mp3");
    const std::string mistyped = media;
    CHECK_FALSE(ResolveNewSequenceMedia(show.path.string(), media, why));
    CHECK(why.find(mistyped) != std::string::npos);

    // A file that turns up after it was reported missing is found.
    show.Write("newseq_sogn.mp3", "audio");
    CHECK(ResolveNewSequenceMedia(show.path.string(), media, why));
    CHECK(media == mistyped);

    media = song;
    CHECK(ResolveNewSequenceMedia(show.path.string(), media, why));
    CHECK(media == song);

    // A name in the show folder becomes the path the audio is loaded from.
    media = "newseq_song.mp3";
    REQUIRE(ResolveNewSequenceMedia(show.path.string(), media, why));
    CHECK(std::filesystem::equivalent(media, song));

    // A folder exists, but there is no audio to load from it.
    media = show.path.string();
    why.clear();
    CHECK_FALSE(ResolveNewSequenceMedia(show.path.string(), media, why));
    CHECK_FALSE(why.empty());

    media.clear();
    CHECK(ResolveNewSequenceMedia(show.path.string(), media, why));
    CHECK(media.empty());
}
