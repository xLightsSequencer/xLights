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

#include <list>
#include <vector>
#include <map>
#include <string>

#include <pugixml.hpp>

class Controller;
class BaseController;

class ControllerCaps
{
    #pragma region Member Variables
    std::string _vendor;
    std::string _model;
    pugi::xml_node _config;
    #pragma endregion

    #pragma region Static Variables
    static std::map<std::string, std::map<std::string, std::list<ControllerCaps*>>> __controllers;
    static std::vector<pugi::xml_document> __sourceDocs;
    #pragma endregion

    bool SupportsPixelPortCommonSettings() const;

public:

    #pragma region Constructors and Destructors
    ControllerCaps(const std::string& v, const std::string& m, pugi::xml_node n) : _vendor(v), _model(m), _config(n) {}
    virtual ~ControllerCaps() {}
    #pragma endregion Constructors and Destructors

    #pragma region Static Functions
    static void LoadControllers();
    static void UnloadControllers();

    static std::list<std::string> GetVendors(const std::string& type);
    static std::list<std::string> GetModels(const std::string& type, const std::string& vendor);
    static std::list<std::string> GetVariants(const std::string& type, const std::string& vendor, const std::string& model);

    static ControllerCaps* GetControllerConfig(const std::string& vendor, const std::string& model, const std::string& variant);
    static ControllerCaps* GetControllerConfig(const Controller* const controller);
    static ControllerCaps* GetControllerConfigByID(const std::string& ID);
    static ControllerCaps* GetControllerConfigByVendor(const std::string& vendor);
    static ControllerCaps* GetControllerConfigByModel(const std::string& model, const std::string& variant);
    static ControllerCaps* GetControllerConfigByAlternateName(const std::string& vendor, const std::string& model, const std::string& variant);
    static ControllerCaps* GetControllerConfigByIDAndCapeVersion(const std::string& ID, const std::string& capeVersion);

    #pragma endregion Static Functions

    #pragma region Getters and Setters
    bool SupportsUpload() const;
    bool SupportsFullxLightsControl() const;
    bool SupportsInputOnlyUpload() const;
    bool NeedsDDPInputUpload() const;
    bool SupportsLEDPanelMatrix() const;
    bool SupportsPWM() const;
    bool SupportsVirtualMatrix() const;
    bool SupportsVirtualStrings() const;
    bool SupportsSmartRemotes() const;
    bool SupportsRemotes() const;
    bool SupportsAutoLayout() const;
    bool SupportsAutoUpload() const;
    bool DDPStartsAtOne() const;
    bool SupportsUniversePerString() const;
    bool SupportsMultipleSimultaneousOutputProtocols() const;
    bool SupportsMultipleSimultaneousInputProtocols() const;
    bool MergeConsecutiveVirtualStrings() const;
    bool AllInputUniversesMustBeSameSize() const;
    bool AllInputUniversesMustBe510() const;
    bool UniversesMustBeInNumericalOrder() const;
    bool UniversesMustBeSequential() const;
    bool PixelPortsMustBeSequential() const;
    bool NoWebUI() const;
    bool SupportsPixelPortBrightness() const;
    bool SupportsPixelPortGamma() const;
    bool SupportsDefaultGamma() const;
    bool SupportsDefaultBrightness() const;
    bool SupportsPixelPortNullPixels() const;
    bool SupportsPixelPortEndNullPixels() const;
    bool SupportsPixelPortGrouping() const;
    bool SupportsPixelZigZag() const;
    bool SupportsTs() const;
    bool SupportsPixelPortDirection() const;
    bool SupportsPixelPortColourOrder() const;
    bool SupportsEthernetInputProtols() const;
    bool SupportsSerialInputProtols() const;
    bool IsPlayerOnly() const;
    bool NeedsFullUniverseForDMX() const;
    bool AllSmartRemoteTypesPerPortMustBeSame() const;
    bool DMXAfterPixels() const;
    bool OpenSourceFirmware() const;

