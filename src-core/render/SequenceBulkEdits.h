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

// Whole-sequence edit tools shared by the desktop and iPad menus. Each
// records its changes as commands, as one undo step named by `label`.

#include <map>
#include <string>
#include <utility>
#include <vector>

class SequenceElements;
class Effect;
class EffectLayer;
class ModelElement;

// The layers the Shift Effects tools walk: each element's layers and, for
// models, their strands' node layers and their submodels' and strands'
// layers. Timing tracks are included only with includeTiming.
std::vector<EffectLayer*> ShiftableLayers(const SequenceElements& seq, bool includeTiming);

// Moves the effects on `layers` by `ms`. Effects pushed entirely before 0
// are deleted; effects crossing 0 are truncated. Locked effects are left
// alone. With
// selectedOnly, only selected effects move, and one whose new range would
// overlap another effect on its layer stays where it is. Returns true if it
// recorded an undo step: false when nothing changed (or when it joined a
// batch the caller has open).
bool ShiftEffects(SequenceElements& seq, const std::vector<EffectLayer*>& layers, int ms, bool selectedOnly, const std::string& label);
// The same over all the ShiftableLayers.
bool ShiftEffects(SequenceElements& seq, int ms, bool includeTiming, bool selectedOnly, const std::string& label);

// Promotes node effects to their strand, then strand effects to the model,
// where every node (strand) carries an identical On or Color Wash effect over
// the same time. Returns the number of effects promoted.
int PromoteNodeEffects(SequenceElements& seq, ModelElement* element, const std::string& label = "Promote Node Effects");

// Where a preset goes: a grid row and the time of the preset's earliest
// effect. `effect`, if any, is on that row and is replaced by the preset.
struct PresetTarget {
    int row = 0;
    int startMS = 0;
    Effect* effect = nullptr;
};

struct PresetApplyResult {
    int added = 0; // effects added
    // Per model, the time range that was changed, so has to be rendered now
    // and after an undo or redo. Empty if nothing changed.
    std::map<std::string, std::pair<int, int>> changed;
};

// Replaces each target's effect with the effects of a preset (`data`, in
// CopyFormat1, saved by xLights `version`). They are added unlocked, with the
// settings of an older version brought up to date. Without usingLayers they
// keep their rows relative to the target's row; with it they all go on the
// target row's element, each on the layer it was saved from (layers are added
// as needed). `rowLayers` holds the layer of every grid row as it is before
// the edit. A target whose effect is locked, or may not be deleted, is left as
// it is and gets no preset, and the other targets' effects that would overlap
// it are left out. An effect listed more than once counts once.
PresetApplyResult ApplyPreset(SequenceElements& seq, const std::string& data, const std::string& version, const std::vector<EffectLayer*>& rowLayers,
                              const std::vector<PresetTarget>& targets, bool usingLayers, const std::string& label = "Apply Preset");
