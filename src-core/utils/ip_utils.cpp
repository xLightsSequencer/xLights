/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "ip_utils.h"
#include "string_utils.h"

#include "JobPool.h"

#include <log.h>

#include <chrono>
#include <cstring>
#include <regex>
#include <thread>

#ifdef _WIN32
#include <iphlpapi.h>
#include <psapi.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <ifaddrs.h>
#include <unistd.h>
#endif

#include <map>
#include <mutex>

namespace ip_utils
{
    static std::map<std::string, std::string> __resolvedIPMap;
    // When each hostname last failed to resolve. A failed mDNS lookup costs ~5s, and one
    // discovery/FPP Connect pass looks the same unreachable hostname up several times.
    static std::map<std::string, std::chrono::steady_clock::time_point> __failedResolveMap;
    static constexpr std::chrono::seconds FAILED_RESOLVE_TTL{ 60 };
    static std::mutex __resolvedIPMapLock;

    static void RecordResolveResult(const std::string& ip, const std::string& r) {
        __resolvedIPMap[ip] = r;
        if (r == ip) {
            __failedResolveMap[ip] = std::chrono::steady_clock::now();
        } else {
            __failedResolveMap.erase(ip);
        }
    }

    namespace {
        bool ResolveHostnameToIP(const std::string& host, std::string& outIp) {
            struct addrinfo hints;
            struct addrinfo* result = nullptr;
            std::memset(&hints, 0x0, sizeof(hints));
            hints.ai_family = PF_UNSPEC;
            hints.ai_socktype = SOCK_STREAM;
            hints.ai_flags |= AI_CANONNAME;

            if (getaddrinfo(host.c_str(), nullptr, &hints, &result) != 0 || result == nullptr) {
                return false;
            }

            std::string ip4Addr;
            std::string ip6Addr;
            for (auto* res = result; res != nullptr; res = res->ai_next) {
                char addrstr[100] = { 0 };
                void* ptr = nullptr;
                if (res->ai_family == AF_INET) {
                    ptr = &((struct sockaddr_in*)res->ai_addr)->sin_addr;
                    inet_ntop(res->ai_family, ptr, addrstr, sizeof(addrstr));
                    ip4Addr = addrstr;
                } else if (res->ai_family == AF_INET6) {
                    ptr = &((struct sockaddr_in6*)res->ai_addr)->sin6_addr;
                    inet_ntop(res->ai_family, ptr, addrstr, sizeof(addrstr));
                    ip6Addr = addrstr;
                }
            }
            freeaddrinfo(result);

            if (!ip4Addr.empty()) {
                outIp = ip4Addr;
                return true;
            }
            if (!ip6Addr.empty()) {
                outIp = ip6Addr;
                return true;
            }
            return false;
        }
    }

	bool IsIPValid(const std::string& ip) {
        const std::string ips = Trim(ip);
        if (ips.empty()) {
            return false;
        }
        struct in_addr addr;
        return inet_pton(AF_INET, ips.c_str(), &addr) == 1;
    }

    bool IsIPValidOrHostname(const std::string& ip, bool iponly) {
        //check if "ip" is a valid IP address
        if (IsIPValid(ip)) {
            return true;
        }

        if (iponly) {
            return false;
        }

        const std::string ips = Trim(ip);
        static const std::regex hostAddr(R"(^(?=.{2,}$)(?![0-9]+(\.[0-9]+)+$)[a-zA-Z0-9]([a-zA-Z0-9\-]*[a-zA-Z0-9])?(\.[a-zA-Z0-9]([a-zA-Z0-9\-]*[a-zA-Z0-9])?)*$)");
        if (std::regex_match(ips, hostAddr)) {
            return true;
        }
        //IP address should fall through to this false if not valid host too
        return false;
    }

    bool IsValidHostname(const std::string& ip) {
        const std::string ips = Trim(ip);
        static const std::regex hostAddr(R"(^(?=.{2,}$)(?![0-9]+(\.[0-9]+)+$)[a-zA-Z0-9]([a-zA-Z0-9\-]*[a-zA-Z0-9])?(\.[a-zA-Z0-9]([a-zA-Z0-9\-]*[a-zA-Z0-9])?)*$)");
        return std::regex_match(ips, hostAddr);
    }

    bool IsIPv6(const std::string& ip) {
        if (ip.find(':') == std::string::npos) {
            return false;
        }
        struct in6_addr addr6;
        return inet_pton(AF_INET6, ip.c_str(), &addr6) == 1;
    }

