
/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include <nlohmann/json.hpp>

#include "Pixlite16.h"
#include "../outputs/OutputManager.h"
#include "../outputs/Output.h"
#include "UtilFunctions.h"
#include "ControllerUploadData.h"
#include "../render/UICallbacks.h"
#include "../outputs/ControllerEthernet.h"
#include "ControllerCaps.h"
#include "discovery/Discovery.h"
#include "../utils/CurlManager.h"
#include "../outputs/SocketAbstraction.h"

#include "../utils/string_utils.h"
#include "../utils/ip_utils.h"

#include <log.h>

#include <cassert>
#include <chrono>
#include <spdlog/fmt/fmt.h>
#include <thread>

#define PIXLITE_PORT 49150

#pragma region Encode and Decode
int Pixlite16::DecodeStringPortProtocol(const std::string& protocol)
{
    std::string p = Lower(protocol);

    if (p == "tls3001") return 0;
    if (p == "sm16716") return 1;
    if (p == "ws2801") return 2;
    if (p == "lpd6803") return 3;
    if (p == "ws2811") return 4;
    if (p == "mb16020") return 5;
    if (p == "tm1803") return 6;
    if (p == "tm1804") return 7;
    if (p == "tm1809") return 8;
    if (p == "my9231") return 9;
    if (p == "apa102") return 10;
    if (p == "my9221") return 11;
    if (p == "sk6812") return 12;
    if (p == "ucs2903") return 13;
    if (p == "p9813") return 14;
    if (p == "ucs1903") return 15;
    if (p == "apa109") return 31;

    return -1;
}

int Pixlite16::Mk3FrequencyForProtocol(const std::string& p)
{
    if (p == "apa102" || p == "lpd6803" || p == "mbi6020" || p == "my9221" || p == "my9231" || p == "my9291" || p == "p9813" || p == "sk9822" || p == "sm16716" || p == "ws2801")
        return 1600;
    if (p == "dmx512")
        return 750;
    if (p == "sk6822" || p == "tm1814")
        return 900;
    if (p == "tm1803")
        return 980;
    if (p == "tm1804")
        return 666;
    if (p == "tm1809")
        return 1110;
    if (p == "tm1914" || p == "ucs1903" || p == "ws2811")
        return 800;
    if (p == "tls3001")
        return 1000;
    return 0;
}

int Pixlite16::DecodeSerialOutputProtocol(const std::string& protocol)
{
    std::string p = Lower(protocol);
    if (p == "dmx") return 0;
    return -1;
}

int Pixlite16::EncodeColourOrder(const std::string& colourOrder)
{
    if (colourOrder == "RGB")
        return 0;
    if (colourOrder == "RBG")
        return 1;
    if (colourOrder == "GRB")
        return 2;
    if (colourOrder == "GBR")
        return 3;
    if (colourOrder == "BRG")
        return 4;
    if (colourOrder == "BGR")
        return 5;
    return 0;
}

std::string Pixlite16::DecodeColourOrder(const int colourOrder)
{
    switch (colourOrder) {
    case 0:
        return "RGB";
    case 1:
        return "RBG";
    case 2:
        return "GRB";
    case 3:
        return "GBR";
    case 4:
        return "BRG";
    case 5:
        return "BGR";
    }
    return "RGB";
}

#pragma endregion

#pragma region Private Functions
uint16_t Pixlite16::Read16(uint8_t* data, int& pos)
{
    uint16_t res = (static_cast<uint16_t>(data[pos]) << 8) + data[pos + 1];
    pos += 2;
    return res;
}

void Pixlite16::Write16(uint8_t* data, int& pos, int value)
{
    data[pos++] = (value & 0xFF00) >> 8;
    data[pos++] = value & 0xFF;
}

void Pixlite16::WriteString(uint8_t* data, int& pos, int len, const std::string& value)
{
    memset(&data[pos], 0x00, len);
    strncpy(reinterpret_cast<char*>(&data[pos]), static_cast<const char*>(value.c_str()), std::min(len, static_cast<int>(value.length())));
    pos += len;
}

bool Pixlite16::ParseV4Config(uint8_t* data, Pixlite16::Config& config)
{
    int pos = 12;
    char buffer[256];

    config._maxPixelsPerOutput = 340;
    config._modelNameLen = 20;
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._modelNameLen);
    config._modelName = std::string(buffer);
    pos += config._modelNameLen;

    memcpy(config._currentIP, &data[pos], sizeof(config._currentIP));
    pos += sizeof(config._currentIP);
    config._dhcp = data[pos++]; // I cant find this

    pos++; // unused

    config._nicknameLen = 40;
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._nicknameLen);
    pos += config._nicknameLen;
    config._nickname = std::string(buffer);

    config._firmwareVersionLen = 20;
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._firmwareVersionLen);
    pos += config._firmwareVersionLen;
    config._firmwareVersion = std::string(buffer);

    memcpy(config._mac, &data[pos], sizeof(config._mac));
    pos += sizeof(config._mac);

    config._temperature = Read16(data, pos);

    config._numOutputs = 16;
    if (config._modelName.find("16") != std::string::npos) {
        config._realOutputs = 16;
    }
    else {
        config._realOutputs = 4;
    }
    config._outputPixels.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputPixels[i] = Read16(data, pos); }

    config._protocol = data[pos++];

    pos++; // unused
    pos++; // unused

    memcpy(config._staticIP, &data[pos], sizeof(config._staticIP));
    pos += sizeof(config._staticIP);

    memcpy(config._staticSubnetMask, &data[pos], sizeof(config._staticSubnetMask));
    pos += sizeof(config._staticSubnetMask);

    pos++; // unused
    pos++; // unused

    pos++; // 0x00 static universe - must be 0
    pos++; // 0x00
    pos++; // 0x00 static start channel - must be 0
    pos++; // 0x00

    config._currentDriver = data[pos++];

    config._gamma.resize(3);
    for (int i = 0; i < (int)config._gamma.size(); i++) { config._gamma[i] = data[pos++]; }

    config._numBanks = 2;
    config._bankVoltage.resize(config._numBanks);
    for (int i = 0; i < config._numBanks; i++) { config._bankVoltage[i] = Read16(data, pos); }

    config._outputUniverse.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputUniverse[i] = Read16(data, pos); }

    config._outputStartChannel.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputStartChannel[i] = Read16(data, pos); }

    config._outputNullPixels.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputNullPixels[i] = data[pos++]; }

    config._outputZigZag.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputZigZag[i] = Read16(data, pos); }

    config._outputReverse.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputReverse[i] = data[pos++]; }

    uint8_t rgb = data[pos++]; // 0xff turn on advanced RGB orders - if not FF then make it FF can copy the value to advanced
    pos++; // unused
    pos++; // unused

    config._numDMX = 4;
    if (config._modelName.find("16") != std::string::npos) {
        config._realDMX = 4;
    }
    else {
        config._realDMX = 1;
    }
    config._dmxOn.resize(config._numDMX);
    config._dmxUniverse.resize(config._numDMX);
    for (int i = 0; i < config._numDMX; i++) { config._dmxOn[i] = data[pos++]; }
    for (int i = 0; i < config._numDMX; i++) { config._dmxUniverse[i] = Read16(data, pos); }

    config._hwRevision = data[pos++];

    config._currentDriverSpeed = data[pos++];

    config._outputColourOrder.resize(config._numOutputs);
    if (rgb != 0xff) {
        for (int i = 0; i < config._numOutputs; i++) { config._outputColourOrder[i] = rgb; }
        pos += config._numOutputs;
    }
    else {
        for (int i = 0; i < config._numOutputs; i++) { config._outputColourOrder[i] = data[pos++]; }
    }

    config._outputGrouping.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputGrouping[i] = Read16(data, pos); }

    config._outputBrightness.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputBrightness[i] = data[pos++]; }

    config._holdLastFrame = data[pos++];
    config._maxTargetTemp = data[pos++];

    memcpy(config._currentSubnetMask, &data[pos], sizeof(config._currentSubnetMask));
    pos += sizeof(config._currentSubnetMask);

    config._currentDriverExpanded = data[pos++];

    memcpy(config._minAssistantVer, &data[pos], sizeof(config._minAssistantVer));
    pos += sizeof(config._minAssistantVer);

    config._testMode = data[pos++];

    config._currentDriverType = data[pos++];

    pos++; // 0xff
    pos++; // 0xff
    pos++; // 0xff
    pos++; // 0xff

    return true;
}

