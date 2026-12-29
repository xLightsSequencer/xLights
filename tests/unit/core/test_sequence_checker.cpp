#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include <pugixml.hpp>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "controllers/ControllerUploadData.h"
#include "diagnostics/SequenceChecker.h"
#include "media/VideoReader.h"
#include "media/VideoReaderImpl.h"
#include "models/ModelManager.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/Output.h"
#include "outputs/OutputManager.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/HeadlessRenderContext.h"
#include "render/SequenceElements.h"
#include "render/SequenceFile.h"
#include "support/TempDir.h"
#include "support/VendorShow.h"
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

TEST_CASE("An issue with an effect on a node names that node", "[diagnostics][checksequence]") {
    CheckerFixture f;
    pugi::xml_document doc;
    REQUIRE(doc.load_string(
        "<model name=\"M\" DisplayAs=\"Matrix\" StartChannel=\"201\" NumStrings=\"1\" NodesPerString=\"6\" "
        "StrandsPerString=\"2\" StringType=\"RGB Nodes\" StrandNames=\"Top\"/>"));
    REQUIRE(f.ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100) != nullptr);
    f.ctx.AllModels.RecalcStartChannels();
    auto* m = dynamic_cast<ModelElement*>(f.ctx._sequenceElements.AddElement("M", "model", true, false, true, false, false));
    REQUIRE(m != nullptr);
    REQUIRE(m->GetStrandCount() == 2);
    f.seqFile.SetSequenceDurationMS(1000);
    for (int s = 0; s < 2; ++s) {
        NodeLayer* node = m->GetStrand(s)->GetNodeLayer(2);
        REQUIRE(node != nullptr);
        REQUIRE(node->AddEffect(0, "On", "", "", 2000, 3000, 0, false) != nullptr);
        REQUIRE(node->AddEffect(0, "On", "", "", 4000, 5000, 0, false) != nullptr);
    }

    CheckSequenceReport report;
    for (const auto& s : CheckSequenceReport::REPORT_SECTIONS) {
        report.AddSection(s);
    }
    SequenceChecker checker(f.ctx._sequenceElements, f.ctx.AllModels, *f.ctx.GetOutputManager(), &f.seqFile, "", nullptr);
    checker.RunSequenceChecks(report);

    std::vector<std::string> named;
    for (const auto& i : CheckerFixture::Issues(report, "timing")) {
        if (i.modelName != "M") continue;
        CHECK(i.layerIndex == -1);
        const size_t from = i.message.find("Model: '") + 8;
        named.push_back(i.message.substr(from, i.message.find('\'', from) - from));
    }
    CHECK(named == std::vector<std::string>{ "M/Top/Node 3", "M/Top/Node 3", "M/Strand 2/Node 3", "M/Strand 2/Node 3" });
}

// Check Sequence is where these are reported: a window that edits the model need not repeat them.
TEST_CASE("Model checks list the missing and the duplicate nodes of a custom model", "[diagnostics][checksequence][model_editors]") {
    CheckerFixture f;
    pugi::xml_document doc;
    REQUIRE(doc.load_string("<model name=\"Custom A\" DisplayAs=\"Custom\" StartChannel=\"1000\" CustomWidth=\"14\" CustomHeight=\"1\" "
                            "CustomModel=\"1,2,3,4,5,6,7,8,9,10,11,12,14,5\"/>"));
    REQUIRE(f.ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100) != nullptr);
    f.ctx.AllModels.RecalcStartChannels();

    CheckSequenceReport report;
    for (const auto& s : CheckSequenceReport::REPORT_SECTIONS) {
        report.AddSection(s);
    }
    SequenceChecker checker(f.ctx._sequenceElements, f.ctx.AllModels, *f.ctx.GetOutputManager(), &f.seqFile, "", nullptr);
    checker.RunModelChecks(report);

    std::string settings;
    for (const auto& s : report.GetSections()) {
        for (const auto& i : s.issues) {
            if (s.id == "models" && i.category == "settings" && i.modelName == "Custom A") {
                settings += i.message + "\n";
            }
        }
    }
    INFO(settings);
    CHECK(settings.find("missing node 13.") != std::string::npos);
    CHECK(settings.find("5th node has 2 instances") != std::string::npos);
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

namespace {

CheckSequenceReport EmptyReport() {
    CheckSequenceReport report;
    for (const auto& s : CheckSequenceReport::REPORT_SECTIONS) {
        report.AddSection(s);
    }
    return report;
}

// Every message of a section, or those of one category, in the order they were reported.
std::vector<std::string> Messages(const CheckSequenceReport& report, const std::string& section, const std::string& category = "") {
    std::vector<std::string> out;
    for (const auto& s : report.GetSections()) {
        if (s.id != section) continue;
        for (const auto& i : s.issues) {
            if (category.empty() || i.category == category) out.push_back(i.message);
        }
    }
    return out;
}

struct FixFileGuard {
    explicit FixFileGuard(const std::string& dir) { FileUtils::SetFixFileShowDir(dir); }
    ~FixFileGuard() { FileUtils::SetFixFileShowDir(""); }
};

// A layout of single lines, 10 RGB nodes (30 channels) each unless told otherwise.
struct LayoutFixture {
    HeadlessRenderContext ctx;

