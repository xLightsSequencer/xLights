#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <list>

#include "models/Model.h"
#include "models/ModelGroup.h"
#include "models/ModelManager.h"
#include "render/EffectLayer.h"
#include "render/Element.h"
#include "render/FSEQFile.h"
#include "render/FSEQFileIO.h"
#include "render/HeadlessRenderContext.h"
#include "render/SequenceData.h"
#include "render/SequenceElements.h"
#include "support/TempDir.h"

#include <pugixml.hpp>
#include <zstd.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace {
using Ranges = std::vector<std::pair<uint32_t, uint32_t>>;

struct IOFixture {
    HeadlessRenderContext ctx;
    SequenceElements& se;
    IOFixture() : se(ctx.GetSequenceElements()) {
        se.SetViewsManager(&ctx._sequenceViewManager);
    }
    Model* AddModel(const std::string& xml) {
        pugi::xml_document doc;
        REQUIRE(doc.load_string(xml.c_str()));
        Model* m = ctx.AllModels.createAndAddModel(doc.first_child(), 100, 100);
        REQUIRE(m != nullptr);
        return m;
    }
    Model* Line(const std::string& name, int nodes, int startChannel) {
        return AddModel("<model name=\"" + name + "\" DisplayAs=\"Single Line\" NumStrings=\"1\" NodesPerString=\"" + std::to_string(nodes) +
                        "\" StringType=\"RGB Nodes\" StartChannel=\"" + std::to_string(startChannel) + "\"/>");
    }
    void Row(const std::string& name) {
        se.AddElement(name, "model", true, false, true, false, false)->AddEffectLayer();
    }
};

const FSEQFile::VariableHeader* Find(const FSEQFile& f, char a, char b) {
    for (const auto& h : f.getVariableHeaders()) {
        if (h.code[0] == a && h.code[1] == b) return &h;
    }
    return nullptr;
}

// Frames of noise, which can't be compressed, but each is the one before it with its
// pieces in other places, as when a pattern moves over the props.
void FillRepeating(SequenceData& sd) {
    constexpr unsigned PIECE = 4096;
    const unsigned pieces = sd.NumChannels() / PIECE;
    uint32_t seed = 1;
    for (unsigned ch = 0; ch < sd.NumChannels(); ++ch) {
        seed = seed * 1664525u + 1013904223u;
        sd[0][ch] = (uint8_t)(seed >> 24);
    }
    for (unsigned fr = 1; fr < sd.NumFrames(); ++fr) {
        std::memcpy(&sd[fr][0], &sd[fr - 1][0], sd.NumChannels());
        for (unsigned i = 0; i < pieces; ++i) {
            std::memcpy(&sd[fr][i * PIECE], &sd[fr - 1][(i * 7 % pieces) * PIECE], PIECE);
        }
    }
}

// The compressed blocks of a zstd file, and the same frames compressed with nothing
// set but the level.
struct Blocks {
    std::vector<std::vector<uint8_t>> written, plain;
};
Blocks ReadBlocks(const std::string& path, SequenceData& sd, int level) {
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(path));
    REQUIRE(file);
    auto* v2 = dynamic_cast<V2FSEQFile*>(file.get());
    REQUIRE(v2);
    Blocks b;
    std::ifstream in(path, std::ios::binary);
    for (size_t i = 0; i + 1 < v2->m_frameOffsets.size(); ++i) {
        const auto [first, offset] = v2->m_frameOffsets[i];
        const auto [next, end] = v2->m_frameOffsets[i + 1];
        std::vector<uint8_t> comp(end - offset);
        in.seekg((std::streamoff)offset);
        REQUIRE(in.read(reinterpret_cast<char*>(comp.data()), (std::streamsize)comp.size()));
        b.written.push_back(comp);

        std::vector<uint8_t> raw;
        for (uint32_t fr = first; fr < std::min(next, (uint32_t)sd.NumFrames()); ++fr) {
            raw.insert(raw.end(), &sd[fr][0], &sd[fr][0] + sd.NumChannels());
        }
        comp.resize(ZSTD_compressBound(raw.size()));
        // The first block is made to be read fast.
        const size_t n = ZSTD_compress(comp.data(), comp.size(), raw.data(), raw.size(), i == 0 ? -5 : level);
        REQUIRE_FALSE(ZSTD_isError(n));
        comp.resize(n);
        b.plain.push_back(comp);
    }
    REQUIRE(b.written.size() >= 3);
    return b;
}
} // namespace

