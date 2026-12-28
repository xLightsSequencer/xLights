/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <spdlog/fmt/fmt.h>

#include <log.h>

#include "utils/Base64.h"
#include "render/SequenceData.h"
#include "UtilFunctions.h"
#include "utils/AppCallbacks.h"

#ifdef USE_MMAP_BLOCKS
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#endif
#ifdef __APPLE__
#include <mach/vm_statistics.h>
#include <sys/sysctl.h>
#include <TargetConditionals.h>
#endif


const unsigned char SequenceData::FrameData::_constzero = 0;


// we'll keep the callocs below 1GB in size.  Should keep pressure off
// the VM to find a huge block of space, but still not waste much
// memory.  Most users sequences will likely fit in this anyway
static const size_t MAX_BLOCK_SIZE = 1024 * 1024 * 1024;
static std::atomic<size_t> BLOCK_SIZE_LIMIT_FOR_TESTING{ 0 };
static std::atomic<bool> FILE_BACKED_FOR_TESTING{ false };
static std::atomic<int64_t> FREE_STORAGE_FOR_TESTING{ -1 };
// How many more temporary files may be opened / mapped before each fails; -1 = never fail.
static std::atomic<int> TEMP_FILE_OPENS_LEFT_FOR_TESTING{ -1 };
static std::atomic<int> TEMP_FILE_MAPS_LEFT_FOR_TESTING{ -1 };
static std::atomic<int> DIRECT_WRITES_LEFT_FOR_TESTING{ -1 };

#ifdef USE_MMAP_BLOCKS
std::list<std::unique_ptr<SequenceData::DataBlock>> SequenceData::HUGE_BLOCK_CACHE;
#include <thread>
// OSX/Linux allows 2MB huge pages (or Superpages as they call them on OSX)
static const size_t LARGE_PAGE_SIZE = 2 * 1024 * 1024;
static bool firstSeq = true;
static std::mutex HUGE_BLOCK_LOCK;
#ifdef __APPLE__
static const size_t DEFAULT_HUGE_ALLOC_SIZE = 64 * 1024 * 1024;
#else
static const size_t DEFAULT_HUGE_ALLOC_SIZE = MAX_BLOCK_SIZE;
#endif
static size_t _hugePageAllocSize = DEFAULT_HUGE_ALLOC_SIZE;
static bool _hugePagesFailed;
#endif

SequenceData::SequenceData() : _invalidFrame()
{
#ifdef USE_MMAP_BLOCKS
    if (firstSeq) {
        firstSeq = false;
        std::thread([]{
            try {
                _hugePageAllocSize = 32 * 1024 * 1024;
                size_t blockSize = 0;
                BlockType type = BlockType::NORMAL;
                unsigned char* block = AllocBlock(32 * 1024 * 1024, blockSize, type);
                if (type == BlockType::HUGE_PAGE) {
                    _hugePageAllocSize = DEFAULT_HUGE_ALLOC_SIZE;
                    std::unique_lock<std::mutex> lock(HUGE_BLOCK_LOCK);
                    HUGE_BLOCK_CACHE.push_back(std::make_unique<DataBlock>(blockSize, block, type));
                    lock.unlock();
                } else {
                    // couldn't even get a small block, don't waste time trying larger blocks
                    munmap(block, blockSize);
                    return;
                }
                
                size_t sizeRemaining = MAX_BLOCK_SIZE;
                block = AllocBlock(sizeRemaining, blockSize, type);
                while (block) {
                    if (type == BlockType::HUGE_PAGE) {
                        std::unique_lock<std::mutex> lock(HUGE_BLOCK_LOCK);
                        HUGE_BLOCK_CACHE.push_back(std::make_unique<DataBlock>(blockSize, block, type));
                        lock.unlock();
                        if (blockSize > sizeRemaining) {
                            sizeRemaining -= blockSize;
                            block = AllocBlock(sizeRemaining, blockSize, type);
                        } else {
                            block = nullptr;
                        }
                    } else {
                        munmap(block, blockSize);
                        block = nullptr;
                    }
                }
            }
            catch (...)
            {
                // Huge page pre-allocation failed — release any blocks we
                // managed to map and mark huge pages as failed so AllocBlock
                // falls back to normal calloc allocations.
                std::unique_lock<std::mutex> lock(HUGE_BLOCK_LOCK);
                HUGE_BLOCK_CACHE.clear(); // ~DataBlock calls munmap
                lock.unlock();
                _hugePagesFailed = true;
            }
        }).detach();
    }
#endif
    _numFrames = 0;
    _numChannels = 0;
    _bytesPerFrame = 0;
    _frameTime = 50;
}

