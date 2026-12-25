/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <algorithm>
#include <chrono>
#include <limits>
#include <map>
#include <set>
#include <string.h>
#include <cctype>
#include <thread>
#include <unordered_set>
#include <cinttypes>
#include <cmath>
#include <spdlog/fmt/fmt.h>

#include <curl/curl.h>

#include <filesystem>
#include <fstream>

#include <minizip/zip.h>
#include <zstd.h>

#include "FPP.h"
#include "../render/UICallbacks.h"
#include "../models/CustomModel.h"
#include "../models/Model.h"
#include "../models/MatrixModel.h"
#include "../models/ModelGroup.h"
#include "../models/SubModel.h"
#include "../models/Pixels.h"
#include "../outputs/OutputManager.h"
#include "../outputs/Output.h"
#include "../outputs/E131Output.h"
#include "../outputs/DDPOutput.h"
#include "../outputs/ArtNetOutput.h"
#include "../outputs/KinetOutput.h"
#include "../outputs/TwinklyOutput.h"
#include "../outputs/ControllerEthernet.h"
#include "../outputs/ControllerSerial.h"
#include "UtilFunctions.h"
#include "../utils/string_utils.h"
#include "xLightsVersion.h"
#include "Parallel.h"
#include "ControllerCaps.h"
#include "utils/ExternalHooks.h"
#include "utils/FileUtils.h"
#include "TempFileManager.h"

#include <log.h>
#include "ControllerUploadData.h"
#include "../render/FSEQFile.h"
#include "discovery/Discovery.h"
#include "../utils/CurlManager.h"
#include "../utils/ip_utils.h"
#include "../outputs/SocketAbstraction.h"

#include "../models/GridlinesObject.h"
#include "../models/RulerObject.h"
#include "../models/ImageObject.h"
#include "../models/MeshObject.h"
#include "../models/TerrainObject.h"
#include "../XmlSerializer/XmlSerializer.h"

#include "Falcon.h"
#include "Minleon.h"
#include "SanDevices.h"
#include "J1Sys.h"

#include "../utils/TraceLog.h"
using namespace TraceLog;

static const std::string LEDPANELS("LED Panels");


static std::set<std::string> FPP_MEDIA_EXT = {
    "mp3", "ogg", "m4a", "m4p", "wav", "au", "wma", "flac", "aac",
    "MP3", "OGG", "M4A", "M4P", "WAV", "AU", "WMA", "FLAC", "AAC",
    "mp4", "MP4", "avi", "AVI", "mov", "MOV", "mkv", "MKV",
    "mpg", "MPG", "mpeg", "MPEG"
};
static std::set<std::string> FPP_VIDEO_EXT = {
    "mp4", "MP4", "avi", "AVI", "mov", "MOV", "mkv", "MKV",
    "mpg", "MPG", "mpeg", "MPEG"
};

#define FPP_CTRL_PORT 32320
static int PingWebPort(const uint8_t *buffer, int len);
static void FillFPPPingBuffer(uint8_t *buffer);

struct FPPDInfo {
    std::string hostname;
    std::string ip;
    std::string uuid;

    bool operator<(const FPPDInfo& other) const {
        // Custom comparison operator for uniqueness and sorting
        return std::tie(hostname, ip, uuid) <
               std::tie(other.hostname, other.ip, other.uuid);
    }
};
std::set<FPPDInfo> fppDiscInfo;


FPP::FPP(const std::string& ad) : BaseController(ad, ""), ipAddress(ad), majorVersion(0), minorVersion(0), patchVersion(0), fppType(FPP_TYPE::FPP), _ui(nullptr), outputFile(nullptr) {
        
    if (ip_utils::IsValidHostname(ipAddress)) {
        hostName = ipAddress;
        _ip = ip_utils::ResolveIP(ipAddress);
    }
    _connected = true; // well not really but i need to fake it
}


FPP::FPP(const std::string& ip_, const std::string& proxy_, const std::string& model_) :
    BaseController(ip_, proxy_), majorVersion(0), minorVersion(0), patchVersion(0),
    pixelControllerType(model_), fppType(FPP_TYPE::FPP), _ui(nullptr), outputFile(nullptr)
{
    ipAddress = ip_;
    if (ip_utils::IsValidHostname(ipAddress)) {
        hostName = ipAddress;
        _ip = ip_utils::ResolveIP(ipAddress);
    }
    _connected = true; // well not really but i need to fake it
}

FPP::FPP(const FPP &c)
    : BaseController(c), hostName(c.hostName), description(c.description), ipAddress(c.ipAddress), fullVersion(c.fullVersion), platform(c.platform),
    model(c.model), majorVersion(c.majorVersion), minorVersion(c.minorVersion), patchVersion(c.patchVersion),
    ranges(c.ranges), mode(c.mode), pixelControllerType(c.pixelControllerType), username(c.username), password(c.password),
    fppType(c.fppType), canZipUpload(c.canZipUpload), canUploadZstdFseq(c.canUploadZstdFseq), _ui(nullptr), capeInfo(c.capeInfo), outputFile(nullptr) {

}

FPP::~FPP() {
    if (pendingV7Uploads > 0) {
        // the callbacks belong to whoever set them and may already be gone
        _progress = ProgressCallback();
        while (pendingV7Uploads > 0 && CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
        }
    }
    if (outputFile && !outputFileIsOriginal) {
        delete outputFile;
        outputFile = nullptr;
    }
    if (!tempFileName.empty()) {
        std::error_code ec;
        std::filesystem::remove(tempFileName, ec);
        tempFileName.clear();
    }
}

struct FPPWriteData {
    FPPWriteData() : data(nullptr), dataSize(0), curPos(0), file(nullptr),
        postData(nullptr), postDataSize(0), instance(nullptr), totalWritten(0), lastDone(0), cancelled(false) {}

    std::ifstream realFile;
    char curlError[CURL_ERROR_SIZE] = { 0 };
    std::vector<uint8_t> memBuffPost;
    std::vector<uint8_t> memBuffPre;

    uint8_t *data;
    size_t dataSize;
    size_t curPos;

    std::ifstream *file;
    size_t fileLength = 0;

    uint8_t *postData;
    size_t postDataSize;

    FPP *instance;
    size_t totalWritten;
    size_t lastDone;
    bool cancelled;

    size_t readData(void *ptr, size_t buffer_size) {
        if (data != nullptr) {
            size_t remaining = dataSize - curPos;
            if (remaining) {
                size_t copy_this_much = remaining;
                if (copy_this_much > buffer_size) {
                    copy_this_much = buffer_size;
                }
                if (copy_this_much > 8*1024*1024) {
                    copy_this_much = 8*1024*1024;
                }
                memcpy(ptr, &data[curPos], copy_this_much);
                curPos += copy_this_much;
                return copy_this_much; /* we copied this many bytes */
            } else {
                //done reading from the memory data
                curPos = 0;
                if (file == nullptr) {
                    data = postData;
                    dataSize = postDataSize;
                } else {
                    data = nullptr;
                    dataSize = 0;
                }
            }
        }
        if (file != nullptr) {
            file->read(static_cast<char*>(ptr), buffer_size);
            size_t t = file->gcount();
            if (t == 0 && file->fail() && !file->eof()) {
                return 0;
            }
            totalWritten += t;

            if (instance && fileLength > 0) {
                size_t donePct = totalWritten;
                donePct *= 1000;
                donePct /= fileLength;
                if (donePct != lastDone) {
                    lastDone = donePct;
                    cancelled = instance->updateProgress(donePct, false);
                }
            }
            if (file->eof()) {
                curPos = 0;
                data = postData;
                dataSize = postDataSize;
                file = nullptr;
            }
            if (cancelled) {
                return CURL_READFUNC_ABORT;
            }
            return t;
        }
        return 0;
    }
};


static size_t read_callback(void *ptr, size_t size, size_t nmemb, void *userp) {
    size_t buffer_size = size*nmemb;
    struct FPPWriteData *dt = (struct FPPWriteData*)userp;
    return dt->readData(ptr, buffer_size);
}

static size_t writeFunction(void* ptr, size_t size, size_t nmemb, std::string* data) {

    if (data == nullptr) return 0;
    data->append((char*)ptr, size * nmemb);
    return size * nmemb;
}
CURL *FPP::setupCurl(const std::string &url, bool isGet, int timeout) {
    CURL* curl = curl_easy_init();
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeFunction);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &curlInputBuffer);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, defaultConnectTimeout);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeout);
    curl_easy_setopt(curl, CURLOPT_TCP_FASTOPEN, 1L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");

    // seems to be a bug in SOME versions of libcurl where GET requests over
    // HTTP2 are not handling the spaces (%20) correctly. Most escaped character
    // are OK, but not all.   Only seems to effect GET, POST/PATCH are fine.
    // We'll drop to HTTP1 for GET's with URL's that have % in them
    if (!isGet || url.find("%") == std::string::npos) {
        //printf("HTTP2: %s\n", url.c_str());
        //curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2_0);
        //curl_easy_setopt(curl, CURLOPT_PIPEWAIT, 1);
    } else {
        //printf("HTTP1: %s\n", url.c_str());
        //curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    }
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    //curl_easy_setopt(curl, CURLOPT_VERBOSE, 1L);
    return curl;
}

int FPP::WebPort() const {
    int port = ip_utils::GetWebPort(ipAddress);
    if (port == 80 && !_ip.empty() && _ip != ipAddress) {
        // addressed by name, but heard from at its address
        port = ip_utils::GetWebPort(_ip);
    }
    return port;
}

std::string FPP::BaseURL(std::string& ipAddForGet) const {
    std::string const host = ip_utils::WebHost(ipAddress, WebPort());
    if (!_fppProxy.empty()) {
        ipAddForGet = ip_utils::WebHost(_fppProxy);
        return "http://" + ipAddForGet + "/proxy/" + host;
    }
    ipAddForGet = host;
    return "http://" + host;
}

std::string FPP::MakeFullURL(const std::string& url, std::string& ipAddForGet) const {
    std::string const base = BaseURL(ipAddForGet);
    if (fppType == FPP_TYPE::ESPIXELSTICK) {
        return base + "/fpp?path=" + url;
    }
    return base + url;
}

// No answer at all, or FPP's web server saying fppd (which it proxies to) is down,
// as it is while fppd restarts. Worth asking again; any other answer is final.
static bool IsRetryableResponse(int rc) {
    return rc == 0 || rc == 502 || rc == 503 || rc == 504;
}

void FPP::PumpFor(int ms) {
    auto const end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < end) {
        if (!CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(CurlManager::PUMP_WAIT_MS));
        }
        CurlManager::INSTANCE.yield();
    }
}

void FPP::MarkUnreachable(const std::string& fullUrl, const std::string& error) {
    if (unreachable) {
        return;
    }
    unreachable = true;
    unreachableError = error.empty() ? std::string("no response") : error;
    spdlog::error("FPPConnect {} is not responding ({}: {}); skipping everything else for it", ipAddress, fullUrl, unreachableError);
    messages.push_back("ERROR - Not responding: " + unreachableError + " (" + fullUrl + "). Nothing more was sent to it; check that it is powered on and on the network, then upload again.");
}

// An FPP whose web UI is not on 80 says where it is in its pings, which discovery
// records.  Without a discovery since xLights started, nothing is recorded, so
// when this FPP does not answer, or something else does, ask it for a ping, once.
// True if its answer moved this FPP to another port.
bool FPP::ProbeWebPort() {
    if (webPortProbed || !_fppProxy.empty() || fppType != FPP_TYPE::FPP) {
        return false;
    }
    webPortProbed = true;
    std::string const target = _ip.empty() ? ipAddress : _ip;
    // MultiSync is IPv4 only, and an address with a port already says where to go
    if (target.empty() || target.find(':') != std::string::npos || !ip_utils::IsIPValid(target)) {
        return false;
    }
    // FPP answers a discover ping on the MultiSync port, so listen there (sharing
    // it with an fppd on this machine), and stop at the first answer from target.
    sockets::UDPSocket sock;
    if (!sock.Open(true) || !sock.Bind("", FPP_CTRL_PORT, true)) {
        spdlog::info("FPPConnect {}: cannot listen for its ping ({})", ipAddress, sock.LastError());
        return false;
    }
    sock.JoinMulticast("239.70.80.80");
    uint8_t ping[512] = { 'F', 'P', 'P', 'D', 0x04 };
    FillFPPPingBuffer(ping);
    if (!sock.SendTo(target, FPP_CTRL_PORT, ping, 207)) {
        return false;
    }
    int const before = WebPort();
    auto const end = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
    uint8_t buffer[1501];
    while (std::chrono::steady_clock::now() < end) {
        if (!sock.WaitForData(50)) {
            continue;
        }
        memset(buffer, 0, sizeof(buffer));
        int const len = sock.ReceiveFrom(buffer, sizeof(buffer) - 1);
        if (len < 19 || buffer[0] != 'F' || buffer[1] != 'P' || buffer[2] != 'P' || buffer[3] != 'D' || buffer[4] != 0x04) {
            continue;
        }
        std::string const ip = std::to_string(buffer[15]) + "." + std::to_string(buffer[16]) + "." + std::to_string(buffer[17]) + "." + std::to_string(buffer[18]);
        if (ip == "0.0.0.0") {
            continue;
        }
        ip_utils::SetWebPort(ip, PingWebPort(buffer, len));
        if (ip == target) {
            break;
        }
    }
    sock.Close();
    return WebPort() != before;
}

int FPP::SendRequest(const std::string& method, const std::string& url, const std::vector<uint8_t>* body,
                     const std::string& contentType, std::string& resp, bool retry) {
    std::string ipAddForGet;
    std::string fullUrl = MakeFullURL(url, ipAddForGet);
    if (unreachable) {
        resp = unreachableError;
        return 0;
    }
    static const std::vector<uint8_t> noBody;
    size_t attempt = 0;
    int rc = 0;
    while (true) {
        if (username != "") {
            CurlManager::INSTANCE.setHostUsernamePassword(ipAddForGet, username, password);
        }
        rc = 0;
        if (method == "GET") {
            resp = CurlManager::INSTANCE.doGet(fullUrl, rc);
        } else if (method == "POST") {
            resp = CurlManager::INSTANCE.doPost(fullUrl, contentType, body ? *body : noBody, rc);
        } else {
            resp = CurlManager::INSTANCE.doPut(fullUrl, contentType, body ? *body : noBody, rc);
        }
        if (rc == 0 && ProbeWebPort()) {
            fullUrl = MakeFullURL(url, ipAddForGet);
            spdlog::info("FPPConnect {} serves its web UI on port {}; sending {} again", ipAddress, WebPort(), method);
            continue;
        }
        if (!retry || !IsRetryableResponse(rc) || attempt >= retryDelaysMs.size()
            || (_progress.IsCancelled && _progress.IsCancelled())) {
            break;
        }
        int const delay = retryDelaysMs[attempt++];
        spdlog::warn("FPPConnect {} {} - {}; trying again in {}ms", method, fullUrl,
                     rc == 0 ? "no response (" + resp + ")" : "Response Code: " + std::to_string(rc), delay);
        PumpFor(delay);
    }
    if (rc == 0 && retry) {
        MarkUnreachable(method + " " + fullUrl, resp);
    }
    return rc;
}

bool FPP::GetURLAsString(const std::string& url, std::string& val, bool recordError) {
    
    auto logger = spdlog::get("curl");

    int response_code = SendRequest("GET", url, nullptr, "", val);
    lastResponseCode = response_code;
    std::string ipAddForGet;
    std::string fullUrl = MakeFullURL(url, ipAddForGet);

    logger->debug("RESPONSE START --------- RC: {} ----", response_code);
    logger->debug(val);
    logger->debug("RESPONSE END ---------");
    if (response_code == 401) {
        if (_authDelegate != nullptr) {
            if (password.empty() && _authDelegate->GetStoredPassword(ipAddress, username, password)) {
                if (!password.empty()) {
                    return GetURLAsString(url, val);
                }
            }
            bool savePassword = false;
            if (_authDelegate->PromptForPassword(ipAddress, username, password, savePassword)) {
                if (savePassword) {
                    _authDelegate->StorePassword(ipAddress, username, password);
                }
                return GetURLAsString(url, val);
            }
        }
        return false;
    }
    if (response_code != 200) {
        // no answer at all was reported once, by MarkUnreachable
        if (recordError && response_code != 0) {
            messages.push_back("ERROR - Error on GET \"" + fullUrl + "\"    Response Code: " + std::to_string(response_code));
        }
        spdlog::info("FPPConnect GET {}  - Return: RC: {}  - {}", fullUrl.c_str(), response_code, val.c_str());
    } else {
        spdlog::info("FPPConnect GET {}  - Return: RC: {}", fullUrl.c_str(), response_code);
    }
    return response_code == 200;
}
int FPP::PostToURL(const std::string& url, const std::vector<uint8_t>& val, const std::string& contentType) {
    return TransferToURL(url, val, contentType, true);
}
int FPP::PutToURL(const std::string& url, const std::vector<uint8_t>& val, const std::string& contentType) {
    return TransferToURL(url, val, contentType, false);
}
int FPP::TransferToURL(const std::string& url, const std::vector<uint8_t>& val, const std::string& contentType, bool isPost) {
    std::string resp;
    int const response_code = SendRequest(isPost ? "POST" : "PUT", url, &val, contentType, resp);
    if (response_code < 200 || response_code >= 300) {
        spdlog::info("FPPConnect {} {}  - Return: RC: {}  - {}", isPost ? "POST" : "PUT", url, response_code, resp);
    }
    return response_code;
}

bool FPP::GetURLAsJSON(const std::string& url, nlohmann::json& val, bool recordError) {
    std::string sval;
    
    if (GetURLAsString(url, sval, recordError)) {
        try {
            val = nlohmann::json::parse(sval, nullptr, false);
            if (!val.is_discarded()) {
                return true;
            }
            // a discarded value throws on operator[]; callers index the result even on failure
            val = nlohmann::json();
            if (recordError) {
                std::string preview = sval.length() > 500 ? sval.substr(0, 500) + "..." : sval;
                spdlog::warn("FPP::GetURLAsJSON - invalid JSON for {}, Response: {}", url, preview);
            }
        } catch (nlohmann::json::parse_error& e) {
            if (recordError) {
                std::string preview = sval.length() > 500 ? sval.substr(0, 500) + "..." : sval;
                spdlog::warn("FPP::GetURLAsJSON - JSON parse error for {}: {}, Response: {}", 
                    url.c_str(), e.what(), preview.c_str());
            }
            return false;
        } catch (std::exception& e) {
            if (recordError) {
                spdlog::error("FPP::GetURLAsJSON - Unexpected error for {}: {}", 
                    url.c_str(), e.what());
            }
            return false;
        }
    }
    return false;
}

std::map<int, int> FPP::GetExpansionPorts(ControllerCaps* caps) const
{
    std::map<int, int> res;

    int const ports = (int)strtol(caps->GetCustomPropertyByPath("fpp", "0").c_str(), nullptr, 10);

    for (int i = 1; i <= ports; i++)
    {
        auto s = caps->GetCustomPropertyByPath(fmt::format("fpp{}", i), "0,0");
        if (s != "0,0")
        {
            auto ss = Split(s, ',');
            if (ss.size() == 2)
            {
                res[(int)std::strtol(ss[0].c_str(), nullptr, 10)] = (int)std::strtol(ss[1].c_str(), nullptr, 10);
            }
        }
    }

    return res;
}

bool FPP::AuthenticateAndUpdateVersions() {
    if (!sysInfoLoaded) {
        nlohmann::json val;
        auto load = [this, &val]() {
            std::string conf;
            if (GetURLAsString("/config.php", conf)) {
                parseConfig(conf);
                if (GetURLAsJSON("/api/system/info", val)) {
                    sysInfoLoaded = true;
                    return true;
                }
            }
            return false;
        };
        size_t const messageCount = messages.size();
        bool loaded = load();
        // FPP's web UI may be off 80 because something else answers there
        if (!loaded && !unreachable && ProbeWebPort()) {
            spdlog::info("FPPConnect {} serves its web UI on port {}", ipAddress, WebPort());
            loaded = load();
            if (loaded) {
                messages.resize(messageCount);
            }
        }
        return loaded && fppType == FPP_TYPE::FPP && parseSysInfo(val);
    }
    return fppType == FPP_TYPE::FPP;
}

static std::string GetJSONStringValue(const nlohmann::json& val, const std::string &key, const std::string &def = "") {
    if (val.contains(key) && val[key].is_string()) {
        return val[key].get<std::string>();
    }
    return def;
}
static int GetJSONIntValue(const nlohmann::json& val, const std::string &key, int def = 0) {
    if (val.contains(key) && val[key].is_number_integer()) {
        return val[key].get<int>();
    }
    return def;
}
[[maybe_unused]] static int GetJSONIntValueFromString(const nlohmann::json& val, const std::string &key, int def = 0) {
    if (val.contains(key)) {
        
        if (val[key].is_number_integer()) {
            return val[key].get<int>();
        }
        if (val[key].is_string()) {
            std::string s = val[key].get<std::string>();
            if (!s.empty()) {
                return std::atoi(s.c_str());
            }
        }
    }
    return def;
}
[[maybe_unused]] static uint32_t GetJSONUInt32Value(const nlohmann::json& val, const std::string &key, uint32_t def = 0) {
    if (val.contains(key) && val[key].is_number_integer()) {
        return val[key].get<uint32_t>();
    }
    return def;
}
[[maybe_unused]] static uint64_t GetJSONUInt64Value(const nlohmann::json& val, const std::string &key, uint64_t def = 0) {
    if (val.contains(key) && val[key].is_number_integer()) {
        return val[key].get<uint64_t>();
    }
    return def;
}
static bool GetJSONBoolValue(const nlohmann::json& val, const std::string &key, bool def = false) {
    if (val.contains(key) && val[key].is_boolean()) {
        return val[key].get<bool>();
    }
    return def;
}
[[maybe_unused]] static double GetJSONDoubleValue(const nlohmann::json& val, const std::string &key, double def = 0.0) {
    if (val.contains(key) && val[key].is_number()) {
        return val[key].get<double>();
    }
    return def;
}
bool FPP::parseSysInfo(nlohmann::json& val) {
    platform = GetJSONStringValue(val, "Platform");
    model = GetJSONStringValue(val, "Variant");
    fullVersion = GetJSONStringValue(val, "Version");
    hostName = GetJSONStringValue(val, "HostName");
    description = GetJSONStringValue(val, "HostDescription");
    mode = GetJSONStringValue(val, "Mode");
    if (mode == "player" && GetJSONBoolValue(val, "multisync")) {
        mode += " w/multisync";
    }

    if (fullVersion != "") {
        majorVersion = (int)strtol(fullVersion.c_str(), nullptr, 10);
        auto const dot = fullVersion.find('.');
        if (dot == std::string::npos) {
            minorVersion = 0;
        } else {
            std::string const rest = fullVersion.substr(dot + 1);
            if (rest[0] == 'x') {
                std::string const after = rest.size() > 2 ? rest.substr(2) : std::string();
                minorVersion = (int)strtol(after.c_str(), nullptr, 10) + 1000;
                if (rest.size() > 1 && (rest[1] == '-' || rest[1] == '.')) {
                    patchVersion = (int)strtol(after.c_str(), nullptr, 10);
                }
            } else {
                char* end = nullptr;
                minorVersion = (int)strtol(rest.c_str(), &end, 10);
                if (*end == '-' || *end == '.') {
                    patchVersion = (int)strtol(end + 1, nullptr, 10);
                }
            }
        }
    }
    if (val.contains("channelRanges")) {
        std::string r = GetJSONStringValue(val, "channelRanges");
        if (r.size() > ranges.size()) {
            ranges = r;
        }
    }
    if (val.contains("minorVersion")) {
        minorVersion = GetJSONIntValue(val, "minorVersion");
    }
    if (val.contains("majorVersion")) {
        majorVersion = GetJSONIntValue(val, "majorVersion");
    }
    return true;
}

bool FPP::IsDDPInputEnabled() {
    nlohmann::json origRoot;
    if (GetURLAsJSON("/api/configfile/ci-universes.json", origRoot, false)) {
        if (origRoot.contains("channelInputs") && origRoot.at("channelInputs").is_array() && origRoot.at("channelInputs").size() > 0
            && GetJSONIntValue(origRoot.at("channelInputs").at(0), "enabled", 0) == 1) {
            return true;
        }
    }
    return false;
}

void FPP::probePixelControllerType() {
    std::string file = "co-pixelStrings";
    if (platform.find("Beagle") != std::string::npos) {
        file = "co-bbbStrings";
    }
    nlohmann::json val;
    if (GetURLAsJSON("/api/channel/output/" + file, val)) {
        parseControllerType(val);
    }
}
void FPP::parseProxies(nlohmann::json& val) {
    for (int x = 0; x < (int)val.size(); x++) {
        if (val[x].is_string()) {
            proxies.emplace(val[x].get<std::string>());
        } else if (val[x].is_object() && val[x].contains("host") && val[x]["host"].is_string()) { // FPP 8 change
            proxies.emplace(val[x]["host"].get<std::string>());
        }
    }
}
void FPP::parseControllerType(nlohmann::json& val) {
    if (!val.is_object() || !val.contains("channelOutputs") || !val["channelOutputs"].is_array()) {
        return;
    }
    for (int x = 0; x < (int)val["channelOutputs"].size(); x++) {
        if (GetJSONIntValue(val["channelOutputs"][x], "enabled")) {
            std::string outputType = GetJSONStringValue(val["channelOutputs"][x], "type");
            if (outputType == "RPIWS281X"||
                outputType == "BBB48String" ||
                outputType == "BBShiftString" ||
                outputType == "DPIPixels") {
                pixelControllerType = GetJSONStringValue(val["channelOutputs"][x], "subType");
            } else if (outputType == "LEDPanelMatrix") {
                pixelControllerType = LEDPANELS;
                int pw = GetJSONIntValue(val["channelOutputs"][x], "panelWidth");
                int ph = GetJSONIntValue(val["channelOutputs"][x], "panelHeight");
                int nw = 0; int nh = 0;
                bool tall = false;
                for (int p = 0; p < (int)val["channelOutputs"][x]["panels"].size(); ++p) {
                    int r = GetJSONIntValue(val["channelOutputs"][x]["panels"][p], "row");
                    int c = GetJSONIntValue(val["channelOutputs"][x]["panels"][p], "col");
                    nw = std::max(c, nw);
                    nh = std::max(r, nh);
                    std::string orientation = GetJSONStringValue(val["channelOutputs"][x]["panels"][p], "orientation");
                    if (orientation == "E" || orientation == "W") {
                        tall = true;
                    }
                }
                nw++; nh++;
                if (tall) {
                    std::swap(pw, ph);
                }
                panelSize = std::to_string(pw * nw);
                panelSize.append("x");
                panelSize.append(std::to_string(ph * nh));
            } else if (outputType == "VirtualMatrix") {
                pixelControllerType = "Virtual Matrix";
            }
        }
    }
}

static std::string trimfront(const std::string &s) {
    int x = 0;
    while (x < (int)s.length() && std::isspace(s[x])) {
        x++;
    }
    return s.substr(x);
}

void FPP::parseConfig(const std::string& v) {
    std::stringstream ss(v);
    std::string to;

    std::map<std::string, std::string> settings;
    while(std::getline(ss, to, '\n')) {
        to = trimfront(to);
        if (to.substr(0, 8) == "settings" && to.size() >= 10) {
            to = to.substr(10);
            int i = to.find("'");
            std::string key = to.substr(0, i);
            to = to.substr(to.find("\"") + 1);
            to = to.substr(0, to.find(";") - 1);
            settings[key] = to;
        }
    }

    if (settings["Title"].find("Falcon Player") != std::string::npos) {
        fppType = FPP_TYPE::FPP;
    }
}

bool FPP::IsVersionAtLeast(uint32_t maj, uint32_t min, uint32_t patch) const{
    if (majorVersion < maj) {
        return false;
    }
    if (majorVersion > maj) {
        return true;
    }
    if (minorVersion < min) {
        return false;
    }
    if (minorVersion > min) {
        return true;
    }
    return patchVersion >= patch;
}

static std::string URLEncode(const std::string &value) {
    std::string ret;
    ret.reserve(value.size() * 3);
    for (unsigned char cChar : value) {
        if (std::isalnum(cChar) || cChar == '-' || cChar == '@' || cChar == '*' || cChar == '_') {
            ret.push_back(static_cast<char>(cChar));
        } else {
            switch (cChar) {
            case ' ':
                ret += "%20";
                break;
            case '\n':
                ret += "%0D%0A";
                break;
            case '.':
                ret.push_back('.');
                break;
            case '"':
                ret += "%22";
                break;
            default: {
                char buf[4];
                std::snprintf(buf, sizeof(buf), "%02x", cChar);
                ret.push_back('%');
                ret += buf;
                break;
            }
            }
        }
    }
    return ret;
}

static inline void addString(std::vector<uint8_t> &buffer, const char *str) {
    buffer.insert(buffer.end(), str, str + strlen(str));
}
static inline void addString(std::vector<uint8_t> &buffer, const std::string &str) {
    buffer.insert(buffer.end(), str.begin(), str.end());
}

int FPP::PostJSONToURL(const std::string& url, const nlohmann::json& val) {
    std::string const str = val.dump(3, ' ', false, nlohmann::json::error_handler_t::replace);
    std::vector<uint8_t> memBuffPost;
    addString(memBuffPost, str);
    return PostToURL(url, memBuffPost, "application/json");
}
int FPP::PostJSONToURLAsFormData(const std::string& url, const std::string& extra, const nlohmann::json& val) {
    std::vector<uint8_t> memBuffPost;
    addString(memBuffPost, extra);
    addString(memBuffPost, "&data={");
    std::string const str = val.dump(3, ' ', false, nlohmann::json::error_handler_t::replace);
    addString(memBuffPost, str);
    addString(memBuffPost, "}");
    return PostToURL(url, memBuffPost, "application/x-www-form-urlencoded; charset=UTF-8");
}

void FPP::DumpJSON(const nlohmann::json& json) const {
    

    std::string str;
    try {
        str = json.dump(3, ' ', false, nlohmann::json::error_handler_t::replace);
        spdlog::debug(str);
    } catch (const nlohmann::json::type_error& e) {
        spdlog::error("JSON type_error during dump: " + std::string(e.what()));
    } catch (const std::exception& e) {
        spdlog::error("Other exception during JSON dump: " + std::string(e.what()));
    } catch (...) {
        spdlog::error("Unknown exception during JSON dump");
    }
}