TEST_CASE("FSEQFileIO sparse ranges merge adjacent models and expand groups", "[seq2][fseqio]") {
    IOFixture f;
    f.Line("A", 10, 1);   // channels 0..29
    f.Line("C", 10, 31);  // channels 30..59, touching A
    f.Line("B", 5, 101);  // channels 100..114
    f.Line("D", 4, 201);  // channels 200..211, only reached through the group
    f.AddModel("<modelGroup name=\"G\" models=\"B,D\"/>");
    f.ctx.AllModels.RecalcStartChannels();
    f.Row("A");
    f.Row("C");
    f.Row("G");
    f.se.AddElement("Beats", "timing", true, false, true, false, false);
    f.Row("NotInLayout");

    auto r = FSEQFileIO::ComputeSparseRanges(f.se, f.ctx);
    CHECK(r == Ranges{ { 0, 60 }, { 100, 15 }, { 200, 12 } });
}

TEST_CASE("FSEQFileIO overlapping models collapse into one range", "[seq2][fseqio]") {
    IOFixture f;
    f.Line("Big", 20, 1);   // 0..59
    f.Line("Inner", 5, 10); // 9..23, inside Big
    f.Line("Same", 2, 1);   // same start as Big but shorter
    f.ctx.AllModels.RecalcStartChannels();
    f.Row("Inner");
    f.Row("Same");
    f.Row("Big");
    CHECK(FSEQFileIO::ComputeSparseRanges(f.se, f.ctx) == Ranges{ { 0, 60 } });

    IOFixture empty;
    CHECK(FSEQFileIO::ComputeSparseRanges(empty.se, empty.ctx).empty());
}