#ifdef USE_MMAP_BLOCKS
static bool InjectedFailure(std::atomic<int>& left) {
    int n = left.load();
    while (n > 0 && !left.compare_exchange_weak(n, n - 1)) {
    }
    return n == 0;
}

// The files behind every FILE_BACKED block in the process, by mapped address. They
// are sparse, so storage promised to one but not yet written still counts as free;
// keeping them open is what lets that be measured.
struct MappedFile {
    int fd;
    size_t size;
};
static std::mutex MAPPED_FILES_LOCK;
static std::map<unsigned char*, MappedFile>& MappedFiles() {
    // never destroyed: blocks with static lifetime release their files at exit
    static auto* files = new std::map<unsigned char*, MappedFile>();
    return *files;
}
// Held from a passed storage check until the files it was for are mapped.
static std::mutex STORAGE_RESERVE_LOCK;

// When a file last gave its space back, which can take a moment to count as free.
static std::atomic<std::chrono::steady_clock::rep> LAST_FILE_RELEASE{ 0 };

static bool ReleasedAFileJustNow() {
    const auto last = LAST_FILE_RELEASE.load();
    return last != 0 && std::chrono::steady_clock::now().time_since_epoch() - std::chrono::steady_clock::duration(last) < std::chrono::seconds(1);
}

static void ReleaseMappedFile(unsigned char* data) {
    std::unique_lock<std::mutex> lock(MAPPED_FILES_LOCK);
    auto it = MappedFiles().find(data);
    if (it != MappedFiles().end()) {
        close(it->second.fd);
        MappedFiles().erase(it);
        LAST_FILE_RELEASE = std::chrono::steady_clock::now().time_since_epoch().count();
    }
}

static uint64_t UnwrittenBytes(const MappedFile& file) {
    struct stat st;
    const uint64_t written = fstat(file.fd, &st) == 0 ? (uint64_t)st.st_blocks * 512 : 0;
    return written < file.size ? file.size - written : 0;
}

static uint64_t UnwrittenMappedFileBytes() {
    std::unique_lock<std::mutex> lock(MAPPED_FILES_LOCK);
    uint64_t unwritten = 0;
    for (const auto& [data, file] : MappedFiles()) {
        unwritten += UnwrittenBytes(file);
    }
    return unwritten;
}

static std::string TempFolder() {
    const char* tmp = std::getenv("TMPDIR");
    return tmp ? tmp : "/tmp";
}