int FPP::PostToURL(const std::string& url, const std::string& val, const std::string& contentType) {
    std::vector<uint8_t> memBuffPost;
    addString(memBuffPost, val);
    return PostToURL(url, memBuffPost, contentType);
}
// A file that isn't there (an older FPP, nothing uploaded yet) counts as different.
FPP::ContentCheck FPP::CheckURLContent(const std::string& url, const std::string& content) {
    std::string current;
    if (GetURLAsString(url, current, false)) {
        return current == content ? ContentCheck::Same : ContentCheck::Different;
    }
    return IsRetryableResponse(lastResponseCode) ? ContentCheck::Unknown : ContentCheck::Different;
}
bool FPP::URLContentMatches(const std::string& url, const std::string& content) {
    return CheckURLContent(url, content) == ContentCheck::Same;
}
// Returns true if the content was sent. Not when the current file couldn't be read:
// sending it then would ask for an fppd restart that may not be needed.
bool FPP::PostToURLIfChanged(const std::string& url, const std::string& content, const std::string& contentType) {
    switch (CheckURLContent(url, content)) {
    case ContentCheck::Same:
        return false;
    case ContentCheck::Unknown:
        if (!unreachable) {
            messages.push_back("ERROR - Could not read " + url + " (Response Code: " + std::to_string(lastResponseCode) + "), so it was not sent.");
        }
        return false;
    case ContentCheck::Different:
        break;
    }
    PostToURL(url, content, contentType);
    return true;
}
int FPP::PutToURL(const std::string& url, const std::string& val, const std::string& contentType) {
    std::vector<uint8_t> memBuffPost;
    addString(memBuffPost, val);
    return PutToURL(url, memBuffPost, contentType);
}

bool FPP::updateProgress(int val, bool doYield) {
    if (_progress.SetValue) {
        _progress.SetValue(val);
        if (doYield && _progress.DoYield) {
            _progress.DoYield();
        }
    }
    if (_progress.IsCancelled) {
        return _progress.IsCancelled();
    }
    return false;
}


// Byte 20 of an FSEQ V2 header holds the compression type in its low four bits.
static bool IsZstdFseqFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    uint8_t header[21] = {};
    if (!in.read(reinterpret_cast<char*>(header), sizeof(header))) {
        return false;
    }
    return header[0] == 'P' && header[1] == 'S' && header[2] == 'E' && header[3] == 'Q' && header[7] == 2
        && (header[20] & 0x0F) == FSEQFile::CompressionType::zstd;
}

// An ESPixelStick has no clock of its own and forgets the time at every restart. Its web page
// sets the time while it is open in a browser; without that, uploaded files get no date.
// It restarts by itself to convert or unzip a file it was sent, so every file needs the time again.
// Queued, not waited for, so that a controller that is off doesn't hold up the others; done is
// called with what to do about the file. No answer is asked again as retryDelaysMs says, and
// after that the controller is marked unreachable. Any other answer doesn't stop the upload.
void FPP::SendClockToESPixelStick(std::function<void(ClockResult)>&& done, size_t attempt) {
    int const delay = attempt == 0 ? 0 : retryDelaysMs[attempt - 1];
    auto const sendAt = std::chrono::system_clock::now() + std::chrono::milliseconds(delay);
    // not through MakeFullURL: this is the controller's own route, not one of its FPP routes
    std::string ipAddForGet;
    std::string const fullUrl = BaseURL(ipAddForGet) + "/settime?newtime=" + std::to_string((long long)std::chrono::system_clock::to_time_t(sendAt));
    CURL* curl = CurlManager::INSTANCE.createCurl(fullUrl);
    CurlManager::INSTANCE.addCURL(fullUrl, curl, [this, fullUrl, attempt, done = std::move(done)](CURL* c) mutable {
        long rc = 0;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &rc);
        if (_progress.IsCancelled && _progress.IsCancelled()) {
            done(ClockResult::Cancelled);
            return;
        }
        if (unreachable) {
            done(ClockResult::Unreachable);
            return;
        }
        // an FPP proxy answers 502-504 for a controller that doesn't answer it
        if (IsRetryableResponse((int)rc) && attempt < retryDelaysMs.size()) {
            SendClockToESPixelStick(std::move(done), attempt + 1);
            return;
        }
        if (rc == 0 || (!_fppProxy.empty() && IsRetryableResponse((int)rc))) {
            CurlManager::CurlPrivateData* cpd = nullptr;
            curl_easy_getinfo(c, CURLINFO_PRIVATE, &cpd);
            MarkUnreachable("GET " + fullUrl, rc != 0 ? "Response Code: " + std::to_string(rc) : cpd ? std::string(cpd->errorResp) : std::string());
            done(ClockResult::Unreachable);
            return;
        }
        if (rc != 200) {
            spdlog::warn("FPPConnect {} did not take the time ({} - Response Code: {}); the uploaded file will have no date", ipAddress, fullUrl, rc);
        }
        done(ClockResult::Upload);
    }, true, delay);
}

bool FPP::uploadFile(const std::string &utfFilename, const std::string &file, bool forceStore, bool deleteFile, int transportRetry) {
    std::string filename = utfFilename;

    updateProgress(0, true);
    int lastDone = 0;

    std::string ct = "Content-Type: application/octet-stream";
    std::string fullFileName = file;
    auto const removeFile = [deleteFile, fullFileName] {
        if (deleteFile) {
            std::error_code ec;
            std::filesystem::remove(fullFileName, ec);
        }
    };

    curlInputBuffer.clear();

    if (unreachable) {
        removeFile();
        faileduploads.push_back(filename);
        updateProgress(1000, false);
        return false;
    }

    std::string fullUrl;
    bool usingMove = true;
    std::string rawFileForRetry;
    if (fppType == FPP_TYPE::ESPIXELSTICK) {
        // A controller that converts compressed FSEQ files is sent a zstd file as it is: zipping it
        // again gains nothing and costs the controller an unzip and a second restart.
        bool zipped = false;
        if (this->canZipUpload && !(this->canUploadZstdFseq && IsZstdFseqFile(fullFileName))) {
            // Stash the uncompressed source aside so that, if this attempt fails, the completion
            // callback below can rebuild the zip as STORE (no compression) from the same bytes.
            std::string rawPath = fullFileName + ".raw";
            std::error_code renameEc;
            std::filesystem::rename(fullFileName, rawPath, renameEc);
            if (!renameEc) {
                std::string zipPath = fullFileName + ".zip";
                std::string entryName = std::filesystem::path(fullFileName).filename().string();
                int method = forceStore ? 0 : Z_DEFLATED;
                zipFile zf = zipOpen(zipPath.c_str(), APPEND_STATUS_CREATE);
                if (zf) {
                    bool ok = false;
                    zip_fileinfo zi = {};
                    // zip64=0 forced explicitly: the ESPixelStick's on-device unzip (a vendored, pre-Zip64-era
                    // unzip.c) reads sizes as plain 32-bit fields and doesn't understand the Zip64 extra field,
                    // so it must never be offered a Zip64 entry even if the linked minizip's own default changes.
                    if (zipOpenNewFileInZip4_64(zf, entryName.c_str(), &zi,
                                                nullptr, 0, nullptr, 0, nullptr,
                                                method, Z_DEFAULT_COMPRESSION,
                                                0, -MAX_WBITS, DEF_MEM_LEVEL, Z_DEFAULT_STRATEGY,
                                                nullptr, 0, 0, 0, 0) == ZIP_OK) {
                        ok = true;
                        std::ifstream ifs(rawPath, std::ios::binary);
                        char buf[32768];
                        while (ok && ifs) {
                            ifs.read(buf, sizeof(buf));
                            if (ifs.gcount() > 0 && zipWriteInFileInZip(zf, buf, static_cast<unsigned>(ifs.gcount())) != ZIP_OK) {
                                ok = false;
                            }
                        }
                        if (!ifs.eof() || ifs.bad()) {
                            ok = false;
                        }
                        if (zipCloseFileInZip(zf) != ZIP_OK) {
                            ok = false;
                        }
                    }
                    if (zipClose(zf, nullptr) != ZIP_OK) {
                        ok = false;
                    }
                    if (ok) {
                        std::error_code ec;
                        std::filesystem::rename(zipPath, fullFileName, ec);
                        zipped = !ec;
                    }
                }
                if (zipped) {
                    rawFileForRetry = rawPath;
                } else {
                    // no zip, so send the file itself
                    spdlog::warn("Could not zip {} for the ESPixelStick upload; sending it unzipped.", utfFilename);
                    std::error_code ec;
                    std::filesystem::remove(zipPath, ec);
                    std::filesystem::rename(rawPath, fullFileName, ec);
                }
            }
        }
        if (zipped) {
            std::filesystem::path toPath(filename);
            toPath.replace_extension(".xlz");
            fullUrl = "/fpp?path=uploadFile&filename=" + URLEncode(toPath.string());
        }
        else {
			fullUrl = "/fpp?path=uploadFile&filename=" + URLEncode(filename);
        }
        usingMove = false;
    } else {
        fullUrl = "/api/file/uploads/" + URLEncode(filename);
    }
    if (!std::ifstream(fullFileName, std::ios::binary)) {
        spdlog::warn("Could not read {} to upload it to {}.", fullFileName, ipAddress);
        messages.push_back("ERROR Uploading file: " + utfFilename + "     Could not read the file.");
        removeFile();
        faileduploads.push_back(filename);
        updateProgress(1000, false);
        return false;
    }
    std::string ipAddForGet;
    fullUrl = BaseURL(ipAddForGet) + fullUrl;
    //if we cannot upload it in 5 minutes, we have serious issues
    CURL *curl = setupCurl(fullUrl, false, uploadTimeoutMs);
    // Fast open gains nothing on a file upload, and on macOS the retry's fast-open
    // connect fails its first send with "Socket is not connected".
    curl_easy_setopt(curl, CURLOPT_TCP_FASTOPEN, 0L);
    if (username != "") {
        curl_easy_setopt(curl, CURLOPT_USERNAME, username.c_str());
        curl_easy_setopt(curl, CURLOPT_PASSWORD, password.c_str());
        curl_easy_setopt(curl, CURLOPT_HTTPAUTH, CURLAUTH_BASIC | CURLAUTH_DIGEST | CURLAUTH_NEGOTIATE);
    }
    struct curl_slist *chunk = nullptr;
    std::string ctMime = "Content-Type: application/octet-stream";
    chunk = curl_slist_append(chunk, ctMime.c_str());
    chunk = curl_slist_append(chunk, "X-Requested-With: FPPConnect");
    chunk = curl_slist_append(chunk, "User-Agent: Mozilla/5.0 (Macintosh; Intel Mac OS X 10_14_1) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/70.0.3538.77 Safari/537.36");
    // Suppress libcurl's automatic "Expect: 100-continue" (added for POST bodies over ~1KB) -
    // minimal embedded HTTP servers like ESPixelStick's ESPAsyncWebServer don't implement the
    // 100-continue handshake, which otherwise leaves curl stuck on that interim status.
    chunk = curl_slist_append(chunk, "Expect:");
    curl_easy_setopt(curl, CURLOPT_POST, 1L);

    FPPWriteData *data = new FPPWriteData();
    // the transfer runs after this returns, so the buffer must live with data
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, data->curlError);
    data->realFile.open(fullFileName, std::ios::binary);
    data->realFile.seekg(0, std::ios::end);
    data->fileLength = static_cast<size_t>(data->realFile.tellg());
    data->realFile.seekg(0);
    std::string cl = "Content-Length: " + std::to_string(data->fileLength);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(data->fileLength));
    chunk = curl_slist_append(chunk, cl.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, chunk);

    data->data = data->memBuffPre.data();
    data->dataSize = data->memBuffPre.size();
    data->instance = this;
    data->file = &data->realFile;
    data->postData = data->memBuffPost.data();
    data->postDataSize = data->memBuffPost.size();
    curl_easy_setopt(curl, CURLOPT_READFUNCTION, read_callback);
    curl_easy_setopt(curl, CURLOPT_READDATA, data);

    data->lastDone = lastDone;

    auto uploaded = [this, chunk, deleteFile, removeFile, fullFileName, usingMove, filename, utfFilename, data, forceStore, rawFileForRetry, transportRetry, fullUrl] (CURL *curl) {
        long response_code = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &response_code);
        double totalSeconds = 0;
        curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME, &totalSeconds);

        bool const cancelled = data->cancelled || (_progress.IsCancelled && _progress.IsCancelled());
        // The transfer ran into its time limit with data already on its way: a slow link or a
        // slow card, not a refused connection. Sending it all again would only take as long.
        bool const timedOut = data->totalWritten > 0 && totalSeconds * 1000.0 >= uploadTimeoutMs - 500;
        // No answer at all: the connection was refused or dropped, as a busy ESPixelStick does.
        bool const noAnswer = response_code == 0 && fppType == FPP_TYPE::ESPIXELSTICK && !cancelled && !timedOut;

        bool retrying = false;
        if (response_code == 200) {
            if (usingMove) {
                if (!callMoveFile(filename)) {
                    spdlog::warn("Error trying to rename file.");
                } else {
                    spdlog::debug("Renaming done.");
                }
            }
            spdlog::debug(utfFilename + " upload complete to " + this->hostName + " (" + this->ipAddress + "). Bytes sent:" + std::to_string(data->totalWritten) + ".");
        } else if (noAnswer && transportRetry < (int)retryDelaysMs.size()) {
            // The same file is sent again after a pause, built the same way; what the first
            // attempt left on the card is written over.
            spdlog::warn("ESPixelStick upload of {} to {} got no answer ({}); trying again in {}ms.", utfFilename, ipAddress,
                         data->curlError, retryDelaysMs[transportRetry]);
            // Windows can't rename over a file that is open
            data->realFile.close();
            std::error_code ec;
            if (!rawFileForRetry.empty()) {
                // back to the unzipped file, which uploadFile zips again
                std::filesystem::rename(rawFileForRetry, fullFileName, ec);
            }
            if (!ec) {
                retrying = true;
                uploadFile(utfFilename, fullFileName, forceStore, deleteFile, transportRetry + 1);
            }
        } else if (!noAnswer && !cancelled && !forceStore && !rawFileForRetry.empty()) {
            // The deflated zip may have been produced by a minizip build whose output this
            // device's minimal on-device unzip can't parse; retry once with an uncompressed
            // (STORE) zip from the same source bytes before giving up, since that sidesteps
            // the device's inflate path entirely.
            spdlog::warn("ESPixelStick upload of {} failed (response code {}); retrying with an uncompressed zip.", utfFilename, response_code);
            // Windows can't rename over a file that is open
            data->realFile.close();
            std::error_code ec;
            std::filesystem::rename(rawFileForRetry, fullFileName, ec);
            if (!ec) {
                retrying = true;
                uploadFile(utfFilename, fullFileName, true, deleteFile, transportRetry);
            }
        }
        if (!retrying && noAnswer) {
            // Still no answer after the retries: it has gone away. Said once, and nothing more
            // is sent to it, so the other files of the run are not each tried in turn.
            MarkUnreachable("POST " + fullUrl, data->curlError);
            faileduploads.push_back(filename);
        } else if (!retrying && response_code != 200) {
            std::string err = "ERROR Uploading file: " + utfFilename + "     Response Code: " + std::to_string(response_code);
            if (data->curlError[0] != 0) {
                err += " (" + std::string(data->curlError) + ")";
            }
            messages.push_back(err);
            faileduploads.push_back(filename);
            spdlog::warn("Did not get 200 response code:  {}", response_code);
        }

        delete data;
        curl_slist_free_all(chunk);
        if (!retrying) {
            removeFile();
            if (!rawFileForRetry.empty()) {
                std::error_code ec;
                std::filesystem::remove(rawFileForRetry, ec);
            }
            updateProgress(1000, false);
        }
    };
    if (fppType != FPP_TYPE::ESPIXELSTICK) {
        CurlManager::INSTANCE.addCURL(fullUrl, curl, uploaded, true);
        return false;
    }
    // A retry waits first, so a busy controller has a moment. The time goes out at once: its
    // answer says whether the controller is there at all.
    int const delayMs = transportRetry > 0 && !retryDelaysMs.empty()
        ? retryDelaysMs[std::min((size_t)transportRetry, retryDelaysMs.size()) - 1] : 0;
    SendClockToESPixelStick([this, fullUrl, curl, uploaded, removeFile, chunk, data, filename, rawFileForRetry, delayMs](ClockResult result) {
        if (result == ClockResult::Upload) {
            CurlManager::INSTANCE.addCURL(fullUrl, curl, uploaded, true, delayMs);
            return;
        }
        curl_easy_cleanup(curl);
        curl_slist_free_all(chunk);
        delete data;
        removeFile();
        if (!rawFileForRetry.empty()) {
            std::error_code ec;
            std::filesystem::remove(rawFileForRetry, ec);
        }
        if (result == ClockResult::Unreachable) {
            faileduploads.push_back(filename);
        }
        updateProgress(1000, false);
    });

    return false;
}

bool FPP::callMoveFile(const std::string &filename) {
    std::string val;
    return GetURLAsString("/api/file/move/" + URLEncode(filename), val);
}

class V7ProgressStruct {
public:
    std::ifstream in;
    FPP *instance;
    size_t length;

    size_t offset = 0;
    int lastPct = 0;
    int errorCount = 0;
    // chunks that got no answer at all and were sent again
    int transportRetries = 0;
    
    std::string fullUrl;
    std::string fileSizeHeader;
    std::string fileNameHeader;
    std::string filename;
};
int progress_callback(void *clientp,
                      curl_off_t dltotal,
                      curl_off_t dlnow,
                      curl_off_t ultotal,
                      curl_off_t ulnow) {
    V7ProgressStruct *p = (V7ProgressStruct*)clientp;
    if (p->instance && p->length > 0) {
        size_t start = p->offset;
        start += ulnow;
        start *= 1000;
        start /= p->length;
        if (p->lastPct != (int)start) {
            p->instance->updateProgress(p->lastPct, false);
            p->lastPct = start;
        }
    }
    return 0;
}


// FPP may answer a chunk with an error before it has read the whole body. The rest of
// the body is then still pending on the connection, and the next request sent on it would
// be stored as part of this chunk. Aborting the transfer on an error status makes libcurl
// close the connection instead of returning it to the pool.
static size_t v7HeaderCallback(char *buffer, size_t size, size_t nitems, void *) {
    size_t len = size * nitems;
    if (len > 5 && strncmp(buffer, "HTTP/", 5) == 0) {
        const char *sp = static_cast<const char *>(memchr(buffer, ' ', len));
        if (sp && strtol(sp + 1, nullptr, 10) >= 300) {
            return 0;
        }
    }
    return len;
}

void prepareCurlForMulti(V7ProgressStruct *ps, int delayMs = 0) {
    auto logger = spdlog::get("curl");

    constexpr uint64_t BLOCK_SIZE = 16*1024*1024;
    CurlManager::CurlPrivateData *cpd = nullptr;
    CURL *curl = CurlManager::INSTANCE.createCurl(ps->fullUrl, &cpd, true);

    //if we cannot upload a single chunk in 3 minutes, we have serious issues
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 1000*3*60);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, v7HeaderCallback);

    struct curl_slist *headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/offset+octet-stream");
    headers = curl_slist_append(headers, "X-Requested-With: FPPConnect");
    headers = curl_slist_append(headers, "Expect:");
    headers = curl_slist_append(headers, "Connection: keep-alive");

    std::string offsetHeader = "Upload-Offset: " + std::to_string(ps->offset);
    headers = curl_slist_append(headers, offsetHeader.c_str());
    headers = curl_slist_append(headers, ps->fileSizeHeader.c_str());
    headers = curl_slist_append(headers, ps->fileNameHeader.c_str());
    headers = curl_slist_append(headers, "User-Agent: Mozilla/5.0 (Macintosh; Intel Mac OS X 10_14_1) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/70.0.3538.77 Safari/537.36");

    uint64_t remaining = ps->length - ps->offset;
    if (remaining > BLOCK_SIZE) {
        remaining = BLOCK_SIZE;
    }
    cpd->req->resize(remaining);
    ps->in.read(reinterpret_cast<char*>(cpd->req->data()), remaining);
    uint64_t read = ps->in.gcount();
    if (read != remaining) {
        logger->info("ERROR Uploading file: " + ps->filename + "     Could not read source file.");
        ps->instance->messages.push_back("ERROR Uploading file: " + ps->filename + "     Could not read source file.");
        ps->instance->faileduploads.push_back(ps->filename);
    }
    std::string contentSizeHeader = "Content-Length: " + std::to_string(remaining);
    headers = curl_slist_append(headers, contentSizeHeader.c_str());
    
    curl_easy_setopt(curl, CURLOPT_UPLOAD, (long)1);
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PATCH");
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, progress_callback);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, ps);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, (long)0);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)remaining);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, cpd->req->data());
    
    logger->info("FPPConnect Adding CURL - URL: {}    Method: PATCH    Start: {}   Length: {}   Total: {}", ps->fullUrl, ps->offset, remaining, ps->length);
    
    CurlManager::INSTANCE.addCURL(ps->fullUrl, curl, [headers, remaining, ps] (CURL *c) {

        curl_slist_free_all(headers);
        long response_code = 0;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &response_code);
        spdlog::info("    FPPConnect CURL Callback - URL: {}    Response: {}", ps->fullUrl, response_code);
        bool cancelled = false;
        int retryDelay = 0;
        auto const& delays = ps->instance->retryDelaysMs;
        bool const userCancelled = ps->instance->updateProgress(ps->length > 0 ? (int)((ps->offset * 1000) / ps->length) : 0, false);
        if (response_code == 0 && !userCancelled && ps->transportRetries < (int)delays.size()) {
            // No answer (a network drop, the FPP busy). FPP stores a chunk under its
            // offset, so the same chunk is sent again once it has had a moment.
            retryDelay = delays[ps->transportRetries++];
            ps->in.clear();
            ps->in.seekg(ps->offset);
            CurlManager::CurlPrivateData* cpd = nullptr;
            curl_easy_getinfo(c, CURLINFO_PRIVATE, &cpd);
            spdlog::warn("FPPConnect upload of {} to {}: no response at offset {} ({}); trying again in {}ms", ps->filename, ps->instance->ipAddress,
                         ps->offset, cpd ? cpd->errorResp : "", retryDelay);
        } else if (response_code == 0) {
            if (!userCancelled) {
                CurlManager::CurlPrivateData* cpd = nullptr;
                curl_easy_getinfo(c, CURLINFO_PRIVATE, &cpd);
                ps->instance->MarkUnreachable("PATCH " + ps->fullUrl, cpd ? std::string(cpd->errorResp) : std::string());
            }
            ps->instance->faileduploads.push_back(ps->filename);
            cancelled = true;
        } else if (response_code != 200 && ps->errorCount < 3) {
            // strange error on upload, let's restart and try again (up to three attempts)
            ps->offset = 0;
            ps->in.clear();
            ps->in.seekg(0);
            ++ps->errorCount;
        } else if (response_code != 200) {
            ps->instance->messages.push_back("ERROR Uploading file: " + ps->filename + ". Response code: " + std::to_string(response_code));
            ps->instance->faileduploads.push_back(ps->filename);
            cancelled = true;
        } else {
            ps->offset += remaining;
            ps->transportRetries = 0;
        }
        uint64_t pct = ps->length > 0 ? (ps->offset * 1000) / ps->length : 1000;
        cancelled |= ps->instance->updateProgress(pct, false);
        if (cancelled || ps->offset >= ps->length) {
            spdlog::debug(ps->filename + " upload complete to " + ps->instance->hostName + " (" + ps->instance->ipAddress + "). Bytes sent:" + std::to_string(ps->length) + ".");
            --ps->instance->pendingV7Uploads;
            delete ps;
        } else {
            prepareCurlForMulti(ps, retryDelay);
        }
    }, true, delayMs);
}


bool FPP::uploadFileV7(const std::string &filename,
                       const std::string &file,
                       const std::string &dir) {
    bool cancelled = false;
    if (unreachable) {
        faileduploads.push_back(filename);
        return false;
    }

    V7ProgressStruct *ps = new V7ProgressStruct();
    ps->in.open(file, std::ios::binary);
    if (ps->in.is_open()) {
        ps->filename = filename;

        ps->in.seekg(0, std::ios::end);
        ps->length = static_cast<size_t>(ps->in.tellg());
        ps->in.seekg(0);
        ps->offset = 0;
        std::string ipAddForGet;
        ps->fullUrl = BaseURL(ipAddForGet) + "/api/file/" + dir;
        ps->fileSizeHeader = "Upload-Length: " + std::to_string(ps->length);
        ps->fileNameHeader = "Upload-Name: " + filename;
        ps->instance = this;
        if (_progress.SetValue) {
            cancelled |= updateProgress(0, true);
        }
        ++pendingV7Uploads;
        prepareCurlForMulti(ps);
    } else {
        spdlog::warn("ERROR Uploading file: {}    Could not open source file: {}", filename, file);
        messages.push_back("ERROR Uploading file: " + filename + "    Could not open source file: " + file);
        faileduploads.push_back(filename);
        delete ps;
    }
    return cancelled;
}

bool FPP::uploadOrCopyFile(const std::string &filename,
                           const std::string &file,
                           const std::string &dir) {
    if (fppType == FPP_TYPE::FPP) {
        return uploadFileV7(filename, file, dir);
    }
    return uploadFile(filename, file);
}

#ifndef DISCOVERYONLY
// types
// 0 - V1
// 1 - V2 zstd
// 2 - V2 sparse zstd
// 3 - V2 sparse uncompressed
// 4 - V2 uncompressed
// 5 - V2 zlib
// 6 - V2 sparse zlib


static void FindHostSpecificMedia(const std::string &hostName, std::string &mediaBaseName, std::string &mediaFile, std::filesystem::path &mfn) {
    std::filesystem::path origPath(mediaFile);
    std::filesystem::path dir = origPath.parent_path();
    std::string stem = origPath.stem().string();
    std::string ext = origPath.extension().string();

    // first, check filename-hostname with same extension
    std::filesystem::path mfn2 = dir / (stem + "-" + hostName + ext);
    if (FileExists(mfn2.string())) {
        mediaFile = mfn2.string();
        mediaBaseName = mfn2.filename().string();
        mfn = mfn2;
        return;
    }
    // next, check "filename-hostname" with all the extensions
    for (auto &a : FPP_MEDIA_EXT) {
        mfn2.replace_extension("." + a);
        if (FileExists(mfn2.string())) {
            mediaFile = mfn2.string();
            mediaBaseName = mfn2.filename().string();
            mfn = mfn2;
            return;
        }
    }
    // did not find, check for a directory with the hostname
    std::filesystem::path hostDir = dir / hostName;
    std::filesystem::path mfn3 = hostDir / origPath.filename();
    mfn2 = hostDir / (stem + "-" + hostName + ext);
    std::error_code ec;
    if (std::filesystem::is_directory(hostDir, ec)) {
        // file of same name, but in new directory
        if (FileExists(mfn3.string())) {
            mediaFile = mfn3.string();
            mediaBaseName = mfn3.filename().string();
            mfn = mfn3;
            return;
        }
        if (FileExists(mfn2.string())) {
            mediaFile = mfn2.string();
            mediaBaseName = mfn2.filename().string();
            mfn = mfn2;
            return;
        }
        for (auto &a : FPP_MEDIA_EXT) {
            mfn2.replace_extension("." + a);
            if (FileExists(mfn2.string())) {
                mediaFile = mfn2.string();
                mediaBaseName = mfn2.filename().string();
                mfn = mfn2;
                return;
            }
            mfn3.replace_extension("." + a);
            if (FileExists(mfn3.string())) {
                mediaFile = mfn3.string();
                mediaBaseName = mfn3.filename().string();
                mfn = mfn3;
                return;
            }
        }
    }
}
bool FPP::CheckUploadMedia(const std::string &media, std::string &mediaBaseName) {
    bool cancelled = false;
    std::filesystem::path mfn(media);
    std::string mediaFile = media;
    mediaBaseName = mfn.filename().string();

    if (majorVersion >= 6) {
        FindHostSpecificMedia(hostName, mediaBaseName, mediaFile, mfn);
    }
    lastUploadMediaState = MediaUploadState::Checking;
    lastUploadMediaName = mediaBaseName;
    lastUploadMediaSize = 0;

    std::string url = "/api/media/" + URLEncode(mediaBaseName) + "/meta";
    std::string ipAddForGet;
    std::string fullUrl = BaseURL(ipAddForGet) + url;
    if (username != "") {
        CurlManager::INSTANCE.setHostUsernamePassword(ipAddForGet, username, password);
    }
    // Own connection for the same reason as in PrefetchSequenceMeta.
    CurlManager::INSTANCE.addGet(fullUrl, [this, mfn, mediaBaseName, mediaFile](int rc, const std::string &resp) {
        bool doMediaUpload = true;
        std::error_code sizeEc;
        auto mfnSize = std::filesystem::file_size(mfn, sizeEc);
        if (!sizeEc) {
            lastUploadMediaSize = mfnSize;
        }
        if (rc == 200) {
            try {
                nlohmann::json currentMeta = nlohmann::json::parse(resp, nullptr, false);
                if (!sizeEc && currentMeta.contains("format") && currentMeta["format"].contains("size")) {
                    auto fppsize = GetJSONIntValueFromString(currentMeta["format"], "size");
                    if (static_cast<int64_t>(mfnSize) == fppsize) {
                        doMediaUpload = false;
                    }
                }
            } catch (...) {
            }
        }
        if (!doMediaUpload) {
            lastUploadMediaState = MediaUploadState::UpToDate;
            spdlog::info("FPPConnect media {} already on {} ({}) with the same size ({} bytes), not uploading.", mediaBaseName, hostName, ipAddress, mfnSize);
        } else {
            if (!FileExists(mfn.string())) {
                lastUploadMediaState = MediaUploadState::NotFound;
                spdlog::error("Uploading media: {}     Source file not found: {}", mediaBaseName, mediaFile);
                messages.push_back("ERROR Uploading media: " + mediaBaseName + "     Source file not found: " + mediaFile);
                faileduploads.push_back(mediaBaseName);
            } else {
                lastUploadMediaState = MediaUploadState::Uploading;
                std::string dir = "music";
                std::string mfnExt = mfn.extension().string();
                if (!mfnExt.empty() && mfnExt[0] == '.') mfnExt = mfnExt.substr(1);
                for (auto &a : FPP_VIDEO_EXT) {
                    if (mfnExt == a) {
                        dir = "videos";
                    }
                }
                spdlog::info("FPPConnect uploading media {} ({} bytes) to {} ({}) {} folder. Media check RC: {}  Source: {}",
                             mediaBaseName, lastUploadMediaSize, hostName, ipAddress, dir, rc, mediaFile);
                uploadOrCopyFile(mediaBaseName, mediaFile, dir);
            }
        }
    }, true);
        
    return cancelled;
}

