#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "media/VideoTranscoder.h"
#include "media/VideoWriter.h"
#include "../support/TempDir.h"

#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
}

// The video writer asks for exactly the frames it was told to write, and the
// file holds that many: no frame past the end (an export of part of a
// sequence would show what comes after it), and no padding up to the
// encoder's delay for a short clip.

namespace {

uint32_t BE32(const std::vector<uint8_t>& b, size_t at) {
    return (uint32_t(b[at]) << 24) | (uint32_t(b[at + 1]) << 16) | (uint32_t(b[at + 2]) << 8) | uint32_t(b[at + 3]);
}

struct Box {
    std::string type;
    size_t body = 0;
    size_t end = 0;
};

std::vector<Box> Children(const std::vector<uint8_t>& b, size_t off, size_t end) {
    std::vector<Box> out;
    while (off + 8 <= end) {
        size_t size = BE32(b, off);
        size_t hdr = 8;
        if (size == 1 && off + 16 <= end) {
            size = (size_t(BE32(b, off + 8)) << 32) | BE32(b, off + 12);
            hdr = 16;
        } else if (size == 0) {
            size = end - off;
        }
        if (size < hdr || off + size > end) {
            break;
        }
        out.push_back({ std::string(b.begin() + off + 4, b.begin() + off + 8), off + hdr, off + size });
        off += size;
    }
    return out;
}

// Sample count of each track of an MP4, keyed by its handler type ("vide", "soun").
std::map<std::string, uint32_t> TrackSamples(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    std::vector<uint8_t> b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::map<std::string, uint32_t> out;
    for (const auto& moov : Children(b, 0, b.size())) {
        if (moov.type != "moov") continue;
        for (const auto& trak : Children(b, moov.body, moov.end)) {
            if (trak.type != "trak") continue;
            for (const auto& mdia : Children(b, trak.body, trak.end)) {
                if (mdia.type != "mdia") continue;
                std::string handler;
                uint32_t samples = 0;
                for (const auto& m : Children(b, mdia.body, mdia.end)) {
                    if (m.type == "hdlr" && m.body + 12 <= m.end) {
                        handler.assign(b.begin() + m.body + 8, b.begin() + m.body + 12);
                    } else if (m.type == "minf") {
                        for (const auto& stbl : Children(b, m.body, m.end)) {
                            if (stbl.type != "stbl") continue;
                            for (const auto& stsz : Children(b, stbl.body, stbl.end)) {
                                if (stsz.type == "stsz" && stsz.body + 12 <= stsz.end) {
                                    samples = BE32(b, stsz.body + 8);
                                }
                            }
                        }
                    }
                }
                out[handler] = samples;
            }
        }
    }
    return out;
}

// Writes `frames` frames of 64x48 H.264 video to `file`; returns the frame indexes asked for.
std::vector<unsigned> WriteClip(const std::string& file, int frames, bool withAudio, long long* audioSamples = nullptr, int fps = 20) {
    VideoWriterParams params;
    params.width = 64;
    params.height = 48;
    params.fps = fps;
    params.audioSampleRate = withAudio ? 48000 : 0;
    params.inputChannels = 3;
    params.cpuFrames = true;
    params.videoCodec = "H.264";

    std::vector<unsigned> asked;
    VideoWriter writer(file, params, !withAudio);
    writer.setGetVideoCallback([&](VideoWriterFrame& vf, unsigned index) {
        asked.push_back(index);
        if (vf.rgbBuffer != nullptr) {
            for (int i = 0; i < vf.width * vf.height * 3; ++i) {
                vf.rgbBuffer[i] = (uint8_t)(index * 7 + i);
            }
        }
        return vf.rgbBuffer != nullptr;
    });
    if (withAudio) {
        writer.setGetAudioCallback([audioSamples](float* l, float* r, int n) {
            for (int i = 0; i < n; ++i) {
                l[i] = r[i] = 0.0f;
            }
            if (audioSamples != nullptr) {
                *audioSamples += n;
            }
            return true;
        });
    }
    writer.initialize();
    writer.exportFrames(frames);
    writer.completeExport();
    return asked;
}

// Copies `in`'s streams into a Matroska file, which has no frame count in its header.
bool RemuxToMatroska(const std::string& in, const std::string& out) {
    AVFormatContext* ic = nullptr;
    if (avformat_open_input(&ic, in.c_str(), nullptr, nullptr) < 0) {
        return false;
    }
    bool ok = avformat_find_stream_info(ic, nullptr) >= 0;
    AVFormatContext* oc = nullptr;
    ok = ok && avformat_alloc_output_context2(&oc, nullptr, "matroska", out.c_str()) >= 0;
    for (unsigned i = 0; ok && i < ic->nb_streams; ++i) {
        AVStream* os = avformat_new_stream(oc, nullptr);
        ok = os != nullptr && avcodec_parameters_copy(os->codecpar, ic->streams[i]->codecpar) >= 0;
        if (ok) {
            os->codecpar->codec_tag = 0;
            os->time_base = ic->streams[i]->time_base;
        }
    }
    ok = ok && avio_open(&oc->pb, out.c_str(), AVIO_FLAG_WRITE) >= 0;
    ok = ok && avformat_write_header(oc, nullptr) >= 0;
    if (ok) {
        AVPacket* pkt = av_packet_alloc();
        while (pkt != nullptr && av_read_frame(ic, pkt) >= 0) {
            av_packet_rescale_ts(pkt, ic->streams[pkt->stream_index]->time_base, oc->streams[pkt->stream_index]->time_base);
            pkt->pos = -1;
            ok = av_interleaved_write_frame(oc, pkt) >= 0 && ok;
        }
        av_packet_free(&pkt);
        ok = av_write_trailer(oc) >= 0 && ok;
    }
    if (oc != nullptr) {
        if (oc->pb != nullptr) {
            avio_closep(&oc->pb);
        }
        avformat_free_context(oc);
    }
    avformat_close_input(&ic);
    return ok;
}

std::vector<unsigned> Indexes(int n) {
    std::vector<unsigned> v;
    for (int i = 0; i < n; ++i) {
        v.push_back((unsigned)i);
    }
    return v;
}

} // namespace

