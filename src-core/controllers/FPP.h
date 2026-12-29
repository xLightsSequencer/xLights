#pragma once

#include <chrono>
#include <list>
#include <map>
#include <set>
#include <algorithm>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "../models/ModelManager.h"
#include "../models/ViewObjectManager.h"
#include "ControllerUploadData.h"
#include "BaseController.h"
#include "../render/FSEQFile.h"

class DiscoveryDelegate;

typedef void CURL;
class UICallbacks;
class Discovery;
class UDControllerPort;
class Controller;

enum class FPP_TYPE { FPP,
                      FALCONV4V5,
                      ESPIXELSTICK,
                      GENIUS,
                      POWERDMX };

enum class ReceiverType {
    Standard = 0,
    v1 = 1,
    v2 = 2,
    // Falcon differential receivers: FalconV5 is the full bidirectional protocol and
    // needs the cape's PRU listener support; FalconV4 only sends the config packet, so
    // it works on any string cape FPP drives itself
    FalconV5 = 3,
    FalconV4 = 4
};

class FPP : public BaseController
{
    public:
    FPP() :
            BaseController("", ""), majorVersion(0), minorVersion(0), fppType(FPP_TYPE::FPP), _ui(nullptr), outputFile(nullptr) {}
    FPP(const std::string& ip_, const std::string& proxy_, const std::string& model_);
    FPP(const std::string &address);
    FPP(const FPP &c);
    virtual ~FPP();
    
    std::string &proxy() { return _fppProxy; }
    // The port this FPP's web UI is on, as discovery heard (ip_utils::GetWebPort).
    int WebPort() const;
    
    std::string hostName;
    std::string description;
    std::string ipAddress;
    std::string fullVersion;
    std::string platform;
    std::string model;
    uint32_t majorVersion = 0;
    uint32_t minorVersion = 0;
    uint32_t patchVersion = 0;
    std::string ranges;
    std::string mode;
    std::string pixelControllerType;
    std::string panelSize;
    std::string uuid = "";
    std::list<std::string> playlists;

    std::set<std::string> proxies;
    bool isaProxy = false;
    bool solePlayer = false;

    std::string username;
    std::string password;
    FPP_TYPE fppType = FPP_TYPE::FPP;
    
    std::string controllerVendor;
    std::string controllerModel;
    std::string controllerVariant;
    bool upload{ false };
    bool canZipUpload = false;
    // the controller converts FSEQ files compressed with zstd by itself, so they are sent as they are
    bool canUploadZstdFseq = false;

    UICallbacks *_ui = nullptr;
    DiscoveryDelegate *_authDelegate = nullptr;

    // Progress reporting callback. SetValue updates the gauge (0-100).
    // IsCancelled returns true if the user cancelled the operation.
    // Yield gives the UI a chance to process events.
    struct ProgressCallback {
        std::function<void(int)> SetValue;
        std::function<bool()> IsCancelled;
        std::function<void()> DoYield;
    };
    void setProgress(const ProgressCallback& cb) { _progress = cb; }
    bool updateProgress(int val, bool yield);

    
    std::list<std::string> messages;
    std::list<std::string> faileduploads;
    int defaultConnectTimeout = 2000;
    // The longest one file upload to an ESPixelStick or an older FPP may take.
    int uploadTimeoutMs = 5 * 60 * 1000;

    // A request that gets no answer (HTTP code 0), or a 502-504 from FPP's web
    // server while fppd is down, is sent again after each of these waits.
    std::vector<int> retryDelaysMs{ 500, 1500, 3000 };
    // How long UpdateChannelRanges waits for fppd to come back after Restart.
    int restartWaitMs = 60000;
    // Set once a request still gets no answer after its retries: everything
    // else for this FPP is then skipped, with one message saying why, rather
    // than each step failing in turn. Cleared by ResetUnreachable.
    bool IsUnreachable() const { return unreachable; }
    void ResetUnreachable() {
        unreachable = false;
        unreachableError.clear();
    }
    // Records that this FPP gives no answer, telling the user once.
    void MarkUnreachable(const std::string& url, const std::string& error);
    // V7 chunked uploads queued on CurlManager that still point at this
    // instance; the destructor drains them so none outlives it.
    int pendingV7Uploads = 0;

    std::map<int, int> GetExpansionPorts(ControllerCaps* caps) const;
    bool AuthenticateAndUpdateVersions();
    void probePixelControllerType();
    
    void UpdateChannelRanges();
    void FillRanges(std::map<int, int> &rngs);
    // false, after telling the user, for a serial port that would start before the controller's channels
    bool SerialPortUsable(const UDControllerPort* port, const Controller* controller);
    void SetNewRanges(const std::map<int, int> &rngs);
    bool IsDDPInputEnabled();

