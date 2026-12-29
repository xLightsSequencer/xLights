// FPP Connect file transfers: the FPP 7+ chunked PATCH upload, the older single POST
// upload (and the ESPixelStick zip form), media checks, and the sequence upload
// decisions (send the original, build a sparse copy, or skip an unchanged one).
#ifndef _WIN32

#include "test_fpp3_common.h"

#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>

#include "render/FSEQFile.h"
#include "support/TempDir.h"

using namespace fpp3;
using Catch::Matchers::ContainsSubstring;

namespace {

// Points the process temp directory (where FPP builds its upload copies) into a TempDir
// for the life of the test.
struct TmpDirOverride {
    std::string prev;
    bool had = false;
    explicit TmpDirOverride(const std::filesystem::path& p) {
        const char* t = std::getenv("TMPDIR");
        had = t != nullptr;
        if (had) prev = t;
        setenv("TMPDIR", p.string().c_str(), 1);
    }
    ~TmpDirOverride() {
        if (had) {
            setenv("TMPDIR", prev.c_str(), 1);
        } else {
            unsetenv("TMPDIR");
        }
    }
};

std::string WriteSeq(const std::filesystem::path& path, int version = 2, FSEQFile::CompressionType ct = FSEQFile::CompressionType::zstd, uint32_t channels = 60,
                     uint32_t frames = 4, int step = 50, bool effect = false) {
    std::unique_ptr<FSEQFile> f(FSEQFile::createFSEQFile(path.string(), version, ct, -99));
    REQUIRE(f);
    f->setChannelCount((int)channels);
    f->setStepTime(step);
    f->setNumFrames(frames);
    if (effect) {
        FSEQFile::VariableHeader h;
        h.code[0] = 'e';
        h.code[1] = 'S';
        h.data = { 'x', 0 };
        f->addVariableHeader(h);
    }
    f->writeHeader();
    std::vector<uint8_t> frame(channels);
    for (uint32_t fr = 0; fr < frames; fr++) {
        for (uint32_t c = 0; c < channels; c++) {
            frame[c] = (uint8_t)(fr * 10 + c);
        }
        f->addFrame(fr, frame.data());
    }
    f->finalize();
    return path.string();
}

nlohmann::json MetaFor(FSEQFile* f, int compression = 1) {
    nlohmann::json m;
    m["Version"] = std::to_string(f->getVersionMajor()) + ".0";
    m["ID"] = std::to_string(f->getUniqueId());
    m["NumFrames"] = f->getNumFrames();
    m["StepTime"] = f->getStepTime();
    m["MaxChannel"] = f->getMaxChannel();
    m["ChannelCount"] = f->getChannelCount();
    m["CompressionType"] = compression;
    return m;
}

std::string ReadAll(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

} // namespace

TEST_CASE("FPP 7 upload sends the file in PATCH chunks", "[fpp3][transfer]") {
    TempDir dir;
    dir.Write("song.mp3", "0123456789");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    int progressCalls = 0;
    f->setProgress({ [&](int) { ++progressCalls; }, [] { return false; }, [] {} });
    CHECK_FALSE(f->uploadOrCopyFile("song.mp3", (dir.path / "song.mp3").string(), "music"));
    DrainCurls();
    auto up = srv.Sent("PATCH", "/api/file/music");
    REQUIRE(up.size() == 1);
    CHECK(up[0].body == "0123456789");
    CHECK(f->messages.empty());
    CHECK(f->faileduploads.empty());
    CHECK(progressCalls > 0);
}

TEST_CASE("FPP 7 upload retries a failed chunk three times then gives up", "[fpp3][transfer]") {
    TempDir dir;
    dir.Write("a.fseq", "abc");
    FppServer srv;
    srv.Post("/api/file/sequences", 500);
    auto f = MakeFpp(srv, 9);
    f->uploadFileV7("a.fseq", (dir.path / "a.fseq").string(), "sequences");
    DrainCurls();
    CHECK(srv.Count("PATCH", "/api/file/sequences") == 4);
    REQUIRE(f->faileduploads.size() == 1);
    CHECK(f->faileduploads.front() == "a.fseq");
    CHECK_THAT(f->messages.back(), ContainsSubstring("ERROR Uploading file: a.fseq. Response code: 500"));
}

// A chunk that gets no answer at all is sent again from the same offset after a wait,
// not counted against the error retries that start the file over.
TEST_CASE("FPP 7 upload sends a chunk that got no answer again", "[fpp3][transfer][resilience]") {
    TempDir dir;
    dir.Write("a.fseq", "abc");
    FppServer srv;
    srv.Drop("PATCH", "/api/file/sequences", 2);
    auto f = MakeFpp(srv, 10);
    f->retryDelaysMs = { 150, 150, 150 };
    auto start = std::chrono::steady_clock::now();
    f->uploadFileV7("a.fseq", (dir.path / "a.fseq").string(), "sequences");
    DrainCurls();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    auto up = srv.Sent("PATCH", "/api/file/sequences");
    REQUIRE(up.size() == 3);
    CHECK(up[2].body == "abc");
    CHECK_THAT(up[2].headers, ContainsSubstring("Upload-Offset: 0"));
    CHECK(ms >= 290);
    CHECK(f->faileduploads.empty());
    CHECK(f->messages.empty());
    CHECK_FALSE(f->IsUnreachable());
}

TEST_CASE("FPP 7 upload to an FPP that stops answering fails once", "[fpp3][transfer][resilience]") {
    TempDir dir;
    dir.Write("a.fseq", "abc");
    dir.Write("b.fseq", "def");
    FppServer srv;
    srv.Drop("PATCH", "/api/file/sequences", 100);
    auto f = MakeFpp(srv, 10);
    f->uploadFileV7("a.fseq", (dir.path / "a.fseq").string(), "sequences");
    DrainCurls();
    CHECK(srv.Count("PATCH", "/api/file/sequences") == 4);
    REQUIRE(f->faileduploads.size() == 1);
    CHECK(f->IsUnreachable());
    REQUIRE(f->messages.size() == 1);
    CHECK_THAT(f->messages.front(), ContainsSubstring("Not responding"));
    // the next file isn't tried
    f->uploadFileV7("b.fseq", (dir.path / "b.fseq").string(), "sequences");
    DrainCurls();
    CHECK(srv.Count("PATCH", "/api/file/sequences") == 4);
    CHECK(f->faileduploads.size() == 2);
    CHECK(f->messages.size() == 1);
}

// FPP keeps connections open, and the chunks of one upload and later uploads should
// go out on the same connection rather than one connection per chunk.
TEST_CASE("FPP 7 uploads to one FPP share a kept-alive connection", "[fpp3][transfer][connection]") {
    TempDir dir;
    dir.Write("a.fseq", "aaaa");
    dir.Write("b.fseq", "bbbb");
    FppServer srv(true);
    auto f = MakeFpp(srv, 9);
    f->uploadFileV7("a.fseq", (dir.path / "a.fseq").string(), "sequences");
    DrainCurls();
    f->uploadFileV7("b.fseq", (dir.path / "b.fseq").string(), "sequences");
    DrainCurls();
    INFO(srv.All());
    auto up = srv.Sent("PATCH", "/api/file/sequences");
    REQUIRE(up.size() == 2);
    CHECK(up[0].connection == up[1].connection);
    CHECK(f->faileduploads.empty());
}

// An FPP that answers a chunk with an error before reading its body leaves the rest of
// the body on the connection. Anything sent on it afterwards would be stored as part of
// that chunk, so the connection must never be used again.
TEST_CASE("FPP 7 upload never reuses the connection of a chunk FPP rejected early", "[fpp3][transfer][connection]") {
    TempDir dir;
    const std::string a(4096, 'a');
    const std::string b(4096, 'b');
    dir.Write("a.fseq", a);
    dir.Write("b.fseq", b);
    FppServer srv(true);
    srv.FailEarly("PATCH", "/api/file/sequences", 404);
    auto f = MakeFpp(srv, 9);
    f->uploadFileV7("a.fseq", (dir.path / "a.fseq").string(), "sequences");
    DrainCurls();
    f->uploadFileV7("b.fseq", (dir.path / "b.fseq").string(), "sequences");
    DrainCurls();
    INFO(srv.All());
    auto all = srv.Requests();
    REQUIRE(all.size() == 3);
    REQUIRE(all[0].answeredEarly);
    CHECK(all[1].connection != all[0].connection);
    CHECK(all[2].connection != all[0].connection);
    auto up = srv.Sent("PATCH", "/api/file/sequences");
    REQUIRE(up.size() == 3);
    CHECK(up[1].body == a);
    CHECK(up[2].body == b);
    CHECK(f->faileduploads.empty());
}

TEST_CASE("The sequence and media checks don't hand their connection to the upload", "[fpp3][transfer][connection]") {
    TempDir dir;
    dir.Write("a.fseq", "abc");
    dir.Write("song.mp3", "0123456789");
    FppServer srv(true);
    auto f = MakeFpp(srv, 10);

    f->PrefetchSequenceMeta((dir.path / "a.fseq").string());
    DrainCurls();
    CHECK(f->_prefetchedMetaRC == 404);
    f->uploadFileV7("a.fseq", (dir.path / "a.fseq").string(), "sequences");
    DrainCurls();

    std::string base;
    f->CheckUploadMedia((dir.path / "song.mp3").string(), base);
    DrainCurls();

    INFO(srv.All());
    auto seqMeta = srv.Sent("GET", "/api/sequence/a.fseq/meta");
    auto seqUp = srv.Sent("PATCH", "/api/file/sequences");
    auto mediaMeta = srv.Sent("GET", "/api/media/song.mp3/meta");
    auto mediaUp = srv.Sent("PATCH", "/api/file/music");
    REQUIRE(seqMeta.size() == 1);
    REQUIRE(seqUp.size() == 1);
    REQUIRE(mediaMeta.size() == 1);
    REQUIRE(mediaUp.size() == 1);
    CHECK(seqUp[0].connection != seqMeta[0].connection);
    CHECK(mediaUp[0].connection != mediaMeta[0].connection);
    CHECK(mediaUp[0].body == "0123456789");
}

// The chunks are pumped by whoever runs CurlManager next (the app's idle handler), so
// an FPP destroyed mid-upload must finish the transfer itself rather than leave the
// callbacks holding a dangling pointer to it.
TEST_CASE("FPP 7 upload in flight when the FPP is destroyed completes first", "[fpp3][transfer]") {
    TempDir dir;
    dir.Write("bg.png", "0123456789");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    bool ownerAlive = true;
    int lateProgress = 0;
    f->setProgress({ [&](int) { if (!ownerAlive) ++lateProgress; }, [] { return false; }, [] {} });
    f->uploadFileV7("bg.png", (dir.path / "bg.png").string(), "virtualdisplay_assets");
    ownerAlive = false;
    f.reset();
    CHECK(srv.Count("PATCH", "/api/file/virtualdisplay_assets") == 1);
    CHECK(lateProgress == 0);
    CHECK_FALSE(CurlManager::INSTANCE.processCurls());
}

TEST_CASE("FPP 7 upload of a missing file reports it", "[fpp3][transfer]") {
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->uploadFileV7("x.fseq", "/nonexistent/dir/x.fseq", "sequences");
    CHECK(srv.Requests().empty());
    CHECK(f->faileduploads.front() == "x.fseq");
    CHECK_THAT(f->messages.back(), ContainsSubstring("Could not open source file"));
}

TEST_CASE("FPP 7 upload goes through the proxy", "[fpp3][transfer]") {
    TempDir dir;
    dir.Write("a.fseq", "abc");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->ipAddress = "198.51.100.2";
    f->_fppProxy = srv.Address();
    f->uploadFileV7("a.fseq", (dir.path / "a.fseq").string(), "sequences");
    DrainCurls();
    CHECK(srv.Count("PATCH", "/proxy/198.51.100.2/api/file/sequences") == 1);
}

// uploadFile only queues the transfer, so everything curl writes to (including its error
// buffer) must outlive the call.
TEST_CASE("Older upload POSTs the file then moves it into place", "[fpp3]") {
    TempDir dir;
    dir.Write("my seq.fseq", "SEQDATA");
    FppServer srv;
    srv.Get("/api/file/move/my%20seq.fseq", "ok");
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::GENIUS;
    f->username = "admin";
    f->password = "pw";
    f->uploadOrCopyFile("my seq.fseq", (dir.path / "my seq.fseq").string(), "sequences");
    DrainCurls();
    auto up = srv.Sent("POST", "/api/file/uploads/my%20seq.fseq");
    REQUIRE(up.size() == 1);
    CHECK(up[0].body == "SEQDATA");
    CHECK(srv.Has("GET", "/api/file/move/my%20seq.fseq"));
    CHECK(f->faileduploads.empty());
}

TEST_CASE("Older upload failure is reported", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "x");
    FppServer srv;
    srv.Post("/api/file/uploads/a.fseq", 403);
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::FALCONV4V5;
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    CHECK_FALSE(srv.Has("GET", "/api/file/move/a.fseq"));
    REQUIRE(f->faileduploads.size() == 1);
    CHECK_THAT(f->messages.back(), ContainsSubstring("Response Code: 403"));
}

