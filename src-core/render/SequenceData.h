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

#include <atomic>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#ifdef __APPLE__
#define USE_MMAP_BLOCKS
#elif defined(LINUX)
#define USE_MMAP_BLOCKS
#else
//Windows
#endif

class SequenceData {
public:
    class FrameData {
        FrameData(const FrameData&) = delete;
        FrameData &operator=(const FrameData& d) = delete;
        
        static const unsigned char _constzero;
        unsigned char _zero;
        unsigned int _numChannels;
        unsigned char* _data;
        friend class SequenceData;
        
        FrameData() : _zero(0), _numChannels(0), _data(nullptr) {}
        FrameData(unsigned int nc, unsigned char *d) : _zero(0), _numChannels(nc), _data(d) {}

    public:
        FrameData(const FrameData && d) noexcept : _zero(d._zero), _numChannels(d._numChannels), _data(d._data) {}
        
        void Zero() {
            memset(_data, 0x00, _numChannels);
        }

        void Zero(unsigned int start, unsigned int count) {
            if (_data == nullptr) return;
            if (count < 1) return;
            if (start >= _numChannels) return;
            if (count > _numChannels - start) return;
            memset(&_data[start], 0x00, count);
        }
        
        [[nodiscard]] unsigned char& operator[](unsigned int channel)
        {
            assert(_zero == 0);
            return channel < _numChannels ? _data[channel] : _zero;
        }
        
        [[nodiscard]] const unsigned char* operator[](unsigned int channel) const
        {
            const unsigned char* cdata = _data;
            return channel < _numChannels ? &cdata[channel] : &_constzero;
        }
    };

    enum class BlockType {
        NORMAL,
        HUGE_PAGE,
        FILE_BACKED
    };
    class DataBlock {
        DataBlock(const DataBlock&d) = delete;
        DataBlock &operator=(const DataBlock& d) = delete;
    public:
        DataBlock(size_t s, unsigned char *d, BlockType bt) : size(s), data(d), type(bt) {}
        DataBlock(DataBlock&&d) noexcept : size(d.size), data(d.data), type(d.type) {d.data = nullptr; d.size = 0; d.type = BlockType::NORMAL;};
        ~DataBlock();
        
        size_t size;
        unsigned char * data;
        BlockType type;
    };
#ifdef USE_MMAP_BLOCKS
    static std::list<std::unique_ptr<DataBlock>> HUGE_BLOCK_CACHE;
#endif    
    FrameData _invalidFrame;
    std::vector<FrameData> _frames;
    std::list<std::unique_ptr<DataBlock>> _dataBlocks;
    
    unsigned int _bytesPerFrame;
    unsigned int _numChannels;
    unsigned int _numFrames;
    unsigned int _frameTime;

    SequenceData(const SequenceData&) = delete;  //make sure we cannot "copy" these
    SequenceData &operator=(const SequenceData& rgb) = delete;

    uint64_t _storageNeeded = 0;
    uint64_t _storageAvailable = 0;
    std::atomic<uint64_t> _version{ 0 };
    std::atomic<uint32_t> _layoutEdits{ 0 };
    std::atomic<uint32_t> _renderedLayoutEdits{ 0 };

    void Cleanup();
    // On success `reserve` is left holding the lock that keeps another init() from
    // passing its own check until this one's files exist.
    bool StorageHasRoomFor(uint64_t totalSize, bool wait, std::unique_lock<std::mutex>& reserve);
    unsigned char *checkBlockPtr(unsigned char *block, size_t sizeRemaining);
    static unsigned char *AllocBlock(size_t requested, size_t &szAllocated, BlockType &bt, bool fileBacked = false);
    static bool ShouldUseFileBacked(size_t totalSize);
public:
    SequenceData();
    virtual ~SequenceData();
    