bool Pixlite16::ParseV5Config(uint8_t* data, Pixlite16::Config& config)
{
    int pos = 12;
    char buffer[256];
    memcpy(config._mac, &data[pos], sizeof(config._mac));
    pos += 6;

    config._modelNameLen = data[pos++];
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._modelNameLen);
    config._modelName = std::string(buffer);
    pos += config._modelNameLen;

    config._hwRevision = data[pos++];
    memcpy(config._minAssistantVer, &data[pos], sizeof(config._minAssistantVer));
    pos += sizeof(config._minAssistantVer);

    config._firmwareVersionLen = 20;
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._firmwareVersionLen);
    pos += config._firmwareVersionLen;
    config._firmwareVersion = std::string(buffer);

    config._brand = data[pos++];

    memcpy(config._currentIP, &data[pos], sizeof(config._currentIP));
    pos += sizeof(config._currentIP);

    memcpy(config._currentSubnetMask, &data[pos], sizeof(config._currentSubnetMask));
    pos += sizeof(config._currentSubnetMask);

    config._dhcp = data[pos++];

    memcpy(config._staticIP, &data[pos], sizeof(config._staticIP));
    pos += sizeof(config._staticIP);

    memcpy(config._staticSubnetMask, &data[pos], sizeof(config._staticSubnetMask));
    pos += sizeof(config._staticSubnetMask);

    config._protocol = data[pos++];
    config._holdLastFrame = data[pos++];
    config._simpleConfig = data[pos++];
    config._maxPixelsPerOutput = Read16(data, pos);
    config._numOutputs = data[pos++];
    config._realOutputs = config._numOutputs;
    config._outputPixels.resize(config._numOutputs);
    config._outputUniverse.resize(config._numOutputs);
    config._outputStartChannel.resize(config._numOutputs);
    config._outputNullPixels.resize(config._numOutputs);
    config._outputZigZag.resize(config._numOutputs);
    config._outputReverse.resize(config._numOutputs);
    config._outputColourOrder.resize(config._numOutputs);
    config._outputGrouping.resize(config._numOutputs);
    config._outputBrightness.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputPixels[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputUniverse[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputStartChannel[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputNullPixels[i] = data[pos++]; }
    for (int i = 0; i < config._numOutputs; i++) { config._outputZigZag[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputReverse[i] = data[pos++]; }
    for (int i = 0; i < config._numOutputs; i++) { config._outputColourOrder[i] = data[pos++]; }
    for (int i = 0; i < config._numOutputs; i++) { config._outputGrouping[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputBrightness[i] = data[pos++]; }

    config._numDMX = data[pos++];
    config._realDMX = config._numDMX;
    config._dmxOn.resize(config._numDMX);
    config._dmxUniverse.resize(config._numDMX);
    for (int i = 0; i < config._numDMX; i++) { config._dmxOn[i] = data[pos++]; }
    for (int i = 0; i < config._numDMX; i++) { config._dmxUniverse[i] = Read16(data, pos); }

    config._numDrivers = data[pos++];
    config._driverNameLen = data[pos++];
    config._driverType.resize(config._numDrivers);
    config._driverSpeed.resize(config._numDrivers);
    config._driverExpandable.resize(config._numDrivers);
    config._driverName.resize(config._numDrivers);
    for (int i = 0; i < config._numDrivers; i++) { config._driverType[i] = data[pos++]; }
    for (int i = 0; i < config._numDrivers; i++) { config._driverSpeed[i] = data[pos++]; }
    for (int i = 0; i < config._numDrivers; i++) { config._driverExpandable[i] = data[pos++]; }
    for (int i = 0; i < config._numDrivers; i++) {
        memset(buffer, 0x00, sizeof(buffer));
        memcpy(buffer, &data[pos], config._driverNameLen);
        pos += config._driverNameLen;
        config._driverName[i] = std::string(buffer);
    }

    config._currentDriver = data[pos++];
    config._currentDriverType = data[pos++];
    config._currentDriverSpeed = data[pos++];
    config._currentDriverExpanded = data[pos++];
    config._gamma.resize(3);
    for (int i = 0; i < (int)config._gamma.size(); i++) { config._gamma[i] = data[pos++]; }

    config._nicknameLen = 40;
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._nicknameLen);
    pos += config._nicknameLen;
    config._nickname = std::string(buffer);

    config._temperature = Read16(data, pos);
    config._maxTargetTemp = data[pos++];

    config._numBanks = data[pos++];
    config._bankVoltage.resize(config._numBanks);
    for (int i = 0; i < config._numBanks; i++) { config._bankVoltage[i] = Read16(data, pos); }

    config._testMode = data[pos++];

    //_testParameters not in v5

    return true;
}

bool Pixlite16::ParseV6Config(uint8_t* data, Pixlite16::Config& config)
{
    int pos = 13;
    char buffer[256];
    memcpy(config._mac, &data[pos], sizeof(config._mac));
    pos += 6;

    config._modelNameLen = data[pos++];
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._modelNameLen);
    config._modelName = std::string(buffer);
    pos += config._modelNameLen;

    config._hwRevision = data[pos++];
    memcpy(config._minAssistantVer, &data[pos], sizeof(config._minAssistantVer));
    pos += sizeof(config._minAssistantVer);

    config._firmwareVersionLen = data[pos++];
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos + 1], config._firmwareVersionLen);
    config._firmwareVersion = std::string(buffer);
    pos += config._firmwareVersionLen;

    config._brand = data[pos++];

    memcpy(config._currentIP, &data[pos], sizeof(config._currentIP));
    pos += sizeof(config._currentIP);

    memcpy(config._currentSubnetMask, &data[pos], sizeof(config._currentSubnetMask));
    pos += sizeof(config._currentSubnetMask);

    config._dhcp = data[pos++];

    memcpy(config._staticIP, &data[pos], sizeof(config._staticIP));
    pos += sizeof(config._staticIP);

    memcpy(config._staticSubnetMask, &data[pos], sizeof(config._staticSubnetMask));
    pos += sizeof(config._staticSubnetMask);

    config._protocol = data[pos++];
    config._holdLastFrame = data[pos++];
    config._simpleConfig = data[pos++];
    config._maxPixelsPerOutput = Read16(data, pos);
    config._numOutputs = data[pos++];
    config._realOutputs = config._numOutputs;
    config._outputPixels.resize(config._numOutputs);
    config._outputUniverse.resize(config._numOutputs);
    config._outputStartChannel.resize(config._numOutputs);
    config._outputNullPixels.resize(config._numOutputs);
    config._outputZigZag.resize(config._numOutputs);
    config._outputReverse.resize(config._numOutputs);
    config._outputColourOrder.resize(config._numOutputs);
    config._outputGrouping.resize(config._numOutputs);
    config._outputBrightness.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) { config._outputPixels[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputUniverse[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputStartChannel[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputNullPixels[i] = data[pos++]; }
    for (int i = 0; i < config._numOutputs; i++) { config._outputZigZag[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputReverse[i] = data[pos++]; }
    for (int i = 0; i < config._numOutputs; i++) { config._outputColourOrder[i] = data[pos++]; }
    for (int i = 0; i < config._numOutputs; i++) { config._outputGrouping[i] = Read16(data, pos); }
    for (int i = 0; i < config._numOutputs; i++) { config._outputBrightness[i] = data[pos++]; }

    config._numDMX = data[pos++];
    config._realDMX = config._numDMX;
    config._dmxOn.resize(config._numDMX);
    config._dmxUniverse.resize(config._numDMX);
    for (int i = 0; i < config._numDMX; i++) { config._dmxOn[i] = data[pos++]; }
    for (int i = 0; i < config._numDMX; i++) { config._dmxUniverse[i] = Read16(data, pos); }

    config._numDrivers = data[pos++];
    config._driverNameLen = data[pos++];
    config._driverType.resize(config._numDrivers);
    config._driverSpeed.resize(config._numDrivers);
    config._driverExpandable.resize(config._numDrivers);
    config._driverName.resize(config._numDrivers);
    for (int i = 0; i < config._numDrivers; i++) { config._driverType[i] = data[pos++]; }
    for (int i = 0; i < config._numDrivers; i++) { config._driverSpeed[i] = data[pos++]; }
    for (int i = 0; i < config._numDrivers; i++) { config._driverExpandable[i] = data[pos++]; }
    for (int i = 0; i < config._numDrivers; i++) {
        memset(buffer, 0x00, sizeof(buffer));
        memcpy(buffer, &data[pos], config._driverNameLen);
        pos += config._driverNameLen;
        config._driverName[i] = std::string(buffer);
    }

    config._currentDriver = data[pos++];
    config._currentDriverType = data[pos++];
    config._currentDriverSpeed = data[pos++];
    config._currentDriverExpanded = data[pos++];
    config._gamma.resize(4);
    for (int i = 0; i < (int)config._gamma.size(); i++) { config._gamma[i] = data[pos++]; }

    config._nicknameLen = 40;
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._nicknameLen);
    pos += config._nicknameLen;
    config._nickname = std::string(buffer);

    config._temperature = Read16(data, pos);
    config._maxTargetTemp = data[pos++];

    config._numBanks = data[pos++];
    config._bankVoltage.resize(config._numBanks);
    for (int i = 0; i < config._numBanks; i++) { config._bankVoltage[i] = Read16(data, pos); }

    config._testMode = data[pos++];

    config._testParameters.resize(4);
    for (int i = 0; i < (int)config._testParameters.size(); i++) { config._testParameters[i] = data[pos++]; }

    return true;
}

bool Pixlite16::ParseV8Config(uint8_t* data, Pixlite16::Config& config)
{
    int pos = 13;
    char buffer[256];
    memcpy(config._mac, &data[pos], sizeof(config._mac));
    pos += 6;

    config._modelNameLen = data[pos++];
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._modelNameLen);
    config._modelName = std::string(buffer);
    pos += config._modelNameLen;

    config._hwRevision = data[pos++];
    memcpy(config._minAssistantVer, &data[pos], sizeof(config._minAssistantVer));
    pos += sizeof(config._minAssistantVer);

    config._firmwareVersionLen = data[pos++];
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos + 1], config._firmwareVersionLen);
    config._firmwareVersion = std::string(buffer);
    pos += config._firmwareVersionLen;

    config._brand = data[pos++];

    memcpy(config._currentIP, &data[pos], sizeof(config._currentIP));
    pos += sizeof(config._currentIP);

    memcpy(config._currentSubnetMask, &data[pos], sizeof(config._currentSubnetMask));
    pos += sizeof(config._currentSubnetMask);

    config._dhcp = data[pos++];

    memcpy(config._staticIP, &data[pos], sizeof(config._staticIP));
    pos += sizeof(config._staticIP);

    memcpy(config._staticSubnetMask, &data[pos], sizeof(config._staticSubnetMask));
    pos += sizeof(config._staticSubnetMask);

    config._protocol = data[pos++];
    config._holdLastFrame = data[pos++];
    config._simpleConfig = data[pos++];
    config._maxPixelsPerOutput = Read16(data, pos);
    config._numOutputs = data[pos++];
    config._realOutputs = config._numOutputs;
    config._outputPixels.resize(config._numOutputs);
    config._outputUniverse.resize(config._numOutputs);
    config._outputStartChannel.resize(config._numOutputs);
    config._outputNullPixels.resize(config._numOutputs);
    config._outputZigZag.resize(config._numOutputs);
    config._outputReverse.resize(config._numOutputs);
    config._outputColourOrder.resize(config._numOutputs);
    config._outputGrouping.resize(config._numOutputs);
    config._outputBrightness.resize(config._numOutputs);
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputPixels[i] = Read16(data, pos);
    }
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputUniverse[i] = Read16(data, pos);
    }
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputStartChannel[i] = Read16(data, pos);
    }
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputNullPixels[i] = data[pos++];
    }
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputZigZag[i] = Read16(data, pos);
    }
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputReverse[i] = data[pos++];
    }
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputColourOrder[i] = data[pos++];
    }
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputGrouping[i] = Read16(data, pos);
    }
    for (int i = 0; i < config._numOutputs; i++) {
        config._outputBrightness[i] = data[pos++];
    }

    config._numDMX = data[pos++];
    config._protocolsOnDMX = data[pos++];
    config._realDMX = config._numDMX;
    config._dmxOn.resize(config._numDMX);
    config._dmxUniverse.resize(config._numDMX);
    for (int i = 0; i < config._numDMX; i++) {
        config._dmxOn[i] = data[pos++];
    }
    for (int i = 0; i < config._numDMX; i++) {
        config._dmxUniverse[i] = Read16(data, pos);
    }

    config._numDrivers = data[pos++];
    config._driverNameLen = data[pos++];
    config._driverType.resize(config._numDrivers);
    config._driverSpeed.resize(config._numDrivers);
    config._driverExpandable.resize(config._numDrivers);
    config._driverName.resize(config._numDrivers);
    for (int i = 0; i < config._numDrivers; i++) {
        config._driverType[i] = data[pos++];
    }
    for (int i = 0; i < config._numDrivers; i++) {
        config._driverSpeed[i] = data[pos++];
    }
    for (int i = 0; i < config._numDrivers; i++) {
        config._driverExpandable[i] = data[pos++];
    }
    for (int i = 0; i < config._numDrivers; i++) {
        memset(buffer, 0x00, sizeof(buffer));
        memcpy(buffer, &data[pos], config._driverNameLen);
        pos += config._driverNameLen;
        config._driverName[i] = std::string(buffer);
    }

    config._currentDriver = data[pos++];
    config._currentDriverType = data[pos++];
    config._currentDriverSpeed = data[pos++];
    config._currentDriverExpanded = data[pos++];
    config._gamma.resize(4);
    for (int i = 0; i < (int)config._gamma.size(); i++) {
        config._gamma[i] = data[pos++];
    }

    config._nicknameLen = 40;
    memset(buffer, 0x00, sizeof(buffer));
    memcpy(buffer, &data[pos], config._nicknameLen);
    pos += config._nicknameLen;
    config._nickname = std::string(buffer);

    config._temperature = Read16(data, pos);
    config._maxTargetTemp = data[pos++];

    config._numBanks = data[pos++];
    config._bankVoltage.resize(config._numBanks);
    for (int i = 0; i < config._numBanks; i++) {
        config._bankVoltage[i] = Read16(data, pos);
    }

    config._testMode = data[pos++];

    config._testParameters.resize(4);
    for (int i = 0; i < (int)config._testParameters.size(); i++) {
        config._testParameters[i] = data[pos++];
    }
    config._testOutputNum = data[pos++];
    config._testPixelNum = Read16(data, pos);

    return true;
}

