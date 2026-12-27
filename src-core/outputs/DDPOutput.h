#pragma once

#include <set>
#include <string>

/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "IPOutput.h"
#include <algorithm>
#include "SocketAbstraction.h"

#include <nlohmann/json.hpp>

// ******************************************************
// * This class represents a single universe for DDP
// ******************************************************

#pragma region DDP Constants
#define DDP_PACKET_HEADERLEN 10
#define DDP_PACKET_LEN (DDP_PACKET_HEADERLEN + 1440)
#define DDP_PORT 4048
#define DDP_SYNCPACKET_LEN 10
#define DDP_DISCOVERPACKET_LEN 10

#define DDP_FLAGS1_VER     0xc0   
#define DDP_FLAGS1_VER1    0x40
#define DDP_FLAGS1_TIMECODE 0x10
#define DDP_FLAGS1_PUSH    0x01
#define DDP_FLAGS1_QUERY   0x02
#define DDP_FLAGS1_REPLY   0x04
#define DDP_FLAGS1_STORAGE 0x08
#define DDP_FLAGS1_TIME    0x10

#define DDP_ID_DISPLAY       1
#define DDP_ID_CONTROL     246
#define DDP_ID_CONFIG      250
#define DDP_ID_STATUS      251
#define DDP_ID_DMXTRANSIT  254
#define DDP_ID_ALLDEVICES  255
#pragma endregion

class Discovery;

class DDPOutput : public IPOutput
{
    #pragma region Member Variables
    uint8_t _data[DDP_PACKET_LEN];
    uint8_t _sequenceNum;
    std::string _remoteIp;
    sockets::UDPSocket* _datagram;
    uint8_t* _fulldata;
    int _channelsPerPacket;
    bool _keepChannelNumbers;

    // These are used for DDP sync
    static bool __initialised;
    static bool __syncReady;
    // The local address and netmask the sync broadcast leaves from; the broadcast reaches only
    // that network. __syncGeneration changes whenever they are set, so outputs recheck.
    static std::string __syncSourceIP;
    static std::string __syncSourceMask;
    static uint32_t __syncGeneration;
    uint32_t _directSyncGeneration = 0;
    bool _directSync = false;
    #pragma  endregion

    #pragma region Private Functions
    void OpenDatagram();
    static void FillSyncPacket(uint8_t* packet);
    #pragma  endregion

public:

    #pragma region Constructors and Destructors
    DDPOutput(pugi::xml_node node, bool isActive);
    DDPOutput();
    DDPOutput(const DDPOutput& from);
    virtual ~DDPOutput() override;
    virtual pugi::xml_node Save(pugi::xml_node parent) override;
    virtual Output* Copy() override
    {
        return new DDPOutput(*this);
    }
    #pragma endregion

    #pragma region Static Functions
    static void SendSync(const std::string& localIP);

    #ifndef EXCLUDEDISCOVERY
    static nlohmann::json Query(const std::string& ip, uint8_t type, const std::string& localIP);
    static void PrepareDiscovery(Discovery& discovery);
    #endif

    #pragma endregion 

    #pragma region Getters and Setters
    int GetId() const { return _universe; }
    void SetId(int id) { _universe = id; _dirty = true; }

    int GetChannelsPerPacket() const { return _channelsPerPacket; }
    void SetChannelsPerPacket(int cpp) { _channelsPerPacket = std::clamp(cpp, 1, 1440); _dirty = true; }

    virtual bool IsKeepChannelNumbers() const { return _keepChannelNumbers; }
    virtual void SetKeepChannelNumber(bool b = true) { if (_keepChannelNumbers != b) { _keepChannelNumbers = b; _dirty = true; } }

    virtual std::string GetType() const override { return OUTPUT_DDP; }

    virtual std::string GetLongDescription() const override;

    virtual void SetChannels(int32_t channels) override;
    virtual int GetMaxChannels() const override { return 2000000; }
    virtual bool IsValidChannelCount(int32_t channelCount) const override { return channelCount > 0 && channelCount <= GetMaxChannels(); }
    #pragma endregion

    #pragma region Start and Stop
    virtual bool Open() override;
    virtual void Close() override;
    #pragma endregion

    #pragma region Frame Handling
    virtual void StartFrame(long msec) override;
    virtual void EndFrame(int suppressFrames) override;
    // Sends this output's controller (or its FPP proxy) the sync packet itself when the sync
    // broadcast can't reach it, once per address in sentTo.
    void SendDirectSync(std::set<std::string>& sentTo);
    #pragma endregion

    #pragma region Data Setting
    virtual void SetOneChannel(int32_t channel, unsigned char data) override;
    virtual void SetManyChannels(int32_t channel, unsigned char* data, size_t size) override;
    virtual void AllOff() override;
    #pragma endregion

};
