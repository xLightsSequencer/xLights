#include <catch2/catch_test_macros.hpp>

#include "render/FSEQFile.h"
#include "render/FSEQFileIO.h"
#include "render/SequenceData.h"
#include "support/TempDir.h"
#include "utils/Base64.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#ifdef USE_MMAP_BLOCKS
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace {
uint8_t Pat(unsigned f, unsigned c) {
    return (uint8_t)((f * 17 + c * 5 + 1) & 0xFF);
}

void Fill(SequenceData& sd) {
    for (unsigned f = 0; f < sd.NumFrames(); ++f) {
        for (unsigned c = 0; c < sd.NumChannels(); ++c) {
            sd[f][c] = Pat(f, c);
        }
    }
}
}

TEST_CASE("SequenceData default state", "[sequence][seqdata]") {
    SequenceData sd;
    CHECK(sd.NumChannels() == 0);
    CHECK(sd.NumFrames() == 0);
    CHECK(sd.FrameTime() == 50);
    CHECK(sd.TotalTime() == 0);
    CHECK_FALSE(sd.IsValidData());
    CHECK_FALSE(sd.OK(0, 0));
}

TEST_CASE("SequenceData init rounds channels up to a multiple of four", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(10, 5, 25);
    CHECK(sd.NumChannels() == 12);
    CHECK(sd.NumFrames() == 5);
    CHECK(sd.FrameTime() == 25);
    CHECK(sd.TotalTime() == 125);
    CHECK(sd.IsValidData());
}

TEST_CASE("SequenceData init can keep the exact channel count", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(10, 5, 25, false);
    CHECK(sd.NumChannels() == 10);
    sd.init(12, 5, 25);
    CHECK(sd.NumChannels() == 12);
    sd.init(1, 1, 50);
    CHECK(sd.NumChannels() == 4);
}

TEST_CASE("SequenceData frames start zeroed and hold independent data", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(16, 6, 50);
    for (unsigned f = 0; f < 6; ++f) {
        for (unsigned c = 0; c < 16; ++c) {
            CHECK(sd[f][c] == 0);
        }
    }
    Fill(sd);
    for (unsigned f = 0; f < 6; ++f) {
        for (unsigned c = 0; c < 16; ++c) {
            REQUIRE(sd[f][c] == Pat(f, c));
        }
    }
}

TEST_CASE("SequenceData const access mirrors mutable access", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(8, 3, 50);
    sd[1][5] = 99;
    const SequenceData& csd = sd;
    CHECK(*csd[1][5] == 99);
    CHECK(*csd[1][4] == 0);
}

TEST_CASE("SequenceData OK checks frame and channel bounds", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(8, 3, 50);
    CHECK(sd.OK(0, 0));
    CHECK(sd.OK(2, 7));
    CHECK_FALSE(sd.OK(3, 0));
    CHECK_FALSE(sd.OK(0, 8));
}

TEST_CASE("SequenceData out of range reads are safe and zero", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(8, 3, 50);
    Fill(sd);
    const SequenceData& csd = sd;
    CHECK(*csd[3][0] == 0);
    CHECK(*csd[1000][3] == 0);
    CHECK(*csd[1][8] == 0);
    CHECK(*csd[1][100000] == 0);
    CHECK(*csd[0xFFFFFFFFu][0] == 0);
}

TEST_CASE("SequenceData Zero clears a whole frame", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(8, 3, 50);
    Fill(sd);
    sd[1].Zero();
    for (unsigned c = 0; c < 8; ++c) {
        CHECK(sd[1][c] == 0);
        CHECK(sd[0][c] == Pat(0, c));
        CHECK(sd[2][c] == Pat(2, c));
    }
}

TEST_CASE("SequenceData Zero range clears only that range and ignores bad ranges", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(16, 2, 50);
    Fill(sd);
    sd[0].Zero(4, 4);
    for (unsigned c = 0; c < 16; ++c) {
        if (c >= 4 && c < 8) {
            CHECK(sd[0][c] == 0);
        } else {
            CHECK(sd[0][c] == Pat(0, c));
        }
    }
    sd[1].Zero(10, 0);
    sd[1].Zero(16, 1);
    sd[1].Zero(14, 5);
    sd[1].Zero(100, 100);
    for (unsigned c = 0; c < 16; ++c) {
        CHECK(sd[1][c] == Pat(1, c));
    }
    sd[1].Zero(12, 4);
    CHECK(sd[1][12] == 0);
    CHECK(sd[1][15] == 0);
}

TEST_CASE("SequenceData re-init discards previous contents", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(8, 4, 50);
    Fill(sd);
    sd.init(8, 4, 50);
    for (unsigned f = 0; f < 4; ++f) {
        for (unsigned c = 0; c < 8; ++c) {
            CHECK(sd[f][c] == 0);
        }
    }
}

TEST_CASE("SequenceData init with no frames or no channels releases the data", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(8, 4, 50);
    REQUIRE(sd.IsValidData());
    sd.init(8, 0, 50);
    CHECK_FALSE(sd.IsValidData());
    CHECK(sd.NumFrames() == 0);
    sd.init(8, 4, 50);
    REQUIRE(sd.IsValidData());
    sd.init(0, 4, 50);
    CHECK_FALSE(sd.IsValidData());
    CHECK(sd.TotalTime() == 200);
}