TEST_CASE("ESPixelStick upload posts without a move", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    auto up = srv.Sent("POST", "/fpp?path=uploadFile&filename=a.fseq");
    REQUIRE(up.size() == 1);
    CHECK(up[0].body == "DATA");
    CHECK(srv.Count("GET", "/api/file/move/a.fseq") == 0);
}

namespace {

const std::string kSetTime = "/settime?newtime=";

int CountClocks(const FppServer& srv) {
    int n = 0;
    for (auto& r : srv.Requests()) {
        if (r.method == "GET" && r.path.rfind(kSetTime, 0) == 0) {
            n++;
        }
    }
    return n;
}

int CountPosts(const FppServer& srv) {
    int n = 0;
    for (auto& r : srv.Requests()) {
        if (r.method == "POST") {
            n++;
        }
    }
    return n;
}

// The request carries the time, so cover the seconds it may be sent in.
void DropClocks(FppServer& srv, int status, int timesPerSecond, int seconds) {
    long long const now = (long long)std::time(nullptr);
    for (int s = 0; s <= seconds; s++) {
        srv.FailEarly("GET", kSetTime + std::to_string(now + s), status, timesPerSecond);
    }
}

} // namespace

// The controller restarts by itself to convert a file, which can be at any time between two files.
TEST_CASE("ESPixelStick upload sets the controller clock before every file", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    dir.Write("b.fseq", "MORE");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    long long const before = (long long)std::time(nullptr);
    for (std::string const name : { "a.fseq", "b.fseq" }) {
        f->uploadFile(name, (dir.path / name).string());
        DrainCurls();
    }
    INFO(srv.All());
    auto const reqs = srv.Requests();
    REQUIRE(reqs.size() == 4);
    for (size_t i = 0; i < reqs.size(); i += 2) {
        REQUIRE(reqs[i].path.rfind(kSetTime, 0) == 0);
        long long const sent = std::strtoll(reqs[i].path.c_str() + kSetTime.size(), nullptr, 10);
        CHECK(sent >= before);
        CHECK(sent <= before + 60);
        CHECK(reqs[i + 1].method == "POST");
    }
    // the controller did not know the route here, and both files went all the same
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.fseq") == 1);
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=b.fseq") == 1);
    CHECK(f->faileduploads.empty());
}

