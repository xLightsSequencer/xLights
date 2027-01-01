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

// Importing another xLights sequence (.xsq, or a .xsqz / .zip package) onto
// the open one without the mapping dialog: open the source, list what it has,
// build the target tree, auto-map, apply. Shared by the iPad import sheet and
// the automation importSequence command.

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "AutoMapper.h"
#include "BasicImportMappingNode.h"
#include "MovingHeadImport.h"

class Effect;
class EffectLayer;
class Element;
class SequenceElements;
class SequenceFile;
class SequencePackage;
class TimingElement;
class xLightsShowContext;

struct XsqImportTimingTrack {
    std::string name;
    TimingElement* element = nullptr;
    int effects = 0;
    bool alreadyExists = false; // the open sequence has a timing track of that name with effects
};

struct XsqImportSource {
    // The package owns a .xsqz's extracted temp dir; keep it for the apply.
    std::unique_ptr<SequencePackage> pkg;
    std::unique_ptr<SequenceFile> file;
    std::unique_ptr<SequenceElements> elements;

    // Every source row with effects: "Model", "Model/SubModel",
    // "Model/Strand N", "Model/Strand N/Node M".
    std::vector<AvailableSource> available;
    std::map<std::string, Element*> elementMap;    // model, submodel and strand rows by flat name
    std::map<std::string, EffectLayer*> layerMap;  // node layers by flat name
    std::vector<XsqImportTimingTrack> timing;      // timing tracks with effects

    XsqImportSource();
    ~XsqImportSource();
    XsqImportSource(XsqImportSource&&) noexcept;
    XsqImportSource& operator=(XsqImportSource&&) noexcept;

    // Opens `path` for import into `rc`'s open sequence. Empty on success,
    // otherwise why it failed.
    std::string Load(const std::string& path, xLightsShowContext& rc);

    // `available` by display name, then case- and space-insensitively.
    const AvailableSource* Find(const std::string& name) const;
};

// The targets an import can fill: each model row of the open sequence with
// its submodels, strands and their nodes, in ModelElement::GetSubModel order.
std::vector<std::unique_ptr<BasicImportMappingNode>> BuildXsqImportTargets(xLightsShowContext& rc);

// The mapping dialog's Auto Map: exact pass, loose pass, submodel fallback,
// then the show folder's map hints. Leaves out what movingHeads takes care of.
void RunXsqImportAutoMap(std::vector<std::unique_ptr<BasicImportMappingNode>>& targets, const std::vector<AvailableSource>& available,
                         xLightsShowContext& rc, const MovingHeadImport::Conversion* movingHeads = nullptr);

struct XsqImportOptions {
    bool eraseExisting = false;
    bool lock = false;
    bool convertRender = false;
    bool importFaces = false;
    // Off: never change the layout (faces onto layout models), so everything
    // the import changes is in the sequence and its undo.
    bool allowLayoutChanges = true;
    std::vector<TimingElement*> timingTracks; // source timing tracks to copy
    // Placed before the mapped rows, which then leave out what it covers.
    const MovingHeadImport::Conversion* movingHeads = nullptr;
};

// Copies the mapped effects (and the chosen timing tracks) onto the open
// sequence. Mutates the sequence directly; callers record undo around it.
// Does not register imported media (SequenceFile::LoadEffectFiles).
// Returns what became of options.movingHeads.
MovingHeadImport::Applied ApplyXsqImport(XsqImportSource& source, const std::vector<std::unique_ptr<BasicImportMappingNode>>& targets,
                                         const XsqImportOptions& options, xLightsShowContext& rc);
// The same, from the pieces of a loaded source.
MovingHeadImport::Applied ApplyXsqImport(SequencePackage& pkg, SequenceElements& sourceElements, const std::map<std::string, Element*>& elementMap,
                                         const std::map<std::string, EffectLayer*>& layerMap, const std::vector<std::unique_ptr<BasicImportMappingNode>>& targets,
                                         const XsqImportOptions& options, xLightsShowContext& rc);
