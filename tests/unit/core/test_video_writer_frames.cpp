#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "media/VideoFrame.h"
#include "media/VideoReader.h"
#include "media/VideoTranscoder.h"
#include "media/VideoWriter.h"
#include "../support/TempDir.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/pixdesc.h>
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

struct ClipOptions {
    int endAt = -1;                         // the frame callback sets endOfInput at this index
    std::function<bool()> cancel = nullptr; // the writer's cancel query
    bool* finished = nullptr;               // what exportFrames returned
};

// Writes `frames` frames of 64x48 H.264 video to `file`; returns the frame indexes asked for.
std::vector<unsigned> WriteClip(const std::string& file, int frames, bool withAudio, long long* audioSamples = nullptr, int fps = 20,
                                const ClipOptions& options = {}) {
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
        if ((int)index == options.endAt) {
            vf.endOfInput = true;
            return false;
        }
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
    if (options.cancel) {
        writer.setQueryForCancelCallback(options.cancel);
    }
    writer.initialize();
    const bool finished = writer.exportFrames(frames);
    if (options.finished != nullptr) {
        *options.finished = finished;
    }
    if (finished) {
        writer.completeExport();
    }
    return asked;
}

// Appends `nbits` bits of `value`, most significant first.
void PutBits(std::vector<uint8_t>& out, int& used, uint32_t value, int nbits) {
    for (int i = nbits - 1; i >= 0; --i) {
        if (used == 0) {
            out.push_back(0);
        }
        out.back() |= (uint8_t)(((value >> i) & 1) << (7 - used));
        used = (used + 1) % 8;
    }
}

// Writes `frames` frames of MPEG-4 Part 2 video with a not-coded VOP (an
// "N-VOP", as DivX packed bitstream files have) before each frame but the
// first. Each N-VOP is a packet the decoder shows no picture for, so the file
// holds 2 * frames - 1 video packets for `frames` frames. Returns the packet count.
int WriteMpeg4WithNotCodedVops(const std::string& file, const char* format, int frames) {
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_MPEG4);
    if (codec == nullptr) {
        return 0;
    }
    AVCodecContext* enc = avcodec_alloc_context3(codec);
    enc->width = 64;
    enc->height = 48;
    enc->pix_fmt = AV_PIX_FMT_YUV420P;
    enc->time_base = AVRational{ 1, 30 };
    enc->framerate = AVRational{ 30, 1 };
    enc->gop_size = 10;
    enc->max_b_frames = 0;
    enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    // The VOP header's time increment field is as wide as the VOL's resolution (30) needs.
    int timeIncrementBits = 1;
    while ((1 << timeIncrementBits) < enc->time_base.den) {
        ++timeIncrementBits;
    }

    AVFormatContext* oc = nullptr;
    AVFrame* frame = av_frame_alloc();
    AVPacket* pkt = av_packet_alloc();
    bool ok = avcodec_open2(enc, codec, nullptr) >= 0 && frame != nullptr && pkt != nullptr;
    ok = ok && avformat_alloc_output_context2(&oc, nullptr, format, file.c_str()) >= 0;
    AVStream* st = ok ? avformat_new_stream(oc, nullptr) : nullptr;
    ok = ok && st != nullptr && avcodec_parameters_from_context(st->codecpar, enc) >= 0;
    // Twice the frame rate, so each N-VOP gets a slot of its own between two frames.
    const AVRational slot{ 1, 60 };
    if (ok) {
        st->time_base = slot;
    }
    ok = ok && avio_open(&oc->pb, file.c_str(), AVIO_FLAG_WRITE) >= 0;
    ok = ok && avformat_write_header(oc, nullptr) >= 0;

    int packets = 0;
    auto write = [&](AVPacket* p, int64_t at) {
        p->pts = p->dts = av_rescale_q(at, slot, st->time_base);
        p->duration = av_rescale_q(1, slot, st->time_base);
        p->stream_index = 0;
        ok = av_interleaved_write_frame(oc, p) >= 0 && ok;
        ++packets;
    };
    auto drain = [&]() {
        while (ok && avcodec_receive_packet(enc, pkt) >= 0) {
            const int64_t index = pkt->pts; // in frames
            if (index > 0) {
                std::vector<uint8_t> vop = { 0x00, 0x00, 0x01, 0xB6 };
                int used = 0;
                PutBits(vop, used, 1, 2);                 // vop_coding_type: P
                PutBits(vop, used, 0, 1);                 // modulo_time_base
                PutBits(vop, used, 1, 1);                 // marker
                PutBits(vop, used, (uint32_t)index % 30, timeIncrementBits); // vop_time_increment
                PutBits(vop, used, 1, 1);                 // marker
                PutBits(vop, used, 0, 1);                 // vop_coded = 0
                PutBits(vop, used, 0, 1);                 // stuffing: a 0, then 1s to the byte
                while (used != 0) {
                    PutBits(vop, used, 1, 1);
                }
                AVPacket* nvop = av_packet_alloc();
                ok = nvop != nullptr && av_new_packet(nvop, (int)vop.size()) >= 0 && ok;
                if (ok) {
                    std::copy(vop.begin(), vop.end(), nvop->data);
                    write(nvop, 2 * index - 1);
                }
                av_packet_free(&nvop);
            }
            write(pkt, 2 * index);
        }
    };
    if (ok) {
        frame->format = enc->pix_fmt;
        frame->width = enc->width;
        frame->height = enc->height;
        ok = av_frame_get_buffer(frame, 0) >= 0;
    }
    for (int i = 0; ok && i < frames; ++i) {
        ok = av_frame_make_writable(frame) >= 0;
        for (int plane = 0; ok && plane < 3; ++plane) {
            const int h = plane == 0 ? enc->height : enc->height / 2;
            for (int y = 0; y < h; ++y) {
                std::fill_n(frame->data[plane] + y * frame->linesize[plane], frame->linesize[plane], (uint8_t)(i * 5 + plane * 40 + y));
            }
        }
        frame->pts = i;
        ok = ok && avcodec_send_frame(enc, frame) >= 0;
        drain();
    }
    if (ok) {
        avcodec_send_frame(enc, nullptr);
        drain();
        ok = av_write_trailer(oc) >= 0 && ok;
    }
    if (oc != nullptr) {
        if (oc->pb != nullptr) {
            avio_closep(&oc->pb);
        }
        avformat_free_context(oc);
    }
    av_packet_free(&pkt);
    av_frame_free(&frame);
    avcodec_free_context(&enc);
    return ok ? packets : 0;
}

