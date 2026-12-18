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
#include "../models/Model.h"
#include <pugixml.hpp>
#include <optional>
#include <map>
#include <vector>
#include <string>

namespace XmlSerialize {

std::vector<std::vector<std::vector<int>>> ParseCustomModel(const std::string& customModel);
std::vector<std::vector<std::vector<int>>> ParseCompressed(const std::string& compressed);
std::vector<std::vector<std::vector<int>>> ParseCustomModelDataFromXml(pugi::xml_node node);
void DeserializeFaceInfo(pugi::xml_node f, FaceStateData & faceInfo);
void DeserializeStateInfo(pugi::xml_node f, FaceStateData & stateInfo);

void DeserializeModelScreenLocationAttributes(BaseObject* object, pugi::xml_node node, bool importing);
void DeserializeTwoPointScreenLocationAttributes(BaseObject* object, pugi::xml_node node);
void DeserializeThreePointScreenLocationAttributes(BaseObject* object, pugi::xml_node node);
// minPoints lets a Poly Line deserializer enforce its own >= 2 point
// invariant (it computes segment count as points - 1) while Multi Point,
// which shares this screen location but has no such invariant, keeps the
// default floor of one point.
void DeserializePolyPointScreenLocationAttributes(BaseObject* object, pugi::xml_node node, int minPoints = 1);

// Layouts saved before world positioning (versionNumber 1/2, before 2018) stored positions as
// fractions of the preview. This rewrites such a node into world units for the preview size,
// leaving offsetXpct/PreviewScaleX/PreviewScaleY in place for FinishLegacyScreenLocationUpgrade.
// It writes the node only when it holds the old form, so a second call is read-only; it must run
// before models are loaded in parallel, because pugixml cannot be written from several threads.
void UpgradeLegacyScreenLocationNode(pugi::xml_node node, int previewW, int previewH);
// The part of the upgrade that needs the loaded object: a boxed scale depends on the render size
// set by Setup(), and versionNumber 3 boxed rotations had X and Y with the opposite sign.
void FinishLegacyScreenLocationUpgrade(BaseObject* object, pugi::xml_node node, int previewW, int previewH);

void SerializeModelGroupsForModel(const Model* object, pugi::xml_node docNode, const std::vector<const Model*>& exportedModels);
void AddDimensions(pugi::xml_node node, const Model* m);

// Rewrites relative file references in a subtree to absolute paths under baseDir.
// Nodes read out of a base show folder carry paths relative to *that* folder, so
// they must be anchored before being merged into a different show folder.
void AbsolutizeFileReferences(pugi::xml_node node, const std::string& baseDir);
// The inverse, for nodes about to be written into a base show folder: absolute
// references under baseDir become relative to it. Touches exactly the attributes
// AbsolutizeFileReferences re-anchors, so the pair round-trips.
void RelativizeFileReferences(pugi::xml_node node, const std::string& baseDir);

// String-based variants (no DOM; write directly into a StringSerializingVisitor)
// Declared here for convenience; StringSerializingVisitor is defined globally (not in this namespace).
void SerializeModelGroupsForModelToString(const Model* model, class StringSerializingVisitor& visitor);
void AddDimensionsToString(const Model* m, class StringSerializingVisitor& visitor);

// Data structure for importing custom models
struct CustomModelImportData {
    std::string name;
    int width;
    int height;
    int depth;
    std::vector<std::vector<std::vector<int>>> modelData;

    // Submodel data
    struct SubModelData {
        std::string name;
        bool vertical;
        bool isRanges;
        std::vector<std::string> strands;
        std::string subBuffer;
        std::string bufferStyle;
    };
    std::vector<SubModelData> subModels;

    // Face data
    struct FaceData {
        std::string name;
        std::string type;
        std::map<std::string, std::string> attributes;
    };
    std::vector<FaceData> faces;

    // State data
    struct StateData {
        std::string name;
        std::string type;
        std::map<std::string, std::string> attributes;
    };
    std::vector<StateData> states;
};

// Simple SubModel data structure for standalone import
struct SubModelImportData {
    std::string name;
    bool vertical;
    bool isRanges;
    std::vector<std::string> strands;  // node ranges like "1-10,15,20-25"
    std::string subBuffer;              // subbuffer definition like "10x10x50x50"
    std::string bufferStyle;           // "Default", "Keep XY", "Stacked"
};

// Parse a single submodel XML node into the data structure
[[nodiscard]] std::optional<SubModelImportData> ParseSubModelNode(pugi::xml_node node);

// Load custom model import data from XML file
[[nodiscard]] std::optional<CustomModelImportData> LoadCustomModelFromFile(const std::string& filename);

// Load custom model import data from XML node (for internal use)
[[nodiscard]] std::optional<CustomModelImportData> LoadCustomModelFromXml(pugi::xml_node node);

// Load submodels from a model's XML node
[[nodiscard]] std::vector<SubModelImportData> LoadSubModelsFromXml(pugi::xml_node modelNode);

// Convert model XML attributes to JSON string
std::string GetModelAttributesAsJSON(pugi::xml_node modelNode);

}