int Pixlite16::PrepareV4Config(uint8_t* data) const
{
    int pos = 0;

    data[pos++] = 'A';
    data[pos++] = 'd';
    data[pos++] = 'v';
    data[pos++] = 'a';
    data[pos++] = 't';
    data[pos++] = 'e';
    data[pos++] = 'c';
    data[pos++] = 'h';
    data[pos++] = 0x00;
    Write16(data, pos, 5);
    data[pos++] = 0x02;

    // Not sure why it insists on dropping the LR but if you dont it wont upload
    std::string mn = _config._modelName;
    if (EndsWith(_config._modelName, " LR")) {
        mn = _config._modelName.substr(0, _config._modelName.size() - 3);
    }
    else if (StartsWith(_config._modelName, "PixCon")) {
        mn = "PixLite" + _config._modelName.substr(6);
    }

    WriteString(data, pos, 20, mn);
    data[pos++] = _config._dhcp;
    WriteString(data, pos, 40, _config._nickname);

    bool expanded = _config._forceExpanded;
    for (int i = 0; i < _config._numOutputs; i++) {
        Write16(data, pos, _config._outputPixels[i]);
        if (i >= _config._numOutputs / 2 && _config._outputPixels[i] > 0) {
            expanded = true;
        }
    }
    data[pos++] = _config._protocol;
    pos++; // unused
    pos++; // unused
    memcpy(&data[pos], _config._staticIP, sizeof(_config._staticIP));
    pos += sizeof(_config._staticIP);
    memcpy(&data[pos], _config._staticSubnetMask, sizeof(_config._staticSubnetMask));
    pos += sizeof(_config._staticSubnetMask);
    pos++; // unused
    pos++; // unused
    pos++; // no static universe
    pos++; // 
    pos++; // no static start channel
    pos++; // 
    data[pos++] = _config._currentDriver;

    for (auto g : _config._gamma) { data[pos++] = g; }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputUniverse[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputStartChannel[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputNullPixels[i]; }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputZigZag[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputReverse[i]; }
    data[pos++] = 0xFF;
    pos++; // unused
    pos++; // unused
    for (int i = 0; i < _config._numDMX; i++) { data[pos++] = _config._dmxOn[i]; }
    for (int i = 0; i < _config._numDMX; i++) { Write16(data, pos, _config._dmxUniverse[i]); }
    data[pos++] = _config._currentDriverSpeed;
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputColourOrder[i]; }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputGrouping[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputBrightness[i]; }
    data[pos++] = _config._holdLastFrame;
    data[pos++] = _config._maxTargetTemp;
    data[pos++] = expanded ? 1 : 0;
    data[pos++] = _config._currentDriverType;

    return pos;
}

