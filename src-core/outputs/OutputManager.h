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

#include <pugixml.hpp>

#include <functional>
#include <list>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "../utils/LayoutLock.h"
#include "../utils/LayoutRenameLog.h"

class Output;
class Controller;
class TestPreset;
class UICallbacks;
class ControllerEthernet;

#define NETWORKSFILE "xlights_networks.xml";

class OutputManager
{
    #pragma region Member Variables
    std::string _filename;
    std::list<Controller*> _controllers;
    std::list<std::pair<Output*, Controller*>> _conversionOutputs;
    std::list<TestPreset*> _testPresets;
    int _syncUniverse = 0;
    bool _syncEnabled = false;
    bool _dirty = false;
    int _suppressFrames = 0;
    bool _parallelTransmission = false;
    bool _outputting = false; // true if we are currently sending out data
    bool _didConvert = false;
    std::string _globalFPPProxy;
    std::string _globalForceLocalIP;
    std::mutex _outputCriticalSection; // used to protect areas that must be single threaded
    std::function<std::vector<std::pair<int32_t, int32_t>>()> _blockedProvider;
    std::vector<std::pair<int32_t, int32_t>> _blockedChannels; // sorted by start
    mutable std::mutex _blockedLock;
    std::string _baseShowDir = "";
    bool _autoUpdateFromBaseShowDir = false;
    std::string _baseControllersSyncedTime = "";
    // Loaded show dir. Used at save time to derive the relative
    // form of `_baseShowDir` so the base-folder link survives
    // moving the show between machines (e.g. desktop ↔ iPad).
    std::string _showDir = "";
    LayoutRenameLog _renameLog;
    const LayoutLock* _layoutLock = nullptr;
    #pragma endregion

    #pragma region Static Variables
    static bool __isSync; // copied here so it can be accessed statically
    static int _lastSecond;
    static int _currentSecond;
    static int _lastSecondCount;
    static int _currentSecondCount;
    static bool _isRetryOpen;
    static bool _isInteractive;
    // Callback for user confirmation prompts (replaces wxMessageBox in non-UI code)
    static std::function<bool(const std::string& message, const std::string& title)> _confirmCallback;
    #pragma endregion

    #pragma region Private Functions
    bool ConvertStartChannel(const std::string sc, std::string& newsc) const;
    bool LoadImpl(const std::string& showdir, bool syncEnabled, const std::string* text, bool ping = true);
    void AsyncPingAll();
    #pragma endregion 

public:

    #pragma region Constructors and Destructors
    OutputManager();
    ~OutputManager();
    #pragma endregion 

    #pragma region Save and Load
    bool Load(const std::string& showdir, bool syncEnabled = false);
    // Loads the controllers from `text` (the networks file's contents, e.g. a
    // merge result) instead of reading the file; the guard is not touched.
    // ping false is for a manager that only edits the controllers: destroying
    // one waits for every ping it started.
    bool LoadFromText(const std::string& showdir, const std::string& text, bool ping = true);
    bool Save();
    // Writes the current controllers to another file without changing which
    // file this manager loads from or its dirty state.
    bool SaveCopyTo(const std::string& path);
    std::string SaveToString();
    void SaveToXML(pugi::xml_document& doc);
    const std::string& GetNetworksFilePath() const { return _filename; }
    bool DidConvert() const { return _didConvert; }
    bool ConvertModelStartChannels(pugi::xml_node modelsNode) const;
    #pragma endregion 

    #pragma region Static Functions
    static std::string GetNetworksFileName() { return NETWORKSFILE; }
    static void RegisterSentPacket();
    static bool IsRetryOpen() { return _isRetryOpen; }
    static void SetRetryOpen(bool retryOpen) { _isRetryOpen = retryOpen; }
    static bool IsInteractive() { return _isInteractive; }
    static void SetInteractive(bool interactive) { _isInteractive = interactive; }
    static void SetConfirmCallback(std::function<bool(const std::string&, const std::string&)> cb) { _confirmCallback = std::move(cb); }
    // Ask user for confirmation. Returns true if confirmed, false if declined or non-interactive.
    static bool Confirm(const std::string& message, const std::string& title) {
        if (_isInteractive && _confirmCallback) return _confirmCallback(message, title);
        return false;
    }
    static std::vector<std::string> GetExportHeaders();
    #pragma endregion

