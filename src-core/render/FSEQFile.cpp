// This #define must be before any #include's
#define _FILE_OFFSET_BITS 64
#define __STDC_FORMAT_MACROS

#include <algorithm>
#include <cstring>
#include <exception>
#include <memory>

#include <sys/stat.h>
#include <sys/types.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>

#ifdef _MSC_VER
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
int gettimeofday(struct timeval* tp, struct timezone* tzp) {
    // Note: some broken versions only have 8 trailing zero's, the correct epoch has 9 trailing zero's
    // This magic number is the number of 100 nanosecond intervals since January 1, 1601 (UTC)
    // until 00:00:00 January 1, 1970
    static const uint64_t EPOCH = ((uint64_t)116444736000000000ULL);

    SYSTEMTIME system_time;
    FILETIME file_time;
    uint64_t time;

    GetSystemTime(&system_time);
    SystemTimeToFileTime(&system_time, &file_time);
    time = ((uint64_t)file_time.dwLowDateTime);
    time += ((uint64_t)file_time.dwHighDateTime) << 32;

    tp->tv_sec = (long)((time - EPOCH) / 10000000L);
    tp->tv_usec = (long)(system_time.wMilliseconds * 1000);
    return 0;
}
#define ftello _ftelli64
#define fseeko _fseeki64

#else
#include <sys/time.h>
#include <unistd.h>
#endif

#include "FSEQFile.h"

#if defined(PLATFORM_OSX)
#define PLATFORM_UNKNOWN
#endif

#if __has_include(<log.h>) || __has_include("spdlog/spdlog.h") || __has_include(<spdlog/spdlog.h>)
#define PLATFORM_UNKNOWN
#include <log.h>
#include "spdlog/sinks/rotating_file_sink.h"
#include <spdlog/fmt/bundled/printf.h>
#include <spdlog/fmt/ostr.h>

using fmt::enums::format_as;

template<typename... Args>
static void LogErr(int i, const char* fmt, Args... args) {
    char buf[256];
    const char* nfmt = fmt;
    if (fmt[strlen(fmt) - 1] == '\n') {
        strcpy(buf, fmt);
        buf[strlen(fmt) - 1] = 0;
        nfmt = buf;
    }
    spdlog::error(fmt::sprintf(nfmt, args...));
}
template<typename... Args>
static void LogInfo(int i, const char* fmt, Args... args) {
    char buf[256];
    const char* nfmt = fmt;
    if (fmt[strlen(fmt) - 1] == '\n') {
        strcpy(buf, fmt);
        buf[strlen(fmt) - 1] = 0;
        nfmt = buf;
    }
    spdlog::info(fmt::sprintf(nfmt, args...));
}
template<typename... Args>
static void LogDebug(int i, const char* fmt, Args... args) {
    char buf[256];
    const char* nfmt = fmt;
    if (fmt[strlen(fmt) - 1] == '\n') {
        strcpy(buf, fmt);
        buf[strlen(fmt) - 1] = 0;
        nfmt = buf;
    }
    spdlog::debug(fmt::sprintf(nfmt, args...));
}

inline void AddSlowStorageWarning() {
    spdlog::warn("FSEQ Data Block not available - Likely slow storage");
    spdlog::warn("This is a warning, not an error.  It is likely that the FSEQ file is on a slow storage device.");
    spdlog::warn("If you are using a USB drive, please consider using a faster drive.");
}
#elif __has_include("fppversion.h")

// for FPP, use FPP logging
#include "Warnings.h"
#include "log.h"
inline void AddSlowStorageWarning() {
    WarningHolder::AddWarningTimeout("FSEQ Data Block not available - Likely slow storage", 90);
}
#else	
#define PLATFORM_UNKNOWN
template<typename... Args>
static void LogErr(int i, const char* fmt, Args... args) { }
template<typename... Args>
static void LogInfo(int i, const char* fmt, Args... args) { }
template<typename... Args>
static void LogDebug(int i, const char* fmt, Args... args) { }
inline void AddSlowStorageWarning() {}
#endif

#ifndef VB_SEQUENCE
#define VB_SEQUENCE 1
#define VB_ALL 0
#endif

#ifndef NO_ZSTD
#ifndef LINUX
//zstd on Debian 11 doesn't have the thread pool stuff
#define ZSTD_STATIC_LINKING_ONLY
#endif
#include <zstd.h>
#include <thread>
#include <future>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <exception>

#ifdef ZSTD_STATIC_LINKING_ONLY
class ZSTDThreadPoolHolder {
    struct POOL_ctx_s* pool = nullptr;
public:
    ZSTDThreadPoolHolder() {}
    ~ZSTDThreadPoolHolder() {
        if (pool) {
            ZSTD_freeThreadPool(pool);
        }
    }
    ZSTD_threadPool* getPool() {
        if (pool == nullptr) {
            pool = ZSTD_createThreadPool(std::thread::hardware_concurrency());
        }
        return pool;
    }
    
    static ZSTDThreadPoolHolder INSTANCE;
};
ZSTDThreadPoolHolder ZSTDThreadPoolHolder::INSTANCE;
#endif

#endif
#ifndef NO_ZLIB
#include <zlib.h>
#endif

using FrameData = FSEQFile::FrameData;

inline void DumpHeader(const char* title, unsigned char data[], int len) {
    int x = 0;
    char tmpStr[128];

    snprintf(tmpStr, 128, "%s: (%d bytes)\n", title, len);
    LogInfo(VB_ALL, tmpStr);

    for (int y = 0; y < len; y++) {
        if (x == 0) {
            snprintf(tmpStr, 128, "%06x: ", y);
        }
        snprintf(tmpStr + strlen(tmpStr), 128 - strlen(tmpStr), "%02x ", (int)(data[y] & 0xFF));
        x++;
        if (x == 16) {
            x = 0;
            snprintf(tmpStr + strlen(tmpStr), 128 - strlen(tmpStr), "\n");
            LogInfo(VB_ALL, tmpStr);
        }
    }
    if (x != 0) {
        snprintf(tmpStr + strlen(tmpStr), 128 - strlen(tmpStr), "\n");
        LogInfo(VB_ALL, tmpStr);
    }
}

inline uint64_t GetTime(void) {
    struct timeval now_tv;
    gettimeofday(&now_tv, NULL);
    return now_tv.tv_sec * 1000000LL + now_tv.tv_usec;
}

inline long roundTo4Internal(long i) {
    long remainder = i % 4;
    if (remainder == 0) {
        return i;
    }
    return i + 4 - remainder;
}

inline uint32_t read4ByteUInt(const uint8_t* data) {
    uint32_t r = (data[0]) + (data[1] << 8) + (data[2] << 16) + (data[3] << 24);
    return r;
}
inline uint32_t read3ByteUInt(const uint8_t* data) {
    uint32_t r = (data[0]) + (data[1] << 8) + (data[2] << 16);
    return r;
}
inline uint32_t read2ByteUInt(const uint8_t* data) {
    uint32_t r = (data[0]) + (data[1] << 8);
    return r;
}
inline void write2ByteUInt(uint8_t* data, uint32_t v) {
    data[0] = (uint8_t)(v & 0xFF);
    data[1] = (uint8_t)((v >> 8) & 0xFF);
}
inline void write3ByteUInt(uint8_t* data, uint32_t v) {
    data[0] = (uint8_t)(v & 0xFF);
    data[1] = (uint8_t)((v >> 8) & 0xFF);
    data[2] = (uint8_t)((v >> 16) & 0xFF);
}
inline void write4ByteUInt(uint8_t* data, uint32_t v) {
    data[0] = (uint8_t)(v & 0xFF);
    data[1] = (uint8_t)((v >> 8) & 0xFF);
    data[2] = (uint8_t)((v >> 16) & 0xFF);
    data[3] = (uint8_t)((v >> 24) & 0xFF);
}

static const int V1FSEQ_MINOR_VERSION = 0;
static const int V1FSEQ_MAJOR_VERSION = 1;

static const int V2FSEQ_MINOR_VERSION = 0;
static const int V2FSEQ_MAJOR_VERSION = 2;

static const int V1ESEQ_MINOR_VERSION = 0;
static const int V1ESEQ_MAJOR_VERSION = 2;
static const int V1ESEQ_HEADER_IDENTIFIER = 'E';
static const int V1ESEQ_CHANNEL_DATA_OFFSET = 20;
static const int V1ESEQ_STEP_TIME = 50;

FSEQFile* FSEQFile::openFSEQFile(const std::string& fn) {
    FILE* seqFile = fopen((const char*)fn.c_str(), "rb");
    if (seqFile == NULL) {
        LogErr(VB_SEQUENCE, "Error pre-reading FSEQ file (%s), fopen returned NULL\n", fn.c_str());
        return nullptr;
    }

    fseeko(seqFile, 0L, SEEK_SET);

    // An initial read request of 8 bytes covers the file identifier, version fields and channel data offset
    // This is the minimum needed to validate the file and prepare the proper sized buffer for a larger read
    static const int initialReadLen = 8;

    unsigned char headerPeek[initialReadLen];
    int bytesRead = fread(headerPeek, 1, initialReadLen, seqFile);
#ifndef PLATFORM_UNKNOWN
    posix_fadvise(fileno(seqFile), 0, 0, POSIX_FADV_SEQUENTIAL);
    posix_fadvise(fileno(seqFile), 0, 1024 * 1024, POSIX_FADV_WILLNEED);
#endif

    // Validate bytesRead covers at least the initial read length
    if (bytesRead < initialReadLen) {
        LogErr(VB_SEQUENCE, "Error pre-reading FSEQ file (%s) header, required %d bytes but read %d\n", fn.c_str(), initialReadLen, bytesRead);
        DumpHeader("File hader peek:", headerPeek, bytesRead);
        fclose(seqFile);
        return nullptr;
    }

    // Validate the 4 byte file format identifier is supported
    if ((headerPeek[0] != 'P' && headerPeek[0] != 'F' && headerPeek[0] != V1ESEQ_HEADER_IDENTIFIER) || headerPeek[1] != 'S' || headerPeek[2] != 'E' || headerPeek[3] != 'Q') {
        LogErr(VB_SEQUENCE, "Error pre-reading FSEQ file (%s) header, invalid identifier\n", fn.c_str());
        DumpHeader("File header peek:", headerPeek, bytesRead);
        fclose(seqFile);
        return nullptr;
    }

    uint64_t seqChanDataOffset = read2ByteUInt(&headerPeek[4]);
    int seqVersionMinor = headerPeek[6];
    int seqVersionMajor = headerPeek[7];

    // Test for a ESEQ file (identifier[0] == 'E')
    // ESEQ files are uncompressed V2 FSEQ files with a custom header
    if (headerPeek[0] == V1ESEQ_HEADER_IDENTIFIER) {
        seqChanDataOffset = V1ESEQ_CHANNEL_DATA_OFFSET;
        seqVersionMajor = V1ESEQ_MAJOR_VERSION;
        seqVersionMinor = V1ESEQ_MINOR_VERSION;
    }

    // Validate offset is large enough to hold the initial header we already read.
    // A value of 0 or less than initialReadLen means the file is corrupt.
    if (seqChanDataOffset < (uint64_t)initialReadLen) {
        LogErr(VB_SEQUENCE, "Error pre-reading FSEQ file (%s) header, channel data offset %llu too small\n", fn.c_str(), (unsigned long long)seqChanDataOffset);
        fclose(seqFile);
        return nullptr;
    }

    // The ctors index fixed header fields directly, so require at least the
    // bytes they touch: base reads [18] (normal) or [8..11] (ESEQ), V2 reads
    // [20],[21],[22],[24..31], V2-ESEQ reads [12..19].
    uint64_t minHeaderSize = 19;
    if (headerPeek[0] == V1ESEQ_HEADER_IDENTIFIER) {
        minHeaderSize = 20;
    } else if (seqVersionMajor == V2FSEQ_MAJOR_VERSION) {
        minHeaderSize = 32;
    }
    if (seqChanDataOffset < minHeaderSize) {
        LogErr(VB_SEQUENCE, "Error reading FSEQ file (%s) header, channel data offset %" PRIu64 " is below minimum %d bytes, file is truncated\n",
               fn.c_str(), seqChanDataOffset, (int)minHeaderSize);
        DumpHeader("File header peek:", headerPeek, bytesRead);
        fclose(seqFile);
        return nullptr;
    }

    // Read the full header size (beginning at 0 and ending at seqChanDataOffset)
    std::vector<uint8_t> header(seqChanDataOffset);
    fseeko(seqFile, 0L, SEEK_SET);
    bytesRead = fread(&header[0], 1, seqChanDataOffset, seqFile);

    if ((uint64_t)bytesRead != seqChanDataOffset) {
        LogErr(VB_SEQUENCE, "Error reading FSEQ file (%s) header, length is %d bytes but read %d\n", fn.c_str(), seqChanDataOffset, bytesRead);
        DumpHeader("File header:", &header[0], bytesRead);
        fclose(seqFile);
        return nullptr;
    }

    // Validate the major version is supported
    // Return a file wrapper to handle version specific metadata
    FSEQFile* file = nullptr;
    if (seqVersionMajor == V1FSEQ_MAJOR_VERSION) {
        file = new V1FSEQFile(fn, seqFile, header);
    } else if (seqVersionMajor == V2FSEQ_MAJOR_VERSION) {
        file = new V2FSEQFile(fn, seqFile, header);
    } else {
        LogErr(VB_SEQUENCE, "Error opening FSEQ file (%s), unknown version %d.%d\n", fn.c_str(), seqVersionMajor, seqVersionMinor);
        DumpHeader("File header:", &header[0], bytesRead);
        fclose(seqFile);
        return nullptr;
    }

    file->dumpInfo();
    return file;
}
FSEQFile* FSEQFile::createFSEQFile(const std::string& fn,
                                   int version,
                                   CompressionType ct,
                                   int level) {
    if (version == V1FSEQ_MAJOR_VERSION) {
        V1FSEQFile* f = new V1FSEQFile(fn);
        if (!f->m_seqFile) {
            delete f;
            f = nullptr;
        }
        return f;
    } else if (version == V2FSEQ_MAJOR_VERSION) {
        V2FSEQFile* f = new V2FSEQFile(fn, ct, level);
        if (!f->m_seqFile) {
            delete f;
            f = nullptr;
        }
        return f;
    }
    LogErr(VB_SEQUENCE, "Error creating FSEQ file (%s), unknown version %d\n", fn.c_str(), version);
    return nullptr;
}
std::string FSEQFile::getMediaFilename(const std::string& fn) {
    std::unique_ptr<FSEQFile> file(FSEQFile::openFSEQFile(fn));
    if (file) {
        return file->getMediaFilename();
    }
    return "";
}
std::string FSEQFile::getMediaFilename() const {
    for (auto& a : m_variableHeaders) {
        if (a.code[0] == 'm' && a.code[1] == 'f') {
            // file data: not necessarily NUL terminated
            const char* d = (const char*)a.data.data();
            size_t len = strnlen(d, a.data.size());
            if (len == 0) {
                continue;
            }
            return std::string(d, len);
        }
    }
    return "";
}

static const int FSEQ_DEFAULT_STEP_TIME = 50;
static const int FSEQ_VARIABLE_HEADER_SIZE = 4;

FSEQFile::FSEQFile(const std::string& fn) :
    m_filename(fn),
    m_uniqueId(0),
    m_seqNumFrames(0),
    m_seqChannelCount(0),
    m_seqStepTime(FSEQ_DEFAULT_STEP_TIME),
    m_variableHeaders(),
    m_seqFileSize(0),
    m_seqChanDataOffset(0),
    m_memoryBuffer(),
    m_memoryBufferPos(0) {
    if (fn == "-memory-") {
        m_seqFile = nullptr;
        m_memoryBuffer.reserve(1024 * 1024);
    } else {
        m_seqFile = fopen((const char*)fn.c_str(), "wb");
        m_writeFailed = m_seqFile == nullptr;
    }
}