TEST_CASE("ESPixelStick clock request is sent again, with the time it is then, when it gets no answer", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    FppServer srv;
    DropClocks(srv, -1, 1, 1);
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->retryDelaysMs = { 2100, 10, 10 };
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    INFO(srv.All());
    auto const reqs = srv.Requests();
    REQUIRE(reqs.size() == 3); // dropped once, then answered, then the file
    long long const first = std::strtoll(reqs[0].path.c_str() + kSetTime.size(), nullptr, 10);
    long long const second = std::strtoll(reqs[1].path.c_str() + kSetTime.size(), nullptr, 10);
    CHECK(second >= first + 2);
    CHECK(second <= first + 5);
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.fseq") == 1);
    CHECK_FALSE(f->IsUnreachable());
}

TEST_CASE("An ESPixelStick that never answers the clock request is skipped for the rest of the run", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    dir.Write("b.fseq", "MORE");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->canZipUpload = GENERATE(false, true);
    f->retryDelaysMs = { 10, 10 };
    SECTION("no answer") {
        DropClocks(srv, -1, 10, 3);
    }
    SECTION("an FPP proxy says there is no answer") {
        f->_fppProxy = srv.Address();
        f->ipAddress = "192.0.2.7";
        long long const now = (long long)std::time(nullptr);
        for (int s = 0; s <= 3; s++) {
            srv.Get("/proxy/192.0.2.7" + kSetTime + std::to_string(now + s), "", 503);
        }
    }
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    f->uploadFile("b.fseq", (dir.path / "b.fseq").string());
    DrainCurls();
    INFO(srv.All());
    CHECK(srv.Requests().size() == 3); // the request and its two retries, not again for the second file
    CHECK(CountPosts(srv) == 0);
    CHECK(f->IsUnreachable());
    CHECK(f->faileduploads.size() == 2);
    CHECK(f->messages.size() == 1); // one message says why
    CHECK_FALSE(std::filesystem::exists(dir.path / "a.fseq.raw"));
}

TEST_CASE("Cancel during the ESPixelStick clock request sends no file and is not a failure", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    FppServer srv;
    DropClocks(srv, -1, 10, 3);
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->canZipUpload = GENERATE(false, true);
    f->setProgress({ [](int) {}, [] { return true; }, [] {} });
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    INFO(srv.All());
    CHECK(CountClocks(srv) == 1);
    CHECK(CountPosts(srv) == 0);
    CHECK_FALSE(f->IsUnreachable());
    CHECK(f->faileduploads.empty());
    CHECK(f->messages.empty());
    CHECK_FALSE(std::filesystem::exists(dir.path / "a.fseq.raw"));
}

TEST_CASE("An ESPixelStick that doesn't answer doesn't hold up the next controller", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    FppServer off;
    FppServer on;
    DropClocks(off, -1, 10, 3);
    auto a = MakeFpp(off, 9);
    a->fppType = FPP_TYPE::ESPIXELSTICK;
    a->retryDelaysMs = { 1500 };
    auto b = MakeFpp(on, 9);
    b->fppType = FPP_TYPE::ESPIXELSTICK;
    a->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    b->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    bool aWaiting = false;
    for (int i = 0; i < 2000 && CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS); i++) {
        if (CountPosts(on) == 1 && !a->IsUnreachable()) {
            aWaiting = true;
        }
    }
    CHECK(aWaiting); // b got its file while a was still being asked
    CHECK(a->IsUnreachable());
    CHECK(b->faileduploads.empty());
}

TEST_CASE("ESPixelStick clock request that is answered with an error does not stop the upload", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    FppServer srv; // answers 404: firmware without the route
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    INFO(srv.All());
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.fseq") == 1);
    CHECK_FALSE(f->IsUnreachable());
    CHECK(f->faileduploads.empty());
}

TEST_CASE("ESPixelStick upload is sent again when it gets no answer", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    FppServer srv;
    srv.Drop("POST", "/fpp?path=uploadFile&filename=a.fseq");
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->retryDelaysMs = { 10, 10, 10 };
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    INFO(srv.All());
    auto up = srv.Sent("POST", "/fpp?path=uploadFile&filename=a.fseq");
    REQUIRE(up.size() == 2);
    CHECK(up[1].body == "DATA");
    CHECK(f->faileduploads.empty());
    CHECK(f->messages.empty());
}