int Pixlite16::PrepareV5Config(uint8_t* data) const
{
    int pos = 0;

    data[pos++] = 'A';
    data[pos++] = 'd';
    data[pos++] = 'v';
    data[pos++] = 'a';
    data[pos++] = 't';
    data[pos++] = 'e';
    data[pos++] = 'c';
    data[pos++] = 'h';
    data[pos++] = 0x00;
    Write16(data, pos, 5);
    data[pos++] = 0x05;

    memcpy(&data[pos], _config._mac, sizeof(_config._mac));
    pos += sizeof(_config._mac);
    data[pos++] = _config._dhcp;
    memcpy(&data[pos], _config._staticIP, sizeof(_config._staticIP));
    pos += sizeof(_config._staticIP);
    memcpy(&data[pos], _config._staticSubnetMask, sizeof(_config._staticSubnetMask));
    pos += sizeof(_config._staticSubnetMask);
    data[pos++] = _config._protocol;
    data[pos++] = _config._holdLastFrame;
    data[pos++] = 0; // We always do complex config : _config._simpleConfig;

    bool expanded = _config._forceExpanded;
    for (int i = 0; i < _config._numOutputs; i++) {
        Write16(data, pos, _config._outputPixels[i]);
        if (i >= _config._numOutputs / 2 && _config._outputPixels[i] > 0) {
            expanded = true;
        }
    }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputUniverse[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputStartChannel[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputNullPixels[i]; }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputZigZag[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputReverse[i]; }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputColourOrder[i]; }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputGrouping[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputBrightness[i]; }
    for (int i = 0; i < _config._numDMX; i++) { data[pos++] = _config._dmxOn[i]; }
    for (int i = 0; i < _config._numDMX; i++) { Write16(data, pos, _config._dmxUniverse[i]); }
    data[pos++] = _config._currentDriver;
    data[pos++] = _config._currentDriverType;
    data[pos++] = _config._currentDriverSpeed;
    data[pos++] = expanded ? 1 : 0;
    for (auto g : _config._gamma) { data[pos++] = g; }
    WriteString(data, pos, 40, _config._nickname);
    data[pos++] = _config._maxTargetTemp;

    return pos;
}

int Pixlite16::PrepareV6Config(uint8_t* data) const
{
    int pos = 0;

    data[pos++] = 'A';
    data[pos++] = 'd';
    data[pos++] = 'v';
    data[pos++] = 'a';
    data[pos++] = 't';
    data[pos++] = 'e';
    data[pos++] = 'c';
    data[pos++] = 'h';
    data[pos++] = 0x00;
    Write16(data, pos, 5);
    data[pos++] = 0x06;

    memcpy(&data[pos], _config._mac, sizeof(_config._mac));
    pos += sizeof(_config._mac);
    data[pos++] = _config._dhcp;
    memcpy(&data[pos], _config._staticIP, sizeof(_config._staticIP));
    pos += sizeof(_config._staticIP);
    memcpy(&data[pos], _config._staticSubnetMask, sizeof(_config._staticSubnetMask));
    pos += sizeof(_config._staticSubnetMask);
    data[pos++] = _config._protocol;
    data[pos++] = _config._holdLastFrame;
    data[pos++] = 0; // documentation is incorrect - 0 is advanced : _config._simpleConfig;
    bool expanded = _config._forceExpanded;
    for (int i = 0; i < _config._numOutputs; i++) {
        Write16(data, pos, _config._outputPixels[i]);
        if (i >= _config._numOutputs / 2 && _config._outputPixels[i] > 0) {
            expanded = true;
        }
    }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputUniverse[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputStartChannel[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputNullPixels[i]; }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputZigZag[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputReverse[i]; }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputColourOrder[i]; }
    for (int i = 0; i < _config._numOutputs; i++) { Write16(data, pos, _config._outputGrouping[i]); }
    for (int i = 0; i < _config._numOutputs; i++) { data[pos++] = _config._outputBrightness[i]; }
    for (int i = 0; i < _config._numDMX; i++) { data[pos++] = _config._dmxOn[i]; }
    for (int i = 0; i < _config._numDMX; i++) { Write16(data, pos, _config._dmxUniverse[i]); }
    data[pos++] = _config._currentDriver;
    data[pos++] = _config._currentDriverType;
    data[pos++] = _config._currentDriverSpeed;
    data[pos++] = expanded ? 1 : 0;
    for (auto g : _config._gamma) { data[pos++] = g; }
    WriteString(data, pos, 40, _config._nickname);
    data[pos++] = _config._maxTargetTemp;

    return pos;
}

int Pixlite16::PrepareV8Config(uint8_t* data) const
{
    int pos = 0;

    data[pos++] = 'A';
    data[pos++] = 'd';
    data[pos++] = 'v';
    data[pos++] = 'a';
    data[pos++] = 't';
    data[pos++] = 'e';
    data[pos++] = 'c';
    data[pos++] = 'h';
    data[pos++] = 0x00;
    Write16(data, pos, 5);
    data[pos++] = 0x08;

    memcpy(&data[pos], _config._mac, sizeof(_config._mac));
    pos += sizeof(_config._mac);
    data[pos++] = _config._dhcp;
    memcpy(&data[pos], _config._staticIP, sizeof(_config._staticIP));
    pos += sizeof(_config._staticIP);
    memcpy(&data[pos], _config._staticSubnetMask, sizeof(_config._staticSubnetMask));
    pos += sizeof(_config._staticSubnetMask);
    data[pos++] = _config._protocol;
    data[pos++] = _config._holdLastFrame;
    data[pos++] = 0; // documentation is incorrect - 0 is advanced : _config._simpleConfig;
    bool expanded = _config._forceExpanded;
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        Write16(data, pos, _config._outputPixels[i]);
        if (i >= _config._numOutputs / 2 && _config._outputPixels[i] > 0) {
            expanded = true;
        }
    }
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        Write16(data, pos, _config._outputUniverse[i]);
    }
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        Write16(data, pos, _config._outputStartChannel[i]);
    }
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        data[pos++] = _config._outputNullPixels[i];
    }
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        Write16(data, pos, _config._outputZigZag[i]);
    }
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        data[pos++] = _config._outputReverse[i];
    }
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        data[pos++] = _config._outputColourOrder[i];
    }
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        Write16(data, pos, _config._outputGrouping[i]);
    }
    for (size_t i = 0; i < _config._numOutputs; ++i) {
        data[pos++] = _config._outputBrightness[i];
    }
    for (size_t i = 0; i < _config._numDMX; ++i) {
        data[pos++] = _config._dmxOn[i];
    }
    for (size_t i = 0; i < _config._numDMX; ++i) {
        Write16(data, pos, _config._dmxUniverse[i]);
    }
    data[pos++] = _config._currentDriver;
    data[pos++] = _config._currentDriverType;
    data[pos++] = _config._currentDriverSpeed;
    data[pos++] = expanded ? 1 : 0;
    for (auto g : _config._gamma) {
        data[pos++] = g;
    }
    WriteString(data, pos, 40, _config._nickname);
    data[pos++] = _config._maxTargetTemp;

    return pos;
}

void Pixlite16::CreateDiscovery(uint8_t* buffer)
{
    buffer[0] = 'A';
    buffer[1] = 'd';
    buffer[2] = 'v';
    buffer[3] = 'a';
    buffer[4] = 't';
    buffer[5] = 'e';
    buffer[6] = 'c';
    buffer[7] = 'h';
    buffer[8] = 0x00;
    buffer[9] = 0x00;
    buffer[10] = 0x01;
    buffer[11] = 0x06;
}