#ifdef USE_MMAP_BLOCKS
namespace {
int OpenFds() {
    const int top = std::min(getdtablesize(), 65536);
    int n = 0;
    for (int fd = 0; fd < top; ++fd) {
        n += fcntl(fd, F_GETFD) != -1;
    }
    return n;
}

bool AllZero(SequenceData& sd) {
    for (unsigned f = 0; f < sd.NumFrames(); ++f) {
        for (unsigned c = 0; c < sd.NumChannels(); ++c) {
            if (sd[f][c] != 0) {
                return false;
            }
        }
    }
    return true;
}

bool AllPat(SequenceData& sd) {
    for (unsigned f = 0; f < sd.NumFrames(); ++f) {
        for (unsigned c = 0; c < sd.NumChannels(); ++c) {
            if (sd[f][c] != Pat(f, c)) {
                return false;
            }
        }
    }
    return true;
}
}

TEST_CASE("SequenceData swaps file-backed frames for zeroed storage in place", "[sequence][seqdata]") {
    struct Restore {
        ~Restore() {
            SequenceData::SetFileBackedForTesting(false);
            SequenceData::SetBlockSizeLimitForTesting(0);
            SequenceData::FailTempFilesForTesting(-1, -1);
        }
    } restore;
    SequenceData sd;

    SECTION("memory-backed frames are left for the caller") {
        sd.init(16, 6, 50);
        Fill(sd);
        CHECK_FALSE(sd.ZeroFileBackedBlocks());
        CHECK(sd[2][3] == Pat(2, 3));
    }
    SECTION("no data") {
        CHECK_FALSE(sd.ZeroFileBackedBlocks());
    }
    SECTION("file-backed frames read zero at the same address and stay writable") {
        SequenceData::SetFileBackedForTesting(true);
        sd.init(5000, 40, 50);
        Fill(sd);
        unsigned char* const first = &sd[0][0];
        unsigned char* const last = &sd[39][4999];
        REQUIRE(sd.ZeroFileBackedBlocks());
        CHECK(&sd[0][0] == first);
        CHECK(&sd[39][4999] == last);
        bool allZero = true;
        for (unsigned f = 0; f < sd.NumFrames(); ++f) {
            for (unsigned c = 0; c < sd.NumChannels(); ++c) {
                allZero &= sd[f][c] == 0;
            }
        }
        CHECK(allZero);
        Fill(sd);
        CHECK(sd[39][4999] == Pat(39, 4999));
        CHECK(sd.ZeroFileBackedBlocks());
        CHECK(sd[39][4999] == 0);
    }
    SECTION("every block of a multi-block sequence is swapped") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetBlockSizeLimitForTesting(3 * 5000); // 14 blocks
        sd.init(5000, 40, 50);
        REQUIRE(sd.NumFrames() == 40);
        Fill(sd);
        std::vector<unsigned char*> addrs;
        for (unsigned f = 0; f < sd.NumFrames(); ++f) {
            addrs.push_back(&sd[f][0]);
        }
        const auto swaps = SequenceData::fileBackedSwaps.load();
        REQUIRE(sd.ZeroFileBackedBlocks());
        CHECK(SequenceData::fileBackedSwaps.load() == swaps + 1);
        for (unsigned f = 0; f < sd.NumFrames(); ++f) {
            CHECK(&sd[f][0] == addrs[f]);
        }
        CHECK(AllZero(sd));
        Fill(sd);
        CHECK(AllPat(sd));
    }
    SECTION("no temporary file for a later block leaves every block as it was") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetBlockSizeLimitForTesting(3 * 5000);
        sd.init(5000, 40, 50);
        Fill(sd);
        const int fds = OpenFds();
        const auto swaps = SequenceData::fileBackedSwaps.load();
        SequenceData::FailTempFilesForTesting(2, -1);
        CHECK_FALSE(sd.ZeroFileBackedBlocks());
        SequenceData::FailTempFilesForTesting(-1, -1);
        CHECK(OpenFds() == fds);
        CHECK(SequenceData::fileBackedSwaps.load() == swaps);
        CHECK(AllPat(sd));
        // still file-backed, so the next clear can swap
        CHECK(sd.ZeroFileBackedBlocks());
        CHECK(AllZero(sd));
    }
    SECTION("a block that cannot be remapped becomes zeroed memory") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetBlockSizeLimitForTesting(3 * 5000);
        const int fds = OpenFds();
        sd.init(5000, 40, 50);
        Fill(sd);
        unsigned char* const last = &sd[39][4999];
        SequenceData::FailTempFilesForTesting(-1, 1);
        CHECK_FALSE(sd.ZeroFileBackedBlocks());
        SequenceData::FailTempFilesForTesting(-1, -1);
        CHECK(OpenFds() == fds + 1); // the one block still file-backed
        CHECK(&sd[39][4999] == last);
        CHECK(AllZero(sd));
        Fill(sd);
        CHECK(AllPat(sd));
        // one block is plain memory now, so the caller clears from here on
        CHECK_FALSE(sd.ZeroFileBackedBlocks());
        CHECK(AllPat(sd));
        sd.init(0, 0, 50);
        CHECK(OpenFds() == fds);
    }
}
#endif

