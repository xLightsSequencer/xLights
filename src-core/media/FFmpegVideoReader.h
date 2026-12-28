#pragma once

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "VideoReaderImpl.h"

#include <set>
#include <string>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}

#ifdef _WIN32
class WindowsHardwareVideoReader;
#endif

enum class WINHARDWARERENDERTYPE : int {
    DIRECX11_API = 0,
    FFMPEG_AUTO,
    FFMPEG_CUDA,
    FFMPEG_QSV,
    FFMPEG_VULKAN,
    FFMPEG_AMF,
    FFMPEG_D3D11VA
};

// What an MP4/MOV file's edit list does to its video, for a reader that may not
// apply the list as FFmpeg does. Times are in 100 ns units. All zero when
// nothing is known: the file could not be read, or is a fragmented one that no
// list moves earlier.
struct EditListShift {
    bool trimmed = false;         // it leaves out frames at the start; the rest is not worked out
    int64_t shift = 0;            // taken off a frame's stored time, gives the time it shows
    int64_t firstShown = 0;       // the time the first frame shows
    bool joined = false;          // it joins several parts of the video; the rest is not worked out
    bool negativeOffsets = false; // some frames show before the time they are stored under
    bool leadingFrames = false;   // some frames show before the first one stored

    // Whether Media Foundation applies an edit list depends on its version. For a
    // list that trims the start, its times don't say whether it did: it can give
    // every frame that was cut the time 0. And with negative composition offsets
    // it can move only some of the frames, so no one shift puts them right. Nor does
    // one for a list that joins parts. Leading frames may not decode, and then the
    // first frame Media Foundation gives is not the first the file has.
    bool NeedsFFmpeg() const {
        return trimmed || joined || (shift != 0 && negativeOffsets) || ((shift != 0 || firstShown != 0) && leadingFrames);
    }
};

class FFmpegVideoReader : public VideoReaderImpl {
public:
    FFmpegVideoReader(const std::string& filename, int maxwidth, int maxheight, bool keepaspectratio,
                      bool usenativeresolution, bool wantAlpha, bool bgr, bool wantsHWType, bool infoOnly = false);
    ~FFmpegVideoReader() override;

    void SetScaleAlgorithm(VideoScaleAlgorithm algorithm) override;
    int GetLengthMS() const override { return (int)_lengthMS; }
    void Seek(int timestampMS, bool readFrame) override;
    VideoFrame* GetNextFrame(int timestampMS, int gracetime) override;
    bool IsValid() const override { return _valid; }
    int GetWidth() const override { return _width; }
    int GetHeight() const override { return _height; }
    bool AtEnd() const override { return _atEnd; }
    int GetPos() override { return _curPos; }
    std::string GetFilename() const override { return _filename; }
    int GetPixelChannels() const override { return _wantAlpha ? 4 : 3; }

    // Whether Windows' Media Foundation is decoding, rather than FFmpeg.
    bool UsesMediaFoundation() const;

    // Static helpers used by VideoReader
    static long GetVideoLengthStatic(const std::string& filename);
    static EditListShift GetEditListShift(const std::string& filename);
    static void SetHardwareAcceleratedVideo(bool accel);
    static void SetHardwareRenderType(int type);
    static bool IsHardwareAcceleratedVideo() { return HW_ACCELERATION_ENABLED; }
    static int GetHardwareRenderType() { return static_cast<std::underlying_type_t<WINHARDWARERENDERTYPE>>(HW_ACCELERATION_TYPE); }
    static void InitHWAcceleration();

private:
    static bool HW_ACCELERATION_ENABLED;
    static WINHARDWARERENDERTYPE HW_ACCELERATION_TYPE;

    bool readFrame(int timestampMS, int* result = nullptr);
    void FlushDecoder();
    void SeekJoined(int64_t timestamp);
    void reopenContext(bool allowHWDecoder = true);
    void OpenWithFFmpeg(const std::string& filename, bool usenativeresolution, bool keepaspectratio, int maxwidth, int maxheight);
    void CropToPicture(AVFrame* f) const;
    void NoteSwsContextGeometry(const AVFrame* f);
#ifdef _WIN32
    // Swap a hardware reader that stopped responding for the software decoder,
    // mid-file. Returns true if the software path is ready to serve frames.
    bool FallBackFromHardwareReader();
    bool _usenativeresolution = false;
    bool _keepaspectratio = false;
#endif

    bool _wantsHWType = false;
    int _maxwidth = 0;
    int _maxheight = 0;
    bool _valid = false;
    double _lengthMS = 0;
    double _dtspersec = 0;
    long _frames = 0;
    int _frameMS = 50;
    int _keyFrameCount = 20;
    bool _wantAlpha = false;
    AVFormatContext* _formatContext = nullptr;
    AVCodecContext* _codecContext = nullptr;
    AVStream* _videoStream = nullptr;
    const AVCodec* _decoder = nullptr;
    AVBufferRef* _hw_device_ctx = nullptr;
    AVHWDeviceType _hwDeviceType = AV_HWDEVICE_TYPE_NONE;
    bool _hwDecodeConfirmed = false;
    void* hwDecoderCache = nullptr;
    int _streamIndex = 0;
    int _width = 0;
    int _height = 0;
    AVFrame* _dstFrame = nullptr;
    AVFrame* _dstFrame2 = nullptr;
    AVFrame* _srcFrame = nullptr;
    AVFrame* _srcFrame2 = nullptr;
    int _curPos = 0;
    int _firstFramePos = -1;
    SwsContext* _swsCtx = nullptr;
    // The geometry/format _swsCtx was built for. The context is cached across
    // frames but the decoder underneath it can be replaced (reopenContext, the
    // Windows hardware-reader fallback) and the destination size recomputed with
    // it, so it is only reusable while both ends still match.
    int _swsSrcWidth = 0;
    int _swsSrcHeight = 0;
    AVPixelFormat _swsSrcFmt = AVPixelFormat::AV_PIX_FMT_NONE;
    int _swsDstWidth = 0;
    int _swsDstHeight = 0;
    AVPixelFormat _swsDstFmt = AVPixelFormat::AV_PIX_FMT_NONE;
    AVPacket* _packet = nullptr;
    AVPixelFormat _pixelFmt;
    bool _atEnd = false;
    std::string _filename;
    bool _abort = false;
    bool _joined = false; // the edit list joins parts, so the index's times go back
    bool _draining = false; // the file has ended and the decoder is handing over the frames it held
    bool _onLastFrame = false; // it has handed over all of them, and _dstFrame is the last
    int _soughtMS = 0; // where the next frame decoded was sought; 0: the start, -1: it follows another
    bool _dtsDelayKnown = false;
    int _dtsDelay = 0; // how far the packet times run behind the frames that have only those
    int _nextFramePos = -1; // where a frame that comes without a time goes; -1: not known yet
    // Frames NVIDIA's decoder (h264_cuvid) holds that the file's edit list leaves
    // out. It gives them out; FFmpeg's own decoders drop them, and a later edit can
    // reuse their times, so for those nothing is kept here.
    std::set<int64_t> _cutFrames;
    bool _videoToolboxAccelerated;
    VideoScaleAlgorithm _scaleAlgorithm = VideoScaleAlgorithm::Default;
    bool _abandonHardwareDecode = false;
    #ifdef _WIN32
    WindowsHardwareVideoReader* _windowsHardwareVideoReader = nullptr;
    #endif

    // The VideoFrame returned to callers, populated from _dstFrame
    VideoFrame _videoFrame;
};
