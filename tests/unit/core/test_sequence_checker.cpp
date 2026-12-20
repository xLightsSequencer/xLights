#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>
#include <vector>

#include <pugixml.hpp>

#include "diagnostics/SequenceChecker.h"
#include "models/ModelManager.h"
#include "outputs/OutputManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/SequenceElements.h"
#include "render/SequenceFile.h"
#include "support/TempDir.h"
#include "utils/FileUtils.h"

namespace {

// An effect "extends beyond" the sequence when its end is after the end of
// the last frame the renderer draws.
bool ExtendsBeyond(int effectEndMS, int sequenceDurationMS, int frequency) {
    return effectEndMS > SequenceChecker::GetSequenceEndMS(sequenceDurationMS, frequency);
}

// Stub of the platform media probe: Matroska and GIF video and Ogg audio
// are "incompatible", everything else plays.
struct MediaCompatCallbacks : public SequenceCheckerCallbacks {
    std::set<std::string> probedVideo;
    std::set<std::string> probedAudio;
    bool mediaCompatDisabled = false;

    static bool EndsWith(const std::string& s, const std::string& suffix) {
        return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    bool IsCheckOptionDisabled(const std::string& option) const override {
        return mediaCompatDisabled && option == "MediaCompat";
    }

    std::string CheckVideoCompatibility(const std::string& path) override {
        probedVideo.insert(path);
        if (EndsWith(path, ".mkv") || EndsWith(path, ".gif")) {
            return "File format not supported";
        }
        return "";
    }

    std::string CheckAudioCompatibility(const std::string& path) override {
        probedAudio.insert(path);
        return EndsWith(path, ".ogg") ? "Cannot decode audio" : "";
    }
};

// One Single Line model with an element + effect layer and an open
// sequence; RunFileReferenceChecks only walks effects when it has one.
struct CheckerFixture {
    HeadlessRenderContext ctx;
    SequenceFile seqFile{ "check.xsq" };
    Element* element = nullptr;
    EffectLayer* layer = nullptr;

    CheckerFixture() {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(
            "<model name=\"L\" DisplayAs=\"Single Line\" StartChannel=\"1\" NumStrings=\"1\" "
            "NodesPerString=\"64\" StringType=\"RGB Nodes\"/>"));
        REQUIRE(ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100) != nullptr);
        ctx.AllModels.RecalcStartChannels();
        element = ctx._sequenceElements.AddElement("L", "model", true, false, true, false, false);
        layer = element->AddEffectLayer();
    }

    Effect* AddFileEffect(const std::string& effect, const std::string& key, const std::string& filename) {
        int start = (int)layer->GetEffectCount() * 1000;
        Effect* e = layer->AddEffect(0, effect, "", "", start, start + 1000, 0, false);
        REQUIRE(e != nullptr);
        e->GetSettings()[key] = filename;
        return e;
    }
    Effect* VideoEffect(const std::string& filename) {
        return AddFileEffect("Video", "E_FILEPICKERCTRL_Video_Filename", filename);
    }
    Effect* PicturesEffect(const std::string& filename) {
        return AddFileEffect("Pictures", "E_TEXTCTRL_Pictures_Filename", filename);
    }

    void SetAudio(const std::string& filename) {
        seqFile.SetSequenceType("Media");
        seqFile.SetMediaFile("", filename, false);
    }

    // Runs the file-reference checks with all report sections installed
    // (RunFullCheck callers add REPORT_SECTIONS first; mirror that).
    CheckSequenceReport Run(SequenceCheckerCallbacks* callbacks) {
        CheckSequenceReport report;
        for (const auto& s : CheckSequenceReport::REPORT_SECTIONS) {
            report.AddSection(s);
        }
        SequenceChecker checker(ctx._sequenceElements, ctx.AllModels,
                                *ctx.GetOutputManager(),
                                &seqFile, "", callbacks);
        checker.RunFileReferenceChecks(report);
        return report;
    }