void FSEQFile::dumpInfo(bool indent) {
    char ind[5] = "    ";
    if (!indent) {
        ind[0] = 0;
    }
    LogDebug(VB_SEQUENCE, "%sSequence File Information\n", ind);
    LogDebug(VB_SEQUENCE, "%sseqFilename           : %s\n", ind, m_filename.c_str());
    LogDebug(VB_SEQUENCE, "%sseqVersion            : %d.%d\n", ind, m_seqVersionMajor, m_seqVersionMinor);
    LogDebug(VB_SEQUENCE, "%sseqChanDataOffset     : %d\n", ind, m_seqChanDataOffset);
    LogDebug(VB_SEQUENCE, "%sseqChannelCount       : %d\n", ind, m_seqChannelCount);
    LogDebug(VB_SEQUENCE, "%sseqNumPeriods         : %d\n", ind, m_seqNumFrames);
    LogDebug(VB_SEQUENCE, "%sseqStepTime           : %dms\n", ind, m_seqStepTime);
}

void FSEQFile::initializeFromFSEQ(const FSEQFile& fseq) {
    m_seqNumFrames = fseq.m_seqNumFrames;
    m_seqChannelCount = fseq.m_seqChannelCount;
    m_seqStepTime = fseq.m_seqStepTime;
    m_variableHeaders = fseq.m_variableHeaders;
    m_uniqueId = fseq.m_uniqueId;

    if (fseq.getVersionMajor() >= 2) {
        const V2FSEQFile *v2 = dynamic_cast<const V2FSEQFile*>(&fseq);
        if (!v2->m_sparseRanges.empty()) {
            for (auto &a : v2->m_sparseRanges) {
                m_seqChannelCount = std::max(m_seqChannelCount, (a.first + a.second));
            }
        }
    }
}

FSEQFile::FSEQFile(const std::string& fn, FILE* file, const std::vector<uint8_t>& header) :
    m_filename(fn),
    m_uniqueId(0),
    m_seqFile(file),
    m_memoryBuffer(),
    m_memoryBufferPos(0) {
    fseeko(m_seqFile, 0L, SEEK_END);
    m_seqFileSize = ftello(m_seqFile);
    fseeko(m_seqFile, 0L, SEEK_SET);

    if (header[0] == V1ESEQ_HEADER_IDENTIFIER) {
        m_seqChanDataOffset = V1ESEQ_CHANNEL_DATA_OFFSET;
        m_seqVersionMinor = V1ESEQ_MINOR_VERSION;
        m_seqVersionMajor = V1ESEQ_MAJOR_VERSION;
        m_seqChannelCount = read4ByteUInt(&header[8]);
        m_seqStepTime = V1ESEQ_STEP_TIME;
        // Both operands come straight out of the file and openFSEQFile() only
        // validates the 'ESEQ' magic, so a truncated or corrupt effect file
        // reaches here unfiltered.  A zero channel count divides by zero, and a
        // file shorter than the header underflows the unsigned subtraction into
        // a huge frame count.  Report either as an empty sequence.
        if (m_seqChannelCount == 0 || m_seqFileSize < (uint64_t)V1ESEQ_CHANNEL_DATA_OFFSET) {
            LogErr(VB_SEQUENCE, "Invalid ESEQ file %s: %u channels, %" PRIu64 " bytes\n",
                   m_filename.c_str(), m_seqChannelCount, m_seqFileSize);
            m_seqNumFrames = 0;
        } else {
            m_seqNumFrames = (m_seqFileSize - V1ESEQ_CHANNEL_DATA_OFFSET) / m_seqChannelCount;
        }
    } else {
        m_seqChanDataOffset = read2ByteUInt(&header[4]);
        m_seqVersionMinor = header[6];
        m_seqVersionMajor = header[7];
        m_seqChannelCount = read4ByteUInt(&header[10]);
        m_seqNumFrames = read4ByteUInt(&header[14]);
        m_seqStepTime = header[18];
        // One unvalidated byte out of the file that every consumer divides by.
        // Clamp it here, where it enters the program, rather than at each divide.
        if (m_seqStepTime <= 0) {
            LogErr(VB_SEQUENCE, "Invalid FSEQ file %s: step time %d, using %dms\n",
                   m_filename.c_str(), m_seqStepTime, FSEQ_DEFAULT_STEP_TIME);
            m_seqStepTime = FSEQ_DEFAULT_STEP_TIME;
        }
    }
}
FSEQFile::~FSEQFile() {
    if (m_seqFile) {
        fclose(m_seqFile);
    }
}

int FSEQFile::seek(uint64_t location, int origin) {
    if (m_seqFile) {
        return fseeko(m_seqFile, location, origin);
    } else if (origin == SEEK_SET) {
        m_memoryBufferPos = location;
    } else if (origin == SEEK_CUR) {
        m_memoryBufferPos += location;
    } else if (origin == SEEK_END) {
        m_memoryBufferPos = m_memoryBuffer.size();
    }
    return 0;
}

uint64_t FSEQFile::tell() {
    if (m_seqFile) {
        return ftello(m_seqFile);
    }
    return m_memoryBufferPos;
}

uint64_t FSEQFile::write(const void* ptr, uint64_t size) {
    if (m_seqFile) {
        const uint64_t written = fwrite(ptr, 1, size, m_seqFile);
        if (written != size && !m_writeFailed.exchange(true)) {
            LogErr(VB_SEQUENCE, "Error writing %s, the drive may be full\n", m_filename.c_str());
        }
        return written;
    }
    if ((m_memoryBufferPos + size) > m_memoryBuffer.size()) {
        m_memoryBuffer.resize(m_memoryBufferPos + size);
    }
    memcpy(&m_memoryBuffer[m_memoryBufferPos], ptr, size);
    m_memoryBufferPos += size;
    return size;
}

uint64_t FSEQFile::read(void* ptr, uint64_t size) {
    return fread(ptr, 1, size, m_seqFile);
}

void FSEQFile::preload(uint64_t pos, uint64_t size) {
#ifndef PLATFORM_UNKNOWN
    if (posix_fadvise(fileno(m_seqFile), pos, size, POSIX_FADV_WILLNEED) != 0) {
        LogErr(VB_SEQUENCE, "Could not advise kernel %d  size: %d\n", (int)pos, (int)size);
    }
#endif
}

inline bool isRecognizedStringVariableHeader(uint8_t a, uint8_t b) {
    // mf - media filename
    // sp - sequence producer
    // see https://github.com/FalconChristmas/fpp/blob/master/docs/FSEQ_Sequence_File_Format.txt#L48 for more information
    return (a == 'm' && b == 'f') || (a == 's' && b == 'p');
}
inline bool isRecognizedBinaryVariableHeader(uint8_t a, uint8_t b) {
    // FC - FPP Commands
    // FE - FPP Effects
    // ED - Extended data
    return (a == 'F' && b == 'C') || (a == 'F' && b == 'E') || (a == 'E' && b == 'D');
}

void FSEQFile::parseVariableHeaders(const std::vector<uint8_t>& header, int readIndex) {
    const int VariableCodeSize = 2;
    const int VariableLengthSize = 2;

    // when encoding, the header size is rounded to the nearest multiple of 4
    // this comparison ensures that there is enough bytes left to at least constitute a 2 byte length + 2 byte code
    while (readIndex + FSEQ_VARIABLE_HEADER_SIZE < (int)header.size()) {
        int dataLength = read2ByteUInt(&header[readIndex]);
        readIndex += VariableLengthSize;

        uint8_t code0 = header[readIndex];
        uint8_t code1 = header[readIndex + 1];
        readIndex += VariableCodeSize;

        VariableHeader vheader;
        vheader.code[0] = code0;
        vheader.code[1] = code1;
        if (dataLength <= FSEQ_VARIABLE_HEADER_SIZE) {
            // empty data, advance only the length of the 2 byte code
            LogInfo(VB_SEQUENCE, "VariableHeader has 0 length data: %c%c", code0, code1);
        } else if (code0 == 'E' && code1 == 'D') {
            // The actual data is elsewhere in the file
            // The 2-byte code + 8-byte offset + 4-byte length below need 14
            // bytes; a truncated ED block would otherwise read past the header.
            if (readIndex + 14 > (int)header.size()) {
                LogErr(VB_SEQUENCE, "VariableHeader 'ED' is truncated, %d bytes remain but 14 needed\n",
                       (int)header.size() - readIndex);
                return;
            }
            code0 = header[readIndex];
            code1 = header[readIndex + 1];
            readIndex += VariableCodeSize;
            vheader.code[0] = code0;
            vheader.code[1] = code1;
            vheader.extendedData = true;

            uint64_t offset;
            memcpy(&offset, &header[readIndex], 8);
            uint32_t len;
            memcpy(&len, &header[readIndex + 8], 4);
            readIndex += 12;

            // offset/len come straight from the file: an unchecked length is a
            // multi-GB allocation from a tiny file.  Never read past EOF.
            if (offset >= m_seqFileSize) {
                LogErr(VB_SEQUENCE, "VariableHeader '%c%c' extended data offset %" PRIu64 " is past the end of the file\n", code0, code1, offset);
                m_variableHeaders.push_back(vheader);
                continue;
            }
            uint64_t toRead = len;
            if (toRead > m_seqFileSize - offset) {
                toRead = m_seqFileSize - offset;
            }
            vheader.data.resize(toRead);

            uint64_t t = tell();
            seek(offset, SEEK_SET);
            uint64_t got = read(vheader.data.data(), toRead);
            if (got < toRead) {
                vheader.data.resize(got);
            }
            seek(t, SEEK_SET);
        } else if (readIndex + (dataLength - FSEQ_VARIABLE_HEADER_SIZE) > (int)header.size()) {
            // ensure the data length is contained within the header
            // this is primarily protection against hand modified, or corrupted, sequence files
            LogErr(VB_SEQUENCE, "VariableHeader '%c%c' has out of bounds data length: %d bytes, max length: %d bytes\n",
                   code0, code1, readIndex + dataLength, header.size());

            // there is no reasonable way to recover from this error - the reported dataLength is longer than possible
            // return from parsing variable headers and let the program attempt to read the rest of the file
            return;
        } else {
            // log when reading unrecongized variable headers
            dataLength -= FSEQ_VARIABLE_HEADER_SIZE;
            if (!isRecognizedStringVariableHeader(code0, code1)) {
                if (!isRecognizedBinaryVariableHeader(code0, code1)) {
                    LogDebug(VB_SEQUENCE, "Unrecognized VariableHeader code: %c%c, length: %d bytes\n", code0, code1, dataLength);
                }
            } else {
                // print a warning if the data is not null terminated
                // this is to assist debugging potential string related issues
                // the data is not forcibly null terminated to avoid mutating unknown data
                if ((int)header.size() < readIndex + dataLength) {
                    LogErr(VB_SEQUENCE, "VariableHeader %c%c data exceeds header buffer size!  %d > %d\n",
                           code0, code1, (readIndex + dataLength), header.size());
                } else if (header[readIndex + dataLength - 1] != '\0') {
                    LogErr(VB_SEQUENCE, "VariableHeader %c%c data is not NULL terminated!\n", code0, code1);
                }
            }

            vheader.data.resize(dataLength);
            memcpy(&vheader.data[0], &header[readIndex], dataLength);


            LogDebug(VB_SEQUENCE, "Read VariableHeader: %c%c, length: %d bytes\n", vheader.code[0], vheader.code[1], dataLength);

            // advance the length of the data
            // readIndex now points at the next VariableHeader's length (if any)
            readIndex += dataLength;
        }
        m_variableHeaders.push_back(vheader);
    }
}
void FSEQFile::finalize() {
    if (m_seqFile && (fflush(m_seqFile) != 0 || ferror(m_seqFile)) && !m_writeFailed.exchange(true)) {
        LogErr(VB_SEQUENCE, "Error writing %s, the drive may be full\n", m_filename.c_str());
    }
}
bool FSEQFile::close() {
    if (m_seqFile) {
        if (fclose(m_seqFile) != 0 && !m_writeFailed.exchange(true)) {
            LogErr(VB_SEQUENCE, "Error closing %s, the drive may be full\n", m_filename.c_str());
        }
        m_seqFile = nullptr;
    }
    return !m_writeFailed;
}

static const int V1FSEQ_HEADER_SIZE = 28;

V1FSEQFile::V1FSEQFile(const std::string& fn) :
    FSEQFile(fn),
    m_dataBlockSize(0) {
    m_seqVersionMinor = V1FSEQ_MINOR_VERSION;
    m_seqVersionMajor = V1FSEQ_MAJOR_VERSION;
}

void V1FSEQFile::writeHeader() {
    // Additional file format documentation available at:
    // https://github.com/FalconChristmas/fpp/blob/master/docs/FSEQ_Sequence_File_Format.txt#L1

    // Compute headerSize to include the header and variable headers
    int headerSize = V1FSEQ_HEADER_SIZE;
    headerSize += m_variableHeaders.size() * FSEQ_VARIABLE_HEADER_SIZE;
    for (auto& a : m_variableHeaders) {
        headerSize += a.data.size();
    }

    // Round to a product of 4 for better memory alignment
    m_seqChanDataOffset = roundTo4Internal(headerSize);

    // Use m_seqChanDataOffset for buffer size to avoid additional writes or buffer allocations
    // It also comes pre-memory aligned to avoid additional padding
    uint8_t* header = (uint8_t*)malloc(m_seqChanDataOffset);
    memset(header, 0, m_seqChanDataOffset);

    // File identifier (PSEQ) - 4 bytes
    header[0] = 'P';
    header[1] = 'S';
    header[2] = 'E';
    header[3] = 'Q';

    // Channel data start offset - 2 bytes
    write2ByteUInt(&header[4], m_seqChanDataOffset);

    // File format version - 2 bytes
    header[6] = m_seqVersionMinor;
    header[7] = m_seqVersionMajor;

    // Fixed header length - 2 bytes
    // Unlike m_seqChanDataOffset this is a static value and does not include m_variableHeaders
    write2ByteUInt(&header[8], V1FSEQ_HEADER_SIZE);
    // Channel count - 4 bytes
    write4ByteUInt(&header[10], m_seqChannelCount);
    // Number of frames - 4 bytes
    write4ByteUInt(&header[14], m_seqNumFrames);

    // Step time in milliseconds - 1 byte
    header[18] = m_seqStepTime;
    // Flags (unused & reserved, should be 0) - 1 byte
    header[19] = 0;

    // Universe count (unused by fpp, should be 0) - 2 bytes
    write2ByteUInt(&header[20], 0);
    // Universe size (unused by fpp, should be 0) - 2 bytes
    write2ByteUInt(&header[22], 0);

    // Gamma (unused by fpp, should be 1) - 1 byte
    header[24] = 1;
    // Color order (unused by fpp, should be 2) - 1 byte
    header[25] = 2;
    // Unused and reserved field(s), should be 0 - 2 bytes
    header[26] = 0;
    header[27] = 0;

    int writePos = V1FSEQ_HEADER_SIZE;

    // Variable headers
    // 4 byte size minimum (2 byte length + 2 byte code)
    for (auto& a : m_variableHeaders) {
        uint32_t len = FSEQ_VARIABLE_HEADER_SIZE + a.data.size();
        write2ByteUInt(&header[writePos], len);
        header[writePos + 2] = a.code[0];
        header[writePos + 3] = a.code[1];
        if (!a.data.empty()) {
            memcpy(&header[writePos + 4], a.data.data(), a.data.size());
        }
        writePos += len;
    }

    // Validate final write position matches expected channel data offset
    if ((uint64_t)roundTo4Internal(writePos) != m_seqChanDataOffset) {
        LogErr(VB_SEQUENCE, "Final write position (%d, roundTo4 = %d) does not match channel data offset (%d)! This means the header size failed to compute an accurate buffer size.\n", writePos, roundTo4Internal(writePos), m_seqChanDataOffset);
    }

    // Write full header at once
    // header buffer is sized to the value of m_seqChanDataOffset, which comes padded for memory alignment
    // If writePos extends past m_seqChanDataOffset (in error), writing m_seqChanDataOffset prevents data overflow
    write(header, m_seqChanDataOffset);
    free(header);
    LogDebug(VB_SEQUENCE, "Setup for writing v1 FSEQ\n");
    dumpInfo(true);
}

