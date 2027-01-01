#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <atomic>
#include <string_view>
#include <thread>
#include <vector>

#include <spdlog/sinks/callback_sink.h>

#include "effects/EffectManager.h"
#include "effects/RenderableEffect.h"
#include "render/Effect.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/IRenderProgressSink.h"
#include "render/RenderBuffer.h"
#include "render/RenderCache.h"
#include "render/SequenceElements.h"
#include "render/SequenceMedia.h"
#include "utils/UtilClasses.h"

#include "test_render_common.h"


using namespace renderhelp;
namespace fs = std::filesystem;

namespace {

using Rgb = Rendered::Rgb;

// HeadlessRenderContext turns the render cache off when it builds its engine
// unless this variable is set.
struct CacheEnv {
#ifdef _WIN32
    CacheEnv() { _putenv_s("XL_HEADLESS_RENDERCACHE", "1"); }
    ~CacheEnv() { _putenv_s("XL_HEADLESS_RENDERCACHE", ""); }
#else
    CacheEnv() { setenv("XL_HEADLESS_RENDERCACHE", "1", 1); }
    ~CacheEnv() { unsetenv("XL_HEADLESS_RENDERCACHE"); }
#endif
};

// Flags the end of a render cache folder load, seen through the render logger.
struct LoadWatcher {
    struct State {
        std::atomic<bool> done{ false };
    };
    std::shared_ptr<State> watcher = std::make_shared<State>();
    std::shared_ptr<spdlog::sinks::callback_sink_mt> sink;
    spdlog::level::level_enum oldLevel = spdlog::level::info;

    LoadWatcher() {
        EnsureLoggers();
        auto st = watcher;
        sink = std::make_shared<spdlog::sinks::callback_sink_mt>([st](const spdlog::details::log_msg& m) {
            std::string_view text(m.payload.data(), m.payload.size());
            if (text.find("Cache contained") != std::string_view::npos) st->done = true;
        });
        auto logger = spdlog::get("render");
        oldLevel = logger->level();
        logger->set_level(spdlog::level::debug);
        logger->sinks().push_back(sink);
    }
    ~LoadWatcher() {
        auto logger = spdlog::get("render");
        auto& sinks = logger->sinks();
        sinks.erase(std::remove(sinks.begin(), sinks.end(), sink), sinks.end());
        logger->set_level(oldLevel);
    }
};

// A show whose render cache lives in <show>/RenderCache/seq_RENDER_CACHE.
struct CacheShow {
    CacheEnv env;
    TempDir dir;
    FixFileReset reset;
    LoadWatcher loaded;
    std::unique_ptr<HeadlessRenderContext> ctx;
    Rendered result;
    std::string xsqPath;

    explicit CacheShow(const ShowSpec& spec, const std::string& mode = "Enabled") {
        EnsureLoggers();
        dir.Write("xlights_networks.xml", "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb version=\"2\"/>\n");
        dir.Write("xlights_rgbeffects.xml",
                  "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xrgb>\n<models>\n" + spec.models + "\n</models>\n<modelGroups>\n" + spec.groups + "\n</modelGroups>\n</xrgb>\n");
        xsqPath = dir.Write("seq.xsq", BuildXsq(spec));
        ctx = std::make_unique<HeadlessRenderContext>();
        REQUIRE(ctx->LoadShowFolder(dir.path.string()));
        REQUIRE(ctx->OpenSequence(xsqPath));
        ctx->_renderCache.Enable(mode);
        ctx->_renderCache.SetSequence(dir.path.string(), "seq");
        WaitForLoad();
    }
    ~CacheShow() {
        // Keep the files on disk like the desktop does on close; the effects then
        // drop their items without deleting the files.
        ctx->_renderCache.CleanupCache(&ctx->_sequenceElements);
        ctx->_renderCache.SetSequence("", "");
    }

    std::string Folder() const { return (dir.path / "RenderCache" / "seq_RENDER_CACHE").string(); }

    bool Render() {
        if (!ctx->RenderAndWait(60000)) return false;
        Capture();
        return true;
    }
    void Capture() {
        auto& sd = ctx->_seqData;
        result.channels = sd.NumChannels();
        result.frames = sd.NumFrames();
        result.data.assign(result.frames, std::vector<uint8_t>(result.channels));
        for (unsigned int f = 0; f < result.frames; ++f) {
            for (unsigned int c = 0; c < result.channels; ++c) result.data[f][c] = sd[f][c];
        }
    }

    // Write a new version of the sequence and reopen it, then reattach the cache
    // so it reloads what is on disk.
    void Reopen(const ShowSpec& spec) {
        ctx->_renderCache.CleanupCache(&ctx->_sequenceElements);
        dir.Write("seq.xsq", BuildXsq(spec));
        REQUIRE(ctx->OpenSequence(xsqPath));
        ctx->_renderCache.SetSequence(dir.path.string(), "seq");
        WaitForLoad();
    }

