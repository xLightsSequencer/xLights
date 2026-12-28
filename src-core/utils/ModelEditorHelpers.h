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

#include <algorithm>
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

// Decisions of the model editor windows, kept free of any UI so they can be tested.
namespace ModelEditors {

    // What one edit of a model's submodels did to their names. The renames count as made at the same time, so names
    // can change places.
    struct SubModelNameChanges {
        std::vector<std::pair<std::string, std::string>> renamed; // old name, new name
        std::vector<std::string> removed;

        // "Model/old" -> "Model/new". A removed submodel maps to "" when a renamed one has its name now: whatever named
        // it must not go on with the other one.
        [[nodiscard]] std::map<std::string, std::string> FullNames(const std::string& model) const {
            std::map<std::string, std::string> names;
            for (const auto& [from, to] : renamed) {
                names[model + "/" + from] = model + "/" + to;
            }
            for (const auto& [from, to] : renamed) {
                if (std::find(removed.begin(), removed.end(), to) != removed.end()) {
                    names.emplace(model + "/" + to, "");
                }
            }
            return names;
        }
    };

    using Definitions = std::map<std::string, std::map<std::string, std::string>>;

    // Where a point of a width x height area lands when the area is turned by quarter turns.
    // At 90 and 270 degrees the turned area is height x width.
    inline std::pair<float, float> RotateInArea(float x, float y, float width, float height, int degrees) {
        switch (((degrees % 360) + 360) % 360) {
            case 90:
                return { y, width - x };
            case 180:
                return { width - x, height - y };
            case 270:
                return { height - y, x };
            default:
                return { x, y };
        }
    }

    // Faces and states hold the same data when they differ only in settings without a value:
    // showing a definition adds those.
    inline bool SameDefinitions(Definitions a, Definitions b) {
        auto dropEmpty = [](Definitions& definitions) {
            for (auto& it : definitions) {
                std::erase_if(it.second, [](const auto& setting) { return setting.second.empty(); });
            }
        };
        dropEmpty(a);
        dropEmpty(b);
        return a == b;
    }

    // Which submodel an entry of the window that edits submodels is in the models.
    struct SubModelIdentity {
        std::string openedAs;                       // its name when the window opened, empty for one added since
        std::string addedAs;                        // the name it was imported or copied under; empty when that says nothing
        std::map<std::string, std::string> savedAs; // by model: its name there, once this window has saved to that model

        [[nodiscard]] const std::string& NameIn(const std::string& model) const {
            const auto it = savedAs.find(model);
            return it == savedAs.end() ? openedAs : it->second;
        }
    };

    struct SubModelEntry {
        std::string name;
        SubModelIdentity identity;
    };

    struct SubModelSave {
        // For each entry the submodel of the model whose aliases and layout id it takes over, or "" for none.
        std::vector<std::string> standsFor;
        SubModelNameChanges changes;
    };

    // What it means for the names when the entries replace the submodels `current` of a model: the one the window edits,
    // or another one they are exported to. An entry is the submodel that has its old name there, else the one it was
    // imported or copied in place of, else the one that has its name. `opened` are the names in the window when it opened.
    inline SubModelSave PlanSubModelSave(const std::string& model, const std::vector<SubModelEntry>& entries,
                                         const std::vector<std::string>& current, const std::vector<std::string>& opened) {
        SubModelSave save;
        save.standsFor.resize(entries.size());
        std::unordered_set<std::string> left(current.begin(), current.end());
        auto match = [&](auto nameOf) {
            for (size_t i = 0; i < entries.size(); ++i) {
                const std::string name = nameOf(entries[i]);
                if (save.standsFor[i].empty() && !name.empty() && left.erase(name) > 0) {
                    save.standsFor[i] = name;
                }
            }
        };
        match([&](const SubModelEntry& e) { return e.identity.NameIn(model); });
        // Of two imported under one name, the one renamed since came first. The one that still has the name is matched below.
        match([&](const SubModelEntry& e) {
            const auto& [openedAs, addedAs, savedAs] = e.identity;
            return savedAs.count(model) == 0 && addedAs != e.name ? addedAs : std::string();
        });
        match([](const SubModelEntry& e) { return e.name; });
        for (size_t i = 0; i < entries.size(); ++i) {
            // Without a submodel there can still be a sequence row or a group member with the old name.
            const std::string& from = save.standsFor[i].empty() ? entries[i].identity.NameIn(model) : save.standsFor[i];
            if (!from.empty() && from != entries[i].name) {
                save.changes.renamed.emplace_back(from, entries[i].name);
            }
        }
        // Another model can have a submodel with a new name that nobody deleted. Its effects may be the only ones there.
        auto onlyThere = [&](const std::string& name) {
            return std::find(opened.begin(), opened.end(), name) == opened.end() &&
                   std::any_of(entries.begin(), entries.end(), [&](const SubModelEntry& e) { return e.name == name && e.identity.savedAs.count(model) == 0; });
        };
        for (const auto& name : current) {
            if (left.count(name) > 0 && !onlyThere(name)) {
                save.changes.removed.push_back(name);
            }
        }
        return save;
    }
}