    // Leaves the object empty (no frames, no channels) when the memory cannot be had,
    // or on iPad when the temporary files could outgrow the free storage. The space of
    // files just closed can take a moment to come back: waitForStorage checks again for
    // just under a second before giving up, so not for the main thread.
    void init(unsigned int numChannels, unsigned int numFrames, unsigned int frameTime, bool roundto4 = true, bool waitForStorage = false);
    // 0 = no limit. Caps every block init() gets, to reach its allocation-failure path.
    static void SetBlockSizeLimitForTesting(size_t limit);
    static void SetFileBackedForTesting(bool force);
    // Free storage init() and StorageToWrite() are told there is, checked on every platform;
    // -1 = ask the system.
    static void SetFreeStorageForTesting(int64_t bytes);
    // How many temporary files ZeroFileBackedBlocks and file-backed init() may open /
    // map before the next one fails; -1 = never.
    static void FailTempFilesForTesting(int opensBeforeFailure, int mapsBeforeFailure);
    // Zeroes every frame by swapping each file-backed block for a new sparse file at
    // the same address, so nothing is written and frame pointers stay valid. Returns
    // false, with the contents unspecified, when the caller has to clear the frames
    // itself (blocks that are not file-backed, or no temporary file to be had).
    // Aborts the process rather than leave a block's address range unmapped.
    bool ZeroFileBackedBlocks();
    // Successful ZeroFileBackedBlocks calls, process-wide.
    static std::atomic<uint64_t> fileBackedSwaps;
    // Whether whole pages are better written to the file than stored through its
    // mapping: only when the sequence is too big to stay in memory.
    [[nodiscard]] bool PrefersDirectWrites() const;
    // Stores len bytes of a frame from channel `start`. Whole pages go straight to the
    // file when there is one; src must then sit at the same offset in a
    // DIRECT_WRITE_PAGE as the frame's own bytes do, or the write is slow.
    void WriteFrame(unsigned int frame, size_t start, const unsigned char* src, size_t len);
    static constexpr size_t DIRECT_WRITE_PAGE = 16384;
    // WriteFrame calls that wrote to a file, process-wide.
    static std::atomic<uint64_t> directWrites;
    // How many of those writes succeed before the rest fail; -1 = never fail.
    static void FailDirectWritesForTesting(int writesBeforeFailure);
    // Free storage a render of some frames needs, and what there is.
    struct Storage {
        uint64_t needed = 0;
        uint64_t available = 0;
        [[nodiscard]] bool Enough() const { return available >= needed; }
        // "It needs 38.2 GB and 20.1 GB is free."
        [[nodiscard]] std::string Text() const;
    };
    // Whether StorageToWrite can ever say no: not for frames in memory, nor on iPad.
    [[nodiscard]] bool NeedsStorageToWrite() const;
    // For writing every channel of frames startFrame to endFrame. Needs nothing when the
    // frames are in memory. Frames whose temporary files already have their space need
    // none again, also when a render swaps those files for new ones, as the old ones give
    // theirs back; the whole sequence still needs the room a render takes besides.
    // wait: allow a second for the space of files just closed to come back; no wait when none were.
    // promisedFrames: frames outside that range that renders already started will write too.
    [[nodiscard]] Storage StorageToWrite(unsigned int startFrame, unsigned int endFrame, bool wait = false, unsigned int promisedFrames = 0) const;
    // Whether init() would keep this many bytes of frames in temporary files. Never on iPad,
    // where init() does its own storage check.
    [[nodiscard]] static bool KeptInFiles(uint64_t bytes);
    // As StorageToWrite, for filling frames that init() has yet to make. Waits the same way.
    [[nodiscard]] static Storage StorageToLoad(uint64_t bytes);
    // What the last init() needed and found when storage was too short; otherwise 0.
    [[nodiscard]] uint64_t StorageNeeded() const { return _storageNeeded; }
    [[nodiscard]] uint64_t StorageAvailable() const { return _storageAvailable; }
    // Differs from every earlier value, of any SequenceData, once the contents have
    // changed: init() and a finished render batch call MarkChanged(), and so must
    // anything else that fills in the frames. For what is worked out from many frames.
    [[nodiscard]] uint64_t Version() const { return _version.load(); }
    void MarkChanged();
    // Whether the layout changed after the last full render that ran to its end started, so
    // frames of the models that changed can be of the old ones.
    [[nodiscard]] bool LayoutIsNewer() const { return _renderedLayoutEdits.load() != _layoutEdits.load(); }
    void SetLayoutIsNewer(bool newer);
    // A full render takes LayoutEdits() before it starts and hands it to RenderedLayoutEdits() when it
    // has finished, not when it was stopped: only then do all the frames have those edits.
    [[nodiscard]] uint32_t LayoutEdits() const { return _layoutEdits.load(); }
    void RenderedLayoutEdits(uint32_t edits);
    unsigned int TotalTime() const { return _numFrames * _frameTime; }
    bool OK(unsigned int frame, unsigned int channel) const { return frame < _numFrames && channel < _numChannels; }
    
    [[nodiscard]] FrameData& operator[](unsigned int frame)
    {
        if (frame >= _numFrames) {
            return _invalidFrame;
        }
        return _frames[frame];
    }
    [[nodiscard]] const FrameData& operator[](unsigned int frame) const
    {
        if (frame >= _numFrames) {
            return _invalidFrame;
        }
        return _frames[frame];
    }
    
    [[nodiscard]] unsigned int NumChannels() const
    {
        return _numChannels;
    }
    [[nodiscard]] unsigned int NumFrames() const
    {
        return _numFrames;
    }
    [[nodiscard]] unsigned int FrameTime() const
    {
        return _frameTime;
    }
    [[nodiscard]] bool IsValidData() const
    {
        return !_dataBlocks.empty();
    }

    // encodes contents of SeqData in channel order
    [[nodiscard]] std::string base64_encode();
};