    void Add(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        REQUIRE(ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100) != nullptr);
    }
    void Line(const std::string& name, const std::string& start, const std::string& attributes = "", const std::string& children = "", int nodes = 10) {
        Add("<model name=\"" + name + "\" DisplayAs=\"Single Line\" StartChannel=\"" + start + "\" NodesPerString=\"" + std::to_string(nodes) +
            "\" StringType=\"RGB Nodes\" " + (attributes.empty() ? "NumStrings=\"1\"" : attributes) + ">" + children + "</model>");
    }
    void Group(const std::string& name, const std::string& models) {
        Add("<modelGroup name=\"" + name + "\" models=\"" + models + "\" layout=\"minimalGrid\" GridSize=\"400\"/>");
    }
    // Two universes of 510 channels each.
    void Controller(const std::string& name, const std::string& ip, int universe) {
        OutputManager& om = *ctx.GetOutputManager();
        auto* c = new ControllerEthernet(&om);
        c->SetName(name);
        c->SetFullxLightsControl(false);
        c->SetAutoLayout(false);
        c->SetProtocol(OUTPUT_E131);
        c->SetIP(ip);
        c->AddOutput();
        for (auto* o : c->GetOutputs()) {
            o->SetUniverse(universe++);
            o->SetChannels(510);
        }
        om.AddController(c);
        om.SomethingChanged();
    }
    CheckSequenceReport Check() {
        CheckSequenceReport report = EmptyReport();
        SequenceChecker(ctx._sequenceElements, ctx.AllModels, *ctx.GetOutputManager(), nullptr, "").RunFullCheck(report);
        return report;
    }
};

std::string Overlap(const std::string& model, const std::string& other) {
    return "    WARN: Probable model overlap " + model + " and " + other + ".";
}

std::string SharedNode(const std::string& group, const std::string& model, const std::string& other, int channel) {
    return "    WARN: Model group '" + group + "' contains model '" + model + "' and model '" + other +
           "' which contain at least one overlapping node (ch " + std::to_string(channel) + "). This may not render as expected.";
}

} // namespace

TEST_CASE("A layout with many problems gives the same list in the same order", "[diagnostics][checksequence]") {
    LayoutFixture f;
    f.Controller("First", "192.168.1.50", 1);  // universes 1 and 2, channels 1-1020
    f.Controller("Second", "192.168.1.51", 2); // universes 2 and 3, channels 1021-2040
    const std::string left = R"(<subModel name="Left" layout="horizontal" type="ranges" bufferstyle="Default" line0="1-5"/>)";
    // Start channels in every form there is
    f.Line("Arch", "1", "", left);         // 1-30
    f.Line("Bush", "#1:16", "", left);     // 16-45
    f.Line("Cane", "!Second:1");           // 1021-1050
    f.Line("Deer", "#192.168.1.51:2:16");  // 1036-1065
    f.Line("Edge", "1006");                // 1006-1035, over the end of the first controller
    f.Line("Fan", "1", "NumStrings=\"1\" Active=\"0\"");
    f.Line("Ghost", "1", "NumStrings=\"1\" ShadowModelFor=\"Arch\"");
    f.Add(R"(<model name="Hat" DisplayAs="Custom" StartChannel="1" StringType="RGB Nodes" CustomModel="" CustomWidth="1" CustomHeight="1"/>)"); // no nodes
    f.Line("Icicle", "@Arch:1", "NumStrings=\"2\""); // 1-60
    f.Line("Jar", "46", "", "", 5);        // 46-60
    f.Line("Kite", "2001");
    f.Line("Lamp", "2001");
    f.Line("Moon", "3001");                // past every controller
    f.Line("Nest", "3031", "NumStrings=\"1\" Active=\"0\"");
    f.ctx.AllModels.RecalcStartChannels();
    f.Group("Zone A", "Arch,Bush,Cane,Deer,Edge");
    f.Group("Zone B", "Fan,Arch/Left,Bush/Left");
    f.Group("Zone C", "Zone A,Kite,Lamp,Cane");
    f.Group("Zone D", "Jar,Arch,Icicle");

    const CheckSequenceReport report = f.Check();

    CHECK(Messages(report, "controllers") == std::vector<std::string>{
        "Applying controller rules for First:192.168.1.50:",
        "Unknown controller vendor - vendor specific checks skipped.",
        "Applying controller rules for Second:192.168.1.51:",
        "Unknown controller vendor - vendor specific checks skipped.",
        "    WARN: Multiple outputs (2) with same universe/id number 2. If using #universe:start_channel result may be incorrect.",
    });
    CHECK(Messages(report, "models") == std::vector<std::string>{
        "    WARN: Model 'Edge' starts on controller 'First' with IP '192.168.1.50' but ends on a controller 'Second' with IP '192.168.1.51'.",
        "    ERR: Model 'Hat' is not configured for a controller.",
        "    ERR: Model 'Moon' is not configured for a controller.",
        "    WARN: Model 'Nest' is not configured for a controller.",

        Overlap("'Arch' (1-30)", "'Bush' (16-45)"),
        Overlap("'Arch' (1-30)", "'Fan' (1-30)"), // not with its shadow, Ghost, or with Hat, which has no channels
        Overlap("'Arch' (1-30)", "'Icicle' (1-60)"),
        Overlap("'Bush' (16-45)", "'Fan' (1-30)"),
        Overlap("'Bush' (16-45)", "'Ghost' (1-30)"),
        Overlap("'Bush' (16-45)", "'Icicle' (1-60)"),
        Overlap("'Cane' (1021-1050)", "'Deer' (1036-1065)"),
        Overlap("'Cane' (1021-1050)", "'Edge' (1006-1035)"),
        Overlap("'Fan' (1-30)", "'Ghost' (1-30)"),
        Overlap("'Fan' (1-30)", "'Icicle' (1-60)"),
        Overlap("'Ghost' (1-30)", "'Icicle' (1-60)"),
        Overlap("'Kite' (2001-2030)", "'Lamp' (2001-2030)"),

        "    ERR: Custom model 'Hat' has no nodes defined.",

        SharedNode("Zone A", "Bush", "Arch", 16),
        SharedNode("Zone A", "Deer", "Cane", 1036),
        SharedNode("Zone A", "Edge", "Cane", 1021),
        // Bush/Left shares nodes with Fan too, but one warning stands for all submodels with the same name
        SharedNode("Zone B", "Arch/Left", "Fan", 1),
        SharedNode("Zone C", "Lamp", "Kite", 2001),
        SharedNode("Zone C", "Cane", "Zone A", 1021),
        SharedNode("Zone D", "Icicle", "Arch", 1),
        SharedNode("Zone D", "Icicle", "Jar", 46),

        "    WARN: Model 'Edge' starts at channel 1006 leaving a block of 945 of unused channels between this and the prior model 'Icicle'.",
        "    WARN: Model 'Kite' starts at channel 2001 leaving a block of 935 of unused channels between this and the prior model 'Deer'.",
        "    WARN: Model 'Moon' starts at channel 3001 leaving a block of 970 of unused channels between this and the prior model 'Kite'.",
    });
    CHECK(Messages(report, "sequence").empty());
    CHECK(Messages(report, "os").empty());
}