V1FSEQFile::V1FSEQFile(const std::string& fn, FILE* file, const std::vector<uint8_t>& header) :
    FSEQFile(fn, file, header) {
    parseVariableHeaders(header, V1FSEQ_HEADER_SIZE);

    //Use the last modified time for the uniqueId
    struct stat stats;
    fstat(fileno(file), &stats);
    m_uniqueId = stats.st_mtime;
}

V1FSEQFile::~V1FSEQFile() {
}

class UncompressedFrameData : public FSEQFile::FrameData {
public:
    UncompressedFrameData(uint32_t frame,
                          uint32_t sz,
                          const std::vector<std::pair<uint32_t, uint32_t>>& ranges) :
        FrameData(frame),
        m_ranges(ranges) {
        m_size = sz;
        // zeroed so a short read or corrupt block hands out blank channels, not stale heap bytes
        m_data = (uint8_t*)calloc(1, sz);
    }
    virtual ~UncompressedFrameData() {
        if (m_data != nullptr) {
            free(m_data);
        }
    }

    virtual bool readFrame(uint8_t* data, uint32_t maxChannels) override {
        if (m_data == nullptr)
            return false;
        uint32_t offset = 0;
        for (auto& rng : m_ranges) {
            uint32_t toRead = rng.second;
            if (offset + toRead <= m_size) {
                // sparse ranges are absolute channel numbers and can start past a buffer
                // sized by getChannelCount(); the unsigned subtraction would wrap
                if (rng.first < maxChannels) {
                    uint32_t toCopy = std::min(toRead, maxChannels - rng.first);
                    memcpy(&data[rng.first], &m_data[offset], toCopy);
                }
                offset += toRead;
            } else {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] virtual size_t GetSize() const override {
        return m_size;
    }

    [[nodiscard]] virtual uint8_t* GetData() const override {
        return m_data;
    }

    uint32_t m_size;
    uint8_t* m_data;
    std::vector<std::pair<uint32_t, uint32_t>> m_ranges;
};

// A frame whose channel buffer could not be allocated is handed back untouched:
// readFrame() already reports false for a null buffer, whereas the read/memcpy
// paths below would write through it.  malloc() failing here is not
// hypothetical - a channel range that starts past the end of the sequence turns
// m_dataBlockSize into a multi-gigabyte request.
static bool frameBufferAllocated(const UncompressedFrameData* data, uint32_t frame, uint32_t sz) {
    if (data->m_data != nullptr) {
        return true;
    }
    LogErr(VB_SEQUENCE, "Failed to allocate %u bytes of channel data for frame %d\n", sz, (int)frame);
    return false;
}

void V1FSEQFile::prepareRead(const std::vector<std::pair<uint32_t, uint32_t>>& ranges, uint32_t startFrame) {
    m_rangesToRead = ranges;
    m_dataBlockSize = 0;
    for (auto& rng : m_rangesToRead) {
        //make sure we don't read beyond the end of the sequence data
        int toRead = rng.second;
        if ((rng.first + toRead) > m_seqChannelCount) {
            toRead = m_seqChannelCount - rng.first;
            rng.second = toRead;
        }
        m_dataBlockSize += toRead;
    }
    FrameData* f = getFrame(startFrame);
    if (f) {
        delete f;
    }
}

FrameData* V1FSEQFile::getFrame(uint32_t frame) {
    if (m_rangesToRead.empty()) {
        std::vector<std::pair<uint32_t, uint32_t>> range;
        range.push_back(std::pair<uint32_t, uint32_t>(0, m_seqChannelCount));
        prepareRead(range, frame);
    }
    if (frame >= m_seqNumFrames) {
        return nullptr;
    }
    uint64_t offset = m_seqChannelCount;
    offset *= frame;
    offset += m_seqChanDataOffset;

    UncompressedFrameData* data = new UncompressedFrameData(frame, m_dataBlockSize, m_rangesToRead);
    if (!frameBufferAllocated(data, frame, m_dataBlockSize)) {
        return data;
    }
    if (seek(offset, SEEK_SET)) {
        LogErr(VB_SEQUENCE, "Failed to seek to proper offset for channel data for frame %d! %" PRIu64 "\n", frame, offset);
        noteReadFailed();
        return data;
    }
    uint32_t sz = 0;
    //read the ranges into the buffer
    for (auto& rng : data->m_ranges) {
        if (rng.first < m_seqChannelCount) {
            int toRead = rng.second;
            uint64_t doffset = offset;
            doffset += rng.first;
            seek(doffset, SEEK_SET);
            size_t bread = read(&data->m_data[sz], toRead);
            if ((int)bread != toRead) {
                LogErr(VB_SEQUENCE, "Failed to read channel data for frame %d!   Needed to read %d but read %d\n",
                       frame, toRead, (int)bread);
                noteReadFailed();
            }
            sz += toRead;
        }
    }
    return data;
}

void V1FSEQFile::addFrame(uint32_t frame,
                          const uint8_t* data) {
    write(data, m_seqChannelCount);
}

void V1FSEQFile::finalize() {
    FSEQFile::finalize();
}

uint32_t V1FSEQFile::getMaxChannel() const {
    return m_seqChannelCount;
}

static const int V2FSEQ_HEADER_SIZE = 32;
static const int V2FSEQ_SPARSE_RANGE_SIZE = 6;
static const int V2FSEQ_COMPRESSION_BLOCK_SIZE = 8;
#if !defined(NO_ZLIB) || !defined(NO_ZSTD)
static const int V2FSEQ_OUT_BUFFER_SIZE = 32 * 1024 * 1024;        // 32MB output buffer
static const int V2FSEQ_OUT_BUFFER_FLUSH_SIZE = 16 * 1024 * 1024;  // 50% full, flush it
static const int V2FSEQ_OUT_COMPRESSION_BLOCK_SIZE = 64 * 1024; // 64KB blocks
#endif

class V2Handler {
public:
    V2Handler(V2FSEQFile* f) :
        m_file(f) {
        m_seqChanDataOffset = f->m_seqChanDataOffset;
    }
    virtual ~V2Handler() {}

    virtual uint8_t getCompressionType() = 0;
    virtual FrameData* getFrame(uint32_t frame) = 0;

    virtual uint32_t computeMaxBlocks(int max = 255) { return 0; }
    virtual void addFrame(uint32_t frame, const uint8_t* data) = 0;
    virtual std::string GetType() const = 0;

    int seek(uint64_t location, int origin) {
        return m_file->seek(location, origin);
    }
    uint64_t tell() {
        return m_file->tell();
    }
    uint64_t write(const void* ptr, uint64_t size) {
        return m_file->write(ptr, size);
    }
    uint64_t read(void* ptr, uint64_t size) {
        return m_file->read(ptr, size);
    }
    void preload(uint64_t pos, uint64_t size) {
        m_file->preload(pos, size);
    }
    void noteWriteFailed() {
        m_file->m_writeFailed = true;
    }

    virtual void prepareRead(uint32_t frame) {}

    virtual void finalize() {
        if (!m_file->getVariableHeaders().empty()) {
            for (int x = 0; x < (int)m_variableHeaderOffsets.size(); x++) {
                if (m_variableHeaderOffsets[x] != 0) {
                    uint64_t curEnd = tell();
                    auto &h = m_file->getVariableHeaders()[x];
                    if (!h.data.empty()) {
                        write(h.data.data(), h.data.size());
                    }
                    size_t cur = tell();
                    uint64_t off = m_variableHeaderOffsets[x];
                    seek(off, SEEK_SET);
                    write(&curEnd, 8);
                    seek(cur, SEEK_SET);
                }
            }
        }
    }

    V2FSEQFile* m_file = nullptr;
    uint64_t m_seqChanDataOffset = 0;
    
    std::vector<uint64_t> m_variableHeaderOffsets;
};

class V2NoneCompressionHandler : public V2Handler {
public:
    V2NoneCompressionHandler(V2FSEQFile* f) :
        V2Handler(f) {}
    virtual ~V2NoneCompressionHandler() {}

    virtual uint8_t getCompressionType() override { return 0; }
    virtual std::string GetType() const override { return "No Compression"; }
    virtual void prepareRead(uint32_t frame) override {
        FrameData* f = getFrame(frame);
        if (f) {
            delete f;
        }
    }
    virtual FrameData* getFrame(uint32_t frame) override {
        UncompressedFrameData* data = new UncompressedFrameData(frame, m_file->m_dataBlockSize, m_file->m_rangesToRead);
        if (!frameBufferAllocated(data, frame, m_file->m_dataBlockSize)) {
            return data;
        }
        uint64_t offset = m_file->getChannelCount();
        offset *= frame;
        offset += m_seqChanDataOffset;
        if (seek(offset, SEEK_SET)) {
            LogErr(VB_SEQUENCE, "Failed to seek to proper offset for channel data! %" PRIu64 "\n", offset);
            m_file->noteReadFailed();
            return data;
        }
        if (m_file->m_sparseRanges.empty()) {
            uint32_t sz = 0;
            //read the ranges into the buffer
            for (auto& rng : data->m_ranges) {
                if (rng.first < m_file->getChannelCount()) {
                    int toRead = rng.second;
                    uint64_t doffset = offset;
                    doffset += rng.first;
                    seek(doffset, SEEK_SET);
                    size_t bread = read(&data->m_data[sz], toRead);
                    if ((int)bread != toRead) {
                        LogErr(VB_SEQUENCE, "Failed to read channel data!   Needed to read %d but read %d\n", toRead, (int)bread);
                        m_file->noteReadFailed();
                    }
                    sz += toRead;
                }
            }
        } else {
            size_t bread = read(data->m_data, m_file->m_dataBlockSize);
            if (bread != m_file->m_dataBlockSize) {
                LogErr(VB_SEQUENCE, "Failed to read channel data!   Needed to read %d but read %d\n", m_file->m_dataBlockSize, (int)bread);
                m_file->noteReadFailed();
            }
        }
        return data;
    }
    virtual void addFrame(uint32_t frame, const uint8_t* data) override {
        if (m_file->m_sparseRanges.empty()) {
            write(data, m_file->getChannelCount());
        } else {
            for (auto& a : m_file->m_sparseRanges) {
                write(&data[a.first], a.second);
            }
        }
    }
};
class V2CompressedHandler : public V2Handler {
public:
    V2CompressedHandler(V2FSEQFile* f) :
        V2Handler(f),
        m_framesPerBlock(0),
        m_curFrameInBlock(0),
        m_curBlock(99999),
        m_maxBlocks(0) {
        if (!m_file->m_frameOffsets.empty()) {
            m_maxBlocks = m_file->m_frameOffsets.size() - 1;
        }
    }
    virtual ~V2CompressedHandler() {}

    //Index of the block holding `frame`.  m_frameOffsets ends with a sentinel
    //entry past the last frame, but reaching that sentinel is not a bound we
    //can rely on - the start frames it is compared against come straight out of
    //the file's own block table.  The size of the table is the bound.
    uint32_t findBlockForFrame(uint32_t frame) const {
        uint32_t block = 0;
        //the last entry terminates the table, so the last real block is size() - 2
        while ((block + 2) < m_file->m_frameOffsets.size() && frame >= m_file->m_frameOffsets[block + 1].first) {
            block++;
        }
        return block;
    }

    //Compressed size of `block`: the input length every decoder is given.  The
    //header parse clamps the block table to the channel data, so offsets are
    //non-decreasing and this cannot underflow.  Frames x channels is not a
    //bound on it: a short, noisy sequence compresses to more bytes than it has
    //channel data, and clamping to that cut off a valid block.
    uint64_t blockLength(uint32_t block) const {
        if (block + 1 >= m_file->m_frameOffsets.size()) {
            return 0;
        }
        return m_file->m_frameOffsets[block + 1].second - m_file->m_frameOffsets[block].second;
    }

    virtual uint32_t computeMaxBlocks(int maxNumBlocks) override {
        if (m_maxBlocks > 0) {
            return m_maxBlocks;
        }
        //determine a good number of compression blocks
        uint64_t datasize = m_file->getChannelCount();
        uint64_t numFrames = m_file->getNumFrames();
        datasize *= numFrames;
        uint64_t numBlocks = datasize / V2FSEQ_OUT_COMPRESSION_BLOCK_SIZE;
        if (numBlocks > (uint64_t)maxNumBlocks) {
            //need a lot of blocks, use as many as we can
            numBlocks = maxNumBlocks;
        } else if (numBlocks < 1) {
            numBlocks = 1;
        }
        m_framesPerBlock = numFrames / numBlocks;
        if (m_framesPerBlock < 2)
            m_framesPerBlock = 2;
        m_curFrameInBlock = 0;
        m_curBlock = 0;

        numBlocks = m_file->getNumFrames() / m_framesPerBlock + 1;
        while (numBlocks > (uint64_t)maxNumBlocks) {
            m_framesPerBlock++;
            numBlocks = m_file->getNumFrames() / m_framesPerBlock + 1;
        }
        // first block is going to be smaller, so add some blocks
        if (numBlocks < (uint64_t)(maxNumBlocks - 1)) {
            numBlocks += 2;
        } else if (numBlocks < (uint64_t)maxNumBlocks) {
            numBlocks++;
        }
        m_maxBlocks = numBlocks;
        m_curBlock = 0;
        return m_maxBlocks;
    }

    virtual void finalize() override {
        uint64_t lastFrame = tell();
        uint64_t off = V2FSEQ_HEADER_SIZE;
        seek(off, SEEK_SET);
        int count = m_file->m_frameOffsets.size();
        if (count == 0) {
            //not good, count should never be 0 unless no frames were written,
            //this really should never happen, but I've seen fseq files without the
            //blocks filled in so I know it DOES happen, just haven't figured out
            //how it's possible yet.
            LogErr(VB_SEQUENCE, "Error writing fseq file.  No compressed blocks created.\n");

            //we'll use the offset to the data for the 0 frame
            seek(0, SEEK_SET);
            uint8_t header[10] = {};
            read(header, 10);
            int seqChanDataOffset = read2ByteUInt(&header[4]);
            seek(off, SEEK_SET);
            m_file->m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(0, seqChanDataOffset));
            count++;
        }
        m_file->m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(99999999, lastFrame));
        for (int x = 0; x < count; x++) {
            uint8_t buf[8];
            uint32_t frame = m_file->m_frameOffsets[x].first;
            write4ByteUInt(buf, frame);

            uint64_t len64 = m_file->m_frameOffsets[x + 1].second;
            len64 -= m_file->m_frameOffsets[x].second;
            uint32_t len = len64;
            write4ByteUInt(&buf[4], len);
            write(buf, 8);
            //printf("%d    %d: %d\n", x, frame, len);
        }
        m_file->m_frameOffsets.pop_back();

        seek(lastFrame, SEEK_SET);
        V2Handler::finalize();
    }