bool Pixlite16::GetConfig(const std::string& localIp, std::string ip, const std::string& desiredip)
{
    bool res = false;

    // Must not memset: Config holds std::string/std::vector members, so zeroing
    // it leaks their buffers and wipes the declared defaults (subnet masks, gamma).
    _config = Config();

    sockets::UDPSocket discovery;

    if (ip == "" || ip == "255.255.255.255") {
        ip = "255.255.255.255";
    }

    if (!discovery.Open(ip == "255.255.255.255")) {
        spdlog::error("Error initialising PixLite/PixCon datagram.");
    } else if (!discovery.Bind(localIp, PIXLITE_PORT, false)) {
        spdlog::error("Error initialising PixLite/PixCon datagram ... {}", discovery.LastError());
    } else {
        uint8_t discoveryData[12];
        Pixlite16::CreateDiscovery(discoveryData);
        spdlog::debug("Sending discovery to pixlite: {}:{}.", UrlForLog(ip), PIXLITE_PORT);
        if (!discovery.SendTo(ip, PIXLITE_PORT, discoveryData, sizeof(discoveryData))) {
            spdlog::error("PixLite/PixCon error sending to {} => {}.", UrlForLog(ip), discovery.LastError());
        } else {
            uint32_t count = 0;
#define SLP_TIME 100
            while (count < 5000 && !discovery.WaitForData(SLP_TIME)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(SLP_TIME));
                count += SLP_TIME;
            }

            if (!discovery.WaitForData(1)) {
                spdlog::warn("No discovery responses.");
            }

            // look through responses for one that matches my ip
            while (discovery.WaitForData(1)) {
                uint8_t data[1500];
                memset(data, 0x00, sizeof(data));
                std::string pixliteIp;
                const int bytesRead = discovery.ReceiveFrom(data, sizeof(data), &pixliteIp, nullptr);

                if (bytesRead > 0 && data[10] == 0x02) {
                    spdlog::debug("   Discover response from {}.", pixliteIp);

                    if (desiredip == pixliteIp) {
                        spdlog::debug("   This is the one we wanted to see.");

                        bool connected = false;
                        _config._protocolVersion = data[11];
                        spdlog::debug("   Protocol version {}.", _config._protocolVersion);
                        switch (_config._protocolVersion) {
                        case 4:
                            connected = ParseV4Config(data, _config);
                            if (!connected) {
                                spdlog::error("   Failed to parse v4 config packet.");
                            }
                            break;
                        case 5:
                            connected = ParseV5Config(data, _config);
                            if (!connected) {
                                spdlog::error("   Failed to parse v5 config packet.");
                            }
                            break;
                        case 6:
                            connected = ParseV6Config(data, _config);
                            if (!connected) {
                                spdlog::error("   Failed to parse v6 config packet.");
                            }
                            break;
                        case 8:
                            connected = ParseV8Config(data, _config);
                            if (!connected) {
                                spdlog::error("   Failed to parse v8 config packet.");
                            }
                            break;
                        default:
                            spdlog::error("Unsupported Pixlite protocol version: {}.", _config._protocolVersion);
                            assert(false);
                            break;
                        }

                        if (connected) {
                            std::string const rcvIP = fmt::format("{}.{}.{}.{}", _config._currentIP[0], _config._currentIP[1], _config._currentIP[2], _config._currentIP[3]);

                            spdlog::debug("Found PixLite/PixCon controller on {}.", rcvIP);
                            spdlog::debug("    Model {} {:.1f}.", _config._modelName, (float)_config._hwRevision / 10.0);
                            spdlog::debug("    Firmware {}.", _config._firmwareVersion);
                            spdlog::debug("    Nickname {}.", _config._nickname);
                            spdlog::debug("    Brand {}.", _config._brand);
                            res = true;
                            break;
                        } else {
                            spdlog::error("Unable to download PixLite/PixCon controller configuration from {}.", UrlForLog(ip));
                        }
                    }
                    if (bytesRead > 0 && data[10] == 0x01) {
                        // ignore this ... this is the discovery we sent
                    } else {
                        spdlog::debug("   Not the controller we wanted to see.");
                    }
                } else if (bytesRead < 0) {
                    spdlog::error("Error reading PixLite/PixCon response => {}.", discovery.LastError());
                }
            }
        }
        discovery.Close();
    }

    return res;
}

bool Pixlite16::GetConfig()
{
    bool res = false;

    if (_ip != "") {
        res = GetConfig("", _ip, _ip);
    }

    // if we had no luck broadcast to all adapters and see if we can find it
    if (!res)
    {
        spdlog::warn("Trying broadcast to each adapter to see if we can find");

        for (const auto& lip : ip_utils::GetLocalIPs())
        {
            if (!res) {
                spdlog::warn("   Trying {}.", (const char*)lip.c_str());
                res = GetConfig(lip, "255.255.255.255", _ip);
            }
        }
    }

    return res;
}

// we populate what we can in the Config structure so we can be consistent with earlier versions
bool Pixlite16::GetMK3Config()
{
    if (_mk3APIVersion == "") {
        _mk3Ver = CurlManager::HTTPSGet("http://" + _ip + "/ver", "", "");
        try {
            nlohmann::json jsonVal = nlohmann::json::parse(_mk3Ver);

            if (!jsonVal.is_null()) {
                _mk3APIVersion = jsonVal["result"]["apiVer"][0]["maj"].get<std::string>() + "." + fmt::format("{}", jsonVal["result"]["apiVer"][0]["min"][1].get<int>());
                _config._modelName = jsonVal["result"]["prodName"].get<std::string>();
                _config._firmwareVersion = jsonVal["result"]["fwVer"].get<std::string>();
                _config._nickname = jsonVal["result"]["nickname"].get<std::string>();
                _config._brand = jsonVal["result"]["oem"].get<int>();
            }
        } catch (const nlohmann::json::exception& e) {
            spdlog::error("Pixlite16 GetMK3Config exception : {}.", e.what());
        } catch (const std::exception& ex) {
            spdlog::error("Pixlite16 GetMK3Config exception : {}.", ex.what());
        }
    }

    if (_mk3APIVersion != "") {
        std::string request = "{\"req\":\"configRead\",\"id\":1,\"params\":{\"path\":[\"\"]}}";
        _mk3Config = CurlManager::HTTPSPost("http://" + _ip + "/" + _mk3APIVersion, request, "", "", "JSON");

        try {
            nlohmann::json jsonVal = nlohmann::json::parse(_mk3Config);
            if (!jsonVal.is_null()) {
                _config._protocol = jsonVal["result"]["config"]["pix"]["dataSrc"].get<std::string>() == "Art-Net" ? 1 : 0;
                _config._holdLastFrame = jsonVal["result"]["config"]["pix"]["holdLastFrm"].get<bool>();
                _config._numOutputs = jsonVal["result"]["config"]["pixPort"]["pixCount"].size();
                _config._currentDriverExpanded = jsonVal["result"]["config"]["pix"]["expand"].get<bool>();
                _config._realOutputs = _config._numOutputs;
                if (!_config._currentDriverExpanded) {
                    _config._realOutputs /= 2;
                }
                _config._outputPixels.resize(_config._numOutputs);
                _config._outputUniverse.resize(_config._numOutputs);
                _config._outputStartChannel.resize(_config._numOutputs);
                _config._outputNullPixels.resize(_config._numOutputs);
                _config._outputZigZag.resize(_config._numOutputs);
                _config._outputReverse.resize(_config._numOutputs);
                _config._outputColourOrder.resize(_config._numOutputs);
                _config._outputGrouping.resize(_config._numOutputs);
                _config._outputBrightness.resize(_config._numOutputs);

                for (uint32_t i = 0; i < _config._numOutputs; ++i) {
                    _config._outputPixels[i] = jsonVal["result"]["config"]["pixPort"]["pixCount"][i].get<int>();
                    _config._outputUniverse[i] = jsonVal["result"]["config"]["pixPort"]["startUni"][i].get<int>();
                    _config._outputStartChannel[i] = jsonVal["result"]["config"]["pixPort"]["startCh"][i].get<int>();
                    _config._outputNullPixels[i] = jsonVal["result"]["config"]["pixPort"]["nullPix"][i].get<int>();
                    _config._outputZigZag[i] = jsonVal["result"]["config"]["pixPort"]["zigZag"][i].get<int>();
                    _config._outputReverse[i] = jsonVal["result"]["config"]["pixPort"]["reverse"][i].get<bool>();
                    _config._outputColourOrder[i] = EncodeColourOrder(jsonVal["result"]["config"]["pixPort"]["colorOrder"][i].get<std::string>());
                    _config._outputGrouping[i] = jsonVal["result"]["config"]["pixPort"]["group"][i].get<int>();
                    _config._outputBrightness[i] = jsonVal["result"]["config"]["pixPort"]["intensity"][i].get<int>();
                }
                _config._numDMX = jsonVal["result"]["config"]["auxPort"]["uni"].size();
                _config._dmxUniverse.resize(_config._numDMX);
                _config._dmxOn.resize(_config._numDMX);
                _config._realDMX = 0;
                for (uint32_t i = 0; i < _config._numDMX; ++i) {
                    _config._dmxUniverse[i] = jsonVal["result"]["config"]["auxPort"]["uni"][i].get<int>();
                    _config._dmxOn[i] = jsonVal["result"]["config"]["auxPort"]["mode"][i].get<std::string>() == "DMX512Out" ? 1 : 0;
                    if (_config._dmxOn[i])
                        ++_config._realDMX;
                }

                _config._protocolName = jsonVal["result"]["config"]["pix"]["pixType"].get<std::string>();
                _config._currentDriverSpeed = jsonVal["result"]["config"]["pix"]["freq"].get<int>();
                _config._pixelsCanBeSplit = jsonVal["result"]["config"]["pix"]["pixsSpanUni"].get<bool>();
            
                _config._gamma.resize(3);
                for (uint8_t i = 0; i < 3; ++i) {
                    if (jsonVal["result"]["config"]["pix"]["gammaOn"].get<bool>()) {
                        _config._gamma[i] = jsonVal["result"]["config"]["pix"]["gamma"][i].get<double>() * 10;
                    }
                    else
                    {
                        _config._gamma[i] = 0;
                    }
                }

                request = "{\"req\":\"constantRead\",\"id\":1,\"params\":{\"path\":[\"\"]}}";
                _mk3Constants = CurlManager::HTTPSPost("http://" + _ip + "/" + _mk3APIVersion, request, "", "", "JSON");

                return true;
            }
        } catch (const nlohmann::json::exception& e) {
            spdlog::error("Pixlite16 GetMK3Config exception : {}.", e.what());
        } catch (const std::exception& ex) {
            spdlog::error("Pixlite16 GetMK3Config exception : {}.", ex.what());
        }
    }

    return false;
}