TEST_CASE("Model checks list models that share channels in the same order in every group", "[diagnostics][checksequence]") {
    LayoutFixture f;
    f.Line("A", "1");
    f.Line("B", "16"); // from the sixth node of A
    f.Line("C", "1");  // the same channels as A
    f.Line("D", "101");
    f.ctx.AllModels.RecalcStartChannels();
    f.Group("G1", "A,B,C,D");
    f.Group("G2", "B,A,C");
    f.Group("G3", "A,D");

    const CheckSequenceReport report = f.Check();
    CHECK(Messages(report, "models", "groupoverlap") == std::vector<std::string>{
        SharedNode("G1", "B", "A", 16), SharedNode("G1", "C", "A", 1),
        SharedNode("G2", "A", "B", 16), SharedNode("G2", "C", "A", 1), SharedNode("G2", "C", "B", 16) });
    CHECK(Messages(report, "models", "overlap") == std::vector<std::string>{
        Overlap("'A' (1-30)", "'B' (16-45)"), Overlap("'A' (1-30)", "'C' (1-30)"), Overlap("'B' (16-45)", "'C' (1-30)") });
}

TEST_CASE("Model checks say that the check for duplicate nodes in groups is turned off", "[diagnostics][checksequence]") {
    struct NoDuplicateNodes : public SequenceCheckerCallbacks {
        bool IsCheckOptionDisabled(const std::string& option) const override { return option == "DupNodeMG"; }
    } callbacks;
    LayoutFixture f;
    f.Line("A", "1");
    f.Line("B", "16");
    f.ctx.AllModels.RecalcStartChannels();
    f.Group("G", "A,B");

    CheckSequenceReport report = EmptyReport();
    SequenceChecker(f.ctx._sequenceElements, f.ctx.AllModels, *f.ctx.GetOutputManager(), nullptr, "", &callbacks).RunModelChecks(report);
    CHECK(Messages(report, "models", "groupoverlap").empty());
    CHECK(Messages(report, "models", "checkdisabled") == std::vector<std::string>{ "Model Groups containing duplicate nodes - CHECK DISABLED" });
}

TEST_CASE("Model checks list a missing face image for every model and face that uses it", "[diagnostics][checksequence]") {
    TempDir d;
    FixFileGuard guard(d.path.string());
    const std::string there = d.Write("there.png", "image");
    const std::string gone = d.File("gone.png");
    const std::string lost = d.File("lost.png");
    const auto face = [](const std::string& name, const std::string& closed, const std::string& open) {
        return "<faceInfo Name=\"" + name + "\" Type=\"Matrix\" Mouth-AI-EyesOpen=\"" + open + "\" Mouth-AI-EyesClosed=\"" + closed + "\"/>";
    };
    LayoutFixture f;
    f.Line("One", "1", "", face("Glad", gone, there) + face("Sad", there, gone));
    f.Line("Three", "101", "", face("Glad", there, there));
    f.Line("Two", "201", "", face("Glad", lost, gone));

    const auto missing = [](const std::string& model, const std::string& name, const std::string& file) {
        return "    ERR: Model '" + model + "' face '" + name + "' image missing " + file + ".";
    };
    CHECK(Messages(f.Check(), "models", "faces") == std::vector<std::string>{
        missing("One", "Glad", gone), missing("One", "Sad", gone), missing("Two", "Glad", lost), missing("Two", "Glad", gone) });

    // looked for again by the next check
    d.Write("gone.png", "image");
    std::filesystem::remove(there);
    CHECK(Messages(f.Check(), "models", "faces") == std::vector<std::string>{
        missing("One", "Glad", there), missing("One", "Sad", there), missing("Three", "Glad", there), missing("Three", "Glad", there), missing("Two", "Glad", lost) });
}

namespace {

// Videos whose content says how long (ms), wide and high they are. A file that is not there, or that says
// something else, opens as a video that can't be read does: with no length.
struct WrittenVideos {
    struct Reader : public VideoReaderImpl {
        std::string file;
        int length = 0, width = 0, height = 0;
        explicit Reader(const std::string& f) : file(f) {
            std::ifstream in(f);
            if (!(in >> length >> width >> height)) length = width = height = 0;
        }
        int GetLengthMS() const override { return length; }
        void Seek(int, bool) override {}
        VideoFrame* GetNextFrame(int, int) override { return nullptr; }
        bool IsValid() const override { return length > 0; }
        int GetWidth() const override { return width; }
        int GetHeight() const override { return height; }
        bool AtEnd() const override { return false; }
        int GetPos() override { return 0; }
        std::string GetFilename() const override { return file; }
        int GetPixelChannels() const override { return 4; }
    };
    int opened = 0;
    bool readable = true; // false: as with a decoder that can't read them
    WrittenVideos() {
        VideoReader::SetImplFactoryForTests([this](const std::string& file, int, int) {
            ++opened;
            return new Reader(readable ? file : std::string());
        });
    }
    ~WrittenVideos() { VideoReader::SetImplFactoryForTests(nullptr); }
};

struct NoRenderCacheCallbacks : public SequenceCheckerCallbacks {
    std::vector<std::string> probed;
    std::string GetRenderCacheMode() const override { return "Disabled"; } // so the size of a video is looked at
    std::string CheckVideoCompatibility(const std::string& path) override { probed.push_back(path); return ""; }
};

// Video effects of a second each, one after the other, on a matrix of 5 x 4.
struct VideoShow {
    TempDir dir;
    FixFileGuard guard{ dir.path.string() };
    HeadlessRenderContext ctx;
    SequenceFile seqFile{ "check.xsq" }; // 30 s
    WrittenVideos videos;
    NoRenderCacheCallbacks callbacks;
    EffectLayer* layer = nullptr;