    #pragma region Base Show Dir
    std::string GetBaseShowDir() const
    {
        return _baseShowDir;
    }
    void SetBaseShowDir(const std::string& baseShowDir)
    {
        if (_baseShowDir != baseShowDir)
        {
            _baseShowDir = baseShowDir;
            _dirty = true;
        }
    }
    bool IsAutoUpdateFromBaseShowDir() const
    {
        return _autoUpdateFromBaseShowDir;
    }
    void SetAutoUpdateFromBaseShowDir(bool update)
    {
        if (update != _autoUpdateFromBaseShowDir)
        {
            _autoUpdateFromBaseShowDir = update;
            _dirty = true;
        }
    }
    // Returns true if the base networks file loaded and the merge ran (even if nothing changed);
    // false only if the base file could not be loaded. Optional 'changed' reports whether any
    // controller content was actually modified.
    bool MergeFromBase(bool prompt, bool& acceptAll, bool& rejectAll, UICallbacks* ui = nullptr, bool* changed = nullptr);
    bool NeedsBaseControllersUpdate() const;
    void MarkBaseControllersSynced();
    #pragma endregion

    #pragma region Controller Management
    std::list<Controller*> GetControllers() const { return _controllers; }
    std::list<ControllerEthernet*> GetControllers(const std::string& ip);
    std::list<ControllerEthernet*> GetControllers(const std::string& ip, const std::string hostname);
    // While the layout lock is set, Save, DeleteController and MoveController
    // refuse (AddController does not: its callers keep using the pointer).
    void SetLayoutLock(const LayoutLock* lock) { _layoutLock = lock; }
    bool IsLayoutLocked() const { return _layoutLock != nullptr && _layoutLock->IsLocked(); }
    void AddController(Controller* controller, int pos = -1);
    void DeleteController(const std::string& controllerName);
    void DeleteAllControllers();
    void MoveController(Controller* controller, int toControllerNumber);
    Controller* GetController(const std::string& name) const;
    Controller* GetControllerByObjectId(const std::string& id) const;
    Controller* GetController(int32_t absoluteChannel, int32_t& startChannel) const; // returns the controller - equivalent to the old level 1
    std::vector<Controller*> GetControllersInRange(int32_t startChannel, int32_t endChannel) const;
    Controller* GetControllerWithIP(const std::string& ip);
    Controller* GetControllerIndex(int index) const;
    int GetControllerIndex(Controller* c);
    int GetControllerCount() const { return _controllers.size(); }
    int GetControllerCount(const std::string& type, const std::string& ip) const;
    std::list<std::string> GetControllerNames() const;
    // Controller renames since the controllers were last loaded or saved.
    // Controller::SetName records them for controllers this manager holds.
    LayoutRenameLog& GetRenameLog() { return _renameLog; }
    const LayoutRenameLog& GetRenameLog() const { return _renameLog; }
    bool HoldsController(const Controller* controller) const;
    std::list<std::string> GetAutoLayoutControllerNames() const;
    bool IsControllerNameUnique(const std::string& name) const;
    #pragma endregion 

    #pragma region Output Management
    int GetOutputCount() const;
    std::vector<Output*> GetAllOutputs(const std::string& ip, const std::string& hostName = std::string()) const;
    std::vector<Output*> GetAllOutputs() const;
    std::vector<Output*> GetOutputs() const { return GetAllOutputs(); }
    Output* GetOutput_CONVERT(int outputNumber) const;
    Output* GetOutput(int32_t absoluteChannel, int32_t& startChannel) const; // returns the output ... even if it is in a collection
    Output* GetOutput(int universe, const std::string& ip) const;
    #pragma endregion 

    #pragma region Channel Mapping
    int32_t GetTotalChannels() const;

    //both outputNumber and startChannel are 0 based
    int32_t GetOutputsAbsoluteChannel(int universeIndex, int32_t startChannel) const;
    int32_t GetAbsoluteChannel(int controllerIndex, int32_t startChannel) const;
    int32_t GetAbsoluteChannel(const std::string& ip, int universe, int32_t startChannel) const;
    int32_t DecodeStartChannel(const std::string& startChannelString);
    #pragma endregion 

