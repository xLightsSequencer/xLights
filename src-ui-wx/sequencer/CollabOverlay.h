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

// What the sequencer draws for a live collaboration session: other people's
// working areas, focused rows, selections and soft locks, rows assigned to
// someone, this user's edits still waiting for the host, and remote edits to
// flash. Built by
// DesktopCollab; read by TimeLine, RowHeading and EffectsGrid while painting.
// Null when no session is running.

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "render/SequenceCommands.h"
#include "utils/Color.h"

struct CollabOverlay {
    struct Band {
        int startMS = 0;
        int endMS = 0;
        xlColor colour;
    };
    struct Lock {
        std::string initials;
        xlColor colour;
    };
    struct Ghost {
        EffectLocator effect; // layer to draw on, effect it stands for
        int startMS = 0;
        int endMS = 0;
        bool deleting = false;
    };

    std::vector<Band> bands;                                         // time ruler
    std::unordered_map<SeqObjectId, std::vector<xlColor>> rowStripes; // row element uid
    std::unordered_map<SeqObjectId, std::vector<xlColor>> outlines;   // effect uid
    std::unordered_map<SeqObjectId, Lock> locks;                      // effect uid
    std::vector<Ghost> ghosts;
    xlColor ghostColour;
    std::unordered_map<SeqObjectId, int64_t> flashUntil; // effect uid -> steady-clock ms (as `now`)
    // Rows only one participant may edit: row element uid -> who.
    struct Owner {
        xlColor colour;
        std::string name;
        bool mine = false;
    };
    std::unordered_map<SeqObjectId, Owner> assigned;
    int64_t now = 0;

    static CollabOverlay*& Current() {
        static CollabOverlay* current = nullptr;
        return current;
    }
};

// Where automation clients with an edit session ("agents") are working; drawn
// like a collaborator's presence, with or without a collaboration session.
struct AgentPresence {
    struct Entry {
        xlColor colour;
        std::vector<std::string> rows; // element names
        int startMS = -1;
        int endMS = -1;
    };
    std::vector<Entry> agents;

    static AgentPresence*& Current() {
        static AgentPresence* current = nullptr;
        return current;
    }
    bool FocusesRow(const std::string& name, std::vector<xlColor>& out) const {
        for (const auto& a : agents) {
            for (const auto& r : a.rows) {
                if (r == name) {
                    out.push_back(a.colour);
                    break;
                }
            }
        }
        return !out.empty();
    }
};
