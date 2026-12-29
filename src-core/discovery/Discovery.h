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

#include <string>
#include <functional>
#include <list>
#include <vector>
#include <map>
#include <mutex>
#include <set>
#include <utility>
#include <curl/curl.h>

#include "outputs/ControllerEthernet.h"
#include "outputs/SocketAbstraction.h"
#include <nlohmann/json.hpp>

class OutputManager;
class Discovery;
class BonjourData;

// Interface for Discovery to call back into the UI/platform layer.
// Default implementations are no-ops so headless usage works without a subclass.
class DiscoveryDelegate {
public:
    virtual ~DiscoveryDelegate() = default;

    // Prompt user for credentials. Returns true if user provided them (not cancelled).
    virtual bool PromptForPassword(const std::string& host, std::string& username,
                                   std::string& password, bool& savePassword) { return false; }

    // Retrieve stored password for a service. Returns true if found.
    virtual bool GetStoredPassword(const std::string& service, std::string& user, std::string& pwd) { return false; }

    // Store (or delete if pwd is empty) password for a service. Returns true on success.
    virtual bool StorePassword(const std::string& service, const std::string& user, const std::string& pwd) { return false; }

    // Called periodically during discovery to yield to the UI event loop.
    // Note: not named Yield() to avoid conflict with the Windows Yield macro.
    virtual void YieldToUI() {}
};

// Passes every call through to another delegate, but asks for a password only for hosts
// allowPrompt accepts. A refused prompt counts as cancelled and the host is remembered,
// so the caller can discover again once it wants those hosts.
class PromptFilterDiscoveryDelegate : public DiscoveryDelegate {
public:
    PromptFilterDiscoveryDelegate(DiscoveryDelegate* inner, std::function<bool(const std::string& host)>&& allowPrompt) :
        _inner(inner), _allowPrompt(std::move(allowPrompt)) {}

    bool PromptForPassword(const std::string& host, std::string& username,
                           std::string& password, bool& savePassword) override {
        if (_allowPrompt && !_allowPrompt(host)) {
            std::lock_guard<std::mutex> lock(_refusedLock);
            _refused.insert(host);
            return false;
        }
        return _inner != nullptr && _inner->PromptForPassword(host, username, password, savePassword);
    }
    bool GetStoredPassword(const std::string& service, std::string& user, std::string& pwd) override {
        return _inner != nullptr && _inner->GetStoredPassword(service, user, pwd);
    }
    bool StorePassword(const std::string& service, const std::string& user, const std::string& pwd) override {
        return _inner != nullptr && _inner->StorePassword(service, user, pwd);
    }
    void YieldToUI() override {
        if (_inner != nullptr) {
            _inner->YieldToUI();
        }
    }

    std::set<std::string> TakeRefusedHosts() {
        std::lock_guard<std::mutex> lock(_refusedLock);
        return std::exchange(_refused, {});
    }

private:
    DiscoveryDelegate* _inner;
    std::function<bool(const std::string& host)> _allowPrompt;
    std::mutex _refusedLock;
    std::set<std::string> _refused;
};

class DiscoveredData {
public:
    DiscoveredData() {}
    DiscoveredData(ControllerEthernet *e);
    ~DiscoveredData();

    void SetModel(const std::string &m);
    void SetVendor(const std::string &v);
    void SetVariant(const std::string &v);
    void SetDescription(const std::string &s);
    void SetProxy(const std::string &p);


    ControllerEthernet *controller = nullptr;
    std::string description;
    std::string hostname;
    std::string vendor;
    std::string model;
    std::string variant;
    std::string mode = "bridge";

    std::string version;
    int minorVersion = 0;
    int majorVersion = 0;
    int patchVersion = 0;
    int typeId = 0;
    std::string uuid;

    std::string platform;
    std::string platformModel;
    std::string ranges;
    std::string pixelControllerType;
    std::string panelSize;

    std::string ip;
    std::string proxy;
    std::string username;
    std::string password;
    // the device answered /api/system/info, so the two flags below are what it reported
    bool sysInfoRead = false;
    bool canZipUpload = false;
    // the controller converts FSEQ files compressed with zstd by itself (its sysinfo lists "zstd" under "fseqCompression")
    bool canUploadZstdFseq = false;

    nlohmann::json extraData;
};

class Discovery
{
public:
    Discovery(OutputManager* outputManager, DiscoveryDelegate* delegate = nullptr);
    virtual ~Discovery();
    void Close(bool wait);