    [[nodiscard]] bool IsVersionAtLeast(uint32_t maj, uint32_t min, uint32_t patch = 0) const;

    enum class MediaUploadState { None, Checking, UpToDate, Uploading, NotFound };

#ifndef DISCOVERYONLY
    bool PrepareUploadSequence(FSEQFile *file,
                               const std::string &seq,
                               const std::string &media,
                               int FSEQ_Version, 
                               FSEQFile::CompressionType ctype,
                               bool sparse);
    bool CheckUploadMedia(const std::string &media, std::string &mediaBaseName);
    // Queues the remote's metadata request for seq so several remotes can be asked at once;
    // PrepareUploadSequence uses the answer. Completes when CurlManager::processCurls runs.
    void PrefetchSequenceMeta(const std::string &seq);
    bool WillUploadSequence() const;
    bool NeedCustomSequence() const;
    bool AddFrameToUpload(uint32_t frame, uint8_t *data);
    // Marks the prepared sequence as failed: FinalizeUploadSequence() then reports `problem`
    // and sends nothing.
    void FailUploadSequence(const std::string& problem) { uploadProblem = problem; }
    static constexpr const char* DAMAGED_SEQUENCE = "The FSEQ file is damaged, some of its frames could not be read. Render the sequence again.";
    bool FinalizeUploadSequence();
    std::string GetTempFile() const { return tempFileName; }
    // Call once GetTempFile() has been sent: deletes it, unless it is the user's own file.
    void ClearTempFile() { removeTempFile(); }
    // Describes the sequence prepared by the most recent PrepareUploadSequence() call,
    // valid until FinalizeUploadSequence(). For UI/logging only.
    uint32_t GetUploadChannelCount() const { return lastUploadChannelCount; }
    FSEQFile::CompressionType GetUploadCompressionType() const { return lastUploadCompressionType; }
    bool GetUploadSparse() const { return lastUploadSparse; }
    int GetUploadFSEQVersion() const { return lastUploadFSEQVersion; }
    // What CheckUploadMedia decided for the prepared sequence's media; final once
    // the meta GET it queues has been processed.
    MediaUploadState GetUploadMediaState() const { return lastUploadMediaState; }
    const std::string &GetUploadMediaName() const { return lastUploadMediaName; }
    uint64_t GetUploadMediaSize() const { return lastUploadMediaSize; }
    // The prepared sequence was skipped because none of its channels are on this controller.
    bool GetUploadNoChannels() const { return lastUploadNoChannels; }
#endif
    bool supportedForFPPConnect() const;

    bool UploadUDPOutputsForProxy(OutputManager* outputManager);
    
    bool UploadPlaylist(const std::string &playlist);
    // The playlist gets every sequence prepared since the last clear, so call this
    // at the start of each upload when the instance is reused (FPP Connect kept open).
    void ClearUploadedSequences() { sequences.clear(); }
    bool UploadModels(const nlohmann::json& models);
    bool UploadSubModelsAndGroups(ModelManager* allmodels, int32_t startChan, int32_t endChannel);
    bool UploadDisplayMap(std::map<std::string, std::string> &virtualDisplayData);
    bool UploadUDPOut(const nlohmann::json& udp);

    bool UploadPixelOutputs(ModelManager* allmodels,
                            OutputManager* outputManager,
                            Controller* controller);
    bool UploadPanelOutputs(ModelManager* allmodels,
                            OutputManager* outputManager,
                            Controller* controller);
    bool UploadVirtualMatrixOutputs(ModelManager* allmodels,
                                    OutputManager* outputManager,
                                    Controller* controller);
    bool UploadSerialOutputs(ModelManager* allmodels,
                             OutputManager* outputManager,
                             Controller* controller);
    bool UploadPWMOutputs(ModelManager* allmodels,
                          OutputManager* outputManager,
                          Controller* controller);
    bool SetInputUniversesBridge(Controller* controller);

    bool UploadControllerProxies(OutputManager* outputManager);

    // why is logged, so a log shows what made FPP Connect restart fppd.
    bool SetRestartFlag(bool forceOn9 = false, const std::string& why = "");
    // Returns true if a restart was needed but fppd could not be asked to restart.
    bool Restart(bool ifNeeded = false);
    void SetDescription(const std::string &st);
    [[nodiscard]] std::vector<std::string> GetProxyList();
    [[nodiscard]] std::vector<std::tuple<std::string, std::string>> GetProxies();

    [[nodiscard]] std::vector<std::string> GetPlaylistItems(const std::string& name);

