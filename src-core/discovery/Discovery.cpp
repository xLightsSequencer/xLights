/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#ifndef _WIN32
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <arpa/inet.h>
#else
#include <WS2tcpip.h>
#endif

#include "Discovery.h"
#include "UtilFunctions.h"

// This stuff is excluded from xSchedule build and this #define is only present in non xLights builds
#ifndef EXCLUDENETWORKUI
#include "controllers/ControllerCaps.h"
#include "controllers/SanDevices.h"
#include "controllers/Falcon.h"
#include "controllers/PowerDMX.h"
#endif

#include <log.h>

#include "utils/CurlManager.h"

#include "outputs/IPOutput.h"
#include "outputs/OutputManager.h"
#include "utils/ip_utils.h"

#if __has_include(<dns_sd.h>)
// if the dns_sd include header is available, we can do the bonjour discovery
#include <dns_sd.h>
#endif

// On Windows (where Apple's dns_sd.h is normally absent) use the native
// DNS-SD / mDNS API in <windns.h> instead. macOS uses dns_sd.h above and
// Linux uses it too (via the avahi-compat-libdns_sd shim), so this path is
// Windows-only.
#if defined(_WIN32) && !defined(_DNS_SD_H)
#define XL_USE_WINDNS 1
#include <windns.h>
#include <mutex>
#include <memory>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <tuple>

DiscoveredData::DiscoveredData(ControllerEthernet *e) {
    controller = e;
    ip = e->GetResolvedIP();
    hostname = e->GetIP();
    description = e->GetDescription();
    vendor = e->GetVendor();
    model = e->GetModel();
    variant = e->GetVariant();
    proxy = e->GetFPPProxy();
}
void DiscoveredData::SetModel(const std::string &m) {
    model = m;
    if (controller) {
        controller->SetModel(m);
    }
}
void DiscoveredData::SetVendor(const std::string &v) {
    vendor = v;
    if (controller) {
        controller->SetVendor(v);
    }
}

void DiscoveredData::SetVariant(const std::string &v) {
    variant = v;
    if (controller) {
        controller->SetVariant(v);
    }
}

void DiscoveredData::SetDescription(const std::string &s) {
    description = s;
    if (controller) {
        controller->SetDescription(s);
    }
}

void DiscoveredData::SetProxy(const std::string &p) {
    proxy = p;
    if (controller) {
        controller->SetFPPProxy(p);
    }
}

DiscoveredData::~DiscoveredData() {
    if (controller) {
        delete controller;
    }
}

Discovery::DatagramData::DatagramData(int p, std::function<void(uint8_t *buffer, int len, const std::string &fromIP)> & cb) : port(p) {
    callbacks.push_back(cb);
    Init("", p);
}

Discovery::DatagramData::DatagramData(const std::string &mc, int p, std::function<void(uint8_t *buffer, int len, const std::string &fromIP)> & cb) : port(p) {
    callbacks.push_back(cb);
    Init(mc, p);
}

void Discovery::DatagramData::Init(const std::string &mc, int port) {
    // Main socket bound to ANY:port for receiving
    auto* mainSocket = new sockets::UDPSocket();
    if (mainSocket->Open(true) && mainSocket->Bind("", port, true)) {
        sockets.push_back(mainSocket);
    } else {
        delete mainSocket;
    }

    // Per-interface sockets for sending broadcasts out each NIC
    auto const localIPs = ip_utils::GetLocalIPs();
    for (const auto& ip : localIPs) {
        if (ip == "127.0.0.1") {
            continue;
        }
        auto* sock = new sockets::UDPSocket();
        if (sock->Open(true) && sock->Bind(ip, 0, false)) {
            sockets.push_back(sock);
        } else {
            delete sock;
        }
    }

    if (!mc.empty()) {
        for (auto* sock : sockets) {
            sock->JoinMulticast(mc);
        }
    }
}

Discovery::DatagramData::~DatagramData() {
    for (auto* sock : sockets) {
        sock->Close();
        delete sock;
    }
}


#ifdef XL_USE_WINDNS
struct WinMDNSState;
#endif

class BonjourData {
public:
    BonjourData(const std::string &n, std::function<void(const std::string &ipAddress)>& callback);
    ~BonjourData();

    void handleEvents();

    std::string serviceName;
    std::list<std::function<void(const std::string &ipAddress)>> callbacks;
    void invokeCallbacks(const std::string &ip);

#ifdef _DNS_SD_H
    std::list<DNSServiceRef> bonjourRefs;
#elif defined(XL_USE_WINDNS)
    std::shared_ptr<WinMDNSState> state;
    std::shared_ptr<WinMDNSState>* browseCtx = nullptr;
    std::wstring browseQuery; // backing storage for browseRequest.QueryName
    // DnsServiceBrowse keeps using the request until the browse is cancelled, so it
    // can't be a stack local in the constructor.
    DNS_SERVICE_BROWSE_REQUEST browseRequest{};
    DNS_SERVICE_CANCEL browseCancel{};
    bool browsing = false;
#endif
};

