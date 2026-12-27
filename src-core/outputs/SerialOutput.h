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

#include <vector>

#include "Output.h"

class SerialPort;

class SerialOutput : public Output
{
protected:

    #pragma region Member Variables
    SerialPort* _serial = nullptr;
    char _serialConfig[4];
    int64_t _dieTime = 0;
    std::vector<uint8_t> _prefix;
    std::vector<uint8_t> _postfix;
#pragma endregion

    #pragma region Private Functions
    virtual void SaveAttr(pugi::xml_node node) override;
    void SetDontDieUntil(int64_t dieTime) { _dieTime = dieTime; }
    #pragma endregion

public:

    #pragma region Constructors and Destructors
    SerialOutput(pugi::xml_node node);
    SerialOutput(const SerialOutput& from);
    SerialOutput();
    virtual ~SerialOutput() override;
    virtual pugi::xml_node Save(pugi::xml_node parent) override;
    #pragma endregion 

    #pragma region Static Functions
    static std::list<std::string> GetAvailableSerialPorts();
    static std::list<std::string> GetPossibleSerialPorts();
    static std::list<std::string> GetPossibleBaudRates();
    #pragma endregion

    #pragma region Getters and Setters
    virtual bool IsIpOutput() const override { return false; }
    virtual bool IsSerialOutput() const override { return true; }

    virtual std::string GetLongDescription() const override;

    virtual int GetMaxChannels() const override { return 0; }

    virtual bool AllowsBaudRateSetting() const { return true; }
    virtual int GetDefaultBaudRate() const { return 250000; }
    virtual void SetBaudRate(int baudRate) override
    {
        if (AllowsBaudRateSetting()) {
            Output::SetBaudRate(baudRate);
        }
        else {
            _baudRate = GetDefaultBaudRate();
            _dirty = true;
        }
    }

    virtual size_t TxNonEmptyCount() const override;
    virtual bool TxEmpty() const override;

    int GetId() const { return _universe; }
    void SetId(int id) { if (_universe != id) { _universe = id; _dirty = true; } }

    void SetPrefix(std::vector<uint8_t> prefix) { _prefix = prefix; }
    void SetPostfix(std::vector<uint8_t> postfix) { _postfix = postfix; }
    const std::vector<uint8_t>& GetPrefix() const { return _prefix; }
    const std::vector<uint8_t>& GetPostfix() const { return _postfix; }

    virtual std::string GetSortName() const override { return GetCommPort(); }

    PINGSTATE Ping() const;
    #pragma endregion

    #pragma region Operators
    bool operator==(const SerialOutput& output) const;
    #pragma endregion 

    #pragma region Start and Stop
    virtual bool Open() override;
    virtual void Close() override;
    #pragma endregion 

    #pragma region Frame Handling
    virtual void StartFrame(long msec) override;
    #pragma endregion 
};