#ifdef __APPLE__
TEST_CASE("WriteFrame stores exactly the bytes it is given", "[sequence][seqdata]") {
    struct Restore {
        ~Restore() {
            SequenceData::SetFileBackedForTesting(false);
            SequenceData::SetBlockSizeLimitForTesting(0);
            SequenceData::FailTempFilesForTesting(-1, -1);
            SequenceData::FailDirectWritesForTesting(-1);
        }
    } restore;
    constexpr size_t PAGE = SequenceData::DIRECT_WRITE_PAGE;
    constexpr unsigned CHANNELS = 5 * PAGE + 1236; // frames start all over a page
    constexpr unsigned FRAMES = 7;
    SequenceData sd;

    // Writes one span over a filled sequence and checks every byte of it.
    auto writeSpan = [&](unsigned frame, size_t start, size_t len) {
        Fill(sd);
        std::vector<unsigned char> memory(CHANNELS + PAGE);
        unsigned char* src = memory.data();
        src += ((uintptr_t)&sd[frame][0] - (uintptr_t)src) % PAGE;
        for (size_t i = 0; i < len; ++i) {
            src[start + i] = (unsigned char)(i * 7 + 3);
        }
        sd.WriteFrame(frame, start, src + start, len);
        size_t wrong = 0;
        for (unsigned f = 0; f < FRAMES; ++f) {
            for (unsigned c = 0; c < CHANNELS; ++c) {
                const bool inside = f == frame && c >= start && c < start + len;
                wrong += sd[f][c] != (inside ? (unsigned char)((c - start) * 7 + 3) : Pat(f, c));
            }
        }
        return wrong;
    };

    SECTION("file-backed, at every kind of page edge") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetBlockSizeLimitForTesting(3 * CHANNELS); // 3 frames a block
        sd.init(CHANNELS, FRAMES, 50);
        REQUIRE(sd.NumChannels() == CHANNELS);
        REQUIRE(sd.PrefersDirectWrites());
        const int fds = OpenFds();
        for (unsigned frame : { 0u, 1u, 2u, 3u, FRAMES - 1 }) {
            const size_t toPage = (PAGE - frame % 3 * CHANNELS % PAGE) % PAGE; // in the file
            for (size_t start : { (size_t)0, toPage, toPage + 1, toPage + PAGE - 1 }) {
                for (size_t len : { (size_t)0, (size_t)100, PAGE - 1, PAGE, PAGE + 1, 3 * PAGE, CHANNELS - start }) {
                    INFO("frame " << frame << " start " << start << " len " << len);
                    const size_t head = (toPage + PAGE - start % PAGE) % PAGE;
                    const auto writes = SequenceData::directWrites.load();
                    CHECK(writeSpan(frame, start, len) == 0);
                    CHECK(SequenceData::directWrites.load() - writes == (len >= head + PAGE ? 1 : 0));
                }
            }
        }
        CHECK(OpenFds() == fds);
    }
    SECTION("memory-backed") {
        sd.init(CHANNELS, FRAMES, 50);
        const auto writes = SequenceData::directWrites.load();
        CHECK(writeSpan(2, 10, 3 * PAGE) == 0);
        CHECK(SequenceData::directWrites.load() == writes);
    }
    SECTION("the write fails") {
        SequenceData::SetFileBackedForTesting(true);
        sd.init(CHANNELS, FRAMES, 50);
        const int fds = OpenFds();
        SequenceData::FailDirectWritesForTesting(0);
        const auto writes = SequenceData::directWrites.load();
        CHECK(writeSpan(2, 10, 3 * PAGE) == 0);
        CHECK(SequenceData::directWrites.load() == writes);
        CHECK(OpenFds() == fds);
    }
    SECTION("a block that became plain memory") {
        SequenceData::SetFileBackedForTesting(true);
        sd.init(CHANNELS, FRAMES, 50);
        SequenceData::FailTempFilesForTesting(-1, 0);
        CHECK_FALSE(sd.ZeroFileBackedBlocks());
        SequenceData::FailTempFilesForTesting(-1, -1);
        const auto writes = SequenceData::directWrites.load();
        CHECK(writeSpan(2, 10, 3 * PAGE) == 0);
        CHECK(SequenceData::directWrites.load() == writes);
    }
    SECTION("only a sequence too big for memory prefers it") {
        SequenceData::SetFileBackedForTesting(true);
        sd.init(CHANNELS, FRAMES, 50);
        SequenceData::SetFileBackedForTesting(false); // the blocks stay file-backed
        CHECK_FALSE(sd.PrefersDirectWrites());
    }
    SECTION("a span outside the frame is ignored") {
        SequenceData::SetFileBackedForTesting(true);
        sd.init(CHANNELS, FRAMES, 50);
        Fill(sd);
        const std::vector<unsigned char> src(2 * PAGE, 0xEE);
        sd.WriteFrame(FRAMES, 0, src.data(), src.size());
        sd.WriteFrame(1, CHANNELS - 10, src.data(), 11);
        CHECK(AllPat(sd));
    }
}
#endif

#ifdef __APPLE__
// Races with the writers on purpose; what it reads is not used.
__attribute__((no_sanitize("thread"))) static void TouchFrame(const unsigned char* data, size_t len) {
    for (size_t c = 0; c < len; c += SequenceData::DIRECT_WRITE_PAGE / 4) {
        (void)*(const volatile unsigned char*)(data + c);
    }
}