#ifdef _DNS_SD_H
static void bonjourDNSCallBack(DNSServiceRef sdRef, DNSServiceFlags flags, uint32_t interfaceIndex, DNSServiceErrorType errorCode,
    const char *fullname, uint16_t rrtype, uint16_t rrclass, uint16_t rdlen, const void *rdata, uint32_t ttl, void *context) {

    if (errorCode != kDNSServiceErr_NoError || (flags & kDNSServiceFlagsAdd) == 0
        || rrtype != kDNSServiceType_A || rdata == nullptr || rdlen != sizeof(struct in_addr)) {
        return;
    }
    struct in_addr addr;
    std::memcpy(&addr, rdata, sizeof(addr));
    char buf[INET_ADDRSTRLEN];
    if (inet_ntop(AF_INET, &addr, buf, sizeof(buf)) == nullptr) {
        return;
    }
    std::string ip = buf;
    if (ip != "0.0.0.0") {
        BonjourData *bj = (BonjourData*)context;
        bj->invokeCallbacks(ip);
    }
}

static void bonjourReplyCallBack(DNSServiceRef sdRef, DNSServiceFlags flags, uint32_t interfaceIndex, DNSServiceErrorType errorCode,
    const char *fullname, const char *hosttarget, uint16_t port, uint16_t txtLen, const unsigned char *txtRecord, void *context) {
    // An explicit A-record query rather than DNSServiceGetAddrInfo: Linux's
    // avahi-compat shim implements the former but not the latter, and discovery
    // only ever uses the IPv4 address.
    DNSServiceRef ipRef = nullptr;
    if (DNSServiceQueryRecord(&ipRef, 0, interfaceIndex, hosttarget, kDNSServiceType_A, kDNSServiceClass_IN,
                              bonjourDNSCallBack, context) == kDNSServiceErr_NoError) {
        BonjourData *bj = (BonjourData*)context;
        bj->bonjourRefs.push_back(ipRef);
    }
}
static void BonjourBrowseCallBack(DNSServiceRef service, DNSServiceFlags flags, uint32_t interfaceIndex, DNSServiceErrorType errorCode,
                                  const char * name, const char * type, const char * domain, void * context) {
    DNSServiceRef serviceRef = nullptr;
    if (DNSServiceResolve(&serviceRef, 0, interfaceIndex, name, type, domain, bonjourReplyCallBack, context) == kDNSServiceErr_NoError) {
        BonjourData *bj = (BonjourData*)context;
        bj->bonjourRefs.push_back(serviceRef);
    }
}
#endif

#ifdef XL_USE_WINDNS
namespace {
typedef DNS_STATUS (WINAPI *PFN_DnsServiceBrowse)(PDNS_SERVICE_BROWSE_REQUEST, PDNS_SERVICE_CANCEL);
typedef DNS_STATUS (WINAPI *PFN_DnsServiceBrowseCancel)(PDNS_SERVICE_CANCEL);
typedef DNS_STATUS (WINAPI *PFN_DnsServiceResolve)(PDNS_SERVICE_RESOLVE_REQUEST, PDNS_SERVICE_CANCEL);
typedef VOID (WINAPI *PFN_DnsServiceFreeInstance)(PDNS_SERVICE_INSTANCE);
typedef VOID (WINAPI *PFN_DnsRecordListFree)(PDNS_RECORD, DNS_FREE_TYPE);

struct WinDnsApi {
    PFN_DnsServiceBrowse browse = nullptr;
    PFN_DnsServiceBrowseCancel browseCancel = nullptr;
    PFN_DnsServiceResolve resolve = nullptr;
    PFN_DnsServiceFreeInstance freeInstance = nullptr;
    PFN_DnsRecordListFree recordListFree = nullptr;
    bool ok = false;
};

// The DnsService* DNS-SD functions only exist on Windows 10 1703+. Resolve
// them dynamically so xLights still launches (just without mDNS discovery) on
// older Windows where a static import would fail to load the whole process.
const WinDnsApi& GetWinDnsApi() {
    static const WinDnsApi api = []() {
        WinDnsApi a;
        if (HMODULE h = LoadLibraryW(L"dnsapi.dll")) {
            a.browse = (PFN_DnsServiceBrowse)GetProcAddress(h, "DnsServiceBrowse");
            a.browseCancel = (PFN_DnsServiceBrowseCancel)GetProcAddress(h, "DnsServiceBrowseCancel");
            a.resolve = (PFN_DnsServiceResolve)GetProcAddress(h, "DnsServiceResolve");
            a.freeInstance = (PFN_DnsServiceFreeInstance)GetProcAddress(h, "DnsServiceFreeInstance");
            a.recordListFree = (PFN_DnsRecordListFree)GetProcAddress(h, "DnsRecordListFree");
            a.ok = a.browse && a.browseCancel && a.resolve && a.freeInstance && a.recordListFree;
        }
        return a;
    }();
    return api;
}
}

// Shared state between a BonjourData and its in-flight async DnsService
// callbacks (which run on OS thread-pool threads). Held via shared_ptr by both
// sides so it outlives the BonjourData until every outstanding resolve callback
// has fired; `active` is cleared on teardown so those late callbacks become
// no-ops instead of touching a destroyed object.
struct WinMDNSState {
    std::mutex mtx;
    bool active = true;
    std::vector<std::string> pendingIps;
    std::set<std::wstring> seenInstances;
};

