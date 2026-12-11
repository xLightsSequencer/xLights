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
#include <cstdint>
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
        int wheelSlot = 0; // GDTF WheelSlotIndex, 1-based; 0 = none
        bool hasPhysical = false;
        float physicalFrom = 0.0f;
        float physicalTo = 0.0f;

        DMXChannelValue() : low(0), high(0) {}
    };

    // One ChannelFunction of a channel: what a slice of the channel does and
    // the physical values (Hz, degrees...) at each end. DMX values are on the
    // 8 bit scale of the coarse channel.
    struct DMXChannelFunction {
        std::string attribute;
        std::string name;
        std::string wheel; // the Wheel a slot-selecting function picks from
        int dmxFrom = 0;
        int dmxTo = 255;
        float physicalFrom = 0.0f;
        float physicalTo = 1.0f;
        std::list<DMXChannelValue> sets; // 8 bit scale
        // set when the function applies only while another channel (the mode
        // master) is in a range: ModeFrom, scaled to 4 bytes
        std::string modeMaster;
        int64_t modeFrom = 0;
    };

    // Structure to hold parsed DMX channel information
    struct DMXChannelInfo {
        std::string attribute;
        int channelStart;
        int channels;
        // every byte's channel, coarse first; they need not be adjacent
        std::vector<int> offsets;
        // no Offset ("" or "None"): no DMX address to drive
        bool isVirtual = false;
        std::list<DMXChannelValue> values;
        std::vector<DMXChannelFunction> functions;

        DMXChannelInfo() : channelStart(0), channels(0) {}

        bool IsVirtual() const { return isVirtual; }
        int Fine() const {
            if (offsets.size() >= 2) {
                return offsets[1];
            }
            return channels >= 2 ? channelStart + 1 : 0;
        }
        bool IsMovingHead() const {
            return !IsVirtual() && (attribute == "Pan" || attribute == "Tilt");
        }
    };

    // A slot of a GDTF wheel. mediaFileName names its image in the archive's
    // wheels/ folder; imagePath is set once ExtractGdtfWheelMedia saved it.
    struct GdtfWheelSlot {
        std::string name;
        std::string mediaFileName;
        std::string imagePath;
        // colour filter as CIE "x,y,Y" (colour wheels)
        std::string color;
        // number of Facet elements (prism wheels)
        int facets = 0;
        // three or more facets whose offsets lie on one line (a linear prism)
        bool facetsInLine = false;
    };

    // Whether facet offsets (x, y pairs) lie on one line: three or more
    // points, spread out, none far off the line through the two farthest apart.
    bool FacetOffsetsInLine(const std::vector<std::pair<float, float>>& offsets);
    // A Facet's offset from its Rotation matrix "{a,b,c}{d,e,f}{g,h,i}": the
    // translation column (c, f), else the translation row (g, h).
    bool FacetOffset(const std::string& rotation, float& x, float& y);

    // Structure to hold parsed GDTF data
    struct GdtfModelData {
        std::list<DMXChannelInfo> channels;
        int totalChannels;
        bool isMovingHead;
        std::string selectedMode;
        std::string fixtureName;
        std::map<std::string, std::vector<GdtfWheelSlot>> wheels;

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

    // Saves the gobo images the wheels refer to under
    // <showDir>/gobos/<fixture name>/ and records each slot's imagePath.
    // `wheelFiles` maps a file name inside the archive's wheels/ folder
    // ("gobo1.png") to its bytes; the caller reads the archive. Formats
    // xlImage can't read (SVG) are skipped. Returns the number saved.
    int ExtractGdtfWheelMedia(GdtfModelData& data,
                              const std::map<std::string, std::vector<uint8_t>>& wheelFiles,
                              const std::string& showDir);

    // Convert parsed GDTF data to DMX model
    Model* CreateDmxModelFromGdtfData(
        Model* existingModel,
        const GdtfModelData& gdtfData,
        ModelManager& modelManager
    );

} // namespace XmlSerialize