TEST_CASE("ESPixelStick upload that never gets an answer is reported after the retries", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    FppServer srv;
    srv.Drop("POST", "/fpp?path=uploadFile&filename=a.fseq", 20);
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->retryDelaysMs = { 10, 10 };
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    INFO(srv.All());
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.fseq") == 3);
    REQUIRE(f->faileduploads.size() == 1);
    // it has gone away: said once, and nothing more is sent to it in this run
    CHECK(f->IsUnreachable());
    REQUIRE(f->messages.size() == 1);
    CHECK_THAT(f->messages.back(), ContainsSubstring("Not responding"));
    dir.Write("b.fseq", "MORE");
    f->uploadFile("b.fseq", (dir.path / "b.fseq").string());
    DrainCurls();
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=b.fseq") == 0);
    CHECK(f->faileduploads.size() == 2);
}

TEST_CASE("ESPixelStick sequence upload that gets no answer is sent again with its data", "[fpp3][transfer][sequence]") {
    int drops = GENERATE(0, 1, 2);
    int kind = GENERATE(0, 1, 2); // zstd as it is, uncompressed, zipped
    CAPTURE(drops, kind);
    TempDir dir;
    TempDir tmp;
    TmpDirOverride tmpOverride(tmp.path);
    auto path = WriteSeq(dir.path / "show.fseq", 2, FSEQFile::CompressionType::zstd, 60, 4);
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->ranges = "0-59";
    f->canUploadZstdFseq = kind == 0;
    f->canZipUpload = kind == 2;
    f->retryDelaysMs = { 10, 10, 10 };
    std::string const url = std::string("/fpp?path=uploadFile&filename=show.") + (kind == 2 ? "xlz" : "fseq");
    if (drops) {
        srv.Drop("POST", url, drops);
    }
    {
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
        REQUIRE(file);
        f->PrepareUploadSequence(file.get(), path, "", 2,
                                 kind == 0 ? FSEQFile::CompressionType::zstd : FSEQFile::CompressionType::none, true);
        std::vector<uint8_t> frame(60, 7);
        for (uint32_t fr = 0; fr < 4; fr++) {
            f->AddFrameToUpload(fr, frame.data());
        }
        f->FinalizeUploadSequence();
        DrainCurls();
    }
    INFO(srv.All());
    std::string all;
    for (auto& m : f->messages) {
        all += m + "\n";
    }
    INFO(all);
    auto up = srv.Sent("POST", url);
    REQUIRE(up.size() == (size_t)drops + 1);
    CHECK(up.back().body.size() > 32);
    CHECK(f->faileduploads.empty());
    CHECK_FALSE(f->IsUnreachable());
    // nothing is left behind once the last attempt has finished
    int left = 0;
    for (auto& e : std::filesystem::directory_iterator(tmp.path)) {
        (void)e;
        left++;
    }
    CHECK(left == 0);
}

TEST_CASE("ESPixelStick sequence upload that never gets an answer leaves no temporary file", "[fpp3][transfer][sequence]") {
    bool zip = GENERATE(false, true);
    CAPTURE(zip);
    TempDir dir;
    TempDir tmp;
    TmpDirOverride tmpOverride(tmp.path);
    auto path = WriteSeq(dir.path / "show.fseq", 2, FSEQFile::CompressionType::zstd, 60, 4);
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->ranges = "0-59";
    f->canZipUpload = zip;
    f->retryDelaysMs = { 10 };
    std::string const url = std::string("/fpp?path=uploadFile&filename=show.") + (zip ? "xlz" : "fseq");
    srv.Drop("POST", url, 20);
    {
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
        REQUIRE(file);
        f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::none, true);
        std::vector<uint8_t> frame(60, 7);
        for (uint32_t fr = 0; fr < 4; fr++) {
            f->AddFrameToUpload(fr, frame.data());
        }
        f->FinalizeUploadSequence();
        DrainCurls();
    }
    INFO(srv.All());
    CHECK(srv.Count("POST", url) == 2); // no uncompressed zip is tried on a controller that is gone
    CHECK(f->faileduploads.size() == 1);
    CHECK(f->IsUnreachable());
    int left = 0;
    for (auto& e : std::filesystem::directory_iterator(tmp.path)) {
        (void)e;
        left++;
    }
    CHECK(left == 0);
}

TEST_CASE("ESPixelStick zip upload that gets no answer is sent again as the same zip", "[fpp3]") {
    TempDir dir;
    std::string payload(4000, 'z');
    dir.Write("a.fseq", payload);
    FppServer srv;
    srv.Drop("POST", "/fpp?path=uploadFile&filename=a.xlz");
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->canZipUpload = true;
    f->retryDelaysMs = { 10, 10, 10 };
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    INFO(srv.All());
    auto up = srv.Sent("POST", "/fpp?path=uploadFile&filename=a.xlz");
    REQUIRE(up.size() == 2);
    CHECK(up[1].body.rfind("PK", 0) == 0);
    CHECK(up[1].body.size() < 1000); // still deflated, not the stored form
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.fseq") == 0);
    CHECK(f->faileduploads.empty());
}

TEST_CASE("An HTTP error answer to an ESPixelStick upload is not sent again", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    FppServer srv;
    srv.Post("/fpp?path=uploadFile&filename=a.fseq", 500);
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->retryDelaysMs = { 10, 10, 10 };
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.fseq") == 1);
    REQUIRE(f->faileduploads.size() == 1);
}

TEST_CASE("Only an ESPixelStick is sent the clock", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "x");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::FALCONV4V5;
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    for (auto& r : srv.Requests()) {
        CHECK(r.path.rfind("/settime", 0) != 0);
    }
}

TEST_CASE("ESPixelStick zip upload retries uncompressed after a failure", "[fpp3]") {
    TempDir dir;
    std::string payload(4000, 'z');
    dir.Write("a.fseq", payload);
    FppServer srv;
    srv.Post("/fpp?path=uploadFile&filename=a.xlz", 500);
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->canZipUpload = true;
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    INFO(srv.All());
    auto up = srv.Sent("POST", "/fpp?path=uploadFile&filename=a.xlz");
    REQUIRE(up.size() == 2);
    CHECK(up[0].body.rfind("PK", 0) == 0);
    CHECK(up[1].body.rfind("PK", 0) == 0);
    // deflate shrinks a run of one byte; the retry is stored, so carries it whole
    CHECK(up[0].body.size() < payload.size());
    CHECK(up[1].body.size() > payload.size());
    CHECK_THAT(up[1].body, ContainsSubstring(payload));
    CHECK(f->faileduploads.size() == 1);
    CHECK_FALSE(std::filesystem::exists(dir.path / "a.fseq.raw"));
}