    // for compressed files, this is the compression data
    uint32_t m_framesPerBlock;
    uint32_t m_curFrameInBlock;
    uint32_t m_curBlock;
    uint32_t m_maxBlocks;
};

#ifndef NO_ZSTD
class V2ZSTDCompressionHandler : public V2CompressedHandler {
public:
    
    V2ZSTDCompressionHandler(V2FSEQFile* f) :
        V2CompressedHandler(f),
        m_cctx(nullptr),
        m_dctx(nullptr) {
        m_outBuffer.pos = 0;
        m_outBuffer.size = V2FSEQ_OUT_BUFFER_SIZE;
        m_outBuffer.dst = malloc(m_outBuffer.size);
        m_inBuffer.src = nullptr;
        m_inBuffer.size = 0;
        m_inBuffer.pos = 0;
        // Each seekable block is an independent zstd frame that is smaller than
        // zstd's minimum multi-threaded job size, so zstd's own worker pool never
        // splits a block and writes end up single threaded.  Instead we compress
        // whole blocks concurrently (each block is independent, using only the
        // stable one-shot zstd API so this works on every platform) and write them
        // in order.  Bounded by the number of blocks kept in flight.
        unsigned int hw = std::thread::hardware_concurrency();
        m_numWorkers = hw > 1 ? (int)hw : 1;
        m_maxBlocksInFlight = m_numWorkers > 1 ? m_numWorkers : 0;
        LogDebug(VB_SEQUENCE, "  Prepared to read/write a ZSTD compress fseq file.\n");
    }
    virtual ~V2ZSTDCompressionHandler() {
        bulkShutdown();
        // Destroyed without finalize(): let the blocks still compressing finish,
        // but don't write them.
        m_abandonWrites = true;
        drainWrites();
        free(m_outBuffer.dst);
        if (m_inBuffer.src != nullptr) {
            free((void*)m_inBuffer.src);
        }
        if (m_cctx) {
            ZSTD_freeCStream(m_cctx);
        }
        if (m_dctx) {
            ZSTD_freeDStream(m_dctx);
        }
    }
    virtual uint8_t getCompressionType() override { return 1; }
    virtual std::string GetType() const override { return "Compressed ZSTD"; }

    // ---- ReadPattern::Bulk: decompress whole blocks ahead, in parallel ----
    //
    // Each seekable block is an independent zstd frame, so blocks can be
    // decompressed concurrently - the same property the write path exploits.
    // A caller that reads every frame front to back (and has already allocated
    // room for the whole sequence) can therefore run the decompression across
    // cores instead of doing it one frame at a time on the calling thread.
    //
    // Blocks are held in a ring of slots, indexed block % slots.  The ring is
    // only ever filled over the half open range [m_bulkWindowStart,
    // m_bulkNextDispatch), which is never wider than the ring, so that index
    // cannot collide.  Slot buffers and worker threads are both reused for the
    // life of the read: the blocks are small and numerous (commonly a few
    // frames each, thousands per file), so allocating either per block costs
    // far more than the decompression itself on a slow ARM host.
    //
    // All file I/O stays on the calling thread because the FILE* has shared
    // seek state; only the decompression is handed to the pool.
    static constexpr uint32_t NO_BLOCK = 0xFFFFFFFF;
    enum BulkSlotState { SLOT_EMPTY = 0,
                         SLOT_QUEUED = 1,
                         SLOT_DONE = 2 };
    struct BulkSlot {
        uint32_t block = NO_BLOCK;
        uint32_t startFrame = 0;
        int state = SLOT_EMPTY;
        std::vector<uint8_t> comp;
        std::vector<uint8_t> out;
        size_t outSize = 0;
    };

    void bulkConfigure() {
        m_bulkConfigured = true;
        if (m_file->getReadPattern() != FSEQFile::ReadPattern::Bulk) {
            return;
        }
        if (m_file->m_frameOffsets.size() < 3) {
            return; // one real block at most - nothing to overlap
        }
        unsigned int hw = std::thread::hardware_concurrency();
        if (hw <= 1) {
            // Nothing to win: decompressing a block on "another" core that does
            // not exist just buys a thread and some context switches.  Measured
            // as a wash on a single core BeagleBone, so stay on the simpler path.
            return;
        }
        // Size a slot from the largest block the file actually contains.  The
        // uncompressed side comes from the frame counts in the header and can
        // never be inferred from the compressed size: pixel data routinely
        // expands 10:1 and an all-black block far more.  Each slot also keeps
        // the compressed bytes it read, and neither buffer ever shrinks, so
        // both count against the budget.
        uint32_t maxFramesPerBlock = 0;
        uint64_t maxCompBytes = 0;
        for (size_t i = 0; i + 1 < m_file->m_frameOffsets.size(); i++) {
            uint32_t end = m_file->m_frameOffsets[i + 1].first;
            if (end > m_file->getNumFrames()) {
                end = m_file->getNumFrames();
            }
            uint32_t start = m_file->m_frameOffsets[i].first;
            if (end > start && (end - start) > maxFramesPerBlock) {
                maxFramesPerBlock = end - start;
            }
            uint64_t comp = blockLength(i);
            if (comp > maxCompBytes) {
                maxCompBytes = comp;
            }
        }
        uint64_t slotBytes = (uint64_t)maxFramesPerBlock * m_file->getChannelCount() + maxCompBytes;
        if (maxFramesPerBlock == 0 || slotBytes == 0) {
            return;
        }
        // The window is (workers + 1) slots.  If even two blow the budget - a
        // legacy file with few, huge blocks - stay on the streaming path, which
        // only ever buffers one.
        if (slotBytes * 2 > BULK_INFLIGHT_BYTE_BUDGET) {
            LogDebug(VB_SEQUENCE, "  Bulk read declined: %" PRIu64 " bytes per block exceeds the budget.\n", slotBytes);
            return;
        }
        uint64_t byBudget = (BULK_INFLIGHT_BYTE_BUDGET / slotBytes) - 1;
        uint64_t workers = hw < byBudget ? hw : byBudget;
        if (workers < 1) {
            workers = 1;
        }
        m_bulkWorkers = (int)workers;
        m_bulkSlots.resize(m_bulkWorkers + 1);
        for (int i = 0; i < m_bulkWorkers; i++) {
            m_bulkPool.emplace_back([this]() { bulkWorker(); });
        }
        LogDebug(VB_SEQUENCE, "  Bulk read: %d workers, %" PRIu64 " bytes per block.\n", m_bulkWorkers, slotBytes);
    }
    void bulkWorker() {
        // One decompression stream per worker, reused for every block it takes.
        ZSTD_DStream* dctx = ZSTD_createDStream();
        std::unique_lock<std::mutex> lk(m_bulkMutex);
        while (true) {
            m_bulkWork.wait(lk, [this]() { return m_bulkStop || !m_bulkQueue.empty(); });
            if (m_bulkStop) {
                break;
            }
            uint32_t si = m_bulkQueue.front();
            m_bulkQueue.pop_front();
            BulkSlot& s = m_bulkSlots[si];
            size_t outSize = s.outSize;
            lk.unlock();

            // A block's byte range can hold more than one zstd frame, so this
            // decompresses as a stream and stops once the frames the block
            // contributes are out.  One-shot ZSTD_decompress would instead
            // insist on room for every concatenated frame in the range.
            ZSTD_initDStream(dctx);
            ZSTD_inBuffer_s in = { s.comp.data(), s.comp.size(), 0 };
            ZSTD_outBuffer_s out = { s.out.data(), outSize, 0 };
            while (out.pos < outSize && in.pos < in.size) {
                size_t r = ZSTD_decompressStream(dctx, &out, &in);
                if (ZSTD_isError(r)) {
                    LogErr(VB_SEQUENCE, "Failed to decompress block %d: %s\n", (int)s.block, ZSTD_getErrorName(r));
                    break;
                }
                if (r == 0 && out.pos < outSize && in.pos < in.size) {
                    ZSTD_initDStream(dctx); // on to the next concatenated frame
                }
            }
            if (out.pos < outSize) {
                // Leave no stale bytes from whatever block used this slot last.
                m_file->noteReadFailed();
                memset(&s.out[out.pos], 0, outSize - out.pos);
            }

            lk.lock();
            s.state = SLOT_DONE;
            m_bulkDone.notify_all();
        }
        ZSTD_freeDStream(dctx);
    }
    void bulkShutdown() {
        if (m_bulkPool.empty()) {
            return;
        }
        {
            std::unique_lock<std::mutex> lk(m_bulkMutex);
            m_bulkStop = true;
            m_bulkWork.notify_all();
        }
        for (auto& t : m_bulkPool) {
            if (t.joinable()) {
                t.join();
            }
        }
        m_bulkPool.clear();
    }
    // Reads the block's compressed bytes here on the calling thread, then hands
    // the decompression to the pool.
    void bulkDispatch(uint32_t block) {
        uint32_t si = block % m_bulkSlots.size();
        {
            std::unique_lock<std::mutex> lk(m_bulkMutex);
            m_bulkDone.wait(lk, [this, si]() { return m_bulkSlots[si].state == SLOT_EMPTY; });
        }
        BulkSlot& s = m_bulkSlots[si];
        s.block = block;
        s.startFrame = m_file->m_frameOffsets[block].first;
        uint32_t endFrame = m_file->m_frameOffsets[block + 1].first;
        if (endFrame > m_file->getNumFrames()) {
            endFrame = m_file->getNumFrames();
        }
        uint32_t frames = endFrame > s.startFrame ? endFrame - s.startFrame : 0;
        s.outSize = (size_t)frames * m_file->getChannelCount();
        if (s.out.size() < s.outSize) {
            s.out.resize(s.outSize);
        }

        uint64_t offset = m_file->m_frameOffsets[block].second;
        uint64_t len = blockLength(block);
        s.comp.resize(len);
        seek(offset, SEEK_SET);
        uint64_t bread = read(s.comp.data(), len);
        if (bread != len) {
            LogErr(VB_SEQUENCE, "Failed to read block %d!  Needed %" PRIu64 " but read %" PRIu64 "\n", (int)block, len, bread);
            m_file->noteReadFailed();
            s.comp.resize(bread);
        }

        std::unique_lock<std::mutex> lk(m_bulkMutex);
        s.state = SLOT_QUEUED;
        m_bulkQueue.push_back(si);
        m_bulkWork.notify_one();
    }
    // A block that was dispatched but skipped over may still be mid-decompress,
    // so wait for the worker to drop it before handing its buffers back out.
    void bulkRelease(uint32_t block) {
        uint32_t si = block % m_bulkSlots.size();
        std::unique_lock<std::mutex> lk(m_bulkMutex);
        if (m_bulkSlots[si].block != block) {
            return;
        }
        m_bulkDone.wait(lk, [this, si]() { return m_bulkSlots[si].state != SLOT_QUEUED; });
        m_bulkSlots[si].state = SLOT_EMPTY;
        m_bulkSlots[si].block = NO_BLOCK;
        m_bulkDone.notify_all();
    }
    void bulkDrain() {
        std::unique_lock<std::mutex> lk(m_bulkMutex);
        for (auto& s : m_bulkSlots) {
            m_bulkDone.wait(lk, [&s]() { return s.state != SLOT_QUEUED; });
            s.state = SLOT_EMPTY;
            s.block = NO_BLOCK;
        }
        m_bulkCurBlock = NO_BLOCK;
    }
    BulkSlot* bulkGetBlock(uint32_t block) {
        uint32_t maxBlock = m_file->m_frameOffsets.size() - 1;
        if (block >= maxBlock) {
            return nullptr;
        }
        if (block == m_bulkCurBlock) {
            return &m_bulkSlots[block % m_bulkSlots.size()]; // still held - no locking
        }
        if (block < m_bulkWindowStart || block > m_bulkNextDispatch) {
            bulkDrain(); // seek outside the window: restart the pipeline here
            m_bulkWindowStart = m_bulkNextDispatch = block;
        }
        while (m_bulkWindowStart < block) {
            bulkRelease(m_bulkWindowStart);
            m_bulkWindowStart++;
        }
        uint64_t limit = (uint64_t)block + m_bulkSlots.size();
        if (limit > maxBlock) {
            limit = maxBlock;
        }
        while (m_bulkNextDispatch < limit) {
            bulkDispatch(m_bulkNextDispatch++);
        }
        uint32_t si = block % m_bulkSlots.size();
        std::unique_lock<std::mutex> lk(m_bulkMutex);
        m_bulkDone.wait(lk, [this, si, block]() { return m_bulkSlots[si].state == SLOT_DONE && m_bulkSlots[si].block == block; });
        m_bulkCurBlock = block;
        return &m_bulkSlots[si];
    }
    FrameData* getFrameBulk(uint32_t frame) {
        // Resume from the block already in hand - a bulk caller walks the frames
        // in order, so this is almost always either that block or the next one.
        uint32_t block = m_bulkCurBlock;
        if (block == NO_BLOCK || frame < m_file->m_frameOffsets[block].first) {
            block = 0;
        }
        while (block + 1 < m_file->m_frameOffsets.size() && frame >= m_file->m_frameOffsets[block + 1].first) {
            block++;
        }
        BulkSlot* b = bulkGetBlock(block);
        UncompressedFrameData* data = new UncompressedFrameData(frame, m_file->m_dataBlockSize, m_file->m_rangesToRead);
        if (!frameBufferAllocated(data, frame, m_file->m_dataBlockSize)) {
            return data;
        }
        if (b == nullptr) {
            LogErr(VB_SEQUENCE, "Failed to get block %d for frame %d\n", (int)block, (int)frame);
            m_file->noteReadFailed();
            return data;
        }
        uint64_t fidx = (uint64_t)(frame - b->startFrame) * m_file->getChannelCount();
        if ((fidx + m_file->getChannelCount()) > b->outSize) {
            LogErr(VB_SEQUENCE, "Frame %d falls outside block %d\n", (int)frame, (int)block);
            m_file->noteReadFailed();
            return data;
        }
        const uint8_t* fdata = b->out.data();
        if (!m_file->m_sparseRanges.empty()) {
            memcpy(data->m_data, &fdata[fidx], m_file->getChannelCount());
        } else {
            uint32_t sz = 0;
            //read the ranges into the buffer
            for (auto& rng : data->m_ranges) {
                if (rng.first < m_file->getChannelCount()) {
                    uint64_t start = fidx + rng.first;
                    memcpy(&data->m_data[sz], &fdata[start], rng.second);
                    sz += rng.second;
                }
            }
        }
        return data;
    }