TEST_CASE("Video writer: writes exactly the frames asked for", "[media][video]") {
    const int frames = GENERATE(1, 3, 40, 100);
    const bool withAudio = GENERATE(false, true);
    CAPTURE(frames, withAudio);

    TempDir dir;
    const std::string file = dir.File("clip.mp4");
    long long audioSamples = 0;
    CHECK(WriteClip(file, frames, withAudio, &audioSamples) == Indexes(frames));

    auto tracks = TrackSamples(file);
    CHECK(tracks["vide"] == (uint32_t)frames);
    if (withAudio) {
        CHECK(tracks["soun"] > 0);
        // Audio follows the video, give or take an encoder frame (AAC: 1024 samples, 2048 to prime).
        const long long videoSamples = (long long)frames * 48000 / 20;
        CHECK(audioSamples <= videoSamples + 2048);
        CHECK(audioSamples >= videoSamples - 2048);
    }
}

TEST_CASE("Video transcoder: keeps every frame of a file with no frame count", "[media][video]") {
    // Matroska has no frame count in its header, so the transcoder has to find
    // it. At 30 fps its millisecond timestamps make the duration a little short
    // of frames / fps (36.99 frames for 37), so an estimate from the duration
    // loses the last frame.
    const int frames = GENERATE(37, 100);
    CAPTURE(frames);
    TempDir dir;
    const std::string clip = dir.File("clip.mp4");
    const std::string source = dir.File("source.mkv");
    const std::string output = dir.File("output.mov");
    WriteClip(clip, frames, false, nullptr, 30);
    REQUIRE(RemuxToMatroska(clip, source));

    const std::string err = VideoTranscoder::Transcode(source, output, nullptr);
    INFO(err);
    REQUIRE(err.empty());
    CHECK(TrackSamples(output)["vide"] == (uint32_t)frames);
}