    #pragma region Getters and Setters
    std::string GetFirstUnusedCommPort() const;

    std::list<int> GetIPUniverses(const std::string& ip = std::string()) const;
    std::list<std::string> GetIps() const;

    std::string GetGlobalForceLocalIP() const { return _globalForceLocalIP; }
    void SetGlobalForceLocalIP(const std::string& forceLocalIP);

    std::string GetGlobalFPPProxy() const { return _globalFPPProxy; }
    void SetGlobalFPPProxy(const std::string& globalFPPProxy);
    
    void SetShowDir(const std::string& showDir);
    
    void SuspendAll(bool suspend);
    
    void SetParallelTransmission(bool parallel) { _parallelTransmission = parallel; }
    bool GetParallelTransmission() const { return _parallelTransmission; }
    
    int GetPacketsPerSecond() const;
    
    void UpdateUnmanaged();
    
    std::string UniqueName(const std::string& prefix);

    bool IsIDUsed(int id, Controller* exclude = nullptr);
    int UniqueId();

    void SomethingChanged() const;
    bool IsDirty() const;
    // The file now holds what SaveToString() gave (it was written for a merged save).
    void MarkSaved() { _dirty = false; }

    bool AtLeastOneOutputUsingProtocol(const std::string& protocol) const;
    std::list<std::string> GetForceIPs(const std::string& protocol) const;

    void SetSuppressFrames(int suppressFrames) { if (_suppressFrames != suppressFrames) { _suppressFrames = suppressFrames; _dirty = true; } }
    int GetSuppressFrames() const { return _suppressFrames; }
    
    std::string GetChannelName(int32_t channel);

    bool IsOutputOpenInAnotherProcess();
    #pragma endregion 

    #pragma region Start and Stop
    bool StartOutput();
    void ResolveControllerIPs(bool includeInactive, bool wait = true) const;
    bool StartControllerOutputs(Controller* controller);
    void StopOutput();
    bool IsOutputting() const { return _outputting; }
    size_t TxNonEmptyCount();
    bool TxEmpty();
    #pragma endregion 

    #pragma region Frame Handling
    void StartFrame(long msec);
    void EndFrame();
    void ResetFrame();
    void SendHeartbeat();
    #pragma endregion 

    #pragma region Packet Sync
    bool IsSyncEnabled() const { return _syncEnabled; }
    static bool IsSyncEnabled_() { return __isSync; }
    void SetSyncEnabled(bool syncEnabled) {
        if (_syncEnabled != syncEnabled) {
            _syncEnabled = syncEnabled;
            OutputManager::__isSync = syncEnabled;
            _dirty = true;
            if (!_syncEnabled) SetSyncUniverse(0);
        }
    }
    int GetSyncUniverse() const { return _syncUniverse; }
    void SetSyncUniverse(int syncUniverse) {
        if (_syncUniverse != syncUniverse) {
            _syncUniverse = syncUniverse;
            _dirty = true;
        }
    }
    #pragma endregion 

    #pragma region Data Setting
    void SetOneChannel(int32_t channel, unsigned char data);
    void SetManyChannels(int32_t channel, unsigned char* data, size_t size);
    void AllOff(bool send = true);
    // Channel ranges (0-based start, count) always sent as 0, whatever the
    // caller asks for: machines xLights must not drive (e.g. flame and spark
    // machines while SFX output is off). The provider is asked again each
    // time output starts and on RefreshBlockedChannels.
    using ChannelRanges = std::vector<std::pair<int32_t, int32_t>>;
    void SetBlockedChannelsProvider(std::function<ChannelRanges()> provider);
    void RefreshBlockedChannels();
    [[nodiscard]] ChannelRanges GetBlockedChannels() const;
    #pragma endregion 

    #pragma region Test Presets
    std::list<std::string> GetTestPresets();
    TestPreset* GetTestPreset(std::string preset);
    TestPreset* CreateTestPreset(std::string preset);
    void DeleteTestPreset();
    #pragma endregion 

    void SortControllersbyName();
    void SortControllersbyID();
    void SortControllersbyIP();
    void SortControllersbyFPPProxy();
    void SortControllersbyModel();
    void SortControllersbyProtocal();

};