    virtual FrameData *getFrame(uint32_t frame) override {

        if (m_file == nullptr) LogDebug(VB_SEQUENCE, " getFrame m_file unexpectantly null.\n");

        if (!m_bulkConfigured) {
            bulkConfigure();
        }
        if (m_bulkWorkers > 0) {
            return getFrameBulk(frame);
        }

        if ((m_curBlock + 1) >= m_file->m_frameOffsets.size() || (frame < m_file->m_frameOffsets[m_curBlock].first) || (frame >= m_file->m_frameOffsets[m_curBlock + 1].first)) {
            //frame is not in the current block
            if (m_file->m_frameOffsets.size() <= 1) LogDebug(VB_SEQUENCE, " getFrame m_frameOffsets size <= 1.\n");
            m_curBlock = findBlockForFrame(frame);
            if (m_dctx == nullptr) {
                m_dctx = ZSTD_createDStream();
                if (m_dctx == nullptr) LogDebug(VB_SEQUENCE, " getFrame ZSTD_createDStream failed.\n");
            }
            ZSTD_initDStream(m_dctx);
            seek(m_file->m_frameOffsets[m_curBlock].second, SEEK_SET);

            uint64_t len = blockLength(m_curBlock);
            if (m_inBuffer.src) {
                free((void*)m_inBuffer.src);
            }
            m_inBuffer.src = len ? malloc(len) : nullptr;
            m_inBuffer.pos = 0;
            m_inBuffer.size = 0;
            if (m_inBuffer.src == nullptr) {
                if (len) LogDebug(VB_SEQUENCE, " getFrame m_inBuffer.src malloc failed.\n");
            } else {
                int bread = read((void*)m_inBuffer.src, len);
                if ((uint64_t)bread != len) {
                    LogErr(VB_SEQUENCE, "Failed to read channel data for frame %d!   Needed to read %" PRIu64 " but read %d\n", frame, len, (int)bread);
                    m_file->noteReadFailed();
                }
                m_inBuffer.size = (bread > 0 && (uint64_t)bread < len) ? (uint64_t)bread : (bread > 0 ? len : 0);
            }

            if (m_curBlock + 2 < m_file->m_frameOffsets.size()) {
                //let the kernel know that we'll likely need the next block in the near future
                preload(tell(), blockLength(m_curBlock + 1));
            }

            free(m_outBuffer.dst);
            uint32_t blockEnd = m_file->m_frameOffsets[m_curBlock + 1].first > m_file->getNumFrames() ? m_file->getNumFrames() : m_file->m_frameOffsets[m_curBlock + 1].first;
            uint32_t blockStart = m_file->m_frameOffsets[m_curBlock].first;
            m_framesPerBlock = blockEnd > blockStart ? blockEnd - blockStart : 0;
            m_outBufferCapacity = (uint64_t)m_framesPerBlock * m_file->getChannelCount();
            m_outBuffer.dst = malloc(m_outBufferCapacity);
            if (m_outBuffer.dst == nullptr) {
                LogDebug(VB_SEQUENCE, " getFrame m_outBuffer.dst malloc failed.\n");
                m_outBufferCapacity = 0;
            }
            m_outBuffer.size = 0;
            m_outBuffer.pos = 0;
            m_curFrameInBlock = 0;
        }
        UncompressedFrameData* data = new UncompressedFrameData(frame, m_file->m_dataBlockSize, m_file->m_rangesToRead);
        if (!frameBufferAllocated(data, frame, m_file->m_dataBlockSize)) {
            return data;
        }

        // m_outBuffer.dst is sized to hold exactly the frames the block table says
        // this block covers, so the frame has to land inside that.  It does not
        // when the block table is not in order, which is what the old "fidx < 0"
        // test below was reaching for - but fidx is unsigned, so it never fired
        // and the read ran off the buffer instead.
        uint32_t blockStart = m_file->m_frameOffsets[m_curBlock].first;
        uint64_t frameEnd = frame < blockStart ? 0 : ((uint64_t)(frame - blockStart) + 1) * m_file->getChannelCount();
        if (m_outBuffer.dst == nullptr || frame < blockStart || frameEnd > m_outBufferCapacity) {
            LogErr(VB_SEQUENCE, "Frame %d is not within block %d (frames %d to %d).  Aborting frame load.\n",
                   (int)frame, (int)m_curBlock, (int)blockStart, (int)(blockStart + m_framesPerBlock));
            m_file->noteReadFailed();
            return data;
        }
        uint32_t frameInBlock = frame - blockStart;

        if (frameInBlock >= m_curFrameInBlock) {
            // Note: we COULD just set the m_outBuffer.size to the full size of the decompressed block
            // up front instead of per frame.  That would be very slightly faster to load the
            // fseq in xLights (which loads all the frames up front), but would cause extra
            // latencies in FPP and xSchedule which request one frame at a time.  Requesting
            // the first frame in the block would trigger decompressing all the frames in the
            // block immediately which, if there are a lot of frames, could take much longer
            // than we'd have available in a latency critical step.
            m_outBuffer.size = frameEnd;
            size_t zr = ZSTD_decompressStream(m_dctx, &m_outBuffer, &m_inBuffer);
            if (ZSTD_isError(zr) || (m_outBuffer.pos < frameEnd && m_inBuffer.pos >= m_inBuffer.size)) {
                m_file->noteReadFailed();
            }
            if (ZSTD_isError(zr)) {
                // The stream is unusable after an error (zstd.h), so don't feed
                // it again: blank the rest of the block and treat every frame in
                // it as decoded.  The next block re-initializes the stream.
                LogErr(VB_SEQUENCE, "Corrupt compressed data in sequence block %d at frame %d: %s\n",
                       (int)m_curBlock, (int)frame, ZSTD_getErrorName(zr));
                if (m_outBuffer.pos < m_outBufferCapacity) {
                    memset((uint8_t*)m_outBuffer.dst + m_outBuffer.pos, 0, m_outBufferCapacity - m_outBuffer.pos);
                }
                m_curFrameInBlock = m_framesPerBlock;
            } else {
                m_curFrameInBlock = frameInBlock + 1;
            }
        }

        uint64_t fidx = (uint64_t)frameInBlock * m_file->getChannelCount();
        uint8_t* fdata = (uint8_t*)m_outBuffer.dst;

        if (!m_file->m_sparseRanges.empty()) {
            memcpy(data->m_data, &fdata[fidx], m_file->getChannelCount());
        } else {
            uint32_t sz = 0;
            //read the ranges into the buffer
            for (auto& rng : data->m_ranges) {
                if (rng.first < m_file->getChannelCount()) {
                    uint64_t start = fidx + rng.first;
                    memcpy(&data->m_data[sz], &fdata[start], rng.second);
                    sz += rng.second;
                }
            }
        }
        return data;
    }
    // Feeds all of `input` to the stream.  A zstd error consumes nothing and
    // leaves the stream unusable, so stop on one rather than spin forever.
    void compressData(ZSTD_CStream* m_cctx, ZSTD_inBuffer_s& input, ZSTD_outBuffer_s& output) {
        while (input.pos < input.size) {
            if (output.pos > V2FSEQ_OUT_BUFFER_FLUSH_SIZE) {
                write(output.dst, output.pos);
                output.pos = 0;
            }
            size_t zr = ZSTD_compressStream2(m_cctx, &output, &input, ZSTD_e_continue);
            if (ZSTD_isError(zr)) {
                LogErr(VB_SEQUENCE, "zstd could not compress sequence block %d: %s\n", (int)m_curBlock, ZSTD_getErrorName(zr));
                noteWriteFailed();
                return;
            }
        }
    }
    // Ends the current zstd frame.  ZSTD_compressStream2 returns the bytes
    // still to flush, but its error codes are also non-zero, so an unchecked
    // "> 0" loop never terminates on an error.
    void endBlock() {
        ZSTD_inBuffer_s input = {
            0, 0, 0
        };
        size_t zr;
        while ((zr = ZSTD_compressStream2(m_cctx, &m_outBuffer, &input, ZSTD_e_end)) > 0) {
            if (ZSTD_isError(zr)) {
                LogErr(VB_SEQUENCE, "zstd could not finish sequence block %d: %s\n", (int)m_curBlock, ZSTD_getErrorName(zr));
                noteWriteFailed();
                break;
            }
            write(m_outBuffer.dst, m_outBuffer.pos);
            m_outBuffer.pos = 0;
        }
        write(m_outBuffer.dst, m_outBuffer.pos);
        m_outBuffer.pos = 0;
    }
    // Block buffers are written in full before they are read, so unlike
    // vector::resize they are never zero-filled.
    struct ByteBuf {
        std::unique_ptr<uint8_t[]> p;
        size_t cap = 0;
        size_t len = 0;
        void reserve(size_t n) {
            if (n > cap) {
                size_t ncap = std::max(n, cap + cap / 2);
                std::unique_ptr<uint8_t[]> np(new uint8_t[ncap]);
                if (len > 0) {
                    memcpy(np.get(), p.get(), len);
                }
                p = std::move(np);
                cap = ncap;
            }
        }
        void append(const uint8_t* d, size_t n) {
            reserve(len + n);
            memcpy(p.get() + len, d, n);
            len += n;
        }
    };
    // Recycles block buffers.  Each block is many MB, and allocating it fresh
    // means the OS maps, zeroes and faults in new pages for every one of
    // thousands of blocks (and on Windows unmaps them again when freed).
    struct BufferPool {
        std::mutex lock;
        std::vector<ByteBuf> free;
        ByteBuf get(size_t n) {
            ByteBuf b;
            {
                std::lock_guard<std::mutex> lg(lock);
                if (!free.empty()) {
                    b = std::move(free.back());
                    free.pop_back();
                }
            }
            b.len = 0;
            b.reserve(n);
            return b;
        }
        void put(ByteBuf&& b) {
            if (b.cap > 0) {
                std::lock_guard<std::mutex> lg(lock);
                free.push_back(std::move(b));
            }
            b.cap = 0;
            b.len = 0;
        }
        void clear() {
            std::lock_guard<std::mutex> lg(lock);
            free.clear();
        }
    };
    // A single seekable block, buffered uncompressed while it fills, then
    // compressed on a worker thread and written (in block order) by the caller.
    struct ParallelBlock {
        uint32_t startFrame = 0;
        int level = 3;
        ByteBuf raw;
        ByteBuf comp;
    };
    void compressParallelBlock(ParallelBlock* b) {
        size_t bound = ZSTD_compressBound(b->raw.len);
        b->comp = m_compPool.get(bound);
        ZSTD_CCtx* cctx = ZSTD_createCCtx();
        ZSTD_CCtx_setParameter(cctx, ZSTD_c_compressionLevel, b->level);
        // 8 MB. By itself zstd looks back 2 MB at the usual level, so it misses that most
        // of a very large frame repeats the one before it. From level 9 on it looks back
        // 4 MB or more and searches harder, and this would make most files a little bigger.
        // The first block (negative level) is made to be read fast.
        if (b->level > 0 && b->level < 9 && m_file->m_longWindow && frameBytes() >= LONG_WINDOW_FRAME_BYTES) {
            ZSTD_CCtx_setParameter(cctx, ZSTD_c_windowLog, 23);
            ZSTD_CCtx_setParameter(cctx, ZSTD_c_enableLongDistanceMatching, 1);
        }
        size_t r = ZSTD_compress2(cctx, b->comp.p.get(), bound, b->raw.p.get(), b->raw.len);
        ZSTD_freeCCtx(cctx);
        m_rawPool.put(std::move(b->raw));
        if (ZSTD_isError(r)) {
            LogErr(VB_SEQUENCE, "ZSTD block compression failed: %s\n", ZSTD_getErrorName(r));
            noteWriteFailed();
            b->comp.len = 0;
        } else {
            b->comp.len = r;
        }
    }
    struct PendingBlock {
        std::future<std::shared_ptr<ParallelBlock>> block;
        size_t rawBytes = 0;
    };
    // Takes the oldest queued block, waits for its compression, records its
    // offset and writes it, so blocks reach the file strictly in order.  Runs
    // on the writer thread, or on the adding thread if the writer thread could
    // not be started.  Called and returns with m_writeLock held; drops it while
    // waiting and writing.
    void writeOldestBlock(std::unique_lock<std::mutex>& lk) {
        PendingBlock pb = std::move(m_pendingBlocks.front());
        m_pendingBlocks.pop_front();
        lk.unlock();
        try {
            std::shared_ptr<ParallelBlock> b = pb.block.get();
            // After a failed block, or once the handler is being torn down
            // without finalize(), blocks are still waited for but no longer
            // written: the block table could not describe them.
            if (!m_writeError && !m_abandonWrites) {
                uint64_t offset = tell();
                m_file->m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(b->startFrame, offset));
                write(b->comp.p.get(), b->comp.len);
            }
            m_compPool.put(std::move(b->comp));
        } catch (...) {
            if (!m_writeError) {
                m_writeError = std::current_exception();
            }
        }
        lk.lock();
        m_inFlightBlocks--;
        m_inFlightBytes -= pb.rawBytes;
        m_spaceCv.notify_one();
    }
    void writerLoop() {
        std::unique_lock<std::mutex> lk(m_writeLock);
        for (;;) {
            m_writeCv.wait(lk, [this] { return !m_pendingBlocks.empty() || m_writerStop; });
            if (m_pendingBlocks.empty()) {
                return;
            }
            writeOldestBlock(lk);
        }
    }
    // Writes every block still queued and stops the writer thread.
    void drainWrites() {
        if (m_writer.joinable()) {
            {
                std::lock_guard<std::mutex> lg(m_writeLock);
                m_writerStop = true;
            }
            m_writeCv.notify_one();
            m_writer.join();
        } else {
            std::unique_lock<std::mutex> lk(m_writeLock);
            while (!m_pendingBlocks.empty()) {
                writeOldestBlock(lk);
            }
        }
    }
    void submitCurrentBlock() {
        if (!m_writerStarted) {
            // The in-order fwrite of each compressed block gets its own thread
            // so the thread adding frames only copies them into blocks.
            m_writerStarted = true;
            try {
                m_writer = std::thread(&V2ZSTDCompressionHandler::writerLoop, this);
            } catch (...) {
                // No thread to spare: write the blocks from this thread instead.
            }
        }
        auto b = std::make_shared<ParallelBlock>();
        b->startFrame = m_curBlockStartFrame;
        b->level = m_curBlockLevel;
        size_t blockBytes = m_curRaw.len;
        b->raw = std::move(m_curRaw);
        m_curRaw = ByteBuf();
        {
            // Bound the work in flight, from submission until the block is
            // written, by both block count (keep the workers fed) and total
            // buffered bytes (so long sequences with large blocks don't balloon
            // memory).  Always leave room for at least this block to make progress.
            std::unique_lock<std::mutex> lk(m_writeLock);
            auto full = [&]() {
                return m_inFlightBlocks > 0 && (m_inFlightBlocks >= m_maxBlocksInFlight || (m_inFlightBytes + blockBytes) > INFLIGHT_BYTE_BUDGET);
            };
            if (m_writer.joinable()) {
                m_spaceCv.wait(lk, [&]() { return !full(); });
            } else {
                while (!m_pendingBlocks.empty() && full()) {
                    writeOldestBlock(lk);
                }
            }
            m_inFlightBlocks++;
            m_inFlightBytes += blockBytes;
        }
        try {
            PendingBlock pb;
            pb.rawBytes = blockBytes;
            try {
                pb.block = std::async(std::launch::async, [this, b]() {
                    compressParallelBlock(b.get());
                    return b;
                });
            } catch (...) {
                // std::async throws if a worker thread can't be started (e.g. heavy
                // thread pressure when many controller uploads run at once).  Compress
                // inline instead and hand back an already-satisfied future so ordering
                // and byte accounting are unchanged.
                compressParallelBlock(b.get());
                std::promise<std::shared_ptr<ParallelBlock>> p;
                p.set_value(b);
                pb.block = p.get_future();
            }
            std::lock_guard<std::mutex> lg(m_writeLock);
            m_pendingBlocks.push_back(std::move(pb));
        } catch (...) {
            // The block never made it into the queue: give back its slot, or a
            // caller that carries on after the exception (parallel_for swallows
            // it) would wait forever for a write that never comes.
            {
                std::lock_guard<std::mutex> lg(m_writeLock);
                m_inFlightBlocks--;
                m_inFlightBytes -= blockBytes;
            }
            m_spaceCv.notify_one();
            throw;
        }
        m_writeCv.notify_one();
        m_curFrameInBlock = 0;
    }
    void addFrameParallel(uint32_t frame, const uint8_t* data) {
        if (m_curFrameInBlock == 0) {
            m_curBlockStartFrame = frame;
            m_blocksStarted++;
            int clevel = m_file->m_compressionLevel == -99 ? 3 : m_file->m_compressionLevel;
            if (clevel < -25 || clevel > 25) {
                clevel = 3;
            }
            if (frame == 0 && (ZSTD_versionNumber() > 10305)) {
                clevel = -5;
            }
            if (ZSTD_versionNumber() <= 10305 && clevel < 0) {
                clevel = 0;
            }
            m_curBlockLevel = clevel;
            // Size the block for all its frames up front (the first block holds
            // 10); only the last block can outgrow it.
            m_curRaw = m_rawPool.get((size_t)std::max<uint32_t>(m_framesPerBlock, 10) * frameBytes());
        }
        if (m_file->m_sparseRanges.empty()) {
            m_curRaw.append(data, m_file->getChannelCount());
        } else {
            for (auto& a : m_file->m_sparseRanges) {
                m_curRaw.append(&data[a.first], a.second);
            }
        }
        m_curFrameInBlock++;
        if ((m_blocksStarted == 1 && m_curFrameInBlock == 10) || (m_curFrameInBlock >= m_framesPerBlock && m_blocksStarted < m_maxBlocks)) {
            submitCurrentBlock();
        }
    }
    void finalizeParallel() {
        if (m_curFrameInBlock) {
            submitCurrentBlock();
        }
        drainWrites();
        m_rawPool.clear();
        m_compPool.clear();
        if (m_writeError) {
            // Surface a failed block (e.g. out of memory) to V2FSEQFile, which
            // reports it through writeFailed().
            std::exception_ptr e = m_writeError;
            m_writeError = nullptr;
            std::rethrow_exception(e);
        }
        V2CompressedHandler::finalize();
    }
    // Bytes one frame adds to a block: its sparse ranges, or every channel.
    size_t frameBytes() const {
        if (m_file->m_sparseRanges.empty()) {
            return m_file->getChannelCount();
        }
        size_t n = 0;
        for (const auto& a : m_file->m_sparseRanges) {
            n += a.second;
        }
        return n;
    }

    virtual void addFrame(uint32_t frame, const uint8_t* data) override {
        if (m_maxBlocksInFlight > 0) {
            addFrameParallel(frame, data);
            return;
        }
        if (m_cctx == nullptr) {
            m_cctx = ZSTD_createCStream();
        }
        if (m_curFrameInBlock == 0) {
            uint64_t offset = tell();
            //LogDebug(VB_SEQUENCE, "  Preparing to create a compressed block of data starting at frame %d, offset  %" PRIu64 ".\n", frame, offset);
            m_file->m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(frame, offset));
            int clevel = m_file->m_compressionLevel == -99 ? 3 : m_file->m_compressionLevel;
            if (clevel < -25 || clevel > 25) {
                clevel = 3;
            }
            if (frame == 0 && (ZSTD_versionNumber() > 10305)) {
                // first frame needs to be grabbed as fast as possible
                // or remotes may be off by a few frames at start.  Thus,
                // if using recent zstd, we'll use the negative levels
                // for the first block so the decompression can
                // be as fast as possible
                clevel = -5;
            }
            if (ZSTD_versionNumber() <= 10305 && clevel < 0) {
                clevel = 0;
            }
            ZSTD_initCStream(m_cctx, clevel);
            //ZSTD_CCtx_reset(m_cctx, ZSTD_reset_session_only);
            //ZSTD_CCtx_refCDict(m_cctx, NULL);
            //ZSTD_CCtx_setParameter(m_cctx, ZSTD_c_compressionLevel, clevel);

#ifdef ZSTD_STATIC_LINKING_ONLY
            ZSTD_CCtx_setParameter(m_cctx, ZSTD_c_nbWorkers, std::thread::hardware_concurrency());
            ZSTD_CCtx_refThreadPool(m_cctx, ZSTDThreadPoolHolder::INSTANCE.getPool());
#endif
        }

        uint8_t* curData = (uint8_t*)data;
        if (m_file->m_sparseRanges.empty()) {
            ZSTD_inBuffer_s input = {
                curData,
                m_file->getChannelCount(),
                0
            };
            compressData(m_cctx, input, m_outBuffer);
        } else {
            for (auto& a : m_file->m_sparseRanges) {
                ZSTD_inBuffer_s input = {
                    &curData[a.first],
                    a.second,
                    0
                };
                compressData(m_cctx, input, m_outBuffer);
            }
        }

        if (m_outBuffer.pos > V2FSEQ_OUT_BUFFER_FLUSH_SIZE) {
            //buffer is getting full, better flush it
            write(m_outBuffer.dst, m_outBuffer.pos);
            m_outBuffer.pos = 0;
        }

        m_curFrameInBlock++;
        //if we hit the max per block OR we're in the first block and hit frame #10
        //we'll start a new block.  We want the first block to be small so startup is
        //quicker and we can get the first few frames as fast as possible.
        if ((m_curBlock == 0 && m_curFrameInBlock == 10) || (m_curFrameInBlock >= m_framesPerBlock && m_file->m_frameOffsets.size() < m_maxBlocks)) {
            endBlock();
            //LogDebug(VB_SEQUENCE, "  Finalized block of data ending at frame %d.  Frames in block: %d.\n", frame, m_curFrameInBlock);
            m_curFrameInBlock = 0;
            m_curBlock++;
        }
    }
    virtual void finalize() override {
        if (m_maxBlocksInFlight > 0) {
            finalizeParallel();
            return;
        }
        if (m_curFrameInBlock) {
            endBlock();
            LogDebug(VB_SEQUENCE, "  Finalized last block of data.  Frames in block: %d.\n", m_curFrameInBlock);
            m_curFrameInBlock = 0;
            m_curBlock++;
        }
        V2CompressedHandler::finalize();
    }

    ZSTD_CCtx* m_cctx = nullptr;
    ZSTD_DStream* m_dctx = nullptr;
    ZSTD_outBuffer_s m_outBuffer;
    ZSTD_inBuffer_s m_inBuffer;
    // What m_outBuffer.dst can actually hold.  m_outBuffer.size is the limit
    // handed to zstd for one frame and moves with every frame read, so it
    // cannot answer "does this fit".
    uint64_t m_outBufferCapacity = 0;

    // Block-parallel write state (see constructor).  m_maxBlocksInFlight == 0
    // selects the serial streaming path (single-core hosts).
    static constexpr size_t INFLIGHT_BYTE_BUDGET = 512ull * 1024 * 1024;
    // Smaller frames gain a few percent at the usual level, and more at lower levels or in
    // sequences of 10 minutes and longer. Their blocks stay as they were all the same, so
    // that nothing changes for ordinary shows and their players.
    static constexpr size_t LONG_WINDOW_FRAME_BYTES = 1024 * 1024;
    int m_numWorkers = 1;
    int m_maxBlocksInFlight = 0;
    uint32_t m_blocksStarted = 0;
    uint32_t m_curBlockStartFrame = 0;
    int m_curBlockLevel = 2;
    ByteBuf m_curRaw;
    // Declared before m_pendingBlocks so that, if the handler is destroyed
    // without finalize(), the futures finish (and stop using the pools) first.
    BufferPool m_rawPool;
    BufferPool m_compPool;
    // Guards the queue, the in-flight counts and m_writerStop.
    std::mutex m_writeLock;
    std::condition_variable m_writeCv; // a block was queued, or stop
    std::condition_variable m_spaceCv; // a block was written
    std::deque<PendingBlock> m_pendingBlocks;
    int m_inFlightBlocks = 0;
    size_t m_inFlightBytes = 0;
    bool m_writerStop = false;
    bool m_writerStarted = false;
    std::thread m_writer;
    // Touched only by whichever thread writes blocks; read by the adding thread
    // once the writer has been joined.
    std::exception_ptr m_writeError;
    std::atomic<bool> m_abandonWrites{ false };

    // Block-parallel read state (see bulkConfigure).  m_bulkWorkers == 0 selects
    // the serial streaming path, which is what ReadPattern::Streaming - the
    // default, and everything realtime - always gets.
    static constexpr uint64_t BULK_INFLIGHT_BYTE_BUDGET = 256ull * 1024 * 1024;
    bool m_bulkConfigured = false;
    int m_bulkWorkers = 0;
    std::vector<BulkSlot> m_bulkSlots;
    std::vector<std::thread> m_bulkPool;
    std::deque<uint32_t> m_bulkQueue; // slot indices waiting to be decompressed
    std::mutex m_bulkMutex;
    std::condition_variable m_bulkWork; // wakes the workers
    std::condition_variable m_bulkDone; // wakes the caller
    bool m_bulkStop = false;
    uint32_t m_bulkNextDispatch = 0;
    uint32_t m_bulkWindowStart = 0;
    uint32_t m_bulkCurBlock = NO_BLOCK;
};
#endif