// The sparse ranges a generated file will actually carry once V2FSEQFile::writeHeader
// is done with them. The is-the-remote-copy-current check compares these against the
// remote's header, so they must be computed exactly as the write path will.
static std::vector<std::pair<uint32_t, uint32_t>> SparseRangesToWrite(const FSEQFile *file,
                                                                      const V2FSEQFile *v2source,
                                                                      bool isEffectSeq,
                                                                      bool extendedRanges,
                                                                      const std::vector<std::pair<uint32_t, uint32_t>> &controllerRanges) {
    std::vector<std::pair<uint32_t, uint32_t>> wanted;
    if (isEffectSeq && v2source != nullptr && !v2source->m_sparseRanges.empty()) {
        // Effect sequence: only the controller channels the effect touches.
        for (auto &cr : controllerRanges) {
            uint32_t crEnd = cr.first + cr.second;
            for (auto &sr : v2source->m_sparseRanges) {
                uint32_t srEnd = sr.first + sr.second;
                uint32_t intStart = std::max(cr.first, sr.first);
                uint32_t intEnd = std::min(crEnd, srEnd);
                if (intStart < intEnd) {
                    wanted.push_back({intStart, intEnd - intStart});
                }
            }
        }
    } else {
        wanted = controllerRanges;
    }

    // Same channel span initializeFromFSEQ gives the output file, and the same clipping
    // writeHeader applies against it.
    uint64_t span = file->getChannelCount();
    if (v2source != nullptr) {
        for (auto &sr : v2source->m_sparseRanges) {
            span = std::max(span, (uint64_t)sr.first + sr.second);
        }
    }
    std::vector<std::pair<uint32_t, uint32_t>> result;
    for (auto a : wanted) {
        if (a.first < span) {
            if (a.first + a.second > span) {
                a.second = (uint32_t)(span - a.first);
            }
            result.push_back(a);
        }
    }
    if (!extendedRanges) {
        V2FSEQFile::fitSparseRangesToHeader(result);
    }
    return result;
}

void FPP::PrefetchSequenceMeta(const std::string &seq) {
    _prefetchedMetaName.clear();
    _prefetchedMeta.clear();
    _prefetchedMetaRC = -1;
    if (fppType != FPP_TYPE::FPP || unreachable) {
        return;
    }
    std::string baseName = std::filesystem::path(seq).filename().string();
    std::string ipAddForGet;
    std::string fullUrl = MakeFullURL("/api/sequence/" + URLEncode(baseName) + "/meta", ipAddForGet);
    if (username != "") {
        CurlManager::INSTANCE.setHostUsernamePassword(ipAddForGet, username, password);
    }
    _prefetchedMetaName = baseName;
    // Own connection: when the sequence isn't on the FPP yet, FPP's error answer has been
    // seen to leave data on a kept-alive connection that the next upload chunk then read
    // as its own response.
    CurlManager::INSTANCE.addGet(fullUrl, [this, fullUrl](int rc, const std::string &resp) {
        _prefetchedMetaRC = rc;
        _prefetchedMeta = resp;
        spdlog::info("FPPConnect GET {}  - Return: RC: {}", fullUrl, rc);
    }, true);
}

bool FPP::PrepareUploadSequence(FSEQFile *file,
                                const std::string &seq,
                                const std::string &media,
                                int FSEQ_Version, 
                                FSEQFile::CompressionType ctype, 
                                bool sparse) {
    if (outputFile && !outputFileIsOriginal) {
        delete outputFile;
    }
    outputFile = nullptr;
    if (tempFileName != "") {
        { std::error_code ec; std::filesystem::remove(tempFileName, ec); }
        tempFileName = "";
    }

    updateProgress(0, true);
    lastUploadFSEQVersion = FSEQ_Version;
    lastUploadCompressionType = ctype;
    lastUploadSparse = sparse;
    lastUploadChannelCount = 0;
    lastUploadMediaState = MediaUploadState::None;
    lastUploadMediaName.clear();
    lastUploadMediaSize = 0;
    lastUploadNoChannels = false;
    std::filesystem::path fn(seq);
    std::string baseName = fn.filename().string();
    std::string mediaBaseName = "";
    bool cancelled = false;
    if (unreachable) {
        faileduploads.push_back(baseName);
        return false;
    }
    if (media != "" && fppType == FPP_TYPE::FPP) {
        cancelled = CheckUploadMedia(media, mediaBaseName);
        if (cancelled) {
            return true;
        }
    }
    // An .eseq goes to the effects folder and is started with an FPP command; FPP can't
    // play it as a playlist sequence entry.
    if (fn.extension() != ".eseq") {
        sequences[baseName].sequence = baseName;
        sequences[baseName].media = mediaBaseName;
        sequences[baseName].duration = ((float)(file->getStepTime() * file->getNumFrames())) / 1000.0f;
    }

    std::string safeIP = ipAddress;
    std::replace(safeIP.begin(), safeIP.end(), '.', '_');
    std::replace(safeIP.begin(), safeIP.end(), ':', '_');
    tempFileName = (std::filesystem::temp_directory_path() / (safeIP + "_" + baseName)).string();
    TempFileManager::GetTempFileManager().AddTempFile(tempFileName);
    std::string fileName = tempFileName;

    bool doSeqUpload = true;
    uint32_t currentMaxChannel = 0;
    uint32_t currentChannelCount = 0;
    std::vector<std::pair<uint32_t, uint32_t>> currentRanges;
    std::vector<std::pair<uint32_t, uint32_t>> newRanges;
    if (fppType == FPP_TYPE::FPP) {
        nlohmann::json currentMeta;
        bool haveMeta = false;
        // A 401 goes through the synchronous path so the password prompt still runs.
        // a prefetch that got no answer is asked again, with retries
        if (_prefetchedMetaName == baseName && _prefetchedMetaRC >= 0 && _prefetchedMetaRC != 401 && !IsRetryableResponse(_prefetchedMetaRC)) {
            if (_prefetchedMetaRC == 200) {
                currentMeta = nlohmann::json::parse(_prefetchedMeta, nullptr, false);
                haveMeta = !currentMeta.is_discarded();
            }
        } else {
            haveMeta = GetURLAsJSON("/api/sequence/" + URLEncode(baseName) + "/meta", currentMeta, false);
        }
        _prefetchedMetaName.clear();
        _prefetchedMeta.clear();
        _prefetchedMetaRC = -1;
        if (unreachable) {
            // no point building a file that can't be sent
            faileduploads.push_back(baseName);
            return false;
        }
        if (haveMeta) {
            doSeqUpload = false;
            char buf[24];
            snprintf(buf, sizeof(buf), "%" PRIu64, file->getUniqueId());
            std::string version = GetJSONStringValue(currentMeta, "Version");
            if (FSEQ_Version == 1 && version[0] != '1') doSeqUpload = true;
            if (FSEQ_Version != 1 && version[0] == '1') doSeqUpload = true;
            FSEQFile::CompressionType currentCompression = FSEQFile::CompressionType::zstd;
            if (version[0] == '1') {
                currentCompression = FSEQFile::CompressionType::none;
            }
            if (currentMeta.contains("CompressionType")) {
                currentCompression = static_cast<::FSEQFile::CompressionType>(GetJSONIntValue(currentMeta, "CompressionType"));
            }
            if ((ctype == FSEQFile::CompressionType::zstd) && currentCompression != ::FSEQFile::CompressionType::zstd) {
                doSeqUpload = true;
            }
            if ((ctype == FSEQFile::CompressionType::none) && currentCompression != ::FSEQFile::CompressionType::none) {
                doSeqUpload = true;
            }
            if (GetJSONStringValue(currentMeta, "ID") != buf) {
                doSeqUpload = true;
            }
            if (GetJSONUInt64Value(currentMeta, "NumFrames") != file->getNumFrames()) {
                doSeqUpload = true;
            }
            if (GetJSONIntValue(currentMeta, "StepTime") != file->getStepTime()) {
                doSeqUpload = true;
            }
            currentMaxChannel = GetJSONIntValue(currentMeta, "MaxChannel", currentMaxChannel);
            currentChannelCount = GetJSONIntValue(currentMeta, "ChannelCount", currentChannelCount);
            if (currentMeta.contains("Ranges")) {
                for (int x = 0; x < (int)currentMeta["Ranges"].size(); x++) {
                    uint32_t s = GetJSONUInt32Value(currentMeta["Ranges"][x], "Start");
                    uint32_t l = GetJSONUInt32Value(currentMeta["Ranges"][x], "Length");
                    currentRanges.push_back(std::pair<uint32_t, uint32_t>(s, l));
                }
            }
        }
    }

    V2FSEQFile *v2source = dynamic_cast<V2FSEQFile*>(file);
    bool isEffectSeq = false;
    if (v2source != nullptr) {
        for (auto &vh : v2source->getVariableHeaders()) {
            if (vh.code[0] == 'e' && vh.code[1] == 'S') {
                isEffectSeq = true;
                break;
            }
        }
    }
    // FSEQ 2.3 carries more than 255 sparse ranges; older FPP only reads the first 255.
    // Effect sequences use it regardless: merging their ranges would overlay the
    // channels in the gaps, while older FPP playing just the first 255 does no harm.
    const bool extendedRanges = fppType == FPP_TYPE::FPP && (IsVersionAtLeast(10, 4) || isEffectSeq);
    // Older FPP also reports only those first 255, so compare against that.
    auto rangesOnRemote = [this](std::vector<std::pair<uint32_t, uint32_t>> r) {
        if (r.size() > 255 && !IsVersionAtLeast(10, 4)) {
            r.resize(255);
        }
        return r;
    };
    bool uploadOriginal = fppType == FPP_TYPE::FPP
        && ((FSEQ_Version == 1 && file->getVersionMajor() == 1)
            || fn.extension() == ".eseq"
            || (ctype == FSEQFile::CompressionType::zstd && !sparse && file->getVersionMajor() == 2
                && (extendedRanges || v2source == nullptr || v2source->m_sparseRanges.size() <= 255)));

    int channelCount = 0;
    if (sparse && uploadOriginal) {
        // sent as-is, so the remote ends up with the source file's own ranges
        std::vector<std::pair<uint32_t, uint32_t>> sourceRanges;
        if (v2source != nullptr) {
            sourceRanges = v2source->m_sparseRanges;
        }
        for (auto& a : sourceRanges) {
            channelCount += a.second;
        }
        if (channelCount == 0) {
            channelCount = file->getMaxChannel();
        }
        if (rangesOnRemote(sourceRanges) != currentRanges) doSeqUpload = true;
    } else if (!sparse) {
        //full file, non sparse
        if (currentMaxChannel != file->getMaxChannel()) doSeqUpload = true;
        if (currentChannelCount != file->getChannelCount()) doSeqUpload = true;
        if (!currentRanges.empty()) {
            V2FSEQFile *v2File = dynamic_cast<V2FSEQFile*>(file);
            if (v2File == nullptr) {
                doSeqUpload = true;
            } else if (v2File->m_sparseRanges != currentRanges) {
                doSeqUpload = true;
            }
        }
        channelCount = file->getMaxChannel();
        // at this point, if we are uploading a full file, we know if something has changed or not
        // and can bail quickly if not
    } else if (ranges != "") {
        std::vector<std::pair<uint32_t, uint32_t>> controllerRanges;
        auto const r1 = Split(ranges, ',');
        for (const auto& a : r1) {
            auto const r = Split(a, '-');
            int start = (int)strtol(r[0].c_str(), nullptr, 10);
            int len = 4; //at least 4
            if (r.size() == 2) {
                len = (int)strtol(r[1].c_str(), nullptr, 10) - start + 1;
            }
            controllerRanges.push_back(std::pair<uint32_t, uint32_t>(start, len));
        }
        newRanges = SparseRangesToWrite(file, v2source, isEffectSeq, extendedRanges, controllerRanges);
        if (newRanges.empty() && isEffectSeq) {
            // The effect touches none of this controller's channels, so it needs no file.
            lastUploadNoChannels = true;
            if (tempFileName != "") {
                { std::error_code ec; std::filesystem::remove(tempFileName, ec); }
                tempFileName = "";
            }
            return false;
        }
        for (auto &a : newRanges) {
            channelCount += a.second;
        }
        if (rangesOnRemote(newRanges) != currentRanges) doSeqUpload = true;
    } else if (!currentRanges.empty()) {
        doSeqUpload = true;
        channelCount = file->getMaxChannel();
    }
    lastUploadChannelCount = channelCount;
    if (!doSeqUpload) {
        //nothing will change... we can bail
        return false;
    }

    baseSeqName = baseName;
    if (uploadOriginal) {
        // V1, .eseq and full zstd v2 files are uploaded directly
        outputFile = file;
        outputFileIsOriginal = true;
        tempFileName = file->getFilename();
        return false;
    }

    int clevel = 2;
    int fastLevel = ZSTD_versionNumber() > 10305 ? -5 : 1;

    if (ctype == ::FSEQFile::CompressionType::zlib) {
        clevel = 1; // 9;
    } else {
        if (model.find(" Zero") != std::string::npos
            || model.find("Pi Model A") != std::string::npos
            || model.find("Pi Model B") != std::string::npos) {
            clevel = fastLevel;
        } else if (model.find("Beagle") != std::string::npos) {
            // lots of channels actually needed.  Possibly a P# panel or similar
            // where we'll need CPU to actually process the channels so
            // drop to lower compression, faster decommpression
            if (channelCount > 50000) {
                clevel = fastLevel;
            } else if (channelCount > 20000) {
                if (fastLevel < 0) {
                    clevel = -1;
                } else {
                    clevel = 1;
                }
            } else {
                clevel = 2;
            }
        }
    }
    outputFile = FSEQFile::createFSEQFile(fileName, FSEQ_Version, ctype, clevel);
    outputFileIsOriginal = false;
    if (outputFile == nullptr) {
        spdlog::error("FPP::PrepareUploadSequence - Unable to create temporary FSEQ file {}", fileName);
        messages.push_back("Unable to create the temporary sequence file " + fileName + ".");
        if (tempFileName != "") {
            { std::error_code ec; std::filesystem::remove(tempFileName, ec); }
            tempFileName = "";
        }
        return true;
    }
    outputFile->initializeFromFSEQ(*file);
    if (extendedRanges) {
        outputFile->enableMinorVersionFeatures(3);
    } else if (fppType == FPP_TYPE::FPP && IsVersionAtLeast(7, 0)) {
        outputFile->enableMinorVersionFeatures(2);
    }
    if (sparse && !newRanges.empty()) {
        ((V2FSEQFile*)outputFile)->m_sparseRanges = newRanges;
    }
    if (fppType != FPP_TYPE::FPP || FSEQ_Version == 1 || (ctype == FSEQFile::CompressionType::zstd && !sparse) || !IsVersionAtLeast(9, 3)) {
        // need to remove some variable headers that could trigger extra memory usage
        outputFile->removeVariableHeader('X', 'S');
        outputFile->removeVariableHeader('X', 'N');
        outputFile->removeVariableHeader('X', 'R');
    }
    outputFile->writeHeader();
    return false;
}

bool FPP::WillUploadSequence() const {
    return outputFile != nullptr;
}
bool FPP::NeedCustomSequence() const {
    return outputFile != nullptr && !outputFileIsOriginal;
}
bool FPP::AddFrameToUpload(uint32_t frame, uint8_t *data) {
    if (outputFile && !outputFileIsOriginal) {
        outputFile->addFrame(frame, data);
    }
    return false;
}

bool FPP::FinalizeUploadSequence() {
    bool cancelled = false;
    if (outputFile) {
        bool writeFailed = false;
        if (!outputFileIsOriginal) {
            outputFile->finalize();
            writeFailed = outputFile->writeFailed();
            delete outputFile;
        }
        outputFile = nullptr;
        if (writeFailed) {
            spdlog::error("FPP::FinalizeUploadSequence - Unable to write the temporary FSEQ file {} for {}", tempFileName, ipAddress);
            messages.push_back("ERROR Uploading file: " + baseSeqName + "    Could not write the sequence file " + tempFileName);
            faileduploads.push_back(baseSeqName);
            if (tempFileName != "") {
                std::error_code ec;
                std::filesystem::remove(tempFileName, ec);
            }
            tempFileName = "";
            outputFileIsOriginal = false;
            updateProgress(1000, false);
            return cancelled;
        }
        if (tempFileName != "" && (fppType == FPP_TYPE::FPP || fppType == FPP_TYPE::ESPIXELSTICK)) {
            std::string directory = "sequences";
            if (EndsWith(baseSeqName, ".eseq")) {
                directory = "effects";
            }
            if (fppType == FPP_TYPE::ESPIXELSTICK) {
                // sent after this returns and maybe zipped a second time, so uploadFile removes it
                cancelled = uploadFile(baseSeqName, tempFileName, false, !outputFileIsOriginal);
            } else {
                cancelled = uploadOrCopyFile(baseSeqName, tempFileName, directory);
            }
            if (!outputFileIsOriginal && fppType != FPP_TYPE::ESPIXELSTICK) {
                { std::error_code ec; std::filesystem::remove(tempFileName, ec); }
            }
            tempFileName = "";
            outputFileIsOriginal = false;
        }
    } else {
        updateProgress(1000, false);
    }
    return cancelled;
}

static bool PlaylistContainsEntry(nlohmann::json &pl, const std::string &media, const std::string &seq) {
    for (int x = 0; x < (int)pl.size(); x++) {
        nlohmann::json entry = pl[x];
        if (seq == GetJSONStringValue(entry, "sequenceName")) {
            if (media.empty()) {
                if (GetJSONStringValue(entry, "type") == "sequence") {
                    return true;
                }
            } else if (GetJSONStringValue(entry, "type") == "both") {
                if (media == GetJSONStringValue(entry, "mediaName")) {
                    return true;
                }
            }
        }
    }
    return false;
}

bool FPP::UploadPlaylist(const std::string &name) {
    nlohmann::json origJson;
    GetURLAsJSON("/api/playlist/" + URLEncode(name), origJson, false);

    if (!origJson.is_object()) {
        origJson = nlohmann::json::object();
    }

    for (const auto& info : sequences) {
        if (!PlaylistContainsEntry(origJson["mainPlaylist"], info.second.media, info.first)) {
            nlohmann::json entry;
            if (!info.second.media.empty()) {
                entry["type"] = std::string("both");
                entry["enabled"] = 1;
                entry["playOnce"] = 0;
                entry["sequenceName"] = info.first;
                entry["mediaName"] = info.second.media;
                entry["videoOut"] = std::string("--Default--");
                entry["duration"] = info.second.duration;
            } else {
                entry["type"] = std::string("sequence");
                entry["enabled"] = 1;
                entry["playOnce"] = 0;
                entry["sequenceName"] = info.first;
                entry["duration"] = info.second.duration;
            }
            origJson["mainPlaylist"].push_back(entry);
        }
    }
    origJson.erase(std::string("playlistInfo"));
    origJson["name"] = name;
    if (!origJson.contains("random")) {
        origJson["random"] = 0;
    }

    nlohmann::json playlistInfo;
    playlistInfo["total_items"] = origJson["mainPlaylist"].size();
    double total_duration = 0.0;
    for (const auto& entry : origJson["mainPlaylist"]) {
        if (entry.contains("duration")) {
            total_duration += GetJSONDoubleValue(entry, "duration");
        }
    }
    playlistInfo["total_duration"] = total_duration;
    origJson["playlistInfo"] = playlistInfo;

    PostJSONToURL("/api/playlist/" + URLEncode(name), origJson);
    return false;
}

std::vector<std::string> FPP::GetPlaylistItems(const std::string& name) {
    nlohmann::json origJson;
    GetURLAsJSON("/api/playlist/" + URLEncode(name), origJson, false);
    std::vector<std::string> items;
    if (!origJson.is_object()) {
        return items;
    }
    for (int x = 0; x < (int)origJson["mainPlaylist"].size(); x++) {
        nlohmann::json entry = origJson["mainPlaylist"][x];
        auto seq = GetJSONStringValue(entry, "sequenceName");
        items.push_back(seq);
    }
    return items;
}

// fppd only reads the model, submodel and display-map files at startup, so a
// change to any of them needs a full restart.  Uploading them unchanged must
// not ask for one: FPP Connect re-sends them on every sequence upload, and a
// restart mid-show resumes the playlist part-way through.
bool FPP::UploadModels(const nlohmann::json &models) {
    if (modelMapIncomplete) {
        // the models defined on the FPP itself couldn't be read, so they aren't in
        // models and sending it would delete them
        if (!unreachable) {
            messages.push_back("ERROR - Could not read the models already on the FPP, so the models were not sent.");
        }
        return false;
    }
    // fppd writes the posted body to model-overlays.json byte for byte
    std::string const str = models.dump(3, ' ', false, nlohmann::json::error_handler_t::replace);
    switch (CheckURLContent("/api/configfile/model-overlays.json", str)) {
    case ContentCheck::Same:
        break;
    case ContentCheck::Unknown:
        if (!unreachable) {
            messages.push_back("ERROR - Could not read model-overlays.json (Response Code: " + std::to_string(lastResponseCode) + "), so the models were not sent.");
        }
        break;
    case ContentCheck::Different:
        PostToURL("/api/models", str, "application/json");
        SetRestartFlag(true, "model-overlays.json changed");
        break;
    }
    return false;
}

bool FPP::UploadDisplayMap(std::map<std::string, std::string> &virtualDisplayData) {
    bool changed = false;
    if (!IsVersionAtLeast(10, 0)) {
        changed |= PostToURLIfChanged("/api/configfile/virtualdisplaymap", virtualDisplayData["/api/configfile/virtualdisplaymap"]);
    } else {
        for (auto &ent : virtualDisplayData) {
            if (ent.first == "/api/configfile/virtualdisplaymap"
                || ent.first == "/api/configfile/virtdisplay.json") {
                changed |= PostToURLIfChanged(ent.first, ent.second);
            } else {
                // file asset that needs uploading; only the browser reads
                // these, so they never need a restart
                std::string fn = ent.second;
                std::string target = ent.first;
                uploadFileV7(target, fn, "virtualdisplay_assets");
            }
        }
    }
    if (changed) {
        SetRestartFlag(true, "virtual display map changed");
    }
    return false;
}

bool FPP::UploadUDPOut(const nlohmann::json &udp) {
    nlohmann::json orig;
    nlohmann::json newudp = udp;

    // Per-output pacing only exists in FPP 10+.
    bool const supportsPacing = IsVersionAtLeast(10, 0, 0);
    std::map<std::string, int> pacingByAddress;

    if (GetURLAsJSON("/api/channel/output/universeOutputs", orig) && orig.contains("channelOutputs")) {
        // xLights only owns the universe list itself. Everything else on the
        // universes channel output belongs to FPP (the source interface, the
        // sending/threading mode, the packet-pacing/bandwidth cap used to throttle
        // slower controllers, plus anything a newer FPP adds), so carry those keys
        // forward rather than dropping them when the outputs file is regenerated.
        static const std::unordered_set<std::string> xlOwnedKeys = {
            "type", "enabled", "timeout", "startChannel", "channelCount", "universes"
        };
        // Per-universe pacing overrides are keyed by destination controller IP so they
        // survive universe/start-channel renumbering; where a controller has several
        // entries we keep the most conservative cap (FPP itself collapses to the
        // lowest rate per IP).
        for (int x = 0; x < (int)orig["channelOutputs"].size(); x++) {
            const auto& co = orig["channelOutputs"][x];
            if (GetJSONStringValue(co, "type") != "universes") {
                continue;
            }
            for (const auto& [key, value] : co.items()) {
                if (xlOwnedKeys.find(key) == xlOwnedKeys.end()) {
                    newudp["channelOutputs"][0][key] = value;
                }
            }
            if (supportsPacing && co.contains("universes")) {
                for (const auto& u : co["universes"]) {
                    if (!u.contains("pacingRate")) {
                        continue;
                    }
                    std::string addr = GetJSONStringValue(u, "address");
                    if (addr.empty()) {
                        continue; // pacing only applies to unicast destinations
                    }
                    int rate = GetJSONIntValue(u, "pacingRate", -1);
                    if (rate < 0) {
                        continue;
                    }
                    auto it = pacingByAddress.find(addr);
                    if (it == pacingByAddress.end()) {
                        pacingByAddress[addr] = rate;
                    } else if (rate > 0 && (it->second <= 0 || rate < it->second)) {
                        it->second = rate; // a real cap beats "unlimited" (0); lower Mbps wins
                    }
                }
            }
        }
    }
    // The authoritative hint is internal to xLights and must be stripped whether or
    // not the existing config could be read.
    if (newudp.contains("channelOutputs")) {
        for (auto& co : newudp["channelOutputs"]) {
            if (!co.contains("universes")) {
                continue;
            }
            for (auto& u : co["universes"]) {
                // Entries flagged authoritative (controller under full xLights
                // control) keep the xLights-set cap; others preserve whatever the
                // FPP already had.
                bool const authoritative = u.contains("_xlPacingAuthoritative");
                u.erase("_xlPacingAuthoritative");
                if (authoritative || !supportsPacing) {
                    continue;
                }
                std::string addr = GetJSONStringValue(u, "address");
                auto it = pacingByAddress.find(addr);
                if (!addr.empty() && it != pacingByAddress.end()) {
                    u["pacingRate"] = it->second;
                }
            }
        }
    }
    PostJSONToURL("/api/channel/output/universeOutputs", newudp);
    return false;
}

static bool IsInModelUpload(const Model* model, int32_t startChan, int32_t endChannel) {
    if (model->GetDisplayAs() == DisplayAsType::ModelGroup || !model->IsActive()) {
        return false;
    }
    int ch = model->GetNumberFromChannelString(model->ModelStartChannel);
    return ch >= startChan && ch <= endChannel;
}

static std::string FPPOverlayModelName(const std::string& n) {
    std::string name(n);
    Replace(name, " ", "_");
    return name;
}

static nlohmann::json CreateOverlayModelJSON(Model* model, bool useCompressedData) {
    int ch = model->GetNumberFromChannelString(model->ModelStartChannel);

    int numStr = model->GetNumStrings();
    if (numStr == 0) {
        numStr = 1;
    }
    int straPerStr =  model->GetNumStrands() / numStr;
    if (straPerStr < 1) straPerStr = 1;

    nlohmann::json jm;
    jm["Name"] = FPPOverlayModelName(model->name);
    jm["ChannelCount"] = model->GetActChanCount();
    jm["StartChannel"] = ch;
    jm["ChannelCountPerNode"] = model->GetChanCountPerNode();
    jm["xLights"] = true;

    MatrixModel *mm = dynamic_cast<MatrixModel*>(model);
    if (mm) {
        if (mm->isVerticalMatrix()) {
            jm["Orientation"] = std::string("vertical");
        } else {
            jm["Orientation"] = std::string("horizontal");
        }
    } else if (model->GetDisplayAs() == DisplayAsType::Custom) {
        CustomModel *cm = dynamic_cast<CustomModel *>(model);
        straPerStr = 1;
        numStr = 1;
        if ((cm->GetCustomWidth() * cm->GetCustomHeight() * cm->GetCustomDepth()) > (512 * 512)) {
            jm["Orientation"] = std::string("horizontal");
        } else {
            jm["Orientation"] = std::string("custom");
            std::string compressed = cm->GetCompressedData();
            if (useCompressedData && !compressed.empty()) {
                jm["compressedData"] = compressed;
            } else {
                jm["data"] = cm->GetCustomData();
            }
        }
    } else {
        jm["Orientation"] = std::string("horizontal");
    }
    jm["StringCount"] = numStr;
    jm["StrandsPerString"] = straPerStr;
    std::string corner = model->GetIsBtoT() ? "B" : "T";
    corner += model->GetIsLtoR() ? "L" : "R";
    jm["StartCorner"] = corner;
    jm["Type"] = std::string("Channel");
    return jm;
}

nlohmann::json FPP::CreateModelMemoryMap(ModelManager* allmodels, int32_t startChan, int32_t endChannel) {
    nlohmann::json json;
    nlohmann::json models;
    std::vector<std::string> names;

    for (const auto& m : *allmodels) {
        Model* model = m.second;

        if (!IsInModelUpload(model, startChan, endChannel)) {
            continue;
        }
        nlohmann::json jm = CreateOverlayModelJSON(model, majorVersion >= 10);
        names.emplace_back(jm["Name"].get<std::string>());
        models.push_back(jm);
    }

    nlohmann::json ogModelJSON;
    modelMapIncomplete = false;
    if (!GetURLAsJSON("/api/models", ogModelJSON)) {
        // A 200 that isn't JSON is a cut-off answer. A 404 is an FPP without the
        // API, with nothing to keep.
        modelMapIncomplete = lastResponseCode == 200 || IsRetryableResponse(lastResponseCode);
    } else {
        try {
            if (!ogModelJSON.is_array()) {
                spdlog::warn("GetURLAsJson /api/models returned non-array JSON");
            } else {
                for (auto const& ogmodel : ogModelJSON) {
                    try {
                        if (!ogmodel.contains("Name")) {
                            continue;
                        }
                        if (!ogmodel["Name"].is_string()) {
                            continue;
                        }
                        auto ogName = GetJSONStringValue(ogmodel, "Name");
                        if (GetJSONBoolValue(ogmodel, "autoCreated")) {
                            continue;
                        }

                        if (!IsVersionAtLeast(8, 0)) {
                            //I don't think this works
                            if (ogmodel.contains("StartChannel") && ogmodel["StartChannel"].is_number_integer()) {
                                auto ogStartChan = ogmodel["StartChannel"].get<int32_t>();
                                if (ogStartChan < startChan || ogStartChan > endChannel) {
                                    continue;
                                }
                            }
                        }

                        if (ogmodel.contains("xLights") && ogmodel["xLights"].is_boolean()) {
                            auto isfromXlights = ogmodel["xLights"].get<bool>();
                            if (isfromXlights) {
                                continue;
                            }
                        }

                        if (std::find(names.cbegin(), names.cend(), ogName) != names.end()) { // only add if name doesn't exist
                            continue;
                        }
                        models.push_back(ogmodel);
                    } catch (nlohmann::json::exception& e) {
                        spdlog::warn("Model JSON parsing error: {}, Model JSON: {}", 
                            e.what(), ogmodel.dump().c_str());
                        continue;
                    }
                }
            }
        } catch (nlohmann::json::exception& e) {
            spdlog::error("Model /api/models JSON parsing failed: {}, JSON: {}", 
                e.what(), ogModelJSON.dump().c_str());
        } catch (std::exception& e) {
            spdlog::error("Model /api/models processing failed: {}", e.what());
        }
    }

    json["models"] = models;
    return json;
}