    VideoShow() {
        pugi::xml_document doc;
        REQUIRE(doc.load_string("<model name=\"Wall\" DisplayAs=\"Horiz Matrix\" StartChannel=\"1\" NumStrings=\"4\" "
                                "NodesPerString=\"5\" StrandsPerString=\"1\" StringType=\"RGB Nodes\"/>"));
        Model* wall = ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(wall != nullptr);
        ctx.AllModels.RecalcStartChannels();
        REQUIRE(wall->GetDefaultBufferWi() == 5);
        REQUIRE(wall->GetDefaultBufferHt() == 4);
        layer = ctx._sequenceElements.AddElement("Wall", "model", true, false, true, false, false)->AddEffectLayer();
    }
    void AddVideo(const std::string& file, const std::string& startSeconds = "", const std::string& treatment = "Normal") {
        const int start = (int)layer->GetEffectCount() * 1000;
        auto* e = layer->AddEffect(0, "Video", "", "", start, start + 1000, 0, false);
        REQUIRE(e != nullptr);
        e->GetSettings()["E_FILEPICKERCTRL_Video_Filename"] = file;
        e->GetSettings()["E_CHOICE_Video_DurationTreatment"] = treatment;
        if (!startSeconds.empty()) e->GetSettings()["E_TEXTCTRL_Video_Starttime"] = startSeconds;
    }
    CheckSequenceReport Check() {
        CheckSequenceReport report = EmptyReport();
        SequenceChecker checker(ctx._sequenceElements, ctx.AllModels, *ctx.GetOutputManager(), &seqFile, dir.path.string(), &callbacks);
        checker.RunSequenceChecks(report);
        checker.RunFileReferenceChecks(report);
        return report;
    }
    // Another content for a file, with the time it had: as from an archive, or a disk that keeps coarse times.
    void Replace(const std::string& name, const std::string& content) {
        const auto time = std::filesystem::last_write_time(dir.File(name));
        dir.Write(name, content);
        std::filesystem::last_write_time(dir.File(name), time);
    }

    static std::string At(int second) { return ". Model 'Wall', Start 0:0" + std::to_string(second) + ".000--Effect:Video"; }
    static std::string Unreadable(int second, const std::string& file) {
        return "    ERR: Video effect video file '" + file + "' could not be understood. Format may not be supported" + At(second);
    }
    static std::string Short(int second, const std::string& file, const std::string& length) {
        return "    WARN: Video effect video file '" + file + "' is shorter " + length + " than effect duration 0:01.000" + At(second);
    }
    static std::string Large(int second, const std::string& file) { // 120 pixels wide for a matrix of 5
        return "    WARN: Video effect video file '" + file + "' is 24.0 times the height or width of the model ... xLights is going to need to do lots of work to resize the video" + At(second);
    }
    static std::string NotFound(const std::string& file) {
        return "    WARN: Unable to check file " + file + " because it was not found. If this location is on another computer please run check sequence there to check this condition properly.";
    }
};

const char* const kVideosNotCached = "    WARN: Sequence has one or more video effects where render caching is turned off. This will render slowly.";

} // namespace

TEST_CASE("Sequence checks list the problems of every video effect, whatever file it shares", "[diagnostics][checksequence]") {
    VideoShow f;
    const std::string folder = f.dir.path.filename().string();
    std::filesystem::create_directories(f.dir.path / "sub");
    std::filesystem::create_directories(f.dir.path / folder);
    const std::string brief = f.dir.Write("brief.mp4", "100 40 30");
    const std::string large = f.dir.Write("large.mp4", "5000 120 40");
    const std::string broken = f.dir.Write("broken.mp4", "not a video");
    const std::string gone = f.dir.File("gone.mp4");
    const std::string sameBrief = f.dir.File("sub/../brief.mp4"); // the first file, spelled another way
    const std::string nested = f.dir.Write(folder + "/nested.mp4", "5000 40 30");

    f.AddVideo(brief);
    f.AddVideo(large);
    f.AddVideo(gone);
    f.AddVideo(broken);
    f.AddVideo(sameBrief);
    f.AddVideo(large, "4.5");
    f.AddVideo(brief, "", "Loop");
    f.AddVideo(nested);
    f.AddVideo(gone);
    f.AddVideo(brief);

    const std::string repeated = "    WARN: path to file " + nested + " contains the show folder name '" + folder +
                                 "' more than once. This will make it hard to move sequence to other computers as it won't be able to fix paths automatically.";
    const std::vector<std::string> problems{
        VideoShow::Short(0, brief, "0:00.100"),
        VideoShow::Large(1, large),
        VideoShow::Unreadable(2, gone),
        VideoShow::Unreadable(3, broken),
        VideoShow::Short(4, sameBrief, "0:00.100"),
        VideoShow::Short(5, large, "0:00.500"),
        VideoShow::Large(5, large),
        VideoShow::Unreadable(8, gone),
        VideoShow::Short(9, brief, "0:00.100"),
        kVideosNotCached,
    };
    CheckSequenceReport report = f.Check();
    CHECK(Messages(report, "sequence") == problems);
    CHECK(Messages(report, "os") == std::vector<std::string>{ VideoShow::NotFound(gone), repeated, VideoShow::NotFound(gone) });

    // a second check says the same
    report = f.Check();
    CHECK(Messages(report, "sequence") == problems);
    CHECK(Messages(report, "os") == std::vector<std::string>{ VideoShow::NotFound(gone), repeated, VideoShow::NotFound(gone) });
}