TEST_CASE("ESPixelStick sequence upload leaves no temporary file behind", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TempDir tmpDir;
    TmpDirOverride tmp(tmpDir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->canZipUpload = true;
    int posts = 0;
    size_t failures = 0;
    bool cancel = false;
    SECTION("sent") {
        posts = 1;
    }
    SECTION("rejected, sent again uncompressed and rejected again") {
        srv.Post("/fpp?path=uploadFile&filename=show.xlz", 500);
        posts = 2;
        failures = 1;
    }
    SECTION("the controller doesn't answer") {
        DropClocks(srv, -1, 10, 3);
        failures = 1;
    }
    SECTION("cancelled") {
        cancel = true;
    }
    CHECK_FALSE(f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::none, false));
    REQUIRE(f->NeedCustomSequence());
    std::vector<uint8_t> frame(60);
    for (uint32_t fr = 0; fr < 4; fr++) {
        f->AddFrameToUpload(fr, frame.data());
    }
    CHECK_FALSE(std::filesystem::is_empty(tmpDir.path));
    f->setProgress({ [](int) {}, [&] { return cancel; }, [] {} });
    f->FinalizeUploadSequence();
    DrainCurls();
    INFO(srv.All());
    CHECK(CountPosts(srv) == posts);
    CHECK(f->faileduploads.size() == failures);
    CHECK(std::filesystem::is_empty(tmpDir.path));
    CHECK(std::filesystem::exists(path));
}

TEST_CASE("ESPixelStick that converts compressed FSEQ files is sent a zstd file without a zip", "[fpp3]") {
    TempDir dir;
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->canZipUpload = true;
    f->canUploadZstdFseq = true;

    SECTION("a zstd file goes as it is") {
        auto path = WriteSeq(dir.path / "a.fseq", 2, FSEQFile::CompressionType::zstd);
        std::string payload = ReadAll(path);
        f->uploadFile("a.fseq", path);
        DrainCurls();
        INFO(srv.All());
        auto up = srv.Sent("POST", "/fpp?path=uploadFile&filename=a.fseq");
        REQUIRE(up.size() == 1);
        CHECK(up[0].body == payload);
        CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.xlz") == 0);
    }
    SECTION("any other file is zipped as before") {
        FSEQFile::CompressionType ct = FSEQFile::CompressionType::zstd;
        int version = 2;
        SECTION("V2 uncompressed") { ct = FSEQFile::CompressionType::none; }
        SECTION("V2 zlib") { ct = FSEQFile::CompressionType::zlib; }
        SECTION("V1") { version = 1; ct = FSEQFile::CompressionType::none; }
        auto path = WriteSeq(dir.path / "a.fseq", version, ct);
        f->uploadFile("a.fseq", path);
        DrainCurls();
        INFO(srv.All());
        auto up = srv.Sent("POST", "/fpp?path=uploadFile&filename=a.xlz");
        REQUIRE(up.size() == 1);
        CHECK(up[0].body.rfind("PK", 0) == 0);
        CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.fseq") == 0);
    }
    CHECK(f->faileduploads.empty());
    CHECK_FALSE(std::filesystem::exists(dir.path / "a.fseq.raw"));
}

TEST_CASE("ESPixelStick upload sends the file unzipped when the zip can't be made", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    // a directory where the zip would go makes zipOpen fail
    std::filesystem::create_directory(dir.path / "a.fseq.zip");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->canZipUpload = true;
    f->uploadFile("a.fseq", (dir.path / "a.fseq").string());
    DrainCurls();
    INFO(srv.All());
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=a.xlz") == 0);
    auto up = srv.Sent("POST", "/fpp?path=uploadFile&filename=a.fseq");
    REQUIRE(up.size() == 1);
    CHECK(up[0].body == "DATA");
    CHECK(f->faileduploads.empty());
    CHECK(ReadAll(dir.path / "a.fseq") == "DATA");
    CHECK_FALSE(std::filesystem::exists(dir.path / "a.fseq.raw"));
}

TEST_CASE("An upload of a file that can't be read fails without sending anything", "[fpp3]") {
    TempDir dir;
    dir.Write("a.fseq", "DATA");
    auto const path = dir.path / "a.fseq";
    std::filesystem::permissions(path, std::filesystem::perms::none);
    if (std::ifstream(path)) {
        SKIP("this user can read any file");
    }
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->canZipUpload = GENERATE(false, true);
    f->uploadFile("a.fseq", path.string());
    DrainCurls();
    std::filesystem::permissions(path, std::filesystem::perms::owner_all);
    INFO(srv.All());
    CHECK(srv.Requests().empty());
    CHECK(f->faileduploads.size() == 1);
    CHECK(f->messages.size() == 1);
    CHECK(ReadAll(path) == "DATA");
    CHECK_FALSE(std::filesystem::exists(dir.path / "a.fseq.raw"));
    CHECK_FALSE(std::filesystem::exists(dir.path / "a.fseq.zip"));
}

TEST_CASE("A copied FPP keeps what the controller can take", "[fpp3]") {
    FPP a("192.0.2.1", "", "");
    a.fppType = FPP_TYPE::ESPIXELSTICK;
    a.canZipUpload = true;
    a.canUploadZstdFseq = true;
    FPP b(a);
    CHECK(b.canZipUpload);
    CHECK(b.canUploadZstdFseq);
}

TEST_CASE("Media already on the FPP at the same size is not uploaded again", "[fpp3][transfer][media]") {
    TempDir dir;
    dir.Write("song.mp3", "0123456789");
    FppServer srv;
    srv.Get("/api/media/song.mp3/meta", R"({"format":{"size":"10"}})");
    auto f = MakeFpp(srv, 9);
    std::string base;
    CHECK_FALSE(f->CheckUploadMedia((dir.path / "song.mp3").string(), base));
    CHECK(base == "song.mp3");
    DrainCurls();
    CHECK_FALSE(srv.Has("PATCH", "/api/file/music"));

    srv.Get("/api/media/song.mp3/meta", R"({"format":{"size":"11"}})");
    f->CheckUploadMedia((dir.path / "song.mp3").string(), base);
    DrainCurls();
    CHECK(srv.Count("PATCH", "/api/file/music") == 1);
}