    // SetSequence loads the folder on a thread that holds the load mutex while it runs.
    // The thread logs "Cache contained N files." as its last step, so watch the
    // render logger for it rather than guessing how long the thread takes to start.
    void WaitForLoad() {
        auto start = std::chrono::steady_clock::now();
        while (!loaded.watcher->done.load() && std::chrono::steady_clock::now() - start < std::chrono::seconds(20)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        REQUIRE(loaded.watcher->done.load());
        std::unique_lock<std::mutex> lock(ctx->_renderCache.GetLoadMutex());
        loaded.watcher->done = false;
    }
};

std::vector<std::string> CacheFiles(const std::string& folder) {
    std::vector<std::string> out;
    std::error_code ec;
    if (!fs::exists(folder, ec)) return out;
    for (auto& e : fs::directory_iterator(folder, ec)) {
        if (e.path().extension() == ".cache") out.push_back(e.path().filename().string());
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string ReadAll(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void WriteAll(const std::string& path, const std::string& body) {
    std::ofstream(path, std::ios::binary | std::ios::trunc) << body;
}

// The blur slider makes any effect cacheable (RenderableEffect::SupportsRenderCache).
ShowSpec RedOn(const std::string& color = "#FF0000", int start = 0) {
    ShowSpec s;
    s.effects.push_back(Eff("M", 0, "On", start, 1000, Pal(color), "B_SLIDER_Blur=1"));
    return s;
}

// Replace every opaque red RGBA pixel after the header with opaque green.
std::string RecolourFrames(std::string body) {
    auto hdr = body.find("RC_HEADEREND");
    REQUIRE(hdr != std::string::npos);
    const std::string red("\xFF\x00\x00\xFF", 4);
    const std::string green("\x00\xFF\x00\xFF", 4);
    size_t pos = hdr;
    int n = 0;
    while ((pos = body.find(red, pos)) != std::string::npos) {
        body.replace(pos, 4, green);
        pos += 4;
        ++n;
    }
    REQUIRE(n > 0);
    return body;
}

} // namespace

TEST_CASE("Render cache saves one file per cacheable effect", "[render2][rendercache]") {
    ShowSpec s;
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000"), "B_SLIDER_Blur=1,T_CHOICE_LayerMethod=Additive"));
    s.effects.push_back(Eff("M", 1, "On", 0, 1000, Pal("#0000FF")));
    CacheShow show(s);
    REQUIRE(show.Render());
    CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 255 });
    // only the blurred top effect is cacheable; files use 1-based layer numbers
    CHECK(CacheFiles(show.Folder()) == std::vector<std::string>{ "On_M_1_0.cache" });

    std::string body = ReadAll(show.Folder() + "/On_M_1_0.cache");
    CHECK(body.find(std::string("Effect\0On\0", 10)) != std::string::npos);
    CHECK(body.find(std::string("Frames\0" "20\0", 10)) != std::string::npos);
    CHECK(body.find(std::string("Models\0" "1\0", 9)) != std::string::npos);
    CHECK(body.find("RC_HEADEREND") != std::string::npos);
}

TEST_CASE("Render cache hit reproduces the rendered frames", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    auto first = show.result.data;
    CHECK(show.result.rgb(0, 0) == Rgb{ 255, 0, 0 });
    REQUIRE(show.Render());
    CHECK(show.result.data == first);
}

TEST_CASE("Render cache frames loaded from disk are used instead of rendering", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    const std::string file = show.Folder() + "/On_M_1_0.cache";
    REQUIRE(fs::exists(file));

    show.ctx->_renderCache.CleanupCache(&show.ctx->_sequenceElements);
    show.ctx->_renderCache.SetSequence("", "");
    REQUIRE(fs::exists(file));
    WriteAll(file, RecolourFrames(ReadAll(file)));

    show.Reopen(RedOn());
    REQUIRE(show.Render());
    // the effect still asks for red, so green proves the frames came from the cache
    for (unsigned f : { 0u, 10u, 19u }) CHECK(show.result.rgb(f, 0) == Rgb{ 0, 255, 0 });
}

TEST_CASE("Render cache misses when an effect setting changes", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    const std::string file = show.Folder() + "/On_M_1_0.cache";
    show.ctx->_renderCache.CleanupCache(&show.ctx->_sequenceElements);
    show.ctx->_renderCache.SetSequence("", "");
    WriteAll(file, RecolourFrames(ReadAll(file)));

    SECTION("palette") {
        show.Reopen(RedOn("#0000FF"));
        REQUIRE(show.Render());
        CHECK(show.result.rgb(5, 0) == Rgb{ 0, 0, 255 });
    }
    SECTION("start time") {
        show.Reopen(RedOn("#FF0000", 100));
        REQUIRE(show.Render());
        CHECK(show.result.rgb(0, 0) == Rgb{ 0, 0, 0 });
        CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 0 });
    }
    SECTION("extra setting") {
        ShowSpec s;
        s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000"), "B_SLIDER_Blur=1,T_SLIDER_Brightness=100"));
        show.Reopen(s);
        REQUIRE(show.Render());
        CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 0 });
    }
}

TEST_CASE("Render cache cleanup deletes files no effect matches", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    show.ctx->_renderCache.CleanupCache(&show.ctx->_sequenceElements);
    show.ctx->_renderCache.SetSequence("", "");
    REQUIRE(CacheFiles(show.Folder()).size() == 1);

    // The effect moves, so the old file is loaded but matches nothing.
    show.Reopen(RedOn("#FF0000", 100));
    REQUIRE(show.Render());
    CHECK(CacheFiles(show.Folder()) == (std::vector<std::string>{ "On_M_1_0.cache", "On_M_1_100.cache" }));
    show.ctx->_renderCache.CleanupCache(&show.ctx->_sequenceElements);
    CHECK(CacheFiles(show.Folder()) == std::vector<std::string>{ "On_M_1_100.cache" });
}