TEST_CASE("WriteFrame is seen by threads reading the frames as it writes", "[sequence][seqdata]") {
    struct Restore {
        ~Restore() { SequenceData::SetFileBackedForTesting(false); }
    } restore;
    SequenceData::SetFileBackedForTesting(true);
    constexpr size_t PAGE = SequenceData::DIRECT_WRITE_PAGE;
    constexpr unsigned ROWS = 3;
    constexpr unsigned ROW = 6 * PAGE + 700; // rows and frames meet in the middle of pages
    constexpr unsigned FRAMES = 60;
    SequenceData sd;
    sd.init(ROWS * ROW, FRAMES, 50);
    REQUIRE(sd.NumChannels() == ROWS * ROW);
    for (int round = 0; round < 10; ++round) {
        REQUIRE(sd.ZeroFileBackedBlocks()); // empty files again
        std::atomic<bool> writing{ true };
        const auto writes = SequenceData::directWrites.load();
        std::vector<std::thread> readers;
        for (unsigned r = 0; r < 3; ++r) {
            readers.emplace_back([&, r] {
                for (unsigned f = r * 20; writing; f = (f + 1) % FRAMES) {
                    TouchFrame(&sd[f][0], ROWS * ROW);
                }
            });
        }
        std::vector<std::thread> writers;
        for (unsigned row = 0; row < ROWS; ++row) {
            writers.emplace_back([&, row] {
                std::vector<unsigned char> memory(ROWS * ROW + PAGE);
                for (unsigned f = 0; f < FRAMES; ++f) {
                    unsigned char* src = memory.data();
                    src += ((uintptr_t)&sd[f][0] - (uintptr_t)src) % PAGE;
                    for (unsigned c = row * ROW; c < (row + 1) * ROW; ++c) {
                        src[c] = Pat(f + round, c);
                    }
                    sd.WriteFrame(f, row * ROW, src + row * ROW, ROW);
                }
            });
        }
        for (auto& t : writers) {
            t.join();
        }
        writing = false;
        for (auto& t : readers) {
            t.join();
        }
        size_t wrong = 0;
        for (unsigned f = 0; f < FRAMES; ++f) {
            for (unsigned c = 0; c < ROWS * ROW; ++c) {
                wrong += sd[f][c] != Pat(f + round, c);
            }
        }
        INFO("round " << round);
        CHECK(wrong == 0);
        CHECK(SequenceData::directWrites.load() - writes == ROWS * FRAMES);
    }
}
#endif

TEST_CASE("SequenceData Cleanup invalidates the data", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(8, 4, 50);
    sd.Cleanup();
    CHECK_FALSE(sd.IsValidData());
}

TEST_CASE("SequenceData holds a multi megabyte sequence", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(30000, 200, 25);
    REQUIRE(sd.IsValidData());
    sd[0][0] = 1;
    sd[199][29999] = 2;
    sd[100][15000] = 3;
    CHECK(sd[0][0] == 1);
    CHECK(sd[199][29999] == 2);
    CHECK(sd[100][15000] == 3);
    CHECK(sd[100][14999] == 0);
    CHECK(sd.TotalTime() == 5000);
}

TEST_CASE("SequenceData time arithmetic scales with frame time", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(4, 1200, 20);
    CHECK(sd.TotalTime() == 24000);
    sd.init(4, 1200, 33);
    CHECK(sd.TotalTime() == 39600);
}

TEST_CASE("SequenceData base64 encoding groups bytes by channel", "[sequence][seqdata]") {
    SequenceData sd;
    sd.init(2, 3, 50, false);
    REQUIRE(sd.NumChannels() == 2);
    for (unsigned f = 0; f < 3; ++f) {
        sd[f][0] = (uint8_t)(10 + f);
        sd[f][1] = (uint8_t)(20 + f);
    }
    auto bytes = Base64::Decode(sd.base64_encode());
    REQUIRE(bytes.size() == 6);
    CHECK(bytes == std::vector<uint8_t>{ 10, 11, 12, 20, 21, 22 });
}

TEST_CASE("SequenceData base64 encoding of empty data is empty", "[sequence][seqdata]") {
    SequenceData sd;
    CHECK(sd.base64_encode().empty());
}

TEST_CASE("FSEQFileIO ReadFrames loads a matching fseq and blanks the frames otherwise", "[sequence][seqdata][fseqio]") {
    TempDir td;
    SequenceData src;
    src.init(8, 4, 50);
    for (unsigned f = 0; f < 4; ++f) {
        for (unsigned c = 0; c < 8; ++c) {
            src[f][c] = (unsigned char)(f * 8 + c + 1);
        }
    }
    const auto p = td.File("a.fseq");
    REQUIRE(FSEQFileIO::Write(p, src, nullptr, nullptr));

    // More channels than the file: the rest are zeroed, whatever was there.
    SequenceData dst;
    dst.init(12, 4, 50);
    dst[2][10] = 99;
    const auto before = dst.Version();
    REQUIRE(FSEQFileIO::ReadFrames(p, dst));
    CHECK(dst.Version() != before);
    CHECK(dst[2][0] == 17);
    CHECK(dst[3][7] == 32);
    CHECK(dst[2][10] == 0);

    CHECK_FALSE(FSEQFileIO::ReadFrames(td.File("missing.fseq"), dst));
    CHECK(dst[2][0] == 0);

    SequenceData longer;
    longer.init(8, 5, 50);
    longer[0][0] = 7;
    CHECK_FALSE(FSEQFileIO::ReadFrames(p, longer));
    CHECK(longer[0][0] == 0);
    SequenceData slower;
    slower.init(8, 4, 25);
    CHECK_FALSE(FSEQFileIO::ReadFrames(p, slower));
}