TEST_CASE("Video media goes to the videos folder and a missing file is reported", "[fpp3][transfer][media]") {
    TempDir dir;
    dir.Write("clip.mp4", "vid");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    std::string base;
    f->CheckUploadMedia((dir.path / "clip.mp4").string(), base);
    f->CheckUploadMedia((dir.path / "missing.mp3").string(), base);
    DrainCurls();
    CHECK(srv.Count("PATCH", "/api/file/videos") == 1);
    REQUIRE(f->faileduploads.size() == 1);
    CHECK(f->faileduploads.front() == "missing.mp3");
    CHECK_THAT(f->messages.back(), ContainsSubstring("Source file not found"));
}

TEST_CASE("Host specific media is preferred on FPP 6+", "[fpp3][transfer][media]") {
    TempDir dir;
    dir.Write("song.mp3", "generic");
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->hostName = "porch";
    std::string base;

    SECTION("same extension") {
        dir.Write("song-porch.mp3", "porch");
        f->CheckUploadMedia((dir.path / "song.mp3").string(), base);
        CHECK(base == "song-porch.mp3");
    }
    SECTION("another media extension") {
        dir.Write("song-porch.ogg", "porch");
        f->CheckUploadMedia((dir.path / "song.mp3").string(), base);
        CHECK(::Lower(base) == "song-porch.ogg"); // either case: the extension list has both and the file system may not care
    }
    SECTION("a folder named for the host") {
        std::filesystem::create_directories(dir.path / "porch");
        dir.Write("porch/song.mp3", "porch");
        f->CheckUploadMedia((dir.path / "song.mp3").string(), base);
        CHECK(base == "song.mp3");
    }
    SECTION("a host suffixed file in the host folder") {
        std::filesystem::create_directories(dir.path / "porch");
        dir.Write("porch/song-porch.wav", "porch");
        f->CheckUploadMedia((dir.path / "song.mp3").string(), base);
        CHECK(::Lower(base) == "song-porch.wav");
    }
    DrainCurls();
    auto up = srv.Sent("PATCH", "/api/file/music");
    REQUIRE(up.size() == 1);
    CHECK(up[0].body == "porch");
}

TEST_CASE("Sequence upload of a full zstd v2 file sends the original", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    REQUIRE(file);
    FppServer srv;
    auto f = MakeFpp(srv, 10);
    CHECK_FALSE(f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false));
    CHECK(f->WillUploadSequence());
    CHECK_FALSE(f->NeedCustomSequence());
    CHECK(f->GetUploadChannelCount() == 60);
    CHECK(f->GetUploadCompressionType() == FSEQFile::CompressionType::zstd);
    CHECK_FALSE(f->GetUploadSparse());
    CHECK(f->GetUploadFSEQVersion() == 2);
    CHECK(f->GetTempFile() == path);
    CHECK(f->sequences["show.fseq"].duration == 0.2f);
    CHECK_FALSE(f->FinalizeUploadSequence());
    DrainCurls();
    auto up = srv.Sent("PATCH", "/api/file/sequences");
    REQUIRE(up.size() == 1);
    CHECK(up[0].body == ReadAll(path));
    CHECK(std::filesystem::exists(path)); // the original is never deleted
    CHECK_FALSE(f->WillUploadSequence());
}

TEST_CASE("An upload that is not finished keeps the user's fseq", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TempDir tmpDir;
    TmpDirOverride tmp(tmpDir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    auto next = WriteSeq(dir.path / "next.fseq");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    std::unique_ptr<FSEQFile> nextFile(FSEQFile::openFSEQFile(next));
    FppServer srv;
    const bool sparse = GENERATE(false, true);
    CAPTURE(sparse);
    auto f = MakeFpp(srv, 9);
    f->ranges = "10-19";
    f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, sparse);
    REQUIRE(f->WillUploadSequence());
    REQUIRE(f->NeedCustomSequence() == sparse);
    SECTION("canceled") {
    }
    SECTION("its temp file is cleared") {
        if (!sparse) f->ClearTempFile(); // the copy is still open
    }
    SECTION("another sequence is prepared") {
        f->PrepareUploadSequence(nextFile.get(), next, "", 2, FSEQFile::CompressionType::zstd, sparse);
    }
    SECTION("its frames could not be read") {
        f->FailUploadSequence(FPP::DAMAGED_SEQUENCE);
        CHECK_FALSE(f->FinalizeUploadSequence());
        CHECK(f->faileduploads == std::list<std::string>{ "show.fseq" });
        REQUIRE(f->messages.size() == 1);
        CHECK(f->messages.front().find(FPP::DAMAGED_SEQUENCE) != std::string::npos);
        DrainCurls();
        CHECK(srv.Count("PATCH", "/api/file/sequences") == 0);
    }
    f.reset();
    CHECK(std::filesystem::exists(path));
    CHECK(std::filesystem::exists(next));
    CHECK(std::filesystem::is_empty(tmpDir.path));
}

TEST_CASE("Sequence upload is skipped when the FPP already has it", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    srv.GetJson("/api/sequence/show.fseq/meta", MetaFor(file.get()));
    auto f = MakeFpp(srv, 10);
    CHECK_FALSE(f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false));
    CHECK_FALSE(f->WillUploadSequence());

    SECTION("a different ID means a new render") {
        auto m = MetaFor(file.get());
        m["ID"] = "1";
        srv.GetJson("/api/sequence/show.fseq/meta", m);
        f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
        CHECK(f->WillUploadSequence());
    }
    SECTION("a different compression") {
        auto m = MetaFor(file.get(), 0);
        srv.GetJson("/api/sequence/show.fseq/meta", m);
        f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
        CHECK(f->WillUploadSequence());
    }
    SECTION("different frames or step time") {
        auto m = MetaFor(file.get());
        m["StepTime"] = 25;
        srv.GetJson("/api/sequence/show.fseq/meta", m);
        f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
        CHECK(f->WillUploadSequence());
    }
    SECTION("the FPP has a v1 file") {
        auto m = MetaFor(file.get());
        m["Version"] = "1.0";
        m.erase("CompressionType");
        srv.GetJson("/api/sequence/show.fseq/meta", m);
        f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
        CHECK(f->WillUploadSequence());
    }
    SECTION("the FPP copy is sparse") {
        auto m = MetaFor(file.get());
        m["Ranges"] = R"([{"Start":0,"Length":30}])"_json;
        srv.GetJson("/api/sequence/show.fseq/meta", m);
        f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
        CHECK(f->WillUploadSequence());
    }
}