namespace {

// A show attached the way the iPad does it: the cache is in a folder of its own.
struct AttachedShow : CacheShow {
    fs::path own = dir.path / "own";

    explicit AttachedShow(const ShowSpec& spec) : CacheShow(spec) {
        fs::create_directories(own);
        ctx->_renderCache.DetachSequence(&ctx->_sequenceElements);
        Attach();
    }
    RenderCache& Cache() { return ctx->_renderCache; }
    void Attach(const std::string& signature = "a") { Cache().AttachSequence(own.string(), xsqPath, signature); }
    std::vector<std::string> Files() { return CacheFiles(Cache().GetCacheFolder()); }
};

} // namespace

TEST_CASE("Attached render cache is used after the sequence is closed and opened", "[render2][rendercache]") {
    AttachedShow show(RedOn());
    REQUIRE(show.Render());
    const std::string folder = show.Cache().GetCacheFolder();
    const fs::path file = fs::path(folder) / "On_M_1_0.cache";
    REQUIRE(fs::exists(file));

    REQUIRE(show.ctx->CloseSequence());
    CHECK(show.Cache().GetCacheFolder().empty());
    REQUIRE(fs::exists(file));
    WriteAll(file.string(), RecolourFrames(ReadAll(file.string())));
    REQUIRE(show.ctx->OpenSequence(show.xsqPath));

    SECTION("same signature") {
        show.loaded.watcher->done = false;
        show.Attach();
        {
            // what GetItem does: the load has this lock by the time Attach returns
            std::unique_lock<std::mutex> lock(show.Cache().GetLoadMutex());
            CHECK(show.loaded.watcher->done.load());
        }
        CHECK(show.Cache().GetCacheFolder() == folder);
        REQUIRE(show.Render());
        // green came from the file
        for (unsigned f : { 0u, 10u, 19u }) CHECK(show.result.rgb(f, 0) == Rgb{ 0, 255, 0 });
    }
    SECTION("other signature") {
        show.Attach("b");
        CHECK(show.Files().empty());
        REQUIRE(show.Render());
        CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 0 });
        CHECK(show.Files().size() == 1);
    }
    SECTION("same name in another folder") {
        show.Cache().AttachSequence(show.own.string(), (show.dir.path / "copy" / "seq.xsq").string(), "a");
        CHECK(show.Cache().GetCacheFolder() != folder);
        CHECK(show.Files().empty());
        CHECK(fs::exists(file));
    }
    SECTION("turned off") {
        show.Cache().Enable("Disabled");
        show.Attach();
        CHECK_FALSE(fs::exists(folder));
        REQUIRE(show.Render());
        CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 0 });
        CHECK_FALSE(fs::exists(folder));
    }
}

TEST_CASE("Render cache limits keep large effects out", "[render2][rendercache]") {
    constexpr size_t MB = 1024 * 1024;
    ShowSpec s;
    // 10 frames of 20,000 nodes at 4 bytes, twice: 0.8 MB each
    s.models = R"(<model name="M" DisplayAs="Single Line" StartChannel="1" NumStrings="1" NodesPerString="20000" StringType="RGB Nodes"/>)";
    s.effects.push_back(Eff("M", 0, "On", 0, 500, Pal("#FF0000"), "B_SLIDER_Blur=1"));
    s.effects.push_back(Eff("M", 0, "On", 500, 1000, Pal("#0000FF"), "B_SLIDER_Blur=1"));
    AttachedShow show(s);
    size_t files = 0;

    SECTION("no limits") {
        show.Cache().SetMaximumSizeMB(1);
        files = 2;
    }
    SECTION("over half of the maximum size") {
        show.Cache().SetLimits(100 * MB, 0);
        show.Cache().SetMaximumSizeMB(1);
    }
    SECTION("memory") {
        show.Cache().SetLimits(MB / 2, 0);
    }
    SECTION("storage") {
        show.Cache().SetLimits(100 * MB, SIZE_MAX / 2);
    }
    SECTION("within them") {
        show.Cache().SetLimits(100 * MB, 1);
        show.Cache().SetMaximumSizeMB(50);
        files = 2;
    }
    REQUIRE(show.Render());
    CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 0 });
    CHECK(show.result.rgb(15, 0) == Rgb{ 0, 0, 255 });
    CHECK(show.Files().size() == files);
}

TEST_CASE("Render cache reserves and releases", "[render2][rendercache]") {
    constexpr size_t MB = 1024 * 1024;
    AttachedShow show(RedOn());
    auto& rc = show.Cache();
    CHECK(rc.Reserve(0, 4096 * MB));
    rc.Release(4096 * MB, 4096 * MB);
    CHECK_FALSE(rc.Reserve(0, 4096 * MB + 1));

    rc.SetLimits(30 * MB, 0);
    rc.SetMaximumSizeMB(50);
    CHECK_FALSE(rc.Reserve(0, 26 * MB));
    CHECK_FALSE(rc.Reserve(20 * MB, 6 * MB)); // a group's models share one file
    CHECK(rc.Reserve(0, 20 * MB));
    CHECK_FALSE(rc.Reserve(0, 20 * MB)); // memory
    rc.Release(20 * MB, 0);              // written
    CHECK(rc.Reserve(0, 20 * MB));
    rc.Release(20 * MB, 0);
    CHECK_FALSE(rc.Reserve(0, 20 * MB)); // 60 MB of files
    rc.Release(0, 20 * MB);              // one was deleted
    CHECK(rc.Reserve(0, 20 * MB));
    rc.Release(20 * MB, 40 * MB);
}

