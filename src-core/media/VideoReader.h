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

#include <cstdint>
#include <string>
#include "VideoFrame.h"
#include <functional>

class VideoReaderImpl;

class VideoReader
{
public:
    static bool IsVideoFile(const std::string &filename);
    static long GetVideoLength(const std::string& filename);
	// infoOnly: only the length and size will be asked for, so opening the file
	// need not decode its first frame.
	VideoReader(const std::string& filename, int width, int height, bool keepaspectratio, bool usenativeresolution = false,
                bool wantAlpha = false, bool bgr = false, bool wantsHardwareDecoderType = false, bool infoOnly = false);
	~VideoReader();
	int GetLengthMS() const;
	void Seek(int timestampMS, bool readFrame = true);
	VideoFrame* GetNextFrame(int timestampMS, int gracetime = 0);
	bool IsValid() const;
	int GetWidth() const;
	int GetHeight() const;
	bool AtEnd() const;
    int GetPos();
    std::string GetFilename() const;
    int GetPixelChannels() const;
    // Returns true if the underlying reader was able to retarget output to the
    // requested size in place. False means the caller should delete and reconstruct
    // the VideoReader with the new dimensions.
    bool Resize(int width, int height);
    // Corridor identity for decoder chain affinity (see VideoReaderImpl).
    void SetStreamGroup(uint64_t group);
    // True when GetNextFrame(t) is a pure function of t and the file, independent
    // of decode position, request order, and other readers on the same file
    // (AVFoundation). False for forward-decoding readers (FFmpeg).
    bool SupportsFrameIndependentAccess() const;
    static void SetHardwareAcceleratedVideo(bool accel);
    static void SetHardwareRenderType(int type);
    static bool IsHardwareAcceleratedVideo();
    static int GetHardwareRenderType();
    static void InitHWAcceleration();
    // Tests only: while set, every new VideoReader takes its implementation from
    // this factory instead of the platform decoder. Pass nullptr to clear.
    using ImplFactory = std::function<VideoReaderImpl*(const std::string& filename, int width, int height)>;
    static void SetImplFactoryForTests(ImplFactory factory);
private:
    VideoReaderImpl* _impl = nullptr;
    const char* _decoderTag = "?";   // XL_VIDEO_DUMP label
    int _dumpedFrames = 0;           // XL_VIDEO_DUMP budget for this reader
    int _readerId = 0;               // XL_VIDEO_TRACE: distinguishes concurrent
                                     // readers on the same file+size, whose
                                     // requests otherwise interleave in the log
};