    static std::vector<CheckSequenceReport::ReportIssue> Issues(const CheckSequenceReport& report,
                                                                const std::string& category) {
        std::vector<CheckSequenceReport::ReportIssue> out;
        for (const auto& s : report.GetSections()) {
            if (s.id != "sequence") continue;
            for (const auto& i : s.issues) {
                if (i.category == category) out.push_back(i);
            }
        }
        return out;
    }
};

} // namespace

TEST_CASE("GetSequenceEndMS rounds the duration to the nearest frame boundary", "[diagnostics][checksequence]") {
    // 25 ms frames (40 fps). A media length of 235.299s must be treated as
    // 235.300s, otherwise every effect ending on the final frame is flagged.
    CHECK(SequenceChecker::GetSequenceEndMS(235299, 40) == 235300);
    CHECK(SequenceChecker::GetSequenceEndMS(235300, 40) == 235300);
    CHECK(SequenceChecker::GetSequenceEndMS(230000, 40) == 230000);
    CHECK(SequenceChecker::GetSequenceEndMS(111438, 40) == 111450);
    CHECK(SequenceChecker::GetSequenceEndMS(227493, 40) == 227500);

    // The renderer uses the nearest frame boundary, not a strict ceil:
    // 235.311s is closer to 235.300s than to 235.325s.
    CHECK(SequenceChecker::GetSequenceEndMS(235311, 40) == 235300);

    // 50 ms frames (20 fps).
    CHECK(SequenceChecker::GetSequenceEndMS(227493, 20) == 227500);
    CHECK(SequenceChecker::GetSequenceEndMS(230000, 20) == 230000);
}

TEST_CASE("GetSequenceEndMS keeps the duration when the frequency is unusable", "[diagnostics][checksequence]") {
    CHECK(SequenceChecker::GetSequenceEndMS(235299, 0) == 235299);
    CHECK(SequenceChecker::GetSequenceEndMS(235299, -40) == 235299);
}

TEST_CASE("Effects ending on the last frame are not past the sequence end", "[diagnostics][checksequence]") {
    // The exact cases that produced false positives: duration 235.299s and
    // effects snapped to the 235.300s frame boundary.
    CHECK_FALSE(ExtendsBeyond(235300, 235299, 40));

    // 225.085s rounds to 225.075s at 25 ms, so an effect at 225.100s is one
    // frame past and must still be reported.
    CHECK(ExtendsBeyond(225100, 225085, 40));

    // Genuine overruns of one or more frames stay reported.
    CHECK(ExtendsBeyond(235325, 235299, 40));
    CHECK(ExtendsBeyond(230025, 230000, 40));
    CHECK(ExtendsBeyond(230050, 230000, 40));
    CHECK_FALSE(ExtendsBeyond(230000, 230000, 40));
}