namespace {
// DnsServiceResolve keeps using the request after returning DNS_REQUEST_PENDING,
// so it lives here, owned until the completion callback, not on the caller's stack.
struct WinResolveCtx {
    std::shared_ptr<WinMDNSState> state;
    std::wstring name; // backing storage for req.QueryName
    DNS_SERVICE_RESOLVE_REQUEST req{};
    DNS_SERVICE_CANCEL cancel{};
};

// Called once per DnsServiceResolve, on a thread-pool thread.
void WinResolveCallback(DWORD status, PVOID context, PDNS_SERVICE_INSTANCE instance) {
    std::unique_ptr<WinResolveCtx> ctx(static_cast<WinResolveCtx*>(context));
    if (instance) {
        if (status == ERROR_SUCCESS && instance->ip4Address) {
            in_addr addr;
            addr.S_un.S_addr = *instance->ip4Address;
            char buf[INET_ADDRSTRLEN] = { 0 };
            if (inet_ntop(AF_INET, &addr, buf, sizeof(buf)) != nullptr && strcmp(buf, "0.0.0.0") != 0) {
                std::lock_guard<std::mutex> lk(ctx->state->mtx);
                if (ctx->state->active) {
                    ctx->state->pendingIps.emplace_back(buf);
                }
            }
        }
        GetWinDnsApi().freeInstance(instance);
    }
}

// Called (possibly repeatedly) as DnsServiceBrowse finds service instances.
void WinBrowseCallback(DWORD status, PVOID context, PDNS_RECORD records) {
    auto state = *static_cast<std::shared_ptr<WinMDNSState>*>(context);
    if (status == ERROR_SUCCESS) {
        // DnsService* APIs are wide-only, so the records are always DNS_RECORDW
        // regardless of the build's UNICODE setting.
        for (auto* rec = (DNS_RECORDW*)records; rec != nullptr; rec = rec->pNext) {
            if (rec->wType != DNS_TYPE_PTR || rec->Data.PTR.pNameHost == nullptr) {
                continue;
            }
            std::wstring instance = rec->Data.PTR.pNameHost;
            {
                std::lock_guard<std::mutex> lk(state->mtx);
                if (!state->active) {
                    break;
                }
                if (!state->seenInstances.insert(instance).second) {
                    continue; // already resolving/resolved this instance
                }
            }
            auto* ctx = new WinResolveCtx();
            ctx->state = state;
            ctx->name = instance;
            ctx->req.Version = DNS_QUERY_REQUEST_VERSION1;
            ctx->req.QueryName = const_cast<PWSTR>(ctx->name.c_str());
            ctx->req.pResolveCompletionCallback = WinResolveCallback;
            ctx->req.pQueryContext = ctx;
            DNS_STATUS s = GetWinDnsApi().resolve(&ctx->req, &ctx->cancel);
            if (s != DNS_REQUEST_PENDING && s != ERROR_SUCCESS) {
                delete ctx; // completion callback will not fire
            }
        }
    }
    if (records) {
        GetWinDnsApi().recordListFree(records, DnsFreeRecordList);
    }
}
}
#endif

BonjourData::BonjourData(const std::string &n, std::function<void(const std::string &ipAddress)>& callback) : serviceName(n) {
    callbacks.push_back(callback);
#ifdef _DNS_SD_H
    DNSServiceRef serviceRef;
    DNSServiceErrorType err = DNSServiceBrowse(&serviceRef, 0, 0, serviceName.c_str(), nullptr,
                                               &BonjourBrowseCallBack, this);
    if (kDNSServiceErr_NoError == err)  {
        bonjourRefs.push_back(serviceRef);
    }
#elif defined(XL_USE_WINDNS)
    const WinDnsApi& api = GetWinDnsApi();
    if (!api.ok) {
        return; // pre-1703 Windows: no mDNS, broadcast/multicast discovery still runs
    }
    state = std::make_shared<WinMDNSState>();
    // mDNS browse wants the fully-qualified service type, e.g. "_fppd._udp.local"
    browseQuery.assign(serviceName.begin(), serviceName.end()); // serviceName is ASCII
    if (browseQuery.find(L".local") == std::wstring::npos) {
        browseQuery += L".local";
    }
    browseCtx = new std::shared_ptr<WinMDNSState>(state);
    browseRequest.Version = DNS_QUERY_REQUEST_VERSION1;
    browseRequest.pBrowseCallback = WinBrowseCallback;
    browseRequest.pQueryContext = browseCtx;
    browseRequest.QueryName = const_cast<PWSTR>(browseQuery.c_str());
    DNS_STATUS s = api.browse(&browseRequest, &browseCancel);
    browsing = (s == DNS_REQUEST_PENDING || s == ERROR_SUCCESS);
    if (!browsing) {
        delete browseCtx;
        browseCtx = nullptr;
    }
#endif
}
BonjourData::~BonjourData() {
#ifdef _DNS_SD_H
    for (auto &ref : bonjourRefs) {
        DNSServiceRefDeallocate(ref);
    }
    bonjourRefs.clear();
#elif defined(XL_USE_WINDNS)
    if (state) {
        {
            std::lock_guard<std::mutex> lk(state->mtx);
            state->active = false; // make any late resolve callbacks no-ops
        }
        if (browsing) {
            // The final ERROR_CANCELLED callback is delivered before this returns and
            // none follow, so after it the context holding our shared_ptr to the state,
            // the request and the cancel handle can all be released.
            GetWinDnsApi().browseCancel(&browseCancel);
        }
    }
    delete browseCtx;
    browseCtx = nullptr;
    // Outstanding resolves still hold their own shared_ptr<WinMDNSState> via
    // WinResolveCtx; the state stays alive until each completion callback fires
    // (and frees its context), at which point it sees active==false and does nothing.
#endif
}
void BonjourData::handleEvents() {
#ifdef _DNS_SD_H
    fd_set fds;
    FD_ZERO( &fds );

    for (auto &ref : bonjourRefs) {
        auto sock = DNSServiceRefSockFD(ref);
        FD_SET(sock, &fds );
    }

    struct timeval tv;

    tv.tv_sec = 0;
    tv.tv_usec = 5000;
    if (select( FD_SETSIZE, &fds, 0, 0, &tv ) > 0 ) {
        for (auto &ref : bonjourRefs) {
            auto sock = DNSServiceRefSockFD(ref);
            if (FD_ISSET( sock, &fds ) != 0) {
                DNSServiceProcessResult(ref);
            }
        }
    }
#elif defined(XL_USE_WINDNS)
    // The Windows DnsService* APIs deliver results asynchronously on their own
    // threads; here we just drain whatever IPs they've found and dispatch them
    // on the discovery thread.
    if (!state) {
        return;
    }
    std::vector<std::string> ips;
    {
        std::lock_guard<std::mutex> lk(state->mtx);
        ips.swap(state->pendingIps);
    }
    for (const auto& ip : ips) {
        invokeCallbacks(ip);
    }
#endif
}
void BonjourData::invokeCallbacks(const std::string &ip) {
    for (auto &cb : callbacks) {
        cb(ip);
    }
}