TEST_CASE("FSEQFileIO Write stores sparse ranges and FPP command headers", "[seq2][fseqio]") {
    TempDir td;
    IOFixture f;
    f.Line("A", 4, 1);   // 0..11
    f.Line("B", 2, 21);  // 20..25
    f.ctx.AllModels.RecalcStartChannels();
    f.Row("A");
    f.Row("B");

    auto* cmds = dynamic_cast<TimingElement*>(f.se.AddElement("Cmds", "timing", true, false, true, false, false));
    cmds->SetSubType("FPP Commands");
    auto* cl = cmds->AddEffectLayer();
    cl->AddEffect(0, "Lights On", "", "", 100, 200, 0, false);
    cl->AddEffect(0, "Lights On", "", "", 400, 500, 0, false);
    cl->AddEffect(0, "Fog", "", "", 600, 700, 0, false);
    cl->AddEffect(0, "", "", "", 800, 900, 0, false);

    auto* fx = dynamic_cast<TimingElement*>(f.se.AddElement("Fx", "timing", true, false, true, false, false));
    fx->SetSubType("FPP Effects");
    fx->AddEffectLayer()->AddEffect(0, "Sparkle", "", "", 0, 50, 0, false);

    auto* blank = dynamic_cast<TimingElement*>(f.se.AddElement("Blank", "timing", true, false, true, false, false));
    blank->SetSubType("FPP Commands");
    blank->AddEffectLayer()->AddEffect(0, "", "", "", 0, 50, 0, false);

    SequenceData sd;
    sd.init(30, 20, 50);
    for (unsigned fr = 0; fr < 20; ++fr)
        for (unsigned c = 0; c < 30; ++c) sd[fr][c] = (uint8_t)(fr + c + 1);

    auto p = td.File("io.fseq");
    REQUIRE(FSEQFileIO::Write(p, sd, &f.se, &f.ctx));
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(p));
    REQUIRE(file);
    auto* v2 = dynamic_cast<V2FSEQFile*>(file.get());
    REQUIRE(v2);
    CHECK(v2->m_sparseRanges == Ranges{ { 0, 12 }, { 20, 6 } });

    // the data written covers only the model channels
    std::unique_ptr<FSEQFile::FrameData> fd(file->getFrame(3));
    REQUIRE(fd);
    std::vector<uint8_t> buf(32, 0);
    REQUIRE(fd->readFrame(buf.data(), 32));
    CHECK(buf[0] == 4);
    CHECK(buf[11] == 15);
    CHECK(buf[12] == 0);
    CHECK(buf[20] == 24);

    const auto* fc = Find(*file, 'F', 'C');
    REQUIRE(fc != nullptr);
    const auto& d = fc->data;
    REQUIRE(d.size() >= 6);
    CHECK(d[0] == 1);
    uint32_t count = 0;
    std::memcpy(&count, &d[1], 4);
    CHECK(count == 2); // "Fog" and "Lights On"; the unlabelled mark is dropped
    CHECK(d[5] == 0);  // empty instance list
    // first command (map order) is "Fog" with one range, frames 12..14
    CHECK(std::string(reinterpret_cast<const char*>(&d[6])) == "Fog");
    size_t pos = 6 + 4;
    uint32_t n = 0, s = 0, e = 0;
    std::memcpy(&n, &d[pos], 4);
    std::memcpy(&s, &d[pos + 4], 4);
    std::memcpy(&e, &d[pos + 8], 4);
    CHECK(n == 1);
    CHECK(s == 12);
    CHECK(e == 14);
    pos += 12;
    CHECK(std::string(reinterpret_cast<const char*>(&d[pos])) == "Lights On");
    pos += 10;
    std::memcpy(&n, &d[pos], 4);
    CHECK(n == 2);
    CHECK(d.size() == pos + 4 + 2 * 8);

    const auto* fe = Find(*file, 'F', 'E');
    REQUIRE(fe != nullptr);
    std::memcpy(&count, &fe->data[1], 4);
    CHECK(count == 1);

    int fcCount = 0;
    for (const auto& h : file->getVariableHeaders()) {
        if (h.code[0] == 'F' && h.code[1] == 'C') ++fcCount;
    }
    CHECK(fcCount == 1); // the all-blank command track writes nothing
}

TEST_CASE("FSEQFileIO Write without sparse or for v1 keeps every channel", "[seq2][fseqio]") {
    TempDir td;
    IOFixture f;
    f.Line("A", 2, 1);
    f.ctx.AllModels.RecalcStartChannels();
    f.Row("A");
    SequenceData sd;
    sd.init(16, 3, 50);
    sd[1][15] = 77;

    FSEQFileIO::WriteOptions o;
    o.sparse = false;
    auto p = td.File("dense.fseq");
    REQUIRE(FSEQFileIO::Write(p, sd, &f.se, &f.ctx, o));
    std::unique_ptr<FSEQFile> a(FSEQFile::openFSEQFile(p));
    REQUIRE(a);
    CHECK(dynamic_cast<V2FSEQFile*>(a.get())->m_sparseRanges.empty());
    std::unique_ptr<FSEQFile::FrameData> fd(a->getFrame(1));
    std::vector<uint8_t> buf(16, 0);
    REQUIRE(fd->readFrame(buf.data(), 16));
    CHECK(buf[15] == 77);

    o.sparse = true;
    o.version = 1;
    o.compression = FSEQFile::CompressionType::none;
    auto q = td.File("v1.fseq");
    REQUIRE(FSEQFileIO::Write(q, sd, &f.se, &f.ctx, o));
    std::unique_ptr<FSEQFile> b(FSEQFile::openFSEQFile(q));
    REQUIRE(b);
    CHECK(b->getVersionMajor() == 1);
    CHECK(b->getChannelCount() == 16);
}