void Pixlite16::PrepareDiscovery(Discovery& discovery)
{
    uint8_t discoveryData[12];
    Pixlite16::CreateDiscovery(discoveryData);

    discovery.AddBroadcast(PIXLITE_PORT, [&discovery](uint8_t* data, int len, const std::string &fromIP) {
        
        spdlog::debug("    Advatech discovery packet type : {}.", data[10]);
        if (data[10] == 0x02) {
            Pixlite16::Config it;
            memset((void*)&it, 0x00, sizeof(it));
            bool connected = false;
            it._protocolVersion = data[11];
            switch (it._protocolVersion) {
            case 4:
                connected = ParseV4Config(data, it);
                break;
            case 5:
                connected = ParseV5Config(data, it);
                break;
            case 6:
                connected = ParseV6Config(data, it);
                break;
            case 8:
                connected = ParseV8Config(data, it);
                break;
            default:
                spdlog::error("Unsupported protocol : {}.", it._protocolVersion);
                assert(false);
                break;
            }

            if (connected) {
                auto const rcvIP = fmt::format("{}.{}.{}.{}", it._currentIP[0], it._currentIP[1], it._currentIP[2], it._currentIP[3]);

                spdlog::debug("Found PixLite/PixCon controller on {}.",rcvIP);
                spdlog::debug("    Model {} {:.1f}.", it._modelName, (float)it._hwRevision / 10.0);
                spdlog::debug("    Firmware {}.", it._firmwareVersion);
                spdlog::debug("    Nickname {}.", it._nickname);
                spdlog::debug("    Brand {}.", it._brand);

                auto eth = new ControllerEthernet(discovery.GetOutputManager(), false);
                eth->SetIP(fmt::format("{}.{}.{}.{}", it._currentIP[0], it._currentIP[1], it._currentIP[2], it._currentIP[3]));
                eth->SetProtocol(OUTPUT_E131);
                eth->SetName(it._nickname);
                eth->EnsureUniqueId();
                bool mkII = Contains(it._modelName, "MkII");
                if (Contains(it._modelName, "PixLite")) {
                    eth->SetVendor("Advatek");
                    if (it._outputPixels.size() >= 16) {
                        if (mkII) {
                            eth->SetModel("PixLite 16 MkII");
                        }
                        else {
                            eth->SetModel("PixLite 16");
                        }
                    }
                    else {
                        if (mkII) {
                            eth->SetModel("PixLite 4 MkII");
                        }
                        else {
                            eth->SetModel("PixLite 4");
                        }
                    }
                }
                else {
                    eth->SetVendor("LOR");
                    eth->SetModel("PixCon 16");
                }
                discovery.AddController(eth);
            }
        }
        });
    discovery.SendBroadcastData(PIXLITE_PORT, discoveryData, sizeof(discoveryData));

    // MK3 Discovery
    uint8_t discoveryDataMK3[34]; // assumes we exclude no MAC Addresses

    discoveryDataMK3[0] = 'D';
    discoveryDataMK3[1] = 'i';
    discoveryDataMK3[2] = 's';
    discoveryDataMK3[3] = 'c';
    discoveryDataMK3[4] = 'P';
    discoveryDataMK3[5] = 'r';
    discoveryDataMK3[6] = 'o';
    discoveryDataMK3[7] = 't';
    discoveryDataMK3[8] = 0x12; // message id
    discoveryDataMK3[9] = 0x01;
    discoveryDataMK3[10] = 0x01; // version 0x0101
    discoveryDataMK3[11] = 0x01;
    discoveryDataMK3[12] = 0xFF; // all product families
    discoveryDataMK3[13] = 0xFF;
    discoveryDataMK3[14] = 0xFF;
    discoveryDataMK3[15] = 0xFF;
    discoveryDataMK3[16] = 0xFF; // OEM
    discoveryDataMK3[17] = 0xFF;
    discoveryDataMK3[18] = 0xFF;
    discoveryDataMK3[19] = 0xFF;
    discoveryDataMK3[20] = 0x00; // MAC Start
    discoveryDataMK3[21] = 0x00;
    discoveryDataMK3[22] = 0x00;
    discoveryDataMK3[23] = 0x00;
    discoveryDataMK3[24] = 0x00;
    discoveryDataMK3[25] = 0x00;
    discoveryDataMK3[26] = 0xFF; // MAC End
    discoveryDataMK3[27] = 0xFF;
    discoveryDataMK3[28] = 0xFF;
    discoveryDataMK3[29] = 0xFF;
    discoveryDataMK3[30] = 0xFF;
    discoveryDataMK3[31] = 0xFF;
    discoveryDataMK3[32] = 0x00; // Exclude MAC count
    discoveryDataMK3[33] = 0x00;

    discovery.AddMulticast("239.255.251.2", 49151, [&discovery](uint8_t* data, int len, const std::string &fromIP) {
        

        if (len >= 12 && data[0] == 'D' && data[1] == 'i' && data[2] == 's' && data[3] == 'c' && data[4] == 'P' && data[5] == 'r' && data[6] == 'o' && data[7] == 't' && data[8] == 0x21 && data[9] == 0x02) {
            uint16_t ver = (((uint16_t)data[10]) << 8) + data[11];

            // this code was referencing the 0x0101 spec so may not work for other versions
            if (ver != 0x0101) {
                spdlog::debug("MK3 discovery protocol version 0x&04x unknown ... this may cause issues.");
            }

            char cdata[8096];
            memset(cdata, 0x00, sizeof(cdata));
            memcpy(cdata, &data[12], std::min(sizeof(cdata), (size_t)len - 12));
            try {
            
                nlohmann::json jsonVal = nlohmann::json::parse(cdata);

                if (!jsonVal.is_null()) {
                    spdlog::debug("Found PixLite MK3 controller on {}.", jsonVal["ipAddr"].get<std::string>());
                    spdlog::debug("    Model {} {}.", jsonVal["prodName"].get<std::string>(), jsonVal["fwVer"].get<std::string>());
                    spdlog::debug("    Nickname {}.", jsonVal["nickname"].get<std::string>());

                    std::string protocol = OUTPUT_E131;

                    Pixlite16 p(jsonVal["ipAddr"].get<std::string>());
                    if (p.IsConnected()) {
                        if (p._config._protocol == 1) {
                            protocol = OUTPUT_ARTNET;
                        }
                    }

                    auto eth = new ControllerEthernet(discovery.GetOutputManager(), false);
                    eth->SetIP(jsonVal["ipAddr"].get<std::string>());
                    eth->SetProtocol(protocol); // this may not be true ... but I need to call a different api to work it out
                    eth->SetName(jsonVal["nickname"].get<std::string>());
                    eth->EnsureUniqueId();
                    eth->SetVendor("Advatek");
                    eth->SetModel(jsonVal["prodName"].get<std::string>());
                    discovery.AddController(eth);
                }
            } catch (const nlohmann::json::exception& e) {
                spdlog::error("MK3 discovery JSON parse error : {}.", e.what());
            } catch (std::exception& ex) {
                spdlog::error("MK3 discovery JSON parse error: {}.", ex.what());
            }
        }
    });
    discovery.SendData(49151, "239.255.251.1", discoveryDataMK3, sizeof(discoveryDataMK3));
}

