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

#include <mutex>
#include <string>

#ifdef _WIN32

#ifdef _DEBUG
//#define D3D_DEBUG_INFO
#endif

// Must be defined before windows.h (via d3d11.h) to prevent winsock.h being
// included, which conflicts with winsock2.h included by other translation units.
#ifndef _WINSOCKAPI_
#define _WINSOCKAPI_
#endif

#include <d3d11.h>
#include <D2d1.h>
#include <D2d1helper.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

extern "C" {
#include <libavcodec/avcodec.h>
}

struct AVFrame;
class WVHRStatic;
class MFReadSampleCallback;

class WindowsHardwareVideoReader
{
    static WVHRStatic _init;
    uint32_t _nativeWidth = 0;
    uint32_t _nativeHeight = 0;
    uint32_t _width = 0;
    uint32_t _height = 0;
    uint32_t _duration = 0;
    uint32_t _frameMS = 0;
    uint32_t _curPos = 0;
    int64_t _framePos = -1;         // the position _frame's pixels are from
    bool _onLastFrame = false;      // the stream has ended and _frame is its last frame
    bool _findingLastFrame = false;
    uint32_t _stride = 0;
    bool _wantAlpha = false;
    AVFrame* _frame = nullptr;
    AVPixelFormat _pixelFormat = AV_PIX_FMT_RGB24;
    std::string _filename;

    IMFSourceReader* _reader = nullptr;
    IMFDXGIDeviceManager* _deviceManager = nullptr;
    ID3D11Device* _device = nullptr;

    // Reads are issued asynchronously and waited on with a deadline. The
    // synchronous form of ReadSample has no timeout, and a decoder that stops
    // producing samples parks the calling render thread in
    // WaitForSingleObject forever - with enough concurrent readers that is
    // every render thread, and the render never finishes.
    MFReadSampleCallback* _callback = nullptr;
    // A ReadSample has been issued whose result has not been taken. Set only by
    // IssueRead, cleared only by taking the result and by abandoning the
    // reader. Only one read may be outstanding per stream.
    bool _readPending = false;
    // A read result taken ahead of need, waiting to be consumed by frame
    // selection. When it carries a frame and the video processor is in use, it
    // is "prepared": already processed into _staging, with the GPU work
    // flushed, so serving it is a Map of work that has usually finished.
    // Nothing else writes _staging until the held result is consumed or
    // dropped, because frame selection always takes it first.
    //
    // _curPos moves only when frame selection consumes a result, so a read in
    // flight or held is invisible to frame selection, GetPos and the
    // end-of-video test: the same samples arrive in the same order and the
    // same frames are served.
    bool _held = false;
    bool _heldPrepared = false;
    HRESULT _heldStatus = S_OK;
    DWORD _heldFlags = 0;
    LONGLONG _heldTimestamp = 0;
    IMFSample* _heldSample = nullptr;
    // How far Media Foundation's times are ahead of the file's, in 100 ns units;
    // negative when they are behind. TakeRead takes it off every sample time and
    // Seek adds it, so nothing else sees Media Foundation's own times.
    LONGLONG _timeOffset = 0;
    // The last position Media Foundation will seek to, in its own times.
    LONGLONG _lastSeek = 0;
    // The first frame's time, when the file's edit list delays its video.
    uint32_t _firstFrameMS = 0;
    // The last real timestamp requested, and how far it moved forward from the
    // one before. A step of 0 (no request yet, just after a seek, or a move
    // backwards) means requests are not playing forward, and nothing is read
    // ahead.
    uint32_t _lastRequestMS = 0xFFFFFFFF;
    uint32_t _requestStepMS = 0;
    // Latched when hardware decode gives up on this file: a read past its
    // deadline, a seek that fails or stops advancing, or a read that errors or
    // yields a frame that cannot be extracted. Media Foundation does these
    // under load or on a stream the GPU cannot decode, and a reader that keeps
    // failing would otherwise hand the effect no video at all.
    bool _hardwareFailed = false;
    // Holds one of the limited hardware decoder slots. Handed to the cleanup
    // thread if this reader is abandoned, so the slot comes back only when the
    // decoder session actually does.
    bool _reservedDecoder = false;
    // Media Foundation cannot decode this file - no decoder for its container
    // or codec, or a decoder that opens it but cannot deliver its frames - as
    // opposed to failing for a reason that might not recur (no decoder slot,
    // device creation, a missing DLL, load).
    bool _formatUnsupported = false;

