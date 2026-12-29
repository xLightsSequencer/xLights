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
#include <climits>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

// Decisions of the model editor windows, kept free of any UI so they can be tested.
namespace ModelEditors {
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

    // The name itself when it is free. Otherwise its first number counts up until it is ("Arm 1" -> "Arm 2"),
    // and a name without a number gets "-1".
    inline std::string UniqueName(std::string name, const std::unordered_set<std::string>& taken) {
        while (taken.contains(name)) {
            const size_t start = name.find_first_of("0123456789");
            const size_t length = start == std::string::npos ? 0 : std::min(name.find_first_not_of("0123456789", start), name.size()) - start;
            if (length == 0 || length > 9) {
                name += "-1";
            } else {
                const long number = std::strtol(name.substr(start, length).c_str(), nullptr, 10);
                name.replace(start, length, std::to_string(number + 1));
            }
        }
        return name;
    }

    // A submodel in the window that edits them.
    struct SubModelEntry {
        std::string name;
        std::string oldName;   // its name in the model the window was opened for, empty when that doesn't have it
        std::string firstName; // when the window opened or it was added. A save before OK (Aliases) changes only oldName
    };

    // For each entry the submodel in `names` whose aliases and layout id it takes over, or "" for none, when the
    // entries replace those submodels. `sameModel`: they are of the model the window was opened for, where the old name
    // says which one it is, or for one imported, copied or added since, the first name. In another model it is the one
    // with the same name, and only then the one with the first name.
    inline std::vector<std::string> MatchSubModels(const std::vector<SubModelEntry>& entries, const std::vector<std::string>& names, bool sameModel) {
        std::vector<std::string> matches(entries.size());
        std::unordered_set<std::string> left(names.begin(), names.end());
        auto match = [&](auto nameOf) {
            for (size_t i = 0; i < entries.size(); ++i) {
                const std::string name = nameOf(entries[i]);
                if (matches[i].empty() && !name.empty() && left.erase(name) > 0) {
                    matches[i] = name;
                }
            }
        };
        if (sameModel) {
            match([](const SubModelEntry& e) { return e.oldName; });
            // Of two with one first name, the one renamed since came first. The one that still has the name is matched below.
            match([](const SubModelEntry& e) { return e.oldName.empty() && e.firstName != e.name ? e.firstName : std::string(); });
        }
        match([](const SubModelEntry& e) { return e.name; });
        if (!sameModel) {
            match([](const SubModelEntry& e) { return e.firstName; });
        }
        return matches;
    }

    // The submodel whose sequence row and places in groups the entry takes over under its own name, or "" when it has them
    // already. In another model that is always the one with the first name: also when `match` is one with the new name,
    // whose row may be empty, or when there is only a row or a group member left.
    inline std::string RenamedFrom(const SubModelEntry& entry, const std::string& match, bool sameModel) {
        const std::string& from = sameModel ? match : entry.firstName;
        return from == entry.name ? std::string() : from;
    }

    // The new number of each node when the unused numbers between the used ones are closed up.
    inline std::map<long, long> CloseGaps(const std::set<long>& used) {
        std::map<long, long> numbers;
        long next = 1;
        for (long node : used) {
            numbers[node] = next++;
        }
        return numbers;
    }

    // A cell of the Select Nodes grid that has a node.
    struct NodeCell {
        int row = 0;
        int col = 0;
        int node = 0;
        bool selected = false;
    };

    // The selected nodes as the lines of a submodel: from the bottom row up, over the area that has selected
    // nodes, with an empty entry for each cell that is not selected.
    inline std::vector<std::string> SelectedRows(const std::vector<NodeCell>& cells) {
        int startx = INT_MAX;
        int starty = INT_MAX;
        int endx = -1;
        int endy = -1;
        for (const auto& cell : cells) {
            if (cell.selected) {
                startx = std::min(startx, cell.col);
                starty = std::min(starty, cell.row);
                endx = std::max(endx, cell.col);
                endy = std::max(endy, cell.row);
            }
        }
        if (endx == -1) {
            return {};
        }

        std::vector<std::vector<std::string>> entries(endy - starty + 1, std::vector<std::string>(endx - startx + 1));
        for (const auto& cell : cells) {
            if (cell.selected) {
                entries[endy - cell.row][cell.col - startx] = std::to_string(cell.node);
            }
        }

        std::vector<std::string> rows;
        for (const auto& row : entries) {
            std::string line = row.front();
            for (size_t i = 1; i < row.size(); ++i) {
                line += "," + row[i];
            }
            rows.push_back(line);
        }
        return rows;
    }

    // The nodes as text, with a dash for each run up or down: 1,2,3,7 becomes 1-3,7.
    inline std::string EncodeNodes(std::vector<int> nodes, bool sort) {
        if (sort) {
            std::sort(nodes.begin(), nodes.end());
        }
        nodes.erase(std::unique(nodes.begin(), nodes.end()), nodes.end());

        std::string text;
        int firstValue = -1;
        int prevValue = -1;
        for (const auto& item : nodes) {
            if (&item == &nodes.front()) {
                firstValue = prevValue = item;
                continue;
            }

            if (item != prevValue + 1 && item != prevValue - 1) {
                if (firstValue != prevValue) {
                    text += std::to_string(firstValue) + "-" + std::to_string(prevValue) + ",";
                } else {
                    text += std::to_string(prevValue) + ",";
                }
                firstValue = item;
            }

            if (&item == &nodes.back()) {
                if (item == prevValue + 1 || item == prevValue - 1) {
                    text += std::to_string(firstValue) + "-" + std::to_string(item);
                } else {
                    text += std::to_string(item);
                }
            }
            prevValue = item;
        }
        if (text.empty() && !nodes.empty()) {
            text = std::to_string(nodes.front());
        }
        return text;
    }
}