#ifndef NO_ZLIB
class V2ZLIBCompressionHandler : public V2CompressedHandler {
public:
    V2ZLIBCompressionHandler(V2FSEQFile* f) :
        V2CompressedHandler(f),
        m_stream(nullptr),
        m_outBuffer(nullptr),
        m_inBuffer(nullptr) {
    }
    virtual ~V2ZLIBCompressionHandler() {
        if (m_outBuffer) {
            free(m_outBuffer);
        }
        if (m_inBuffer) {
            free(m_inBuffer);
        }
    }
    virtual uint8_t getCompressionType() override { return 2; }
    virtual std::string GetType() const override { return "Compressed ZLIB"; }

    virtual FrameData* getFrame(uint32_t frame) override {
        if ((m_curBlock + 1) >= m_file->m_frameOffsets.size() || (frame < m_file->m_frameOffsets[m_curBlock].first) || (frame >= m_file->m_frameOffsets[m_curBlock + 1].first)) {
            //frame is not in the current block
            m_curBlock = findBlockForFrame(frame);
            seek(m_file->m_frameOffsets[m_curBlock].second, SEEK_SET);
            uint64_t len = blockLength(m_curBlock);
            if (m_inBuffer) {
                free(m_inBuffer);
            }
            m_inBuffer = len ? (uint8_t*)malloc(len) : nullptr;
            if (m_inBuffer == nullptr) {
                len = 0;
            } else {
                uint64_t bread = read((void*)m_inBuffer, len);
                if (bread != len) {
                    LogErr(VB_SEQUENCE, "Failed to read channel data for frame %d!   Needed to read %" PRIu64 " but read %" PRIu64 "\n", frame, len, bread);
                    m_file->noteReadFailed();
                    len = bread;
                }
            }

            if (m_curBlock + 2 < m_file->m_frameOffsets.size()) {
                //let the kernel know that we'll likely need the next block in the near future
                preload(tell(), blockLength(m_curBlock + 1));
            }

            if (m_stream == nullptr) {
                m_stream = (z_stream*)calloc(1, sizeof(z_stream));
                m_stream->next_in = m_inBuffer;
                m_stream->avail_in = len;
                inflateInit(m_stream);
            }
            if (m_outBuffer != nullptr) {
                free(m_outBuffer);
            }
            uint32_t blockEnd = m_file->m_frameOffsets[m_curBlock + 1].first > m_file->getNumFrames() ? m_file->getNumFrames() : m_file->m_frameOffsets[m_curBlock + 1].first;
            uint32_t blockStart = m_file->m_frameOffsets[m_curBlock].first;
            uint32_t numFrames = blockEnd > blockStart ? blockEnd - blockStart : 0;
            uint64_t outsize = (uint64_t)numFrames * m_file->getChannelCount();
            m_outBuffer = outsize ? (uint8_t*)malloc(outsize) : nullptr;
            m_outBufferSize = m_outBuffer ? outsize : 0;
            m_stream->next_out = m_outBuffer;
            m_stream->avail_out = m_outBufferSize;

            if (m_outBuffer != nullptr) {
                if (inflate(m_stream, Z_SYNC_FLUSH) == Z_DATA_ERROR) {
                    m_file->noteReadFailed();
                }
                // corrupt data leaves the rest of the block unwritten; blank it, as the zstd path does
                if (m_stream->total_out < m_outBufferSize) {
                    m_file->noteReadFailed();
                    memset(m_outBuffer + m_stream->total_out, 0, m_outBufferSize - m_stream->total_out);
                }
            }
            inflateEnd(m_stream);
            free(m_stream);
            m_stream = nullptr;
        }
        UncompressedFrameData* data = new UncompressedFrameData(frame, m_file->m_dataBlockSize, m_file->m_rangesToRead);
        if (!frameBufferAllocated(data, frame, m_file->m_dataBlockSize)) {
            return data;
        }

        //see the matching check in the ZSTD handler - the block table can put
        //this frame outside the block it selected
        uint32_t blockStart = m_file->m_frameOffsets[m_curBlock].first;
        uint64_t frameEnd = frame < blockStart ? 0 : ((uint64_t)(frame - blockStart) + 1) * m_file->getChannelCount();
        if (m_outBuffer == nullptr || frame < blockStart || frameEnd > m_outBufferSize) {
            LogErr(VB_SEQUENCE, "Frame %d is not within block %d (starts at frame %d).  Aborting frame load.\n",
                   (int)frame, (int)m_curBlock, (int)blockStart);
            m_file->noteReadFailed();
            return data;
        }
        uint64_t fidx = (uint64_t)(frame - blockStart) * m_file->getChannelCount();
        uint8_t* fdata = (uint8_t*)m_outBuffer;
        if (!m_file->m_sparseRanges.empty()) {
            memcpy(data->m_data, &fdata[fidx], m_file->getChannelCount());
        } else {
            uint32_t sz = 0;
            //read the ranges into the buffer
            for (auto& rng : data->m_ranges) {
                if (rng.first < m_file->getChannelCount()) {
                    memcpy(&data->m_data[sz], &fdata[fidx + rng.first], rng.second);
                    sz += rng.second;
                }
            }
        }
        return data;
    }
    // One deflate() call stops once the output buffer is full, leaving the
    // rest of the input unconsumed; the next caller then points next_in
    // somewhere else and that remainder is silently dropped.  Keep going,
    // flushing as needed, until all of it has been taken.
    void deflateInput(uint8_t* in, uint32_t len) {
        m_stream->next_in = in;
        m_stream->avail_in = len;
        while (m_stream->avail_in > 0) {
            if (m_stream->avail_out == 0) {
                write(m_outBuffer, V2FSEQ_OUT_BUFFER_SIZE);
                m_stream->next_out = m_outBuffer;
                m_stream->avail_out = V2FSEQ_OUT_BUFFER_SIZE;
            }
            int zr = deflate(m_stream, Z_NO_FLUSH);
            if (zr != Z_OK) {
                LogErr(VB_SEQUENCE, "zlib could not compress sequence block %d: %d\n", (int)m_curBlock, zr);
                noteWriteFailed();
                break;
            }
        }
    }
    virtual void addFrame(uint32_t frame, const uint8_t* data) override {
        if (m_outBuffer == nullptr) {
            m_outBuffer = (uint8_t*)malloc(V2FSEQ_OUT_BUFFER_SIZE);
        }
        if (m_stream == nullptr) {
            m_stream = (z_stream*)calloc(1, sizeof(z_stream));
        }
        if (m_curFrameInBlock == 0) {
            uint64_t offset = tell();
            m_file->m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(frame, offset));
            deflateEnd(m_stream);
            memset(m_stream, 0, sizeof(z_stream));
        }
        if (m_curFrameInBlock == 0) {
            int clevel = m_file->m_compressionLevel == -99 ? 3 : m_file->m_compressionLevel;
            if (clevel < 0 || clevel > 9) {
                clevel = 3;
            }
            deflateInit(m_stream, clevel);
            m_stream->next_out = m_outBuffer;
            m_stream->avail_out = V2FSEQ_OUT_BUFFER_SIZE;
        }