TEST_CASE("Sequence checks open a video once per check for all the effects that use it", "[diagnostics][checksequence]") {
    VideoShow f;
    std::string video;
    std::vector<std::string> problems;
    SECTION("one that can be read") {
        video = f.dir.Write("video.mp4", "100 40 30");
        for (int i = 0; i < 3; ++i) problems.push_back(VideoShow::Short(i, video, "0:00.100"));
    }
    SECTION("one that can't") {
        video = f.dir.Write("video.mp4", "not a video");
        for (int i = 0; i < 3; ++i) problems.push_back(VideoShow::Unreadable(i, video));
    }
    SECTION("one that is not there") {
        video = f.dir.File("video.mp4");
        for (int i = 0; i < 3; ++i) problems.push_back(VideoShow::Unreadable(i, video));
    }
    problems.push_back(kVideosNotCached);
    for (int i = 0; i < 3; ++i) f.AddVideo(video);

    CHECK(Messages(f.Check(), "sequence") == problems);
    CHECK(f.videos.opened == 1);
    CHECK(Messages(f.Check(), "sequence") == problems);
    CHECK(f.videos.opened == 2);
}

TEST_CASE("Sequence checks ask about a video again in the next check, though the file did not change", "[diagnostics][checksequence]") {
    VideoShow f;
    const std::string video = f.dir.Write("video.mp4", "5000 40 30");
    f.AddVideo(video);
    const std::vector<std::string> fine{ kVideosNotCached };
    const std::vector<std::string> unreadable{ VideoShow::Unreadable(0, video), kVideosNotCached };
    CHECK(Messages(f.Check(), "sequence") == fine);
    f.videos.readable = false;
    CHECK(Messages(f.Check(), "sequence") == unreadable);
    f.videos.readable = true;
    CHECK(Messages(f.Check(), "sequence") == fine);
}

TEST_CASE("Sequence checks probe the compatibility of a video once per check", "[diagnostics][checksequence][mediacompat]") {
    VideoShow f;
    const std::string video = f.dir.Write("video.mp4", "5000 40 30");
    for (int i = 0; i < 3; ++i) f.AddVideo(video);
    f.Check();
    CHECK(f.callbacks.probed == std::vector<std::string>{ video });
    f.Check();
    CHECK(f.callbacks.probed == std::vector<std::string>{ video, video });
}