    static void PrepareDiscovery(Discovery &discovery, const std::list<std::string> &addresses, bool broadcastPing = true);
    static void PrepareSingleDiscovery(Discovery &discovery, const std::string &address);
    static void PrepareControllerTypeProbes(Discovery &discovery, const std::list<std::string> &addresses);
    static std::list<std::string> StartControllerSeeding(const OutputManager* outputManager);
    static void FinishControllerSeeding(Discovery &discovery, const std::list<std::string> &seeded);
    static void MapToFPPInstances(Discovery &discovery, std::list<FPP*> &instances, OutputManager* outputManager);
    // The hosts that belong to the show, lower-cased: each ethernet controller's IP or host name and its
    // resolved IP, every FPP proxy (per controller and global), and extraAddresses (FPP Connect's forced IPs).
    static std::set<std::string> GetShowHosts(const OutputManager* outputManager, const std::list<std::string>& extraAddresses);
    // True when ipAddress or hostName is one of showHosts. A bare host name ("fpp1") also matches a show
    // host given with a domain ("fpp1.local"), as FPP reports its name without one.
    static bool IsShowHost(const std::set<std::string>& showHosts, const std::string& ipAddress, const std::string& hostName = "");
    static bool ValidateProxy(const std::string& to, const std::string& via);

    static void TypeIDtoControllerType(int typeId, FPP* inst);

    static ReceiverType DecodeReceiverType(const std::string& type, bool supportsV5, bool supportsV4);
    static ReceiverType DecodeReceiverType(int type, bool supportsV5, bool supportsV4);

#ifndef DISCOVERYONLY
    nlohmann::json CreateModelMemoryMap(ModelManager* allmodels, int32_t startChan, int32_t endChannel);
    // xLights-generated overlay models on the FPP that no longer match the layout.
    // allInRange: every xLights-generated model there lies in [startChan, endChannel].
    std::vector<std::string> FindOutdatedXLightsModels(ModelManager* allmodels, int32_t startChan, int32_t endChannel, bool& allInRange);
    static nlohmann::json CreateSubModelMap(ModelManager* allmodels, int32_t startChan, int32_t endChannel);
    static nlohmann::json CreateModelGroupMap(ModelManager* allmodels, int32_t startChan, int32_t endChannel);
    static void CreateVirtualDisplayMap(ModelManager &allmodels, ViewObjectManager &objects,
                                        int previewWi, int previewHi,
                                        std::map<std::string, std::string> &virtualDisplayData);
    nlohmann::json CreateUniverseFile(const std::list<Controller*>& controllers, bool input, std::map<int, int>* rngs = nullptr);
    nlohmann::json CreateUniverseFile(Controller* controller, bool input);
#endif
    using BaseController::GetModel;
    static std::string GetVendor(const std::string& type);
    static std::string GetModel(const std::string& type);
    // Name shown for the cape/hat (ControllerCaps::GetDisplayName). caps, when
    // set, wins over the FPP-reported type.
    static std::string GetCapeDisplayName(const std::string& type, const ControllerCaps* caps);

#pragma region Getters and Setters
#ifndef DISCOVERYONLY
    virtual bool SetInputUniverses(Controller* controller, UICallbacks* ui) override;
    virtual bool SetOutputs(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui) override;
    virtual bool UploadForImmediateOutput(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui) override;
#endif
    virtual bool UsesHTTP() const override { return true; }
#pragma endregion

private:
    ProgressCallback _progress;
    
    void DumpJSON(const nlohmann::json& json) const;

    // "http://host[:port]", or the same through the proxy.  ipAddForGet is the
    // URL's host part, which is what CurlManager keeps credentials by.
    std::string BaseURL(std::string& ipAddForGet) const;
    std::string MakeFullURL(const std::string& url, std::string& ipAddForGet) const;
    bool ProbeWebPort();
    bool webPortProbed = false;
    bool GetURLAsJSON(const std::string& url, nlohmann::json& val, bool recordError = true);
    bool GetURLAsString(const std::string& url, std::string& val, bool recordError = true);
    enum class ContentCheck { Same, Different, Unknown };
    // Different also covers a file that isn't there; Unknown is a read that got no
    // answer, which must not be taken as a change.
    ContentCheck CheckURLContent(const std::string& url, const std::string& content);
    bool URLContentMatches(const std::string& url, const std::string& content);
    bool PostToURLIfChanged(const std::string& url, const std::string& content, const std::string& contentType = "application/octet-stream");

