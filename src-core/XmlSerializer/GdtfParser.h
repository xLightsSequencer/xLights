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
#include <map>
#include <string>
#include <list>
#include <vector>

class Model;
class ModelManager;
class UICallbacks;

namespace XmlSerialize {

    // Structure to hold parsed DMX channel value information
    struct DMXChannelValue {
        std::string description;
        int low;
        int high;

        DMXChannelValue() : low(0), high(0) {}
    };

    // One ChannelFunction of a channel: what a slice of the channel does and
    // the physical values (Hz, degrees...) at each end. DMX values are on the
    // 8 bit scale of the coarse channel.
    struct DMXChannelFunction {
        std::string attribute;
        std::string name;
        int dmxFrom = 0;
        int dmxTo = 255;
        float physicalFrom = 0.0f;
        float physicalTo = 1.0f;
        std::list<DMXChannelValue> sets; // 8 bit scale
    };

    // Structure to hold parsed DMX channel information
    struct DMXChannelInfo {
        std::string attribute;
        int channelStart;
        int channels;
        std::list<DMXChannelValue> values;
        std::vector<DMXChannelFunction> functions;

        DMXChannelInfo() : channelStart(0), channels(0) {}

        bool IsMovingHead() const {
            return attribute == "Pan" || attribute == "Tilt";
        }
    };

    // Structure to hold parsed GDTF data
    struct GdtfModelData {
        std::list<DMXChannelInfo> channels;
        int totalChannels;
        bool isMovingHead;
        std::string selectedMode;

        GdtfModelData() : totalChannels(0), isMovingHead(false) {}
    };

    // Parse GDTF description.xml and return structured data
    // Returns true if parsing was successful, false if cancelled or failed
    bool ParseGdtfDescriptionXml(
        pugi::xml_document& gdtf_doc,
        ModelManager& modelManager,
        UICallbacks* uiCallbacks,
        bool& cancelled,
        GdtfModelData& outData
    );

    // Convert parsed GDTF data to DMX model
    Model* CreateDmxModelFromGdtfData(
        Model* existingModel,
        const GdtfModelData& gdtfData,
        ModelManager& modelManager
    );

} // namespace XmlSerialize