Discovery::Discovery(OutputManager* outputManager, DiscoveryDelegate* delegate)
    : _outputManager(outputManager), _delegate(delegate ? delegate : &_defaultDelegate) {
}

Discovery::~Discovery() {
    Close(true);
    for (size_t x = 0; x < results.size(); ++x) {
        delete results[x];
    }
}

void Discovery::Close(bool wait) {
    if (wait) {
        while (CurlManager::INSTANCE.processCurls(CurlManager::PUMP_WAIT_MS)) {
            _delegate->YieldToUI();
        }
    }
    for (auto &dg : datagrams) {
        delete dg;
    }
    datagrams.clear();
    for (auto &bj : bonjours) {
        delete bj;
    }
    bonjours.clear();
    if (!CurlManager::INSTANCE.processCurls()) {
        for (auto &h : https ) {
            delete h.second;
        }
        https.clear();
    }
}


Discovery::CurlData::~CurlData() {
}

void Discovery::MarkHostAlive(const std::string &host) {
    if (!aliveHosts.insert(host).second) {
        return;
    }
    auto it = whenAlive.find(host);
    if (it == whenAlive.end()) {
        return;
    }
    auto fns = std::move(it->second);
    whenAlive.erase(it);
    for (auto &fn : fns) {
        fn();
    }
}

void Discovery::WhenHostAlive(const std::string &host, std::function<void()>&& fn) {
    if (IsHostAlive(host)) {
        fn();
    } else {
        whenAlive[host].push_back(std::move(fn));
    }
}

void Discovery::Defer(const std::string &host, int waitMs, std::function<void()>&& fn) {
    if (deferredDone.count(host) != 0) {
        // what it would wait for has already happened
        fn();
        return;
    }
    deferred.push_back(Deferred{ host, static_cast<uint64_t>(GetCurrentTimeMillis() + waitMs), std::move(fn) });
}

void Discovery::FinishDeferred(const std::string &host) {
    deferredDone.insert(host);
    RunDeferred(0, &host);
}

bool Discovery::RunDeferred(uint64_t nowMs, const std::string *host) {
    std::vector<std::function<void()>> due;
    for (auto it = deferred.begin(); it != deferred.end();) {
        if (host != nullptr ? it->host == *host : it->dueMs <= nowMs) {
            due.push_back(std::move(it->fn));
            it = deferred.erase(it);
        } else {
            ++it;
        }
    }
    for (auto &fn : due) {
        fn();
    }
    return !due.empty();
}

void Discovery::RetryCurl(const std::string &host, const std::string &url, int delayMs, std::function<bool(int rc, const std::string &buffer, const std::string &errorBuffer)>&& callback) {
    auto it = https.find(host);
    if (it != https.end() && it->second != nullptr) {
        // the key AddCurl stores: the host with its web port, an IPv6 address in brackets
        it->second->urls.erase("http://" + ip_utils::WebHost(host) + url);
    }
    // the delay, a connection and the answer
    uint64_t const until = GetCurrentTimeMillis() + delayMs + 4000;
    if (until > discoveryFinishTime) {
        discoveryFinishTime = until;
    }
    AddCurl(host, url, std::move(callback), delayMs);
}