TEST_CASE("Render cache purge and close reach strand effects", "[render2][rendercache]") {
    ShowSpec s;
    s.models = Matrix("M", 1, 2, 4);
    s.effects.push_back(Eff("M", 0, "On", 0, 500, Pal("#FF0000"), "B_SLIDER_Blur=1"));
    AttachedShow show(s);
    REQUIRE(show.ctx->CloseSequence());
    std::string xsq = BuildXsq(s);
    const std::string end = "</EffectLayer>";
    xsq.insert(xsq.find(end) + end.size(), R"(<Strand index="1"><Effect ref="0" name="On" startTime="0" endTime="1000" palette="0"/></Strand>)");
    show.dir.Write("seq.xsq", xsq);
    REQUIRE(show.ctx->OpenSequence(show.xsqPath));
    show.Attach();
    REQUIRE(show.Render());
    const auto files = show.Files();
    REQUIRE(files.size() == 2);
    const std::string folder = show.Cache().GetCacheFolder();

    SECTION("close keeps the files") {
        REQUIRE(show.ctx->CloseSequence());
        CHECK(CacheFiles(folder) == files);
    }
    SECTION("purge deletes them") {
        show.Cache().Purge(&show.ctx->_sequenceElements, true);
        CHECK(show.Files().empty());
    }
}

TEST_CASE("Render cache keeps the effects of each node apart", "[render2][rendercache]") {
    // N only gives the two effects their settings and palettes
    ShowSpec s;
    s.models = SingleLine("M", 1, 2) + SingleLine("N", 7, 2);
    s.modelElements = { "N", "M" };
    s.effects.push_back(Eff("N", 0, "On", 0, 1000, Pal("#FF0000"), "B_SLIDER_Blur=1"));
    s.effects.push_back(Eff("N", 1, "On", 0, 1000, Pal("#0000FF"), "B_SLIDER_Blur=1"));
    std::string xsq = BuildXsq(s);
    std::string nodes = "<Strand index=\"0\">";
    for (const char* i : { "0", "1" }) {
        nodes += "<Node index=\"" + std::string(i) + "\"><Effect ref=\"0\" name=\"On\" startTime=\"0\" endTime=\"1000\" palette=\"" + i + "\"/></Node>";
    }
    nodes += "</Strand>";
    const auto at = xsq.find("</Element></ElementEffects>");
    REQUIRE(at != std::string::npos);
    xsq.insert(at, nodes);
    AttachedShow show(s);
    REQUIRE(show.ctx->CloseSequence());
    show.dir.Write("seq.xsq", xsq);
    REQUIRE(show.ctx->OpenSequence(show.xsqPath));
    show.Attach();
    for (int i = 0; i < 2; ++i) {
        REQUIRE(show.Render());
        CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 0 });
        CHECK(show.result.rgb(5, 1) == Rgb{ 0, 0, 255 });
    }
    CHECK(show.Files().size() == 4);
}

TEST_CASE("Render cache keeps an effect that another model duplicates", "[render2][rendercache]") {
    ShowSpec s;
    s.models = SingleLine("M", 1, 4) + SingleLine("N", 13, 4);
    s.modelElements = { "M", "N" };
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000"), "B_SLIDER_Blur=1"));
    s.effects.push_back(Eff("N", 0, "Duplicate", 0, 1000, Pal("#FF0000"), "E_CHOICE_Duplicate_Model=M,E_SPINCTRL_Duplicate_Layer=1"));
    AttachedShow show(s);
    for (int i = 0; i < 2; ++i) {
        REQUIRE(show.Render());
        CHECK(show.result.rgb(5, 4) == Rgb{ 255, 0, 0 });
        CHECK(show.Files() == std::vector<std::string>{ "On_M_1_0.cache" });
    }
}

TEST_CASE("A countdown to a date is not cached", "[render2][rendercache]") {
    EnsureLoggers();
    EffectManager manager;
    const RenderableEffect* text = manager.GetEffect("Text");
    REQUIRE(text != nullptr);
    SettingsMap settings;
    settings["TEXTCTRL_Text"] = "Fri, 25 Dec 2099 00:00:00 +0100";
    CHECK(text->SupportsRenderCache(settings));
    settings["CHOICE_Text_Count"] = "to date 'd h m s'";
    CHECK_FALSE(text->SupportsRenderCache(settings));
    settings["CHOICE_Text_Count"] = "!to date!%fmt";
    CHECK_FALSE(text->SupportsRenderCache(settings));
}

TEST_CASE("Render cache has room again after a refusal", "[render2][rendercache]") {
    constexpr size_t MB = 1024 * 1024;
    AttachedShow show(RedOn());
    show.Cache().SetLimits(MB, SIZE_MAX / 2);
    REQUIRE(show.Render());
    CHECK(show.Files().empty());
    show.Cache().SetLimits(MB, 0);
    REQUIRE(show.Render());
    CHECK(show.Files().size() == 1);
}