std::vector<std::string> FPP::FindOutdatedXLightsModels(ModelManager* allmodels, int32_t startChan, int32_t endChannel, bool& allInRange) {
    std::vector<std::string> outdated;
    allInRange = true;

    nlohmann::json ogModelJSON;
    if (!GetURLAsJSON("/api/models", ogModelJSON, false) || !ogModelJSON.is_array()) {
        return outdated;
    }

    std::map<std::string, Model*> current;
    for (const auto& m : *allmodels) {
        if (IsInModelUpload(m.second, 0, std::numeric_limits<int32_t>::max())) {
            current.emplace(FPPOverlayModelName(m.second->name), m.second);
        }
    }

    for (auto const& ogmodel : ogModelJSON) {
        if (!ogmodel.is_object() || !ogmodel.contains("Name") || !ogmodel["Name"].is_string()) {
            continue;
        }
        if (!GetJSONBoolValue(ogmodel, "xLights") || GetJSONBoolValue(ogmodel, "autoCreated")) {
            continue;
        }
        if (ogmodel.contains("Type") && GetJSONStringValue(ogmodel, "Type") != "Channel") {
            continue;
        }
        std::string name = GetJSONStringValue(ogmodel, "Name");
        int32_t ogStart = GetJSONIntValue(ogmodel, "StartChannel");
        if (ogStart < startChan || ogStart > endChannel) {
            allInRange = false;
        }

        auto it = current.find(name);
        if (it == current.end()) {
            // Gone from the layout, but fppd still prefers it over the model it
            // would auto-create for a port with the same description.
            outdated.push_back(name);
            continue;
        }
        // Build with whichever custom-data encoding FPP already holds so the
        // encoding alone never reads as a change.
        bool compressed = ogmodel.contains("compressedData") && ogmodel["compressedData"].is_string() && !ogmodel["compressedData"].get<std::string>().empty();
        nlohmann::json expected = CreateOverlayModelJSON(it->second, compressed);

        bool same = true;
        for (const char* key : { "StartChannel", "ChannelCount", "ChannelCountPerNode", "StringCount",
                                 "StrandsPerString", "StartCorner", "Orientation", "data", "compressedData" }) {
            if (!expected.contains(key)) {
                continue;
            }
            if (!ogmodel.contains(key)) {
                // FPP treats a missing ChannelCountPerNode as 3
                if (std::string(key) == "ChannelCountPerNode" && expected[key] == 3) {
                    continue;
                }
                same = false;
                break;
            }
            if (ogmodel[key] != expected[key]) {
                same = false;
                break;
            }
        }
        if (!same) {
            outdated.push_back(name);
        }
    }
    return outdated;
}

namespace {
// A render buffer laid out the way FPP's overlay "Grid" is: row-major with row
// 0 at the top (xLights buffer row 0 is the bottom). Each cell holds the
// 0-based start channel of every node that lands in it.
struct OverlayGrid {
    int width = 0;
    int height = 0;
    std::vector<std::vector<uint32_t>> cells;
};
}

static OverlayGrid BuildOverlayGrid(const std::vector<NodeBaseClassPtr>& nodes, int bufWi, int bufHi,
                                    int outWi, int outHi, uint32_t minChanCount) {
    OverlayGrid grid;
    grid.width = outWi;
    grid.height = outHi;
    grid.cells.resize((size_t)outWi * outHi);
    for (const auto& n : nodes) {
        if (n->GetChanCount() < minChanCount) {
            continue;
        }
        for (const auto& c : n->Coords) {
            if (c.bufX < 0 || c.bufX >= bufWi || c.bufY < 0 || c.bufY >= bufHi) {
                continue;
            }
            int x = (int)((int64_t)c.bufX * outWi / bufWi);
            int y = outHi - 1 - (int)((int64_t)c.bufY * outHi / bufHi);
            auto& cell = grid.cells[(size_t)y * outWi + x];
            if (std::find(cell.begin(), cell.end(), n->ActChan) == cell.end()) {
                cell.push_back(n->ActChan);
            }
        }
    }
    return grid;
}

// Rows are joined by ';', cells by ',' and the values within a cell by '&'; a
// hole is an empty cell.
template <typename F>
static std::string SerializeOverlayGrid(const OverlayGrid& grid, F&& cellValue) {
    std::string out;
    for (int y = 0; y < grid.height; y++) {
        if (y) {
            out += ';';
        }
        for (int x = 0; x < grid.width; x++) {
            if (x) {
                out += ',';
            }
            const auto& cell = grid.cells[(size_t)y * grid.width + x];
            for (size_t i = 0; i < cell.size(); i++) {
                if (i) {
                    out += '&';
                }
                out += std::to_string(cellValue(cell[i]));
            }
        }
    }
    return out;
}

static std::string FPPSubModelName(const std::string& n) {
    std::string name = FPPOverlayModelName(n);
    Replace(name, "/", "_");
    return name;
}

nlohmann::json FPP::CreateSubModelMap(ModelManager* allmodels, int32_t startChan, int32_t endChannel) {
    nlohmann::json submodels = nlohmann::json::array();

    for (const auto& m : *allmodels) {
        Model* model = m.second;
        if (!IsInModelUpload(model, startChan, endChannel) || model->GetSubModels().empty()) {
            continue;
        }
        std::string parentName = FPPOverlayModelName(model->name);
        uint32_t parentStart0 = model->GetNumberFromChannelString(model->ModelStartChannel) - 1;
        uint32_t cpn = model->GetChanCountPerNode();
        uint32_t parentChannels = model->GetActChanCount();
        if (cpn < 1) {
            continue;
        }

        for (Model* sm : model->GetSubModels()) {
            if (!sm->IsActive()) {
                continue;
            }
            std::vector<NodeBaseClassPtr> nodes;
            int bufWi = 0;
            int bufHi = 0;
            sm->InitRenderBufferNodes("Default", "2D", "None", nodes, bufWi, bufHi, 0);
            if (nodes.empty() || bufWi < 1 || bufHi < 1) {
                continue;
            }
            OverlayGrid grid = BuildOverlayGrid(nodes, bufWi, bufHi, bufWi, bufHi, 1);

            // FPP's "grid" form numbers a parent node by its channel slot,
            // ParentStartChannel + (node - 1) * cpn, which is not xLights' node
            // number on a model wired from its far end; so the number is derived
            // from the channel. A channel off that stride, or a cell holding more
            // than one node, can't be expressed that way and goes as absolute
            // channels instead.
            bool asNodes = true;
            for (const auto& cell : grid.cells) {
                if (cell.size() > 1) {
                    asNodes = false;
                    break;
                }
                if (!cell.empty() && (cell[0] < parentStart0 || cell[0] >= parentStart0 + parentChannels || (cell[0] - parentStart0) % cpn != 0)) {
                    asNodes = false;
                    break;
                }
            }

            nlohmann::json js;
            js["Name"] = FPPSubModelName(parentName) + "_" + FPPSubModelName(sm->GetName());
            js["DisplayName"] = sm->GetName();
            js["Type"] = "Sub";
            js["Parent"] = parentName;
            js["ParentStartChannel"] = parentStart0 + 1;
            js["ChannelCountPerNode"] = cpn;
            js["Width"] = grid.width;
            js["Height"] = grid.height;
            js["Orientation"] = "horizontal";
            js["StartCorner"] = "TL";
            js["StringCount"] = grid.height;
            js["StrandsPerString"] = 1;
            if (asNodes) {
                js["SubType"] = "grid";
                js["Grid"] = SerializeOverlayGrid(grid, [&](uint32_t ch) { return (ch - parentStart0) / cpn + 1; });
            } else {
                js["SubType"] = "channelgrid";
                js["Grid"] = SerializeOverlayGrid(grid, [](uint32_t ch) { return ch + 1; });
            }
            submodels.push_back(js);
        }
    }

    nlohmann::json json;
    json["source"] = "xlights";
    json["version"] = 1;
    json["submodels"] = submodels;
    return json;
}

static void CollectGroupBaseModels(const ModelGroup* grp, std::set<const Model*>& models, std::set<const Model*>& visited) {
    if (!visited.insert(grp).second) {
        return;
    }
    for (const Model* m : grp->ActiveModels()) {
        if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
            CollectGroupBaseModels(static_cast<const ModelGroup*>(m), models, visited);
        } else if (m->GetDisplayAs() == DisplayAsType::SubModel) {
            models.insert(static_cast<const SubModel*>(m)->GetParent());
        } else {
            models.insert(m);
        }
    }
}

nlohmann::json FPP::CreateModelGroupMap(ModelManager* allmodels, int32_t startChan, int32_t endChannel) {
    nlohmann::json groups = nlohmann::json::array();

    for (const auto& m : *allmodels) {
        if (m.second->GetDisplayAs() != DisplayAsType::ModelGroup || !m.second->IsActive()) {
            continue;
        }
        const ModelGroup* grp = static_cast<const ModelGroup*>(m.second);

        // Only groups whose every member is part of this upload, so FPP is
        // never handed a group that drives channels it wasn't given models for.
        std::set<const Model*> members;
        std::set<const Model*> visited;
        CollectGroupBaseModels(grp, members, visited);
        if (members.empty() || !std::all_of(members.begin(), members.end(), [&](const Model* mm) {
                return IsInModelUpload(mm, startChan, endChannel);
            })) {
            continue;
        }

        std::vector<NodeBaseClassPtr> nodes;
        int bufWi = 0;
        int bufHi = 0;
        grp->InitRenderBufferNodes("Default", grp->GetDefaultCamera(), "None", nodes, bufWi, bufHi, 0);
        if (bufWi < 1 || bufHi < 1) {
            continue;
        }

        // FPP renders a group as RGB, writing three channels per cell, so a
        // member with narrower nodes would have its neighbours overwritten.
        std::unordered_set<uint32_t> pixels;
        for (const auto& n : nodes) {
            if (n->GetChanCount() >= 3) {
                pixels.insert(n->ActChan);
            }
        }
        if (pixels.empty()) {
            continue;
        }

        // A group's buffer is sized by its grid size, not its pixel count, so a
        // sparse group can be hundreds of cells per pixel. FPP's effects cost
        // per cell and the Grid string grows per cell, so bin those down.
        int outWi = bufWi;
        int outHi = bufHi;
        double const maxCells = std::max(64.0 * 64.0, 4.0 * pixels.size());
        double const cells = (double)bufWi * bufHi;
        if (cells > maxCells) {
            double const scale = std::sqrt(maxCells / cells);
            outWi = std::max(1, (int)std::ceil(bufWi * scale));
            outHi = std::max(1, (int)std::ceil(bufHi * scale));
        }
        OverlayGrid grid = BuildOverlayGrid(nodes, bufWi, bufHi, outWi, outHi, 3);

        const auto& direct = grp->ActiveModels();
        bool const onlySubModels = !direct.empty() && std::all_of(direct.begin(), direct.end(), [](const Model* mm) {
            return mm->GetDisplayAs() == DisplayAsType::SubModel;
        });

        nlohmann::json js;
        js["Name"] = FPPSubModelName(grp->GetName());
        js["DisplayName"] = grp->GetName();
        js["Type"] = "Sub";
        js["SubType"] = "channelgrid";
        js["GroupType"] = onlySubModels ? "submodel" : "model";
        js["IsGroup"] = true;
        js["ChannelCountPerNode"] = 3;
        js["Width"] = grid.width;
        js["Height"] = grid.height;
        js["Orientation"] = "horizontal";
        js["StartCorner"] = "TL";
        js["StringCount"] = grid.height;
        js["StrandsPerString"] = 1;
        js["MemberCount"] = direct.size();
        js["PixelCount"] = pixels.size();
        js["Grid"] = SerializeOverlayGrid(grid, [](uint32_t ch) { return ch + 1; });
        groups.push_back(js);
    }

    nlohmann::json json;
    json["source"] = "xlights";
    json["version"] = 1;
    json["modelgroups"] = groups;
    return json;
}

bool FPP::UploadSubModelsAndGroups(ModelManager* allmodels, int32_t startChan, int32_t endChannel) {
    // FPP 10 is the first to read these.
    if (!IsVersionAtLeast(10, 0)) {
        return false;
    }
    // Sent even when empty: FPP replaces the file wholesale, which is what
    // clears out submodels and groups that no longer exist.
    bool changed = false;
    auto const subs = CreateSubModelMap(allmodels, startChan, endChannel);
    changed |= PostToURLIfChanged("/api/configfile/xlights-submodels.json", subs.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace), "application/json");
    auto const groups = CreateModelGroupMap(allmodels, startChan, endChannel);
    changed |= PostToURLIfChanged("/api/configfile/xlights-modelgroups.json", groups.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace), "application/json");
    if (changed) {
        SetRestartFlag(true, "submodels or model groups changed");
    }
    return false;
}

static bool Compare3dPointTuple(const std::tuple<float, float, float, int> &l,
                                const std::tuple<float, float, float, int> &r) {
    return std::get<2>(l) < std::get<2>(r);
}

void FPP::CreateVirtualDisplayMap(ModelManager &allmodels, ViewObjectManager &objects,
                                  int previewWi, int previewHi,
                                  std::map<std::string, std::string> &virtualDisplayData) {
    std::string ret;

    constexpr float PADDING{ 10.0F };
    float minX{ 0.0F };
    float maxX{ 0.0F };
    float minY{ 0.0F };
    float maxY{ 0.0F };

    if (allmodels.size() == 0 && objects.size() == 0) {
        return;
    }

    for (auto m = allmodels.begin(); m != allmodels.end(); ++m) {
        Model* model = m->second;

        if (model->GetLayoutGroup() != "Default") {
            continue;
        }

        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            continue;
        }
        
        minY = std::min(model->GetModelScreenLocation().GetBottom() - PADDING, minY);
        maxY = std::max(model->GetModelScreenLocation().GetTop() + PADDING, maxY);
        minX = std::min(model->GetModelScreenLocation().GetLeft() - PADDING, minX);
        maxX = std::max(model->GetModelScreenLocation().GetRight() + PADDING, maxX);
    }

    int totW = std::max(previewWi, int(maxX - minX));
    int totH = std::max(previewHi, int(maxY - minY));

    ret += "# Preview Size\n";
    ret += fmt::format("{},{}\n", totW, totH);

    for (auto m = allmodels.begin(); m != allmodels.end(); ++m) {
        Model* model = m->second;

        if (model->GetLayoutGroup() != "Default") {
            continue;
        }

        if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
            continue;
        }

        std::string stringType = model->GetStringType();

        if (Contains(stringType, "Nodes")) {
            stringType = BeforeFirst(stringType, ' ');
        } else if (stringType == "3 Channel RGB") {
            stringType = "RGB";
        } else if (stringType == "4 Channel RGBW") {
            stringType = "RGBW";
        } else if (stringType == "Strobes") {
            stringType = "White";
        } else if (stringType == "Single Color Red") {
            stringType = "Red";
        } else if ((stringType == "Single Color Green") || (stringType == "G")) {
            stringType = "Green";
        } else if ((stringType == "Single Color Blue") || (stringType == "B")) {
            stringType = "Blue";
        } else if ((stringType == "Single Color White") || (stringType == "W")) {
            stringType = "White";
        } else if (stringType == "Single Color Custom") {
            stringType = "White";
        } else if (stringType == "Node Single Color") {
            stringType = "White";
        }

        ret += fmt::format("# Model: '{}', {} nodes\n", model->GetName(), model->GetNodeCount());

        std::multiset<std::tuple<float, float, float, int>,
                bool (*)(const std::tuple<float, float, float, int>& l,
                        const std::tuple<float, float, float, int>& r)>
                                modelPts(Compare3dPointTuple);

        for (size_t i = 0; i < model->GetNodeCount(); i++) {
            std::vector<std::tuple<float, float, float>> pts;
            model->GetNode3DScreenCoords(i, pts);
            int ch = model->NodeStartChannel(i);

            for (auto [x,y,z] : pts) {
                model->GetModelScreenLocation().TranslatePoint(x, y, z);
                x -= minX;
                y -= minY;
                modelPts.insert(std::make_tuple(x, y, z, ch));
            }
        }
        for (auto const&[x,y,z, ch] : modelPts) {
            ret += fmt::format("{},{},{},{},{},{},{}\n",
                (int)std::round(x), (int)std::round(y), (int)std::round(z), ch,
                model->GetChanCountPerNode(), stringType, model->GetPixelSize());
        }

    }
    virtualDisplayData.emplace("/api/configfile/virtualdisplaymap", ret);
    if (objects.size() > 0) {
        nlohmann::json virtualDisplay;
        virtualDisplay["view_objects"] = nlohmann::json::array();
        
        XmlSerializer serializer;
        
        for (auto &e : objects) {
            nlohmann::json obj;
            
            // Use XmlSerializer to get the object's XML
            pugi::xml_document doc;
            XmlSerializingVisitor visitor(&doc);
            serializer.SerializeObject(*e.second, visitor);
            pugi::xml_node root = doc.document_element();
            if (!root) {
                continue;
            }

            // Get the first child node (the view_object node)
            pugi::xml_node viewObjectNode = root.first_child();
            if (viewObjectNode) {
                for (pugi::xml_attribute attr = viewObjectNode.first_attribute(); attr; attr = attr.next_attribute()) {
                    obj[attr.name()] = attr.value();
                }
            }

            std::string wp = obj["WorldPosX"];
            obj["WorldPosX"] = std::to_string(std::atof(wp.c_str()) - minX);

            wp = obj["WorldPosY"];
            obj["WorldPosY"] = std::to_string(std::atof(wp.c_str()) - minY);

            // The serialized attributes hold show-relative paths, so upload from
            // the object's resolved path and flatten to a bare filename for FPP.
            if (e.second->GetDisplayAs() == DisplayAsType::Mesh) {
                MeshObject *mesh = dynamic_cast<MeshObject*>(e.second);
                if (mesh != nullptr) {
                    std::string fn = mesh->GetObjFile();
                    if (!fn.empty() && FileExists(fn)) {
                        std::string bn = FileUtils::GetFilenameFromPath(fn);
                        obj["ObjFile"] = bn;
                        virtualDisplayData[bn] = fn;
                    }
                    for (auto &fr : mesh->GetFileReferences()) {
                        virtualDisplayData[FileUtils::GetFilenameFromPath(fr)] = fr;
                    }
                }
            } else if (e.second->GetDisplayAs() == DisplayAsType::Image) {
                ImageObject *img = dynamic_cast<ImageObject*>(e.second);
                if (img != nullptr) {
                    std::string fn = img->GetImageFile();
                    if (!fn.empty() && FileExists(fn)) {
                        std::string bn = FileUtils::GetFilenameFromPath(fn);
                        obj["Image"] = bn;
                        virtualDisplayData[bn] = fn;
                    }
                }
            }
            virtualDisplay["view_objects"].push_back(obj);
        }
        virtualDisplayData.emplace("/api/configfile/virtdisplay.json", virtualDisplay.dump(3, ' ', false, nlohmann::json::error_handler_t::replace));
    }
}
#endif

inline std::string stripInvalidChars(std::string s) {
    Replace(s, "&", "_");
    Replace(s, "<", "_");
    Replace(s, ">", "_");
    // quotes are left for the JSON writer to escape
    return s;
}

// Two sources can claim the same start channel (FPP's saved ranges, the UDP
// outputs, the ports); keep the longest so neither cuts the other short.
static void AddRange(std::map<int, int>& rngs, int start, int len) {
    // a range is 0 based channels of the sequence; nothing exists before channel 0
    if (start < 0) {
        len += start;
        start = 0;
    }
    if (len <= 0) {
        return;
    }
    auto [it, inserted] = rngs.try_emplace(start, len);
    if (!inserted) {
        it->second = std::max(it->second, len);
    }
}

bool FPP::SerialPortUsable(const UDControllerPort* port, const Controller* controller) {
    if (port->SerialStartIsOnController(controller)) {
        return true;
    }
    auto const* first = port->GetFirstModel();
    std::string const msg = "Serial port " + std::to_string(port->GetPort()) + " on " + ipAddress + " was not uploaded. Model " + first->GetName() + " is at DMX channel " + std::to_string(first->GetDMXChannelOffset()) + " but its start channel is only " + std::to_string(first->GetStartChannel()) + ", so the port would start at channel " + std::to_string(port->GetStartChannel()) + ", before the controller's first channel " + std::to_string(controller->GetStartChannel()) + ". Change the model's start channel or its DMX channel.";
    spdlog::warn(msg);
    if (_ui) {
        _ui->ShowMessage(msg, "Serial Port");
    }
    return false;
}

void FPP::FillRanges(std::map<int, int> &rngs) {
    if (ranges != "") {
        auto const r1 = Split(ranges, ',');
        for (const auto& a : r1) {
            if (a.empty()) {
                continue;
            }
            auto const r = Split(a, '-');
            if (r.empty()) {
                continue;
            }
            int const start = (int)std::strtol(r[0].c_str(), nullptr, 10);
            int len = 4; //at least 4
            if (r.size() == 2) {
                len = std::max(1, (int)std::strtol(r[1].c_str(), nullptr, 10) - start + 1);
            }
            AddRange(rngs, start, len);
        }
    }
}
void FPP::SetNewRanges(const std::map<int, int> &rngs) {
    if (rngs.empty()) {
        ranges = "";
        return;
    }
    std::string rngList;
    int64_t curFirst = -1;
    int64_t curLast = -1;
    for (const auto &a : rngs) {
        int64_t const s = a.first;
        int64_t const l = a.second;
        if (curFirst == -1) {
            curFirst = s;
            curLast = s + l - 1;
        } else if (s == (curLast + 1)) {
            curLast += l;
        } else if (s <= curLast) {
            //start is within the previous's range
            int64_t const nl = s + l - 1;
            curLast = std::max(curLast, nl);
        } else {
            if (rngList != "") {
                rngList += ",";
            }
            rngList += std::to_string(curFirst) + "-" + std::to_string(curLast);
            curFirst = s;
            curLast = s + l - 1;
        }
    }
    if (curFirst != -1) {
        if (rngList != "") {
            rngList += ",";
        }
        rngList += std::to_string(curFirst) + "-" + std::to_string(curLast);
    }
    ranges = rngList;
}

#ifndef DISCOVERYONLY
bool FPP::UploadUDPOutputsForProxy(OutputManager* outputManager) {
    std::list<Controller*> selected;
    for (const auto& it : outputManager->GetControllers()) {
        auto c = dynamic_cast<ControllerEthernet*>(it);
        if (c != nullptr) {
            std::string proxy_ip = ip_utils::ResolveIP(c->GetFPPProxy());
            std::string ipAddress_ip = ip_utils::ResolveIP(ipAddress);
            if (
                    (::Lower(c->GetFPPProxy()) == ::Lower(ipAddress)) 
                 || (::Lower(proxy_ip) == ::Lower(ipAddress)) 
                 || (::Lower(c->GetFPPProxy()) == ::Lower(ipAddress_ip))
                 || (::Lower(proxy_ip) == ::Lower(ipAddress_ip))
                ) 
            {
                selected.push_back(c);
            }
        }
    }
    if (selected.empty()) {
        messages.push_back("WARNING - Upload Proxy Output is enabled but no controllers have " + ipAddress + " set as their FPP Proxy; nothing will be uploaded.");
    }

    // Only fully Active controllers add to the sparse ranges; an xLights Only
    // remote plays its own fseq, so this FPP never outputs its channels.
    std::map<int, int> rng;
    FillRanges(rng);
    nlohmann::json f = CreateUniverseFile(selected, false, &rng);
    SetNewRanges(rng);

    return UploadUDPOut(f);
}

nlohmann::json FPP::CreateUniverseFile(Controller* controller, bool input) {
    std::list<Controller*> selected;
    selected.push_back(controller);
    return CreateUniverseFile(selected, false);
}
#endif

std::string FPP::GetVendor(const std::string& type)
{
    std::string v, m, var;

    Controller::ConvertOldTypeToVendorModel(type, v, m, var);
    return v;
}

std::string FPP::GetModel(const std::string& type)
{
    std::string v, m, var;

    Controller::ConvertOldTypeToVendorModel(type, v, m, var);
    return m;
}

std::string FPP::GetCapeDisplayName(const std::string& type, const ControllerCaps* caps)
{
    if (caps == nullptr || caps->GetModel().empty()) {
        caps = ControllerCaps::GetControllerConfigByID(type);
    }
    if (caps != nullptr && !caps->GetModel().empty()) {
        return caps->GetDisplayName();
    }
    std::string v, m, var;
    Controller::ConvertOldTypeToVendorModel(type, v, m, var);
    return ControllerCaps::MakeDisplayName(m, var);
}

#ifndef DISCOVERYONLY
bool FPP::SetInputUniverses(Controller* controller, UICallbacks* uiWin) {
    _ui = uiWin;
    // Credentials are handled via the auth delegate (DiscoveryDelegate) on 401 responses.
    // If the FPP instance was obtained via discovery, username/password are already set.
    return (AuthenticateAndUpdateVersions() && !SetInputUniversesBridge(controller));
}

bool FPP::SetOutputs(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui)
{
    _ui = ui;
    return AuthenticateAndUpdateVersions()
        && !UploadPanelOutputs(allmodels, outputManager, controller)
        && !UploadVirtualMatrixOutputs(allmodels, outputManager, controller)
        && !UploadPixelOutputs(allmodels, outputManager, controller)
        && !UploadSerialOutputs(allmodels, outputManager, controller)
        && !UploadPWMOutputs(allmodels, outputManager, controller)
        && !Restart("");
}

bool FPP::UploadForImmediateOutput(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui) {
    _ui = ui;
    bool b = AuthenticateAndUpdateVersions();
    if (!b) return b;
    UploadPanelOutputs(allmodels, outputManager, controller);
    UploadVirtualMatrixOutputs(allmodels, outputManager, controller);
    UploadPixelOutputs(allmodels, outputManager, controller);
    UploadSerialOutputs(allmodels, outputManager, controller);
    UploadPWMOutputs(allmodels, outputManager, controller);
    SetInputUniversesBridge(controller);
    
    if (restartNeeded) {
        Restart();
    }
    return b;
}

nlohmann::json FPP::CreateUniverseFile(const std::list<Controller*>& selected, bool input, std::map<int, int> *rngs) {
    nlohmann::json root;
    root["type"] = std::string("universes");
    root["enabled"] = 1;
    root["timeout"] = 1000;
    root["startChannel"] = 1;
    root["channelCount"] = -1;

    nlohmann::json universes;

    for (const auto& it2 : selected) {
        auto eth = dynamic_cast<ControllerEthernet*>(it2);
        if (eth == nullptr) {
            continue;
        }
        auto controllerEnabled = eth->GetActive();
        bool const allSameSize = eth->AllSameSize();

        // Default UDP output pacing cap for a newly-generated entry (Mbps).
        // Per-output pacing only exists in FPP 10+, so don't stamp it on older ones.
        // When the controller is under full xLights control the cap is authoritative
        // (xLights owns the config, so it overrides any value already on the FPP);
        // otherwise it is only a seed for new entries and an existing FPP value wins
        // (both resolved in UploadUDPOut).
        int maxPacing = 0;
        bool fullControlPacing = false;
        if (!input && IsVersionAtLeast(10, 0, 0)) {
            if (ControllerCaps* caps = ControllerCaps::GetControllerConfig(eth)) {
                maxPacing = caps->GetMaxPacing();
                fullControlPacing = caps->SupportsFullxLightsControl() && eth->IsFullxLightsControl();
            }
        }
        size_t const pacingStartIdx = universes.size();

        // Get universes based on IP
        std::list<Output*> outputs = eth->GetOutputs();
        // Ranges follow the universe entries, so an output type FPP isn't sent
        // never lands in its sparse fseq. A collapsed same-size entry stands
        // for every output, so it adds all of their ranges.
        bool const addRanges = rngs && !input && controllerEnabled == Controller::ACTIVESTATE::ACTIVE;
        auto addOutputRange = [&](Output* o) {
            if (addRanges && o->GetChannels() > 0) {
                AddRange(*rngs, o->GetStartChannel() - 1, o->GetChannels());
            }
        };
        auto addAllRanges = [&]() {
            for (const auto& o : outputs) {
                addOutputRange(o);
            }
        };
        for (const auto& it : outputs) {
            int c = it->GetStartChannel();

            nlohmann::json universe;
            if (!input) {
                universe["active"] = controllerEnabled == Controller::ACTIVESTATE::ACTIVE ? 1 : 0;
            } else {
                universe["active"] = 1;
            }
            universe["description"] = stripInvalidChars(it2->GetName());
            universe["id"] = it->GetUniverse();
            universe["startChannel"] = c;
            universe["channelCount"] = it->GetChannels();
            universe["address"] = std::string("");
            universe["priority"] = 0;
            universe["deDuplicate"] = eth->IsSuppressDuplicateFrames() ? 1 : 0;
            universe["monitor"] = eth->IsMonitoring() ? 1 : 0;

            if (it->GetType() == OUTPUT_E131) {
                universe["type"] = (int)(it->GetIP() != "MULTICAST" ? 1 : 0);
                if (!input && (it->GetIP() != "MULTICAST")) {
                    universe["address"] = it->GetIP();
                }
                if (it->GetIP() == "MULTICAST") {
                    universe["monitor"] = 0;
                }

                E131Output* e131 = dynamic_cast<E131Output*>(it);
                universe["priority"] = e131->GetPriority();

                // TODO this needs work to restore the loading of multiple universes as a single line
                if (allSameSize) {
                    universe["universeCount"] = it2->GetOutputCount();
                    universes.push_back(universe);
                    addAllRanges();
                    break;
                }
                universe["universeCount"] = 1;

                universes.push_back(universe);
                addOutputRange(it);
            } else if (it->GetType() == OUTPUT_DDP || it->GetType() == OUTPUT_ZCPP) {
                if (!input) {
                    universe["address"] = it->GetIP();
                    DDPOutput* ddp = dynamic_cast<DDPOutput*>(it);
                    if (ddp) {
                        universe["type"] = ddp->IsKeepChannelNumbers() ? 4 : 5;
                    } else {
                        universe["type"] = 5;
                    }
                    universes.push_back(universe);
                    addOutputRange(it);
                } else {
                    //create empty array DDP input
                    universes = nlohmann::json::array();
                }
            } else if (it->GetType() == OUTPUT_ARTNET) {
                ArtNetOutput* ano = dynamic_cast<ArtNetOutput*>(it);
                if (IsVersionAtLeast(9, 5, 0)) {
                    bool isForcePort = ano->isForceSourcePort();
                    if (eth->GetIP() == "MULTICAST") {
                        universe["type"] = 2;
                    } else if (isForcePort) {
                        universe["type"] = 3;
                    } else {
                        universe["type"] = 9;
                    }
                } else {
                    universe["type"] = (int)((eth->GetIP() != "MULTICAST") + 2);
                }
                if (!input && (it->GetIP() != "MULTICAST")) {
                    universe["address"] = it->GetIP();
                }
                if (it->GetIP() == "MULTICAST") {
                    universe["monitor"] = 0;
                }
                if (allSameSize) {
                    universe["universeCount"] = it2->GetOutputCount();
                    universes.push_back(universe);
                    addAllRanges();
                    break;
                }
                universe["universeCount"] = 1;
                universes.push_back(universe);
                addOutputRange(it);
            } else if (it->GetType() == OUTPUT_KINET) {
                KinetOutput* kiNet = dynamic_cast<KinetOutput*>(it);
                universe["address"] = kiNet->GetIP();
                universe["type"] = kiNet->GetVersion() + 5;
                universes.push_back(universe);
                addOutputRange(it);
            } else if (it->GetType() == OUTPUT_TWINKLY) {
                universe["address"] = it->GetIP();
                universe["type"] = 8;
                universes.push_back(universe);
                addOutputRange(it);
            }
        }

        // Stamp the cap onto this controller's unicast entries only (pacing doesn't
        // apply to multicast, which has an empty address). "_xlPacingAuthoritative"
        // is an internal hint for UploadUDPOut and is stripped before the upload.
        if (maxPacing > 0) {
            for (size_t ui = pacingStartIdx; ui < universes.size(); ui++) {
                if (!GetJSONStringValue(universes[ui], "address").empty()) {
                    universes[ui]["pacingRate"] = maxPacing;
                    if (fullControlPacing) {
                        universes[ui]["_xlPacingAuthoritative"] = true;
                    }
                }
            }
        }
    }

    root["universes"] = universes;

    nlohmann::json json;
    nlohmann::json chan;
    chan.push_back(root);
    if (input) {
        json["channelInputs"] = chan;
    } else {
        json["channelOutputs"] = chan;
    }
    return json;
}