bool Pixlite16::SendMk3Config(bool logresult) const
{
    // don't understand why someone would want to generate JSON by hand ... I guess its better than depending on a JSON library
    std::string request = "{\"req\":\"configChange\",\"id\":1,\"params\":{\"action\":\"save\",\"config\":{";

    bool expanded = _config._forceExpanded;
    int pp = 0;
    for (uint8_t i = 0; i < _config._outputPixels.size(); ++i) {
        if (_config._outputPixels[i] > 0) {
            pp = i + 1;
            if (i >= _config._numOutputs / 2 && _config._outputPixels[i] > 0) {
                expanded = true;
            }
        };
    }
    pp = pp <= _config._numOutputs / 2 ? _config._numOutputs / 2 : _config._numOutputs;

    request += fmt::format("\"dev\": {{\"nickname\":\"{}\"}},", _config._nickname); // escape curly braces with double curly braces

    request += "\"pix\":{";
    request += fmt::format("\"dataSrc\":\"{}\",", _config._protocol == 0 ? "sACN" : "Art-Net");
    request += fmt::format("\"pixType\":\"{}\",", Upper(_config._protocolName));
    if (Mk3FrequencyForProtocol(_config._protocolName) != 0) {
        request += fmt::format("\"freq\":{},", Mk3FrequencyForProtocol(_config._protocolName));
    }
    request += fmt::format("\"expand\":{},", expanded ? "true" : "false");
    request += "\"inFormat\":\"8Bit\",\"pixsSpanUni\":true},";

    // pix port
    request += "\"pixPort\":{";

    request += "\"pixCount\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        request += fmt::format("{}", _config._outputPixels[i]);
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "],";
    request += "\"startUni\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        request += fmt::format("{}", _config._outputUniverse[i]);
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "],";

    request += "\"startCh\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        request += fmt::format("{}", _config._outputStartChannel[i]);
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "],";

    request += "\"nullPix\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        request += fmt::format("{}", _config._outputNullPixels[i]);
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "],";

    request += "\"zigZag\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        if (_config._outputZigZag[i] == 0) {
            request += "1";
        }
        else {
            request += fmt::format("{}", _config._outputZigZag[i]);
        }
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "],";

    request += "\"group\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        request += fmt::format("{}", _config._outputGrouping[i]);
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "],";

    request += "\"reverse\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        request += fmt::format("{}", _config._outputReverse[i] ? "true" : "false");
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "],";
    
    request += "\"colorOrder\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        request += fmt::format("\"{}\"", DecodeColourOrder(_config._outputColourOrder[i]));
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "],";

    request += "\"intensity\": [";
    for (uint8_t i = 0; i < pp; ++i) {
        request += fmt::format("{}", _config._outputBrightness[i]);
        if (i != pp - 1) {
            request += ",";
        }
    }
    request += "]";

    request += "},";

    // aux port
    request += "\"auxPort\":{";

    bool alloff = true;
    for (uint8_t i = 0; i < _config._dmxOn.size(); ++i) {
        if (_config._dmxOn[i]) {
            alloff = false;
        }
    }

    if (!alloff) {
        request += "\"dataSrc\": [";
        for (uint8_t i = 0; i < _config._dmxOn.size(); ++i) {
            request += _config._protocol == 0 ? "\"sACN\"" : "\"Art-Net\"";
            if (i != _config._dmxOn.size() - 1) {
                request += ",";
            }
        }
        request += "],";
    }                   

    request += "\"mode\": [";
    for (uint8_t i = 0; i < _config._dmxOn.size(); ++i) {
        if (_config._dmxOn[i]) {
            request += "\"DMX512Out\"";
        } else {
            request += "\"Off\"";
        }
        if (i != _config._dmxOn.size() - 1) {
            request += ",";
        }
    }
    request += "]";

    if (!alloff) {
        request += ",\"uni\":[";
        for (uint8_t i = 0; i < _config._dmxUniverse.size(); ++i) {
            request += fmt::format("{}", _config._dmxUniverse[i]);
            if (i != _config._dmxUniverse.size() - 1) {
                request += ",";
            }
        }
        request += "]";
    }

    request += "}";

    request += "}}}";

    spdlog::debug(request);

    auto res = CurlManager::HTTPSPost("http://" + _ip + "/" + _mk3APIVersion, request, "", "", "JSON");

    bool result = false;

    try {
        nlohmann::json jsonVal = nlohmann::json::parse(res);
        if ( !jsonVal.is_null()) {
            if (jsonVal.contains("result")) {
                result = jsonVal["result"]["saved"].get<bool>() == true;
            } else if (jsonVal.contains("err")) {
                spdlog::error(jsonVal["err"]["msg"].get<std::string>());
            }
        }
    } catch (const nlohmann::json::exception& e) {
        spdlog::error("Pixlite16 exception : {}.", e.what());
    } catch (const std::exception& ex) {
        spdlog::error("Pixlite16 exception : {}.", ex.what());
    }
    return result;
}

bool Pixlite16::SendConfig(bool logresult) const
{
    if (!_mk3Ver.empty()) {
        return SendMk3Config(logresult);
    }

    sockets::UDPSocket config;

    if (!config.Open()) {
        spdlog::error("Error initialising PixLite/PixCon config datagram.");
        return false;
    }
    if (!config.Bind("", PIXLITE_PORT, false)) {
        spdlog::error("Error initialising PixLite/PixCon config datagram ... {}", config.LastError());
        return false;
    }

    spdlog::debug("PixLite/PixCon sending config to {}.", UrlForLog(_ip));

    uint8_t data[1500];
    memset(data, 0x00, sizeof(data));
    int size = 0;

    switch (_protocolVersion) {
    case 4:
        size = PrepareV4Config(data);
        break;
    case 5:
        size = PrepareV5Config(data);
        break;
    case 6:
        size = PrepareV8Config(data); // Yeah this is weird but they seem to prefer the V8 packet
        break;
    case 8:
        size = PrepareV8Config(data);
        break;
    default:
        spdlog::error("Unsupported protocol : {}.", _protocolVersion);
        assert(false);
        break;
    }

    if (size > 0) {
        config.SendTo(_ip, PIXLITE_PORT, data, size);
    }

    config.Close();

    return true;
}

void Pixlite16::DumpConfiguration(Pixlite16::Config& config)
{
    spdlog::debug("Dumping PixLite/PixCon configuration: Packet Version: {}.", config._protocolVersion);
    spdlog::debug("    MAC {:02X}:{:02X}:{:02X}:{:02X}:{:02X}:{:02X}", config._mac[0], config._mac[1], config._mac[2], config._mac[3], config._mac[4], config._mac[5]);
    spdlog::debug("    Nickname {} : {}", config._nicknameLen, config._nickname);
    spdlog::debug("    Model Name {} : {}", config._modelNameLen, config._modelName);
    spdlog::debug("    Firmware Version {} : {}", config._firmwareVersionLen, config._firmwareVersion);
    spdlog::debug("    Brand : {}", config._brand);
    spdlog::debug("    Hardware Revision : {}", config._hwRevision);
    spdlog::debug("    Minimum Assistant Version : {}.{}.{}", config._minAssistantVer[0], config._minAssistantVer[1], config._minAssistantVer[2]);
    spdlog::debug("    Current IP : {}.{}.{}.{}", config._currentIP[0], config._currentIP[1], config._currentIP[2], config._currentIP[3]);
    spdlog::debug("    Subnet Mask : {}.{}.{}.{}", config._currentSubnetMask[0], config._currentSubnetMask[1], config._currentSubnetMask[2], config._currentSubnetMask[3]);
    spdlog::debug("    DHCP : {}", config._dhcp);
    spdlog::debug("    Static IP : {}.{}.{}.{}", config._staticIP[0], config._staticIP[1], config._staticIP[2], config._staticIP[3]);
    spdlog::debug("    Static Subnet Mask : {}.{}.{}.{}", config._staticSubnetMask[0], config._staticSubnetMask[1], config._staticSubnetMask[2], config._staticSubnetMask[3]);
    spdlog::debug("    Network Protocol : {}", config._protocol);
    spdlog::debug("    Hold Last Frame : {}", config._holdLastFrame);
    spdlog::debug("    Pixels on port can span universe : {}", config._pixelsCanBeSplit);
    spdlog::debug("    Simple Config : {} (0 = simple)", config._simpleConfig);
    spdlog::debug("    Max Pixels Per Output : {}", config._maxPixelsPerOutput);
    spdlog::debug("    Num Pixel Outputs : {} but really {}", config._numOutputs, config._realOutputs);
    spdlog::debug("    Pixel Outputs :");
    for (int i = 0; i < config._numOutputs; i++) {
        spdlog::debug("        Pixel Output {}", i + 1);
        spdlog::debug("            Pixels {}", config._outputPixels[i]);
        spdlog::debug("            Universe/StartChannel {}/{}", config._outputUniverse[i], config._outputStartChannel[i]);
        spdlog::debug("            Null Pixels {}", config._outputNullPixels[i]);
        spdlog::debug("            Zig Zag {}", config._outputZigZag[i]);
        spdlog::debug("            Brightness {}", config._outputBrightness[i]);
        spdlog::debug("            Colour Order {}", config._outputColourOrder[i]);
        spdlog::debug("            Reverse {}", config._outputReverse[i]);
        spdlog::debug("            Grouping {}", config._outputGrouping[i]);
    }
    spdlog::debug("    Num DMX Outputs : {} but really {}", config._numDMX, config._realDMX);
    for (int i = 0; i < config._numDMX; i++) {
        spdlog::debug("        DMX Output {}", i + 1);
        spdlog::debug("            On {}", config._dmxOn[i]);
        spdlog::debug("            Universe {}", config._dmxUniverse[i]);
    }
    spdlog::debug("    Current Driver : {} ", config._currentDriver);
    spdlog::debug("    Current Driver Type : {} ", config._currentDriverType);
    spdlog::debug("    Current Driver Speed : {} ", config._currentDriverSpeed);
    spdlog::debug("    Current Driver Expanded : {} ", config._currentDriverExpanded);
    spdlog::debug("    Gamma : {:.1f}/{:.1f}/{:.1f} ", (float)config._gamma[0] / 10.0, (float)config._gamma[1] / 10.0, (float)config._gamma[2] / 10.0);
    spdlog::debug("    Temperature : {:.1f}/{} ", (float)config._temperature / 10.0, config._maxTargetTemp);
    spdlog::debug("    Voltage Banks : {} ", config._numBanks);
    for (int i = 0; i < config._numBanks; i++) {
        spdlog::debug("        Voltage Bank {} : {:.1f} ", i + 1, (float)config._bankVoltage[i] / 10.0);
    }
}
#pragma endregion