TEST_CASE("FSEQFileIO WriteModel writes only that model's channels", "[seq2][fseqio]") {
    TempDir td;
    IOFixture f;
    Model* a = f.Line("A", 4, 1);   // 0..11
    f.Line("B", 2, 21);             // 20..25
    f.Line("C", 3, 41);             // 40..48
    Model* g = f.AddModel("<modelGroup name=\"G\" models=\"A,C\"/>");
    f.ctx.AllModels.RecalcStartChannels();

    CHECK(FSEQFileIO::ComputeModelSparseRanges(a) == Ranges{ { 0, 12 } });
    CHECK(FSEQFileIO::ComputeModelSparseRanges(g) == Ranges{ { 0, 12 }, { 40, 9 } });
    CHECK(FSEQFileIO::ComputeModelSparseRanges(nullptr).empty());

    SequenceData sd;
    sd.init(52, 20, 25);
    for (unsigned fr = 0; fr < 20; ++fr)
        for (unsigned ch = 0; ch < 52; ++ch) sd[fr][ch] = (uint8_t)(fr + ch + 1);

    auto readFrame = [](FSEQFile& file, uint32_t frame) {
        std::vector<uint8_t> buf(52, 0);
        std::unique_ptr<FSEQFile::FrameData> fd(file.getFrame(frame));
        REQUIRE(fd);
        REQUIRE(fd->readFrame(buf.data(), (uint32_t)buf.size()));
        return buf;
    };

    SECTION("single model, whole sequence, with media") {
        auto p = td.File("a.fseq");
        REQUIRE(FSEQFileIO::WriteModel(p, sd, a, 0, UINT32_MAX, "song.mp3"));
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(p));
        REQUIRE(file);
        auto* v2 = dynamic_cast<V2FSEQFile*>(file.get());
        REQUIRE(v2);
        CHECK(v2->m_sparseRanges == Ranges{ { 0, 12 } });
        CHECK(file->getNumFrames() == 20);
        CHECK(file->getStepTime() == 25);
        CHECK(file->getChannelCount() == 12);
        REQUIRE(Find(*file, 'm', 'f') != nullptr);
        CHECK(std::string(reinterpret_cast<const char*>(Find(*file, 'm', 'f')->data.data())) == "song.mp3");
        CHECK(Find(*file, 'e', 'S') == nullptr);
        auto buf = readFrame(*file, 5);
        CHECK(buf[0] == 6);
        CHECK(buf[11] == 17);
        CHECK(buf[12] == 0);
        CHECK(buf[20] == 0); // model B is not in the file
    }

    SECTION("group with a frame window keeps absolute channels") {
        auto p = td.File("g.fseq");
        REQUIRE(FSEQFileIO::WriteModel(p, sd, g, 4, 10));
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(p));
        REQUIRE(file);
        auto* v2 = dynamic_cast<V2FSEQFile*>(file.get());
        REQUIRE(v2);
        CHECK(v2->m_sparseRanges == Ranges{ { 0, 12 }, { 40, 9 } });
        CHECK(file->getNumFrames() == 6);
        CHECK(Find(*file, 'm', 'f') == nullptr);
        auto buf = readFrame(*file, 0); // source frame 4
        CHECK(buf[0] == 5);
        CHECK(buf[20] == 0);
        CHECK(buf[40] == 45);
        CHECK(buf[48] == 53);
        CHECK(buf[49] == 0);
    }

    SECTION("model outside the data or an empty window fails") {
        Model* farModel = f.Line("Far", 2, 1001);
        f.ctx.AllModels.RecalcStartChannels();
        CHECK_FALSE(FSEQFileIO::WriteModel(td.File("far.fseq"), sd, farModel));
        CHECK_FALSE(FSEQFileIO::WriteModel(td.File("empty.fseq"), sd, a, 10, 10));
        CHECK_FALSE(FSEQFileIO::WriteModel(td.File("null.fseq"), sd, nullptr));
    }
}