bool FPP::SetRestartFlag(bool forceOn9, const std::string& why) {
    if (forceOn9 || !IsVersionAtLeast(9, 0)) {
        spdlog::info("FPPConnect {}: fppd restart needed{}{}", ipAddress, why.empty() ? "" : ": ", why);
        restartNeeded = true;
        return PutToURL("/api/settings/restartFlag", "2", "text/plain");
    }
    return true;
}

bool FPP::Restart( bool ifNeeded) {
    if (ifNeeded && !restartNeeded) {
        return false;
    }
    if (unreachable) {
        // already reported; restartNeeded stays set
        return true;
    }
    std::string resp;
    int rc;
    // GET is deprecated from FPP 10.3, which added the POST
    if (IsVersionAtLeast(10, 3)) {
        std::vector<uint8_t> const empty;
        rc = SendRequest("POST", "/api/system/fppd/restart?quick=1", &empty, "text/plain", resp);
    } else {
        rc = SendRequest("GET", "/api/system/fppd/restart?quick=1", nullptr, "", resp);
    }
    if (rc != 200) {
        // FPP's restart flag is left set, so its UI still says a restart is needed
        if (!unreachable) {
            messages.push_back("ERROR - Could not restart fppd (Response Code: " + std::to_string(rc) + "); restart it from the FPP's web page.");
        }
        return true;
    }
    spdlog::info("FPPConnect {}: fppd restarting", ipAddress);
    PutToURL("/api/settings/restartFlag", "0", "text/plain");
    restartNeeded = false;
    restartPending = true;
    restartRequestedAt = std::chrono::steady_clock::now();
    return false;
}

// A quick restart re-execs fppd, which takes from a couple of seconds on a Pi 5 to
// half a minute on a BeagleBone. FPP's web server stays up, answering fppd's
// routes with a 503 until the new fppd is listening.
void FPP::WaitForRestartedFPPD() {
    if (!restartPending) {
        return;
    }
    restartPending = false;
    if (unreachable) {
        return;
    }
    // The old fppd answers for a moment after it was asked to restart, so an answer
    // only counts once fppd has been seen down or long enough has passed.
    constexpr int SHUTDOWN_GRACE_MS = 5000;
    auto sinceRestart = [this]() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - restartRequestedAt).count();
    };
    bool sawDown = false;
    while (sinceRestart() < restartWaitMs) {
        std::string resp;
        int const rc = SendRequest("GET", "/api/fppd/status", nullptr, "", resp, false);
        if (rc == 200) {
            if (sawDown || sinceRestart() >= SHUTDOWN_GRACE_MS) {
                spdlog::info("FPPConnect {}: fppd back after {}ms", ipAddress, sinceRestart());
                return;
            }
        } else if (IsRetryableResponse(rc)) {
            sawDown = true;
        } else {
            // an FPP without this route, or one that wants a login: nothing to wait on
            return;
        }
        if (_progress.IsCancelled && _progress.IsCancelled()) {
            return;
        }
        PumpFor(250);
    }
    spdlog::warn("FPPConnect {}: fppd not back {}ms after the restart", ipAddress, sinceRestart());
    messages.push_back("WARNING - fppd had not finished restarting after " + std::to_string(restartWaitMs / 1000) + " seconds.");
}

void FPP::UpdateChannelRanges()
{
    // This probably should handle drives correctly but as is it doesnt bail for now until we add drive support
    if (fppType != FPP_TYPE::FPP) {
        return;
    }
    bool const restarted = restartPending;
    WaitForRestartedFPPD();
    if (unreachable) {
        return;
    }
    // a restarted fppd rewrites the file the ranges come from a little after it is up
    int const tries = restarted ? 40 : 20;
    nlohmann::json jval;
    int count = 0;
    while (count < tries) {
        if (GetURLAsJSON("/api/system/info", jval, false) && jval.contains("channelRanges")) {
            std::string r = GetJSONStringValue(jval, "channelRanges");
            if (r.size() > 0) {
                //append the  new ranges,  then parse/reset which will do a merge/cleanup
                if (ranges.size() > 0) {
                    ranges += ",";
                }
                ranges += r;
                std::map<int, int> rngs;
                FillRanges(rngs);
                SetNewRanges(rngs);
                return;
            }
        }
        // either the GET failed, fppd hasn't restarted yet, or it reports no ranges yet; wait a tiny bit and try again
        ++count;
        if (unreachable) {
            return;
        }
        PumpFor(restarted ? 250 : 100);
    }
    messages.push_back("WARNING - No channel ranges were reported by " + ipAddress + " after sending outputs; it may not have any outputs configured.");
}

void FPP::SetDescription(const std::string &st) {
    PutToURL("/api/settings/HostDescription", st, "text/plain");
}

bool FPP::SetInputUniversesBridge(Controller* controller) {

    bool forceUpload = false;
    if (!IsDDPInputEnabled()){
        if (IsRetryableResponse(lastResponseCode)) {
            // couldn't read the inputs, so leave them as they are
            return false;
        }
        forceUpload = true;
        // fppd reloads ci-universes.json itself from FPP 9
        if (!IsVersionAtLeast(9, 0)) {
            restartNeeded = true;
        }
    }

    auto c = dynamic_cast<ControllerEthernet*>(controller);
    if (c == nullptr && !forceUpload) {
        //DDP is already enabled and this isn't an ethernet controller so no inputs need to be added
        return false;
    }

    nlohmann::json udp = CreateUniverseFile(std::list<Controller*>({ controller }), true);
    if (udp["channelInputs"][0]["universes"].size() != 0 || forceUpload) {
        PostJSONToURL("/api/channel/output/universeInputs", udp);
    }

    return false;
}


static bool UpdateJSONValue(nlohmann::json &v, const std::string &key, int newValue) {
    if (!v.contains(key)) {
        v[key] = newValue;
        return true;
    }
    int origValue = GetJSONIntValue(v, key);
    if (origValue != newValue) {
        v[key] = newValue;
        return true;
    }
    return false;
}
static bool UpdateJSONFloatValue(nlohmann::json &v, const std::string &key, double newValue) {
    if (!v.contains(key)) {
        v[key] = newValue;
        return true;
    }
    float origValue = GetJSONDoubleValue(v, key);
    if (origValue != newValue) {
        v[key] = newValue;
        return true;
    }
    return false;
}
static bool UpdateJSONValue(nlohmann::json& v, const std::string& key, const std::string& newValue) {
    if (!v.contains(key)) {
        v[key] = newValue;
        return true;
    }
    std::string origValue = GetJSONStringValue(v, key);
    if (origValue != newValue) {
        v[key] = newValue;
        return true;
    }
    return false;
}

// FPP's LOR Enhanced output takes a list of units, each a run of pixels on one
// LOR unit ID, laid out by Model::GetLOREnhancedRuns.  A model's place in the
// port's channel numbering gives its first unit ID and start pixel (see
// LOREnhancedChannel).  fppStartAddr is 1-based within the output.
static void AddLOREnhancedUnits(nlohmann::json& port, UDControllerPort* vport, int32_t portStart, int& channelCount) {
    int speed = 1000000;
    for (const auto& m : vport->GetModels()) {
        int ms = m->GetModel()->GetControllerProtocolSpeed();
        if (ms == 19200 || ms == 57600 || ms == 115200 || ms == 500000 || ms == 1000000) {
            speed = ms;
            break;
        }
    }
    port["speed"] = speed;
    port["units"] = nlohmann::json::array();
    for (const auto& m : vport->GetModels()) {
        // the channel numbering, not the stored DMX channel, which a model chained
        // on from the one before leaves unset
        int const modelStart = m->GetStartChannel() - portStart + 1;
        for (const auto& run : m->GetModel()->GetLOREnhancedRuns(modelStart)) {
            if (run.unit > LOR_ENHANCED_MAX_UNIT) {
                break;
            }
            nlohmann::json u;
            u["unitId"] = run.unit;
            u["numOfPixels"] = run.pixels;
            u["lorStartPixel"] = run.startPixel;
            u["fppStartAddr"] = modelStart + run.modelPixel * 3;
            port["units"].push_back(u);
            channelCount = std::max(channelCount, modelStart - 1 + (run.modelPixel + run.pixels) * 3);
        }
    }
}

// Marks a co-other.json output xLights wrote for one of the controller's serial ports.
// FPP's own page rebuilds an output from its form when saved there, which drops the mark,
// so an output someone has set up or edited on the controller is never turned off.
#define XLIGHTS_MANAGED_KEY "xLightsManaged"
// The xLights port an output for a USB serial adapter was written for (see AdapterDevice).
#define XLIGHTS_PORT_KEY "xLightsPort"

// Merges the serial outputs xLights generated into the controller's co-other.json.  Given
// the devices the controller's ports drive, an output xLights wrote on one of them earlier
// and did not generate this time - its port has no models now - is turned off.
static bool mergeSerialInto(nlohmann::json &otherDmxData, nlohmann::json &otherOrigRoot, bool addDefaults,
                            const std::set<std::string>* portDevices = nullptr) {
    bool changed = false;
    if (portDevices != nullptr) {
        std::set<std::string> used;
        for (auto& o : otherDmxData["channelOutputs"]) {
            used.insert(GetJSONStringValue(o, "device"));
            o[XLIGHTS_MANAGED_KEY] = 1;
        }
        for (auto& o : otherOrigRoot["channelOutputs"]) {
            std::string const device = GetJSONStringValue(o, "device");
            bool const ours = portDevices->count(device) || portDevices->count(GetJSONStringValue(o, XLIGHTS_PORT_KEY));
            if (GetJSONIntValue(o, XLIGHTS_MANAGED_KEY) == 1 && ours && !used.count(device)) {
                changed |= UpdateJSONValue(o, "enabled", 0);
            }
        }
    }
    for (int x = 0; x < (int)otherDmxData["channelOutputs"].size(); x++) {
        std::string device = GetJSONStringValue(otherDmxData["channelOutputs"][x], "device");
        std::string type = GetJSONStringValue(otherDmxData["channelOutputs"][x], "type");
        bool found = false;
        for (int y = 0; y < (int)otherOrigRoot["channelOutputs"].size(); y++) {
            std::string origDevice = GetJSONStringValue(otherOrigRoot["channelOutputs"][y], "device");
            if (!device.empty() && !origDevice.empty() && origDevice == device) {
                //same device, see if type matches and update or disable
                std::string origType = GetJSONStringValue(otherOrigRoot["channelOutputs"][y], "type");
                if (!type.empty() && !origType.empty() && origType == type) {
                    //device and type the same, update values
                    found = true;
                    changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "description", GetJSONStringValue(otherDmxData["channelOutputs"][x], "description"));
                    changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "enabled", 1);
                    changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "startChannel", GetJSONIntValue(otherDmxData["channelOutputs"][x], "startChannel"));
                    changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "channelCount", GetJSONIntValue(otherDmxData["channelOutputs"][x], "channelCount"));
                    if (portDevices != nullptr) {
                        changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], XLIGHTS_MANAGED_KEY, 1);
                    }
                    if (otherDmxData["channelOutputs"][x].contains(XLIGHTS_PORT_KEY)) {
                        changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], XLIGHTS_PORT_KEY, GetJSONStringValue(otherDmxData["channelOutputs"][x], XLIGHTS_PORT_KEY));
                    }
                    if (type == "LOREnhanced") {
                        // The units and speed come from the models on the port,
                        // so they always follow the layout.
                        changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "speed", GetJSONIntValue(otherDmxData["channelOutputs"][x], "speed"));
                        if (otherOrigRoot["channelOutputs"][y]["units"] != otherDmxData["channelOutputs"][x]["units"]) {
                            otherOrigRoot["channelOutputs"][y]["units"] = otherDmxData["channelOutputs"][x]["units"];
                            changed = true;
                        }
                    }

                    if (!addDefaults) {
                        if (type == "Renard") {
                            changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "renardspeed", GetJSONIntValue(otherDmxData["channelOutputs"][x], "renardspeed"));
                            changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "renardparm", GetJSONStringValue(otherDmxData["channelOutputs"][x], "renardparm"));
                        } else if (type == "LOR") {
                            changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "firstControllerId", GetJSONIntValue(otherDmxData["channelOutputs"][x], "firstControllerId"));
                            changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "speed", GetJSONIntValue(otherDmxData["channelOutputs"][x], "speed"));
                        } else if (type == "GenricSerial") {
                            changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "speed", GetJSONIntValue(otherDmxData["channelOutputs"][x], "speed"));
                            changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "header", GetJSONStringValue(otherDmxData["channelOutputs"][x], "header"));
                            changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "footer", GetJSONStringValue(otherDmxData["channelOutputs"][x], "footer"));
                        }
                    }
                } else {
                    changed |= UpdateJSONValue(otherOrigRoot["channelOutputs"][y], "enabled", 0);
                }
            }
        }
        if (!found) {
            //add some defaults if needed
            if (addDefaults) {
                if (type == "Renard") {
                    otherDmxData["channelOutputs"][x]["renardparm"] = "8N1";
                    otherDmxData["channelOutputs"][x]["renardspeed"] = 57600;
                } else if (type == "LOR") {
                    otherDmxData["channelOutputs"][x]["firstControllerId"] = 1;
                    otherDmxData["channelOutputs"][x]["speed"] = 19200;
                } else if (type == "GenericSerial") {
                    otherDmxData["channelOutputs"][x]["header"] = "";
                    otherDmxData["channelOutputs"][x]["footer"] = "";
                    otherDmxData["channelOutputs"][x]["speed"] = 9600;
                }
            }
            otherOrigRoot["channelOutputs"].push_back(otherDmxData["channelOutputs"][x]);
            changed = true;
        }
    }
    return changed;
}
#endif

// USB serial adapters are numbered in the order the controller finds them, so ttyUSB0 can be
// a different adapter after a reboot.  An adapter port is written under a name that stays
// with the adapter (FPP's serial/by-id or by-path link), chosen the first time the port is
// uploaded: that of the adapter that is the port's tty at the time.  The output records the
// port it was written for, so later uploads keep that adapter however it is numbered.
// devices is FPP's /api/channel/output/serialDevices list, empty where FPP predates it.
static std::string AdapterDevice(const std::string& port, const std::string& type, nlohmann::json& origRoot, const nlohmann::json& devices) {
    std::string stable;
    std::set<std::string> names{ port };
    for (const auto& d : devices) {
        if (GetJSONStringValue(d, "device") == port) {
            stable = GetJSONStringValue(d, "stable");
            for (const char* k : { "stable", "byId", "byPath" }) {
                if (!GetJSONStringValue(d, k).empty()) {
                    names.insert(GetJSONStringValue(d, k));
                }
            }
        }
    }
    if (!origRoot.contains("channelOutputs") || !origRoot["channelOutputs"].is_array()) {
        return stable.empty() ? port : stable;
    }
    // written for this port before
    for (auto& o : origRoot["channelOutputs"]) {
        if (GetJSONStringValue(o, XLIGHTS_PORT_KEY) == port && !GetJSONStringValue(o, "device").empty()) {
            // under the tty itself, by an FPP that could not name the adapter: name it now
            if (GetJSONStringValue(o, "device") == port && !stable.empty()) {
                o["device"] = stable;
            }
            return GetJSONStringValue(o, "device");
        }
    }
    // written before ports were recorded, under the tty itself: move it to the adapter's name
    for (auto& o : origRoot["channelOutputs"]) {
        if (GetJSONIntValue(o, XLIGHTS_MANAGED_KEY) == 1 && GetJSONStringValue(o, "device") == port) {
            if (!stable.empty()) {
                o["device"] = stable;
            }
            o[XLIGHTS_PORT_KEY] = port;
            return GetJSONStringValue(o, "device");
        }
    }
    // set up on the controller under one of the adapter's names
    for (const auto& o : origRoot["channelOutputs"]) {
        if (GetJSONStringValue(o, "type") == type && names.count(GetJSONStringValue(o, "device"))) {
            return GetJSONStringValue(o, "device");
        }
    }
    return stable.empty() ? port : stable;
}

bool FPP::IsCompatible(const ControllerCaps *rules,
                       std::string &origVend, std::string &origMod, std::string origVar, const std::string &origId,
                       std::string& driver, bool& supportsV5Receivers) {
    if (origMod.empty()) {
        Controller::ConvertOldTypeToVendorModel(origId, origVend, origMod, origVar);
    }
    if (IsVersionAtLeast(7, 0)) {
        // we can verify that the ID actually can load a pinout
        bool found = false;
        nlohmann::json val;
        std::string id = rules->GetID();
        if (GetURLAsJSON("/api/cape/strings", val)) {
            for (int x = 0; x < (int)val.size(); x++) {
                if (val[x].get<std::string>() == id) {
                    found = true;
                }
            }
            //certain older capes may have versioned pin config files,
            //we'll need to check them
            if (!found) {
                id = rules->GetID() + "_v2";
                for (int x = 0; x < (int)val.size(); x++) {
                    if (val[x].get<std::string>() == id) {
                        found = true;
                    }
                }
            }
            if (!found) {
                id = rules->GetID() + "_v3";
                for (int x = 0; x < (int)val.size(); x++) {
                    if (val[x].get<std::string>() == id) {
                        found = true;
                    }
                }
            }
            if (!found) {
                id = rules->GetID() + "-v2";
                for (int x = 0; x < (int)val.size(); x++) {
                    if (val[x].get<std::string>() == id) {
                        found = true;
                    }
                }
            }
            if (!found) {
                id = rules->GetID() + "-v3";
                for (int x = 0; x < (int)val.size(); x++) {
                    if (val[x].get<std::string>() == id) {
                        found = true;
                    }
                }
            }
        }
        if (found) {
            nlohmann::json val;
            if (GetURLAsJSON("/api/cape/strings/" + id, val)) {
                // The board decides which string driver runs, not the model name: revisions
                // of one cape differ, and a cape that names no driver is one of the direct
                // drive boards FPP defaults to BBB48String for.  Writing anything else is
                // a config the driver cannot read, so take the cape's answer over ours and
                // say so if the variant the user picked disagrees.
                std::string const capeDriver = val.contains("driver") ? val["driver"].get<std::string>() : "BBB48String";
                if (!driver.empty() && driver != capeDriver && _ui) {
                    _ui->ShowMessage(ipAddress + " is running the " + capeDriver + " output but the configured variant "
                                         + rules->GetModel() + " " + rules->GetVariantName() + " expects " + driver
                                         + ".  It will be uploaded as " + capeDriver + " so it works, but the ports are being offered the protocols and smart receivers of the other board revision.  Select the variant matching this board.",
                                     "Controller Variant");
                }
                driver = capeDriver;
                if (val.contains("falconV5ListenerConfig")) {
                    supportsV5Receivers = true;
                }
            } else {
                found = false;
            }
        }
        if (!found) {
            std::string msg = "Could not detect a pinout for " + rules->GetID() + " for controller type " + rules->GetModel() + ".  Configuration will not work.  Verify controller type/model/variant.  Continue?";
            // Note: If _ui is null (headless mode), this check is skipped and we continue with the configuration
            if (_ui && !_ui->PromptYesNo(msg, "Confirm")) {
                return false;
            }
        }
    }
    if (origMod != "" && rules->GetModel() != origMod) {
        std::string msg = "Configured controller type " + rules->GetModel() + " for " + ipAddress + " is not compatible with type already configured: "
            + origMod + ".   Continue?";
        // Note: If _ui is null (headless mode), this check is skipped and we continue with the configuration
        if (_ui && !_ui->PromptYesNo(msg, "Confirm")) {
            return false;
        }
    }
    return true;
}

#ifndef DISCOVERYONLY
// FPP picks a panel matrix's driver from the entry's subType, and a controller can run
// several matrices at once with different drivers - a cape shifting out its own panels
// while ColorLight receivers hang off the network.  The model's protocol says which
// family the user meant, so a mismatch means the port numbers no longer line up with the
// controller and writing anyway would land a start channel on somebody else's matrix.
static bool PanelSubTypeMatchesProtocol(const std::string& protocol, const std::string& subType) {
    if (protocol == PROTOCOL_LED_PANEL_MATRIX_CAPE) {
        // a box is either a Pi or a Beagle, so the hat and cape drivers never coexist
        return subType == "BBShiftPanel" || subType == "BBBMatrix" ||
               subType == "LEDscapeMatrix" || subType == "RGBMatrix";
    }
    if (protocol == PROTOCOL_LED_PANEL_MATRIX_COLORLIGHT) {
        return subType == "ColorLight5a75";
    }
    // the generic protocol predates the split and binds to whatever is on that port
    return true;
}

bool FPP::UploadPanelOutputs(ModelManager* allmodels,
                             OutputManager* outputManager,
                             Controller* controller) {
    auto rules = ControllerCaps::GetControllerConfig(controller);
    if (rules == nullptr || !rules->SupportsLEDPanelMatrix()) {
        return false;
    }
    UDController cud(controller, outputManager, allmodels, false);
    bool fullcontrol = rules->SupportsFullxLightsControl() && controller->IsFullxLightsControl();

    // walk every matrix the controller could have, not just the ones xLights drives, so
    // one it no longer drives can be turned off rather than left running on stale channels
    const int maxPanel = std::max(cud.GetMaxLEDPanelMatrixPort(), rules->GetMaxLEDPanelMatrixPort());

    bool hasPanel = false;
    for (int port = 1; port <= maxPanel && !hasPanel; ++port) {
        if (cud.HasLEDPanelMatrixPort(port) && cud.GetControllerLEDPanelMatrixPort(port)->GetStartChannel() > 0) {
            hasPanel = true;
        }
    }
    if (!hasPanel && !fullcontrol) {
        return false;
    }

    nlohmann::json origJson;
    GetURLAsJSON("/api/channel/output/channelOutputsJSON", origJson, false);
    if (!origJson.contains("channelOutputs") || !origJson["channelOutputs"].is_array()) {
        return false;
    }

    // Port N means the matrix FPP's UI labels "Panel Matrix N".  Matching on position
    // instead would silently shift as soon as the ids are not 1..n - FPP hands a new
    // matrix the lowest free id, so deleting one leaves a gap that never closes up.
    std::map<int, int> matrixIdToIndex;
    for (int x = 0; x < (int)origJson["channelOutputs"].size(); x++) {
        const auto& co = origJson["channelOutputs"][x];
        if (GetJSONStringValue(co, "type") != "LEDPanelMatrix") {
            continue;
        }
        // FPP's UI writes this as a string; configs older than it have none at all
        int id = GetJSONIntValueFromString(co, "panelMatrixID", 0);
        if (id <= 0) {
            id = x + 1;
        }
        if (!matrixIdToIndex.emplace(id, x).second) {
            spdlog::warn("FPP Panel Outputs Upload: {} has more than one panel matrix claiming id {}; using the first.", ipAddress, id);
        }
    }

    bool changed = false;
    std::map<int, int> rngs;
    FillRanges(rngs);
    for (int port = 1; port <= maxPanel; ++port) {
        UDControllerPort* pp = cud.HasLEDPanelMatrixPort(port) ? cud.GetControllerLEDPanelMatrixPort(port) : nullptr;
        int32_t startChannel = pp == nullptr ? -1 : pp->GetStartChannel();

        auto it = matrixIdToIndex.find(port);
        if (it == matrixIdToIndex.end()) {
            if (startChannel > 0) {
                std::string msg = "Models are assigned to LED Panel Matrix port " + std::to_string(port) +
                                  " but " + ipAddress + " has no panel matrix " + std::to_string(port) +
                                  " configured. Add it on the controller's LED Panels page first.";
                spdlog::error("FPP Panel Outputs Upload: {}", msg);
                if (_ui) {
                    _ui->ShowMessage(msg, "LED Panel Matrix");
                }
            }
            continue;
        }
        auto& co = origJson["channelOutputs"][it->second];

        if (startChannel > 0) {
            std::string protocol;
            if (pp->GetFirstModel() != nullptr) {
                protocol = pp->GetFirstModel()->GetModel()->GetControllerProtocol();
            }
            std::string subType = GetJSONStringValue(co, "subType");
            if (!PanelSubTypeMatchesProtocol(protocol, subType)) {
                std::string msg = "LED Panel Matrix port " + std::to_string(port) + " is set to '" + protocol +
                                  "' but panel matrix " + std::to_string(port) + " on " + ipAddress +
                                  " is a '" + subType + "' matrix. Nothing was uploaded to it.";
                spdlog::error("FPP Panel Outputs Upload: {}", msg);
                if (_ui) {
                    _ui->ShowMessage(msg, "LED Panel Matrix");
                }
                continue;
            }
            changed |= UpdateJSONValue(co, "startChannel", startChannel);
            changed |= UpdateJSONValue(co, "enabled", 1);
            // record the range on every upload, not only when the start channel moved,
            // or a second upload of an unchanged config drops the panel's channels
            int channelCount = GetJSONIntValue(co, "channelCount");
            if (channelCount > 0) {
                AddRange(rngs, startChannel - 1, channelCount);
            }
        } else if (fullcontrol || pp != nullptr) {
            changed |= UpdateJSONValue(co, "enabled", 0);
        }
    }
    if (hasPanel) {
        SetNewRanges(rngs);
    }

    if (changed) {
        PostJSONToURL("/api/channel/output/channelOutputsJSON", origJson);
        SetRestartFlag();
    }
    return false;
}


bool FPP::UploadVirtualMatrixOutputs(ModelManager* allmodels,
                                     OutputManager* outputManager,
                                     Controller* controller) {
    auto rules = ControllerCaps::GetControllerConfig(controller);
    if (rules == nullptr) {
        return false;
    }
    std::string check;
    UDController cud(controller, outputManager, allmodels, false);
    bool fullcontrol = rules->SupportsFullxLightsControl() && controller->IsFullxLightsControl();
    bool changed = false;
    nlohmann::json origJson;
    if (fullcontrol || (rules->SupportsVirtualMatrix() && cud.GetMaxVirtualMatrixPort())) {
        GetURLAsJSON("/api/channel/output/co-other", origJson, false);
        if (fullcontrol) {
            for (int x = 0; x < (int)origJson["channelOutputs"].size(); x++) {
                if (GetJSONStringValue(origJson["channelOutputs"][x], "type") == "VirtualMatrix") {
                    origJson["channelOutputs"].erase(x);
                    x--;
                    changed = true;
                }
            }
        }
    }
    std::map<int, std::set<std::string>> models;
    if (rules->SupportsVirtualMatrix() && cud.GetMaxVirtualMatrixPort()) {
        std::map<int, int> rngs;
        FillRanges(rngs);
        for (int port = 0; port < cud.GetMaxVirtualMatrixPort(); port++) {
            int curOffset = 0;
            int countModels = cud.GetControllerVirtualMatrixPort(port+1)->GetModels().size();
            for (auto m : cud.GetControllerVirtualMatrixPort(port+1)->GetModels()) {
                int startChannel = m->GetStartChannel();
                std::string name = m->GetName();
                MatrixModel *mm = dynamic_cast<MatrixModel*>(m->GetModel());
                std::string layout;
                int w = -1;
                int h = -1;
                if (mm != nullptr) {
                    if (mm->isVerticalMatrix()) {
                        w = mm->GetNumStrings();
                        h = mm->NodesPerString();
                    } else {
                        w = mm->NodesPerString();
                        h = mm->GetNumStrings();
                    }
                    if (w != -1 && h != -1) {
                        layout = std::to_string(w) + "x" + std::to_string(h);
                    }
                }

                models[port].insert(name);
                bool found = false;
                for (int x = 0; x < (int)origJson["channelOutputs"].size(); x++) {
                    if (GetJSONStringValue(origJson["channelOutputs"][x], "type") == "VirtualMatrix"
                        && GetJSONStringValue(origJson["channelOutputs"][x], "description") == name) {
                        found = true;
                        changed |= UpdateJSONValue(origJson["channelOutputs"][x], "enabled", 1);
                        changed |= UpdateJSONValue(origJson["channelOutputs"][x], "startChannel", startChannel);
                        changed |= UpdateJSONValue(origJson["channelOutputs"][x], "channelCount", m->GetEndChannel() - startChannel + 1);
                        changed |= UpdateJSONValue(origJson["channelOutputs"][x], "width", w > 0 ? w : 64);
                        changed |= UpdateJSONValue(origJson["channelOutputs"][x], "height", h > 0 ? h : 32);
                        changed |= UpdateJSONValue(origJson["channelOutputs"][x], "layout", layout);
                        changed |= UpdateJSONValue(origJson["channelOutputs"][x], "yoff", curOffset);
                        curOffset += h > 0 ? h : 0;
                        if (countModels > 1) {
                            changed |= UpdateJSONValue(origJson["channelOutputs"][x], "scaling", "None");
                        } else {
                            changed |= UpdateJSONValue(origJson["channelOutputs"][x], "scaling", "Hardware");
                        }
                        AddRange(rngs, startChannel - 1, m->GetEndChannel() - startChannel + 1);
                    }
                }
                if (!found) {
                    nlohmann::json v;
                    v["enabled"] = 1;
                    v["type"] = std::string("VirtualMatrix");
                    v["startChannel"] = startChannel;
                    v["channelCount"] = m->GetEndChannel() - m->GetStartChannel() + 1;
                    v["width"] = w > 0 ? w : 64;
                    v["height"] = h > 0 ? h : 32;
                    v["layout"] = layout;
                    v["colorOrder"] = std::string("RGB");
                    v["invert"] = 0;
                    if (IsVersionAtLeast(8, 0)) {
                        v["device"] = fmt::format("HDMI-A-{}", port + 1); //hdmi ports are 1 based, not 0 like fb
                    } else {
                        v["device"] = fmt::format("fb{}", port);
                    }
                    v["xoff"] = 0;
                    v["description"] = name;
                    v["yoff"] = curOffset;
                    curOffset += h > 0 ? h : 0;
                    if (countModels > 1) {
                        v["scaling"] = std::string("None");
                    } else {
                        v["scaling"] = std::string("Hardware");
                    }
                    origJson["channelOutputs"].push_back(v);
                    AddRange(rngs, startChannel - 1, m->GetEndChannel() - startChannel + 1);
                    changed = true;
                }
                if (changed) {
                    SetNewRanges(rngs);
                }
            }
        }
    }
    if (!fullcontrol && changed) {
        //we need to disable the virtual matrices that are on the ports of the
        //models we uploaded or they will conflict and produce errors
        for (int x = 0; x < (int)origJson["channelOutputs"].size(); x++) {
            if (GetJSONStringValue(origJson["channelOutputs"][x], "type") == "VirtualMatrix") {
                std::string dev = GetJSONStringValue(origJson["channelOutputs"][x], "device");
                // "fbN" before FPP 8, "HDMI-A-N" (1 based) after
                int port = 0;
                if (StartsWith(dev, "HDMI-")) {
                    auto pos = dev.find_last_of('-');
                    port = (int)std::strtol(dev.c_str() + pos + 1, nullptr, 10) - 1;
                } else if (StartsWith(dev, "fb")) {
                    port = (int)std::strtol(dev.c_str() + 2, nullptr, 10);
                }
                if (models[port].find(GetJSONStringValue(origJson["channelOutputs"][x], "description")) == models[port].end()) {
                    UpdateJSONValue(origJson["channelOutputs"][x], "enabled", 0);
                }
            }
        }
    }
    if (changed) {
        PostJSONToURL("/api/channel/output/co-other", origJson);
        SetRestartFlag();
    }

    return false;
}