void Discovery::AddCurl(const std::string &host, const std::string &url, std::function<bool(int rc, const std::string &buffer, const std::string &errorBuffer)>&& callback, int delayMs) {
    auto logger = spdlog::get("curl");
    std::string furl = "http://" + ip_utils::WebHost(host) + url;
    Discovery::CurlData *data = https[host];
    if (data == nullptr) {
        https[host] = new Discovery::CurlData();
        data = https[host];
    }
    if (data->urls.find(furl) != data->urls.end()) {
        //already querying this URL, we don't need to do it again
        return;
    }
    data->urls.insert(furl);
    CURL *curl = CurlManager::INSTANCE.createCurl(furl);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 3000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 10000L);

    std::string hostDesc = DescribeHost(host);
    logger->info("Discovery Adding CURL - URL: {}  Host: {}    Method: GET", furl.c_str(), hostDesc.c_str());

    int authStatus = data->authStatus;
    CurlManager::INSTANCE.addCURL(furl, curl, [this, url, furl, host, hostDesc, callback, authStatus, data, logger](CURL* c) {
        if (finished) {
            return;
        }
        CurlManager::CurlPrivateData* cpd = nullptr;
        long rc = 0;
        curl_easy_getinfo(c, CURLINFO_PRIVATE, &cpd);
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &rc);
        if (rc != 0) {
            MarkHostAlive(host);
        }

        logger->info("    Discovery CURL Callback - URL: {}  Host: {}  RC: {}    Size: {}", furl.c_str(), hostDesc.c_str(), rc, cpd ? cpd->resp.size() : -1);
        if (rc == 401) {
            if (HandleAuth(host, c, authStatus) || (authStatus != data->authStatus && data->authStatus != 3)) {
                data->urls.erase(furl);
                AddCurl(host, url, [callback, furl](int rc, const std::string &buffer, const std::string &errorBuffer) {
                    return callback(rc, buffer, errorBuffer);
                });
            } else {
                logger->info("    Discovery CURL Callback - Unauthorized");
            }
        } else {
            std::string resp(reinterpret_cast<char*>(cpd->resp.data()), cpd->resp.size());
            callback(rc, resp, cpd->errorResp);
        }
    }, true, delayMs);
}

bool Discovery::HandleAuth(const std::string &host, CURL* curl, int origAuthStatus) {
    // we need to authenticate and redo
    Discovery::CurlData *data = https[host];
    if (data->authStatus == 3) {
        return false;
    }
    if (origAuthStatus != 0) {
        // still 401 so password must not be correct, remove it and re-prompt
        data->authStatus = 0;
        _delegate->StorePassword(host, "admin", "");
    }
    if (data->authStatus == 0) {
        bool handled = false;
        std::string ip = host;
        CurlManager::INSTANCE.setProcessCallbacks(false);
        if (data->authStatus != 2) {
            std::string username;
            std::string password;
            if (_delegate->GetStoredPassword(host, username, password)) {
                if (!password.empty()) {
                    data->authStatus = 2;
                    CurlManager::INSTANCE.setHostUsernamePassword(ip_utils::WebHost(host), username, password);
                    //redo
                    handled = true;
                }
            }
        }
        if (!handled && host == "localhost") {
            // localhost is always probed in case FPP runs on this machine; other local
            // web servers (e.g. AdGuard Home) answer 401 and must not trigger a prompt
            spdlog::get("curl")->info("    Discovery - localhost requires authentication, skipping");
            data->authStatus = 3;
        } else if (!handled) {
            std::string username = "admin";
            std::string password;
            bool savePassword = false;
            // the modal prompt must not eat into the discovery time budget
            uint64_t promptStart = GetCurrentTimeMillis();
            bool ok = _delegate->PromptForPassword(ip, username, password, savePassword);
            uint64_t now = GetCurrentTimeMillis();
            discoveryFinishTime += now - promptStart;
            if (ok) {
                if (savePassword) {
                    _delegate->StorePassword(ip, username, password);
                }
                CurlManager::INSTANCE.setHostUsernamePassword(ip_utils::WebHost(host), username, password);
                handled = true;
                discoveryFinishTime = std::max(discoveryFinishTime, now + 10000L);
                data->authStatus = 1;
            } else {
                data->authStatus = 3;
            }
        }
        CurlManager::INSTANCE.setProcessCallbacks(true);
        return handled;
    }
    return false;
}

void Discovery::AddMulticast(const std::string &mcAddr, int port, std::function<void(uint8_t *buffer, int len, const std::string &fromIP)>&& callback) {
    //if port already exists, just add the callback
    for (auto &a : datagrams) {
        if (port == a->port) {
            a->callbacks.push_back(callback);
            return;
        }
    }
    // doesn't, need to create the sockets and such
    DatagramData *dg = new DatagramData(mcAddr, port, callback);
    datagrams.push_back(dg);
}

void Discovery::AddBroadcast(int port, std::function<void(uint8_t *buffer, int len, const std::string &fromIP)>&& callback) {
    //if port already exists, just add the callback
    for (auto &a : datagrams) {
        if (port == a->port) {
            a->callbacks.push_back(callback);
            return;
        }
    }
    // doesn't, need to create the sockets and such
    DatagramData *dg = new DatagramData(port, callback);
    datagrams.push_back(dg);
}
void Discovery::AddBonjour(const std::string &serviceName, std::function<void(const std::string &ipAddress)>&& callback) {
    //if port already exists, just add the callback
    for (auto &a : bonjours) {
        if (serviceName == a->serviceName) {
            a->callbacks.push_back(callback);
            return;
        }
    }
    BonjourData *dg = new BonjourData(serviceName, callback);
    bonjours.push_back(dg);
}


void Discovery::SendBroadcastData(int port, uint8_t *buffer, int len) {
    for (auto &a : datagrams) {
        if (port == a->port) {
            for (auto* s : a->sockets) {
                s->SendTo("255.255.255.255", port, buffer, len);
            }
        }
    }
}