TEST_CASE("Sequence upload uses a prefetched meta answer", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    srv.GetJson("/api/sequence/show.fseq/meta", MetaFor(file.get()));
    auto f = MakeFpp(srv, 10);
    f->PrefetchSequenceMeta(path);
    DrainCurls();
    CHECK(f->_prefetchedMetaRC == 200);
    int before = srv.Count("GET", "/api/sequence/show.fseq/meta");
    f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
    CHECK(srv.Count("GET", "/api/sequence/show.fseq/meta") == before);
    CHECK_FALSE(f->WillUploadSequence());
    CHECK(f->_prefetchedMetaName.empty());

    // other device types have no meta to fetch
    auto g = MakeFpp(srv, 10);
    g->fppType = FPP_TYPE::GENIUS;
    g->PrefetchSequenceMeta(path);
    CHECK(g->_prefetchedMetaName.empty());
}

TEST_CASE("Sequence upload asks again when the prefetch got no answer", "[fpp3][transfer][sequence][resilience]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    srv.GetJson("/api/sequence/show.fseq/meta", MetaFor(file.get()));
    srv.Drop("GET", "/api/sequence/show.fseq/meta", 1);
    auto f = MakeFpp(srv, 10);
    f->PrefetchSequenceMeta(path);
    DrainCurls();
    CHECK(f->_prefetchedMetaRC == 0);
    f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
    CHECK(srv.Count("GET", "/api/sequence/show.fseq/meta") == 2);
    // the copy there is current, so nothing is sent
    CHECK_FALSE(f->WillUploadSequence());
    CHECK(f->faileduploads.empty());
}

TEST_CASE("Sequence upload to an unreachable FPP is not built", "[fpp3][transfer][sequence][resilience]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    auto f = MakeFpp(srv, 10);
    f->MarkUnreachable("GET http://test/", "Connection timed out");
    f->PrefetchSequenceMeta(path);
    CHECK_FALSE(f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, true));
    CHECK_FALSE(f->WillUploadSequence());
    REQUIRE(f->faileduploads.size() == 1);
    CHECK(f->faileduploads.front() == "show.fseq");
    CHECK(srv.Requests().empty());

    SECTION("nor when the FPP stops answering during the meta check") {
        auto g = MakeFpp(srv, 10);
        srv.Drop("GET", "/api/sequence/show.fseq/meta", 100);
        CHECK_FALSE(g->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, true));
        CHECK_FALSE(g->WillUploadSequence());
        CHECK(g->faileduploads.size() == 1);
        CHECK(g->IsUnreachable());
    }
}

TEST_CASE("ESPixelStick that converts compressed FSEQ files gets a sparse zstd sequence", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq", 2, FSEQFile::CompressionType::zstd, 60, 3);
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::ESPIXELSTICK;
    f->ranges = "10-19,40";
    f->canZipUpload = true;
    f->canUploadZstdFseq = true;
    // what FPP Connect asks for when the controller lists zstd under fseqCompression
    CHECK_FALSE(f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, true));
    REQUIRE(f->WillUploadSequence());
    REQUIRE(f->NeedCustomSequence());
    CHECK(f->GetUploadCompressionType() == FSEQFile::CompressionType::zstd);
    CHECK(f->GetUploadSparse());
    std::vector<uint8_t> frame(60);
    for (uint32_t fr = 0; fr < 3; fr++) {
        for (uint32_t c = 0; c < 60; c++) frame[c] = (uint8_t)(fr * 10 + c);
        f->AddFrameToUpload(fr, frame.data());
    }
    f->FinalizeUploadSequence();
    DrainCurls();
    INFO(srv.All());
    // the file itself, not a zip of it
    CHECK(srv.Count("POST", "/fpp?path=uploadFile&filename=show.xlz") == 0);
    auto up = srv.Sent("POST", "/fpp?path=uploadFile&filename=show.fseq");
    REQUIRE(up.size() == 1);
    REQUIRE(up[0].body.size() > 32);
    CHECK(up[0].body.rfind("PSEQ", 0) == 0);
    // byte 20 of an FSEQ V2 header: the compression type in its low four bits, 1 is zstd
    CHECK((static_cast<uint8_t>(up[0].body[20]) & 0x0F) == 1);
    dir.Write("got.fseq", up[0].body);
    std::unique_ptr<FSEQFile> got(FSEQFile::openFSEQFile((dir.path / "got.fseq").string()));
    REQUIRE(got);
    CHECK(got->getNumFrames() == 3);
}

TEST_CASE("Sparse sequence upload builds a copy with this controller's channels", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq", 2, FSEQFile::CompressionType::zstd, 60, 3);
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->model = "BeagleBone Black";
    f->ranges = "10-19,40";
    CHECK_FALSE(f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, true));
    REQUIRE(f->NeedCustomSequence());
    CHECK(f->GetUploadChannelCount() == 14); // 10-19 and 40-43
    CHECK(f->GetUploadCompressionType() == FSEQFile::CompressionType::zstd);
    CHECK(f->GetUploadSparse());
    CHECK(f->GetUploadFSEQVersion() == 2);
    std::string temp = f->GetTempFile();
    CHECK(std::filesystem::path(temp).parent_path() == std::filesystem::path(dir.path));
    std::vector<uint8_t> frame(60);
    for (uint32_t fr = 0; fr < 3; fr++) {
        for (uint32_t c = 0; c < 60; c++) frame[c] = (uint8_t)(fr * 10 + c);
        f->AddFrameToUpload(fr, frame.data());
    }
    f->FinalizeUploadSequence();
    DrainCurls();
    CHECK_FALSE(std::filesystem::exists(temp)); // the copy is removed once sent
    auto up = srv.Sent("PATCH", "/api/file/sequences");
    REQUIRE(up.size() == 1);
    dir.Write("got.fseq", up[0].body);
    std::unique_ptr<FSEQFile> got(FSEQFile::openFSEQFile((dir.path / "got.fseq").string()));
    REQUIRE(got);
    auto* v2 = dynamic_cast<V2FSEQFile*>(got.get());
    REQUIRE(v2 != nullptr);
    CHECK(v2->m_sparseRanges == std::vector<std::pair<uint32_t, uint32_t>>{ { 10, 10 }, { 40, 4 } });
    CHECK(got->getNumFrames() == 3);

    SECTION("the same ranges already on the FPP are not sent again") {
        auto m = MetaFor(file.get());
        m["Ranges"] = R"([{"Start":10,"Length":10},{"Start":40,"Length":4}])"_json;
        srv.GetJson("/api/sequence/show.fseq/meta", m);
        auto g = MakeFpp(srv, 9);
        g->ranges = "10-19,40";
        g->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, true);
        CHECK_FALSE(g->WillUploadSequence());
    }
}