TEST_CASE("FSEQFileIO Write rejects bad input", "[sequence][seqdata][fseqio]") {
    TempDir td;
    SequenceData empty;
    CHECK_FALSE(FSEQFileIO::Write(td.File("a.fseq"), empty, nullptr, nullptr));

    SequenceData sd;
    sd.init(8, 4, 50);
    CHECK_FALSE(FSEQFileIO::Write("", sd, nullptr, nullptr));
    CHECK_FALSE(FSEQFileIO::Write(td.File("nodir/a.fseq"), sd, nullptr, nullptr));

    SequenceData noFrames;
    noFrames.init(8, 0, 50);
    CHECK_FALSE(FSEQFileIO::Write(td.File("b.fseq"), noFrames, nullptr, nullptr));
}

TEST_CASE("FSEQFileIO Write round trips sequence data", "[sequence][seqdata][fseqio]") {
    TempDir td;
    struct Case {
        int version;
        FSEQFile::CompressionType ct;
    };
    for (Case c : { Case{ 2, FSEQFile::CompressionType::zstd }, Case{ 2, FSEQFile::CompressionType::none }, Case{ 2, FSEQFile::CompressionType::zlib }, Case{ 1, FSEQFile::CompressionType::none } }) {
        SequenceData sd;
        sd.init(200, 50, 25);
        Fill(sd);
        FSEQFileIO::WriteOptions opt;
        opt.version = c.version;
        opt.compression = c.ct;
        auto p = td.File("w" + std::to_string(c.version) + std::to_string((int)c.ct) + ".fseq");
        REQUIRE(FSEQFileIO::Write(p, sd, nullptr, nullptr, opt));

        std::unique_ptr<FSEQFile> f(FSEQFile::openFSEQFile(p));
        REQUIRE(f != nullptr);
        CHECK(f->getVersionMajor() == c.version);
        CHECK(f->getNumFrames() == 50);
        CHECK(f->getStepTime() == 25);
        CHECK(f->getChannelCount() == 200);
        for (unsigned fr = 0; fr < 50; ++fr) {
            std::unique_ptr<FSEQFile::FrameData> fd(f->getFrame(fr));
            REQUIRE(fd != nullptr);
            std::vector<uint8_t> buf(f->getMaxChannel(), 0);
            REQUIRE(fd->readFrame(buf.data(), f->getMaxChannel()));
            for (unsigned ch = 0; ch < 200; ++ch) {
                REQUIRE(buf[ch] == Pat(fr, ch));
            }
        }
    }
}

TEST_CASE("FSEQFileIO Write rounds the channel count to four unless an effect sequence", "[sequence][seqdata][fseqio]") {
    TempDir td;
    SequenceData sd;
    sd.init(10, 4, 50, false);
    REQUIRE(sd.NumChannels() == 10);
    FSEQFileIO::WriteOptions opt;
    opt.compression = FSEQFile::CompressionType::none;
    REQUIRE(FSEQFileIO::Write(td.File("a.fseq"), sd, nullptr, nullptr, opt));
    std::unique_ptr<FSEQFile> a(FSEQFile::openFSEQFile(td.File("a.fseq")));
    REQUIRE(a != nullptr);
    CHECK(a->getChannelCount() == 12);

    opt.isEffectSeq = true;
    REQUIRE(FSEQFileIO::Write(td.File("b.fseq"), sd, nullptr, nullptr, opt));
    std::unique_ptr<FSEQFile> b(FSEQFile::openFSEQFile(td.File("b.fseq")));
    REQUIRE(b != nullptr);
    CHECK(b->getChannelCount() == 10);
    bool hasES = false;
    for (auto& h : b->getVariableHeaders()) {
        if (h.code[0] == 'e' && h.code[1] == 'S') {
            hasES = true;
        }
    }
    CHECK(hasES);
}

TEST_CASE("FSEQFileIO Write emits media and source headers", "[sequence][seqdata][fseqio]") {
    TempDir td;
    SequenceData sd;
    sd.init(8, 4, 50);
    FSEQFileIO::WriteOptions opt;
    opt.mediaFile = "song.mp3";
    opt.source = "unit test";
    REQUIRE(FSEQFileIO::Write(td.File("a.fseq"), sd, nullptr, nullptr, opt));
    std::unique_ptr<FSEQFile> f(FSEQFile::openFSEQFile(td.File("a.fseq")));
    REQUIRE(f != nullptr);
    CHECK(f->getMediaFilename() == "song.mp3");
    std::string sp;
    for (auto& h : f->getVariableHeaders()) {
        if (h.code[0] == 's' && h.code[1] == 'p') {
            sp = (const char*)h.data.data();
        }
    }
    CHECK(sp == "unit test");
}

TEST_CASE("FSEQFileIO Write omits the media header when no media is given", "[sequence][seqdata][fseqio]") {
    TempDir td;
    SequenceData sd;
    sd.init(8, 4, 50);
    REQUIRE(FSEQFileIO::Write(td.File("a.fseq"), sd, nullptr, nullptr));
    std::unique_ptr<FSEQFile> f(FSEQFile::openFSEQFile(td.File("a.fseq")));
    REQUIRE(f != nullptr);
    CHECK(f->getMediaFilename().empty());
    bool hasSP = false;
    for (auto& h : f->getVariableHeaders()) {
        if (h.code[0] == 's' && h.code[1] == 'p') {
            hasSP = std::string((const char*)h.data.data()) == "xLights";
        }
    }
    CHECK(hasSP);
}