bool FPP::UploadSerialOutputs(ModelManager* allmodels,
                              OutputManager* outputManager,
                              Controller* c) {

    ControllerSerial *controller = dynamic_cast<ControllerSerial*>(c);
    if (controller == nullptr) {
        //non SerialControllers are handled in the UploadPixelOutputs method at this point
        return false;
    }
    auto rules = ControllerCaps::GetControllerConfig(controller);
    if (rules == nullptr) {
        return false;
    }

    int maxSerial = rules->GetMaxSerialPort();
    if (maxSerial == 0) {
        return false;
    }

    std::map<int, int> rngs;
    FillRanges(rngs);
    spdlog::debug("FPP Serial Outputs Upload: Uploading to {}", ipAddress);

    UDController cud(controller, outputManager, allmodels, false);
    if (cud.GetMaxSerialPort() == 0) {
        return false;
    }
    std::string check;
    cud.Check(rules, check);
    cud.Dump();

    nlohmann::json otherData;
    for (int sp = 1; sp <= rules->GetMaxSerialPort(); sp++) {
        nlohmann::json port;
        if (cud.HasSerialPort(sp) && SerialPortUsable(cud.GetControllerSerialPort(sp), controller)) {
            UDControllerPort* vport = cud.GetControllerSerialPort(sp);
            int sc = vport->GetStartChannel();
            port["startChannel"] = sc;
            int mx = vport->GetEndChannel() - sc + 1;
            std::string dev = controller->GetPort().substr(controller->GetPort().find(":") + 1);
            port["device"] = dev;
            port["enabled"] = 1;
            std::string tp = controller->GetProtocol();
            if (tp == "DMX" || tp == "dmx" || tp == OUTPUT_DMX) {
                port["type"] = std::string("DMX-Pro");
                if (mx < 16) {
                    //several controllers have issues if the DMX data stream has less than 16 channels
                    mx = 16;
                }
            } else if (tp == OUTPUT_OPENDMX) {
                port["type"] = std::string("DMX-Open");
                if (mx < 16) {
                    //several controllers have issues if the DMX data stream has less than 16 channels
                    mx = 16;
                }
            } else if (tp == OUTPUT_PIXELNET) {
                port["type"] = std::string("Pixelnet-Lynx");
                mx = 4096;
            } else if (tp == OUTPUT_OPENPIXELNET) {
                port["type"] = std::string("Pixelnet-Open");
                mx = 4096;
            } else if (tp == OUTPUT_LOR) {
                port["type"] = std::string("LOR");
                port["speed"] = controller->GetSpeed();
                port["firstControllerId"] = 1;
            } else if (tp == OUTPUT_RENARD) {
                port["type"] = std::string("Renard");
                port["speed"] = controller->GetSpeed();
                port["renardparm"] = "8N1";
            } else if (tp == OUTPUT_GENERICSERIAL) {
                port["type"] = std::string("GenericSerial");
                port["speed"] = controller->GetSpeed();
                port["header"] = controller->GetSaveablePreFix();
                port["footer"] = controller->GetSaveablePostFix();
            }
            std::string description = controller->GetDescription();
            if (description.empty()) {
                description = controller->GetName();
            }
            port["description"] = description;
            port["channelCount"] = mx;
            otherData["channelOutputs"].push_back(port);

            AddRange(rngs, sc - 1, mx);

            nlohmann::json otherOrigRoot = otherData;
            bool changed = true;
            if (GetURLAsJSON("/api/configfile/co-other.json", otherOrigRoot, false)) {
                changed = mergeSerialInto(otherData, otherOrigRoot, false);
            }
            if (changed) {
                PostJSONToURL("/api/configfile/co-other.json", otherOrigRoot);
                SetRestartFlag();
                SetNewRanges(rngs);
            }
        }
    }

    return false;
}

bool FPP::UploadPWMOutputs(ModelManager* allmodels,
                           OutputManager* outputManager,
                           Controller* controller) {
    auto rules = ControllerCaps::GetControllerConfig(controller);
    if (rules == nullptr) {
        return false;
    }
    int maxPort = rules->GetMaxPWMPort();
    if (maxPort <= 0) {
        return false;
    }
    if (!IsVersionAtLeast(8, 0)) {
        //PWM output requires FPP 8.0 or later
        return true;
    }
    bool hasPWM = false;
    if (!capeInfo.contains("id")) {
        GetURLAsJSON("/api/cape", capeInfo);
    }
    for (int x = 0; x < (int)capeInfo["provides"].size(); x++) {
        if (capeInfo["provides"][x].get<std::string>() == "pwm") {
            hasPWM = true;
        }
    }
    if (!hasPWM) {
        return true;
    }
    
    UDController cud(controller, outputManager, allmodels, false);
    if (cud.GetMaxPWMPort() == 0) {
        return false;
    }
    bool const fullcontrol = rules->SupportsFullxLightsControl() && controller->IsFullxLightsControl();

    std::map<int, int> rngs;
    FillRanges(rngs);
    bool changed = false;
    
    nlohmann::json root;
    int pca9685Index = -1;
    if (!fullcontrol && GetURLAsJSON("/api/configfile/co-pwm.json", root, false)) {
        if (root.contains("channelOutputs")) {
            for (int x = 0; x < (int)root["channelOutputs"].size(); x++) {
                if (root["channelOutputs"][x]["type"].get<std::string>() == "PCA9685") {
                    pca9685Index = x;
                    break;
                }
            }
        }
    }
    if (pca9685Index == -1) {
        changed = true;
        pca9685Index = 0;
        root["channelOutputs"] = nlohmann::json::array();
        root["channelOutputs"][pca9685Index]["type"] = std::string("PCA9685");
        root["channelOutputs"][pca9685Index]["subType"] = rules->GetID();
        root["channelOutputs"][pca9685Index]["enabled"] = 1;
        root["channelOutputs"][pca9685Index]["frequency"] = controller->GetExtraProperty("PWMFrequency", "50hz");
        root["channelOutputs"][pca9685Index]["startChannel"] = 0;
        root["channelOutputs"][pca9685Index]["channelCount"] = -1;
        root["channelOutputs"][pca9685Index]["outputs"] = nlohmann::json::array();
    }
    // make sure we have enough ports....
    while ((size_t)maxPort > root["channelOutputs"][pca9685Index]["outputs"].size()) {
        changed = true;
        nlohmann::json v;
        v["description"] = "";
        v["startChannel"] = 0;
        v["is16bit"] = 1;
        v["type"] = std::string("Servo");
        v["min"] = 1000;
        v["max"] = 2000;
        v["reverse"] = 0;
        v["zero"] = std::string("Hold");
        v["dataType"] = std::string("Scaled");
        root["channelOutputs"][pca9685Index]["outputs"].push_back(v);
    }
    for (int x = 0; x < maxPort; x++) {
        if (x < cud.GetMaxPWMPort()) {
            auto *p = cud.GetControllerPWMPort(x + 1);
            auto *m = p->GetFirstModel();
            auto &jv = root["channelOutputs"][pca9685Index]["outputs"][x];
            if (m) {
                const auto &props = m->GetPWMProperties();
                changed |= UpdateJSONValue(jv, "startChannel", m->GetStartChannel());
                std::string mname = m->GetName();
                changed |= UpdateJSONValue(jv, "description", mname + " - " + props.label);
                changed |= UpdateJSONValue(jv, "is16bit", m->GetStartChannel() != m->GetEndChannel() ? 1 : 0);
                if (props.type == 0) {
                    //LED
                    changed |= UpdateJSONValue(jv, "type", "LED");
                    changed |= UpdateJSONValue(jv, "brightness", props.brightness);
                    changed |= UpdateJSONFloatValue(jv, "gamma", props.gamma);
                } else {
                    //SERVO
                    changed |= UpdateJSONValue(jv, "type", "Servo");
                    changed |= UpdateJSONValue(jv, "min", props.minValue);
                    changed |= UpdateJSONValue(jv, "max", props.maxValue);
                    changed |= UpdateJSONValue(jv, "reverse", props.reverse ? 1 : 0);
                    changed |= UpdateJSONValue(jv, "zero", props.zeroBehavior);
                    changed |= UpdateJSONValue(jv, "dataType", props.dateType);
                }
            }
        }
    }
    
    if (changed) {
        PostJSONToURL("/api/configfile/co-pwm.json", root);
        SetRestartFlag();
        SetNewRanges(rngs);
    }
    return false;
}


// FPP spells its pixel protocols as we do bar one, but a model can be carrying an
// equivalent name - or one of the artificial group names - from wherever it was last
// plugged in, so route it through the cape's own list first.  An empty result means
// nothing on this cape can drive it and the port is left as FPP had it.
static std::string FPPPixelProtocol(const ControllerCaps* rules, const std::string& protocol) {
    std::string p = ChooseBestControllerPixel(rules->GetPixelProtocols(), Lower(protocol));
    if (p == "ws2811 slow") {
        return "ws2811slow";
    }
    return p;
}

// A cape that offers a choice of pixel protocol still cannot do every combination of
// them at once: the bit cell is latched per PRU rather than per port, and a couple of
// the protocols do not survive a smart receiver in the chain.  FPP takes such a config,
// warns, and drives the odd ones out as whatever it settled on - which reaches the user
// as strings that are dark or the wrong colour rather than as an error.  Say so first.
// Returns false to abandon the upload.
bool FPP::CheckPixelProtocols(const ControllerCaps* rules,
                              const std::string& driver,
                              const nlohmann::json& stringData,
                              const std::map<int, std::string>& portProtocols,
                              bool supportsV5Receivers,
                              bool supportsV4Receivers) {
    // Only the shift string driver takes its bit cell, idle level and bit width from the
    // config; the others have one compiled in.  Which of the two a cape runs is a
    // property of the board and not of the model name - a K16A-B is one or the other
    // depending on its revision - so this can only be decided against the controller in
    // front of us, which is what the capabilities file cannot do.
    bool const runtimeProtocols = driver == "BBShiftString";

    std::string issues;
    std::string first;
    int firstPort = 0;

    for (const auto& [prt, protocol] : portProtocols) {
        std::string const p = Lower(protocol);
        bool const isWs281xTiming = rules->ArePixelProtocolsCompatible("ws2811", protocol);
        bool const isInverted = p == "tm1814" || p == "tm1814a";
        bool const is16Bit = p == "ucs8903" || p == "ucs8904";

        if (!runtimeProtocols && (!isWs281xTiming || isInverted || is16Bit)) {
            issues += fmt::format("Port {} is set to {}, but this controller is running the {} output, which drives every port as a plain ws2811. The pixels will not decode what it sends.\n",
                                  prt, protocol, driver);
            continue;
        }

        if (first.empty()) {
            first = protocol;
            firstPort = prt;
        } else if (!rules->ArePixelProtocolsCompatible(first, protocol)) {
            issues += fmt::format("Port {} is set to {} but port {} is set to {}. Every port on this controller shares one bit timing so only one of them can work.\n",
                                  prt, protocol, firstPort, first);
        }

        ReceiverType receiverType = ReceiverType::Standard;
        if (stringData["outputs"][prt - 1].contains("differentialType")) {
            receiverType = DecodeReceiverType(stringData["outputs"][prt - 1]["differentialType"].get<int>(), supportsV5Receivers, supportsV4Receivers);
        }

        if (isInverted && (receiverType == ReceiverType::FalconV4 || receiverType == ReceiverType::FalconV5)) {
            issues += fmt::format("Port {} is set to {}, which drives an inverted line that a Falcon smart receiver cannot be configured through. The receivers on this block of 4 ports will be disabled.\n",
                                  prt, protocol);
        }
        if (is16Bit && (receiverType == ReceiverType::v1 || receiverType == ReceiverType::v2)) {
            issues += fmt::format("Port {} is set to {}, which is 16 bit. v1/v2 smart receivers cannot carry it and it will be sent as 8 bit.\n",
                                  prt, protocol);
        }
    }

    if (issues.empty()) {
        return true;
    }

    spdlog::warn("FPP Pixel Outputs Upload: {} pixel protocol problems:\n{}", ipAddress, issues);
    // Note: If _ui is null (headless mode), this check is skipped and we continue with the configuration
    return _ui == nullptr ||
           _ui->PromptYesNo("The pixel protocols configured for " + ipAddress + " will not all work:\n\n" + issues + "\nUpload anyway?", "Confirm");
}

bool FPP::UploadPixelOutputs(ModelManager* allmodels,
                             OutputManager* outputManager,
                             Controller* controller) {
    int maxString = 1;
    auto rules = ControllerCaps::GetControllerConfig(controller);
    if (rules == nullptr) {
        return false;
    }

    maxString = rules->GetMaxPixelPort();
    if (maxString == 0) {
        return false;
    }

    std::map<int, int> rngs;
    FillRanges(rngs);
    spdlog::debug("FPP Pixel Outputs Upload: Uploading to {}", ipAddress);

    UDController cud(controller, outputManager, allmodels, false);

    if (cud.GetMaxPixelPort() == 0 && cud.GetMaxSerialPort() == 0) {
        return false;
    }
    std::string fppFileName = rules->GetCustomPropertyByPath("fppStringFileName");
    if (fppFileName.empty()) {
        fppFileName = "co-bbbStrings";
    }
    std::string check;
    cud.Check(rules, check);
    cud.Dump();

    nlohmann::json origJson;
    GetURLAsJSON("/api/channel/output/" + fppFileName, origJson, false);
    spdlog::debug("Original JSON");
    DumpJSON(origJson);

    bool fullcontrol = rules->SupportsFullxLightsControl() && controller->IsFullxLightsControl();
    int defaultBrightness = controller->GetDefaultBrightnessUnderFullControl() + 2;
    // round to nearest 5
    defaultBrightness -= defaultBrightness % 5;
    if (defaultBrightness == 0) {
        defaultBrightness = 100;
    }

    float defaultGamma = controller->GetDefaultGammaUnderFullControl();

    std::string pinout = "1.x";
    std::map<std::string, nlohmann::json> origStrings;
    std::string origSubType;
    if (origJson["channelOutputs"].is_array()) {
        for (int x = 0; x < (int)origJson["channelOutputs"].size(); x++) {
            nlohmann::json &f = origJson["channelOutputs"][x];
            if (f.contains("pinoutVersion")) {
                pinout = f["pinoutVersion"].get<std::string>();
            }
            if (pinout.empty()) {
                pinout = "1.x";
            }
            if (f.contains("subType")) {
                origSubType = (f["subType"].get<std::string>());
            }
            if (!fullcontrol) {
                for (int o = 0; o < (int)f["outputs"].size(); o++) {
                    if (f["outputs"][o].contains("virtualStrings")) {
                        for (int vs = 0; vs < (int)f["outputs"][o]["virtualStrings"].size(); vs++) {
                            nlohmann::json val = f["outputs"][o]["virtualStrings"][vs];
                            if (val["description"].get<std::string>() != "") {
                                origStrings[val["description"].get<std::string>()] = val;
                            }
                        }
                    }
                }
            }
        }
    }
    int maxport = 0;

    nlohmann::json stringData;
    stringData["enabled"] = 1;
    stringData["startChannel"] = 1;
    stringData["channelCount"] = -1;

    maxport = cud.GetMaxPixelPort(); // 1 based

    std::string fppDriver = rules->GetCustomPropertyByPath("fppStringDriverType");
    bool supportsV5Receivers{false};
    if (fppFileName == "co-bbbStrings") {
        if (!IsCompatible(rules, controllerVendor, controllerModel, controllerVariant, origSubType, fppDriver, supportsV5Receivers)) {
            return true;
        }
        if (fppDriver.empty()) {
            fppDriver = "BBB48String";
        }
        stringData["type"] = fppDriver;
        stringData["subType"] = rules->GetID();
        stringData["pinoutVersion"] = pinout;
    } else {
        if (fppDriver.empty()) {
            fppDriver = "RPIWS281X";
        }
        stringData["type"] = fppDriver;
        stringData["subType"] = rules->GetID();
        stringData["pinoutVersion"] = pinout;
    }

    // Falcon v4 receivers only ever get sent their config packet, so any cape FPP shifts
    // out itself can drive them - no PRU listener needed, unlike v5.  Older FPP decodes
    // the differentialType we would write for them as a v5 chain of the wrong length.
    bool const supportsV4Receivers = IsVersionAtLeast(10, 0) &&
                                     (fppDriver == "BBShiftString" || fppDriver == "BBB48String");

    if (maxport > rules->GetMaxPixelPort()) {
        maxport = rules->GetMaxPixelPort();
    }
    stringData["outputCount"] = maxport;

    for (int x = 0; x < rules->GetMaxPixelPort(); x++) {
        nlohmann::json port;
        port["portNumber"] = x;

        stringData["outputs"].push_back(port);
    }

    // xLights protocol per port, for the checks below; the JSON gets FPP's spelling
    std::map<int, std::string> portProtocols;

    for (int pp = 1; pp <= rules->GetMaxPixelPort(); pp++) {
        if (cud.HasPixelPort(pp)) {
            UDControllerPort* port = cud.GetControllerPixelPort(pp);
            port->CreateVirtualStrings(false, false);

            std::string fppProtocol = FPPPixelProtocol(rules, port->GetProtocol());
            if (!fppProtocol.empty()) {
                stringData["outputs"][pp - 1]["protocol"] = fppProtocol;
                portProtocols[pp] = port->GetProtocol();
            }

            for (const auto& pvs : port->GetVirtualStrings()) {
                nlohmann::json vs;
                if (pvs->_isDummy) {
                    vs["description"] = std::string("");
                    vs["startChannel"] = 0;
                    vs["pixelCount"] = 0;
                } else {
                    vs["description"] = pvs->_description;
                    vs["startChannel"] = pvs->_startChannel - 1; // we need 0 based
                    vs["pixelCount"] = pvs->Channels() / pvs->_channelsPerPixel;

                    AddRange(rngs, pvs->_startChannel - 1, pvs->Channels());
                }

                if (!pvs->_isDummy && (origStrings.find(vs["description"].get<std::string>()) != origStrings.end())) {
                    nlohmann::json &vo = origStrings[vs["description"].get<std::string>()];
                    vs["groupCount"] = vo["groupCount"];
                    vs["reverse"] = vo["reverse"];
                    vs["colorOrder"] = vo["colorOrder"];
                    vs["nullNodes"] = vo["nullNodes"];
                    vs["endNulls"] = vo.contains("endNulls") ? vo["endNulls"].get<int>() : 0;
                    vs["zigZag"] = vo["zigZag"];
                    vs["brightness"] = vo["brightness"];
                    vs["gamma"] = vo["gamma"];
                } else {
                    vs["groupCount"] = 0;
                    vs["reverse"] = 0;
                    if (pvs->_channelsPerPixel == 4) {
                        vs["colorOrder"] = std::string("RGBW");
                    } else if (pvs->_channelsPerPixel == 1) {
                        vs["colorOrder"] = std::string("W");
                    } else {
                        vs["colorOrder"] = std::string("RGB");
                    }
                    vs["nullNodes"] = 0;
                    vs["endNulls"] = 0;
                    vs["zigZag"] = 0; // If we zigzag in xLights, we don't do it in the controller, if we need it in the controller, we don't know about it here
                    vs["brightness"] = defaultBrightness;
                    vs["gamma"] = fmt::format("{:.1f}", defaultGamma);
                }
                if (pvs->_reverseSet) {
                    vs["reverse"] = pvs->_reverse == "Reverse" ? 1 : 0;
                }
                if (pvs->_gammaSet) {
                    char buf[16];
                    snprintf(buf, sizeof(buf), "%g", pvs->_gamma);
                    std::string gam = buf;
                    vs["gamma"] = gam;
                }
                if (pvs->_brightnessSet) {
                    // round to nearest 5
                    int i = pvs->_brightness + 2;
                    i -= i % 5;
                    vs["brightness"] = i;
                }
                if (pvs->_startNullPixelsSet) {
                    vs["nullNodes"] = pvs->_startNullPixels;
                }
                if (pvs->_endNullPixelsSet) {
                    vs["endNulls"] = pvs->_endNullPixels;
                }
                if (pvs->_colourOrderSet) {
                    vs["colorOrder"] = pvs->_colourOrder;
                }
                if (pvs->_channelsPerPixel == 1) {
                    vs["colorOrder"] = std::string("W");
                }
                if (pvs->_groupCountSet) {
                    vs["groupCount"] = pvs->_groupCount;
                }
                if (vs["groupCount"].get<int>() > 1) {
                    //if the group count is >1, we need to adjust the number of pixels
                    vs["pixelCount"] = vs["pixelCount"].get<int>() * vs["groupCount"].get<int>();
                }
                if (pvs->_zigZagSet) {
                    vs["zigZag"] = pvs->_zigZag;
                }
                std::string vsname = "virtualStrings";
                if (pvs->_smartRemote == 2) {
                    vsname += "B";
                } else if (pvs->_smartRemote == 3) {
                    vsname += "C";
                } else if (pvs->_smartRemote == 4) {
                    vsname += "D";
                } else if (pvs->_smartRemote == 5) {
                    vsname += "E";
                } else if (pvs->_smartRemote == 6) {
                    vsname += "F";
                }
                if (pvs->_smartRemote >= 1) {
                    auto const diff_type = DecodeReceiverType(pvs->_smartRemoteType, supportsV5Receivers, supportsV4Receivers);
                    if (diff_type == ReceiverType::FalconV4) {
                        stringData["outputs"][port->GetPort() - 1]["differentialType"] = 16;
                    } else if (diff_type == ReceiverType::FalconV5) {
                        stringData["outputs"][port->GetPort() - 1]["differentialType"] = 10;
                    } else if(diff_type == ReceiverType::v2) {
                        stringData["outputs"][port->GetPort() - 1]["differentialType"] = 4;
                    } else {
                        stringData["outputs"][port->GetPort() - 1]["differentialType"] = 1;
                    }
                }

                stringData["outputs"][port->GetPort() - 1][vsname].push_back(vs);
            }
        }
    }

    for (int x = 0; x < rules->GetMaxPixelPort(); x++) {
        if (!stringData["outputs"][x].contains("virtualStrings")
            || stringData["outputs"][x]["virtualStrings"].is_null()
            || stringData["outputs"][x]["virtualStrings"].size() == 0) {
            nlohmann::json vs;
            vs["description"] = std::string("");
            vs["startChannel"] = 0;
            vs["pixelCount"] = 0;
            vs["groupCount"] = 0;
            vs["reverse"] = 0;
            vs["colorOrder"] = std::string("RGB");
            vs["nullNodes"] = 0;
            vs["endNulls"] = 0;
            vs["zigZag"] = 0;
            vs["brightness"] = defaultBrightness;
            vs["gamma"] = fmt::format("{:.1f}", defaultGamma);
            stringData["outputs"][x]["virtualStrings"].push_back(vs);
        }
        if ((x & 0x3) == 0) {
            //need to check the group of 4 to see if we need a smartRemote or not
            int remoteType = 0;
            ReceiverType receiverType{ ReceiverType::Standard };
            for (int z = 0; z < 4; z++) {
                if ((x + z) < maxport) {
                    if (stringData["outputs"][x + z].contains("virtualStringsF")) {
                        remoteType = std::max(remoteType, 6);
                    } else if (stringData["outputs"][x + z].contains("virtualStringsE")) {
                        remoteType = std::max(remoteType, 5);
                    } else if (stringData["outputs"][x + z].contains("virtualStringsD")) {
                        remoteType = std::max(remoteType, 4);
                    } else if (stringData["outputs"][x + z].contains("virtualStringsC")) {
                        remoteType = std::max(remoteType, 3);
                    } else if (stringData["outputs"][x + z].contains("virtualStringsB")) {
                        remoteType = std::max(remoteType, 2);
                    } else if (stringData["outputs"][x + z].contains("differentialType")) {
                        remoteType = std::max(remoteType, 1);
                    }
                    if (stringData["outputs"][x + z].contains("differentialType")) {
                        receiverType = DecodeReceiverType(stringData["outputs"][x + z]["differentialType"].get<int>(), supportsV5Receivers, supportsV4Receivers);
                    }
                }
            }
            if (ReceiverType::FalconV4 == receiverType) {
                remoteType += 15;
            } else if (ReceiverType::FalconV5 == receiverType) {
                remoteType += 9;
            } else if (ReceiverType::v2 == receiverType) {
                remoteType += 3;
            }
            if (remoteType) {
                for (int z = 0; z < 4; z++) {
                    if ((x + z) < maxport) {
                        stringData["outputs"][x+z]["differentialType"] = remoteType;
                    }
                }
            }
        }
    }

    if (!CheckPixelProtocols(rules, fppDriver, stringData, portProtocols, supportsV5Receivers, supportsV4Receivers)) {
        return true;
    }

    auto expansionPorts = GetExpansionPorts(rules);
    for (int x = 0; x <= rules->GetMaxPixelPort(); x++) {
        if (expansionPorts.find(x+1) != expansionPorts.end()) {
            if (x == rules->GetMaxPixelPort()) {
                nlohmann::json port;
                port["portNumber"] = x;
                port["expansionType"] = expansionPorts.find(x+1)->second;
                stringData["outputs"].push_back(port);
            } else {
                int count = expansionPorts.find(x+1)->second;
                int expansionType = 0;
                for (int p = 0; p < count; p++) {
                    if (stringData["outputs"][x + p].contains("differentialType") && stringData["outputs"][x + p]["differentialType"].get<int>()) {
                        expansionType = 1;
                    }
                }
                stringData["outputs"][x]["expansionType"] = expansionType;
            }
        }
    }

    // The cape's own ports share one BBBSerial output, so its mode and size come from them
    // alone, never from an adapter plugged into the controller.
    bool isDMX = true;
    int maxChan = 0;
    bool hasSerial = false;
    for (int sp = 1; sp <= std::min(cud.GetMaxSerialPort(), rules->GetMaxSerialPort()); sp++) {
        if (cud.HasSerialPort(sp) && cud.GetControllerSerialPort(sp)->SerialStartIsOnController(controller)) {
            UDControllerPort* port = cud.GetControllerSerialPort(sp);
            isDMX &= ((port->GetProtocol() == "DMX") || (port->GetProtocol() == "dmx") || (port->GetProtocol() == "DMX-Open"));

            //int dmxOffset = 1;
            //UDControllerPortModel* m = port->GetFirstModel();
            //if (m != nullptr) {
            //    dmxOffset = m->GetDMXChannelOffset();
            //    if (dmxOffset < 1) dmxOffset = 1; // a value less than 1 makes no sense
            //}
            int sc = port->GetStartChannel();
            int mx = port->GetEndChannel() - sc + 1;
            maxChan = std::max(mx, maxChan);
        }
    }

    nlohmann::json bbbDmxData;
    bool hasBBBDmx = false;
    nlohmann::json otherDmxData = nlohmann::json::object();
    otherDmxData["channelOutputs"] = nlohmann::json::array();
    // every device a port of this controller drives, so an output left on one that no
    // longer has models can be turned off
    std::set<std::string> otherDevices;
    std::vector<int> serialPorts;
    for (int sp = 1; sp <= rules->GetMaxSerialPort(); sp++) {
        serialPorts.push_back(sp);
    }
    bool adaptersUsed = false;
    for (int sp : rules->GetExtraSerialPorts()) {
        serialPorts.push_back(sp);
        adaptersUsed |= cud.HasSerialPort(sp) && cud.GetControllerSerialPort(sp)->GetModels().size() > 0;
    }
    // what the controller has now, which adapter ports are matched against
    nlohmann::json otherOrigRoot;
    bool const haveOtherOrig = GetURLAsJSON("/api/configfile/co-other.json", otherOrigRoot, false);
    nlohmann::json const otherFetched = otherOrigRoot; // AdapterDevice can rename an output in it
    nlohmann::json serialDevices = nlohmann::json::array();
    if (adaptersUsed) {
        nlohmann::json val;
        if (GetURLAsJSON("/api/channel/output/serialDevices", val, false) && val.contains("devices") && val["devices"].is_array()) {
            serialDevices = val["devices"];
        }
    }
    // device -> the adapter port that has it.  A port with models written for an adapter
    // before keeps it, ahead of a port that would take it from today's numbering.
    std::map<std::string, std::string> adapterOwner;
    if (haveOtherOrig && otherOrigRoot.contains("channelOutputs") && otherOrigRoot["channelOutputs"].is_array()) {
        for (int sp : rules->GetExtraSerialPorts()) {
            if (cud.HasSerialPort(sp) && cud.GetControllerSerialPort(sp)->GetModels().size() > 0) {
                for (const auto& o : otherOrigRoot["channelOutputs"]) {
                    if (GetJSONStringValue(o, XLIGHTS_PORT_KEY) == rules->GetSerialPortDevice(sp)) {
                        adapterOwner.emplace(GetJSONStringValue(o, "device"), rules->GetSerialPortDevice(sp));
                        break;
                    }
                }
            }
        }
    }
    for (int sp : serialPorts) {
        nlohmann::json port;
        std::string portType = rules->GetSerialPortDevice(sp);
        if (portType.empty()) {
            portType = "BBBSerial";
        }
        if (portType != "BBBSerial") {
            otherDevices.insert(portType);
        }
        if (cud.HasSerialPort(sp) && cud.GetControllerSerialPort(sp)->GetModels().size() > 0 && SerialPortUsable(cud.GetControllerSerialPort(sp), controller)) {
            UDControllerPort* vport = cud.GetControllerSerialPort(sp);
            //int dmxOffset = 1;
            //UDControllerPortModel* m = vport->GetFirstModel();
            //if (m != nullptr) {
            //    dmxOffset = m->GetDMXChannelOffset();
            //    if (dmxOffset < 1) dmxOffset = 1; // a value less than 1 makes no sense
            //}
            int sc = vport->GetStartChannel();
            port["startChannel"] = sc;
            if (portType == "BBBSerial") {
                port["channelCount"] = isDMX ? (maxChan < 16 ? 16 : maxChan) : 4096;
                port["outputNumber"] = (sp - 1);
                port["outputType"] = isDMX ? ("DMX") : ("Pixelnet");
                bbbDmxData["outputs"].push_back(port);
                AddRange(rngs, sc - 1, isDMX ? (maxChan < 16 ? 16 : maxChan) : 4096);
                hasBBBDmx = true;
                hasSerial = true;
            } else {
                int mx = vport->GetEndChannel() - sc + 1;
                std::string tp = vport->GetProtocol();
                if (tp == "DMX" || tp == "dmx") {
                    tp = "DMX-Open";
                } else if (tp == "PIXELNET" || tp == "pixelnet") {
                    tp = "Pixelnet-Open";
                } else if (IsLOREnhancedProtocol(tp)) {
                    tp = "LOREnhanced";
                }
                std::string device = portType;
                if (rules->IsExtraSerialPort(sp)) {
                    device = AdapterDevice(portType, tp, otherOrigRoot, serialDevices);
                    auto const owner = adapterOwner.find(device);
                    if (owner != adapterOwner.end() && owner->second != portType) {
                        // the numbering changed since the other port was set up, and this
                        // port's tty is now the adapter that one was written for
                        std::string const msg = "The serial adapters on " + ipAddress + " have been renumbered: " + portType + " is now the adapter " + owner->second + " was set up on (" + device + "), so the models on " + portType + " were not uploaded. Move them to another adapter port.";
                        spdlog::warn(msg);
                        if (_ui) {
                            _ui->ShowMessage(msg, "Serial Adapter");
                        }
                        continue;
                    }
                    adapterOwner[device] = portType;
                    port[XLIGHTS_PORT_KEY] = portType;
                }
                port["device"] = device;
                port["enabled"] = 1;
                if (tp == "LOREnhanced") {
                    AddLOREnhancedUnits(port, vport, sc, mx);
                } else if (mx < 16) {
                    //several controllers have issues if the DMX data stream has less than 16 channels
                    mx = 16;
                }
                port["channelCount"] = mx;
                port["type"] = tp;
                port["description"] = ("");
                otherDmxData["channelOutputs"].push_back(port);
                // so a sparse sequence carries the port's channels
                AddRange(rngs, sc - 1, mx);
            }

        } else if (portType == "BBBSerial") {
            hasBBBDmx = true;
            port["startChannel"] = 0;
            port["channelCount"] = 0;
            port["outputNumber"] = (sp - 1);
            port["outputType"] = isDMX ? ("DMX") : ("Pixelnet");
            bbbDmxData["outputs"].push_back(port);
        }
    }
    if (hasBBBDmx) {
        bbbDmxData["channelCount"] = isDMX ? (maxChan < 16 ? 16 : maxChan) : 4096;
    }
    // let the string handling know if it's safe to use the other PRU
    // or if the serial out will need it
    stringData["serialInUse"] = hasSerial;

    nlohmann::json root;
    root["channelOutputs"].push_back(stringData);
    if (hasBBBDmx) {
        // an unused cape serial output stays off
        bbbDmxData["enabled"] = maxChan == 0 ? 0 : 1;
        bbbDmxData["startChannel"] = 1;
        bbbDmxData["type"] = ("BBBSerial");
        bbbDmxData["subType"] = maxChan == 0 ? "off" : (isDMX ? "DMX" : "PixelNet");
        bbbDmxData["device"] = (rules->GetID());
        bbbDmxData["pinoutVersion"] = pinout;
        root["channelOutputs"].push_back(bbbDmxData);
    }
    if (!otherDevices.empty()) {
        bool changed = !otherDmxData["channelOutputs"].empty();
        if (haveOtherOrig) {
            changed = mergeSerialInto(otherDmxData, otherOrigRoot, true, &otherDevices);
            changed |= otherOrigRoot != otherFetched;
        } else {
            otherOrigRoot = otherDmxData;
        }
        if (changed) {
            PostJSONToURL("/api/configfile/co-other.json", otherOrigRoot);
            SetRestartFlag();
        }
    }

    spdlog::debug("New JSON");
    DumpJSON(root);

    if (origJson != (root)) {
        spdlog::debug("Uploading New JSON");
        PostJSONToURL("/api/channel/output/" + fppFileName, root);
        SetRestartFlag();
    } else {
        spdlog::debug("Skipping JSON upload as it has not changed.");
    }
    SetNewRanges(rngs);
    return false;
}