TEST_CASE("FSEQFileIO Write finds what repeats from one very large frame to the next", "[seq2][fseqio]") {
    if (std::thread::hardware_concurrency() < 2) SKIP("one core compresses the blocks as a stream");
    TempDir td;
    // The smallest frame this is for, which shows a difference at level 2 only, and one bigger
    // than the 2 MB zstd looks back by itself.
    const unsigned channels = GENERATE(1024 * 1024, 3000000);
    CAPTURE(channels);
    SequenceData sd;
    sd.init(channels, 22, 25);
    FillRepeating(sd);
    FSEQFileIO::WriteOptions o;
    o.compressionLevel = GENERATE(3, 2, 8); // the desktop, the default of the iPad, the last level this is for
    CAPTURE(o.compressionLevel);
    const auto p = td.File("large.fseq");
    REQUIRE(FSEQFileIO::Write(p, sd, nullptr, nullptr, o));

    const Blocks b = ReadBlocks(p, sd, o.compressionLevel);
    CHECK((b.written.front() == b.plain.front()));
    for (size_t i = 1; i + 1 < b.written.size(); ++i) {
        INFO("block " << i);
        // two frames or more in the space of little more than one
        CHECK(b.written[i].size() < channels * 11ull / 10);
    }
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(p));
    REQUIRE(file);
    std::vector<uint8_t> got(channels);
    for (unsigned fr : { 21u, 12u, 13u, 0u, 1u, 9u, 10u, 11u, 20u }) { // also from the middle
        INFO("frame " << fr);
        std::unique_ptr<FSEQFile::FrameData> fd(file->getFrame(fr));
        REQUIRE(fd);
        REQUIRE(fd->readFrame(got.data(), channels));
        CHECK(std::memcmp(got.data(), &sd[fr][0], channels) == 0);
    }
    CHECK_FALSE(file->readFailed());
}

TEST_CASE("FSEQ zstd blocks never need a reader to look back more than 8 MB", "[seq2][fseqio]") {
    if (std::thread::hardware_concurrency() < 2) SKIP("one core compresses the blocks as a stream");
    TempDir td;
    const auto p = td.File("window.fseq");
    const unsigned channels = 1024 * 1024;
    SequenceData sd;
    sd.init(channels, 30, 25);
    FillRepeating(sd);
    {
        std::unique_ptr<FSEQFile> file(FSEQFile::createFSEQFile(p, 2, FSEQFile::CompressionType::zstd, 2));
        auto* v2 = dynamic_cast<V2FSEQFile*>(file.get());
        REQUIRE(v2);
        v2->m_longWindow = true;
        file->enableMinorVersionFeatures(3);
        file->setChannelCount((int)channels);
        file->setStepTime(25);
        file->setNumFrames(40000); // so many that a block holds 10 frames; the first 30 are enough here
        file->writeHeader();
        for (unsigned fr = 0; fr < sd.NumFrames(); ++fr) file->addFrame(fr, &sd[fr][0]);
        file->finalize();
        REQUIRE(file->close());
    }
    const Blocks b = ReadBlocks(p, sd, 2);
    REQUIRE(b.written.size() == 3);
    std::unique_ptr<ZSTD_DCtx, size_t (*)(ZSTD_DCtx*)> dctx(ZSTD_createDCtx(), ZSTD_freeDCtx);
    ZSTD_DCtx_setParameter(dctx.get(), ZSTD_d_windowLogMax, 23); // 8 MB
    std::vector<uint8_t> got(channels);
    for (unsigned block = 1; block < 3; ++block) {
        CHECK(b.written[block].size() < channels * 11ull / 10);
        ZSTD_inBuffer in{ b.written[block].data(), b.written[block].size(), 0 };
        // frame by frame, as a player does: zstd doesn't look at the limit when it can
        // decompress everything at once
        for (unsigned fr = block * 10; fr < block * 10 + 10; ++fr) {
            INFO("frame " << fr);
            ZSTD_outBuffer out{ got.data(), got.size(), 0 };
            size_t rc = 1;
            while (out.pos < out.size && in.pos < in.size && !ZSTD_isError(rc)) {
                rc = ZSTD_decompressStream(dctx.get(), &out, &in);
            }
            REQUIRE_FALSE(ZSTD_isError(rc));
            REQUIRE(std::memcmp(got.data(), &sd[fr][0], channels) == 0);
        }
        ZSTD_DCtx_reset(dctx.get(), ZSTD_reset_session_only);
    }
}