TEST_CASE("Render cache does not keep a missing file", "[render2][rendercache]") {
    TempDir files;
    ShowSpec s;
    SECTION("picture") {
        s.effects.push_back(Eff("M", 0, "Pictures", 0, 1000, Pal("#FFFFFF"), "E_TEXTCTRL_Pictures_Filename=" + files.File("p.png")));
    }
    size_t kept = 0;
    SECTION("video") {
        s.models = Matrix("M", 1, 4, 4);
        s.effects.push_back(Eff("M", 0, "Video", 0, 1000, Pal("#FFFFFF"), "E_FILEPICKERCTRL_Video_Filename=" + files.File("v.mp4")));
    }
    SECTION("video on a single line, which never opens the file") {
        s.effects.push_back(Eff("M", 0, "Video", 0, 1000, Pal("#FFFFFF"), "E_FILEPICKERCTRL_Video_Filename=" + files.File("v.mp4")));
        kept = 1;
    }
    AttachedShow show(s);
    REQUIRE(show.Render());
    CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 0 });
    CHECK(show.Files().size() == kept);
}

TEST_CASE("Render cache keeps an effect once its missing file is there", "[render2][rendercache]") {
    TempDir files;
    ShowSpec s;
    s.models = Matrix("M", 1, 4, 4);
    std::string file, content;
    const std::string svg = R"(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><rect width="10" height="10" fill="#0000FF"/></svg>)";
    auto add = [&](const std::string& effect, const std::string& settings, const std::string& name) {
        file = files.File(name);
        s.effects.push_back(Eff("M", 0, effect, 0, 1000, Pal("#FFFFFF"), "B_SLIDER_Blur=1," + settings + file));
    };
    auto png = [] {
        xlImage img(4, 4);
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) img.SetRGBA(x, y, 0, 0, 255, 255);
        std::vector<uint8_t> out;
        img.SaveAsPNG(out);
        return std::string(out.begin(), out.end());
    };
    SECTION("picture") {
        add("Pictures", "E_TEXTCTRL_Pictures_Filename=", "p.png");
        content = png();
    }
    SECTION("face picture") {
        add("Faces", "E_CHOICE_Faces_FaceDefinition=Talk,E_CHOICE_Faces_Phoneme=AI,E_CHOICE_Faces_Eyes=Open,E_TEXTCTRL_Unused=", "f.png");
        const auto at = s.models.find("/>");
        REQUIRE(at != std::string::npos);
        s.models.replace(at, 2, "><faceInfo Name=\"Talk\" Type=\"Matrix\" ImagePlacement=\"Scaled\" Mouth-AI-EyesOpen=\"" + file + "\"/></model>");
        content = png();
    }
    SECTION("glediator") {
        add("Glediator", "E_FILEPICKERCTRL_Glediator_Filename=", "g.gled");
        content = std::string(4 * 4 * 3 * 20, '\x40');
    }
    SECTION("ripple") {
        add("Ripple", "E_CHOICE_Ripple_Object_To_Draw=SVG,E_CHOICE_Ripple_Draw_Style=Lines Inward,E_FILEPICKERCTRL_Ripple_SVG=", "r.svg");
        content = svg;
    }
    AttachedShow show(s);
    REQUIRE(show.Render());
    CHECK(show.Files().empty());

    WriteAll(file, content);
    show.ctx->_sequenceElements.GetSequenceMedia().ReloadMedia(file);
    REQUIRE(show.Render());
    CHECK(show.Files().size() == 1);
}

