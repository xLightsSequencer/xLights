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

// What a model type's layout attributes mean, for describeModelType. The
// labels, ranges and choices follow the desktop property editors; the table
// lives here because core can't read them. A test keeps every key in step with
// what the model actually serializes.

#include <string>
#include <utility>
#include <vector>

namespace SeqAuto {

struct ModelAttrMeta {
    std::string key;
    std::string label;
    // "int", "float", "bool", "string", "enum", "color" or "file".
    std::string type;
    std::string description;
    std::string units;
    // "common", "location", "start" or "type".
    std::string section = "type";
    bool hasRange = false;
    double min = 0;
    double max = 0;
    // (stored value, label)
    std::vector<std::pair<std::string, std::string>> choices;
    // Not written by a default model: only present once set, so a default
    // model's record has no such attribute.
    bool optional = false;
};

struct ModelTypeMeta {
    std::string type;
    // "boxed", "twoPoint", "threePoint" or "polyPoint": the location kind
    // getLayout reports (see its description).
    std::string locationType;
    // What the location means for this type: where the origin or centre sits
    // relative to the lights.
    std::string locationNote;
    std::vector<std::string> notes;
    std::vector<ModelAttrMeta> attributes;
};

// Attributes every model type has (string type, pixel style, start channel...).
const std::vector<ModelAttrMeta>& CommonModelAttributes();
// What setGroup's attributes mean.
const std::vector<ModelAttrMeta>& GroupAttributes();
// nullptr for a type the table doesn't cover.
const ModelTypeMeta* FindModelTypeMeta(const std::string& type);
// What a buffer style means; "" for a style the table doesn't know.
std::string BufferStyleDescription(const std::string& style);

} // namespace SeqAuto
