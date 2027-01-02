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
#include <list>

// Round a time value to the nearest multiple of the frame period.
// period is the frame rate (e.g. 20.0 for 50ms frames).
inline int RoundToMultipleOfPeriod(int number, double period) {
    double msd = 1000.0 / period;
    if (!(msd >= 1.0 && msd < 1.0e9)) {
        return number;
    }
    int ms = static_cast<int>(msd);
    int periods = (number + ms / 2) / ms;
    return periods * ms;
}

class NodeRange
{
public:

    unsigned int start;
    unsigned int end;

    NodeRange(unsigned int s, unsigned int e) : start(s), end(e) {}
    
    bool operator<(const NodeRange &r) const {
        return start < r.start;
    }
};

inline void SortAndMergeNodeRanges(std::list<NodeRange> &ranges) {
    ranges.sort();
    auto it = ranges.begin();
    auto it2 = ranges.begin();
    if (it2 != ranges.end()) {
        ++it2;
    }
    while (it2 != ranges.end()) {
        if (it2->start <= it->end + 1ULL) {
            it->end = std::max(it->end, it2->end);
            it2 = ranges.erase(it2);
        } else {
            ++it;
            ++it2;
        }
    }
}

// Whether any range of `a` overlaps one of `b`. Both must be sorted, as
// SortAndMergeNodeRanges leaves them.
[[nodiscard]] inline bool NodeRangesOverlap(const std::list<NodeRange>& a, const std::list<NodeRange>& b) {
    auto itA = a.begin();
    auto itB = b.begin();
    while (itA != a.end() && itB != b.end()) {
        if (itA->end < itB->start) {
            ++itA;
        } else if (itB->end < itA->start) {
            ++itB;
        } else {
            return true;
        }
    }
    return false;
}