    // parallel HTTP requests; delayMs holds the request back that long before it starts
    void AddCurl(const std::string &host, const std::string &url, std::function<bool(int rc, const std::string &buffer, const std::string &errorBuffer)>&& callback, int delayMs = 0);
    // Sends a request that got no answer once more, delayMs from now, and keeps discovery
    // going long enough for its answer.
    void RetryCurl(const std::string &host, const std::string &url, int delayMs, std::function<bool(int rc, const std::string &buffer, const std::string &errorBuffer)>&& callback);
    // A host that has answered something during this discovery, an HTTP request or a ping, is
    // there: a request to it that got no answer is worth sending again.
    void MarkHostAlive(const std::string &host);
    bool IsHostAlive(const std::string &host) const { return aliveHosts.count(host) != 0; }
    // Runs fn once the host has answered something; at once if it already has.
    void WhenHostAlive(const std::string &host, std::function<void()>&& fn);
    // Holds fn back until FinishDeferred(host) is called, or until waitMs from now if it has
    // not been called by then. For a request that should wait for another one's answer
    // without depending on that answer ever coming.
    void Defer(const std::string &host, int waitMs, std::function<void()>&& fn);
    void FinishDeferred(const std::string &host);

    // various protocols that use broadcast or multicast requests
    void AddBroadcast(int port, std::function<void(uint8_t *buffer, int len, const std::string &fromIP)>&& callback);
    void AddMulticast(const std::string &mcAddr, int port, std::function<void(uint8_t *buffer, int len, const std::string &fromIP)>&& callback);

    // bonjour discovery (on platforms that support it)
    void AddBonjour(const std::string &serviceName, std::function<void(const std::string &ipAddress)>&& callback);

    void SendBroadcastData(int port, uint8_t *buffer, int len);
    void SendData(int port, const std::string &host, uint8_t *buffer, int len);

    void Discover();

    DiscoveredData *AddController(ControllerEthernet *c);

    std::vector<DiscoveredData*> &GetResults() { return results; }
    OutputManager *GetOutputManager() const { return _outputManager; }



    DiscoveredData *DetectControllerType(const std::string &ip, const std::string &proxy, const std::string &htmlBuffer);

    DiscoveredData *FindByIp(const std::string &ip, const std::string &hostname = "", bool create = false);
    std::string DescribeHost(const std::string &host);
    DiscoveredData *FindByUUID(const std::string &uuid, const std::string &ip);

    // uuid with surrounding spaces removed, or "" when it does not identify a
    // device (empty, or the "Unknown" FPP reports when it has no id).
    static std::string UsableUUID(const std::string &uuid);

    // How well an address suits a controller on this computer's network; lower is
    // better. Same subnet, then other private networks, then the rest, with VPN
    // (100.64.0.0/10, Tailscale), link-local and loopback addresses last.
    static int AddressRank(const std::string &ip, const std::list<std::string> &localIPs);

    // Leaves one address in the results for each device (by uuid) that answered on
    // several, so the caller handles it once. The address of a configured controller
    // is kept without checking it; otherwise the best ranked one that reachable()
    // accepts (default: IPOutput::Ping). Without a reachable address the device is
    // removed. Call after Discover() and before MatchConfiguredController().
    void MergeDeviceAddresses(std::function<bool(const DiscoveredData&)> reachable = nullptr);

    // Gives the discovered controller its device's uuid and records it on the
    // configured controller at the same IP when that one has none yet. When the
    // uuid belongs to a configured controller at another IP, that is the same
    // device on a new address (DHCP): its IP is updated, unless it is set by
    // hostname, and it is returned so the caller does not add the device again.
    // Returns nullptr otherwise, or when the device answers on several IPs.
    // configuredChanged is set when a configured controller was changed.
    ControllerEthernet *MatchConfiguredController(DiscoveredData *discovered, bool *configuredChanged = nullptr);
private:
    bool HandleAuth(const std::string &host, CURL* curl, int authStatus);

    class DatagramData {
    public:
        DatagramData(int port, std::function<void(uint8_t *buffer, int len, const std::string &fromIP)> & cb);
        DatagramData(const std::string &mc, int port, std::function<void(uint8_t *buffer, int len, const std::string &fromIP)> & cb);
        ~DatagramData();

        int port;
        std::list<sockets::UDPSocket *> sockets;
        std::list<std::function<void(uint8_t *buffer, int len, const std::string &fromIP)>> callbacks;

    private:
        void Init(const std::string &mc, int port);
    };
    class CurlData {
    public:
        CurlData() {}
        ~CurlData();
        // 0 = none, 1 = prompted password, 2 = stored password, 3 = declined (don't prompt again)
        int authStatus = 0;
        std::set<std::string> urls;
    };

    OutputManager *_outputManager;
    DiscoveryDelegate _defaultDelegate;
    DiscoveryDelegate *_delegate;

    std::map<std::string, CurlData*> https;
    std::set<std::string> aliveHosts;
    std::map<std::string, std::vector<std::function<void()>>> whenAlive;
    struct Deferred {
        std::string host;
        uint64_t dueMs;
        std::function<void()> fn;
    };
    std::list<Deferred> deferred;
    std::set<std::string> deferredDone; // hosts FinishDeferred has been called for
    // Runs what is due (every entry of host when one is given). True if anything ran.
    bool RunDeferred(uint64_t nowMs, const std::string *host);
    std::list<DatagramData *> datagrams;
    std::list<BonjourData *> bonjours;
    std::vector<DiscoveredData*> results;
    bool finished = false;

    uint64_t discoveryFinishTime;
};