    int PostJSONToURL(const std::string& url, const nlohmann::json& val);
    int PostJSONToURLAsFormData(const std::string& url, const std::string& extra, const nlohmann::json& val);
    int PostToURL(const std::string& url, const std::string& val, const std::string& contentType = "application/octet-stream");
    int PostToURL(const std::string& url, const std::vector<uint8_t>& val, const std::string& contentType = "application/octet-stream");
    int PutToURL(const std::string& url, const std::string& val, const std::string& contentType = "application/octet-stream");
    int PutToURL(const std::string& url, const std::vector<uint8_t>& val, const std::string& contentType = "application/octet-stream");
    int TransferToURL(const std::string& url, const std::vector<uint8_t>& val, const std::string& contentType, bool isPost);
    // One request, retried as retryDelaysMs says when retry is set. Returns the HTTP
    // code (0: no answer); resp is the body, or curl's error text for a 0.
    int SendRequest(const std::string& method, const std::string& url, const std::vector<uint8_t>* body,
                    const std::string& contentType, std::string& resp, bool retry = true);
    // Waits ms while keeping queued transfers and the UI going.
    void PumpFor(int ms);
    void WaitForRestartedFPPD();

    bool uploadOrCopyFile(const std::string &filename,
                          const std::string &file,
                          const std::string &dir);
    bool uploadFile(const std::string &filename,
                    const std::string &file,
                    bool forceStore = false,
                    bool deleteFile = false, // deleteFile: remove file once it is no longer needed
                    int transportRetry = 0); // counts the attempts of an ESPixelStick upload that got no answer
    enum class ClockResult { Upload, Unreachable, Cancelled };
    void SendClockToESPixelStick(std::function<void(ClockResult)>&& done, size_t attempt = 0);
    bool uploadFileV7(const std::string &filename,
                      const std::string &file,
                      const std::string &dir);
    bool callMoveFile(const std::string &filename);

    bool parseSysInfo(nlohmann::json& v);
    void parseControllerType(nlohmann::json& v);
    void parseConfig(const std::string& v);
    void parseProxies(nlohmann::json& v);

    bool IsCompatible(const ControllerCaps *rules,
                      std::string &origVend, std::string &origMod, std::string origVar, const std::string &origId,
                      std::string& driver, bool& supportsV5Receivers);

    bool CheckPixelProtocols(const ControllerCaps* rules,
                             const std::string& driver,
                             const nlohmann::json& stringData,
                             const std::map<int, std::string>& portProtocols,
                             bool supportsV5Receivers,
                             bool supportsV4Receivers);

    class PlaylistEntry {
    public:
        std::string sequence;
        std::string media;
        float duration = 0;
    };
    std::map<std::string, PlaylistEntry> sequences;
    nlohmann::json capeInfo;
    std::string tempFileName;
    std::string _prefetchedMetaName;
    std::string _prefetchedMeta;
    int _prefetchedMetaRC = -1;
    std::string baseSeqName;
    FSEQFile *outputFile = nullptr;
    bool outputFileIsOriginal = false;
    uint32_t lastUploadChannelCount = 0;
    FSEQFile::CompressionType lastUploadCompressionType = FSEQFile::CompressionType::none;
    bool lastUploadSparse = false;
    int lastUploadFSEQVersion = 0;
    MediaUploadState lastUploadMediaState = MediaUploadState::None;
    std::string lastUploadMediaName;
    uint64_t lastUploadMediaSize = 0;
    bool lastUploadNoChannels = false;
    std::string uploadProblem;
    void removeTempFile();

    CURL *setupCurl(const std::string &url, bool isGet = true, int timeout = 30000);
    std::string curlInputBuffer;
    
    bool restartNeeded = false;
    // fppd was asked to restart and UpdateChannelRanges hasn't waited for it yet
    bool restartPending = false;
    std::chrono::steady_clock::time_point restartRequestedAt;
    // Answer code of the last GetURLAsString
    int lastResponseCode = 0;
    // CreateModelMemoryMap couldn't read the models already on the FPP, so its
    // result would drop the ones defined there; UploadModels refuses to send it.
    bool modelMapIncomplete = false;
    bool unreachable = false;
    std::string unreachableError;

    bool sysInfoLoaded = false;
};

static inline int case_insensitive_match(std::string s1, std::string s2)
{
    //convert s1 and s2 into lower case strings
    transform(s1.begin(), s1.end(), s1.begin(), ::tolower);
    transform(s2.begin(), s2.end(), s2.begin(), ::tolower);
    if (s1.compare(s2) == 0)
        return 1; //The strings are same
    return 0;     //not matched
}

static inline bool sortByName(const FPP* i, const FPP* j)
{
    std::string lowerI = i->hostName;
    std::string lowerJ = j->hostName;

    std::transform(lowerI.begin(), lowerI.end(), lowerI.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    std::transform(lowerJ.begin(), lowerJ.end(), lowerJ.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    return lowerI < lowerJ;
}

static inline bool sortByIP(const FPP* i, const FPP* j)
{
    return i->ipAddress < j->ipAddress;
}

static inline bool sortByUpload(const FPP* i, const FPP* j) {
    return i->upload > j->upload;
}