    int GetSmartRemoteCount() const;
    int GetMaxInputE131Universes() const;
    int GetMaxPixelPort() const;
    int GetMaxSerialPort() const;
    int GetMaxPWMPort() const;
    int GetMaxVirtualMatrixPort() const;
    int GetMaxLEDPanelMatrixPort() const;
    int GetMaxPixelPortChannels() const;
    int GetMaxSerialPortChannels() const;
    int GetMaxDDPChannels() const;
    int GetDDPChannelsPerPixel() const;
    int GetMaxInputUniverseChannels() const;
    int GetMinInputUniverseChannels() const;
    int GetMaxPacing() const;
    int GetNumberOfBanks() const;
    int GetBankSize() const;
    int GetMaxStartNullPixels() const;
    int GetMaxEndNullPixels() const;
    int GetMaxGroupPixels() const;
    int GetMinGroupPixels() const;
    int GetMaxZigZagPixels() const;
    int GetMaxPixelsAt40FPS() const;
    int GetMaxPixelsAt40FPS_SR() const;

    bool IsValidPixelProtocol(const std::string& protocol) const;
    // Some controllers allow a different pixel protocol per port but not every
    // combination of them - a shared bit cell they can only latch once, say.
    // Where that is so the protocols are partitioned into groups and only one
    // group may be in use at a time.  No groups declared means no restriction
    // beyond SupportsMultipleSimultaneousOutputProtocols.
    bool ArePixelProtocolsCompatible(const std::string& a, const std::string& b) const;
    bool IsValidSerialProtocol(const std::string& protocol) const;

    // Besides its own UARTs (ports 1..GetMaxSerialPort()) an FPP controller can drive serial
    // adapters plugged into it, a USB DMX or LOR dongle say.  Those take port numbers from a
    // fixed block so that changing the cape or variant never moves a model onto a different
    // device.
    static constexpr int FIRST_EXTRA_SERIAL_PORT = 17;
    bool SupportsExtraSerialPorts() const;
    std::vector<int> GetExtraSerialPorts() const;
    bool IsExtraSerialPort(int port) const;
    bool IsValidSerialPort(int port) const;
    // An adapter is a full DMX universe even where the cape's own UARTs are limited, or absent.
    int GetMaxSerialPortChannels(int port) const;
    // The device the controller opens for a serial port, "" if the caps don't name one.
    std::string GetSerialPortDevice(int port) const;
    // What to call a serial port in the UI: "Serial Port 1 (DMX1)", "ttyUSB0".
    std::string GetSerialPortLabel(int port) const;
    bool IsValidInputProtocol(const std::string& protocol) const;
    bool IsSerialController() const;

    const std::string &GetVendor() const { return _vendor; }
    const std::string &GetModel() const { return _model; }

    std::string GetVariantName() const;
    std::string GetID() const;
    // Short name for lists: the Variant's DisplayName attribute if set,
    // otherwise MakeDisplayName(model, variant).
    std::string GetDisplayName() const;
    // The variant alone when it already names the model (e.g. "K8-Max"),
    // "model (variant)" when it only qualifies it, the model when it is empty.
    static std::string MakeDisplayName(const std::string& model, const std::string& variant);

    std::string GetPreferredInputProtocol() const;
    std::string GetPreferredState() const;

    std::vector<std::string> GetInputProtocols() const;
    std::vector<std::string> GetPixelProtocols() const;
    std::vector<std::vector<std::string>> GetPixelProtocolGroups() const;
    std::vector<std::string> GetSerialProtocols() const;
    std::vector<std::string> GetAllProtocols() const;
    std::vector<std::string> GetSmartRemoteTypes() const;
    std::vector<std::string> GetAlternativeNames() const;
    std::vector<std::string> GetAlternativeVariantNames() const;
    bool MatchesFPPCapeVersion(const std::string& capeVersion) const;

    std::string GetCustomPropertyByPath(const std::string path, const std::string& def = "") const;
    
    
    std::string GetConfigDriver() const;
    bool DisableMonitoring() const;

    void Dump() const;

    struct ExtraPropertyDef {
        std::string name;
        std::string label;
        std::string defaultValue;
        std::string type; // "String" or "Enum"
        std::vector<std::string> values; // populated for Enum type
    };
    std::vector<ExtraPropertyDef> GetExtraPropertyDefs() const;

    #pragma endregion
};