void Discovery::SendData(int port, const std::string &host, uint8_t *buffer, int len) {
    for (auto &a : datagrams) {
        if (port == a->port) {
            // only need to send on the first socket as it's routed via the hostname
            a->sockets.front()->SendTo(host, port, buffer, len);
        }
    }
}
DiscoveredData *Discovery::AddController(ControllerEthernet *c) {
    DiscoveredData *dd = new DiscoveredData(c);
    results.push_back(dd);

    std::string ipaddr = c->GetResolvedIP();
    DiscoveredData *byIp = FindByIp(ipaddr);
    if (byIp == dd) {
        //first time, probe
        AddCurl(ipaddr, "/", [ipaddr, c, this] (int rc, const std::string &buffer, const std::string &errorBuffer) {
            if (rc == 200) {
                DetectControllerType(ipaddr, c->GetFPPProxy(), buffer);
            }
            return true;
        });
    }
    return dd;
}

std::string Discovery::DescribeHost(const std::string &host) {
    DiscoveredData *dd = FindByIp(host);
    if (dd == nullptr) {
        return host;
    }
    std::string ip = dd->ip.empty() ? host : dd->ip;
    if (!dd->hostname.empty() && dd->hostname != ip) {
        return ip + " (" + dd->hostname + ")";
    }
    return ip;
}

DiscoveredData *Discovery::FindByIp(const std::string &ip, const std::string &hn, bool create) {
    std::string host = ((hn == "") ? ip : hn);

    //first check direct IP address match
    for (auto a : results) {
        if (a->ip == ip || a->hostname == ip) {
            return a;
        }
    }
    // now attempt hostname matching
    for (auto a : results) {
        if (a->hostname == host && (a->ip == "" || ip == "")) {
            return a;
        }
    }
    if (create) {
        DiscoveredData *dd = new DiscoveredData();
        dd->ip = ip;
        dd->hostname = hn;
        results.push_back(dd);
        return dd;
    }
    return nullptr;
}

DiscoveredData *Discovery::FindByUUID(const std::string &uuid, const std::string &ip) {
    if (uuid != "") {
        for (auto a : results) {
            if (a->uuid == uuid) {
                // A system's self-reported entry in its own multiSyncSystems list (FPP10+)
                // can come back with address "127.0.0.1" instead of its real IP. Treat that
                // like an unspecified IP so it merges into the already-discovered instance
                // rather than spawning a duplicate "127.0.0.1" controller.
                if (ip == "" || ip == "127.0.0.1" || ip == a->ip) {
                    return a;
                }
            }
        }
    }
    return nullptr;
}


std::string Discovery::UsableUUID(const std::string &uuid) {
    std::string u = Trim(uuid);
    if (Lower(u) == "unknown") {
        return "";
    }
    return u;
}

int Discovery::AddressRank(const std::string &ip, const std::list<std::string> &localIPs) {
    unsigned int a = 0, b = 0, c = 0, d = 0;
    if (ip_utils::IsIPv6(ip) || sscanf(ip.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) != 4) {
        return 2;
    }
    if ((a == 100 && b >= 64 && b <= 127) || (a == 169 && b == 254)) {
        return 3;
    }
    if (a == 127) {
        return 4;
    }
    for (const auto& local : localIPs) {
        const std::string mask = ip_utils::GetLocalIPv4Netmask(local);
        if (ip_utils::IsInSameSubnet(ip, local, mask.empty() ? "255.255.255.0" : mask)) {
            return 0;
        }
    }
    if (a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168)) {
        return 1;
    }
    return 2;
}

void Discovery::MergeDeviceAddresses(std::function<bool(const DiscoveredData&)> reachable) {
    if (_outputManager == nullptr) {
        return;
    }
    if (!reachable) {
        reachable = [](const DiscoveredData& d) {
            // ICMP on Windows (PING_OK), an HTTP GET elsewhere or through a proxy (PING_WEBOK)
            const auto res = IPOutput::Ping(d.ip, d.proxy);
            return res == Output::PINGSTATE::PING_OK || res == Output::PINGSTATE::PING_WEBOK;
        };
    }

    std::map<std::string, std::vector<DiscoveredData*>> devices;
    for (auto r : results) {
        const std::string uuid = UsableUUID(r->uuid);
        if (r->controller != nullptr && !r->ip.empty() && !uuid.empty()) {
            devices[uuid].push_back(r);
        }
    }

    const auto localIPs = ip_utils::GetLocalIPs();
    std::set<DiscoveredData*> dropped;
    for (auto& [uuid, found] : devices) {
        std::set<std::string> ips;
        std::set<std::string> keep;
        std::set<std::string> taken; // configured for a different device
        for (auto r : found) {
            ips.insert(r->ip);
            for (auto c : _outputManager->GetControllers(r->ip)) {
                if (c->GetUUID().empty() || c->GetUUID() == uuid) {
                    keep.insert(r->ip);
                } else {
                    taken.insert(r->ip);
                }
            }
        }
        if (ips.size() < 2) {
            continue;
        }
        if (keep.empty()) {
            auto rank = [&](const DiscoveredData* r) {
                return std::make_tuple(taken.count(r->ip), AddressRank(r->ip, localIPs), !r->proxy.empty());
            };
            std::stable_sort(found.begin(), found.end(), [&](auto a, auto b) { return rank(a) < rank(b); });
            auto best = std::find_if(found.begin(), found.end(), [&](auto r) { return reachable(*r); });
            if (best != found.end()) {
                keep.insert((*best)->ip);
            }
        }
        for (auto r : found) {
            if (keep.count(r->ip) == 0) {
                spdlog::info("Discovery: ignoring {} ({}): {}", r->ip, r->hostname,
                             keep.empty() ? "none of the device's addresses is reachable" : "the device is also at " + *keep.begin());
                dropped.insert(r);
            }
        }
    }

    std::erase_if(results, [&](auto r) { return dropped.count(r) != 0; });
    for (auto r : dropped) {
        delete r;
    }
}