        uint8_t* curData = (uint8_t*)data;
        if (m_file->m_sparseRanges.empty()) {
            deflateInput(curData, m_file->getChannelCount());
        } else {
            for (auto& a : m_file->m_sparseRanges) {
                deflateInput(&curData[a.first], a.second);
            }
        }
        if (m_stream->avail_out < (V2FSEQ_OUT_BUFFER_SIZE - V2FSEQ_OUT_BUFFER_FLUSH_SIZE)) {
            //buffer is getting full, better flush it
            uint64_t sz = V2FSEQ_OUT_BUFFER_SIZE;
            sz -= m_stream->avail_out;
            write(m_outBuffer, sz);
            m_stream->next_out = m_outBuffer;
            m_stream->avail_out = V2FSEQ_OUT_BUFFER_SIZE;
        }
        m_curFrameInBlock++;
        //if we hit the max per block OR we're in the first block and hit frame #10
        //we'll start a new block.  We want the first block to be small so startup is
        //quicker and we can get the first few frames as fast as possible.
        if ((m_curBlock == 0 && m_curFrameInBlock == 10) || (m_curFrameInBlock == m_framesPerBlock && m_file->m_frameOffsets.size() < m_maxBlocks)) {
            int zr;
            while ((zr = deflate(m_stream, Z_FINISH)) != Z_STREAM_END) {
                if (zr != Z_OK) {
                    LogErr(VB_SEQUENCE, "zlib could not finish sequence block %d: %d\n", (int)m_curBlock, zr);
                    noteWriteFailed();
                    break;
                }
                uint64_t sz = V2FSEQ_OUT_BUFFER_SIZE;
                sz -= m_stream->avail_out;
                write(m_outBuffer, sz);
                m_stream->next_out = m_outBuffer;
                m_stream->avail_out = V2FSEQ_OUT_BUFFER_SIZE;
            }
            uint64_t sz = V2FSEQ_OUT_BUFFER_SIZE;
            sz -= m_stream->avail_out;
            write(m_outBuffer, sz);
            m_stream->next_out = m_outBuffer;
            m_stream->avail_out = V2FSEQ_OUT_BUFFER_SIZE;

            m_curFrameInBlock = 0;
            m_curBlock++;
        }
    }
    virtual void finalize() override {
        if (m_curFrameInBlock) {
            int zr;
            while ((zr = deflate(m_stream, Z_FINISH)) != Z_STREAM_END) {
                if (zr != Z_OK) {
                    LogErr(VB_SEQUENCE, "zlib could not finish sequence block %d: %d\n", (int)m_curBlock, zr);
                    noteWriteFailed();
                    break;
                }
                uint64_t sz = V2FSEQ_OUT_BUFFER_SIZE;
                sz -= m_stream->avail_out;
                write(m_outBuffer, sz);
                m_stream->next_out = m_outBuffer;
                m_stream->avail_out = V2FSEQ_OUT_BUFFER_SIZE;
            }
            uint64_t sz = V2FSEQ_OUT_BUFFER_SIZE;
            sz -= m_stream->avail_out;
            write(m_outBuffer, sz);
            m_stream->next_out = m_outBuffer;
            m_stream->avail_out = V2FSEQ_OUT_BUFFER_SIZE;

            m_curFrameInBlock = 0;
            m_curBlock++;
        }
        V2CompressedHandler::finalize();
    }

    z_stream* m_stream;
    uint8_t* m_outBuffer;
    // bytes m_outBuffer can hold on the read side (0 when it holds the fixed
    // size write buffer, which the read path never touches)
    uint64_t m_outBufferSize = 0;
    uint8_t* m_inBuffer;
};
#endif

void V2FSEQFile::createHandler() {
    switch (m_compressionType) {
    case CompressionType::none:
        m_handler = new V2NoneCompressionHandler(this);
        break;
    case CompressionType::zstd:
#ifdef NO_ZSTD
        LogErr(VB_ALL, "No support for zstd compression");
#else
        m_handler = new V2ZSTDCompressionHandler(this);
#endif
        break;
    case CompressionType::zlib:
#ifdef NO_ZLIB
        LogErr(VB_ALL, "No support for zlib compression");
#else
        m_handler = new V2ZLIBCompressionHandler(this);
#endif
        break;
    }
    if (m_handler == nullptr) {
        LogDebug(VB_SEQUENCE, "Creating a default none compression handler. %d", (int)m_compressionType);
        m_handler = new V2NoneCompressionHandler(this);
    }
}

V2FSEQFile::V2FSEQFile(const std::string& fn, CompressionType ct, int cl) :
    FSEQFile(fn),
    m_compressionType(ct),
    m_compressionLevel(cl),
    m_allowExtendedBlocks(false),
    m_handler(nullptr) {
    m_seqVersionMajor = V2FSEQ_MAJOR_VERSION;
    m_seqVersionMinor = V2FSEQ_MINOR_VERSION;

    createHandler();
}
void V2FSEQFile::fitSparseRangesToHeader(std::vector<std::pair<uint32_t, uint32_t>>& ranges) {
    if (ranges.size() <= 255) {
        return;
    }
    std::sort(ranges.begin(), ranges.end());
    while (ranges.size() > 255) {
        size_t best = 1;
        uint32_t bestGap = UINT32_MAX;
        for (size_t i = 1; i < ranges.size(); ++i) {
            uint32_t prevEnd = ranges[i - 1].first + ranges[i - 1].second;
            uint32_t gap = ranges[i].first > prevEnd ? ranges[i].first - prevEnd : 0;
            if (gap < bestGap) {
                bestGap = gap;
                best = i;
            }
        }
        auto& prev = ranges[best - 1];
        uint32_t end = std::max(prev.first + prev.second, ranges[best].first + ranges[best].second);
        prev.second = end - prev.first;
        ranges.erase(ranges.begin() + best);
    }
}

void V2FSEQFile::writeHeader() {
    if (!m_sparseRanges.empty()) {
        //make sure the sparse ranges fit, and then
        //recalculate the channel count for in the fseq
        std::vector<std::pair<uint32_t, uint32_t>> newRanges;
        for (auto& a : m_sparseRanges) {
            if (a.first < m_seqChannelCount) {
                if (a.first + a.second > m_seqChannelCount) {
                    a.second = m_seqChannelCount - a.first;
                }
                newRanges.push_back(a);
            }
        }
        m_sparseRanges = newRanges;
        if (m_seqVersionMinor < 3) {
            fitSparseRangesToHeader(m_sparseRanges);
        }
        if (!m_sparseRanges.empty()) {
            m_seqChannelCount = 0;
            for (auto& a : m_sparseRanges) {
                m_seqChannelCount += a.second;
            }
        }
    }

    // Additional file format documentation available at:
    // https://github.com/FalconChristmas/fpp/blob/master/docs/FSEQ_Sequence_File_Format.txt#L17

    uint16_t maxBlocks = m_handler->computeMaxBlocks(m_allowExtendedBlocks ? 4095 : 255) & 0xFFF;

    // A table longer than the header can count goes whole into an 'SR' block.  The
    // header keeps the first 255 so readers that predate 'SR' still play those channels.
    std::erase_if(m_variableHeaders, [](const VariableHeader& vh) { return vh.code[0] == 'S' && vh.code[1] == 'R'; });
    size_t headerRanges = m_sparseRanges.size();
    if (headerRanges > 255) {
        headerRanges = 255;
        VariableHeader sr;
        sr.code[0] = 'S';
        sr.code[1] = 'R';
        sr.extendedData = true;
        sr.data.resize(m_sparseRanges.size() * V2FSEQ_SPARSE_RANGE_SIZE);
        for (size_t i = 0; i < m_sparseRanges.size(); i++) {
            write3ByteUInt(&sr.data[i * V2FSEQ_SPARSE_RANGE_SIZE], m_sparseRanges[i].first);
            write3ByteUInt(&sr.data[i * V2FSEQ_SPARSE_RANGE_SIZE + 3], m_sparseRanges[i].second);
        }
        m_variableHeaders.push_back(sr);
    }

    // Compute headerSize to include the header, compression blocks and sparse ranges
    int headerSize = V2FSEQ_HEADER_SIZE;
    headerSize += maxBlocks * V2FSEQ_COMPRESSION_BLOCK_SIZE;
    headerSize += headerRanges * V2FSEQ_SPARSE_RANGE_SIZE;

    // Channel data offset is the headerSize plus size of variable headers
    // Round to a product of 4 for better memory alignment
    m_seqChanDataOffset = headerSize;
    uint64_t seqChanDataOffset2 = headerSize;
    for (auto& a : m_variableHeaders) {
        uint32_t sze = a.data.size() + FSEQ_VARIABLE_HEADER_SIZE;
        if (a.extendedData) {
            seqChanDataOffset2 += FSEQ_VARIABLE_HEADER_SIZE + 14;
            m_seqChanDataOffset += FSEQ_VARIABLE_HEADER_SIZE + 14;
        } else if (sze <= (14 + FSEQ_VARIABLE_HEADER_SIZE)) {
            // smaller than the extended data type so would never be output
            // as extended data
            m_seqChanDataOffset += sze;
            seqChanDataOffset2 += sze; // smaller than the shifted size
        } else {
            // could potentially be placed in the extended area if the header is too large
            // record both sizes to compare later
            m_seqChanDataOffset += sze;
            seqChanDataOffset2 += FSEQ_VARIABLE_HEADER_SIZE + 14; //64bit offset into file, 32bit length, new 2byte code
        }
    }
    bool forceExtended = false;
    if (m_seqVersionMinor >= 2 && (m_seqChanDataOffset >= 0xFFFF)) {
        // beyond the byte header size.  The variable header data will need to be stored elsewhere
        m_seqChanDataOffset = seqChanDataOffset2;
        forceExtended = true;
    }
    m_seqChanDataOffset = roundTo4Internal(m_seqChanDataOffset);

    // Use m_seqChanDataOffset for buffer size to avoid additional writes or buffer allocations
    // It also comes pre-memory aligned to avoid adding padding
    //uint8_t header[m_seqChanDataOffset]; // MSW does not support non compile time constant array sizes
    uint8_t* header = (uint8_t*)malloc(m_seqChanDataOffset);
    memset(header, 0, m_seqChanDataOffset);

    // File identifier (PSEQ) - 4 bytes
    header[0] = 'P';
    header[1] = 'S';
    header[2] = 'E';
    header[3] = 'Q';

    // Channel data start offset - 2 bytes
    write2ByteUInt(&header[4], m_seqChanDataOffset);

    // File format version - 2 bytes
    // 2.3 only changes how the sparse ranges are stored, so a file that doesn't
    // need it is marked 2.2 and older readers take it without complaint.
    header[6] = (m_seqVersionMinor >= 3 && headerRanges == m_sparseRanges.size()) ? 2 : m_seqVersionMinor;
    header[7] = m_seqVersionMajor;

    // Computed header length - 2 bytes
    write2ByteUInt(&header[8], headerSize);
    // Channel count - 4 bytes
    write4ByteUInt(&header[10], m_seqChannelCount);
    // Number of frames - 4 bytes
    write4ByteUInt(&header[14], m_seqNumFrames);

    // Step time in milliseconds - 1 byte
    header[18] = m_seqStepTime;
    // Flags (unused & reserved, should be 0) - 1 byte
    header[19] = 0;
    // Compression type and upper 4 bits of max blocks- 1 byte
    header[20] = ((maxBlocks >> 4) & 0xF0) | m_handler->getCompressionType();
    // Number of blocks in compressed channel data (should be 0 if not compressed) - 1 byte, lower 8 bits
    header[21] = maxBlocks & 0xFF;
    // Number of ranges in sparse range index - 1 byte
    header[22] = headerRanges;
    // Flags (unused & reserved, should be 0) - 1 byte
    header[23] = 0;

    // Timestamp based UUID - 8 bytes
    if (m_uniqueId == 0) {
        m_uniqueId = GetTime();
    }
    memcpy(&header[24], &m_uniqueId, sizeof(m_uniqueId));

    int writePos = V2FSEQ_HEADER_SIZE;

    // Empty compression blocks are automatically added when calculating headerSize (see maxBlocks)
    // Their data is initialized to 0 by memset and computed later
    writePos += maxBlocks * V2FSEQ_COMPRESSION_BLOCK_SIZE;

    // Sparse ranges
    // 6 byte size (3 byte value + 3 byte value)
    for (size_t i = 0; i < headerRanges; i++) {
        write3ByteUInt(&header[writePos], m_sparseRanges[i].first);
        write3ByteUInt(&header[writePos + 3], m_sparseRanges[i].second);
        writePos += V2FSEQ_SPARSE_RANGE_SIZE;
    }

    // Variable headers
    // 4 byte size minimum (2 byte length + 2 byte code)
    int idx = 0;
    m_handler->m_variableHeaderOffsets.resize(m_variableHeaders.size());
    for (auto& a : m_variableHeaders) {
        uint32_t len = FSEQ_VARIABLE_HEADER_SIZE + a.data.size();
        bool doExtended = a.extendedData;
        if (!doExtended && forceExtended && len > 18) {
            // longer than the extended header and we need to save space
            doExtended = true;
        }
        if (doExtended) {
            len = 14 + FSEQ_VARIABLE_HEADER_SIZE;
        }
        write2ByteUInt(&header[writePos], len);
        writePos += 2;
        if (doExtended) {
            header[writePos] = 'E';
            header[writePos + 1] = 'D';
            writePos += 2;
        }
        header[writePos] = a.code[0];
        header[writePos + 1] = a.code[1];
        writePos += 2;
        if (doExtended) {
            memset(&header[writePos], 0, 8);
            m_handler->m_variableHeaderOffsets[idx] = writePos;
            writePos += 8; //file position
            write4ByteUInt(&header[writePos], a.data.size());
            writePos += 4;
        } else {
            m_handler->m_variableHeaderOffsets[idx] = 0;
            if (!a.data.empty()) {
                memcpy(&header[writePos], a.data.data(), a.data.size());
            }
            writePos += a.data.size();
        }
        ++idx;
    }

    // Validate final write position matches expected channel data offset
    if ((uint64_t)roundTo4Internal(writePos) != m_seqChanDataOffset) {
        LogErr(VB_SEQUENCE, "Final write position (%d, roundTo4 = %d) does not match channel data offset (%d)! This means the header size failed to compute an accurate buffer size.\n", writePos, roundTo4Internal(writePos), m_seqChanDataOffset);
    }

    // Write full header at once
    // header buffer is sized to the value of m_seqChanDataOffset, which comes padded for memory alignment
    // If writePos extends past m_seqChanDataOffset (in error), writing m_seqChanDataOffset prevents data overflow
    write(header, m_seqChanDataOffset);

    free(header);

    LogDebug(VB_SEQUENCE, "Setup for writing v2 FSEQ\n");
    dumpInfo(true);
}