// A new sparse temporary file of sz bytes, already unlinked so it goes with its
// last mapping. -1 when there is none to be had.
static int OpenTempFile(size_t sz) {
    if (InjectedFailure(TEMP_FILE_OPENS_LEFT_FOR_TESTING)) {
        return -1;
    }
    std::string tmpPath = TempFolder() + "/xlseqXXXXXX";
    int fd = mkstemp(tmpPath.data());
    if (fd < 0) {
        return -1;
    }
    unlink(tmpPath.c_str());
    fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef __APPLE__
    fcntl(fd, F_NOCACHE, 1); // for WriteFrame; stores through the mapping are not affected
#endif
    if (ftruncate(fd, sz) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

// Maps fd, at `fixed` (replacing what is mapped there) when given, and takes it over:
// ReleaseMappedFile closes it, or this does on failure.
static unsigned char* MapTempFile(int fd, size_t sz, unsigned char* fixed) {
    if (InjectedFailure(TEMP_FILE_MAPS_LEFT_FOR_TESTING)) {
        close(fd);
        return nullptr;
    }
    void* p = mmap(fixed, sz, PROT_READ | PROT_WRITE, MAP_SHARED | (fixed ? MAP_FIXED : 0), fd, 0);
    if (p == MAP_FAILED) {
        close(fd);
        return nullptr;
    }
    ReleaseMappedFile((unsigned char*)p);
    {
        std::unique_lock<std::mutex> lock(MAPPED_FILES_LOCK);
        MappedFiles()[(unsigned char*)p] = { fd, sz };
    }
    madvise(p, sz, MADV_SEQUENTIAL);
    return (unsigned char*)p;
}
#endif

void SequenceData::SetFileBackedForTesting(bool force) {
    FILE_BACKED_FOR_TESTING = force;
}

void SequenceData::FailTempFilesForTesting(int opensBeforeFailure, int mapsBeforeFailure) {
    TEMP_FILE_OPENS_LEFT_FOR_TESTING = opensBeforeFailure;
    TEMP_FILE_MAPS_LEFT_FOR_TESTING = mapsBeforeFailure;
}

std::atomic<uint64_t> SequenceData::fileBackedSwaps{ 0 };

bool SequenceData::ZeroFileBackedBlocks() {
#ifdef USE_MMAP_BLOCKS
    if (_dataBlocks.empty()) {
        return false;
    }
    for (const auto& b : _dataBlocks) {
        if (b->type != BlockType::FILE_BACKED) {
            return false;
        }
    }
    // All the files first: without them every block is left exactly as it was.
    std::vector<int> fds;
    for (const auto& b : _dataBlocks) {
        const int fd = OpenTempFile(b->size);
        if (fd < 0) {
            for (int f : fds) {
                close(f);
            }
            return false;
        }
        fds.push_back(fd);
    }
    bool ok = true;
    size_t next = 0;
    for (auto& b : _dataBlocks) {
        if (MapTempFile(fds[next++], b->size, b->data) == nullptr) {
            // A failed MAP_FIXED may already have removed the old mapping; never
            // leave a hole under live frame pointers.
            ok = false;
            if (mmap(b->data, b->size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE | MAP_FIXED, -1, 0) == MAP_FAILED) {
                // Render and playback threads hold pointers into this range, so
                // carrying on would fault at some unrelated later write.
                spdlog::critical("Could not remap {} bytes of sequence data; the frames have no memory behind them.", b->size);
                spdlog::default_logger()->flush();
                std::abort();
            }
            ReleaseMappedFile(b->data);
            b->type = BlockType::NORMAL;
        }
    }
    if (ok) {
        ++fileBackedSwaps;
    }
    return ok;
#else
    return false;
#endif
}

#ifdef __APPLE__
static bool OverHalfOfMemory(size_t totalSize) {
    int mib[2] = { CTL_HW, HW_MEMSIZE };
    uint64_t physMem = 0;
    size_t len = sizeof(physMem);
    sysctl(mib, 2, &physMem, &len, nullptr, 0);
    return physMem > 0 && totalSize > (physMem / 2);
}
#endif

bool SequenceData::PrefersDirectWrites() const {
#ifdef __APPLE__
    return FILE_BACKED_FOR_TESTING || OverHalfOfMemory((size_t)_bytesPerFrame * _numFrames);
#else
    return false;
#endif
}

std::atomic<uint64_t> SequenceData::directWrites{ 0 };

void SequenceData::FailDirectWritesForTesting(int writesBeforeFailure) {
    DIRECT_WRITES_LEFT_FOR_TESTING = writesBeforeFailure;
}

void SequenceData::WriteFrame(unsigned int frame, size_t start, const unsigned char* src, size_t len) {
    if (frame >= _numFrames || start > _numChannels || len > _numChannels - start) {
        return;
    }
    unsigned char* const dst = _frames[frame]._data + start;
#ifdef __APPLE__
    int fd = -1;
    size_t offset = 0;
    {
        std::unique_lock<std::mutex> lock(MAPPED_FILES_LOCK);
        auto it = MappedFiles().upper_bound(dst);
        if (it != MappedFiles().begin()) {
            --it;
            if (dst + len <= it->first + it->second.size) {
                // our own descriptor: a clear can close the file's during the write
                fd = fcntl(it->second.fd, F_DUPFD_CLOEXEC, 0);
                offset = dst - it->first;
            }
        }
    }
    if (fd >= 0) {
        const size_t head = std::min(len, (DIRECT_WRITE_PAGE - offset % DIRECT_WRITE_PAGE) % DIRECT_WRITE_PAGE);
        const size_t whole = (len - head) / DIRECT_WRITE_PAGE * DIRECT_WRITE_PAGE;
        errno = 0;
        const bool written = whole > 0 && !InjectedFailure(DIRECT_WRITES_LEFT_FOR_TESTING) &&
                             pwrite(fd, src + head, whole, (off_t)(offset + head)) == (ssize_t)whole;
        const int err = errno;
        close(fd);
        if (written) {
            // The part pages can hold other rows' channels.
            memcpy(dst, src, head);
            memcpy(dst + head + whole, src + head + whole, len - head - whole);
            ++directWrites;
            return;
        }
        if (whole > 0) {
            static std::atomic<bool> warned{ false };
            if (!warned.exchange(true)) {
                spdlog::warn("Could not write sequence data to its file ({}); storing it through the mapping.", err ? strerror(err) : "short write");
            }
        }
    }
#endif
    memcpy(dst, src, len);
}

bool SequenceData::ShouldUseFileBacked(size_t totalSize) {
    if (FILE_BACKED_FOR_TESTING) {
        return true;
    }
#if TARGET_OS_IOS
    return true; // always on iPad — jetsam is the constraint
#elif defined(__APPLE__)
    return OverHalfOfMemory(totalSize);
#else
    return false; // Linux/Windows: keep current behavior
#endif
}

void SequenceData::SetFreeStorageForTesting(int64_t bytes) {
    FREE_STORAGE_FOR_TESTING = bytes;
}

#ifdef USE_MMAP_BLOCKS
// Room for what else a render writes: the render cache and the fseq, and on a Mac the
// swap file, which grew by 3 GB in a 34 GB render with 16 GB of memory.
static uint64_t RenderExtraBytes(uint64_t totalSize) {
#if TARGET_OS_IOS
    const uint64_t most = 1024 * 1024 * 1024;
#else
    const uint64_t most = 4ULL * 1024 * 1024 * 1024;
#endif
    return std::min<uint64_t>(totalSize / 4, most);
}

// Free storage where the temporary files are; false when it can't be read.
static bool ReadFreeStorage(uint64_t& available) {
    const int64_t injected = FREE_STORAGE_FOR_TESTING;
    if (injected >= 0) {
        available = (uint64_t)injected;
        return true;
    }
    std::error_code ec;
    const auto space = std::filesystem::space(TempFolder(), ec);
    if (ec) {
        spdlog::warn("Could not read the free storage: {}", ec.message());
        return false;
    }
    available = space.available;
    return true;
}
#endif

std::string SequenceData::Storage::Text() const {
    // rounded so that the two never read the same
    const double tenth = 100.0 * 1000.0 * 1000.0;
    return fmt::format("It needs {:.1f} GB and {:.1f} GB is free.", std::ceil(needed / tenth) / 10.0, std::floor(available / tenth) / 10.0);
}

bool SequenceData::NeedsStorageToWrite() const {
#if defined(USE_MMAP_BLOCKS) && !TARGET_OS_IOS
    return std::any_of(_dataBlocks.begin(), _dataBlocks.end(), [](const auto& b) { return b->type == BlockType::FILE_BACKED; });
#else
    return false;
#endif
}

bool SequenceData::KeptInFiles(uint64_t bytes) {
#if defined(USE_MMAP_BLOCKS) && !TARGET_OS_IOS
    return bytes > 0 && ShouldUseFileBacked(bytes);
#else
    return false;
#endif
}

SequenceData::Storage SequenceData::StorageToLoad(uint64_t bytes) {
    Storage storage;
#if defined(USE_MMAP_BLOCKS) && !TARGET_OS_IOS
    if (!KeptInFiles(bytes)) {
        return storage;
    }
    while (true) {
        const uint64_t others = UnwrittenMappedFileBytes();
        uint64_t available = 0;
        if (!ReadFreeStorage(available)) {
            return Storage();
        }
        storage.needed = bytes + RenderExtraBytes(bytes);
        storage.available = available - std::min(available, others);
        if (storage.Enough() || !ReleasedAFileJustNow()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
#endif
    return storage;
}

SequenceData::Storage SequenceData::StorageToWrite(unsigned int startFrame, unsigned int endFrame, bool wait, unsigned int promisedFrames) const {
    Storage storage;
    // init() has already made sure of it on iPad.
#if defined(USE_MMAP_BLOCKS) && !TARGET_OS_IOS
    if (startFrame > endFrame || startFrame >= _numFrames) {
        return storage;
    }
    const uint64_t frames = std::min(endFrame, _numFrames - 1) - startFrame + 1;
    while (true) {
        // Both in one pass: a render's setup can swap the files of these frames for empty
        // ones at any moment (ZeroFileBackedBlocks), which must not look like someone else's.
        uint64_t own = 0;
        uint64_t others = 0; // storage promised to other sequence data isn't free
        bool fileBacked = false;
        {
            std::unique_lock<std::mutex> lock(MAPPED_FILES_LOCK);
            for (const auto& [data, file] : MappedFiles()) {
                const bool mine = std::any_of(_dataBlocks.begin(), _dataBlocks.end(), [data = data](const auto& b) { return b->data == data; });
                (mine ? own : others) += UnwrittenBytes(file);
                fileBacked = fileBacked || mine;
            }
        }
        uint64_t available = 0;
        if (!fileBacked || !ReadFreeStorage(available)) {
            return Storage();
        }
        const uint64_t toWrite = std::min<uint64_t>(own, (frames + promisedFrames) * _bytesPerFrame);
        storage.needed = toWrite + RenderExtraBytes(frames == _numFrames ? frames * _bytesPerFrame : toWrite);
        storage.available = available - std::min(available, others);
        if (storage.Enough() || !wait || !ReleasedAFileJustNow()) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
#endif
    return storage;
}

// iPadOS panics, restarting the iPad, when dirty pages of a mapped file have no
// storage to be written to. So does macOS, but there the frames are only looked at
// once they are written (see StorageToWrite): a sequence too big to render can
// still be opened and edited.
bool SequenceData::StorageHasRoomFor(uint64_t totalSize, bool wait, std::unique_lock<std::mutex>& reserve) {
#ifdef USE_MMAP_BLOCKS
#if !TARGET_OS_IOS
    if (FREE_STORAGE_FOR_TESTING < 0) {
        return true;
    }
#endif
    const uint64_t needed = totalSize + RenderExtraBytes(totalSize);
    uint64_t available = 0;
    // The space of files just unmapped can take a moment to come back.
    const int maxTries = wait ? 10 : 1;
    for (int tries = 1;; ++tries) {
        reserve = std::unique_lock<std::mutex>(STORAGE_RESERVE_LOCK);
        if (!ReadFreeStorage(available)) {
            return true;
        }
        available -= std::min(available, UnwrittenMappedFileBytes());
        if (available >= needed) {
            return true;
        }
        reserve.unlock();
        if (tries >= maxTries) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    _storageNeeded = needed;
    _storageAvailable = available;
    spdlog::error("Not enough free storage for the sequence data: {} MB needed, {} MB available.", needed / (1024 * 1024), available / (1024 * 1024));
    return false;
#else
    return true;
#endif
}

void SequenceData::SetBlockSizeLimitForTesting(size_t limit) {
    BLOCK_SIZE_LIMIT_FOR_TESTING = limit;
}

SequenceData::~SequenceData()
{
    Cleanup();
}

SequenceData::DataBlock::~DataBlock()
{
    if (data) {
#ifdef USE_MMAP_BLOCKS
        if (type == BlockType::FILE_BACKED) {
            ReleaseMappedFile(data);
        }
        munmap(data, size); // works for both anonymous, huge page, and file-backed mappings
#else
        free(data);
#endif
    }
}

void SequenceData::MarkChanged()
{
    static std::atomic<uint64_t> versions{ 0 };
    _version.store(++versions);
}

void SequenceData::Cleanup()
{
    MarkChanged();
    _frames.clear();
#ifdef USE_MMAP_BLOCKS
    for (auto& p : _dataBlocks) {
        if (p.get() && p.get()->type == BlockType::HUGE_PAGE) {
            //save these for later, HUGE_PAGE blocks are limited and hard to come by
            //so if we get any, we'll hold onto them
            std::unique_lock<std::mutex> lock(HUGE_BLOCK_LOCK);
            HUGE_BLOCK_CACHE.emplace_back(std::move(p));
        }
        // FILE_BACKED blocks are just munmap'd normally (via ~DataBlock) —
        // the unlinked temp file disappears automatically
    }
#endif

    _dataBlocks.clear();
    _invalidFrame._numChannels = 0;
    free(_invalidFrame._data);
    _invalidFrame._data = nullptr;
}

unsigned char* SequenceData::AllocBlock(size_t requested, size_t& szAllocated, BlockType &blockType, bool fileBacked)
{
    unsigned char* data = nullptr;
    size_t sz = requested;
    blockType = BlockType::NORMAL;
    // stands in for the smaller blocks the fallbacks below return under memory pressure
    const size_t testLimit = BLOCK_SIZE_LIMIT_FOR_TESTING;
#ifdef USE_MMAP_BLOCKS
    if (fileBacked) {
        if (sz > MAX_BLOCK_SIZE) {
            sz = MAX_BLOCK_SIZE;
        }
        if (testLimit != 0) {
            sz = std::min(sz, testLimit);
        }
        const int fd = OpenTempFile(sz);
        data = fd < 0 ? nullptr : MapTempFile(fd, sz, nullptr);
        if (data) {
            blockType = BlockType::FILE_BACKED;
            szAllocated = sz;
            return data;
        }
        // file-backed failed — fall through to anonymous mmap
        spdlog::warn("File-backed mmap failed for {} bytes, falling back to anonymous mmap", sz);
    }
#endif
    if (testLimit != 0) {
        szAllocated = std::min(sz, testLimit);
#ifdef USE_MMAP_BLOCKS
        data = (unsigned char*)mmap(nullptr, szAllocated, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
        return data == MAP_FAILED ? nullptr : data;
#else
        return (unsigned char*)calloc(1, szAllocated);
#endif
    }
#ifdef USE_MMAP_BLOCKS
    if (sz > MAX_BLOCK_SIZE) {
        sz = MAX_BLOCK_SIZE;
    } else {
        sz = sz - (sz % LARGE_PAGE_SIZE) + LARGE_PAGE_SIZE;
    }
    std::unique_lock<std::mutex> lock(HUGE_BLOCK_LOCK);
    if (!HUGE_BLOCK_CACHE.empty()) {
        std::unique_ptr<DataBlock> d = std::move(HUGE_BLOCK_CACHE.front());
        HUGE_BLOCK_CACHE.pop_front();
        data = d.get()->data;
        sz = d.get()->size;
        blockType = d.get()->type;
        szAllocated = sz;
        memset(data, 0, sz);
        d.get()->data = nullptr;
        return data;
    }
    lock.unlock();
    if (!_hugePagesFailed) {
#ifdef __APPLE__
        auto sw_start = std::chrono::steady_clock::now();
        //size_t origSize = sz;
        blockType = BlockType::HUGE_PAGE;
        size_t szToAlloc = sz;
        if (szToAlloc > _hugePageAllocSize) {
            szToAlloc = _hugePageAllocSize;
        }
        data = (unsigned char*)mmap(nullptr, szToAlloc,
            PROT_READ | PROT_WRITE,
            MAP_ANON | MAP_PRIVATE,
            VM_FLAGS_SUPERPAGE_SIZE_2MB, 0);
        if (data != MAP_FAILED) {
            sz = szToAlloc;
        }
        while (data == MAP_FAILED && (_hugePageAllocSize >= 16 * 1024 * 1024) && (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sw_start).count() < 1500)) {
            _hugePageAllocSize /= 2;
            data = (unsigned char*)mmap(nullptr, _hugePageAllocSize,
                PROT_READ | PROT_WRITE,
                MAP_ANON | MAP_PRIVATE,
                VM_FLAGS_SUPERPAGE_SIZE_2MB, 0);
            if (data != MAP_FAILED) {
                sz = _hugePageAllocSize;
            }
        }
        if (data == MAP_FAILED) {
            data = nullptr;
            _hugePagesFailed = true;
        }
        if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sw_start).count() > 2000) {
            //if its taking more than 2 seconds to get a huge block, we'll stop as we're obviously having memory constraints
            _hugePagesFailed = true;
        }
        //printf("OK:  %d    Fail:  %d   Size %zu     Requested:  %zu     Time:  %d\n", data != nullptr, _hugePagesFailed, sz, origSize, sw.Time() );
#else
        data = (unsigned char*)mmap(nullptr, sz,
            PROT_READ | PROT_WRITE,

            MAP_ANON | MAP_PRIVATE | MAP_HUGETLB,
            -1, 0);
#endif
    }
    if (data == nullptr || data == MAP_FAILED) {
        _hugePagesFailed = true;
        blockType = BlockType::NORMAL;
        if (sz > MAX_BLOCK_SIZE) {
            sz = MAX_BLOCK_SIZE;
        }
        //could not get a superpage, we'll use the regular 4K pages
        data = (unsigned char*)mmap(nullptr, sz,
            PROT_READ | PROT_WRITE,
            MAP_ANON | MAP_PRIVATE,
            -1, 0);
        if (data == nullptr || data == MAP_FAILED) {
            //could not allocate the block, we'll try a 128MB block
            if (sz > 1024 * 1024 * 128) {
                sz = 1024 * 1024 * 128;
                data = (unsigned char*)mmap(nullptr, sz,
                    PROT_READ | PROT_WRITE,
                    MAP_ANON | MAP_PRIVATE,
                    -1, 0);
            }
        }
        if (data == nullptr || data == MAP_FAILED) {
            data = nullptr;
        }
#ifdef LINUX
        if (data) {
            // let the transparent hugepage daemon know it can/should promote to
            // huge page if at all possible
            madvise(data, sz, MADV_HUGEPAGE);
        }
#endif
    }
#else
    if (sz > MAX_BLOCK_SIZE) {
        sz = MAX_BLOCK_SIZE;
    }
    data = (unsigned char*)calloc(1, sz);
    if (data == nullptr) {
        //could not allocate the block, we'll try a 128MB block
        if (sz > 1024 * 1024 * 128) {
            sz = 1024 * 1024 * 128;
            data = (unsigned char*)calloc(1, sz);
        }
        if (data == nullptr) {
            //still could not allocate the block, we'll try a 32MB block
            if (sz > 1024 * 1024 * 32) {
                sz = 1024 * 1024 * 32;
                data = (unsigned char*)calloc(1, sz);
            }
        }
    }
#endif

    szAllocated = sz;
    return data;
}

unsigned char *SequenceData::checkBlockPtr(unsigned char *block, size_t sizeRemaining) {
    
    assert(block != nullptr); // if this fails then we have a memory allocation error
    if (block == nullptr) {
        spdlog::critical("Error allocating memory for frame data. Frames={}, Channels={}, Memory={}.", _numFrames, _numChannels, sizeRemaining);
        spdlog::critical("***** THIS IS GOING TO CRASH *****");
        std::string settings = "Frames=" + std::to_string(_numFrames) + ", Channels=" + std::to_string(_numChannels) + ", Memory=" + std::to_string(sizeRemaining) + ".";
        DisplayError("Bad news ... xLights is about to crash because it could not get memory it needed. If you are running 32 bit xLights then moving to 64 bit will probably fix this. Alternatively look to reduce memory usage by shortening sequences and/or reducing channels.\n" + settings);
    } else {
        spdlog::debug("Memory allocated for frame data. Block={}, Frames={}, Channels={}, Memory={}.", _dataBlocks.size(), _numFrames, _numChannels, sizeRemaining);
    }
    return block;
}

void SequenceData::init(unsigned int numChannels, unsigned int numFrames, unsigned int frameTime, bool roundto4, bool waitForStorage)
{
    
    Cleanup();
    // Nothing until the storage check, which can wait, has passed: other threads
    // go by these counts.
    _numFrames = 0;
    _numChannels = 0;
    _bytesPerFrame = 0;
    _storageNeeded = 0;
    _storageAvailable = 0;
    _frameTime = frameTime;

    const unsigned int bytesPerFrame = roundTo4(numChannels);
    size_t sizeRemaining = (size_t)bytesPerFrame * (size_t)numFrames;
    const bool fileBacked = sizeRemaining > 0 && ShouldUseFileBacked(sizeRemaining);
    std::unique_lock<std::mutex> storageReserve;
    if (fileBacked && !StorageHasRoomFor(sizeRemaining, waitForStorage, storageReserve)) {
        return;
    }

    _numChannels = roundto4 ? bytesPerFrame : numChannels;
    _numFrames = numFrames;
    _bytesPerFrame = bytesPerFrame;

    if (numFrames > 0 && numChannels > 0) {
        _frames.reserve(numFrames);
        size_t blockSize = 0;
        if (fileBacked) {
            spdlog::debug("SequenceData using file-backed mmap for {} bytes ({} frames, {} channels)",
                         sizeRemaining, _numFrames, _numChannels);
        }

        BlockType type = BlockType::NORMAL;
        unsigned char* block = checkBlockPtr(AllocBlock(sizeRemaining, blockSize, type, fileBacked), sizeRemaining);
        _dataBlocks.push_back(std::make_unique<DataBlock>(blockSize, block, type));

        for (unsigned int frame = 0; frame < numFrames; ++frame) {
            if (blockSize < _bytesPerFrame) {
                block = checkBlockPtr(AllocBlock(sizeRemaining, blockSize, type, fileBacked), sizeRemaining);
                _dataBlocks.push_back(std::make_unique<DataBlock>(blockSize, block, type));
            }
            if (block == nullptr || blockSize < _bytesPerFrame) {
                // AllocBlock falls back to smaller blocks under memory pressure, and one
                // smaller than a frame cannot back it: hold no data rather than short frames.
                spdlog::critical("Could not allocate the sequence data. Frames={}, Channels={}, Memory={}.", _numFrames, _numChannels, sizeRemaining);
                Cleanup();
                _numFrames = 0;
                _numChannels = 0;
                _bytesPerFrame = 0;
                return;
            }
            _frames.push_back(FrameData(_numChannels, block));
            block += _bytesPerFrame;
            sizeRemaining -= _bytesPerFrame;
            blockSize -= _bytesPerFrame;
        }
    }
    else {
        spdlog::debug("Sequence memory released.");
        SetLayoutIsNewer(false);
    }
    _invalidFrame._data = (unsigned char*)calloc(1, _bytesPerFrame);
    _invalidFrame._numChannels = _numChannels;
}



void SequenceData::SetLayoutIsNewer(bool newer)
{
    if (newer) {
        ++_layoutEdits;
    } else {
        _renderedLayoutEdits = _layoutEdits.load();
    }
}

void SequenceData::RenderedLayoutEdits(uint32_t edits)
{
    // Not when a later render finished first, or the sequence was closed meanwhile.
    if (edits > _renderedLayoutEdits.load()) {
        _renderedLayoutEdits = edits;
    }
}

// This encodes the sequence data grouped by channel
std::string SequenceData::base64_encode()
{
    std::vector<uint8_t> data;
    data.reserve(NumChannels() * NumFrames());
    for (size_t channel = 0; channel < NumChannels(); channel++) {
        for (size_t frame = 0; frame < NumFrames(); frame++) {
            data.push_back((*this)[frame][channel]);
            }
        }
    return Base64::Encode(data.data(), data.size());
}