    std::string CleanupIP(const std::string& ip) {
        bool hasChar = false;
        bool hasDot = false;
        //hostnames need at least one char in it if fully qualified
        //if not fully qualified (no .), then the hostname only COULD be just numeric
        for (size_t y = 0; y < ip.length(); y++) {
            char x = ip[y];
            if ((x >= 'a' && x <= 'z') || (x >= 'A' && x <= 'Z') || x == '-') {
                hasChar = true;
            }
            if (x == '.') {
                hasDot = true;
            }
        }
        if (hasChar || !hasDot) {
            //hostname, not ip, don't mangle it
            return ip;
        }
        std::vector<std::string> parts;
        Split(ip, '.', parts, false);
        if (parts.size() != 4) {
            return ip;
        }
        std::string out;
        for (size_t i = 0; i < parts.size(); ++i) {
            const long part = std::strtol(parts[i].c_str(), nullptr, 10);
            if (part < 0 || part > 255) {
                return ip;
            }
            if (!out.empty()) {
                out += ".";
            }
            out += std::to_string(part);
        }
        return out;
    }

    std::string ResolveIP(const std::string& ip) {
        // Dont resolve partially entered ip addresses as these resolve into unexpected addresses
        if (IsIPValid(ip) || (ip == "MULTICAST") || ip == "" || StartsWith(ip, ".") || (ip[0] >= '0' && ip[0] <= '9')) {
            return ip;
        }
        {
            std::unique_lock<std::mutex> lock(__resolvedIPMapLock);
            auto it = __resolvedIPMap.find(ip);
            // Only use cache if resolution previously succeeded (result differs from input)
            if (it != __resolvedIPMap.end() && !it->second.empty() && it->second != ip) {
                return it->second;
            }
            auto f = __failedResolveMap.find(ip);
            if (f != __failedResolveMap.end() && std::chrono::steady_clock::now() - f->second < FAILED_RESOLVE_TTL) {
                return ip;
            }
        }
        std::string r;
        auto resolveStart = std::chrono::steady_clock::now();
        bool resolved = ResolveHostnameToIP(ip, r);
        auto resolveMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - resolveStart).count();
        if (resolveMs > 250) {
            spdlog::info("ResolveIP: '{}' took {} ms ({})", UrlForLog(ip), resolveMs, resolved ? "resolved to " + r : "failed");
        }
        if (!resolved) {
            r = ip;
        }
        if (r == "0.0.0.0") {
            r = ip;
        }
        if (r == "255.255.255.255") {
            r = ip;
        }
        std::unique_lock<std::mutex> lock(__resolvedIPMapLock);
        RecordResolveResult(ip, r);
        return r;
    }

    class ResolveJob : public Job {
    public:
        ResolveJob(const std::string &i,  std::function<void(const std::string &)> &f) : Job(), ip(i), func(f) {}
        virtual bool DeleteWhenComplete() { return true; }
        virtual const std::string GetName() const {
            return "RESOLVE_POOL - " + ip;
        }
        virtual void Process() {
            struct addrinfo hints, *res, *result = nullptr;
            int errcode;
            void *ptr;

            memset (&hints, 0, sizeof (hints));
            hints.ai_family = PF_UNSPEC;
            hints.ai_socktype = SOCK_STREAM;
            hints.ai_flags |= AI_CANONNAME;

            std::string ip4Addr;
            std::string ip6Addr;
            errcode = getaddrinfo(ip.c_str(), NULL, &hints, &result);
            if (errcode != 0) {
                ip4Addr = ip;
            } else {
                res = result;
                while (res)  {
                    char addrstr[100] = {0};
                    switch (res->ai_family) {
                        case AF_INET:
                            ptr = &((struct sockaddr_in *) res->ai_addr)->sin_addr;
                            inet_ntop(res->ai_family, ptr, addrstr, 100);
                            ip4Addr = addrstr;
                            break;
                        case AF_INET6:
                            ptr = &((struct sockaddr_in6 *) res->ai_addr)->sin6_addr;
                            inet_ntop(res->ai_family, ptr, addrstr, 100);
                            ip6Addr = addrstr;
                            break;
                    }
                    res = res->ai_next;
                }
            }
            freeaddrinfo(result);
            if (ip4Addr.empty()) {
                ip4Addr = ip6Addr;
            }
            if (ip4Addr.empty()) {
                ip4Addr = ip;
            }
            func(ip4Addr);
            std::unique_lock<std::mutex> lock(__resolvedIPMapLock);
            RecordResolveResult(ip, ip4Addr);
            lock.unlock();
        }
        std::string ip;
        std::function<void(const std::string &)> func;
    };

    static JobPool RESOLVE_POOL("RESOLVE_POOL", 0, 128);
    void ResolveIP(const std::string& ip, std::function<void(const std::string &)> &&func) {
        // Dont resolve partially entered ip addresses as these resolve into unexpected addresses
        if (IsIPValid(ip) || (ip == "MULTICAST") || ip == "" || StartsWith(ip, ".") || (ip[0] >= '0' && ip[0] <= '9')) {
            func(ip);
            return;
        }
        std::unique_lock<std::mutex> lock(__resolvedIPMapLock);
        std::string resolvedIp = __resolvedIPMap[ip];
        if (resolvedIp.empty() || hasAlpha(ip)) {
            if (hasAlpha(ip))
                __resolvedIPMap.erase(ip);

            lock.unlock();
            ResolveJob *job = new ResolveJob(ip, func);
            RESOLVE_POOL.PushJob(job);
        } else {
            lock.unlock();
            func(resolvedIp);
        }
    }

    void waitForAllToResolve() {
        int count = 0;
        while (!RESOLVE_POOL.isEmpty() && count < 10000) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            //wxYieldIfNeeded();
            ++count;
        }
    }

    void shutdownResolvePool() {
        RESOLVE_POOL.Stop();
    }

    std::list<std::string> GetLocalIPs() {
        std::list<std::string> res;

#ifdef _WIN32

        ULONG ulOutBufLen = sizeof(IP_ADAPTER_INFO);
        PIP_ADAPTER_INFO pAdapterInfo = (IP_ADAPTER_INFO*)malloc(sizeof(IP_ADAPTER_INFO));
        if (pAdapterInfo == nullptr) {
            spdlog::error("Error getting adapter info.");
            return res;
        }

        if (GetAdaptersInfo(pAdapterInfo, &ulOutBufLen) == ERROR_BUFFER_OVERFLOW) {
            free(pAdapterInfo);
            pAdapterInfo = (IP_ADAPTER_INFO*)malloc(ulOutBufLen);
            if (pAdapterInfo == nullptr) {
                spdlog::error("Error getting adapter info.");
                return res;
            }
        }

        PIP_ADAPTER_INFO pAdapter = nullptr;
        DWORD dwRetVal = 0;

        if ((dwRetVal = GetAdaptersInfo(pAdapterInfo, &ulOutBufLen)) == NO_ERROR) {
            pAdapter = pAdapterInfo;
            while (pAdapter) {
                auto ip = &pAdapter->IpAddressList;
                while (ip != nullptr) {
                    if (strcmp(ip->IpAddress.String, "0.0.0.0") != 0) {
                        res.push_back(std::string(ip->IpAddress.String));
                    }
                    ip = ip->Next;
                }

                pAdapter = pAdapter->Next;
            }
        }
        free(pAdapterInfo);
#else
        struct ifaddrs *interfaces, *tmp;
        getifaddrs(&interfaces);
        tmp = interfaces;
        // loop through all the interfaces
        while (tmp) {
            if (tmp->ifa_addr && tmp->ifa_addr->sa_family == AF_INET) {
                struct sockaddr_in* address = (struct sockaddr_in*)tmp->ifa_addr;
                std::string ip = inet_ntoa(address->sin_addr);
                if (ip != "0.0.0.0") {
                    res.push_back(ip);
                }
            } else if (tmp->ifa_addr && tmp->ifa_addr->sa_family == AF_INET6) {
                // LogDebug(VB_SYNC, "   Inet6 interface %s\n", tmp->ifa_name);
            }
            tmp = tmp->ifa_next;
        }
        freeifaddrs(interfaces);
#endif

        return res;
    }

    bool IsValidLocalIP(const std::string& ip) {
        for (const auto& it : GetLocalIPs()) {
            if (it == ip)
                return true;
        }

        return false;
    }

    std::string GetLocalIPv4Netmask(const std::string& ip) {
        if (ip.empty()) {
            return "";
        }
#ifdef _WIN32
        std::string res;
        ULONG ulOutBufLen = 0;
        if (GetAdaptersInfo(nullptr, &ulOutBufLen) != ERROR_BUFFER_OVERFLOW || ulOutBufLen == 0) {
            return res;
        }
        PIP_ADAPTER_INFO pAdapterInfo = (IP_ADAPTER_INFO*)malloc(ulOutBufLen);
        if (pAdapterInfo == nullptr) {
            return res;
        }
        if (GetAdaptersInfo(pAdapterInfo, &ulOutBufLen) == NO_ERROR) {
            for (auto pAdapter = pAdapterInfo; pAdapter != nullptr && res.empty(); pAdapter = pAdapter->Next) {
                for (auto a = &pAdapter->IpAddressList; a != nullptr; a = a->Next) {
                    if (ip == a->IpAddress.String) {
                        res = a->IpMask.String;
                        break;
                    }
                }
            }
        }
        free(pAdapterInfo);
        return res;
#else
        std::string res;
        struct ifaddrs* interfaces = nullptr;
        if (getifaddrs(&interfaces) != 0) {
            return res;
        }
        for (auto tmp = interfaces; tmp != nullptr; tmp = tmp->ifa_next) {
            if (tmp->ifa_addr == nullptr || tmp->ifa_netmask == nullptr || tmp->ifa_addr->sa_family != AF_INET) {
                continue;
            }
            char addr[INET_ADDRSTRLEN];
            char mask[INET_ADDRSTRLEN];
            if (inet_ntop(AF_INET, &((struct sockaddr_in*)tmp->ifa_addr)->sin_addr, addr, sizeof(addr)) != nullptr && ip == addr &&
                inet_ntop(AF_INET, &((struct sockaddr_in*)tmp->ifa_netmask)->sin_addr, mask, sizeof(mask)) != nullptr) {
                res = mask;
                break;
            }
        }
        freeifaddrs(interfaces);
        return res;
#endif
    }

    std::string GetBroadcastSourceIP() {
        // Connecting a UDP socket sends nothing; it only makes the OS pick the route, and with
        // it the source address, that a send to the broadcast address would use.
        std::string res;
#ifdef _WIN32
        SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s == INVALID_SOCKET) {
            return res;
        }
