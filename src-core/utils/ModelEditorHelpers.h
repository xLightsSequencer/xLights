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
            if (start == std::string::npos) {
                name += "-1";
            } else {
                const size_t length = std::min(name.find_first_not_of("0123456789", start), name.size()) - start;
                int index = (int)std::strtol(name.substr(start, length).c_str(), nullptr, 10);
                name.replace(start, length, std::to_string(++index));
            }
        }
        return name;
    }

    // The new number of each node when the unused numbers between the used ones are closed up.
    inline std::map<long, long> CloseGaps(const std::set<long>& used) {
        std::map<long, long> numbers;
        const long max = used.empty() ? 0 : *used.rbegin();
        long adjust = 0;
        for (long current = 1; current <= max; current++) {
            if (used.contains(current)) {
                numbers[current] = current + adjust;
            } else {
                adjust--;
            }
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
        std::map<std::pair<int, int>, int> selected;
        int startx = INT_MAX;
        int starty = INT_MAX;
        int endx = 0;
        int endy = 0;
        for (const auto& cell : cells) {
            if (cell.selected) {
                selected[{ cell.row, cell.col }] = cell.node;
                startx = std::min(startx, cell.col);
                starty = std::min(starty, cell.row);
                endx = std::max(endx, cell.col);
                endy = std::max(endy, cell.row);
            }
        }

        std::vector<std::string> rows;
        for (int y = starty; y <= endy; ++y) {
            std::string row;
            for (int x = startx; x <= endx; ++x) {
                const auto it = selected.find({ y, x });
                if (it != selected.end()) {
                    row += std::to_string(it->second);
                }
                row += ",";
            }
            row.erase(row.length() - 1, 1);
            rows.insert(rows.begin(), row);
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
