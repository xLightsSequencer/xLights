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

#include <map>
#include <set>
#include <string>

namespace pugi {
class xml_node;
}

// Bookkeeping for saving layout edits by patching the records of a
// xlights_rgbeffects.xml loaded from disk, rather than rewriting the file.
namespace LayoutRecordPatch {

// Records the in-memory record `name` as deleted. `renamed` maps current names to
// the name the record still has on disk; a renamed record is recorded under its
// on-disk name and its pending rename is dropped. Pending edits to it are dropped
// from `dirty`.
void MarkDeleted(const std::string& name, std::set<std::string>& deleted,
                 std::map<std::string, std::string>& renamed, std::set<std::string>& dirty);

// Removes the direct `element` children of `parent` whose name attribute is in
// `names`. Returns the number removed.
int RemoveNamed(pugi::xml_node parent, const char* element, const std::set<std::string>& names);

// A preview's background as the layout file holds it.
struct PreviewBackground {
    std::string image; // as it should be written (relative to the show where it can be)
    int brightness = 100;
    int alpha = 100;
    bool scale = false;
};

// Writes `bg` where every reader looks for it: for "Default" the
// <settings><backgroundImage value="..."/> (backgroundBrightness,
// backgroundAlpha, scaleImage) children of `root`, for a layout group the
// attributes of its <layoutGroup> (created when missing). An empty image
// removes it.
void WriteBackground(pugi::xml_node root, const std::string& preview, const PreviewBackground& bg);

// iPad builds up to 2026.21 wrote the Default background as attributes on
// <settings>, which nothing reads, leaving the older children in force. Moves
// such attributes into the children (they are the later edit) and removes
// them. Returns true when it changed anything.
bool RepairSettingsBackground(pugi::xml_node settings);

} // namespace LayoutRecordPatch