TEST_CASE("File reference checks probe video files for media compatibility", "[diagnostics][checksequence][mediacompat]") {
    TempDir d;
    CheckerFixture f;
    MediaCompatCallbacks cb;

    SECTION("An incompatible file used by two effects is probed and reported once") {
        std::string mkv = d.Write("matrix.mkv", "not really a matroska file");
        f.VideoEffect(mkv);
        f.VideoEffect(mkv);

        CheckSequenceReport report = f.Run(&cb);

        CHECK(cb.probedVideo.size() == 1);
        auto issues = CheckerFixture::Issues(report, "mediacompat");
        REQUIRE(issues.size() == 1);
        CHECK(issues[0].type == CheckSequenceReport::ReportIssue::WARNING);
        CHECK(issues[0].message.find("matrix.mkv") != std::string::npos);
        CHECK(issues[0].message.find("File format not supported") != std::string::npos);
        CHECK(report.GetTotalWarnings() == 1);
    }

    SECTION("A compatible file is probed and produces no warning") {
        f.VideoEffect(d.Write("matrix.mp4", "not really an mp4 file"));

        CheckSequenceReport report = f.Run(&cb);

        CHECK(cb.probedVideo.size() == 1);
        CHECK(CheckerFixture::Issues(report, "mediacompat").empty());
        CHECK(report.GetTotalWarnings() == 0);
    }

    SECTION("Missing files are not probed (the path checks already report them)") {
        f.VideoEffect(d.File("does-not-exist.mkv"));

        CheckSequenceReport report = f.Run(&cb);

        CHECK(cb.probedVideo.empty());
        CHECK(CheckerFixture::Issues(report, "mediacompat").empty());
    }

    SECTION("Files used by other effects are not probed, even GIFs") {
        // The Pictures effect plays GIFs itself; only the Video effect's
        // files go through the platform video decoder.
        f.PicturesEffect(d.Write("snow.gif", "GIF89a"));

        CheckSequenceReport report = f.Run(&cb);

        CHECK(cb.probedVideo.empty());
        CHECK(CheckerFixture::Issues(report, "mediacompat").empty());
    }

    SECTION("A GIF in a Video effect is reported with the Pictures effect advice") {
        f.VideoEffect(d.Write("snow.gif", "GIF89a"));

        CheckSequenceReport report = f.Run(&cb);

        auto issues = CheckerFixture::Issues(report, "mediacompat");
        REQUIRE(issues.size() == 1);
        CHECK(issues[0].message.find("Pictures effect") != std::string::npos);
    }

    SECTION("Disabling the check records the CHECK DISABLED info line and skips the probe") {
        f.VideoEffect(d.Write("matrix.mkv", "not really a matroska file"));
        cb.mediaCompatDisabled = true;

        CheckSequenceReport report = f.Run(&cb);

        CHECK(cb.probedVideo.empty());
        CHECK(CheckerFixture::Issues(report, "mediacompat").empty());
        auto disabled = CheckerFixture::Issues(report, "checkdisabled");
        REQUIRE(disabled.size() == 1);
        CHECK(disabled[0].message.find("Media compatibility - CHECK DISABLED") != std::string::npos);
    }

    SECTION("A sequence with no media records nothing") {
        cb.mediaCompatDisabled = true;

        CheckSequenceReport report = f.Run(&cb);

        CHECK(CheckerFixture::Issues(report, "checkdisabled").empty());
        CHECK(CheckerFixture::Issues(report, "mediacompat").empty());
    }
}

TEST_CASE("File reference checks probe the sequence audio for media compatibility", "[diagnostics][checksequence][mediacompat]") {
    TempDir d;
    CheckerFixture f;
    MediaCompatCallbacks cb;

    SECTION("Incompatible audio is reported") {
        std::string ogg = d.Write("song.ogg", "not really an ogg file");
        f.SetAudio(ogg);

        CheckSequenceReport report = f.Run(&cb);

        CHECK(cb.probedAudio.size() == 1);
        auto issues = CheckerFixture::Issues(report, "mediacompat");
        REQUIRE(issues.size() == 1);
        CHECK(issues[0].message.find("Audio file 'song.ogg'") != std::string::npos);
        CHECK(issues[0].message.find("Cannot decode audio") != std::string::npos);
    }

    SECTION("Compatible audio produces no warning") {
        f.SetAudio(d.Write("song.mp3", "not really an mp3 file"));

        CheckSequenceReport report = f.Run(&cb);

        CHECK(cb.probedAudio.size() == 1);
        CHECK(CheckerFixture::Issues(report, "mediacompat").empty());
    }

    SECTION("Disabling the check reports CHECK DISABLED for an audio-only sequence") {
        f.SetAudio(d.Write("song.ogg", "not really an ogg file"));
        cb.mediaCompatDisabled = true;

        CheckSequenceReport report = f.Run(&cb);

        CHECK(cb.probedAudio.empty());
        CHECK(CheckerFixture::Issues(report, "checkdisabled").size() == 1);
        CHECK(CheckerFixture::Issues(report, "mediacompat").empty());
    }
}