TEST_CASE("FSEQFileIO Write embeds compressed blobs from memory or disk", "[sequence][seqdata][fseqio]") {
    TempDir td;
    SequenceData sd;
    sd.init(8, 4, 50);
    FSEQFileIO::WriteOptions opt;
    FSEQFileIO::EmbeddedBlob mem;
    mem.code[0] = 'X';
    mem.code[1] = 'S';
    mem.xml = "<xsequence>" + std::string(500, 'a') + "</xsequence>";
    opt.embedded.push_back(mem);
    FSEQFileIO::EmbeddedBlob disk;
    disk.code[0] = 'X';
    disk.code[1] = 'R';
    disk.filePath = td.Write("rgb.xml", "<xrgb>" + std::string(500, 'b') + "</xrgb>");
    disk.xml = "<ignored/>";
    opt.embedded.push_back(disk);
    FSEQFileIO::EmbeddedBlob empty;
    empty.code[0] = 'X';
    empty.code[1] = 'N';
    opt.embedded.push_back(empty);
    REQUIRE(FSEQFileIO::Write(td.File("a.fseq"), sd, nullptr, nullptr, opt));

    std::unique_ptr<FSEQFile> f(FSEQFile::openFSEQFile(td.File("a.fseq")));
    REQUIRE(f != nullptr);
    const FSEQFile::VariableHeader* xs = nullptr;
    const FSEQFile::VariableHeader* xr = nullptr;
    const FSEQFile::VariableHeader* xn = nullptr;
    for (auto& h : f->getVariableHeaders()) {
        if (h.code[0] == 'X' && h.code[1] == 'S') xs = &h;
        if (h.code[0] == 'X' && h.code[1] == 'R') xr = &h;
        if (h.code[0] == 'X' && h.code[1] == 'N') xn = &h;
    }
    REQUIRE(xs != nullptr);
    REQUIRE(xr != nullptr);
    CHECK(xn == nullptr);
    CHECK(xs->extendedData);
    REQUIRE(xs->data.size() >= 4);
    CHECK(xs->data[0] == 0x28);
    CHECK(xs->data[1] == 0xB5);
    CHECK(xs->data[2] == 0x2F);
    CHECK(xs->data[3] == 0xFD);
    CHECK(xs->data.size() < mem.xml.size());
    CHECK(xr->data.size() < 200);
}

TEST_CASE("FSEQFileIO Write appends caller supplied headers", "[sequence][seqdata][fseqio]") {
    TempDir td;
    SequenceData sd;
    sd.init(8, 4, 50);
    FSEQFileIO::WriteOptions opt;
    FSEQFile::VariableHeader h;
    h.code[0] = 'Z';
    h.code[1] = 'Z';
    h.data = { 9, 8, 7 };
    opt.extraHeaders.push_back(h);
    REQUIRE(FSEQFileIO::Write(td.File("a.fseq"), sd, nullptr, nullptr, opt));
    std::unique_ptr<FSEQFile> f(FSEQFile::openFSEQFile(td.File("a.fseq")));
    REQUIRE(f != nullptr);
    bool found = false;
    for (auto& v : f->getVariableHeaders()) {
        if (v.code[0] == 'Z' && v.code[1] == 'Z') {
            found = v.data == h.data;
        }
    }
    CHECK(found);
}

TEST_CASE("SequenceData init holds nothing when a block cannot back a frame", "[sequence][seqdata]") {
    SequenceData sd;
    SequenceData::SetBlockSizeLimitForTesting(64);
    sd.init(256, 4, 25);
    SequenceData::SetBlockSizeLimitForTesting(0);

    CHECK(sd.NumFrames() == 0);
    CHECK(sd.NumChannels() == 0);
    CHECK_FALSE(sd.IsValidData());
    CHECK_FALSE(sd.OK(0, 0));
    sd[0].Zero();
    sd[0][0] = 7;

    sd.init(256, 4, 25);
    CHECK(sd.NumFrames() == 4);
    CHECK(sd.IsValidData());
    sd[3][255] = 9;
    CHECK(sd[3][255] == 9);
}