TEST_CASE("FSEQ zstd blocks of ordinary shows and of uploads look back as far as zstd does by itself", "[seq2][fseqio]") {
    if (std::thread::hardware_concurrency() < 2) SKIP("one core compresses the blocks as a stream");
    TempDir td;
    const auto p = td.File("same.fseq");
    SequenceData sd;
    SECTION("a saved file with frames just below 1 MB") {
        sd.init(1024 * 1024 - 4, 22, 25);
        FillRepeating(sd);
        REQUIRE(FSEQFileIO::Write(p, sd, nullptr, nullptr, FSEQFileIO::WriteOptions()));
        const Blocks b = ReadBlocks(p, sd, 3);
        CHECK((b.written == b.plain));
    }
    SECTION("a level at which zstd looks back 4 MB by itself") {
        sd.init(3000000, 22, 25);
        FillRepeating(sd);
        FSEQFileIO::WriteOptions o;
        o.compressionLevel = 9;
        REQUIRE(FSEQFileIO::Write(p, sd, nullptr, nullptr, o));
        const Blocks b = ReadBlocks(p, sd, 9);
        CHECK((b.written == b.plain));
    }
    SECTION("a file made for a controller, whatever the size of its frames") {
        sd.init(3000000, 22, 25);
        FillRepeating(sd);
        std::unique_ptr<FSEQFile> file(FSEQFile::createFSEQFile(p, 2, FSEQFile::CompressionType::zstd, 2));
        REQUIRE(file);
        file->enableMinorVersionFeatures(3);
        file->setChannelCount((int)sd.NumChannels());
        file->setStepTime(25);
        file->setNumFrames(sd.NumFrames());
        file->writeHeader();
        for (unsigned fr = 0; fr < sd.NumFrames(); ++fr) file->addFrame(fr, &sd[fr][0]);
        file->finalize();
        REQUIRE(file->close());
        const Blocks b = ReadBlocks(p, sd, 2);
        CHECK((b.written == b.plain));
    }
}

TEST_CASE("FSEQFileIO Write replaces a file only with a complete one", "[seq2][fseqio]") {
    TempDir td;
    IOFixture f;
    f.Line("A", 4, 1);
    f.ctx.AllModels.RecalcStartChannels();
    const std::string path = td.File("a.fseq");
    FSEQFileIO::WriteOptions o;
    o.version = GENERATE(1, 2);
    CAPTURE(o.version);
    const auto write = [&](uint8_t value, const std::string& to) {
        SequenceData sd;
        sd.init(12, 20, 25);
        for (unsigned fr = 0; fr < 20; ++fr)
            for (unsigned ch = 0; ch < 12; ++ch) sd[fr][ch] = value;
        return FSEQFileIO::Write(to, sd, &f.se, &f.ctx, o);
    };
    const auto value = [](const std::string& from) {
        std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(from));
        REQUIRE(file);
        std::vector<uint8_t> buf(12, 0);
        std::unique_ptr<FSEQFile::FrameData> fd(file->getFrame(7));
        REQUIRE(fd);
        REQUIRE(fd->readFrame(buf.data(), (uint32_t)buf.size()));
        return (int)buf[3];
    };
    const auto files = [&] {
        return std::distance(std::filesystem::directory_iterator(td.path), std::filesystem::directory_iterator());
    };
    REQUIRE(write(10, path));
    CHECK(value(path) == 10);
    CHECK(files() == 1);

    SECTION("an existing file") {
        REQUIRE(write(20, path));
        CHECK(value(path) == 20);
        CHECK(files() == 1);
    }
    SECTION("nothing to write") {
        o.startFrame = 20;
        CHECK_FALSE(write(20, path));
        CHECK(value(path) == 10);
        CHECK(files() == 1);
    }