ControllerEthernet *Discovery::MatchConfiguredController(DiscoveredData *discovered, bool *configuredChanged) {
    if (discovered == nullptr || discovered->controller == nullptr || _outputManager == nullptr) {
        return nullptr;
    }
    const std::string uuid = UsableUUID(discovered->uuid);
    if (uuid.empty()) {
        return nullptr;
    }
    ControllerEthernet *found = discovered->controller;
    found->SetUUID(uuid);

    // A device answering on several addresses (wifi and wired) cannot say which
    // one the configured controller should use.
    for (auto r : results) {
        if (r != discovered && r->controller != nullptr && r->ip != discovered->ip && UsableUUID(r->uuid) == uuid) {
            return nullptr;
        }
    }

    auto atIp = _outputManager->GetControllers(found->GetIP());
    atIp.remove(found);
    if (!atIp.empty()) {
        if (atIp.size() == 1 && atIp.front()->GetUUID().empty()) {
            atIp.front()->SetUUID(uuid);
            if (configuredChanged != nullptr) {
                *configuredChanged = true;
            }
        }
        return nullptr;
    }

    for (auto c : _outputManager->GetControllers()) {
        auto eth = dynamic_cast<ControllerEthernet*>(c);
        if (eth == nullptr || eth == found || eth->GetUUID() != uuid) {
            continue;
        }
        if (!ip_utils::IsValidHostname(eth->GetIP()) && eth->GetIP() != found->GetIP()) {
            spdlog::info("Discovery: {} ({}) moved from {} to {}", eth->GetName(), uuid, eth->GetIP(), found->GetIP());
            eth->SetIP(found->GetIP());
            if (configuredChanged != nullptr) {
                *configuredChanged = true;
            }
        }
        return eth;
    }
    return nullptr;
}