#ifdef USE_MMAP_BLOCKS
TEST_CASE("SequenceData init holds nothing when storage is too short for its files", "[sequence][seqdata][freestorage]") {
    struct Reset {
        ~Reset() {
            SequenceData::SetFileBackedForTesting(false);
            SequenceData::SetFreeStorageForTesting(-1);
        }
    } reset;
    // 4,000,000 bytes of frames, and a quarter more for what else a render writes
    const unsigned channels = 10000, frames = 400;
    const uint64_t needed = 5000000;
    SequenceData sd;

    SECTION("one byte short") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(needed - 1);
        sd.init(channels, frames, 25);
        CHECK_FALSE(sd.IsValidData());
        CHECK(sd.NumFrames() == 0);
        CHECK(sd.NumChannels() == 0);
        CHECK(sd.StorageNeeded() == needed);
        CHECK(sd.StorageAvailable() == needed - 1);
        sd[0].Zero();
        sd[0][0] = 7;

        // storage was freed up since
        SequenceData::SetFreeStorageForTesting(needed);
        sd.init(channels, frames, 25);
        REQUIRE(sd.IsValidData());
        CHECK(sd.NumFrames() == frames);
        CHECK(sd.StorageNeeded() == 0);
        CHECK(sd.StorageAvailable() == 0);
        sd[frames - 1][channels - 1] = 9;
        CHECK(sd[frames - 1][channels - 1] == 9);
    }
    SECTION("a sequence that fitted is replaced by one that doesn't") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(needed);
        sd.init(channels, frames, 25);
        REQUIRE(sd.IsValidData());
        sd.init(channels, frames * 2, 25);
        CHECK_FALSE(sd.IsValidData());
        CHECK(sd.StorageNeeded() == needed * 2);
    }
    SECTION("storage promised to another sequence but not written yet isn't free") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(needed);
        SequenceData other;
        other.init(channels, frames, 25);
        REQUIRE(other.IsValidData());

        sd.init(channels, frames, 25);
        CHECK_FALSE(sd.IsValidData());
        CHECK(sd.StorageAvailable() < needed);
        // the other one's 4,000,000 bytes on top are enough
        SequenceData::SetFreeStorageForTesting(needed + 4000000);
        sd.init(channels, frames, 25);
        CHECK(sd.IsValidData());

        // swapped for new, empty files they are still promised
        REQUIRE(other.ZeroFileBackedBlocks());
        SequenceData::SetFreeStorageForTesting(needed);
        sd.init(channels, frames, 25);
        CHECK_FALSE(sd.IsValidData());

        other.init(0, 0, 25);
        sd.init(channels, frames, 25);
        CHECK(sd.IsValidData());
    }
    SECTION("storage already written to is not counted twice") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(needed);
        SequenceData other;
        other.init(channels, frames, 25);
        REQUIRE(other.IsValidData());
        memset(&other[0][0], 1, (size_t)channels * frames);
        REQUIRE(msync(&other[0][0], (size_t)channels * frames, MS_SYNC) == 0);
        sd.init(channels, frames, 25);
        CHECK(sd.IsValidData());
    }
    SECTION("only a caller that can wait gets space that comes back late") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(0);
        const auto start = std::chrono::steady_clock::now();
        sd.init(channels, frames, 25);
        CHECK_FALSE(sd.IsValidData());
        CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(90));

        std::thread late([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            SequenceData::SetFreeStorageForTesting(needed);
        });
        sd.init(channels, frames, 25, true, true);
        late.join();
        CHECK(sd.IsValidData());
        CHECK(sd.StorageNeeded() == 0);
    }
    SECTION("frames kept in memory need no storage") {
        SequenceData::SetFreeStorageForTesting(0);
        sd.init(channels, frames, 25);
        CHECK(sd.IsValidData());
        CHECK(sd.StorageNeeded() == 0);
    }
}

TEST_CASE("FSEQFileIO ReadFrames loads nothing that the disk has no room for", "[sequence][seqdata][fseqio][freestorage]") {
    struct Reset {
        ~Reset() {
            SequenceData::SetFileBackedForTesting(false);
            SequenceData::SetFreeStorageForTesting(-1);
        }
    } reset;
    TempDir td;
    SequenceData src;
    src.init(10000, 40, 25);
    src[3][7] = 9;
    const auto p = td.File("a.fseq");
    REQUIRE(FSEQFileIO::Write(p, src, nullptr, nullptr));

    SequenceData::SetFileBackedForTesting(true);
    SequenceData::SetFreeStorageForTesting(500000);
    SequenceData dst;
    dst.init(10000, 40, 25);
    REQUIRE(dst.IsValidData());
    REQUIRE(dst.NeedsStorageToWrite());
    CHECK(FSEQFileIO::ReadFrames(p, dst));
    CHECK(dst[3][7] == 9);

    SequenceData::SetFreeStorageForTesting(499999);
    CHECK_FALSE(FSEQFileIO::ReadFrames(p, dst));
    CHECK(dst[3][7] == 0);
}