TEST_CASE("Render cache does not keep a missing SVG after one that loaded", "[render2][rendercache]") {
    TempDir files;
    WriteAll(files.File("a.svg"), R"(<svg xmlns="http://www.w3.org/2000/svg" width="10" height="10"><rect width="10" height="10" fill="#0000FF"/></svg>)");
    ShowSpec s;
    s.models = Matrix("M", 1, 4, 4);
    const std::string ripple = "E_CHOICE_Ripple_Object_To_Draw=SVG,E_CHOICE_Ripple_Draw_Style=Lines Inward,E_FILEPICKERCTRL_Ripple_SVG=";
    s.effects.push_back(Eff("M", 0, "Ripple", 0, 500, Pal("#FFFFFF"), ripple + files.File("a.svg")));
    s.effects.push_back(Eff("M", 0, "Ripple", 500, 1000, Pal("#FFFFFF"), ripple + files.File("b.svg")));
    AttachedShow show(s);
    REQUIRE(show.Render());
    CHECK(show.Files() == std::vector<std::string>{ "Ripple_M_1_0.cache" });
}

TEST_CASE("Render cache drops an effect with one missing file until the next render", "[render2][rendercache]") {
    AttachedShow show(RedOn());
    Effect* effect = show.ctx->_sequenceElements.GetElement(0)->GetEffectLayer(0)->GetEffect(0);
    Model* model = show.ctx->AllModels["M"];
    REQUIRE(model != nullptr);
    RenderBuffer rb(show.ctx.get(), nullptr, model);
    rb.InitBuffer(2, 2, "None");
    rb.SetFrameTimeInMs(50);
    rb.SetEffectDuration(0, 1000);
    SettingsMap settings;
    effect->CopySettingsMap(settings, true);
    const size_t size = sizeof(xlColor) * rb.GetPixelCount() * (rb.curEffEndPer - rb.curEffStartPer + 1);
    show.Cache().SetLimits(size, 0);
    auto render = [&](int missing) {
        show.Cache().StartRender();
        for (int f = rb.curEffStartPer; f <= rb.curEffEndPer; ++f) {
            rb.curPeriod = f;
            CHECK_FALSE(effect->GetFrame(rb, show.Cache(), settings));
            if (f == missing) {
                effect->DropFrames();
            } else {
                effect->AddFrame(rb, show.Cache());
            }
        }
    };
    render(5);
    CHECK(show.Files().empty());
    // all of the room is free again
    CHECK(show.Cache().Reserve(0, size));
    show.Cache().Release(size, size);
    render(-1);
    CHECK(show.Files().size() == 1);
}

TEST_CASE("Render cache replaces a file made with other settings", "[render2][rendercache]") {
    AttachedShow show(RedOn());
    REQUIRE(show.Render());
    REQUIRE(show.ctx->CloseSequence());

    show.dir.Write("seq.xsq", BuildXsq(RedOn("#0000FF")));
    REQUIRE(show.ctx->OpenSequence(show.xsqPath));
    show.Attach();
    REQUIRE(show.Render());
    CHECK(show.result.rgb(5, 0) == Rgb{ 0, 0, 255 });

    // the red item must neither come back nor delete the blue file
    REQUIRE(show.ctx->CloseSequence());
    const fs::path file = show.own / "RenderCache";
    size_t found = 0;
    for (const auto& e : fs::recursive_directory_iterator(file)) found += e.path().extension() == ".cache";
    CHECK(found == 1);
}

TEST_CASE("Render cache leaves out effects of another sequence", "[render2][rendercache]") {
    // what a preset or shader preview renders
    AttachedShow show(RedOn());
    REQUIRE(show.Render());
    REQUIRE(show.Files().size() == 1);
    Model* model = show.ctx->AllModels["M"];
    REQUIRE(model != nullptr);

    SequenceElements other(show.ctx.get());
    Element* element = other.AddElement("M", "model", true, false, false, false, false);
    REQUIRE(element != nullptr);
    EffectLayer* layer = element->GetEffectLayerCount() > 0 ? element->GetEffectLayer(0) : element->AddEffectLayer();
    layer->AddEffect(0, "On", "B_SLIDER_Blur=1", Pal("#00FF00"), 100, 500, 0, false);
    SequenceData data;
    data.init(show.ctx->_seqData.NumChannels(), 20, 50);

    show.ctx->_renderEngine->Render(other, data, { model }, { model }, 0, 19, nullptr, true, [](bool) {});
    const auto start = std::chrono::steady_clock::now();
    while (!show.ctx->IsRenderDone() && std::chrono::steady_clock::now() - start < std::chrono::seconds(20)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    REQUIRE(show.ctx->IsRenderDone());
    CHECK(data[5][1] == 255);
    CHECK(show.Files().size() == 1);
}

TEST_CASE("Render cache purge with delete removes the files", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    REQUIRE(CacheFiles(show.Folder()).size() == 1);
    show.ctx->_renderCache.Purge(&show.ctx->_sequenceElements, true);
    CHECK(CacheFiles(show.Folder()).empty());
}

TEST_CASE("Render cache purge without delete keeps the files", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    show.ctx->_renderCache.Purge(&show.ctx->_sequenceElements, false);
    CHECK(CacheFiles(show.Folder()).size() == 1);
}

TEST_CASE("Render cache purge while GetItem changes locks doesn't hand out a freed item", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    // Record what GetItem reports. Added while nothing is logging; removed once
    // every thread that could log has finished.
    std::mutex logMutex;
    std::vector<std::string> log;
    auto sink = std::make_shared<spdlog::sinks::callback_sink_mt>([&](const spdlog::details::log_msg& m) {
        std::lock_guard<std::mutex> lock(logMutex);
        log.emplace_back(m.payload.data(), m.payload.size());
    });
    auto logger = spdlog::get("render");
    logger->sinks().push_back(sink);
    show.Reopen(RedOn());
    RenderCache& cache = show.ctx->_renderCache;

    // Purge exactly where GetItem holds neither lock, after it found a match.
    std::atomic<int> purges{ 0 };
    cache._testHook = [&](RenderCache::TestPoint p) {
        if (p == RenderCache::TestPoint::MatchUnlocked && purges++ == 0) {
            cache.Purge(nullptr, false);
        }
    };
    const bool ok = show.Render();
    cache._testHook = nullptr;
    auto& sinks = logger->sinks();
    sinks.erase(std::remove(sinks.begin(), sinks.end(), sink), sinks.end());

    REQUIRE(purges.load() >= 1);
    REQUIRE(ok);
    auto logged = [&](std::string_view what) {
        return std::any_of(log.begin(), log.end(), [&](const std::string& l) { return l.find(what) != std::string::npos; });
    };
    // The purged item is not handed out; a new one is made.
    CHECK_FALSE(logged("found an existing render cache item"));
    CHECK(logged("created a new render cache item"));
    for (unsigned f = 0; f < show.result.frames; ++f) {
        REQUIRE(show.result.rgb(f, 0) == Rgb{ 255, 0, 0 });
    }
}

TEST_CASE("Render cache purge of a sequence doesn't deadlock with a render asking for an item", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    show.Reopen(RedOn());
    RenderCache& cache = show.ctx->_renderCache;

    // Hold the purge, which has the cache's lock, until the render (holding the
    // effect's lock) is about to ask for it. The old purge then took the effect's
    // lock while still holding the cache's.
    std::atomic<bool> deleting{ false };
    std::atomic<bool> asking{ false };
    cache._testHook = [&](RenderCache::TestPoint p) {
        if (p == RenderCache::TestPoint::BeforeCacheLock) {
            asking = true;
        } else if (p == RenderCache::TestPoint::PurgeDeleting && !deleting.exchange(true)) {
            for (int i = 0; i < 10000 && !asking.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            // Let the render reach the lock it is about to wait on.
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    };
    std::atomic<int> finished{ 0 };
    std::thread purge([&] {
        cache.Purge(&show.ctx->_sequenceElements, true);
        ++finished;
    });
    for (int i = 0; i < 10000 && !deleting.load(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    bool ok = false;
    std::thread render([&] {
        ok = show.Render();
        ++finished;
    });
    for (int i = 0; i < 30000 && finished.load() < 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    if (finished.load() < 2) {
        // The threads can't be joined, so end the run here instead of hanging it.
        std::fprintf(stderr, "Render cache purge and render are deadlocked\n");
        std::abort();
    }
    purge.join();
    render.join();
    cache._testHook = nullptr;
    REQUIRE(deleting.load());
    REQUIRE(asking.load());
    REQUIRE(ok);
}

TEST_CASE("Disabling the render cache removes the sequence cache folder", "[render2][rendercache]") {
    CacheShow show(RedOn());
    REQUIRE(show.Render());
    show.ctx->_renderCache.CleanupCache(&show.ctx->_sequenceElements);
    show.ctx->_renderCache.SetSequence("", "");
    REQUIRE(fs::exists(show.Folder()));
    show.ctx->_renderCache.Enable("Disabled");
    CHECK_FALSE(show.ctx->_renderCache.IsEnabled());
    show.ctx->_renderCache.SetSequence(show.dir.path.string(), "seq");
    CHECK_FALSE(fs::exists(show.Folder()));
}

TEST_CASE("Locked only render cache skips unlocked effects", "[render2][rendercache]") {
    CacheShow show(RedOn(), "Locked Only");
    REQUIRE(show.Render());
    CHECK(show.result.rgb(5, 0) == Rgb{ 255, 0, 0 });
    CHECK(CacheFiles(show.Folder()).empty());
}

TEST_CASE("Locked only render cache stores locked effects", "[render2][rendercache]") {
    ShowSpec s;
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000"), "B_SLIDER_Blur=1,X_Effect_Locked=True"));
    CacheShow show(s, "Locked Effects Only");
    REQUIRE(show.Render());
    CHECK(CacheFiles(show.Folder()).size() == 1);
}

TEST_CASE("Effects that are not cacheable write no cache files", "[render2][rendercache]") {
    ShowSpec s;
    s.effects.push_back(Eff("M", 0, "On", 0, 1000, Pal("#FF0000")));
    s.effects.push_back(Eff("M", 1, "On", 0, 1000, Pal("#00FF00"), "B_SLIDER_Blur=1,T_CHECKBOX_Canvas=1"));
    s.effects.push_back(Eff("M", 2, "On", 0, 1000, Pal("#0000FF"), "B_SLIDER_Blur=1,B_CHECKBOX_OverlayBkg=1"));
    CacheShow show(s);
    REQUIRE(show.Render());
    CHECK(CacheFiles(show.Folder()).empty());
}

TEST_CASE("Render cache eligibility follows the cache mode and effect flags", "[render2][rendercache]") {
    EnsureLoggers();
    RenderCache rc;
    SettingsMap plain;
    SettingsMap locked;
    locked["Effect_Locked"] = "True";
    SettingsMap canvas;
    canvas["CHECKBOX_Canvas"] = "1";
    SettingsMap overlay;
    overlay["CHECKBOX_OverlayBkg"] = "1";

    CHECK(rc.IsEnabled());
    CHECK(rc.IsEffectOkForCaching(plain));
    CHECK_FALSE(rc.IsEffectOkForCaching(canvas));
    CHECK_FALSE(rc.IsEffectOkForCaching(overlay));

    rc.Enable("Locked Only");
    CHECK(rc.IsEnabled());
    CHECK_FALSE(rc.IsEffectOkForCaching(plain));
    CHECK(rc.IsEffectOkForCaching(locked));

    rc.Enable("Disabled");
    CHECK_FALSE(rc.IsEnabled());
    CHECK_FALSE(rc.IsEffectOkForCaching(locked));
    CHECK(rc.GetItem(nullptr, plain, nullptr) == nullptr);

    rc.Enable("something else");
    CHECK(rc.IsEnabled());
    // no sequence folder yet
    CHECK(rc.GetCacheFolder().empty());
    CHECK(rc.GetItem(nullptr, plain, nullptr) == nullptr);
}

TEST_CASE("Damaged render cache files are rejected", "[render2][rendercache]") {
    EnsureLoggers();
    TempDir dir;
    RenderCache rc;
    auto load = [&](const std::string& name, const std::string& body) {
        std::string p = dir.Write(name, body);
        RenderCacheItem item(&rc, p);
        return item.IsPurged();
    };
    using std::string;
    const string z("\0", 1);
    auto kv = [&](const string& k, const string& v) { return k + z + v + z; };
    const string head = kv("Effect", "On") + kv("Element", "M") + kv("EffectLayer", "0") + kv("StartMS", "0") +
                        kv("EndMS", "100") + kv("Frames", "2");

    CHECK(load("noheaderend_x.cache", head + kv("Models", "1")));
    CHECK(load("negmodels_x.cache", head + kv("Models", "-1") + "RC_HEADEREND" + z));
    CHECK(load("trunclist_x.cache", head + kv("Models", "1") + "RC_HEADEREND" + z + "M" + z));
    CHECK(load("zerosize_x.cache", head + kv("Models", "1") + "RC_HEADEREND" + z + "M" + z + "2" + z + "0" + z));
    CHECK(load("huge_x.cache", head + kv("Models", "1") + "RC_HEADEREND" + z + "M" + z + "999999" + z + "16" + z));
    // two frames of 16 bytes promised, only 8 present
    CHECK(load("short_x.cache", head + kv("Models", "1") + "RC_HEADEREND" + z + "M" + z + "2" + z + "16" + z + string(8, 'x')));
    // well formed: two 16 byte frames
    CHECK_FALSE(load("On_M_1_0.cache", head + kv("Models", "1") + "RC_HEADEREND" + z + "M" + z + "2" + z + "16" + z + string(32, 'x')));
    // missing file: not purged, just empty
    RenderCacheItem missing(&rc, dir.File("absent.cache"));
    CHECK_FALSE(missing.IsPurged());
    CHECK(missing.EffectName() == "absent");
}

TEST_CASE("Render cache item name is the effect name prefix of the file", "[render2][rendercache]") {
    EnsureLoggers();
    TempDir dir;
    RenderCache rc;
    RenderCacheItem item(&rc, dir.File("Butterfly_Some Model_2_1500.cache"));
    CHECK(item.EffectName() == "Butterfly");
    CHECK(item.Description() == dir.File("Butterfly_Some Model_2_1500.cache"));
    // a purged item matches nothing and yields no frames
    item.PurgeFrames();
    CHECK(item.IsPurged());
    CHECK_FALSE(item.GetFrame(nullptr));
    CHECK_FALSE(item.IsDone(nullptr));
}

TEST_CASE("Render cache maximum size evicts the oldest files", "[render2][rendercache]") {
    EnsureLoggers();
    TempDir dir;
    fs::create_directories(dir.path / "RenderCache" / "a_RENDER_CACHE");
    const auto now = fs::file_time_type::clock::now();
    std::vector<fs::path> files;
    for (int i = 0; i < 4; ++i) {
        fs::path p = dir.path / "RenderCache" / "a_RENDER_CACHE" / ("On_M_1_" + std::to_string(i) + ".cache");
        WriteAll(p.string(), std::string(900 * 1024, 'x'));
        fs::last_write_time(p, now - std::chrono::hours(10 - i));
        files.push_back(p);
    }
    // not a cache file, so never evicted but still counted
    WriteAll((dir.path / "RenderCache" / "notes.txt").string(), "x");

    RenderCache rc;
    rc.SetRenderCacheFolder(dir.path.string());
    rc.SetMaximumSizeMB(0);
    for (auto& f : files) CHECK(fs::exists(f));

    // 3.5MB on disk with a 2MB cap: dropping the oldest leaves 2.6MB, which is
    // 2 whole MB, so eviction stops there.
    rc.SetMaximumSizeMB(2);
    CHECK_FALSE(fs::exists(files[0]));
    CHECK(fs::exists(files[1]));
    CHECK(fs::exists(files[2]));
    CHECK(fs::exists(files[3]));
    CHECK(fs::exists(dir.path / "RenderCache" / "notes.txt"));
}

TEST_CASE("Render cache maximum size drops any file over half the cap", "[render2][rendercache]") {
    EnsureLoggers();
    TempDir dir;
    fs::create_directories(dir.path / "RenderCache" / "b_RENDER_CACHE");
    fs::path big = dir.path / "RenderCache" / "b_RENDER_CACHE" / "On_M_1_0.cache";
    fs::path small = dir.path / "RenderCache" / "b_RENDER_CACHE" / "On_M_1_1.cache";
    WriteAll(big.string(), std::string(3 * 1024 * 1024, 'x'));
    WriteAll(small.string(), std::string(1024, 'x'));
    RenderCache rc;
    rc.SetMaximumSizeMB(4);
    rc.SetRenderCacheFolder(dir.path.string());
    // under the cap: nothing removed
    CHECK(fs::exists(big));
    rc.SetMaximumSizeMB(3);
    CHECK_FALSE(fs::exists(big));
    CHECK(fs::exists(small));
}

TEST_CASE("Render cache folder that does not exist is left alone", "[render2][rendercache]") {
    EnsureLoggers();
    TempDir dir;
    RenderCache rc;
    rc.SetRenderCacheFolder((dir.path / "missing").string());
    rc.SetMaximumSizeMB(1);
    CHECK_FALSE(fs::exists(dir.path / "missing"));
}