// Video packets in `file`, and the frame count its header gives (0 when none).
std::pair<int, long long> VideoPackets(const std::string& file) {
    AVFormatContext* ic = nullptr;
    if (avformat_open_input(&ic, file.c_str(), nullptr, nullptr) < 0) {
        return { 0, 0 };
    }
    avformat_find_stream_info(ic, nullptr);
    int packets = 0;
    AVPacket* pkt = av_packet_alloc();
    while (pkt != nullptr && av_read_frame(ic, pkt) >= 0) {
        if (ic->streams[pkt->stream_index]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            ++packets;
        }
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    const long long header = ic->nb_streams > 0 ? ic->streams[0]->nb_frames : 0;
    avformat_close_input(&ic);
    return { packets, header };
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

namespace {

// When the last frame is shown, and when it ends, in seconds from the first.
std::pair<double, double> LastFrameSeconds(const std::string& file) {
    AVFormatContext* ic = nullptr;
    if (avformat_open_input(&ic, file.c_str(), nullptr, nullptr) < 0) {
        return { -1, -1 };
    }
    avformat_find_stream_info(ic, nullptr);
    double first = 1e9;
    double last = -1;
    double length = 0;
    AVPacket* pkt = av_packet_alloc();
    while (pkt != nullptr && av_read_frame(ic, pkt) >= 0) {
        const AVStream* st = ic->streams[pkt->stream_index];
        if (st->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            const double t = (double)pkt->pts * av_q2d(st->time_base);
            first = std::min(first, t);
            last = std::max(last, t);
            length = (double)st->duration * av_q2d(st->time_base);
        }
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    avformat_close_input(&ic);
    return { last - first, length };
}

struct WriterCase {
    const char* codec;
    bool hardware; // Apple: AVFoundation, except for MPEG-4
};

struct HardwareVideoSetting {
    bool was = VideoReader::IsHardwareAcceleratedVideo();
    explicit HardwareVideoSetting(bool on) { VideoReader::SetHardwareAcceleratedVideo(on); }
    ~HardwareVideoSetting() { VideoReader::SetHardwareAcceleratedVideo(was); }
};

} // namespace

TEST_CASE("Video writer: frame durations give an exact rate", "[media][video]") {
    VideoWriterParams p;
    p.SetFrameDuration(50);
    CHECK(p.fps == 20);
    CHECK(p.fpsDen == 1);
    p.SetFrameDuration(25);
    CHECK(p.fps == 40);
    CHECK(p.fpsDen == 1);
    p.SetFrameDuration(33);
    CHECK(p.fps == 1000);
    CHECK(p.fpsDen == 33);
    p.SetFrameDuration(75);
    CHECK(p.fps == 40);
    CHECK(p.fpsDen == 3);
}

TEST_CASE("Video writer: every frame is shown at its own time", "[media][video]") {
    // 1000 / 33 isn't whole: at 30 fps the last of these frames would come 66 ms late.
    const unsigned frameMS = GENERATE(50u, 33u, 75u);
    const WriterCase c = GENERATE(WriterCase{ "H.264", true }, WriterCase{ "H.264", false }, WriterCase{ "MPEG-4", false });
    CAPTURE(frameMS, c.codec, c.hardware);
    const HardwareVideoSetting hardware(c.hardware);
    const int frames = 200;

    VideoWriterParams params;
    params.width = 64;
    params.height = 48;
    params.SetFrameDuration(frameMS);
    params.audioSampleRate = 48000;
    params.cpuFrames = true;
    params.videoCodec = c.codec;
    TempDir dir;
    const std::string file = dir.File("clip.mp4");
    long long audioSamples = 0;
    VideoWriter writer(file, params, false);
    writer.setGetVideoCallback([](VideoWriterFrame& vf, unsigned index) {
        std::fill_n(vf.rgbBuffer, vf.width * vf.height * 3, (uint8_t)index);
        return true;
    });
    writer.setGetAudioCallback([&](float* l, float* r, int n) {
        std::fill_n(l, n, 0.0f);
        std::fill_n(r, n, 0.0f);
        audioSamples += n;
        return true;
    });
    writer.initialize();
    REQUIRE(writer.exportFrames(frames));
    writer.completeExport();

    const double seconds = frames * frameMS / 1000.0;
    CHECK(TrackSamples(file)["vide"] == (uint32_t)frames);
    const auto [last, length] = LastFrameSeconds(file);
    CHECK(std::abs(last - (frames - 1) * frameMS / 1000.0) < 0.002);
    CHECK(std::abs(length - seconds) < 0.002);
    CHECK(std::abs(audioSamples / 48000.0 - seconds) < 0.05);
}

TEST_CASE("Video writer: a frame that isn't filled fails the export", "[media][video]") {
    const bool hardware = GENERATE(true, false);
    CAPTURE(hardware);
    const HardwareVideoSetting setting(hardware);
    VideoWriterParams params;
    params.width = 64;
    params.height = 48;
    params.fps = 20;
    params.cpuFrames = true;
    params.videoCodec = "H.264";
    TempDir dir;
    VideoWriter writer(dir.File("clip.mp4"), params, true);
    writer.setGetVideoCallback([](VideoWriterFrame& vf, unsigned index) {
        std::fill_n(vf.rgbBuffer, vf.width * vf.height * 3, (uint8_t)index);
        return index != 5;
    });
    writer.initialize();
    CHECK_THROWS(writer.exportFrames(20));
}

TEST_CASE("Video transcoder: keeps every frame of a file with no frame count", "[media][video]") {
    // Matroska has no frame count in its header. At 30 fps its millisecond
    // timestamps make the duration a little short of frames / fps (36.99 frames
    // for 37), so a transcoder that wrote an estimate from the duration would
    // lose the last frame.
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

TEST_CASE("Video writer: stops where the source ends", "[media][video]") {
    // The frame callback sets endOfInput; the count given to exportFrames is then only a bound.
    const int frames = GENERATE(1, 3, 40);
    CAPTURE(frames);
    TempDir dir;
    const std::string file = dir.File("clip.mp4");
    bool finished = false;
    ClipOptions options;
    options.endAt = frames;
    options.finished = &finished;
    CHECK(WriteClip(file, frames + 50, false, nullptr, 20, options) == Indexes(frames + 1));
    CHECK(finished);
    CHECK(TrackSamples(file)["vide"] == (uint32_t)frames);
}

TEST_CASE("Video writer: exportFrames says whether a cancel stopped it", "[media][video]") {
    TempDir dir;
    const std::string file = dir.File("clip.mp4");
    const int frames = 100;
    std::vector<unsigned> asked;

    SECTION("a cancel during the export stops it") {
        bool finished = true;
        ClipOptions options;
        options.cancel = []() { return true; };
        options.finished = &finished;
        asked = WriteClip(file, frames, false, nullptr, 20, options);
        CHECK_FALSE(finished);
        CHECK(asked.size() < (size_t)frames);
    }
    SECTION("a cancel after the last frame stops nothing") {
        bool finished = false;
        ClipOptions options;
        options.cancel = [&asked]() { return asked.size() >= (size_t)frames; };
        options.finished = &finished;
        asked = WriteClip(file, frames, false, nullptr, 20, options);
        CHECK(finished);
        CHECK(TrackSamples(file)["vide"] == (uint32_t)frames);
    }
}

TEST_CASE("Video transcoder: stops where the decoder runs out", "[media][video]") {
    // A not-coded VOP is a packet that decodes to no picture. AVI's header counts
    // it as a frame, and Matroska has no count, so counting packets would too:
    // a transcoder that writes either count pads the end with copies of the last frame.
    const char* format = GENERATE("avi", "matroska");
    CAPTURE(format);
    const int frames = 30;
    TempDir dir;
    const std::string source = dir.File(std::string("source.") + (std::string(format) == "avi" ? "avi" : "mkv"));
    const std::string output = dir.File("output.mov");
    REQUIRE(WriteMpeg4WithNotCodedVops(source, format, frames) == 2 * frames - 1);
    const auto [packets, header] = VideoPackets(source);
    REQUIRE(packets == 2 * frames - 1);
    if (std::string(format) == "avi") {
        REQUIRE(header == 2 * frames - 1);
    }

    const std::string err = VideoTranscoder::Transcode(source, output, nullptr);
    INFO(err);
    REQUIRE(err.empty());
    CHECK(TrackSamples(output)["vide"] == (uint32_t)frames);
}

namespace {

struct DecodedFrame {
    bool ok = false;
    int range = AVCOL_RANGE_UNSPECIFIED;
    int transfer = AVCOL_TRC_UNSPECIFIED;
    int matrix = AVCOL_SPC_UNSPECIFIED;
    std::vector<int> luma; // at the middle of each bar, scaled to 8 bits
};

// First frame of `file` as the decoder gives it: no range or colour conversion.
DecodedFrame DecodeFirst(const std::string& file, int bars) {
    DecodedFrame out;
    AVFormatContext* ic = nullptr;
    if (avformat_open_input(&ic, file.c_str(), nullptr, nullptr) < 0) {
        return out;
    }
    avformat_find_stream_info(ic, nullptr);
    const AVCodec* codec = nullptr;
    const int stream = av_find_best_stream(ic, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    AVCodecContext* dec = stream >= 0 && codec != nullptr ? avcodec_alloc_context3(codec) : nullptr;
    AVPacket* pkt = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    if (dec != nullptr && avcodec_parameters_to_context(dec, ic->streams[stream]->codecpar) >= 0 && avcodec_open2(dec, codec, nullptr) >= 0) {
        bool got = false;
        while (!got && av_read_frame(ic, pkt) >= 0) {
            if (pkt->stream_index == stream) {
                avcodec_send_packet(dec, pkt);
                got = avcodec_receive_frame(dec, frame) >= 0;
            }
            av_packet_unref(pkt);
        }
        if (!got) {
            avcodec_send_packet(dec, nullptr);
            got = avcodec_receive_frame(dec, frame) >= 0;
        }
        if (got) {
            out.ok = true;
            out.range = frame->color_range;
            out.transfer = frame->color_trc;
            out.matrix = frame->colorspace;
            const int depth = av_pix_fmt_desc_get((AVPixelFormat)frame->format)->comp[0].depth;
            const uint8_t* row = frame->data[0] + (frame->height / 2) * frame->linesize[0];
            for (int i = 0; i < bars; ++i) {
                const int x = (2 * i + 1) * frame->width / (2 * bars);
                out.luma.push_back(depth > 8 ? reinterpret_cast<const uint16_t*>(row)[x] >> (depth - 8) : row[x]);
            }
        }
    }
    av_frame_free(&frame);
    av_packet_free(&pkt);
    avcodec_free_context(&dec);
    avformat_close_input(&ic);
    return out;
}

// Writes `frames` frames of vertical bars, one colour each, and returns the file.
std::string WriteBars(TempDir& dir, const std::string& codec, VideoWriterParams::ColorRange range, bool cpuFrames,
                      const std::vector<std::array<uint8_t, 3>>& bars, int frames = 5) {
    VideoWriterParams params;
    params.width = 320;
    params.height = 64;
    params.fps = 20;
    params.cpuFrames = cpuFrames;
    params.videoCodec = codec;
    params.colorRange = range;
    const std::string file = dir.File(codec == "ProRes" ? "clip.mov" : "clip.mp4");
    VideoWriter writer(file, params, true);
    writer.setGetVideoCallback([&](VideoWriterFrame& vf, unsigned) {
        for (int i = 0; i < vf.width * vf.height; ++i) {
            const auto& c = bars[(i % vf.width) * bars.size() / vf.width];
            std::copy(c.begin(), c.end(), vf.rgbBuffer + i * 3);
        }
        return true;
    });
    writer.initialize();
    if (!writer.exportFrames(frames)) {
        return {};
    }
    writer.completeExport();
    return file;
}

// On a Mac, writes and reads with FFmpeg instead of AVFoundation.
struct UseFFmpeg {
#ifdef __APPLE__
    const bool was = VideoReader::IsHardwareAcceleratedVideo();
    UseFFmpeg() { VideoReader::SetHardwareAcceleratedVideo(false); }
    ~UseFFmpeg() { VideoReader::SetHardwareAcceleratedVideo(was); }
#endif
};

// Where the primaries, transfer and matrix bytes are in each ProRes frame header.
std::vector<size_t> ProResColourTags(const std::vector<uint8_t>& b) {
    const std::string id = "icpf";
    std::vector<size_t> out;
    for (auto it = std::search(b.begin(), b.end(), id.begin(), id.end()); it != b.end(); it = std::search(it + 4, b.end(), id.begin(), id.end())) {
        const size_t at = (size_t)(it - b.begin()) + 4 + 14;
        if (at + 3 <= b.size()) {
            out.push_back(at);
        }
    }
    return out;
}

std::vector<uint8_t> ReadBytes(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

} // namespace

TEST_CASE("Video writer: every ProRes frame is tagged like its file", "[media][video]") {
    // A ProRes decoder believes the frame header over the container.
    using Range = VideoWriterParams::ColorRange;
    const UseFFmpeg ffmpeg;
    const Range range = GENERATE(Range::Default, Range::Limited, Range::Full);
    const bool cpuFrames = GENERATE(false, true);
    CAPTURE((int)range, cpuFrames);
    TempDir dir;
    const std::string file = WriteBars(dir, "ProRes", range, cpuFrames, { { 255, 0, 0 }, { 0, 255, 0 } });
    REQUIRE(!file.empty());
    const std::vector<uint8_t> b = ReadBytes(file);
    const std::vector<size_t> tags = ProResColourTags(b);
    REQUIRE(tags.size() == 5);
    const int expected = range == Range::Default ? AVCOL_SPC_UNSPECIFIED : AVCOL_SPC_BT709;
    for (size_t at : tags) {
        CHECK((int)b[at] == expected);
        CHECK((int)b[at + 1] == expected);
        CHECK((int)b[at + 2] == expected);
    }
}

TEST_CASE("Video reader: ProRes frames without colour tags use those of the file", "[media][video]") {
    const UseFFmpeg ffmpeg;
    const bool frameTags = GENERATE(true, false);
    CAPTURE(frameTags);
    const std::vector<std::array<uint8_t, 3>> bars = { { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 255, 255, 0 } };
    TempDir dir;
    const std::string file = WriteBars(dir, "ProRes", VideoWriterParams::ColorRange::Limited, true, bars);
    REQUIRE(!file.empty());
    std::vector<uint8_t> b = ReadBytes(file);
    const std::vector<size_t> tags = ProResColourTags(b);
    REQUIRE(tags.size() == 5);
    for (size_t at : tags) {
        std::fill_n(b.begin() + at, 3, (uint8_t)(frameTags ? AVCOL_SPC_BT709 : AVCOL_SPC_UNSPECIFIED));
    }
    std::ofstream(file, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), (std::streamsize)b.size());

    VideoReader reader(file, 320, 64, false, true);
    REQUIRE(reader.IsValid());
    VideoFrame* frame = reader.GetNextFrame(0);
    REQUIRE(frame != nullptr);
    REQUIRE(frame->data != nullptr);
    REQUIRE(frame->format == VideoPixelFormat::RGB24);
    for (size_t i = 0; i < bars.size(); ++i) {
        const int x = (int)((2 * i + 1) * frame->width / (2 * bars.size()));
        const uint8_t* px = frame->data + (frame->height / 2) * frame->linesize + x * 3;
        for (int ch = 0; ch < 3; ++ch) {
            CAPTURE(i, ch, (int)bars[i][ch], (int)px[ch]);
            CHECK(std::abs((int)px[ch] - (int)bars[i][ch]) <= 12);
        }
    }
}

TEST_CASE("Video writer: MPEG-4 is written and tagged in the range asked for", "[media][video]") {
    // FFmpeg writes MPEG-4 on every platform.
    using Range = VideoWriterParams::ColorRange;
    const Range range = GENERATE(Range::Limited, Range::Full);
    const bool cpuFrames = GENERATE(false, true);
    CAPTURE((int)range, cpuFrames);
    const std::vector<int> greys = { 0, 64, 128, 192, 255 };
    std::vector<std::array<uint8_t, 3>> bars;
    for (int g : greys) {
        bars.push_back({ (uint8_t)g, (uint8_t)g, (uint8_t)g });
    }

    TempDir dir;
    const std::string file = WriteBars(dir, "MPEG-4", range, cpuFrames, bars);
    REQUIRE(!file.empty());
    const DecodedFrame f = DecodeFirst(file, (int)greys.size());
    REQUIRE(f.ok);
    CHECK(f.matrix == AVCOL_SPC_BT709);
    CHECK(f.range == (range == Range::Limited ? AVCOL_RANGE_MPEG : AVCOL_RANGE_JPEG));
    for (size_t i = 0; i < greys.size(); ++i) {
        const int expected = range == Range::Limited ? 16 + (greys[i] * 219 + 127) / 255 : greys[i];
        CAPTURE(greys[i], expected, f.luma[i]);
        CHECK(std::abs(f.luma[i] - expected) <= 3);
    }
}

#ifndef __APPLE__
TEST_CASE("Video writer: FFmpeg tags and converts the range asked for", "[media][video]") {
    using Range = VideoWriterParams::ColorRange;
    const std::string codec = GENERATE("H.264", "H.265");
    const Range range = GENERATE(Range::Default, Range::Limited, Range::Full);
    const bool cpuFrames = GENERATE(false, true);
    CAPTURE(codec, (int)range, cpuFrames);
    // Default keeps the writer's old choice: full for GPU frames, limited for CPU frames.
    const bool limited = range == Range::Limited || (range == Range::Default && cpuFrames);
    const std::vector<int> greys = { 0, 64, 128, 192, 255 };
    std::vector<std::array<uint8_t, 3>> bars;
    for (int g : greys) {
        bars.push_back({ (uint8_t)g, (uint8_t)g, (uint8_t)g });
    }

    TempDir dir;
    const std::string file = WriteBars(dir, codec, range, cpuFrames, bars);
    REQUIRE(!file.empty());
    const DecodedFrame f = DecodeFirst(file, (int)greys.size());
    REQUIRE(f.ok);
    CHECK(f.matrix == AVCOL_SPC_BT709);
    CHECK(f.range == (limited ? AVCOL_RANGE_MPEG : AVCOL_RANGE_JPEG));
    for (size_t i = 0; i < greys.size(); ++i) {
        const int expected = limited ? 16 + (greys[i] * 219 + 127) / 255 : greys[i];
        CAPTURE(greys[i], expected, f.luma[i]);
        CHECK(std::abs(f.luma[i] - expected) <= 2);
    }
}

TEST_CASE("Video writer: colours read back the way they were written", "[media][video]") {
    // Grey can't tell BT.601 from BT.709; saturated colours can. A video 64
    // pixels high with no colour tags is read as BT.601, so ProRes, which the
    // FFmpeg writer only tags when a range is asked for, must match either way.
    using Range = VideoWriterParams::ColorRange;
    const std::string codec = GENERATE("H.264", "ProRes");
    const Range range = GENERATE(Range::Default, Range::Limited, Range::Full);
    CAPTURE(codec, (int)range);
    const std::vector<std::array<uint8_t, 3>> bars = { { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 255, 255, 0 }, { 128, 128, 128 } };

    TempDir dir;
    const std::string file = WriteBars(dir, codec, range, true, bars);
    REQUIRE(!file.empty());
    VideoReader reader(file, 320, 64, false, true);
    REQUIRE(reader.IsValid());
    VideoFrame* frame = reader.GetNextFrame(0);
    REQUIRE(frame != nullptr);
    REQUIRE(frame->data != nullptr);
    REQUIRE(frame->format == VideoPixelFormat::RGB24);
    for (size_t i = 0; i < bars.size(); ++i) {
        const int x = (int)((2 * i + 1) * frame->width / (2 * bars.size()));
        const uint8_t* px = frame->data + (frame->height / 2) * frame->linesize + x * 3;
        for (int ch = 0; ch < 3; ++ch) {
            CAPTURE(i, ch, (int)bars[i][ch], (int)px[ch]);
            CHECK(std::abs((int)px[ch] - (int)bars[i][ch]) <= 12);
        }
    }
}
#endif

#ifdef __APPLE__
TEST_CASE("Video writer: AVFoundation keeps the midtones and the range asked for", "[media][video]") {
    using Range = VideoWriterParams::ColorRange;
    const std::string codec = GENERATE("H.264", "H.265", "ProRes");
    const Range range = GENERATE(Range::Default, Range::Limited, Range::Full);
    CAPTURE(codec, (int)range);
    const bool proRes = codec == "ProRes";
    const bool limited = proRes || range == Range::Limited; // ProRes is always limited
    const std::vector<int> greys = { 0, 64, 128, 192, 255 };

    VideoWriterParams params;
    params.width = 320;
    params.height = 64;
    params.fps = 20;
    params.cpuFrames = true;
    params.videoCodec = codec;
    params.colorRange = range;

    // The writer only picks AVFoundation while hardware video is on.
    struct HardwareVideo {
        bool was = VideoReader::IsHardwareAcceleratedVideo();
        HardwareVideo() { VideoReader::SetHardwareAcceleratedVideo(true); }
        ~HardwareVideo() { VideoReader::SetHardwareAcceleratedVideo(was); }
    } hardwareVideo;

    TempDir dir;
    const std::string file = dir.File(proRes ? "clip.mov" : "clip.mp4");
    {
        VideoWriter writer(file, params, true);
        writer.setGetVideoCallback([&](VideoWriterFrame& vf, unsigned) {
            for (int i = 0; i < vf.width * vf.height; ++i) {
                const int bar = (i % vf.width) * (int)greys.size() / vf.width;
                std::fill_n(vf.rgbBuffer + i * 3, 3, (uint8_t)greys[bar]);
            }
            return true;
        });
        writer.initialize();
        REQUIRE(writer.usingAVFoundation());
        REQUIRE(writer.exportFrames(5));
        writer.completeExport();
    }

    const DecodedFrame f = DecodeFirst(file, (int)greys.size());
    REQUIRE(f.ok);
    CHECK(f.matrix == AVCOL_SPC_BT709);
    if (!proRes) {
        CHECK(f.range == (limited ? AVCOL_RANGE_MPEG : AVCOL_RANGE_JPEG));
        if (__builtin_available(macOS 15.0, *)) {
            CHECK(f.transfer == AVCOL_TRC_IEC61966_2_1);
        } else {
            CHECK(f.transfer == AVCOL_TRC_BT709);
        }
    }
    for (size_t i = 0; i < greys.size(); ++i) {
        const int expected = limited ? 16 + (greys[i] * 219 + 127) / 255 : greys[i];
        CAPTURE(greys[i], expected, f.luma[i]);
        CHECK(std::abs(f.luma[i] - expected) <= 2);
    }
}
#endif