TEST_CASE("StorageToWrite tells what a render still has to find on the disk", "[sequence][seqdata][freestorage]") {
    struct Reset {
        ~Reset() {
            SequenceData::SetFileBackedForTesting(false);
            SequenceData::SetFreeStorageForTesting(-1);
        }
    } reset;
    // As above: 4,000,000 bytes of frames and a quarter more
    const unsigned channels = 10000, frames = 400;
    const uint64_t needed = 5000000;
    SequenceData sd;

    SECTION("frames kept in memory need none") {
        SequenceData::SetFreeStorageForTesting(0);
        sd.init(channels, frames, 25);
        CHECK_FALSE(sd.NeedsStorageToWrite());
        CHECK(sd.StorageToWrite(0, frames - 1).Enough());
        CHECK(sd.StorageToWrite(0, frames - 1).needed == 0);
    }
    SECTION("no frames need none") {
        SequenceData::SetFreeStorageForTesting(0);
        CHECK_FALSE(sd.NeedsStorageToWrite());
        CHECK(sd.StorageToWrite(0, 0).Enough());
    }
    SECTION("the frames of temporary files") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(needed);
        sd.init(channels, frames, 25);
        REQUIRE(sd.IsValidData());
        CHECK(sd.NeedsStorageToWrite());
        CHECK(sd.StorageToWrite(0, frames - 1).needed == needed);
        CHECK(sd.StorageToWrite(0, frames - 1).available == needed);
        CHECK(sd.StorageToWrite(0, frames - 1).Enough());

        SequenceData::SetFreeStorageForTesting(needed - 1);
        CHECK_FALSE(sd.StorageToWrite(0, frames - 1).Enough());
        // past the end is the same as up to the end
        CHECK(sd.StorageToWrite(0, INT_MAX).needed == needed);
        // a tenth of the frames, and a quarter more
        CHECK(sd.StorageToWrite(100, 139).needed == needed / 10);
        CHECK(sd.StorageToWrite(100, 139).Enough());
        CHECK(sd.StorageToWrite(frames, frames + 5).needed == 0);
        CHECK(sd.StorageToWrite(5, 4).needed == 0);

        // what is written has its storage already
        memset(&sd[0][0], 1, (size_t)channels * frames);
        REQUIRE(msync(&sd[0][0], (size_t)channels * frames, MS_SYNC) == 0);
        SequenceData::SetFreeStorageForTesting(0);
        CHECK(sd.StorageToWrite(0, frames - 2).Enough());
        // but a render of it all takes room besides
        CHECK(sd.StorageToWrite(0, frames - 1).needed == needed - 4000000);
        CHECK_FALSE(sd.StorageToWrite(0, frames - 1).Enough());
        // new, empty files need it again
        REQUIRE(sd.ZeroFileBackedBlocks());
        CHECK_FALSE(sd.StorageToWrite(0, frames - 2).Enough());
        CHECK(sd.StorageToWrite(0, frames - 1).needed == needed);
    }
    SECTION("only a caller that can wait gets space that comes back late") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(needed);
        sd.init(channels, frames, 25);
        SequenceData::SetFreeStorageForTesting(0);
        {
            SequenceData closed; // its space is what comes back
            SequenceData::SetFreeStorageForTesting(needed * 2);
            closed.init(channels, frames, 25);
            REQUIRE(closed.IsValidData());
            SequenceData::SetFreeStorageForTesting(0);
        }
        std::thread late([&] {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            SequenceData::SetFreeStorageForTesting(needed);
        });
        const bool atOnce = sd.StorageToWrite(0, frames - 1).Enough();
        const bool waited = sd.StorageToWrite(0, frames - 1, true).Enough();
        late.join();
        CHECK_FALSE(atOnce);
        CHECK(waited);
    }
    SECTION("nothing is waited for when no file was closed lately") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(needed);
        sd.init(channels, frames, 25);
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        SequenceData::SetFreeStorageForTesting(0);
        const auto start = std::chrono::steady_clock::now();
        CHECK_FALSE(sd.StorageToWrite(0, frames - 1, true).Enough());
        CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(90));
    }
    SECTION("frames that are promised to other renders") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(needed);
        sd.init(channels, frames, 25);
        CHECK(sd.StorageToWrite(100, 139, false, 40).needed == needed / 5);
        // never more than the files have yet to be given
        CHECK(sd.StorageToWrite(100, 139, false, INT_MAX).needed == needed);
    }
    SECTION("frames that are yet to be made") {
        const uint64_t bytes = (uint64_t)channels * frames;
        SequenceData::SetFreeStorageForTesting(0);
        CHECK_FALSE(SequenceData::KeptInFiles(bytes));
        CHECK(SequenceData::StorageToLoad(bytes).Enough());

        SequenceData::SetFileBackedForTesting(true);
        CHECK(SequenceData::KeptInFiles(bytes));
        CHECK_FALSE(SequenceData::KeptInFiles(0));
        SequenceData::SetFreeStorageForTesting(needed);
        CHECK(SequenceData::StorageToLoad(bytes).needed == needed);
        CHECK(SequenceData::StorageToLoad(bytes).Enough());
        SequenceData::SetFreeStorageForTesting(needed - 1);
        CHECK_FALSE(SequenceData::StorageToLoad(bytes).Enough());

        // storage promised to a sequence that is open isn't free
        SequenceData::SetFreeStorageForTesting(needed);
        sd.init(channels, frames, 25);
        CHECK(SequenceData::StorageToLoad(bytes).available == needed - bytes);
    }
    SECTION("the two sizes never read the same when there is too little") {
        CHECK(SequenceData::Storage{ 38210000000, 20190000000 }.Text() == "It needs 38.3 GB and 20.1 GB is free.");
        CHECK(SequenceData::Storage{ 1000000001, 1000000000 }.Text() == "It needs 1.1 GB and 1.0 GB is free.");
    }
    SECTION("storage promised to another sequence isn't free") {
        SequenceData::SetFileBackedForTesting(true);
        SequenceData::SetFreeStorageForTesting(100000000);
        SequenceData other;
        other.init(channels, frames, 25);
        sd.init(channels, frames, 25);
        REQUIRE(other.IsValidData());
        REQUIRE(sd.IsValidData());

        SequenceData::SetFreeStorageForTesting(needed);
        CHECK_FALSE(sd.StorageToWrite(0, frames - 1).Enough());
        CHECK(sd.StorageToWrite(0, frames - 1).available < needed);
        other.init(0, 0, 25);
        CHECK(sd.StorageToWrite(0, frames - 1).Enough());
    }
}
#endif
