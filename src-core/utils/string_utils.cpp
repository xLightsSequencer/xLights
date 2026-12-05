/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "string_utils.h"

#include <random>

const std::string xlEMPTY_STRING{ "" };

std::string GenerateGuid()
{
    static constexpr char HEX[] = "0123456789abcdef";

    std::random_device rd;
    std::uniform_int_distribution<int> nibble(0, 15);

    std::string guid = "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx";
    for (char& c : guid) {
        if (c == 'x') {
            c = HEX[nibble(rd)];
        } else if (c == 'y') {
            // Variant field: 8, 9, a or b.
            c = HEX[(nibble(rd) & 0x3) | 0x8];
        }
    }
    return guid;
}

std::vector<std::string> SplitKnownCommaList(const std::string& list,
                                             const std::function<bool(const std::string&)>& isKnown)
{
    std::vector<std::string> result;
    if (list.empty()) {
        return result;
    }
    std::vector<std::string> const pieces = Split(list, ',');
    size_t i = 0;
    while (i < pieces.size()) {
        std::string candidate;
        size_t matchedTo = pieces.size();
        for (size_t j = i; j < pieces.size(); ++j) {
            if (j > i) {
                candidate += ',';
            }
            candidate += pieces[j];
            if (isKnown(candidate)) {
                matchedTo = j;
                break;
            }
        }
        if (matchedTo < pieces.size()) {
            result.push_back(candidate);
            i = matchedTo + 1;
        } else {
            ++i;
        }
    }
    return result;
}