bool FPP::UploadControllerProxies(OutputManager* outputManager)
{
    if(IsVersionAtLeast(8, 0)) {
        auto currentProxies = GetProxies();
        for (const auto& it : outputManager->GetControllers()) {
            auto c = dynamic_cast<ControllerEthernet*>(it);
            if (c != nullptr) {
                std::string proxy_ip = ip_utils::ResolveIP(c->GetFPPProxy());
                if (ipAddress.compare(proxy_ip) == 0) {
                    auto const& controller_ip = c->GetIP();
                    auto const& controller_name = c->GetName();
                    if (std::find_if(currentProxies.begin(), currentProxies.end(),
                        [controller_ip](auto const& pro) { return get<0>(pro) == controller_ip; }) == currentProxies.end()) {
                        currentProxies.emplace_back(controller_ip, controller_name);
                    }
                }
            }
        }

        nlohmann::json proxies;
        for (const auto& [ip, description] : currentProxies) {
            nlohmann::json proxy;
            proxy["host"] = ip;
            proxy["description"] = description;
            proxies.push_back(proxy);
        }

        PostJSONToURL("/api/proxies", proxies);
    } else {
        auto currentProxies = GetProxyList();
        std::vector<std::string> newProxies;

        for (const auto& it : outputManager->GetControllers()) {
            auto c = dynamic_cast<ControllerEthernet*>(it);
            if (c != nullptr) {
                std::string proxy_ip = ip_utils::ResolveIP(c->GetFPPProxy());
                if (ipAddress.compare(proxy_ip) == 0) {
                    auto controllerip = c->GetIP();
                    if (std::find(currentProxies.begin(), currentProxies.end(), controllerip) == currentProxies.end()) {
                        newProxies.push_back(controllerip);
                        currentProxies.push_back(controllerip);
                    }
                }
            }
        }

        for (const auto& nprox : newProxies) {
            PostToURL("/api/proxies/" + nprox, "", "text/plain");
        }
    }
    return false;
}
#endif

static void ProcessFPPSysinfo(Discovery &discovery, const std::string &ip, const std::string &proxyIp, const std::string &sysInfo);
static void AddSystemInfoCurl(Discovery &discovery, const std::string &address, bool add404Fallback, int attempt = 0);

static bool resolvableHostname(const std::string &hn, const std::string &ip) {
    if (ip_utils::IsValidHostname(hn)) {
        return ip == ip_utils::ResolveIP(hn);
    }
    return false;
}
static void setRangesToChannelCount(DiscoveredData *inst) {
    int min = 9999999; int max = 0;
    if (inst->ranges != "") {
        auto const r1 = Split(inst->ranges, ',');
        for (auto const& a : r1) {
            auto const r = Split(a, '-');
            int start = (int)std::strtol(r[0].c_str(), nullptr, 10);
            int len = 4; //at least 4
            if (r.size() == 2) {
                len = (int)std::strtol(r[1].c_str(), nullptr, 10) - start + 1;
            }
            min = std::min(min, start);
            max = std::max(max, start + len - 1);
        }
    }
    int count = max - min + 1;
    if (count < 512) {
        count = 512;
    }

    // This will create universes if E131 or just set DDP
    std::list<Model*> models;
    inst->controller->SetChannelSize(count, models, 512);
}

static void SetControllerType(DiscoveredData *inst) {
    if (inst->pixelControllerType != "") {
        std::string const origVariant = inst->variant;
        std::string v, m, var;
        Controller::ConvertOldTypeToVendorModel(inst->pixelControllerType, v, m, var);
        if (v != "") {
            inst->SetVendor(v);
        }
        if (m != "") {
            inst->SetModel(m);
        }
        if (var != "") {
            inst->SetVariant(var);
        }
        // Where board revisions of one cape are separate variants they all report the same
        // model name, so the name alone lands on whichever is listed first.  The version
        // the cape reports is what tells them apart - and if what was already configured
        // is a variant of the right revision, keep it: it may be the expansion one.
        std::string const capeVersion = inst->extraData.is_object() && inst->extraData.contains("capeVersion")
                                            ? inst->extraData["capeVersion"].get<std::string>()
                                            : std::string();
        if (!capeVersion.empty()) {
            ControllerCaps* orig = ControllerCaps::GetControllerConfig(inst->vendor, inst->model, origVariant);
            if (orig != nullptr && orig->GetID() == inst->pixelControllerType && orig->MatchesFPPCapeVersion(capeVersion)) {
                inst->SetVariant(orig->GetVariantName());
            } else {
                ControllerCaps* byVersion = ControllerCaps::GetControllerConfigByIDAndCapeVersion(inst->pixelControllerType, capeVersion);
                if (byVersion != nullptr) {
                    inst->SetVariant(byVersion->GetVariantName());
                }
            }
        }
        ControllerCaps *caps = inst->controller->GetControllerCaps();
        if (caps != nullptr && caps->SupportsAutoLayout()) {
            inst->controller->SetAutoLayout(true);
            inst->controller->SetAutoSize(true, nullptr);
        }
        if (caps != nullptr && caps->SupportsAutoUpload()) {
            inst->controller->SetAutoUpload(true);
        }
    }
}
static void CreateController(Discovery &discovery, DiscoveredData *inst) {
    bool created = false;
    if (inst->controller == nullptr) {
        inst->controller = new ControllerEthernet(discovery.GetOutputManager(), false);
        if (resolvableHostname(inst->ip, inst->hostname)) {
            inst->controller->SetIP(inst->hostname);
        } else {
            inst->controller->SetIP(inst->ip);
        }
        if (inst->hostname != "") {
            inst->controller->SetName(inst->hostname);
        }
        created = true;
    }
    if (inst->typeId > 0 && inst->typeId < 0x80) {
        if (inst->controller->GetProtocol() != OUTPUT_DDP) {
            inst->controller->SetProtocol(OUTPUT_DDP);
        }
        SetControllerType(inst);
    } else if (inst->typeId == 0xC2 || inst->typeId == 0xC3) {
        if (inst->controller->GetProtocol() != OUTPUT_DDP) {
            inst->controller->SetProtocol(OUTPUT_DDP);
        }
        inst->controller->SetVendor("ForkInEye");
        inst->controller->SetModel(inst->typeId == 0xC2 ? "ESPixelStickV3" : "ESPixelStickV4");
        inst->controller->SetVariant(inst->platformModel);

        dynamic_cast<DDPOutput*>(inst->controller->GetOutputs().front())->SetKeepChannelNumber(false);
        inst->pixelControllerType = inst->platformModel;
        SetControllerType(inst);
    } else if (inst->typeId >= 0xA0 && inst->typeId <= 0xAF) {
        //Experience Lights
        if (inst->controller->GetProtocol() != OUTPUT_DDP) {
            inst->controller->SetProtocol(OUTPUT_DDP);
        }
        inst->pixelControllerType = inst->platformModel;
        SetControllerType(inst);
    } else if (inst->typeId >= 0x80 && inst->typeId <= 0x8F) {
        //falcon range
        if (created) {
            if (inst->mode == "bridge") {
                inst->controller->SetProtocol(OUTPUT_E131);
            } else {
                inst->controller->SetProtocol(OUTPUT_DDP);
            }
            inst->SetVendor("Falcon");
            inst->SetModel(AfterLast(inst->platformModel, ' '));
            inst->controller->SetAutoLayout(true);
            inst->controller->SetAutoSize(true, nullptr);
        }
    }
    setRangesToChannelCount(inst);
}

static void ProcessFPPSystems(Discovery &discovery, const std::string &systemsString) {
    nlohmann::json origJson;

    try {
        origJson = nlohmann::json::parse(systemsString, nullptr, false);
    } catch (...) {
        origJson = nlohmann::json::value_t::discarded;
    }
    if (origJson.is_discarded()) {
        return;
    }
    
    std::string IPKey = "IP";
    std::string PlatformKey = "Platform";
    std::string HostNameKey = "HostName";
    std::string ModeStringKey = "fppMode";
    if (origJson.contains("systems")) {
        IPKey = "address";
        PlatformKey = "type";
        HostNameKey = "hostname";
        ModeStringKey = "fppModeString";
    }
    nlohmann::json systems = origJson.contains("systems") ? origJson["systems"] : origJson;

    for (int x = 0; x < (int)systems.size(); x++) {
        nlohmann::json &system = systems[x];
        std::string address = GetJSONStringValue(system, IPKey);
        std::string hostName = system[HostNameKey].is_null() ? "" : GetJSONStringValue(system, HostNameKey);
        std::string uuid = system.contains("uuid") ? GetJSONStringValue(system, "uuid") : GetJSONStringValue(system, "UUID");
        
        //spdlog::info("Processing ip: {}   host: {}    uuid: {}", address.c_str(), hostName.c_str(), uuid.c_str());
        if (!uuid.empty()) {
            fppDiscInfo.insert({ hostName, address, uuid });
        }
        if (address == "null" || hostName == "null") {
            continue;
        }
        if (address.length() > 16) {
            //ignore for some reason, FPP is occasionally returning an IPV6 address
            continue;
        }
        // An FPP lists another's port as 80 until that one's pings say otherwise,
        // so only a port it heard (or its own) is worth recording.
        if (system.contains("port") && system["port"].is_number_integer()) {
            int const port = system["port"].get<int>();
            bool const local = system.contains("local") && ((system["local"].is_number_integer() && system["local"].get<int>() != 0) || (system["local"].is_boolean() && system["local"].get<bool>()));
            if (port != 80 || local) {
                ip_utils::SetWebPort(address, port);
            }
        }
        DiscoveredData *found = discovery.FindByUUID(uuid, address);
        if (found == nullptr) {
            found = discovery.FindByIp(address, hostName);
        }
        DiscoveredData inst;
        inst.hostname = hostName;
        inst.uuid = uuid;
        if (!system[PlatformKey].is_null()) {
            inst.platform = GetJSONStringValue(system, PlatformKey);
        }

        if (!system["model"].is_null()) {
            inst.platformModel = GetJSONStringValue(system, "model");
        }
        inst.ip = address;
        if (!system["version"].is_null()) {
            inst.version = GetJSONStringValue(system, "version");
            if (inst.version.size() > 3 && (inst.version[3] == '-' || inst.version[3] == '.')) {
                inst.patchVersion = (int)strtol(inst.version.substr(4).c_str(), nullptr, 10);
            }
        }
        inst.minorVersion = GetJSONIntValue(system, "minorVersion", inst.minorVersion);
        inst.majorVersion = GetJSONIntValue(system, "majorVersion", inst.majorVersion);
        inst.typeId = GetJSONIntValue(system, "typeId", inst.typeId);
        if (!system["channelRanges"].is_null()) {
            inst.ranges = GetJSONStringValue(system, "channelRanges");
        }
        if (!system["HostDescription"].is_null()) {
            inst.description = GetJSONStringValue(system, "HostDescription");
        }
        if (!system[ModeStringKey].is_null()) {
            inst.mode = GetJSONStringValue(system, ModeStringKey);
            if (inst.mode == "player" && GetJSONBoolValue(system, "multisync")) {
                inst.mode += " w/multisync";
            }
        }
        if (inst.typeId > 0x80) {
            inst.pixelControllerType = inst.platformModel;
        }

        if (found) {
            if (found->majorVersion == 0) {
                found->hostname = inst.hostname;
                found->platform = inst.platform;
                found->platformModel = inst.platformModel;
                found->version = inst.version;
                found->majorVersion = inst.majorVersion;
                found->minorVersion = inst.minorVersion;
                found->patchVersion = inst.patchVersion;
                found->description = inst.description;
                found->ranges = inst.ranges;
                found->mode = inst.mode;
                found->typeId = inst.typeId;
                found->uuid = inst.uuid;
            } else {
                if (found->platform.empty()) {
                    found->platform = inst.platform;
                }
                if (found->mode.empty()) {
                    found->mode = inst.mode;
                }
                if (found->platformModel.empty()) {
                    found->platformModel = inst.platformModel;
                }
                if (found->typeId == 0) {
                    found->typeId = inst.typeId;
                }
                if (found->uuid.empty()) {
                    found->uuid = inst.uuid;
                }
                if (inst.ranges.size() > found->ranges.size()) {
                    //if the json has the ranges, use it as the json can have a more exact set of ranges
                    //the Ping packet is limited to either 40 (v2) or 120 (v3) characters so
                    //the range may be squashed a bit.   The json has no limit so can have the
                    //full set of range definitions
                    found->ranges = inst.ranges;
                }
            }
        } else {
            found = discovery.FindByIp(address, hostName, true);
            found->extraData["httpConnected"] = false;
            found->hostname = inst.hostname;
            found->platform = inst.platform;
            found->platformModel = inst.platformModel;
            found->version = inst.version;
            found->majorVersion = inst.majorVersion;
            found->minorVersion = inst.minorVersion;
            found->patchVersion = inst.patchVersion;
            found->description = inst.description;
            found->ranges = inst.ranges;
            found->mode = inst.mode;
            found->typeId = inst.typeId;
            found->uuid = inst.uuid;

            std::string ipAddr = inst.ip;
            CreateController(discovery, found);
            if (found->typeId > 0 && found->typeId < 0x80) {
                discovery.AddCurl(ipAddr, "/api/fppd/multiSyncSystems", [&discovery, found, ipAddr] (int rc, const std::string &buffer, const std::string &err) {
                    if (rc == 200) {
                        found->extraData["httpConnected"] = true;
                        ProcessFPPSystems(discovery, buffer);
                    }
                    return true;
                });
                discovery.AddCurl(ipAddr, "/api/system/info", [&discovery, ipAddr, found] (int rc, const std::string &buffer, const std::string &err) {
                    if (rc == 200) {
                        found->extraData["httpConnected"] = true;
                        ProcessFPPSysinfo(discovery, ipAddr, "", buffer);
                    }
                    return true;
                });
            } else if (found->typeId == 0xC2 || found->typeId == 0xC3) {
                // an ESPixelStick says what it can take in its system info, as an FPP does
                AddSystemInfoCurl(discovery, ipAddr, false);
            } else if (found->typeId >= 0x80) {
                // not an ESPixelStick: its type is known and its home page is costly for it to serve
                discovery.AddCurl(ipAddr, "/", [&discovery, ipAddr, found](int rc, const std::string &buffer, const std::string &err) {
                    if (rc == 200 && buffer != "") {
                        found->extraData["httpConnected"] = true;
                        discovery.DetectControllerType(ipAddr, "", buffer);
                    }
                    return true;
                });
            }
       }
   }
}
static void ProcessFPPProxies(Discovery &discovery, const std::string &ip, const std::string &proxies) {
    
    nlohmann::json origJson;
    try {
        origJson = nlohmann::json::parse(proxies, nullptr, false);
    } catch (...) {
        origJson = nlohmann::json::value_t::discarded;
    }
    if (origJson.is_discarded()) {
        return;
    }
    DiscoveredData *ipinst = discovery.FindByIp(ip, "", true);
    ipinst->extraData["httpConnected"] = true;
    for (int x = 0; x < (int)origJson.size(); x++) {
        std::string proxy;
        if (origJson[x].is_string()) {
            proxy = (origJson[x].get<std::string>());
        } else if (origJson[x].is_object()) { // FPP 8 change
            proxy = GetJSONStringValue(origJson[x], "host");
        }
        DiscoveredData *inst = discovery.FindByIp(proxy, "", true);
        if (!inst->extraData.contains("httpConnected")) {
            inst->extraData["httpConnected"] = false;
        }
        inst->SetProxy(ip);
        inst->hostname = "";
        inst->username = ipinst->username;
        inst->password = ipinst->password;
        discovery.AddCurl(ip, "/proxy/" + ip_utils::WebHost(proxy) + "/", [&discovery, proxy, ip, inst](int rc, const std::string &buffer, const std::string &err) {
            if (rc == 200 && buffer.find("Falcon Player - FPP") != std::string::npos) {
                std::string p = proxy;
                std::string i = ip;
                inst->extraData["httpConnected"] = true;

                spdlog::info("Found proxied instance ip: {}     proxyip: {}", proxy.c_str(), ip.c_str());
                discovery.AddCurl(ip, "/proxy/" + ip_utils::WebHost(proxy) + "/api/system/info", [&discovery, p, i](int rc, const std::string &buffer, const std::string &err) {
                    if (rc == 200) {
                        ProcessFPPSysinfo(discovery, p, i, buffer);
                    }
                    return true;
                });
            } else {
                discovery.DetectControllerType(proxy, ip, buffer);
            }
            return true;
        });
    }
}

static void ProcessFPPChannelOutput(Discovery &discovery, const std::string &ip, const std::string &outputs) {

    nlohmann::json val;
    try {
        val = nlohmann::json::parse(outputs, nullptr, false);
    } catch (...) {
        val = nlohmann::json::value_t::discarded;
    }
    if (val.is_discarded()) {
        return;
    }
    DiscoveredData *inst = discovery.FindByIp(ip, "", true);
    inst->extraData["httpConnected"] = true;
    for (int x = 0; x < (int)val["channelOutputs"].size(); x++) {
        if (val["channelOutputs"][x]["enabled"].get<int>()) {
            std::string outputType = GetJSONStringValue(val["channelOutputs"][x], "type");
            if (outputType == "RPIWS281X"|| outputType == "BBB48String" ||
                outputType == "BBShiftString" || outputType == "DPIPixels") {
                inst->pixelControllerType = GetJSONStringValue(val["channelOutputs"][x], "subType");
            } else if (outputType == "LEDPanelMatrix") {
                if (inst->pixelControllerType.empty()) {
                    inst->pixelControllerType = LEDPANELS;
                }
                int pw = GetJSONIntValue(val["channelOutputs"][x], "panelWidth");
                int ph = GetJSONIntValue(val["channelOutputs"][x], "panelHeight");
                int nw = 0; int nh = 0;
                bool tall = false;
                for (int p = 0; p < (int)val["channelOutputs"][x]["panels"].size(); ++p) {
                    int r = GetJSONIntValue(val["channelOutputs"][x]["panels"][p], "row");
                    int c = GetJSONIntValue(val["channelOutputs"][x]["panels"][p], "col");
                    nw = std::max(c, nw);
                    nh = std::max(r, nh);
                    std::string orientation = GetJSONStringValue(val["channelOutputs"][x]["panels"][p], "orientation");
                    if (orientation == "E" || orientation == "W") {
                        tall = true;
                    }
                }
                nw++; nh++;
                if (tall) {
                    std::swap(pw, ph);
                }
                inst->panelSize = std::to_string(pw * nw);
                inst->panelSize.append("x");
                inst->panelSize.append(std::to_string(ph * nh));
            } else if (outputType == "VirtualMatrix") {
                if (inst->pixelControllerType.empty()) {
                    inst->pixelControllerType = "Virtual Matrix";
                }
            }
        }
    }
    SetControllerType(inst);
}
static void ProcessFPPSysinfo(Discovery &discovery, const std::string &ip, const std::string &proxy, const std::string &sysInfo) {
    nlohmann::json val;
    try {
        val = nlohmann::json::parse(sysInfo, nullptr, false);
    } catch (...) {
        val = nlohmann::json::value_t::discarded;
    }
    if (val.is_discarded()) {
        
        spdlog::info("Could not parse sysinfo for {}({})", ip.c_str(), proxy.c_str());
        DiscoveredData* inst = discovery.FindByIp(ip, "", true);
        inst->extraData["httpConnected"] = false;
        if (proxy != "") {
            inst->SetProxy(proxy);
        }
        return;
    }
    
    std::string uuid = GetJSONStringValue(val, "uuid");
    if (uuid.empty()) {
        uuid = GetJSONStringValue(val, "UUID");
    }
    // Some non-FPP controller types that still speak this API (e.g. ESPixelStick's
    // /api/system/info) don't report a uuid at all. FindByUUID("") safely returns
    // nullptr, falling through to the IP-based lookup/create below, so there's no
    // need to discard an otherwise-valid sysinfo response just for lacking one.
    if (uuid.empty()) {
        spdlog::debug("No UUID in sysinfo for {}({}); falling back to IP-based identity.", ip.c_str(), proxy.c_str());
    }

    DiscoveredData *inst = discovery.FindByUUID(uuid, ip);
    if (inst == nullptr) {
        inst = discovery.FindByIp(ip, "", true);
    }
    inst->extraData["httpConnected"] = true;
    if (proxy != "") {
        inst->SetProxy(proxy);
    }
        
    inst->platform = GetJSONStringValue(val, "Platform");
    inst->platformModel = GetJSONStringValue(val, "Variant");
    inst->version = GetJSONStringValue(val, "Version");
    inst->hostname = GetJSONStringValue(val, "HostName");
    inst->description = GetJSONStringValue(val, "HostDescription");
    inst->mode = GetJSONStringValue(val, "Mode");
    if (inst->mode == "player" && GetJSONBoolValue(val, "multisync")) {
        inst->mode += " w/multisync";
    }
    inst->uuid = uuid;
    if (inst->typeId == 0 && val.contains("typeId") && val["typeId"].is_number_integer()) {
        inst->typeId = val["typeId"].get<int>();
    }
    inst->sysInfoRead = true;
    // "zip": false (or 0) says the controller can't unzip
    inst->canZipUpload = val.contains("zip") && !val["zip"].is_null()
        && !(val["zip"].is_boolean() && !val["zip"].get<bool>())
        && !(val["zip"].is_number() && val["zip"].get<double>() == 0);
    // An ESPixelStick with the FSEQ converter lists the compressions it converts on its SD card.
    inst->canUploadZstdFseq = false;
    if (val.contains("fseqCompression") && val["fseqCompression"].is_array()) {
        for (const auto& c : val["fseqCompression"]) {
            if (c.is_string() && c.get<std::string>() == "zstd") {
                inst->canUploadZstdFseq = true;
            }
        }
    }
    if (inst->version != "") {
        inst->majorVersion = (int)strtol(inst->version.c_str(), nullptr, 10);
        if (inst->version[2] == 'x') {
            inst->minorVersion = (int)strtol(inst->version.substr(4).c_str(), nullptr, 10) + 1000;
        } else {
            inst->minorVersion = (int)strtol(inst->version.substr(2).c_str(), nullptr, 10);
        }
        if (inst->version.size() > 3 && (inst->version[3] == '-' || inst->version[3] == '.')) {
            inst->patchVersion = (int)strtol(inst->version.substr(4).c_str(), nullptr, 10);
        }
    }
    std::string r = GetJSONStringValue(val, "channelRanges");
    if (r.size() > inst->ranges.size()) {
        inst->ranges = r;
    }
    inst->minorVersion =  GetJSONIntValue(val, "minorVersion", inst->minorVersion);
    inst->majorVersion =  GetJSONIntValue(val, "majorVersion", inst->majorVersion);
    if (val.contains("capeInfo")) {
        inst->pixelControllerType = GetJSONStringValue(val["capeInfo"], "id");
        std::string const capeVersion = GetJSONStringValue(val["capeInfo"], "version");
        if (!capeVersion.empty()) {
            inst->extraData["capeVersion"] = capeVersion;
        }
    }

    std::string file = "co-pixelStrings";
    if (inst->platform.find("Beagle") != std::string::npos) {
        file = "co-bbbStrings";
    }
    std::string baseUrl;
    std::string host = inst->ip;
    std::string baseIp = inst->ip;
    if (inst->proxy != "") {
        baseIp = inst->proxy;
        baseUrl = "/proxy/" + ip_utils::WebHost(inst->ip);
    }
    if (inst->typeId == 0xC2 || inst->typeId == 0xC3) {
        // An ESPixelStick has none of the FPP routes asked for below and answers 404 to each.
        // Six more requests at once are a load for it: it refuses connections while it is
        // busy, and the refused one can be a request that matters.
        return;
    }
    discovery.AddCurl(baseIp, baseUrl + "/api/channel/output/" + file,
                        [&discovery, host] (int rc, const std::string &buffer, const std::string &err) {
        if (rc == 200) {
            ProcessFPPChannelOutput(discovery, host, buffer);
        }
        return true;
    });
    discovery.AddCurl(baseIp, baseUrl + "/api/channel/output/channelOutputsJSON",
                        [&discovery, host] (int rc, const std::string &buffer, const std::string &err) {
        if (rc == 200) {
            ProcessFPPChannelOutput(discovery, host, buffer);
        }
        return true;
    });
    discovery.AddCurl(baseIp, baseUrl + "/api/channel/output/co-other",
                        [&discovery, host] (int rc, const std::string &buffer, const std::string &err) {
        if (rc == 200) {
            ProcessFPPChannelOutput(discovery, host, buffer);
        }
        return true;
    });
    discovery.AddCurl(baseIp, baseUrl + "/api/playlists",
                        [&discovery, host, inst] (int rc, const std::string &buffer, const std::string &err) {
        if (rc == 200) {
            try {
                nlohmann::json val = nlohmann::json::parse(buffer, nullptr, false);
                if (!val.is_discarded()) {
                    inst->extraData["playlists"] = val;
                }
            } catch (...) {
            }
        }
        return true;
    });
    discovery.AddCurl(baseIp, baseUrl + "/api/cape",
                        [&discovery, host, inst, baseUrl, baseIp] (int rc, const std::string &buffer, const std::string &err) {
        if (rc == 200) {
            try {
                nlohmann::json val = nlohmann::json::parse(buffer, nullptr, false);
                if (!val.is_discarded()) {
                    inst->extraData["cape"] = val;
                }
            } catch (...) {
            }
        }
        return true;
    });
    if (inst->proxy.empty()) {
        discovery.AddCurl(baseIp, "/api/proxies",
                            [&discovery, host] (int rc, const std::string &buffer, const std::string &err) {
            if (rc == 200) {
                ProcessFPPProxies(discovery, host, buffer);
            }
            return true;
        });
    }
}