V2FSEQFile::V2FSEQFile(const std::string& fn, FILE* file, const std::vector<uint8_t>& header) :
    FSEQFile(fn, file, header),
    m_compressionType(none),
    m_allowExtendedBlocks(false),
    m_handler(nullptr) {
    if (m_seqVersionMajor == 2 && m_seqVersionMinor > 3) {
        LogErr(VB_SEQUENCE, "Unknown minor version: %d.  FSEQ may not load properly.\n", m_seqVersionMinor);
    }

    if (header[0] == V1ESEQ_HEADER_IDENTIFIER) {
        m_compressionType = CompressionType::none;

        uint32_t modelStart = read4ByteUInt(&header[12]);
        uint32_t modelLen = read4ByteUInt(&header[16]);

        // ESEQ files use 1 based start channels, offset to start at 0
        m_sparseRanges.push_back(std::pair<uint32_t, uint32_t>(modelStart ? modelStart - 1 : modelStart, modelLen));
    } else {
        switch (header[20] & 0xF) {
        case 0:
            m_compressionType = CompressionType::none;
            break;
        case 1:
            m_compressionType = CompressionType::zstd;
            break;
        case 2:
            m_compressionType = CompressionType::zlib;
            break;
        default:
            LogErr(VB_SEQUENCE, "Unknown compression type: %d\n", (int)header[20]);
        }

        // readPos tracks the reader index for variable length data past the fixed header size
        // This is used to check for reader index overflows
        int readPos = V2FSEQ_HEADER_SIZE;

        // Read compression blocks
        // 8 byte size each (4 byte firstFrame + 4 byte length)
        // header[21] is the "max blocks count" field, lower 8 bits
        // header[20] & 0xF0 is the upper 4 bits, total 12 bits
        // for maximum of 4095 blocks
        uint64_t lastBlockOffset = m_seqChanDataOffset;
        uint32_t numBlocks = header[20];
        numBlocks &= 0xF0;
        numBlocks <<= 4;
        numBlocks |= header[21];

        // The block and sparse range counts are file data too; don't let them
        // walk readPos past the header buffer.
        if ((uint64_t)readPos + (uint64_t)numBlocks * V2FSEQ_COMPRESSION_BLOCK_SIZE > header.size()) {
            uint32_t fits = (header.size() - readPos) / V2FSEQ_COMPRESSION_BLOCK_SIZE;
            LogErr(VB_SEQUENCE, "FSEQ header claims %d compression blocks but only has room for %d.  File is truncated or corrupt.\n",
                   (int)numBlocks, (int)fits);
            numBlocks = fits;
        }

        uint32_t lastFirstFrame = 0;
        for (uint32_t i = 0; i < numBlocks; i++) {
            uint32_t firstFrame = read4ByteUInt(&header[readPos]);
            uint64_t length = read4ByteUInt(&header[readPos + 4]);

            if (length > 0) {
                // These start frames are file data.  Every reader indexes a
                // block as (frame - block start) and searches the table by
                // walking forward, so a table that is not in order - the
                // writer's own finalize() has seen files whose block table was
                // never filled in - drives that index off the front of the
                // decompressed block.  Hold the ordering here, where the table
                // is built, rather than at each of the places that trust it.
                if (firstFrame < lastFirstFrame || (m_frameOffsets.empty() && firstFrame != 0)) {
                    LogErr(VB_SEQUENCE, "FSEQ block %d claims to start at frame %d, out of order with the block before it at %d.  Block table is corrupt.\n",
                           (int)i, (int)firstFrame, (int)lastFirstFrame);
                    firstFrame = lastFirstFrame;
                }
                m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(firstFrame, lastBlockOffset));
                lastFirstFrame = firstFrame;
                lastBlockOffset += length;
            }

            readPos += V2FSEQ_COMPRESSION_BLOCK_SIZE;

            // Duplicated legacy behavior
            // Preloads up to [length] bytes starting at m_seqChanDataOffset
            // This pre-buffers the first compression block
            if (i == 0) {
                preload(m_seqChanDataOffset, length);
            }
        }

        // The block lengths read above sum to exactly the channel data, so once
        // every block has been seen lastBlockOffset is the end of the channel
        // data.  Anything the writer put after it (extended variable headers,
        // embedded files) is not part of any block.
        const bool haveBlocks = !m_frameOffsets.empty();
        uint64_t chanDataEnd = lastBlockOffset;

        if (m_compressionType == CompressionType::none) {
            // Push frame offsets that cover the entire file length given the channel data is effectively a single block
            // For uncompressed blocks, maxBlocks should always be 0 and m_frameOffsets initially empty
            m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(0, m_seqChanDataOffset));
        } else if (m_frameOffsets.size() == 0) {
            LogErr(VB_SEQUENCE, "FSEQ file corrupt: did not load any block references from header.\n");

            // File is flagged as compressed but no compression blocks were read
            // The file is likely corrupted, read the full channel data as a single block as a recovery attempt
            m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(0, m_seqChanDataOffset));
        }

        // Push a final frame offset that terminates the last block.  Without a
        // usable block table (uncompressed, or the corrupt-file recovery above)
        // fall back to the file size so the last block still covers the data.
        if (!haveBlocks || chanDataEnd > m_seqFileSize || chanDataEnd <= m_seqChanDataOffset) {
            chanDataEnd = m_seqFileSize;
        }
        // Every reader takes a block's length as the next block's offset minus
        // its own, so no block may start past the end of the data.  A table
        // claiming more bytes than the file holds would otherwise leave the
        // later blocks past chanDataEnd and their lengths underflow to nearly
        // 2^64.  Clamp here, where the table is built.
        bool clamped = false;
        for (auto& fo : m_frameOffsets) {
            if (fo.second > chanDataEnd) {
                fo.second = chanDataEnd;
                clamped = true;
            }
        }
        if (clamped) {
            LogErr(VB_SEQUENCE, "FSEQ block table runs past the end of the channel data (%" PRIu64 " bytes).  File is truncated or corrupt.\n",
                   chanDataEnd);
        }
        m_frameOffsets.push_back(std::pair<uint32_t, uint64_t>(getNumFrames() + 2, chanDataEnd));

        // Read sparse ranges
        // 6 byte size each (3 byte firstChannel + 3 byte length)
        // header[22] is the "sparse range count" field
        int numRanges = header[22];
        // Writers before 2.3 stored tables of more than 255 ranges with only the low
        // byte of the count.  Take the count implied by the header size (bytes 8-9) when
        // its low byte matches, the table fits in the header, and the ranges add up to
        // the channel count.
        int tableEnd = read2ByteUInt(&header[8]);
        if (tableEnd > readPos + numRanges * V2FSEQ_SPARSE_RANGE_SIZE && tableEnd <= (int)header.size() &&
            (tableEnd - readPos) % V2FSEQ_SPARSE_RANGE_SIZE == 0) {
            int fullRanges = (tableEnd - readPos) / V2FSEQ_SPARSE_RANGE_SIZE;
            uint64_t total = 0;
            for (int i = 0; i < fullRanges; i++) {
                total += read3ByteUInt(&header[readPos + i * V2FSEQ_SPARSE_RANGE_SIZE + 3]);
            }
            if ((fullRanges & 0xFF) == numRanges && total == m_seqChannelCount) {
                LogInfo(VB_SEQUENCE, "FSEQ header range count %d is the low byte of %d, using %d.\n", numRanges, fullRanges, fullRanges);
                numRanges = fullRanges;
            }
        }
        if (readPos + numRanges * V2FSEQ_SPARSE_RANGE_SIZE > (int)header.size()) {
            LogErr(VB_SEQUENCE, "FSEQ header claims %d sparse ranges but only has room for %d.  File is truncated or corrupt.\n",
                   numRanges, ((int)header.size() - readPos) / V2FSEQ_SPARSE_RANGE_SIZE);
            numRanges = ((int)header.size() - readPos) / V2FSEQ_SPARSE_RANGE_SIZE;
        }
        for (int i = 0; i < numRanges; i++) {
            uint32_t startChan = read3ByteUInt(&header[readPos]);
            uint32_t length = read3ByteUInt(&header[readPos + 3]);

            m_sparseRanges.push_back(std::pair<uint32_t, uint32_t>(startChan, length));

            readPos += V2FSEQ_SPARSE_RANGE_SIZE;
        }

        // Validate read position matches expected header size
        // This does not include the variable headers length
        uint16_t headerSize = read2ByteUInt(&header[8]);

        if (readPos != headerSize) {
            LogErr(VB_SEQUENCE, "Read position (%d) does not match expected header size %d!\n", readPos, headerSize);
        }

        // Read timestamp based UUID - 8 bytes
        // This does not advance readPos since it is a fixed index
        m_uniqueId = *((uint64_t*)&header[24]);

        // The remainder of the buffer (m_seqChanDataOffset - headerSize) contains an unknown count of variable headers
        // This will loop and continue reading until it hits padding or m_seqChanDataOffset
        // As long as readPos == headerSize prior to this call, the read is a success
        parseVariableHeaders(header, readPos);

        // 2.3+: the whole table when it is longer than the 255 the header can count.
        // Only take it when it extends the header's table and covers the channel count,
        // so a stale copy carried along by an older writer is ignored.
        auto sr = std::find_if(m_variableHeaders.begin(), m_variableHeaders.end(),
                               [](const VariableHeader& vh) { return vh.code[0] == 'S' && vh.code[1] == 'R'; });
        if (sr != m_variableHeaders.end()) {
            std::vector<std::pair<uint32_t, uint32_t>> ranges;
            uint64_t total = 0;
            for (size_t pos = 0; pos + V2FSEQ_SPARSE_RANGE_SIZE <= sr->data.size(); pos += V2FSEQ_SPARSE_RANGE_SIZE) {
                ranges.emplace_back(read3ByteUInt(&sr->data[pos]), read3ByteUInt(&sr->data[pos + 3]));
                total += ranges.back().second;
            }
            if (sr->data.size() % V2FSEQ_SPARSE_RANGE_SIZE == 0 && ranges.size() > 255 && m_sparseRanges.size() == 255 &&
                std::equal(m_sparseRanges.begin(), m_sparseRanges.end(), ranges.begin()) && total == m_seqChannelCount) {
                m_sparseRanges = std::move(ranges);
            } else {
                LogErr(VB_SEQUENCE, "FSEQ extended sparse range block does not match the header, using the %d ranges in the header.\n", (int)m_sparseRanges.size());
            }
            m_variableHeaders.erase(sr);
        }
    }

    createHandler();
}
V2FSEQFile::~V2FSEQFile() {
    if (m_handler) {
        delete m_handler;
    }
}
void V2FSEQFile::dumpInfo(bool indent) {
    FSEQFile::dumpInfo(indent);
    char ind[5] = "    ";
    if (!indent) {
        ind[0] = 0;
    }

    LogDebug(VB_SEQUENCE, "%sSequence File Information\n", ind);
    LogDebug(VB_SEQUENCE, "%scompressionType       : %d(%s)\n", ind, m_compressionType, CompressionTypeString().c_str());
    LogDebug(VB_SEQUENCE, "%snumBlocks             : %d\n", ind, m_handler->computeMaxBlocks());
    // Commented out to declutter the logs ... we can add it back in if we start seeing issues
    //for (auto &a : m_frameOffsets) {
    //    LogDebug(VB_SEQUENCE, "%s      %d              : %" PRIu64 "\n", ind, a.first, a.second);
    //}
    LogDebug(VB_SEQUENCE, "%snumRanges             : %d\n", ind, m_sparseRanges.size());
    // Commented out to declutter the logs ... we can add it back in if we start seeing issues
    //for (auto &a : m_sparseRanges) {
    //    LogDebug(VB_SEQUENCE, "%s      Start: %d    Len: %d\n", ind, a.first, a.second);
    //}
}

bool isWithinRange(const std::vector<std::pair<uint32_t, uint32_t>>& ranges, uint32_t start_channel, uint32_t channel_count) {
    for (auto& a : ranges) {
        if ((start_channel >= a.first && start_channel < (a.first + a.second) )
            && ((start_channel + channel_count - 1) < (a.first + a.second))) {
            return true;
        }
    }
    return false;
}

void V2FSEQFile::prepareRead(const std::vector<std::pair<uint32_t, uint32_t>>& ranges, uint32_t startFrame) {
    if (m_sparseRanges.empty()) {
        m_rangesToRead.clear();
        m_dataBlockSize = 0;
        for (auto rng : ranges) {
            //make sure we don't read beyond the end of the sequence data
            int toRead = rng.second;

            if (rng.first < m_seqChannelCount) {
                if ((rng.first + toRead) > m_seqChannelCount) {
                    toRead = m_seqChannelCount - rng.first;
                    rng.second = toRead;
                }
                m_dataBlockSize += toRead;
                m_rangesToRead.push_back(rng);
            }
        }
        if (m_dataBlockSize == 0) {
            m_rangesToRead.push_back(std::pair<uint32_t, uint32_t>(0, getMaxChannel()));
            m_dataBlockSize = getMaxChannel();
        }
    } else if (m_compressionType != CompressionType::none) {
        //with compression, there is no way to NOT read the entire frame of data, we'll just
        //use the sparse data range since we'll have everything anyway so the ranges
        //needed is relatively irrelevant
        m_dataBlockSize = m_seqChannelCount;
        m_rangesToRead = m_sparseRanges;
    } else {
        //no compression with sparse ranges
        //FIXME - an intersection between the two would be useful, but hard
        //for now, just assume that if it's sparse, it has all the data that is needed
        //and read everything
        m_dataBlockSize = m_seqChannelCount;
        m_rangesToRead = m_sparseRanges;
    }

    for (auto const& [st, cnt] : ranges) {
        if (!isWithinRange(m_rangesToRead, st, cnt)) {
            if (m_sparseRanges.empty()) {
                LogErr(VB_SEQUENCE, "Requested range outside Read Ranges. Requested %d channels starting at %d. FSEQ expects %d channels.\n", cnt, st, m_seqChannelCount);
            } else {
                // A sparse file only carries the channels it was written for;
                // a caller asking for the whole show (getFrame without a
                // prepareRead) is the normal case, and the read above already
                // returns every channel the file has.
                LogDebug(VB_SEQUENCE, "Requested range outside sparse ranges. Requested %d channels starting at %d. FSEQ holds %d channels.\n", cnt, st, m_seqChannelCount);
            }
        }
    }
    m_handler->prepareRead(startFrame);
}
FrameData* V2FSEQFile::getFrame(uint32_t frame) {
    if (m_rangesToRead.empty()) {
        std::vector<std::pair<uint32_t, uint32_t>> range;
        range.push_back(std::pair<uint32_t, uint32_t>(0, getMaxChannel()));
        prepareRead(range, frame);
    }
    if (frame >= m_seqNumFrames) {
        return nullptr;
    }
    if (m_handler != nullptr) {
        FrameData* fd = nullptr;
        try {
            fd = m_handler->getFrame(frame);
        } catch (...) {
            LogErr(VB_SEQUENCE, "Error getting frame from handler %s.\n", m_handler->GetType().c_str());
        }
        return fd;
    }
    return nullptr;
}
void V2FSEQFile::addFrame(uint32_t frame,
                          const uint8_t* data) {
    if (m_handler != nullptr && !m_writeFailed) {
        try {
            m_handler->addFrame(frame, data);
        } catch (const std::exception& e) {
            LogErr(VB_SEQUENCE, "Error adding frame %d to %s: %s\n", (int)frame, m_filename.c_str(), e.what());
            m_writeFailed = true;
        } catch (...) {
            LogErr(VB_SEQUENCE, "Error adding frame %d to %s\n", (int)frame, m_filename.c_str());
            m_writeFailed = true;
        }
    }
}

void V2FSEQFile::finalize() {
    // After a failure the handler is left for its destructor to clean up: the
    // file can't be completed, and its state may be part way through a frame.
    if (m_handler != nullptr && !m_writeFailed) {
        try {
            m_handler->finalize();
        } catch (const std::exception& e) {
            LogErr(VB_SEQUENCE, "Error finishing %s: %s\n", m_filename.c_str(), e.what());
            m_writeFailed = true;
        } catch (...) {
            LogErr(VB_SEQUENCE, "Error finishing %s\n", m_filename.c_str());
            m_writeFailed = true;
        }
    }
    FSEQFile::finalize();
}

bool V2FSEQFile::close() {
    // After a failure its writer thread can still be writing to the file.
    delete m_handler;
    m_handler = nullptr;
    return FSEQFile::close();
}

uint32_t V2FSEQFile::getMaxChannel() const {
    uint32_t ret = m_seqChannelCount;
    for (auto& a : m_sparseRanges) {
        uint32_t m = a.first + a.second;
        if (m > ret) {
            ret = m;
        }
    }
    return ret;
}
