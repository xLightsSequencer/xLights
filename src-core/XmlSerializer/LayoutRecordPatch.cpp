/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "LayoutRecordPatch.h"

#include <pugixml.hpp>

#include <string_view>

namespace LayoutRecordPatch {

void MarkDeleted(const std::string& name, std::set<std::string>& deleted,
                 std::map<std::string, std::string>& renamed, std::set<std::string>& dirty) {
    if (name.empty()) {
        return;
    }
    dirty.erase(name);
    // `name` itself is not un-deleted here: it may also be an on-disk record
    // deleted earlier whose name a rename then reused.
    if (auto it = renamed.find(name); it != renamed.end()) {
        deleted.insert(it->second);
        renamed.erase(it);
    } else {
        deleted.insert(name);
    }
}

int RemoveNamed(pugi::xml_node parent, const char* element, const std::set<std::string>& names) {
    if (!parent || names.empty()) {
        return 0;
    }
    int removed = 0;
    for (pugi::xml_node n = parent.first_child(); n;) {
        pugi::xml_node next = n.next_sibling();
        if (std::string_view(n.name()) == element && names.contains(n.attribute("name").as_string())) {
            parent.remove_child(n);
            ++removed;
        }
        n = next;
    }
    return removed;
}

namespace {

const char* const kBackgroundKeys[] = { "backgroundImage", "backgroundBrightness", "backgroundAlpha", "scaleImage" };

void SetSetting(pugi::xml_node settings, const char* key, const std::string& value) {
    pugi::xml_node s = settings.child(key);
    if (!s) s = settings.append_child(key);
    pugi::xml_attribute a = s.attribute("value");
    if (!a) a = s.append_attribute("value");
    a.set_value(value.c_str());
}

void SetAttr(pugi::xml_node n, const char* key, const std::string& value) {
    pugi::xml_attribute a = n.attribute(key);
    if (!a) a = n.append_attribute(key);
    a.set_value(value.c_str());
}

} // namespace

void WriteBackground(pugi::xml_node root, const std::string& preview, const PreviewBackground& bg) {
    if (!root) return;
    const std::string values[] = { bg.image, std::to_string(bg.brightness), std::to_string(bg.alpha), bg.scale ? "1" : "0" };
    if (preview == "Default") {
        pugi::xml_node settings = root.child("settings");
        if (!settings) settings = root.append_child("settings");
        RepairSettingsBackground(settings);
        for (size_t i = 0; i < 4; ++i) {
            if (i == 0 && bg.image.empty()) {
                while (pugi::xml_node s = settings.child(kBackgroundKeys[0])) settings.remove_child(s);
                continue;
            }
            SetSetting(settings, kBackgroundKeys[i], values[i]);
        }
        return;
    }
    pugi::xml_node groups = root.child("layoutGroups");
    if (!groups) groups = root.append_child("layoutGroups");
    pugi::xml_node group;
    for (pugi::xml_node g : groups.children("layoutGroup")) {
        if (preview == g.attribute("name").as_string()) {
            group = g;
            break;
        }
    }
    if (!group) {
        group = groups.append_child("layoutGroup");
        group.append_attribute("name") = preview.c_str();
    }
    for (size_t i = 0; i < 4; ++i) {
        if (i == 0 && bg.image.empty()) {
            group.remove_attribute(kBackgroundKeys[0]);
            continue;
        }
        SetAttr(group, kBackgroundKeys[i], values[i]);
    }
}

bool RepairSettingsBackground(pugi::xml_node settings) {
    if (!settings) return false;
    bool changed = false;
    for (const char* key : kBackgroundKeys) {
        pugi::xml_attribute a = settings.attribute(key);
        if (!a) continue;
        const std::string value = a.value();
        settings.remove_attribute(a);
        if (std::string_view(key) == "backgroundImage" && value.empty()) {
            while (pugi::xml_node s = settings.child(key)) settings.remove_child(s);
        } else {
            SetSetting(settings, key, value);
        }
        changed = true;
    }
    return changed;
}

} // namespace LayoutRecordPatch