    // Direct D3D11 video-processor path.
    //
    // MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING hands YUV->RGB and the
    // downscale to a processor we cannot configure: it ignores every colour
    // attribute offered on the media types, and scales in a colour space that
    // measured ~18% brighter than swscale. Driving ID3D11VideoProcessor
    // ourselves is the same GPU work with the colour space stated explicitly.
    // MF is then used for decode only, which is what FFmpeg's d3d11va hwaccel
    // does too.
    bool _useVideoProcessor = false;
    ID3D11DeviceContext* _immediateContext = nullptr;
    ID3D11VideoDevice* _videoDevice = nullptr;
    ID3D11VideoContext* _videoContext = nullptr;
    ID3D11VideoProcessorEnumerator* _vpEnum = nullptr;
    ID3D11VideoProcessor* _videoProcessor = nullptr;
    ID3D11Texture2D* _vpOutput = nullptr;              // BGRA, target size, render target
    ID3D11VideoProcessorOutputView* _vpOutputView = nullptr;
    ID3D11Texture2D* _staging = nullptr;               // BGRA, target size, CPU readable
    // The picture inside the decoder's surface. Hardware decoders pad small
    // videos to a minimum surface (a 24x100 H.264 comes back as 192x112 on
    // NVIDIA) and round every size up to whole macroblocks (1080 -> 1088).
    RECT _pictureRect = {};

    template<class T>
    void SafeRelease(T** ppT)
    {
        if (*ppT) {
            (*ppT)->Release();
            *ppT = nullptr;
        }
    }
    HRESULT IssueRead();
    bool TakeRead(DWORD timeoutMS, HRESULT& status, DWORD& flags, LONGLONG& timestamp, IMFSample** sample);
    void ApplyEditList();
    bool IsBeforeStart(LONGLONG time) const;
    void ReadAhead();
    void DropHeld();
    void DropReadAhead(DWORD waitMS);
    bool QuiesceRead(uint32_t timestampMS);
    void AbandonReader();
    void HandleReadTimeout(uint32_t timestampMS);
    void HandleDecodeFailure(uint32_t timestampMS, const char* what);
    HRESULT SelectVideoStream(bool usenativeresolution, bool keepaspectratio);
    bool CanSeek() const;
    bool BitmapFromSample(IMFSample* sample, AVFrame* frame);
    bool InitVideoProcessor(DXGI_FORMAT inputFormat);
    bool BltFromSample(IMFSample* sample);
    bool BltToStaging(IMFSample* sample, bool logFailure);
    bool ReadStaging();
    AVFrame* LastFrame(uint32_t gracetime);
    void UpdatePictureRect(IMFMediaType* type);
    void ReleaseVideoProcessor();
    uint8_t GetPixelBytes() const;
    std::string DecodeDXGIReason(HRESULT reason) const;
    std::string DecodeReadFlags(DWORD flags) const;

public:
    WindowsHardwareVideoReader(const std::string& filename, bool wantAlpha, bool usenativeresolution, bool keepaspectratio, uint32_t maxwidth, uint32_t maxheight, AVPixelFormat pixelFormat);
    virtual ~WindowsHardwareVideoReader();
    bool IsOk() const;
    bool FormatUnsupported() const { return _formatUnsupported; }
    uint32_t GetFrames() const
    {
        if (_frameMS == 0)
            return 0;
        return GetDuration() / _frameMS;
    }
    uint32_t GetFrameMS() const
    {
        return _frameMS;
    }
    uint32_t GetWidth() const
    {
        return _width;
    }
    uint32_t GetHeight() const
    {
        return _height;
    }
    uint32_t GetNativeWidth() const
    {
        return _nativeWidth;
    }
    uint32_t GetNativeHeight() const
    {
        return _nativeHeight;
    }
    uint32_t GetDuration() const
    {
        return _duration;
    }
    bool Seek(uint32_t pos);
    uint32_t GetPos() const
    {
        return _curPos;
    }
    AVFrame* GetNextFrame(uint32_t timestampMS, uint32_t gracetime);
    static std::string DecodeMFError(HRESULT hr);

    // True once hardware decode has given up on this file. The caller must stop
    // using this reader and decode the file some other way.
    bool HasFailed() const { return _hardwareFailed; }

    // True while hardware decode is stood down after a read passed its deadline
    // - not merely failed. Opens skip Media Foundation for the duration rather
    // than pay the deadline again per file. The window expires, and lengthens
    // each time it is re-triggered, because this is load-driven and recovers:
    // standing it down permanently would cost a batch render every sequence
    // after the first bad one.
    static bool MediaFoundationInCooldown();

    // Hardware decoder slots. How many the driver will actually service is not
    // reported by any API - D3D11 and Media Foundation describe formats and
    // profiles, never session counts - so the limit starts unlimited and is
    // lowered each time decode fails with several readers open.
    static bool TryReserveDecoder();
    static void ReleaseDecoder();
};
#endif