DiscoveredData* Discovery::DetectControllerType(const std::string &ip, const std::string &proxy, const std::string &htmlBuffer) {
#ifndef EXCLUDENETWORKUI
    if (htmlBuffer.find("SanDevices SACN") != std::string::npos && htmlBuffer.find("Pixel Controller") != std::string::npos) {
        //SanDevices
        DiscoveredData *cd = FindByIp(ip);
        ControllerEthernet *ce = cd ? cd->controller : nullptr;
        SanDevices sand(ip, proxy);
        if (sand.IsConnected()) {
            if (!ce) {
                ce = new ControllerEthernet(_outputManager, false);
                ce->SetProtocol(OUTPUT_E131);
                ce->SetIP(ip);
                ce->SetFPPProxy(proxy);
                if (!cd) {
                    cd = AddController(ce);
                }
            }
            cd->SetVendor("SanDevices");
            cd->SetModel(sand.GetModel());
            auto variants = ControllerCaps::GetVariants(CONTROLLER_ETHERNET, "SanDevices", sand.GetModel());
            if (variants.front() != "") {
                if (sand.GetVersion()[0] == '5') {
                    cd->SetVariant("5.x Firmware");
                } else {
                    cd->SetVariant("4.x Firmware");
                }
            }
            cd->version = sand.GetVersion();
            cd->platform = "SanDevices";
            return cd;
        }
    } else if (htmlBuffer.find("pixelcontroller.com") != std::string::npos
               || htmlBuffer.find("f16v2.js") != std::string::npos
               || htmlBuffer.find("css/falcon.css") != std::string::npos
               || htmlBuffer.find("js/cntrlr_") != std::string::npos) {
        DiscoveredData *cd = FindByIp(ip);
        ControllerEthernet *ce = cd ? cd->controller : nullptr;
        Falcon falc(ip, proxy);
        if (falc.IsConnected()) {
            if (!ce) {
                ce = new ControllerEthernet(_outputManager, false);
                ce->SetProtocol(OUTPUT_E131);
                ce->SetIP(ip);
                ce->SetFPPProxy(proxy);
                if (!cd) {
                    cd = AddController(ce);
                }
            }

            if (falc.GetName() != "") {
                cd->hostname = falc.GetName();
                cd->SetDescription(falc.GetName());
            }
            cd->SetVendor("Falcon");
            std::string falcModel = falc.GetModel();
            std::transform(falcModel.begin(), falcModel.end(), falcModel.begin(),
                           [](unsigned char c) { return std::toupper(c); });
            cd->SetModel(falcModel);
            if (cd->typeId == 0) {
                // FPP Connect only accepts a Falcon with a typeId, which otherwise
                // comes solely from its UDP ping reply. Values match FPP's MultiSync.h.
                static const std::map<std::string, int> falconTypeIds = {
                    { "F16V4", 0x88 }, { "F48V4", 0x89 },
                    { "F16V5", 0x8A }, { "F48V5", 0x8B }, { "F32V5", 0x8C }
                };
                auto tid = falconTypeIds.find(falcModel);
                if (tid != falconTypeIds.end()) {
                    cd->typeId = tid->second;
                }
            }
            cd->version = falc.GetFullName();
            cd->platform = "Falcon";
            std::string mode = falc.GetMode();
            if (mode == "Player") {
                cd->mode = "player";
            } else if (mode == "Remote") {
                cd->mode = "remote";
            } else if (mode == "Master") {
                cd->mode = "player w/multisync";
            } else {
                cd->mode = "bridge";
            }
            int stringCount = falc.NumConfiguredStrings();
            auto variants = ControllerCaps::GetVariants(CONTROLLER_ETHERNET, "Falcon", falcModel);
            for (auto const& a : variants) {
                ControllerCaps *caps = ControllerCaps::GetControllerConfig("Falcon", falcModel, a);
                if (caps && stringCount <= caps->GetMaxPixelPort()) {
                    cd->SetVariant(a);
                }
            }
            if (("DDP" == mode || "Player" == mode || "Remote" == mode || "Master" == mode)
                && ce->GetProtocol() != OUTPUT_DDP){
                ce->SetProtocol(OUTPUT_DDP);
                ce->SetAutoSize(true, nullptr);
                ce->SetAutoLayout(true);
                ce->SetFullxLightsControl(true);
            } else if (mode.find("31") != std::string::npos && ce->GetProtocol() != OUTPUT_E131) {
                //E1.31 or E131
                ce->GetOutput(0)->SetChannels(510);
                ce->SetProtocol(OUTPUT_E131);
                ce->SetAutoSize(true, nullptr);
                ce->SetAutoLayout(true);
                ce->SetFullxLightsControl(true);
                if (ce->GetOutput(0)->GetUniverse() == 0) {
                    //universe 0 is not valid
                    ce->GetOutput(0)->SetUniverse(1);
                }
            }
            return cd;
        }
        // illuminous PowerDMX
    } else if (htmlBuffer.find("PowerDMX") != std::string::npos) {
        DiscoveredData* cd = FindByIp(ip);
        ControllerEthernet* ce = cd ? cd->controller : nullptr;
        PowerDMX falc(ip, proxy);
        if (falc.IsConnected()) {
            if (!ce) {
                ce = new ControllerEthernet(_outputManager, false);
                ce->SetProtocol(OUTPUT_E131);
                ce->SetIP(ip);
                ce->SetFPPProxy(proxy);
                if (!cd) {
                    cd = AddController(ce);
                }
            }
            cd->SetVendor("PowerDMX");
            std::string model = falc.GetModel();
            model = Upper(model);

            cd->SetModel(model);
            cd->pixelControllerType = model;
            cd->typeId = 0xD0;
            // cd->version = falc.GetFullName();
            cd->platform = model;
            cd->mode = "player";            
            ce->SetProtocol(OUTPUT_DDP);
            ce->SetAutoSize(true, nullptr);
            ce->SetAutoLayout(true);
            ce->SetFullxLightsControl(true);
            
            return cd;
        }
    } else {
        //others we can detect and decode?   J1Sys? Minleon? PixLite?  HinksPix?  etc?
    }
#endif
    return nullptr;
}


void Discovery::Discover() {
    uint64_t curMs = GetCurrentTimeMillis();
    auto endBroadcastTime = curMs + 1000l;
    discoveryFinishTime = curMs + 5000L; // Start with 5 seconds max
    bool running = CurlManager::INSTANCE.processCurls();
    // one spare byte so every datagram is NUL terminated: the callbacks read it as a C string
    uint8_t buffer[1501];
    finished = false;
    uint32_t instanceCount = 0;
    while ((running || !deferred.empty() || (curMs < endBroadcastTime))
           && (curMs < discoveryFinishTime)){
        int readSize = 0;
        //first check to see if any of the socket have received data
        for (const auto& dg : datagrams) {
            for (auto* sock : dg->sockets) {
                while (sock->WaitForData(0)) {
                    std::string fromIP;
                    memset(buffer, 0x00, sizeof(buffer));
                    readSize = sock->ReceiveFrom(buffer, sizeof(buffer) - 1, &fromIP);
                    if (readSize <= 0) break;
                    for (auto &cb : dg->callbacks) {
                        cb(buffer, readSize, fromIP);
                    }
                }
            }
        }
        //check for any bonjour results
        for (auto &bj : bonjours) {
            bj->handleEvents();
        }

        //now check the http/curls
        running = CurlManager::INSTANCE.processCurls();
        _delegate->YieldToUI();
        curMs = GetCurrentTimeMillis();
        if (RunDeferred(curMs, nullptr)) {
            // what ran has queued requests
            running = true;
        }

        // If discovery is finding new instances, we'll increase
        // the timeouts so if there are a LOT of instances where
        // we start hitting curl resource limits and such, we
        // we can still discover everything.  If all the curls
        // finish, this bails immediately anyway so this
        // only increases the time if it's actually able to
        // find new instances
        if (instanceCount != results.size()) {
            instanceCount = results.size();
            auto nt = curMs + 1000;
            if (nt > discoveryFinishTime) {
                discoveryFinishTime = nt;
            }
        }
    }
    deferred.clear();
    deferredDone.clear();
    whenAlive.clear();
    finished = true;
}