TEST_CASE("Sequence upload of a v1 file and an effect sequence", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    FppServer srv;
    SECTION("v1 to a v1 upload is sent as is") {
        auto path = WriteSeq(dir.path / "old.fseq", 1, FSEQFile::CompressionType::none);
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
        auto f = MakeFpp(srv, 9);
        f->PrepareUploadSequence(file.get(), path, "", 1, FSEQFile::CompressionType::none, false);
        CHECK(f->WillUploadSequence());
        CHECK_FALSE(f->NeedCustomSequence());
        f->FinalizeUploadSequence();
        DrainCurls();
        CHECK(srv.Count("PATCH", "/api/file/sequences") == 1);
    }
    SECTION("an effect sequence goes to the effects folder") {
        auto path = WriteSeq(dir.path / "fx.eseq", 2, FSEQFile::CompressionType::zstd, 60, 2, 50, true);
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
        auto f = MakeFpp(srv, 9);
        f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
        f->FinalizeUploadSequence();
        DrainCurls();
        CHECK(srv.Count("PATCH", "/api/file/effects") == 1);
    }
    SECTION("an .eseq is not added to the playlist") {
        auto path = WriteSeq(dir.path / "fx.eseq", 2, FSEQFile::CompressionType::zstd, 60, 2, 50, true);
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
        auto f = MakeFpp(srv, 9);
        f->PrepareUploadSequence(file.get(), path, "", 2, FSEQFile::CompressionType::zstd, false);
        f->FinalizeUploadSequence();
        auto seqPath = WriteSeq(dir.path / "show.fseq");
        std::unique_ptr<FSEQFile> seq(FSEQFile::openFSEQFile(seqPath));
        f->PrepareUploadSequence(seq.get(), seqPath, "", 2, FSEQFile::CompressionType::zstd, false);
        f->FinalizeUploadSequence();
        DrainCurls();
        CHECK(f->sequences.count("fx.eseq") == 0);
        CHECK(f->sequences.count("show.fseq") == 1);
        f->UploadPlaylist("Main");
        auto main = srv.LastJson("POST", "/api/playlist/Main")["mainPlaylist"];
        REQUIRE(main.size() == 1);
        CHECK(main[0]["sequenceName"] == "show.fseq");
    }
    SECTION("an effect sequence that touches none of the controller's channels needs no file") {
        auto path = WriteSeq(dir.path / "fx.fseq", 2, FSEQFile::CompressionType::zstd, 60, 2, 50, true);
        {
            // give the source sparse ranges so the effect's channels are known
            std::unique_ptr<FSEQFile> src(FSEQFile::createFSEQFile((dir.path / "fx2.fseq").string(), 2, FSEQFile::CompressionType::zstd, -99));
            src->setChannelCount(60);
            src->setStepTime(50);
            src->setNumFrames(1);
            FSEQFile::VariableHeader h;
            h.code[0] = 'e';
            h.code[1] = 'S';
            h.data = { 'x', 0 };
            src->addVariableHeader(h);
            dynamic_cast<V2FSEQFile*>(src.get())->m_sparseRanges = { { 0, 6 } };
            src->writeHeader();
            std::vector<uint8_t> fr(6, 1);
            src->addFrame(0, fr.data());
            src->finalize();
        }
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile((dir.path / "fx2.fseq").string()));
        auto f = MakeFpp(srv, 9);
        f->ranges = "30-39";
        CHECK_FALSE(f->PrepareUploadSequence(file.get(), (dir.path / "fx2.fseq").string(), "", 2, FSEQFile::CompressionType::zstd, true));
        CHECK_FALSE(f->WillUploadSequence());
        CHECK(f->GetUploadNoChannels());
        CHECK(f->GetTempFile().empty());

        SECTION("the next prepare clears the skip") {
            f->ranges = "0-9";
            f->PrepareUploadSequence(file.get(), (dir.path / "fx2.fseq").string(), "", 2, FSEQFile::CompressionType::zstd, true);
            CHECK(f->WillUploadSequence());
            CHECK_FALSE(f->GetUploadNoChannels());
        }
        (void)path;
    }
}

// For a non-FPP the copy is left for the controller's own handler (Falcon/Experience) to send.
TEST_CASE("Sequence upload to a non FPP builds an uncompressed copy for its handler", "[fpp3]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    srv.Get("/api/file/move/show.fseq", "ok");
    auto f = MakeFpp(srv, 9);
    f->fppType = FPP_TYPE::GENIUS;
    f->PrepareUploadSequence(file.get(), path, "media.mp3", 2, FSEQFile::CompressionType::none, false);
    REQUIRE(f->NeedCustomSequence());
    CHECK(f->sequences["show.fseq"].media.empty()); // only an FPP is sent media
    std::vector<uint8_t> frame(60, 7);
    for (uint32_t fr = 0; fr < 4; fr++) f->AddFrameToUpload(fr, frame.data());
    CHECK_FALSE(f->FinalizeUploadSequence());
    DrainCurls();
    INFO(srv.All());
    CHECK(srv.Count("POST", "/api/file/uploads/show.fseq") == 0);
    REQUIRE_FALSE(f->GetTempFile().empty());
    std::unique_ptr<FSEQFile> copy(FSEQFile::openFSEQFile(f->GetTempFile()));
    REQUIRE(copy);
    CHECK(copy->getNumFrames() == 4);
    copy.reset();
    const std::string temp = f->GetTempFile();
    f->ClearTempFile(); // once it has been sent
    CHECK(f->GetTempFile().empty());
    CHECK_FALSE(std::filesystem::exists(temp));
    CHECK(std::filesystem::exists(path));
}

TEST_CASE("Sequence upload with media checks the media too", "[fpp3][transfer][sequence]") {
    TempDir dir;
    TmpDirOverride tmp(dir.path);
    auto path = WriteSeq(dir.path / "show.fseq");
    dir.Write("show.mp3", "audio");
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    FppServer srv;
    auto f = MakeFpp(srv, 9);
    f->PrepareUploadSequence(file.get(), path, (dir.path / "show.mp3").string(), 2, FSEQFile::CompressionType::zstd, false);
    CHECK(f->sequences["show.fseq"].media == "show.mp3");
    f->FinalizeUploadSequence();
    DrainCurls();
    CHECK(srv.Has("GET", "/api/media/show.mp3/meta"));
    CHECK(srv.Count("PATCH", "/api/file/music") == 1);
    CHECK(srv.Count("PATCH", "/api/file/sequences") == 1);
}

#endif