// The home page tells discovery what kind of controller a web server is. An ESPixelStick is
// known from its ping reply or its system info, and its home page is a large file that it
// serves slowly: while that transfer runs it refuses other connections, the system info
// request among them.
static bool IsKnownESPixelStick(Discovery &discovery, const std::string &address) {
    DiscoveredData *dd = discovery.FindByIp(address);
    return dd != nullptr && (dd->typeId == 0xC2 || dd->typeId == 0xC3);
}
static void AddDetectControllerTypeFallback(Discovery &discovery, const std::string &address) {
    if (IsKnownESPixelStick(discovery, address)) {
        return;
    }
    discovery.AddCurl(address, "/", [address, &discovery] (int rc, const std::string &buffer, const std::string &errorBuffer) {
        if (rc == 200) {
            discovery.DetectControllerType(address, "", buffer);
        }
        return true;
    });
}
// For an address whose kind is not known yet. The home page is asked for once the system info
// request has had its answer, which says whether this is an ESPixelStick, and not at the same
// time as it. A device that never answers that request still gets the probe, this much later.
static const int TYPE_PROBE_WAIT_MS = 1500;
static void AddDetectControllerTypeAfterSystemInfo(Discovery &discovery, const std::string &address) {
    discovery.Defer(address, TYPE_PROBE_WAIT_MS, [&discovery, address]() {
        AddDetectControllerTypeFallback(discovery, address);
    });
}
// What a controller can do comes from this request. A small controller such as an ESPixelStick
// sometimes refuses a connection while it is busy with the other discovery requests, and was
// then listed with nothing known about it. A host that has answered something else, now or
// later in this discovery, is asked again; one that never answers anything is left alone, so
// an address with nothing on it doesn't hold discovery up.
static const int SYSTEM_INFO_RETRY_DELAYS_MS[] = { 300, 1000 };
static void AddSystemInfoCurl(Discovery &discovery, const std::string &address, bool add404Fallback, int attempt) {
    auto handler = [&discovery, address, add404Fallback, attempt](int rc, const std::string &buffer, const std::string &err) {
        if (rc == 0 && attempt < (int)std::size(SYSTEM_INFO_RETRY_DELAYS_MS)) {
            discovery.WhenHostAlive(address, [&discovery, address, add404Fallback, attempt, err]() {
                spdlog::warn("Discovery - no answer from {} for /api/system/info ({}); asking again in {}ms", address, err,
                             SYSTEM_INFO_RETRY_DELAYS_MS[attempt]);
                AddSystemInfoCurl(discovery, address, add404Fallback, attempt + 1);
            });
            return true;
        }
        if (rc == 200) {
            ProcessFPPSysinfo(discovery, address, "", buffer);
        } else if (rc == 404 && add404Fallback) {
            AddDetectControllerTypeFallback(discovery, address);
        }
        // the answer is in, or there will be none: a probe that waited for it can go
        discovery.FinishDeferred(address);
        return true;
    };
    if (attempt == 0) {
        discovery.AddCurl(address, "/api/system/info", std::move(handler));
    } else {
        discovery.RetryCurl(address, "/api/system/info", SYSTEM_INFO_RETRY_DELAYS_MS[attempt - 1], std::move(handler));
    }
}
static void AddMultiSyncSystemsCurl(Discovery &discovery, const std::string &address, bool add404Fallback) {
    discovery.AddCurl(address, "/api/fppd/multiSyncSystems", [&discovery, address, add404Fallback] (int rc, const std::string &buffer, const std::string &err) {
        if (rc == 200) {
            ProcessFPPSystems(discovery, buffer);
        } else if (rc == 404 && add404Fallback) {
            // Not an FPP. Every caller asks for the system info of the address as well, and
            // that answer says whether this is an ESPixelStick: its ping reply can name
            // another of its addresses, so the kind may not be known here yet.
            AddDetectControllerTypeAfterSystemInfo(discovery, address);
        }
        return true;
    });
}
static void FillFPPPingBuffer(uint8_t *buffer) {
    buffer[5] = 207-7;
    buffer[7] = 2; //v2 ping
    buffer[8] = 1; //discovery
    buffer[9] = 0xC0;

    std::string ver = xlights_version_string;
    auto const parts = Split(ver, '.');
    int maj = (int)strtol(parts[0].c_str(), nullptr, 10);
    int min = (int)strtol(parts[1].c_str(), nullptr, 10);

    buffer[10] = (maj >> 8) & 0xFF;
    buffer[11] = maj & 0xFF;
    buffer[12] = 0;
    buffer[13] = min;

    buffer[14] = 0; // MODE?!?!?

    //Technically, the IP address but since we aren't actually an FPP instance,
    //we don't want anyone trying to contact us, so we'll set to 0
    buffer[15] = buffer[16] = buffer[17] = buffer[18] = 0;
    strcpy((char *)&buffer[84], ver.c_str());
}

// Ping v5 appends the sender's web UI port (MSB first) after the 359 byte v4
// payload.  A ping without it comes from a sender on 80, as does a port of 0.
static int PingWebPort(const uint8_t *buffer, int len) {
    int extraDataLen = buffer[5] | (buffer[6] << 8);
    if (extraDataLen >= 294 + 65 + 2 && len >= 7 + 294 + 65 + 2) {
        int port = (buffer[7 + 294 + 65] << 8) | buffer[7 + 294 + 65 + 1];
        if (port != 0) {
            return port;
        }
    }
    return 80;
}

static void ProcessFPPPingPacket(Discovery &discovery, uint8_t *buffer,int len) {
    if (buffer[0] == 'F' && buffer[1] == 'P' && buffer[2] == 'P' && buffer[3] == 'D' && buffer[4] == 0x04) {
        std::string ipStr = std::to_string((uint8_t)buffer[15]) + "." + std::to_string((uint8_t)buffer[16]) + "." + std::to_string((uint8_t)buffer[17]) + "." + std::to_string((uint8_t)buffer[18]);
        // printf("Ping %s\n", ip);
        if (ipStr != "0.0.0.0") {
            //
            //spdlog::info("FPP Discovery - Received Ping response from {}", ip);
            AddTraceMessage("Received UDP result " + ipStr);
            discovery.MarkHostAlive(ipStr);

            //we found a system!!!
            std::string hostname = (char *)&buffer[19];

            // Ping v4 appends the sender's UUID (64 bytes + NUL) after the 294 byte
            // v3 payload.  Gate on the length, not the version byte: anything that
            // appends further still carries it at the same offset.
            std::string uuid;
            int extraDataLen = buffer[5] | (buffer[6] << 8);
            if (extraDataLen >= 294 + 65 && len >= 7 + 294 + 65) {
                const char *u = (const char *)&buffer[7 + 294];
                uuid = std::string(u, strnlen(u, 64));
            }

            // Before any request goes to it below.  A ping is the device describing
            // itself, so it is believed over anything else, 80 included.
            bool const portChanged = ip_utils::SetWebPort(ipStr, PingWebPort(buffer, len));

            DiscoveredData* inst = discovery.FindByUUID(uuid, ipStr);
            if (!inst) {
                inst = discovery.FindByIp(ipStr, hostname, false);
            }
            if (inst && portChanged && buffer[9] < 0x80) {
                // What was asked of it so far went to the wrong port.
                AddMultiSyncSystemsCurl(discovery, ipStr, false);
                AddSystemInfoCurl(discovery, ipStr, false);
            }

            //int platform = buffer[9];
            //printf("%d: %s  %s     %d\n", found ? 1 : 0, hostname.c_str(), ipStr.c_str(), platform);
            if (!inst) {
                inst = discovery.FindByIp(ipStr, hostname, true);

                if (buffer[9] < 0x80) {
                    std::string ipAddr = ipStr;
                    AddMultiSyncSystemsCurl(discovery, ipAddr, false);
                    AddSystemInfoCurl(discovery, ipAddr, false);
                } else if (buffer[9] == 0xC2 || buffer[9] == 0xC3) {
                    // an ESPixelStick that is not in the controller list: without its system
                    // info it is listed as taking neither zip nor compressed files
                    AddSystemInfoCurl(discovery, ipStr, false);
                }
            }
            if (inst->typeId == 0) {
                inst->typeId = buffer[9];
            }
            if (inst->uuid.empty()) {
                inst->uuid = uuid;
            }
            if (inst->hostname.empty()) {
                inst->hostname = (char *)&buffer[19];
            }
            if (inst->platformModel.empty()) {
                inst->platformModel = (char *)&buffer[125];
            }
            if (inst->platform.empty()) {
                inst->platform = (char *)&buffer[125];
            }
            if (inst->ip.empty()) {
                inst->ip = ipStr;
            }
            if (inst->version.empty()) {
                inst->version = (char *)&buffer[84];
            }
            if (inst->minorVersion == 0) {
                inst->minorVersion = buffer[13] + (buffer[12] << 8);
            }
            if (inst->majorVersion == 0) {
                inst->majorVersion = buffer[11] + (buffer[10] << 8);
            }
            switch (buffer[14]) {
                case 1:
                    inst->mode = "bridge";
                    break;
                case 2:
                    inst->mode = "player";
                    break;
                case 4:
                case 6:
                    inst->mode = "master";
                    break;
                case 8:
                    inst->mode = "remote";
                    break;
            }
            std::string rgn = (char*)&buffer[166];;
            if (rgn != "0-0" && inst->ranges.size() < rgn.size()) {
                inst->ranges = rgn;
            }
            CreateController(discovery, inst);
        }
    }
}
void FPP::PrepareDiscovery(Discovery &discovery, const std::list<std::string> &addresses, bool broadcastPing) {
    uint8_t buffer[512] = { 'F', 'P', 'P', 'D', 0x04};
    FillFPPPingBuffer(buffer);

    for (const auto &a : addresses) {
        AddMultiSyncSystemsCurl(discovery, a, true);
        AddSystemInfoCurl(discovery, a, false);
    }
    AddSystemInfoCurl(discovery, "localhost", false);
    AddMultiSyncSystemsCurl(discovery, "localhost", false);

    discovery.AddMulticast("239.70.80.80", FPP_CTRL_PORT, [&discovery](uint8_t *buffer, int len, const std::string &fromIP) {
        ProcessFPPPingPacket(discovery, buffer, len);
    });
    if (broadcastPing) {
        discovery.SendBroadcastData(FPP_CTRL_PORT, buffer, 207);
        discovery.SendData(FPP_CTRL_PORT, "239.70.80.80", buffer, 207);
    }
    for (auto & a : addresses) {
        // go ahead and send a unicast ping as well
        discovery.SendData(FPP_CTRL_PORT, a, buffer, 207);
    }
    discovery.AddBonjour("_fppd._udp", [&](const std::string &ip) {
        AddMultiSyncSystemsCurl(discovery, ip, false);
        AddSystemInfoCurl(discovery, ip, false);
    });
}
void FPP::PrepareSingleDiscovery(Discovery &discovery, const std::string &address) {
    uint8_t buffer[512] = { 'F', 'P', 'P', 'D', 0x04};
    FillFPPPingBuffer(buffer);

    AddSystemInfoCurl(discovery, address, true);
    AddDetectControllerTypeAfterSystemInfo(discovery, address);

    discovery.AddMulticast("239.70.80.80", FPP_CTRL_PORT, [&discovery](uint8_t *buffer, int len, const std::string &fromIP) {
        ProcessFPPPingPacket(discovery, buffer, len);
    });

    discovery.SendData(FPP_CTRL_PORT, address, buffer, 207);
}
void FPP::PrepareControllerTypeProbes(Discovery &discovery, const std::list<std::string> &addresses) {
    // A non-FPP device (Falcon, PowerDMX, ...) may not answer the FPP API URLs with a
    // 404, and its UDP ping reply can be lost, so probe the web page directly.
    // Not at the same moment as the system info request PrepareDiscovery made for the address:
    // an ESPixelStick refuses that request while it serves its home page.
    for (const auto &a : addresses) {
        AddDetectControllerTypeAfterSystemInfo(discovery, a);
    }
}
// Kicks off resolving every controller -- inactive ones too, since a discovered instance can only be
// matched back to a controller set by hostname through its resolved address -- and returns the
// addresses already known, so discovery runs while the lookups do. FinishControllerSeeding must
// follow Discover() and come before anything matches results to controllers.
std::list<std::string> FPP::StartControllerSeeding(const OutputManager* outputManager) {
    outputManager->ResolveControllerIPs(true, false);

    std::list<std::string> addresses;
    for (const auto& it : outputManager->GetControllers()) {
        auto eth = dynamic_cast<ControllerEthernet*>(it);
        if (eth == nullptr || eth->GetIP().empty() || eth->GetIP() == "MULTICAST") {
            continue;
        }
        if (eth->IsActive()) {
            std::string resolved = eth->GetResolvedIP();
            if (resolved.empty()) {
                resolved = eth->GetIP();
            }
            if (ip_utils::IsIPValid(resolved) || resolved != eth->GetIP()) {
                addresses.push_back(::Lower(resolved));
            }
        }
        if (!eth->GetFPPProxy().empty()) {
            addresses.push_back(::Lower(ip_utils::ResolveIP(eth->GetFPPProxy())));
        }
    }
    addresses.sort();
    addresses.unique();
    return addresses;
}

// An active controller whose hostname only resolved during discovery missed the unicast seeding,
// which is all that reaches one on another subnet, so probe those in a second round.
void FPP::FinishControllerSeeding(Discovery &discovery, const std::list<std::string> &seeded) {
    ip_utils::waitForAllToResolve();

    std::list<std::string> late;
    for (const auto& it : discovery.GetOutputManager()->GetControllers()) {
        auto eth = dynamic_cast<ControllerEthernet*>(it);
        if (eth == nullptr || !eth->IsActive()) {
            continue;
        }
        std::string ip = ::Lower(eth->GetResolvedIP());
        if (ip_utils::IsIPValid(ip) && std::find(seeded.begin(), seeded.end(), ip) == seeded.end() && discovery.FindByIp(ip) == nullptr) {
            late.push_back(ip);
        }
    }
    if (late.empty()) {
        return;
    }
    late.sort();
    late.unique();
    spdlog::info("FPP Discovery - probing {} controller(s) whose hostname resolved during discovery", late.size());

    uint8_t buffer[512] = { 'F', 'P', 'P', 'D', 0x04};
    FillFPPPingBuffer(buffer);
    for (const auto &a : late) {
        AddMultiSyncSystemsCurl(discovery, a, true);
        AddSystemInfoCurl(discovery, a, false);
        discovery.SendData(FPP_CTRL_PORT, a, buffer, 207);
    }
    discovery.Discover();
}
std::set<std::string> FPP::GetShowHosts(const OutputManager* outputManager, const std::list<std::string>& extraAddresses) {
    std::set<std::string> hosts;
    auto add = [&hosts](const std::string& h) {
        if (!h.empty() && h != "MULTICAST") {
            hosts.insert(::Lower(h));
        }
    };
    if (outputManager != nullptr) {
        std::string globalProxy = outputManager->GetGlobalFPPProxy();
        if (!globalProxy.empty()) {
            add(globalProxy);
            add(ip_utils::ResolveIP(globalProxy));
        }
        for (const auto& c : outputManager->GetControllers()) {
            if (auto eth = dynamic_cast<ControllerEthernet*>(c)) {
                add(eth->GetIP());
                add(eth->GetResolvedIP());
            }
            add(c->GetFPPProxy());
        }
    }
    for (const auto& a : extraAddresses) {
        add(a);
    }
    return hosts;
}

bool FPP::IsShowHost(const std::set<std::string>& showHosts, const std::string& ipAddress, const std::string& hostName) {
    if (!ipAddress.empty() && showHosts.count(::Lower(ipAddress)) > 0) {
        return true;
    }
    if (hostName.empty()) {
        return false;
    }
    std::string h = ::Lower(hostName);
    if (showHosts.count(h) > 0) {
        return true;
    }
    for (const auto& s : showHosts) {
        if (s.size() > h.size() && s[h.size()] == '.' && s.compare(0, h.size(), h) == 0 && !ip_utils::IsIPValid(s)) {
            return true;
        }
    }
    return false;
}

bool FPP::supportedForFPPConnect() const {
    if (this->IsVersionAtLeast(7, 1)) {
        return true;
    }
    if (this->IsVersionAtLeast(6, 3, 3)) {
        if (capeInfo.contains("verifiedKeyId")) {
            return true;
        }
    }
    return false;
}

static bool supportedForFPPConnect(DiscoveredData* res, OutputManager* outputManager) {
    if (res->typeId == 0) {
        return false;
    }
    if (res->typeId < 0x80) {
        if (res->extraData.contains("httpConnected") && res->extraData["httpConnected"].get<bool>() == true) {
            // genuine FPP instance and able to connect via http
            return true;
        } else {
            spdlog::info("FPP Discovery - Skipping {} no http connection", res->ip);
            return false;
        }
    }

    if ((res->typeId >= 0xC2) && (res->typeId <= 0xC3)) {
        if (res->ranges.empty()) {
            auto c = outputManager->GetControllers(res->ip);
            if (c.size() == 1) {
                ControllerEthernet *controller = dynamic_cast<ControllerEthernet*>(c.front());
                if (controller) {
                    controller->SetVendor("ForkInEye");
                    controller->SetModel(res->typeId == 0xC2 ? "ESPixelStickV3" : "ESPixelStickV4");
                    controller->SetVariant(res->platformModel);

                    uint32_t sc = controller->GetStartChannel() - 1;
                    res->ranges = std::to_string(sc) + "-" + std::to_string(sc + controller->GetChannels()-1);
                } else {
                    return false;
                }
            } else {
                return false;
            }
        }
        return res->majorVersion >= 4 && res->mode == "remote";
    }

    if (res->typeId >= 0x88 && res->typeId <= 0x9F) {
        // F16V4 / F48V4 / F16V5 / F32V5 /  F48V5
        return res->mode != "bridge";
    }

    if (res->typeId >= 0xA0 && res->typeId <= 0xAF) {
        // Genius
        return res->mode != "bridge";
    }

    if (res->typeId >= 0xD0 && res->typeId <= 0xDF) {
        // Illuminous
        return res->mode != "bridge";
    }

    return false;
}

inline void setIfEmpty(std::string &val, const std::string &nv) {
    if (val.empty()) {
        val = nv;
    }
}
inline void setIfEmpty(uint32_t &val, uint32_t nv) {
    if (val == 0) {
        val = nv;
    }
}

void FPP::MapToFPPInstances(Discovery& discovery, std::list<FPP*>& instances, OutputManager* outputManager) {
    
    uint16_t activePlayerCount = 0;
    std::unordered_set<std::string> allProxyList;
    std::map<std::string, std::string> configuredIPs;
    if (discovery.GetOutputManager()->GetGlobalFPPProxy() != "") {
        auto ip = ip_utils::ResolveIP(discovery.GetOutputManager()->GetGlobalFPPProxy());
        allProxyList.insert(ip);
    };
    for (auto& it : discovery.GetOutputManager()->GetControllers()) {
        auto c = dynamic_cast<ControllerEthernet*>(it);
        if (c != nullptr) {
            configuredIPs[c->GetResolvedIP()] = c->GetIP();
            if (!c->GetFPPProxy().empty()) {
                auto ip = ip_utils::ResolveIP(c->GetFPPProxy());
                allProxyList.insert(ip);
            }
        }
    }
    spdlog::info("----------- FPP Discovery Results ------------");
    for (auto res : discovery.GetResults()) {
        bool http = (res->extraData.contains("httpConnected") && res->extraData["httpConnected"].get<bool>() == true);
        spdlog::info("   Instance: {} (uuid: {})(hn: {})(proxy: {})(ver: {})(http: {})(t: {:X})", res->ip.c_str(), res->uuid.c_str(), res->hostname.c_str(), res->proxy.c_str(), res->version.c_str(), http ? "true" : "false", res->typeId);
    }
    spdlog::info("----------------------------------------------");
    // Results sharing a UUID are one device and only the first one seen is kept
    // below.  An FPP that started before DHCP answered can also be listed at the
    // 169.254.x.x link-local address it had then, which is not reachable from
    // another subnet, so consider those after every routable address.
    std::vector<DiscoveredData*> results = discovery.GetResults();
    // The type ID can be reported only against the stale address (ping and
    // multiSyncSystems) while the routable record has none, so share it between
    // records of the same device.
    for (auto res : results) {
        if (res->typeId != 0 || res->uuid.empty()) {
            continue;
        }
        for (auto other : results) {
            if (other != res && other->typeId != 0 && other->uuid == res->uuid) {
                spdlog::info("FPP Discovery - {} has no type, using {:X} from {} (same uuid {})", res->ip.c_str(), other->typeId, other->ip.c_str(), res->uuid.c_str());
                res->typeId = other->typeId;
                break;
            }
        }
    }
    std::stable_partition(results.begin(), results.end(), [](DiscoveredData* r) {
        return r->ip.rfind("169.254.", 0) != 0;
    });
    for (auto res : results) {
        if (::supportedForFPPConnect(res, outputManager)) {
            spdlog::info("FPP Discovery - Found Supported FPP Instance: {} (u: {})(h: {})(p: {})(r: {})", res->ip.c_str(), res->uuid.c_str(), res->hostname.c_str(), res->proxy.c_str(), res->ranges.c_str());
            FPP *fpp = nullptr;
            bool skipit = false;

            for (auto f : instances) {
                if (f->ipAddress == res->ip) {
                    fpp = f;
                }
                if (!res->uuid.empty() && f->uuid == res->uuid) {
                    if (configuredIPs.count(res->ip) > 0) {
                        spdlog::info("FPP Discovery - Found Configured IP - {} for the same UUID - {}. Going to use this instead.", res->ip.c_str(), res->uuid.c_str());
                        fpp = f;
                    } else {
                        skipit = true;
                    }
                }
            }

            if (!skipit && fpp == nullptr) {
                FPP *fpp = new FPP(res->ip, res->proxy, res->pixelControllerType);
                fpp->ipAddress = res->ip;//not needed, in constructor
                fpp->hostName = res->hostname;
                fpp->uuid = res->uuid;
                fpp->description = res->description;
                fpp->platform = res->platform;
                fpp->model = res->platformModel;
                fpp->majorVersion = res->majorVersion;
                fpp->minorVersion = res->minorVersion;
                fpp->patchVersion = res->patchVersion;
                fpp->fullVersion = res->version;
                fpp->ranges = res->ranges;
                fpp->mode = res->mode;
                fpp->pixelControllerType = res->pixelControllerType;//not needed, in constructor
                fpp->panelSize = res->panelSize;
                fpp->username = res->username;
                fpp->password = res->password;
                fpp->controllerVendor = res->vendor;
                fpp->controllerModel = res->model;
                fpp->controllerVariant = res->variant;
                TypeIDtoControllerType(res->typeId, fpp);
                if (res->extraData.contains("playlists")) {
                    for (int x = 0; x < (int)res->extraData["playlists"].size(); x++) {
                        fpp->playlists.push_back(res->extraData["playlists"][x].get<std::string>());
                    }
                }
                if (res->extraData.contains("cape")) {
                    fpp->capeInfo = res->extraData["cape"];
                }
                auto it = configuredIPs.find(res->ip);
                if (it != configuredIPs.end()) {
                    if (allProxyList.count(it->first) > 0 || allProxyList.count(it->second) > 0) {
                        fpp->isaProxy = true;
                    }
                }
                if (StartsWith(res->mode, "player")) {
                    activePlayerCount++;
                };
                fpp->canZipUpload = res->canZipUpload;
                fpp->canUploadZstdFseq = res->canUploadZstdFseq;
                instances.push_back(fpp);
            } else if (!skipit) {
                fpp->ipAddress = res->ip;
                if (fpp->proxy().empty()) {
                    fpp->proxy() = res->proxy;
                }
                setIfEmpty(fpp->hostName, res->hostname);
                setIfEmpty(fpp->uuid, res->uuid);
                setIfEmpty(fpp->description, res->description);
                setIfEmpty(fpp->platform, res->platform);
                setIfEmpty(fpp->model, res->platformModel);
                setIfEmpty(fpp->fullVersion, res->version);
                setIfEmpty(fpp->mode, res->mode);
                setIfEmpty(fpp->pixelControllerType, res->pixelControllerType);
                setIfEmpty(fpp->ranges, res->ranges);
                setIfEmpty(fpp->panelSize, res->panelSize);
                setIfEmpty(fpp->username, res->username);
                setIfEmpty(fpp->password, res->password);
                setIfEmpty(fpp->controllerVendor, res->vendor);
                setIfEmpty(fpp->controllerModel, res->model);
                setIfEmpty(fpp->controllerVariant, res->variant);
                setIfEmpty(fpp->minorVersion, res->minorVersion);
                setIfEmpty(fpp->patchVersion, res->patchVersion);
                setIfEmpty(fpp->majorVersion, res->majorVersion);
                TypeIDtoControllerType(res->typeId, fpp);
                if (fpp->playlists.empty() && res->extraData.contains("playlists")) {
                    for (int x = 0; x < (int)res->extraData["playlists"].size(); x++) {
                        fpp->playlists.push_back(res->extraData["playlists"][x].get<std::string>());
                    }
                }
                if (res->extraData.contains("cape")) {
                    fpp->capeInfo = res->extraData["cape"];
                }
                // a device only listed by another FPP was not asked what it can take
                if (res->sysInfoRead) {
                    fpp->canZipUpload = res->canZipUpload;
                    fpp->canUploadZstdFseq = res->canUploadZstdFseq;
                }
            }
        } else {
            spdlog::info("FPP Discovery - {} is not a supported FPP Instance", res->ip.c_str());
        }
    }
    for (auto f : instances) {
        if (activePlayerCount == 1 && StartsWith(f->mode, "player")) {
            f->solePlayer = true;
        }
    }
}

void FPP::TypeIDtoControllerType(int typeId, FPP* inst) {
    if (typeId > 0 && typeId < 0x80) {
        inst->fppType = FPP_TYPE::FPP;
    } else if (typeId >= 0x88 && typeId <= 0x9F) {
        inst->fppType = FPP_TYPE::FALCONV4V5;
    } else if (typeId == 0xC2 || typeId == 0xC3) {
        inst->fppType = FPP_TYPE::ESPIXELSTICK;
    } else if (typeId >= 0xA0 && typeId <= 0xAF) {
        inst->fppType = FPP_TYPE::GENIUS;
    } else if (typeId >= 0xD0 && typeId <= 0xDF) {
        inst->fppType = FPP_TYPE::POWERDMX;
    }
}

std::vector<std::string> FPP::GetProxyList() {
    auto proxies = GetProxies();
    std::vector<std::string> keys;
    std::transform(proxies.begin(), proxies.end(), std::back_inserter(keys),
                   [](auto const& host) { return std::get<0>(host); });
    return keys;
}

std::vector<std::tuple<std::string, std::string>> FPP::GetProxies() {
    

    std::vector<std::tuple<std::string, std::string>> res;

    if (IsConnected()) {
        nlohmann::json val;
        if (GetURLAsJSON("/api/proxies", val)) {
            for (int x = 0; x < (int)val.size(); x++) {
                if (val[x].is_string()) {
                    spdlog::debug("FPP {} proxies {}.", (const char*)ipAddress.c_str(), (const char*)val[x].get<std::string>().c_str());
                    res.push_back({ (val[x].get<std::string>()), std::string() });
                } else if (val[x].is_object() && val[x].contains("host") && val[x]["host"].is_string()) { // FPP 8 change
                    spdlog::debug("FPP {} proxies {}.", (const char*)ipAddress.c_str(), (const char*)val[x]["host"].get<std::string>().c_str());
                    res.push_back({ (val[x]["host"].get<std::string>()), GetJSONStringValue(val[x], "description") });
                }
            }
        }
    }

    return res;
}

// returns true if proxy FPP is available and the to address is in its proxy table
bool FPP::ValidateProxy(const std::string& to, const std::string& via)
{
    FPP fpp(via);
    if (fpp.IsConnected()) {
        for (const auto& it : fpp.GetProxyList()) {
            if (to == it) return true;
        }
    }
    return false;
}

ReceiverType FPP::DecodeReceiverType(const std::string& type, bool supportsV5, bool supportsV4) {
    if (type.find("v1") != std::string::npos) {
        return ReceiverType::v1;
    }
    if (type.find("v2") != std::string::npos) {
        return ReceiverType::v2;
    }
    if (type.find("v4") != std::string::npos) {
        return supportsV4 ? ReceiverType::FalconV4 : ReceiverType::v2;
    }
    if (type.find("v5") != std::string::npos) {
        if (supportsV5) {
            return ReceiverType::FalconV5;
        }
        // no listeners on this cape, so the receivers have only ever been sent their
        // config; that is exactly what v4 is, and it beats v2's unrelated scheme
        return supportsV4 ? ReceiverType::FalconV4 : ReceiverType::v2;
    }
    return ReceiverType::Standard;
}

ReceiverType FPP::DecodeReceiverType(int type, bool supportsV5, bool supportsV4) {
    if (15 < type) {
        return supportsV4 ? ReceiverType::FalconV4 : ReceiverType::v2;
    }
    if (9 < type && supportsV5) {
        return ReceiverType::FalconV5;
    }
    if (3 < type) {
        return ReceiverType::v2;
    }
    if (0 < type) {
        return ReceiverType::v1;
    }
    return ReceiverType::Standard;
}