TEST_CASE("Sequence checks see that a video changed since the last check", "[diagnostics][checksequence]") {
    VideoShow f;
    const std::string video = f.dir.Write("video.mp4", "100 40 30");
    f.AddVideo(video);
    REQUIRE(Messages(f.Check(), "sequence") == std::vector<std::string>{ VideoShow::Short(0, video, "0:00.100"), kVideosNotCached });

    SECTION("with another time") {
        const auto time = std::filesystem::last_write_time(video);
        f.dir.Write("video.mp4", "900 40 30");
        std::filesystem::last_write_time(video, time + std::chrono::seconds(10));
        CHECK(Messages(f.Check(), "sequence") == std::vector<std::string>{ VideoShow::Short(0, video, "0:00.900"), kVideosNotCached });
    }
    SECTION("with the same time and another size") {
        f.Replace("video.mp4", "5000 120 40");
        CHECK(Messages(f.Check(), "sequence") == std::vector<std::string>{ VideoShow::Large(0, video), kVideosNotCached });
    }
    SECTION("deleted, and there again") {
        std::filesystem::remove(video);
        CheckSequenceReport report = f.Check();
        CHECK(Messages(report, "sequence") == std::vector<std::string>{ VideoShow::Unreadable(0, video), kVideosNotCached });
        CHECK(Messages(report, "os") == std::vector<std::string>{ VideoShow::NotFound(video) });
        f.dir.Write("video.mp4", "5000 40 30");
        report = f.Check();
        CHECK(Messages(report, "sequence") == std::vector<std::string>{ kVideosNotCached });
        CHECK(Messages(report, "os").empty());
    }
    SECTION("readable now, with the same time and size") {
        f.Replace("video.mp4", "no video");
        REQUIRE(Messages(f.Check(), "sequence") == std::vector<std::string>{ VideoShow::Unreadable(0, video), kVideosNotCached });
        f.Replace("video.mp4", "500 40 3");
        CHECK(Messages(f.Check(), "sequence") == std::vector<std::string>{ VideoShow::Short(0, video, "0:00.500"), kVideosNotCached });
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

namespace {

const char* const kVariant = "16 Local Ports + 2 Smart Receiver Chains";

struct DisabledOptionCallbacks : public SequenceCheckerCallbacks {
    std::string disabled;
    bool IsCheckOptionDisabled(const std::string& option) const override { return option == disabled; }
};

// The warnings / errors Check Sequence lists in a section, those whose category starts with `category`.
std::vector<std::string> SectionIssues(VendorShow& show, const std::string& section, const std::string& category,
                                       CheckSequenceReport::ReportIssue::Type type, const std::string& disabledOption = "") {
    REQUIRE(show.ctl->GetControllerCaps() != nullptr); // without them the vendor rules are skipped
    CheckSequenceReport report;
    for (const auto& s : CheckSequenceReport::REPORT_SECTIONS) {
        report.AddSection(s);
    }
    HeadlessRenderContext ctx;
    SequenceFile seqFile{ "check.xsq" };
    DisabledOptionCallbacks callbacks;
    callbacks.disabled = disabledOption;
    SequenceChecker checker(ctx._sequenceElements, show.mm, show.om, &seqFile, "", &callbacks);
    checker.RunControllerChecks(report);
    checker.RunModelChecks(report);
    std::vector<std::string> out;
    for (const auto& s : report.GetSections()) {
        if (s.id != section) continue;
        for (const auto& i : s.issues) {
            if (i.type == type && i.category.rfind(category, 0) == 0) out.push_back(i.message);
        }
    }
    return out;
}

// Those for the show's controller from the vendor rules.
std::vector<std::string> VendorIssues(VendorShow& show, CheckSequenceReport::ReportIssue::Type type,
                                      const std::string& disabledOption = "") {
    return SectionIssues(show, "controllers", "vendor:", type, disabledOption);
}

using Issue = CheckSequenceReport::ReportIssue;

} // namespace

TEST_CASE("Check Sequence lists a gap between two models on a port once", "[diagnostics][checksequence][controllerwarnings]") {
    auto check = [](const std::string& ip, size_t underControllers, size_t underModels) {
        VendorShow show("Falcon", "F16V4", kVariant, 4, OUTPUT_E131, 510, 1, ip);
        show.Pixels("A", 1, 10, 1);
        show.Pixels("B", 1, 10, 61); // 30 channels left out on the port
        show.Pixels("C", 1, 10, 201);
        CHECK(VendorIssues(show, Issue::WARNING).size() == underControllers);
        CHECK(SectionIssues(show, "models", "overlapgap", Issue::WARNING).size() == underModels);
        CHECK(VendorIssues(show, Issue::WARNING, "NonContigChOnPort").empty());
        CHECK(SectionIssues(show, "models", "overlapgap", Issue::WARNING, "NonContigChOnPort").empty());
    };
    SECTION("with the names of the models") { check("192.168.1.50", 0, 2); }
    SECTION("the model checks leave out multicast") { check("MULTICAST", 2, 0); }
}

TEST_CASE("Check Sequence lists the gaps on a port in channel order", "[diagnostics][checksequence][controllerwarnings]") {
    VendorShow show("Falcon", "F16V4", kVariant, 4, OUTPUT_E131, 510, 1, "192.168.1.50");
    const auto pixels = [&](const std::string& name, const std::string& start, int port) {
        REQUIRE(show.Add("<model name=\"" + name + "\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"10\" StartChannel=\"" + start +
                         "\" StringType=\"RGB Nodes\" Controller=\"Ctl\"><ControllerConnection Port=\"" + std::to_string(port) + "\" Protocol=\"ws2811\"/></model>") != nullptr);
    };
    // In channel order Cat, Bee, Ape, Dog. As text the start channels sort in another way still.
    pixels("Ape", "601", 1);     // 601-630
    pixels("Bee", "#1:31", 1);   // 31-60
    pixels("Cat", "1", 1);       // 1-30
    pixels("Dog", "@Ape:61", 1); // 661-690
    pixels("Eel", "71", 2);      // alone on its port
    const auto gap = [&](const std::string& model, const std::string& next, const std::string& size, const std::string& hint) {
        return "    WARN: Model '" + model + "' and Model '" + next + "' are on controller IP '192.168.1.50' Output Connection '" +
               show.mm[model]->GetControllerConnectionString() + "' but there is a " + size + " channels between them." + hint;
    };
    CHECK(SectionIssues(show, "models", "overlapgap", Issue::WARNING) == std::vector<std::string>{
        gap("Bee", "Ape", "gap of 540", ""), gap("Ape", "Dog", "small gap of 30", " Maybe these are NULL Pixels?") });
}

TEST_CASE("Check Sequence lists a gap between two models with several strings once", "[diagnostics][checksequence][controllerwarnings]") {
    auto check = [](const char* vendor, const char* model, const char* variant, size_t underControllers) {
        VendorShow show(vendor, model, variant, 8, OUTPUT_E131, 510, 1, "192.168.1.50");
        show.Pixels("A", 1, 50, 1, "", "ws2811", 4);   // channels 1-600
        show.Pixels("B", 1, 50, 701, "", "ws2811", 4); // 100 channels left out
        CHECK(SectionIssues(show, "models", "overlapgap", Issue::WARNING).size() == 1);
        CHECK(VendorIssues(show, Issue::WARNING).size() == underControllers);
    };
    SECTION("virtual strings") { check("Falcon", "F16V4", kVariant, 0); }
    // each port sends one start and one length there, so the gap on each of them matters
    SECTION("no virtual strings") { check("Advatek", "PixLite E16-S Mk3", "Normal", 4); }
}

TEST_CASE("Controller checks list warnings beside errors", "[diagnostics][checksequence][controllerwarnings]") {
    VendorShow show("Falcon", "F16V4", kVariant, 4);
    show.Pixels("Far", 200, 10, 121); // no such port
    show.Pixels("Over", 1, 40, 1951); // the four universes end at 2040

    CHECK(VendorIssues(show, Issue::CRITICAL).size() == 1);
    CHECK(VendorIssues(show, Issue::WARNING).size() == 1);
}

TEST_CASE("Controller checks list a model that runs past the controller's channels", "[diagnostics][checksequence][controllerwarnings]") {
    VendorShow show("Falcon", "F16V4", kVariant, 1);
    show.Pixels("Over", 1, 200, 1); // 600 channels, one universe of 510

    CHECK(VendorIssues(show, Issue::CRITICAL).empty());
    CHECK(VendorIssues(show, Issue::WARNING) ==
          std::vector<std::string>{ "WARN: Model Over uses channels not being sent to this controller." });
}

TEST_CASE("Controller checks leave out port gaps when that check is turned off", "[diagnostics][checksequence][controllerwarnings]") {
    VendorShow show("Falcon", "F16V4", kVariant, 2);
    show.Pixels("Arches", 1, 50, 1, "", "ws2811", 4); // channels 1-600
    show.Pixels("Star", 2, 50, 901); // a gap, and past the end of the two universes

    CHECK(VendorIssues(show, Issue::WARNING).size() == 2);
    CHECK(VendorIssues(show, Issue::WARNING, "NonContigChOnPort") ==
          std::vector<std::string>{ "WARN: Model Star uses channels not being sent to this controller." });
}

namespace {

struct Board { const char* vendor; const char* model; const char* variant; int port; const char* cc; };

// Auto Layout puts Arches and Canes, both four strings, on the same four ports, so on each port
// the string of Canes starts well after the string of Arches ends: the other strings are in between.
// Star is behind Arches and Tree on the port after, with all of Canes in between.
void AutoLayoutProps(VendorShow& show, const Board& b) {
    if (!spdlog::get("work")) { // ReworkStartChannel logs to it
        spdlog::register_logger(std::make_shared<spdlog::logger>("work", std::make_shared<spdlog::sinks::null_sink_mt>()));
    }
    show.ctl->SetAutoLayout(true);
    show.Pixels("Arches", b.port, 50, 1, b.cc, "ws2811", 4);
    show.Pixels("Canes", b.port, 50, 1, b.cc, "ws2811", 4)->SetModelChain(">Arches");
    show.Pixels("Star", b.port, 50, 1, b.cc)->SetModelChain(">Canes");
    show.Pixels("Tree", b.port + 1, 50, 1, b.cc);
    show.mm.ReworkStartChannel();
    show.om.SomethingChanged();
    show.mm.RecalcStartChannels();
    REQUIRE(show.mm["Canes"]->GetFirstChannel() + 1 == 601);
    REQUIRE(show.mm["Star"]->GetFirstChannel() + 1 == 1201);
    REQUIRE(show.mm["Tree"]->GetFirstChannel() + 1 == 1351);
}

} // namespace

TEST_CASE("Controller checks are quiet for models xLights laid out itself", "[diagnostics][checksequence][controllerwarnings]") {
    for (const auto& b : { Board{ "Falcon", "F16V4", kVariant, 1, "" },
                           Board{ "Falcon", "F16V4", kVariant, 17, "SmartRemote=\"1\" SmartRemoteType=\"falcon_v2\"" },
                           Board{ "HinksPix", "PRO V3", "", 1, "" },
                           Board{ "HinksPix", "PRO V3", "", 1, "SmartRemote=\"1\" SmartRemoteType=\"hinkspix_4\"" } }) {
        VendorShow show(b.vendor, b.model, b.variant, 8);
        INFO(b.vendor << " " << b.cc);
        AutoLayoutProps(show, b);

        CHECK(VendorIssues(show, Issue::CRITICAL) == std::vector<std::string>{});
        CHECK(VendorIssues(show, Issue::WARNING) == std::vector<std::string>{});
    }
}

TEST_CASE("Controller checks list gaps beside several strings without virtual strings", "[diagnostics][checksequence][controllerwarnings]") {
    VendorShow show("Advatek", "PixLite E16-S Mk3", "Normal", 8);
    AutoLayoutProps(show, { "Advatek", "PixLite E16-S Mk3", "Normal", 1, "" });

    CHECK(VendorIssues(show, Issue::CRITICAL) == std::vector<std::string>{});
    CHECK(VendorIssues(show, Issue::WARNING) == std::vector<std::string>{
        "WARN: Gap in models on pixel port 1 channel 150 to 601.",
        "WARN: Gap in models on pixel port 1 channel 750 to 1201.",
        "WARN: Gap in models on pixel port 2 channel 300 to 751.",
        "WARN: Gap in models on pixel port 2 channel 900 to 1351.",
        "WARN: Gap in models on pixel port 3 channel 450 to 901.",
        "WARN: Gap in models on pixel port 4 channel 600 to 1051." });
}

TEST_CASE("Controller checks list unused channels beside a model with several strings", "[diagnostics][checksequence][controllerwarnings]") {
    VendorShow show("Falcon", "F16V4", kVariant, 4);
    show.Pixels("Arches", 1, 50, 1, "", "ws2811", 4); // channels 1-600
    show.Pixels("Star", 2, 50, 1001);

    CHECK(VendorIssues(show, Issue::WARNING) ==
          std::vector<std::string>{ "WARN: Gap in models on pixel port 2 channel 300 to 1001." });
}

TEST_CASE("Controller checks list unused channels between strings with their own start channels", "[diagnostics][checksequence][controllerwarnings]") {
    VendorShow show("Falcon", "F16V4", kVariant, 5);
    SECTION("nothing uses the gap") {
        show.Pixels("M", 1, 50, 1, "", "ws2811", 2, "Advanced=\"1\" String1=\"1\" String2=\"2001\"");
        show.Pixels("Star", 1, 50, 1001);
        REQUIRE(show.mm["M"]->GetLastChannel() + 1 == 2150);
        CHECK(VendorIssues(show, Issue::WARNING) ==
              std::vector<std::string>{ "WARN: Gap in models on pixel port 1 channel 150 to 1001." });
    }
    SECTION("another model and the second string use it") {
        show.Pixels("M", 1, 50, 1, "", "ws2811", 2, "Advanced=\"1\" String1=\"1\" String2=\"301\"");
        show.Pixels("Between", 3, 50, 151);
        show.Pixels("Star", 1, 50, 451);
        CHECK(VendorIssues(show, Issue::WARNING) == std::vector<std::string>{});
    }
}

TEST_CASE("Port checks work out the used channels once, and only for a gap that can warn", "[diagnostics][checksequence][controllerwarnings]") {
    auto check = [](VendorShow& show, UDControllerPort* port, bool pixel, UDControllerPort::ChannelRanges* used) {
        std::string res;
        port->Check(show.ctl, pixel, show.ctl->GetControllerCaps(), res, used);
        return res;
    };
    UDControllerPort::ChannelRanges used;
    SECTION("virtual strings") {
        VendorShow show("Falcon", "F16V4", kVariant, 4);
        show.Pixels("A", 1, 10, 1);
        show.Pixels("B", 1, 10, 61);
        show.Pixels("Single", 2, 10, 91);
        UDController cud(show.ctl, &show.om, &show.mm, false);
        CHECK(check(show, cud.GetControllerPixelPort(2), true, &used).empty());
        CHECK(used.empty());
        std::string const warning = "WARN: Gap in models on pixel port 1 channel 30 to 61.\n";
        CHECK(check(show, cud.GetControllerPixelPort(1), true, nullptr) == warning);
        CHECK(check(show, cud.GetControllerPixelPort(1), true, &used) == warning);
        CHECK(used == UDControllerPort::ChannelRanges{ { 1, 30 }, { 61, 90 }, { 91, 120 } });
        used = { { 1, 120 } };
        CHECK(check(show, cud.GetControllerPixelPort(1), true, &used).empty()); // read, not worked out again
    }
    SECTION("serial port") {
        VendorShow show("Falcon", "F16V4", kVariant, 4);
        show.Serial("A", 1, 10, 1);
        show.Serial("B", 1, 10, 31);
        UDController cud(show.ctl, &show.om, &show.mm, false);
        REQUIRE(cud.GetControllerSerialPort(1)->GetModelCount() == 2);
        CHECK(check(show, cud.GetControllerSerialPort(1), false, &used).empty());
        CHECK(used.empty());
    }
}

namespace {

// Another entry for the same kind of board, with two universes.
ControllerEthernet* AddEntry(VendorShow& show, const std::string& name, const std::string& ip, int universe) {
    auto* c = new ControllerEthernet(&show.om);
    c->SetName(name);
    c->SetFullxLightsControl(false);
    c->SetAutoLayout(false);
    c->SetProtocol(OUTPUT_E131);
    c->SetIP(ip);
    c->AddOutput();
    for (auto* o : c->GetOutputs()) {
        o->SetUniverse(universe++);
        o->SetChannels(510);
    }
    c->SetVendor("Falcon");
    c->SetModel("F16V4");
    c->SetVariant(kVariant);
    show.om.AddController(c);
    show.om.SomethingChanged();
    return c;
}

} // namespace

TEST_CASE("Controller checks accept a model across two entries with one IP address", "[diagnostics][checksequence][controllerwarnings]") {
    VendorShow show("Falcon", "F16V4", kVariant, 2, OUTPUT_E131, 510, 1, "192.168.1.50"); // channels 1-1020
    AddEntry(show, "Ctl2", "192.168.1.50", 3); // channels 1021-2040
    AddEntry(show, "Other", "192.168.1.51", 5); // channels 2041-3060
    show.Pixels("Matrix", 1, 85, 1, "", "ws2811", 8); // channels 1-2040
    CHECK(VendorIssues(show, Issue::WARNING) == std::vector<std::string>{});

    // the entry with another IP address does not count
    show.Pixels("Over", 9, 20, 2011);
    auto const warnings = VendorIssues(show, Issue::WARNING);
    CHECK(std::count(warnings.begin(), warnings.end(), "WARN: Model Over uses channels not being sent to this controller.") > 0);
    CHECK(std::count_if(warnings.begin(), warnings.end(), [](const std::string& w) { return w.find("Matrix") != std::string::npos; }) == 0);
}

TEST_CASE("Controller checks list a model with many strings past the controller's channels once", "[diagnostics][checksequence][controllerwarnings]") {
    // without an IP address of its own the second entry can be another controller
    VendorShow show("Falcon", "F16V4", kVariant, 2, OUTPUT_E131, 510, 1, "MULTICAST"); // channels 1-1020
    AddEntry(show, "Ctl2", "MULTICAST", 3); // channels 1021-2040
    show.Pixels("Matrix", 1, 85, 1, "", "ws2811", 8); // four strings on each entry

    std::string res;
    UDController(show.ctl, &show.om, &show.mm, false).Check(show.ctl->GetControllerCaps(), res);
    CHECK(res == "WARN: Model Matrix uses channels not being sent to this controller.\n");
    CHECK(VendorIssues(show, Issue::WARNING).size() == 2); // one for each entry
}

TEST_CASE("Controller checks list a model that runs on into an entry that is not the same controller", "[diagnostics][checksequence][controllerwarnings]") {
    // the model starts on Ctl, channels 1-1020, and ends on Ctl2, channels 1021-2040
    auto warnings = [](const std::string& ip, bool active) {
        VendorShow show("Falcon", "F16V4", kVariant, 2, OUTPUT_E131, 510, 1, ip);
        auto* second = AddEntry(show, "Ctl2", ip, 3);
        second->SetActive(active ? "Active" : "Inactive");
        REQUIRE(show.ctl->GetIP() == ip);
        REQUIRE(second->GetIP() == ip);
        show.Pixels("Over", 1, 300, 511);
        std::string res;
        UDController(show.ctl, &show.om, &show.mm, false).Check(show.ctl->GetControllerCaps(), res);
        return res;
    };
    std::string const warning = "WARN: Model Over uses channels not being sent to this controller.\n";
    CHECK(warnings("192.168.1.50", true).empty());
    SECTION("multicast") { CHECK(warnings("MULTICAST", true) == warning); }
    SECTION("no IP address") { CHECK(warnings("", true) == warning); }
    SECTION("inactive") { CHECK(warnings("192.168.1.50", false) == warning); }
}