#pragma region Constructors and Destructors
Pixlite16::Pixlite16(const std::string& ip) : BaseController(ip, "")
{
    _connected = false;
    spdlog::debug("Requesting pixlite configuration.");
    if (GetConfig()) {
        spdlog::debug("*** Success connecting to PixLite/PixCon controller on {}.", UrlForLog(_ip));
        _protocolVersion = _config._protocolVersion;
        _model = _config._modelName;
        _version = _config._firmwareVersion;
        _connected = true;
    }
    else {
        spdlog::debug("Requesting pixlite MK3 configuration.");
        if (GetMK3Config()) {
           _model = _config._modelName;
           _version = _config._firmwareVersion;
            _connected = true;
            spdlog::debug(_mk3Ver);
            spdlog::debug(_mk3Config);
            spdlog::debug(_mk3Constants);
        }
    }

    if (!_connected) {
        spdlog::error("Error connecting to PixLite/PixCon controller on {}.", UrlForLog(_ip));
    }

    if (_connected) {
        DumpConfiguration(_config);
    }
}
#pragma endregion

#pragma region Getters and Setters
#ifndef DISCOVERYONLY
bool Pixlite16::SetOutputs(ModelManager* allmodels, OutputManager* outputManager, Controller* controller, UICallbacks* ui)
{
    //ResetStringOutputs(); // this shouldnt be used normally

    
    spdlog::debug("PixLite/PixCon Outputs Upload: Uploading to {}", UrlForLog(_ip));

    std::string check;
    UDController cud(controller, outputManager, allmodels, false);

    auto rules = ControllerCaps::GetControllerConfig(controller);
    bool success = cud.Check(rules, check);

    cud.Dump();

    spdlog::debug(check);

    // No capabilities definition for this vendor/model/variant. Check() already
    // reported that and returned false, but the port-count clamps below run
    // regardless of success and dereference rules, so stop here instead.
    if (rules == nullptr) {
        ui->ShowMessage("Not uploaded due to errors.\n" + check, "Error");
        return false;
    }

    if (controller->IsFullxLightsControl()) {

        for (auto& it : _config._outputPixels) {
            it = 0;
        }
        for (auto& it : _config._outputNullPixels) {
            it = 0;
        }
        for (auto& it : _config._outputZigZag) {
            it = 1;
        }
        for (auto& it : _config._outputGrouping) {
            it = 1;
        }
        for (auto& it : _config._outputColourOrder) {
            it = 0;
        }
        for (auto& it : _config._outputReverse) {
            it = 0;
        }
        for (auto& it : _config._outputBrightness) {
            it = 100;
        }

        for (auto& it : _config._dmxOn) {
            it = 0x00;
        }
    }

    // Handle varying maximum pixels based on expansion mode
    int maxPixels = 0;
    if (_config._numOutputs == 4 || _config._numOutputs == 8) {
        // 4 board
        if (cud.GetMaxPixelPort() > 4) {
            maxPixels = 510;
        }
        else {
            maxPixels = 1020;
        }
    }
    else if (_config._numOutputs == 16 || _config._numOutputs == 32) {
        // 16 board
        if (cud.GetMaxPixelPort() > 16) {
            maxPixels = 510;
        }
        else {
            maxPixels = 1020;
        }
    }

    std::list<Output*> outputs = controller->GetOutputs();
    _config._maxUsedPixelPort = cud.GetMaxPixelPort();
    _config._nickname = controller->GetName();
    _config._nicknameLen = _config._nickname.size();
    _config._protocolName = std::string("ws2811"); // we do this by default
    // The loop bound comes from our caps XML but the arrays are sized from what the
    // controller actually reported. When those disagree (firmware reporting fewer
    // outputs than the caps declare) the writes below would run off the end.
    const int maxPixelPort = std::min<int>(rules->GetMaxPixelPort(), (int)_config._outputUniverse.size());
    if (cud.GetMaxPixelPort() > maxPixelPort) {
        check += fmt::format("ERR: Controller reported {} pixel outputs but ports up to {} are in use.\n", maxPixelPort, cud.GetMaxPixelPort());
        success = false;
    }
    if (success && cud.GetMaxPixelPort() > 0) {
        for (int pp = 1; pp <= maxPixelPort; pp++) {
            if (cud.HasPixelPort(pp)) {

                // always go advanced ... it doesnt hurt and it makes the config always work
                _config._simpleConfig = 1;

                UDControllerPort* port = cud.GetControllerPixelPort(pp);

                if (port->Pixels() > maxPixels) {
                    check += fmt::format("ERR: String port {} has more pixels than this controller supports ({} when maximum is {}).\n", pp, port->Pixels(), maxPixels);
                    success = false;
                }

                // update the data
                _config._currentDriver = DecodeStringPortProtocol(port->GetProtocol());
                _config._protocolName = port->GetProtocol();
                _config._outputUniverse[pp - 1] = port->GetUniverse();
                _config._outputStartChannel[pp - 1] = port->GetUniverseStartChannel();
                _config._outputPixels[pp - 1] = port->Pixels();
                auto firstModel = port->GetFirstModel();
                if (firstModel != nullptr) {
                    _config._outputNullPixels[pp - 1] = firstModel->GetStartNullPixels(0);
                    _config._outputGrouping[pp - 1] = std::max(1, firstModel->GetGroupCount(1));
                    _config._outputBrightness[pp - 1] = firstModel->GetBrightness(100);
                    _config._outputColourOrder[pp - 1] = EncodeColourOrder(firstModel->GetColourOrder("RGB"));
                    _config._outputZigZag[pp - 1] = firstModel->GetZigZag(0);
                    _config._outputReverse[pp - 1] = firstModel->GetDirection("Forward") == "Reverse" ? 1 : 0;
                }

                port->CreateVirtualStrings(true);
                if (port->GetVirtualStringCount() > 1) {
                    check += fmt::format("WARN: String port {} has model settings that can't be uploaded.\n", pp);
                }
            }
        }
    }

    const int maxSerialPort = std::min<int>(rules->GetMaxSerialPort(), (int)_config._dmxUniverse.size());
    if (success && cud.GetMaxSerialPort() > maxSerialPort) {
        check += fmt::format("ERR: Controller reported {} serial outputs but ports up to {} are in use.\n", maxSerialPort, cud.GetMaxSerialPort());
        success = false;
    }
    if (success) {
        if (cud.GetMaxSerialPort() > 0) {
            for (int sp = 1; sp <= maxSerialPort; sp++) {
                if (cud.HasSerialPort(sp)) {
                    UDControllerPort* port = cud.GetControllerSerialPort(sp);

                    _config._dmxUniverse[sp - 1] = port->GetUniverse();
                    _config._dmxOn[sp - 1] = 0x01; // turn it on
                }
            }
        }
    }

    _config._forceExpanded = Lower(rules->GetCustomPropertyByPath("ForceExpanded", "false")) == "true";

    if (success) {
        if (check != "") {
            ui->ShowMessage("Upload warnings:\n" + check, "Warning");
        }

        DumpConfiguration(_config);

        return SendConfig(false);
    }

    ui->ShowMessage("Not uploaded due to errors.\n" + check, "Error");

    return false;
}
#endif
#pragma endregion