#else
        int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s < 0) {
            return res;
        }
#endif
        const int on = 1;
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof(on));
        struct sockaddr_in dst;
        memset(&dst, 0, sizeof(dst));
        dst.sin_family = AF_INET;
        dst.sin_port = htons(9);
        dst.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        if (connect(s, reinterpret_cast<struct sockaddr*>(&dst), sizeof(dst)) == 0) {
            struct sockaddr_in local;
            memset(&local, 0, sizeof(local));
            socklen_t len = sizeof(local);
            char buf[INET_ADDRSTRLEN];
            if (getsockname(s, reinterpret_cast<struct sockaddr*>(&local), &len) == 0 && local.sin_addr.s_addr != 0 &&
                inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf)) != nullptr) {
                res = buf;
            }
        }
#ifdef _WIN32
        closesocket(s);
#else
        close(s);
#endif
        return res;
    }

    bool IsInSameSubnet(const std::string& ip1, const std::string& ip2, const std::string& mask) {
        if (ip1 == "" || ip2 == "" || mask == "")
            return false;

        struct in_addr a1, a2, m;
        if (inet_pton(AF_INET, ip1.c_str(), &a1) != 1)
            return false;
        if (inet_pton(AF_INET, ip2.c_str(), &a2) != 1)
            return false;
        if (inet_pton(AF_INET, mask.c_str(), &m) != 1)
            return false;

        return (a1.s_addr & m.s_addr) == (a2.s_addr & m.s_addr);
    }

    static std::mutex webPortsLock;
    static std::map<std::string, int> webPorts;

    bool SetWebPort(const std::string& host, int port) {
        if (host.empty()) {
            return false;
        }
        if (port <= 0 || port > 65535) {
            port = 80;
        }
        std::lock_guard<std::mutex> lock(webPortsLock);
        auto it = webPorts.find(host);
        if (port == 80) {
            if (it == webPorts.end()) {
                return false;
            }
            webPorts.erase(it);
            return true;
        }
        if (it != webPorts.end() && it->second == port) {
            return false;
        }
        webPorts[host] = port;
        return true;
    }

    int GetWebPort(const std::string& host) {
        std::lock_guard<std::mutex> lock(webPortsLock);
        auto it = webPorts.find(host);
        return it == webPorts.end() ? 80 : it->second;
    }

    std::string WebHost(const std::string& host, int port) {
        std::string h = IsIPv6(host) ? "[" + host + "]" : host;
        if (port > 0 && port != 80 && port <= 65535) {
            h += ":" + std::to_string(port);
        }
        return h;
    }

    std::string WebHost(const std::string& host) {
        return WebHost(host, GetWebPort(host));
    }
};