#ifndef _WIN32
    SECTION("the file behind a link") {
        const std::string link = td.File("link.fseq");
        std::filesystem::create_symlink(path, link);
        REQUIRE(write(20, link));
        CHECK(std::filesystem::is_symlink(link));
        CHECK(value(path) == 20);
    }
    SECTION("its permissions stay") {
        const auto perms = std::filesystem::perms::owner_read | std::filesystem::perms::owner_write;
        std::filesystem::permissions(path, perms);
        REQUIRE(write(20, path));
        CHECK(std::filesystem::status(path).permissions() == perms);
    }
#endif
}

#ifdef __linux__
TEST_CASE("A full drive is reported by the FSEQ writer", "[seq2][fseqio]") {
    const int version = GENERATE(1, 2);
    const auto compression = version == 1 ? FSEQFile::CompressionType::none : GENERATE(FSEQFile::CompressionType::none, FSEQFile::CompressionType::zstd);
    CAPTURE(version, (int)compression);
    std::unique_ptr<FSEQFile> file(FSEQFile::createFSEQFile("/dev/full", version, compression));
    REQUIRE(file);
    file->setChannelCount(12);
    file->setNumFrames(20);
    file->setStepTime(25);
    file->writeHeader();
    const std::vector<uint8_t> frame(12, 1);
    for (uint32_t i = 0; i < 20; ++i) file->addFrame(i, frame.data());
    file->finalize();
    CHECK(file->writeFailed());
    CHECK_FALSE(file->close());
}

TEST_CASE("A file that failed can be closed while compressed blocks are still waiting", "[seq2][fseqio]") {
    constexpr uint32_t channels = 40000, frames = 500; // two in each block
    std::vector<uint8_t> frame(channels);
    uint32_t seed = 1;
    for (auto& c : frame) c = (uint8_t)((seed = seed * 1664525u + 1013904223u) >> 28); // compresses, but slowly
    for (int run = 0; run < 5; ++run) {
        std::unique_ptr<FSEQFile> file(FSEQFile::createFSEQFile("/dev/full", 2, FSEQFile::CompressionType::zstd, 19));
        REQUIRE(file);
        file->setChannelCount(channels);
        file->setNumFrames(frames);
        file->setStepTime(25);
        file->writeHeader();
        for (uint32_t i = 0; i < frames && !file->writeFailed(); ++i) {
            frame[i % channels] ^= 1;
            file->addFrame(i, frame.data());
        }
        file->finalize();
        CHECK_FALSE(file->close());
        // Without a file, a late write ends up here
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        CHECK(file->getMemoryBuffer().empty());
    }
}

TEST_CASE("A new file that is cut off is removed when it was written in place", "[seq2][fseqio]") {
    TempDir td;
    SequenceData sd;
    sd.init(12, 20, 25);
    const auto [name, fits] = GENERATE(std::pair{ std::string(240, 'a'), false }, std::pair{ std::string("a"), true });
    const std::string path = td.File(name + ".fseq"); // the long name leaves no room for a temporary one
    CAPTURE(fits);
    REQUIRE(FSEQFileIO::Write(path, sd, nullptr, nullptr));
    REQUIRE(std::filesystem::remove(path));

    FSEQFileIO::WriteOptions nothing;
    nothing.startFrame = 20;
    CHECK_FALSE(FSEQFileIO::Write(path, sd, nullptr, nullptr, nothing));
    CHECK(std::filesystem::is_empty(td.path));
}
#endif
