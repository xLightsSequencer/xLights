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
#include <cassert>
#include <cmath>
#include <cstdint>
#include <functional>
#include <set>
#include <unordered_set>
#include <vector>

#include "ModelGroup.h"
#include "ModelManager.h"
#include "SingleLineModel.h"
#include "SubModel.h"
#include "ModelScreenLocation.h"
#include "UtilFunctions.h"
#include "../XmlSerializer/XmlNodeKeys.h"
#include "../utils/ThreadUtils.h"

#include <log.h>

static const std::string HORIZ("Horizontal Stack");
static const std::string VERT("Vertical Stack");
static const std::string HORIZ_SCALED("Horizontal Stack - Scaled");
static const std::string VERT_SCALED("Vertical Stack - Scaled");
static const std::string HORIZ_PER_MODEL("Horizontal Per Model");
static const std::string VERT_PER_MODEL("Vertical Per Model");
static const std::string SINGLELINE_AS_PIXEL("Single Line Model As A Pixel");
static const std::string DEFAULT_AS_PIXEL("Default Model As A Pixel");
static const std::string HORIZ_PER_MODELSTRAND("Horizontal Per Model/Strand");
static const std::string VERT_PER_MODELSTRAND("Vertical Per Model/Strand");
static const std::string OVERLAY_CENTER("Overlay - Centered");
static const std::string OVERLAY_SCALED("Overlay - Scaled");
static const std::string SINGLE_LINE("Single Line");
static const std::string PER_MODEL_DEFAULT("Per Model Default");
static const std::string PER_MODEL_PER_PREVIEW("Per Model Per Preview");
static const std::string PER_MODEL_SINGLE_LINE("Per Model Single Line");
static const std::string PER_MODEL_DEFAULT_DEEP("Per Model Default Deep");
static const std::string PER_MODEL_VERT_STRAND("Per Model Vertical Per Strand");
static const std::string PER_MODEL_HORIZ_STRAND("Per Model Horizontal Per Strand");

std::vector<std::string> ModelGroup::GROUP_BUFFER_STYLES;

Model* ModelGroup::GetModel(std::string modelName) const
{
    EnsureModelsCurrent();
    for (const auto& it : models) {
        if (it->GetFullName() == modelName) {
            return it;
        }
    }

    return nullptr;
}

Model* ModelGroup::GetFirstModel() const
{
    EnsureModelsCurrent();
    for (const auto& it : models) {
        if (it != nullptr) {
            if (it->GetDisplayAs() == DisplayAsType::ModelGroup) {
                Model* fm = static_cast<ModelGroup*>(it)->GetFirstModel();
                if (fm != nullptr) return fm;
            } else if (it->GetDisplayAs() == DisplayAsType::SubModel) {
                Model* p = static_cast<SubModel*>(it)->GetParent();
                if (p != nullptr) return p;
            } else {
                return it;
            }
        }
    }
    return nullptr;
}

// Gets a list of models in the group flattening out any groups and optionally removing any duplicates - submodels will be included if they are in the groups
std::list<Model*> ModelGroup::GetFlatModels(bool removeDuplicates, bool activeOnly) const
{
    std::list<Model*> res;
    std::set<const ModelGroup*> visited;
    visited.insert(this);

    std::function<void(const ModelGroup*)> flatten = [&](const ModelGroup* group) {
        for (const auto& it : group->modelNames) {
            Model* m = modelManager[it];
            if (m == nullptr) {
                continue;
            }
            if (m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                auto mg = dynamic_cast<ModelGroup*>(m);
                if (mg != nullptr && visited.insert(mg).second) {
                    flatten(mg);
                    visited.erase(mg);
                }
            } else if (!removeDuplicates || (std::find(begin(res), end(res), m) == end(res))) {
                if (!activeOnly || m->IsActive()) {
                    res.push_back(m);
                }
            }
        }
    };
    flatten(this);
    return res;
}

bool ModelGroup::ContainsModelGroup(ModelGroup* mg)
{
    EnsureModelsCurrent();
    std::set<Model*> visited;
    visited.insert(this);

    bool found = false;
    for (auto it = models.begin(); !found && it != models.end(); ++it)
    {
        if ((*it) != nullptr && (*it)->GetDisplayAs() == DisplayAsType::ModelGroup)
        {
            if (*it == mg)
            {
                found = true;
            }
            else
            {
                if (std::find(visited.begin(), visited.end(), *it) == visited.end())
                {
                    found |= dynamic_cast<ModelGroup*>(*it)->ContainsModelGroup(mg, visited);
                }
                else
                {
                    // already seen this group so dont follow
                }
            }
        }
    }

    return found;
}

bool ModelGroup::ContainsModelGroup(ModelGroup* mg, std::set<Model*>& visited)
{
    EnsureModelsCurrent();
    visited.insert(this);

    bool found = false;
    for (auto it = models.begin(); !found && it != models.end(); ++it)
    {
        if ((*it) != nullptr && (*it)->GetDisplayAs() == DisplayAsType::ModelGroup)
        {
            if (*it == mg)
            {
                found = true;
            }
            else
            {
                if (visited.find(*it) == visited.end())
                {
                    found |= dynamic_cast<ModelGroup*>(*it)->ContainsModelGroup(mg, visited);
                }
                else
                {
                    // already seen this group so dont follow
                }
            }
        }
    }

    return found;
}

bool ModelGroup::DirectlyContainsModel(Model* m) const
{
    EnsureModelsCurrent();
    for (const auto& it : models) {
        if (m == it) {
            return true;
        }
    }

    return false;
}

bool ModelGroup::DirectlyContainsModel(std::string const& m) const
{
    return std::find(modelNames.begin(), modelNames.end(), m) != modelNames.end();
}

static bool IsModelOrSubmodelName(const std::string& fullName, const std::string& name)
{
    return fullName == name || (fullName.size() > name.size() && fullName[name.size()] == '/' && StartsWith(fullName, name));
}

bool ModelGroup::ContainsModelOrSubmodel(const Model* m) const
{
    EnsureModelsCurrent();
    assert(m->GetDisplayAs() != DisplayAsType::ModelGroup);

    std::list<const Model*> visited;
    visited.push_back(this);

    bool found = false;
    for (auto it = models.begin(); !found && it != models.end(); ++it) {
        if ((*it)->GetDisplayAs() == DisplayAsType::ModelGroup) {
            if (std::find(visited.begin(), visited.end(), *it) == visited.end()) {
                found |= dynamic_cast<ModelGroup*>(*it)->ContainsModelOrSubmodel(m, visited);
            } else {
                // already seen this group so dont follow
            }
        } else {
            if (IsModelOrSubmodelName((*it)->GetFullName(), m->GetName())) {
                found = true;
            }
        }
    }

    return found;
}

bool ModelGroup::ContainsModel(const Model* m) const
{
    EnsureModelsCurrent();
    assert(m->GetDisplayAs() != DisplayAsType::ModelGroup);

    std::list<const Model*> visited;
    visited.push_back(this);

    bool found = false;
    for (auto it = models.begin(); !found && it != models.end(); ++it)
    {
        if ((*it)->GetDisplayAs() == DisplayAsType::ModelGroup)
        {
            if (std::find(visited.begin(), visited.end(), *it) == visited.end())
            {
                found |= dynamic_cast<ModelGroup*>(*it)->ContainsModel(m, visited);
            }
            else
            {
                // already seen this group so dont follow
            }
        }
        else
        {
            if (m == *it)
            {
                found = true;
            }
        }
    }

    return found;
}

bool ModelGroup::ContainsModel(const Model* m, std::list<const Model*>& visited) const
{
    EnsureModelsCurrent();
    visited.push_back(this);

    bool found = false;
    for (const auto& it : models)
    {
        if (it->GetDisplayAs() == DisplayAsType::ModelGroup)
        {
            if (std::find(visited.begin(), visited.end(), it) == visited.end())
            {
                found |= dynamic_cast<ModelGroup*>(it)->ContainsModel(m, visited);
                if (found) break;
            }
            else
            {
                // already seen this group so dont follow
            }
        }
        else
        {
            if (m == it)
            {
                found = true;
                break;
            }
        }
    }

    return found;
}

bool ModelGroup::ContainsAnyModel(const std::unordered_set<const Model*>& wanted) const
{
    std::unordered_set<const Model*> visited{ this };
    std::vector<const ModelGroup*> toSearch{ this };
    while (!toSearch.empty()) {
        const ModelGroup* group = toSearch.back();
        toSearch.pop_back();
        group->EnsureModelsCurrent();
        for (const Model* it : group->models) {
            if (it->GetDisplayAs() != DisplayAsType::ModelGroup) {
                if (wanted.count(it) != 0) {
                    return true;
                }
            } else if (visited.insert(it).second) {
                toSearch.push_back(dynamic_cast<const ModelGroup*>(it));
            }
        }
    }
    return false;
}

bool ModelGroup::ContainsModelOrSubmodel(const Model* m, std::list<const Model*>& visited) const
{
    EnsureModelsCurrent();
    visited.push_back(this);

    bool found = false;
    for (const auto& it : models) {
        if (it->GetDisplayAs() == DisplayAsType::ModelGroup) {
            if (std::find(visited.begin(), visited.end(), it) == visited.end()) {
                found |= dynamic_cast<ModelGroup*>(it)->ContainsModelOrSubmodel(m, visited);
                if (found)
                    break;
            } else {
                // already seen this group so dont follow
            }
        } else {
            if (IsModelOrSubmodelName(it->GetFullName(), m->GetName())) {
                found = true;
                break;
            }
        }
    }

    return found;
}

// Returns true if group only contains model and submodels of that model
bool ModelGroup::OnlyContainsModel(const std::string& name) const
{
    if (modelNames.size() == 0) return false;

    for (const auto& it : modelNames) {
        if (!IsModelOrSubmodelName(it, name)) return false;
    }
    return true;
}

const std::vector<std::string> &ModelGroup::GetBufferStyles() const {
    struct Initializer {
        Initializer() {
            GROUP_BUFFER_STYLES = Model::DEFAULT_BUFFER_STYLES;
            GROUP_BUFFER_STYLES.push_back(HORIZ);
            GROUP_BUFFER_STYLES.push_back(VERT);
            GROUP_BUFFER_STYLES.push_back(HORIZ_SCALED);
            GROUP_BUFFER_STYLES.push_back(VERT_SCALED);
            GROUP_BUFFER_STYLES.push_back(HORIZ_PER_MODEL);
            GROUP_BUFFER_STYLES.push_back(VERT_PER_MODEL);
            GROUP_BUFFER_STYLES.push_back(HORIZ_PER_MODELSTRAND);
            GROUP_BUFFER_STYLES.push_back(VERT_PER_MODELSTRAND);
            GROUP_BUFFER_STYLES.push_back(OVERLAY_CENTER);
            GROUP_BUFFER_STYLES.push_back(OVERLAY_SCALED);
            GROUP_BUFFER_STYLES.push_back(SINGLELINE_AS_PIXEL);
            GROUP_BUFFER_STYLES.push_back(DEFAULT_AS_PIXEL);

            GROUP_BUFFER_STYLES.push_back(PER_MODEL_DEFAULT);
            GROUP_BUFFER_STYLES.push_back(PER_MODEL_PER_PREVIEW);
            GROUP_BUFFER_STYLES.push_back(PER_MODEL_SINGLE_LINE);

            GROUP_BUFFER_STYLES.push_back(PER_MODEL_DEFAULT_DEEP);

            GROUP_BUFFER_STYLES.push_back( PER_MODEL_VERT_STRAND);
            GROUP_BUFFER_STYLES.push_back( PER_MODEL_HORIZ_STRAND);
        }
    };
    static Initializer ListInitializationGuard;
    return GROUP_BUFFER_STYLES;
}

bool ModelGroup::AllModelsExist(pugi::xml_node node, const ModelManager& models)
{
    std::string nms = node.attribute("models").as_string();
    std::vector<std::string> mn;
    Split(nms, ',', mn, true);
    for (auto& it : mn) {
        if (!it.empty()) {
            Model* c = models.GetModel(it);
            if (c == nullptr) return false;
        }
    }
    return true;
}

bool ModelGroup::RemoveNonExistentModels(pugi::xml_node node, const std::set<std::string>& allmodels)
{
    bool changed = false;

    std::string models;
    std::string modelsRemoved;

    std::string nms = node.attribute("models").as_string();
    std::vector<std::string> mn;
    Split(nms, ',', mn, true);
    for (auto& mm : mn) {
        if (mm.find_first_of('/') != std::string::npos) {
            std::vector<std::string> smm;
            Split(mm, '/', smm, true);
            mm = "";
            for (auto& it2 : smm) {
                if (!mm.empty()) mm += "/";
                mm += it2;
            }
        }
        if (allmodels.find(mm) == allmodels.end()) {
            if (!modelsRemoved.empty()) modelsRemoved += ", ";
            modelsRemoved += mm;
            changed = true;
        } else {
            if (!models.empty()) models += ",";
            models += mm;
        }
    }

    if (changed && !modelsRemoved.empty()) {
        node.remove_attribute("models");
        node.append_attribute("models") = models;
    }
    return changed;
}

ModelGroup::ModelGroup(const ModelManager &manager) : ModelWithScreenLocation(manager)
{
    // Initialize basic state
    DisplayAs = DisplayAsType::ModelGroup;
    StringType = "RGB Nodes";
    selected = false;
    
    // Set default values
    m_gridSize = 400;
    m_xCentreOffset = 0;
    m_yCentreOffset = 0;
    m_defaultCamera = "2D";
    m_layout = "minimalGrid";
    centrex = 0;
    centrey = 0;
    centreDefined = false;
    layout_group = "Unassigned";
    SetPreviewSize(manager.GetPreviewWidth(), manager.GetPreviewHeight());
}

void ModelGroup::Accept(BaseObjectVisitor& visitor) const {
    visitor.Visit(*this);
}

namespace {
    // The cache locks this thread currently holds shared, outermost first. The
    // read paths nest on the same object: GetBufferSize resolves "Per Preview"
    // through the virtual InitRenderBufferNodes, and the stacked styles size
    // themselves from inside InitRenderBufferNodes. std::shared_mutex is not
    // re-entrant, and libc++ and SRWLOCK stop admitting readers once a writer
    // is waiting, so a nested lock_shared on a render thread wedged against a
    // main-thread rebuild and froze the app. A nested reader rides the outer
    // hold instead.
    thread_local std::vector<const std::shared_mutex*> tlsCacheReadsHeld;

    bool ThreadHoldsCacheRead(const std::shared_mutex& m) {
        return std::find(tlsCacheReadsHeld.begin(), tlsCacheReadsHeld.end(), &m) != tlsCacheReadsHeld.end();
    }

    // Readers of a ModelGroup's cache take it shared; the two mutators take it
    // exclusively. Both become transparent for the thread that already holds the
    // write lock, so a rebuild can walk its own members (one of which may be a
    // nested group that recurses back through the read paths) without deadlocking.
    struct CacheReadLock {
        std::shared_lock<std::shared_mutex> lk;
        const std::shared_mutex* held = nullptr;
        CacheReadLock(std::shared_mutex& m, bool skip) {
            if (skip || ThreadHoldsCacheRead(m)) {
                return;
            }
            lk = std::shared_lock<std::shared_mutex>(m);
            held = &m;
            tlsCacheReadsHeld.push_back(held);
        }
        ~CacheReadLock() {
            if (held != nullptr) {
                auto it = std::find(tlsCacheReadsHeld.rbegin(), tlsCacheReadsHeld.rend(), held);
                if (it != tlsCacheReadsHeld.rend()) {
                    tlsCacheReadsHeld.erase(std::next(it).base());
                }
            }
        }
    };
    struct CacheWriteLock {
        std::unique_lock<std::shared_mutex> lk;
        std::atomic<std::thread::id>* owner = nullptr;
        CacheWriteLock(std::shared_mutex& m, std::atomic<std::thread::id>& o, bool skip) {
            if (!skip) {
                lk = std::unique_lock<std::shared_mutex>(m);
                owner = &o;
                owner->store(std::this_thread::get_id(), std::memory_order_relaxed);
            }
        }
        ~CacheWriteLock() {
            if (owner != nullptr) {
                owner->store(std::thread::id{}, std::memory_order_relaxed);
            }
        }
    };
}

static void LoadRenderBufferNodes(Model *m, const std::string &type, const std::string &camera, std::vector<NodeBaseClassPtr> &newNodes, int &bufferWi, int &bufferHi, int stagger, std::set<const ModelGroup*>& visiting) {

    if (m == nullptr) return;

    // This skips over initialising inactive models so they also wont appear in groups.
    // There is a downside of doing this ... by never adding them to the group the size of the group changes which could change the appearance of some effects.
    // I am adding this now but I could well see us undoing this change if the solution is worse than the problem
    if (!m->IsActive())
        return; 

    if (m->GetDisplayAs() == DisplayAsType::ModelGroup)
    {
        ModelGroup *g = dynamic_cast<ModelGroup*>(m);
        if (g != nullptr) {
            if (visiting.insert(g).second) {
                for (const auto& it : g->ActiveModels()) {
                    LoadRenderBufferNodes(it, type, camera, newNodes, bufferWi, bufferHi, stagger, visiting);
                }
                visiting.erase(g);
            }
        }
        else {
            m->InitGroupMemberNodes(type, camera, "None", newNodes, bufferWi, bufferHi, stagger);
        }
    }
    else
    {
        m->InitGroupMemberNodes(type, camera, "None", newNodes, bufferWi, bufferHi, stagger);
    }
}

void LoadRenderBufferNodes(Model *m, const std::string &type, const std::string &camera, std::vector<NodeBaseClassPtr> &newNodes, int &bufferWi, int &bufferHi, int stagger) {
    std::set<const ModelGroup*> visiting;
    LoadRenderBufferNodes(m, type, camera, newNodes, bufferWi, bufferHi, stagger, visiting);
}

int ModelGroup::GetGridSize() const
{
    return m_gridSize;
}

float ModelGroup::GetXCentreOffset() const
{
    return m_xCentreOffset;
}

float ModelGroup::GetYCentreOffset() const
{
    return m_yCentreOffset;
}

void ModelGroup::SetXCentreOffset( float cx )
{
    m_xCentreOffset = cx;
}

void ModelGroup::SetYCentreOffset( float cy )
{
    m_yCentreOffset = cy;
}

std::string ModelGroup::GetDefaultCamera() const
{
    return m_defaultCamera;
}

void ModelGroup::SetGridSize(int size)
{
    m_gridSize = size;
}

void ModelGroup::SetDefaultCamera(const std::string& camera)
{
    m_defaultCamera = camera;
}

void ModelGroup::SetLayout(const std::string& layout)
{
    m_layout = layout;
    
    // Update defaultBufferStyle based on layout
    defaultBufferStyle = layout;
    if (layout == "grid" || layout == "minimalGrid") {
        defaultBufferStyle = "Default";
    } else if (layout == "perModelDefault") {
        defaultBufferStyle = PER_MODEL_DEFAULT;
    } else if (layout == "vertical") {
        defaultBufferStyle = VERT_PER_MODEL;
    } else if (layout == "horizontal") {
        defaultBufferStyle = HORIZ_PER_MODEL;
    } else if (layout.compare(0, 9, "Per Model") == 0) {
        defaultBufferStyle = "Default";
    }
}

void ModelGroup::SetCentreX( float cx )
{
    centrex = cx;
}

void ModelGroup::SetCentreY( float cy )
{
    centrey = cy;
}

void ModelGroup::SetCentreDefined( bool defined )
{
    centreDefined = defined;
}

void ModelGroup::SetCentreMinx( int minx )
{
    this->minx = minx;
}

void ModelGroup::SetCentreMiny( int miny )
{
    this->miny = miny;
}

void ModelGroup::SetCentreMaxx( int maxx )
{
    this->maxx = maxx;
}

void ModelGroup::SetCentreMaxy( int maxy )
{
    this->maxy = maxy;
}

void ModelGroup::SetName(const std::string& newName)
{
    name = newName;
}

void ModelGroup::SetPreviewSize(int w, int h)
{
    screenLocation.previewW = w;
    screenLocation.previewH = h;
}

void ModelGroup::SetLayoutGroup(const std::string& group)
{
    layout_group = group;
}

void ModelGroup::SetBaseModels(const std::vector<std::string>& baseModels)
{
    m_baseModels = baseModels;
}

bool ModelGroup::MemberWouldCreateLoop(const std::string& name)
{
    Model* m = modelManager.GetModel(name);
    if (m == nullptr || m->GetDisplayAs() != DisplayAsType::ModelGroup) {
        return false;
    }
    return m == this || static_cast<ModelGroup*>(m)->ContainsModelGroup(this);
}

std::vector<Model*> ModelGroup::GetAddableModels(const AddableModels& which)
{
    const std::unordered_set<std::string> members(modelNames.begin(), modelNames.end());
    std::vector<Model*> addable;
    for (const auto& [name, m] : modelManager) {
        if (!which.inactive && !m->IsActive()) continue;
        if (!which.layoutGroup.empty() && m->GetLayoutGroup() != which.layoutGroup) continue;

        // dont allow any group that contains this group to be added as that would create a loop
        const bool isGroup = m->GetDisplayAs() == DisplayAsType::ModelGroup;
        if (m != this && members.count(name) == 0 && (!isGroup || (which.groups && !static_cast<ModelGroup*>(m)->ContainsModelGroup(this)))) {
            addable.push_back(m);
        }
        if (which.subModels) {
            for (Model* sm : m->GetSubModels()) {
                if (members.count(sm->GetFullName()) == 0) {
                    addable.push_back(sm);
                }
            }
        }
    }
    return addable;
}

void ModelGroup::SetModels(const std::vector<std::string>& models)
{
    // Groups that contain each other make every walk over the members recurse
    // forever, so a member that would close a loop is never accepted.
    modelNames.clear();
    for (const auto& m : models) {
        if (MemberWouldCreateLoop(m)) {
            spdlog::warn("Model group '{}': not adding '{}' as it already contains '{}'.", GetName(), m, GetName());
            continue;
        }
        modelNames.push_back(m);
    }
    ResetModels();
}

bool ModelGroup::RebuildBuffers() {
    // Rebuild buffer nodes and geometry from current member variables
    CacheWriteLock _cacheWrite(cacheLock, cacheWriter, HoldsCacheWrite());
    ++rebuildCount;

    std::string layout = m_layout;
    defaultBufferStyle = layout;
    if (layout == "grid" || layout == "minimalGrid") {
        defaultBufferStyle = "Default";
    } else if (layout == "perModelDefault") {
        defaultBufferStyle = PER_MODEL_DEFAULT;
        layout = "minimalGrid";
    } else if (layout == "vertical") {
        defaultBufferStyle = VERT_PER_MODEL;
    } else if (layout == "horizontal") {
        defaultBufferStyle = HORIZ_PER_MODEL;
    } else if (layout.compare(0, 9, "Per Model") == 0) {
        layout = "Default";
    }
    
    nodesLoaded.store(false, std::memory_order_release);
    Nodes.clear();
    const std::vector<Model*> previous = std::move(builtModels);
    builtModels.clear(); // set last, so a build that throws is tried again
    builtNodeCount = 0;
    channelRanges.clear();
    models.clear();
    activeModels.clear();
    unsigned long memberChanges = 0;

    // This group's own count moves only when what a group containing it copies
    // may have, and never goes back: that group compares it.
    auto built = [&]() {
        if (models != previous || memberChanges != builtMemberChanges || changeCount != builtChangeCount) {
            ++changeCount;
        }
        builtModels = models;
        builtMemberChanges = memberChanges;
        builtChangeCount = changeCount;
    };

    // Build models and activeModels from modelNames
    int nc = 0;
    bool didnotexist = false;
    for (const auto& modelName : modelNames) {
        Model* c = modelManager.GetModel(modelName);
        if (c != nullptr && c != this) {
            models.push_back(c);
            if (c->IsActive()) {
                activeModels.push_back(c);
            }
            memberChanges += c->GetChangeCount();
            nc += c->GetBuiltNodeCount();
        } else if (c == nullptr && !modelName.empty()) {
            // model does not exist yet ... but it may soon
            didnotexist = true;
        }
    }

    if (didnotexist) {
        built();
        builtPlacement = HashMemberPlacement();
        nodesLoaded.store(true, std::memory_order_release); // there are none to make
        return false;
    }

    if (nc) {
        Nodes.reserve(nc);
    }

    builtPlacement = HashMemberPlacement();
    const Geometry g = BuildNodes(Nodes);
    BufferWi = g.bufferWi;
    BufferHt = g.bufferHt;
    screenLocation.SetRenderSize(g.renderWi, g.renderHt);
    screenLocation.SetPosition(g.midX, g.midY);

    builtNodeCount = (uint32_t)Nodes.size();
    SetChannelRanges();
    built();
    if (nodesWanted.load(std::memory_order_relaxed)) {
        nodesLoaded.store(true, std::memory_order_release);
    } else {
        std::vector<NodeBaseClassPtr>().swap(Nodes);
    }
    return true;
}

bool ModelGroup::TakeReplacedMembers(const ReplacedMembers& replaced)
{
    CacheWriteLock _cacheWrite(cacheLock, cacheWriter, HoldsCacheWrite());
    if (models.size() != builtModels.size() || changeCount != builtChangeCount) {
        return false;
    }
    unsigned long before = 0;
    unsigned long now = 0;
    for (size_t i = 0; i < models.size(); ++i) {
        const Model* was = builtModels[i];
        if (was != models[i]) {
            auto it = replaced.find(was);
            // One that isn't in `replaced` may have been freed.
            if (it == replaced.end() || it->second.now != models[i]) {
                return false;
            }
        }
        before += was->GetChangeCount();
        now += models[i]->GetChangeCount();
    }
    if (before != builtMemberChanges) {
        return false; // out of date already
    }
    for (const auto& n : Nodes) {
        auto it = replaced.find(n->model);
        if (it != replaced.end() && (it->second.now == nullptr || !it->second.sameNodes)) {
            return false;
        }
    }
    for (const auto& n : Nodes) {
        if (auto it = replaced.find(n->model); it != replaced.end()) {
            n->model = it->second.now;
        }
    }
    builtModels = models;
    builtMemberChanges = now;
    return true;
}

void ModelGroup::SetChannelRanges()
{
    channelRanges.clear();
    for (const auto& it : Nodes) {
        const int32_t first = it->ActChan;
        const int32_t last = it->ActChan + it->GetChanCount() - 1;
        if (first < 0 || last < 0) {
            continue;
        }
        if (!channelRanges.empty() && channelRanges.back().second + 1 == (uint32_t)first) {
            channelRanges.back().second = last;
        } else {
            channelRanges.emplace_back(first, last);
        }
    }
    std::sort(channelRanges.begin(), channelRanges.end());
    size_t kept = 0;
    for (size_t i = 1; i < channelRanges.size(); ++i) {
        if (channelRanges[i].first <= channelRanges[kept].second + 1) {
            channelRanges[kept].second = std::max(channelRanges[kept].second, channelRanges[i].second);
        } else {
            channelRanges[++kept] = channelRanges[i];
        }
    }
    if (!channelRanges.empty()) {
        channelRanges.resize(kept + 1);
    }
    channelRanges.shrink_to_fit();
}

bool ModelGroup::ContainsChannel(uint32_t startChannel, uint32_t endChannel) const
{
    for (const auto& [first, last] : channelRanges) {
        if (startChannel <= last && endChannel >= first) {
            return true;
        }
    }
    return false;
}

uint32_t ModelGroup::GetNodeCount() const
{
    EnsureNodes();
    return (uint32_t)Nodes.size();
}

void ModelGroup::EnsureNodes() const
{
    if (HasNodes() || HoldsCacheWrite()) {
        return;
    }
    nodesWanted.store(true, std::memory_order_relaxed); // a rebuild from here on keeps them
    CheckForChanges(); // or the members may have moved since the size was worked out
    if (ThreadHoldsCacheRead(cacheLock)) {
        spdlog::error("Model group '{}': its nodes were needed too late to make them.", GetName());
        assert(false);
        return;
    }
    CacheWriteLock _cacheWrite(cacheLock, cacheWriter, false);
    if (HasNodes()) {
        return; // made since
    }
    if (!IsMainThread()) {
        spdlog::warn("Model group '{}': making its nodes off the main thread.", GetName());
    }
    std::vector<NodeBaseClassPtr> nodes;
    nodes.reserve(builtNodeCount);
    const Geometry g = BuildNodes(nodes);
    if (g.bufferWi != BufferWi || g.bufferHt != BufferHt || nodes.size() != builtNodeCount) {
        // Something changed without the group being rebuilt.
        if (IsMainThread()) {
            const_cast<ModelGroup*>(this)->RebuildBuffers();
            return;
        }
        // Render threads read the size without a lock, so it stays; keep the
        // nodes inside it.
        spdlog::warn("Model group '{}': buffer is {}x{} but its members now need {}x{}.", GetName(), BufferWi, BufferHt, g.bufferWi, g.bufferHt);
        for (const auto& it : nodes) {
            for (auto& coord : it->Coords) {
                coord.bufX = std::clamp(coord.bufX, 0, std::max(BufferWi - 1, 0));
                coord.bufY = std::clamp(coord.bufY, 0, std::max(BufferHt - 1, 0));
            }
        }
    }
    builtPlacement = HashMemberPlacement();
    const_cast<ModelGroup*>(this)->Nodes.swap(nodes);
    nodesLoaded.store(true, std::memory_order_release);
}

static void EnsureNodesInside(const ModelGroup* group, std::set<const ModelGroup*>& seen)
{
    if (!seen.insert(group).second) {
        return;
    }
    group->EnsureNodes();
    for (const auto& m : group->ActiveModels()) {
        const ModelGroup* g = dynamic_cast<const ModelGroup*>(m);
        if (g != nullptr) {
            EnsureNodesInside(g, seen);
        }
    }
}

void ModelGroup::EnsureNodesForRender(bool nested) const
{
    CheckForChanges(); // nodes it already has can be out of date
    if (!nested) {
        EnsureNodes();
        return;
    }
    std::set<const ModelGroup*> seen;
    EnsureNodesInside(this, seen);
}

// Whether laying out this buffer style copies the group's own nodes. The rest
// ask each member for its nodes, or only need a size the group keeps.
bool ModelGroup::StyleCopiesNodes(const std::string& tp, bool sizeOnly) const
{
    std::string type = tp;
    if (type.compare(0, 9, "Per Model") == 0) {
        type = "Default";
    }
    if (type == "Default") {
        type = defaultBufferStyle;
    }
    static const std::set<std::string> fromMembers = {
        HORIZ, VERT, HORIZ_SCALED, VERT_SCALED, HORIZ_PER_MODEL, VERT_PER_MODEL, SINGLELINE_AS_PIXEL,
        HORIZ_PER_MODELSTRAND, VERT_PER_MODELSTRAND, OVERLAY_CENTER, OVERLAY_SCALED, SINGLE_LINE, SFX_CHANNELS_BUFFER_STYLE
    };
    if (fromMembers.count(type) != 0) {
        return false;
    }
    return !(sizeOnly && (type == "Default" || type == PER_MODEL_DEFAULT));
}

bool ModelGroup::StyleUsesNestedGroupNodes(const std::string& tp, const std::string& camera) const
{
    const std::string& type = tp.empty() || tp == "Default" ? defaultBufferStyle : tp;
    // These reach the models inside a nested group, or copy only this group's nodes.
    static const std::set<std::string> withoutNested = {
        "Default", SINGLE_LINE, DEFAULT_AS_PIXEL, HORIZ_PER_MODELSTRAND, VERT_PER_MODELSTRAND, SFX_CHANNELS_BUFFER_STYLE
    };
    if (withoutNested.count(type) != 0) {
        return false;
    }
    // From a 3D camera each member is projected by itself.
    return !(type == "Per Preview" && (camera.empty() || camera == "2D"));
}

ModelGroup::Geometry ModelGroup::BuildNodes(std::vector<NodeBaseClassPtr>& Nodes) const
{
    for (Model* c : models) {
        int bw, bh;
        LoadRenderBufferNodes(c, "Per Preview No Offset", "2D", Nodes, bw, bh, 0);
    }

    int BufferWi = 0;
    int BufferHt = 0;
    bool minimal = m_layout != "grid";

    //now have all the nodes for all the models
    float minx = 99999;
    float maxx = -1;
    float miny = 99999;
    float maxy = -1;

    uint32_t minChan = 9999999;
    for (const auto& it : Nodes) {
        for (auto& coord : it->Coords) {
            minx = std::min(minx, coord.screenX);
            miny = std::min(miny, coord.screenY);
            maxx = std::max(maxx, coord.screenX);
            maxy = std::max(maxy, coord.screenY);
        }
        if (it->ActChan < minChan) {
            minChan = it->ActChan;
        }
    }

    float xminx = minx;
    float xmaxx = maxx;
    float xminy = miny;
    float xmaxy = maxy;

    if (miny < 0) {
        for (const auto& it : Nodes) {
            for (auto& coord : it->Coords) {
                coord.screenY -= miny;
            }
        }
        maxy -= miny;
        miny = 0;
    }
    if (minx < 0) {
        for (const auto& it : Nodes) {
            for (auto& coord : it->Coords) {
                coord.screenX -= minx;
            }
        }
        maxx -= minx;
        minx = 0;
    }

    float midX = (minx + maxx) / 2.0;
    float midY = (miny + maxy) / 2.0;
    if (!minimal) {
        minx = 0;
        miny = 0;
        maxx = std::max(maxx, (float)screenLocation.previewW);
        maxy = std::max(maxy, (float)screenLocation.previewH);
    }

    double hscale = m_gridSize / maxy;
    double wscale = m_gridSize / maxx;
    if (maxy < m_gridSize && maxx < m_gridSize) {
        hscale = 1.0;
        wscale = 1.0;
    }
    if (minimal) {
        if ((maxy-miny+1) < m_gridSize && (maxx-minx+1) < m_gridSize) {
            hscale = 1.0;
            wscale = 1.0;
        } else {
            hscale = m_gridSize / (maxy - miny + 1);
            wscale = m_gridSize / (maxx - minx + 1);
        }
    }
    if (hscale > wscale) {
        hscale = wscale;
    } else {
        wscale = hscale;
    }
    maxx = -999999;
    maxy = -999999;
    float nminx = 999999;
    float nminy = 999999;

    for (const auto& it : Nodes) {
        for (auto& coord : it->Coords) {
            if (minimal) {
                coord.screenX = coord.screenX - minx;
                coord.screenY = coord.screenY - miny;
            }
            coord.bufX = coord.screenX * wscale;
            coord.bufY = coord.screenY * hscale;
            if (minimal) {
                coord.screenX = coord.screenX + minx - midX;
                coord.screenY = coord.screenY + miny - midY;
            } else {
                coord.screenX = coord.screenX - midX;
                coord.screenY = coord.screenY - midY;
            }
            maxx = std::max(maxx, (float)coord.screenX);
            maxy = std::max(maxy, (float)coord.screenY);
            nminx = std::min(nminx, (float)coord.screenX);
            nminy = std::min(nminy, (float)coord.screenY);
            BufferHt = std::max(BufferHt, (int)coord.bufY);
            BufferWi = std::max(BufferWi, (int)coord.bufX);
        }
    }

    BufferHt++;
    BufferWi++;
    if (!minimal) {
        BufferHt = std::max(BufferHt,(int)((float)screenLocation.previewH * hscale));
        BufferWi = std::max(BufferWi,(int)((float)screenLocation.previewW * wscale));
    }
    else
    {
        int offsetX;
        int offsetY;
        if( GetCentreDefined()) {
            float cx = GetCentreX();
            float cy = GetCentreY();
            // A near-zero span (e.g. a row of models at y 162.594589 vs 162.594604)
            // would divide into a multi-billion offset and a giant buffer.
            if (std::abs(xmaxx - xminx) < 1.0f) {
                offsetX = 0;
            } else {
                offsetX = ((cx - ((xminx + xmaxx) / 2.0)) * 2000.0) / (xmaxx - xminx);
            }
            if (std::abs(xmaxy - xminy) < 1.0f) {
                offsetY = 0;
            } else {
                offsetY = ((cy - ((xminy + xmaxy) / 2.0)) * 2000.0) / (xmaxy - xminy);
            }
        } else {
            offsetX = static_cast<int>(GetXCentreOffset());
            offsetY = static_cast<int>(GetYCentreOffset());
        }

        int offx = (offsetX * BufferWi) / 1000;
        int offy = (offsetY * BufferHt) / 1000;

        BufferWi += std::abs(offx);
        BufferHt += std::abs(offy);

        if (offx > 0) offx = 0;
        if (offy > 0) offy = 0;

        if (offx < 0 || offy < 0) {
            for (const auto& it : Nodes) {
                for (auto& coord : it->Coords) {
                    coord.bufX -= offx;
                    coord.bufY -= offy;
                }
            }
        }
    }

    return { BufferWi, BufferHt, midX, midY, maxx - nminx + 1, maxy - nminy + 1 };
}

void ModelGroup::EnsureModelsCurrent() const
{
    if (modelsGeneration == modelManager.GetModelGeneration()) {
        return;
    }
    if (!IsMainThread()) {
        // Re-resolving reaches into the manager and into nested groups, so it
        // has the same main-thread-only constraint CheckForChanges documents.
        // Every crash this guards against has been on the main thread.
        return;
    }
    const_cast<ModelGroup*>(this)->ResetModels();
}

void ModelGroup::ResetModels()
{
    if (resolvingModels) {
        // ResetModels recurses into nested groups, and two groups can name each
        // other. Re-entering here would clear the vector an outer frame is
        // still walking, and an A->B->A cycle would recurse until the stack overflows.
        return;
    }
    resolvingModels = true;
    struct ClearResolving {
        bool& flag;
        ~ClearResolving() { flag = false; }
    } clearResolving{ resolvingModels };
    CacheWriteLock _cacheWrite(cacheLock, cacheWriter, HoldsCacheWrite());
    modelsGeneration = modelManager.GetModelGeneration();
    models.clear();
    activeModels.clear();

    for (const auto& modelName : modelNames) {
        Model* c = modelManager.GetModel(modelName);
        if (c != nullptr && c != this) {
            if (c->GetDisplayAs() == DisplayAsType::ModelGroup) {
                static_cast<ModelGroup*>(c)->ResetModels();
            }
            models.push_back(c);
            if (c->IsActive()) {
                activeModels.push_back(c);
            }
        }
    }
}

ModelGroup::~ModelGroup() {}

unsigned ModelGroup::GetFirstChannel() const
{
    unsigned first = 999999999;
    for (const auto& it : ModelNames())
    {
        Model* mm = modelManager.GetModel(it);
        if (mm != nullptr)
        {
            if (mm->GetFirstChannel() < first)
            {
                first = mm->GetFirstChannel();
            }
        }
    }

    if (first == 999999999)
    {
        first = 0;
    }

    return first;
}

unsigned int ModelGroup::GetLastChannel() const
{
    unsigned int last = 0;
    for (const auto& it : ModelNames())
    {
        Model* mm = modelManager.GetModel(it);
        if (mm != nullptr)
        {
            if (mm->GetLastChannel() > last)
            {
                last = mm->GetLastChannel();
            }
        }
    }

    return last;
}

void ModelGroup::AddModel(const std::string &name) {
    std::string trimmedName = Trim(name);
    if (MemberWouldCreateLoop(trimmedName)) {
        spdlog::warn("Model group '{}': not adding '{}' as it already contains '{}'.", GetName(), trimmedName, GetName());
        return;
    }

    // Add to modelNames if not already present
    if (std::find(modelNames.begin(), modelNames.end(), trimmedName) == modelNames.end()) {
        modelNames.push_back(trimmedName);
    }
    
    // Rebuild the models and activeModels vectors from modelNames
    ResetModels();
}

bool ModelGroup::MemberGoesWithModel(const std::string& member, const std::string& name) {
    // Submodel references are stored as "BaseName/SubModel" (see ModelRenamed
    // for the same base-name extraction).
    std::string trimmedName = Trim(name);
    std::string trimmed = Trim(member);
    std::string base = trimmed.substr(0, trimmed.find('/'));
    return trimmed == trimmedName || base == trimmedName;
}

bool ModelGroup::ListsModelOrSubmodelOf(const std::string& name) const {
    return std::any_of(modelNames.begin(), modelNames.end(), [&](const std::string& m) { return MemberGoesWithModel(m, name); });
}

void ModelGroup::ModelRemoved(const std::string &oldName) {
    // Remove all instances of the model from modelNames, including its
    // submodel references.
    auto it = modelNames.begin();
    while (it != modelNames.end()) {
        if (MemberGoesWithModel(*it, oldName)) {
            it = modelNames.erase(it);
        } else {
            ++it;
        }
    }

    // Rebuild the models and activeModels vectors from modelNames
    ResetModels();
}

bool ModelGroup::RemoveDuplicates()
{
    bool changed = false;
    for (int i = 0; i < (int)modelNames.size(); i++) {
        for (int j = i + 1; j < (int)modelNames.size(); j++) {
            if (modelNames[i] == modelNames[j]) {
                changed = true;
                auto it = begin(modelNames);
                std::advance(it, j);
                modelNames.erase(it);
                j--;
            }
        }
    }
    return changed;
}

bool ModelGroup::IsModelFromBase(const std::string& modelName) const
{
    for (const auto& baseModel : m_baseModels) {
        if (baseModel == modelName) {
            return true;
        }
    }
    return false;
}

bool ModelGroup::ModelRenamed(const std::string &oldName, const std::string &newName) {
    bool changed = false;
    
    for (int x = 0; x < (int)modelNames.size(); x++) {
        if (modelNames[x] == oldName) {
            modelNames[x] = newName;
            changed = true;
        }
        if (modelNames[x].find('/') != std::string::npos)
        {
            // this is a submodel
            std::string base = modelNames[x].substr(0, modelNames[x].find('/'));
            if (base == oldName)
            {
                auto startpos = modelNames[x].find('/');
                startpos++;
                modelNames[x] = newName + "/" + modelNames[x].substr(startpos);
                changed = true;
            }
        }
    }

    if (RemoveDuplicates()) {
        changed = true;
    }

    if (changed) {
        ResetModels();
    }
    return changed;
}

bool ModelGroup::SubModelsRenamed(const std::map<std::string, std::string>& names)
{
    bool changed = false;
    for (auto& member : modelNames) {
        if (auto it = names.find(member); it != names.end()) {
            member = it->second;
            changed = true;
        }
    }
    if (changed) {
        std::erase(modelNames, "");
        RemoveDuplicates();
        ResetModels();
    }
    return changed;
}

static void AddPlacement(const std::vector<Model*>& members, std::set<const ModelGroup*>& visiting, uint64_t& h)
{
    // The models BuildNodes copies, in the same order.
    for (const Model* m : members) {
        if (!m->IsActive()) {
            continue;
        }
        const ModelGroup* g = dynamic_cast<const ModelGroup*>(m);
        if (g == nullptr) {
            h = (h ^ m->GetModelScreenLocation().Hash2DPlacement()) * 0x9E3779B97F4A7C15ULL;
            h ^= h >> 32;
        } else if (visiting.insert(g).second) {
            AddPlacement(g->ActiveModels(), visiting, h);
            visiting.erase(g);
        }
    }
}

uint64_t ModelGroup::HashMemberPlacement() const
{
    uint64_t h = 0xcbf29ce484222325ULL;
    std::set<const ModelGroup*> visiting;
    AddPlacement(models, visiting, h);
    return h;
}

bool ModelGroup::MembersMoved() const
{
    EnsureModelsCurrent();
    CacheReadLock _cacheRead(cacheLock, HoldsCacheWrite());
    return HashMemberPlacement() != builtPlacement;
}

bool ModelGroup::CheckForChanges() const {
    EnsureModelsCurrent();
    unsigned long l = 0;
    bool stale = false;
    {
        CacheReadLock _cacheRead(cacheLock, HoldsCacheWrite());
        for (const auto& it : models) {
            ModelGroup *grp = dynamic_cast<ModelGroup*>(it);
            if (grp != nullptr) {
                grp->CheckForChanges();
            }
            l += it->GetChangeCount();
        }
        stale = NodesStale() || l != builtMemberChanges || changeCount != builtChangeCount;
    }

    if (stale) {
        if (!IsMainThread()) {
            //calling reset on any thread other than the main thread is bad.  In theory, any changes to the group/model
            //would only be done on the main thread after an abortRender call so we shouldn't get here, but we are
            //seeing stack traces in crash reports that show otherwise so likely some abortRender calls are missing.
            return false;
        }
        if (ThreadHoldsCacheRead(cacheLock)) {
            // Reached from inside one of this group's own read paths; the
            // rebuild needs the write lock and a reader cannot upgrade. The
            // outer read already ran this check before taking the lock.
            return false;
        }
        
        // Rebuild buffers when contained models have changed
        ModelGroup *group = (ModelGroup*)this;
        if (group != nullptr) group->RebuildBuffers();
        return true;
    }
    return false;
}

// A scaled stack of many models, one of them very wide/tall, multiplies out to
// billions of pixels (5.7GB seen in the wild). Nodes are rescaled into whatever
// size we return, so shrinking it keeps the layout consistent.
static void LimitScaledStackSize(int& wi, int& ht, int numModels, bool horizontal)
{
    constexpr int64_t MAX_SCALED_STACK_PIXELS = 16 * 1024 * 1024;
    int64_t pixels = (int64_t)wi * (int64_t)ht;
    if (pixels <= MAX_SCALED_STACK_PIXELS) {
        return;
    }
    double s = std::sqrt((double)MAX_SCALED_STACK_PIXELS / (double)pixels);
    int minWi = horizontal ? std::max(1, numModels) : 1;
    int minHt = horizontal ? 1 : std::max(1, numModels);
    wi = std::max(minWi, (int)(wi * s));
    ht = std::max(minHt, (int)(ht * s));
}

void ModelGroup::GetBufferSize(const std::string &tp, const std::string &camera, const std::string &transform, int &BufferWi, int &BufferHt, int stagger) const {
    CheckForChanges();
    if (StyleCopiesNodes(tp, true)) {
        EnsureNodes(); // it takes the lock exclusively, so before this does
    }
    CacheReadLock _cacheRead(cacheLock, HoldsCacheWrite());
    std::string type = tp;
    if (type.compare(0, 9, "Per Model") == 0) {
        type = "Default";
    }
    if (type == "Default") {
        type = defaultBufferStyle;
    }
    int models = 0;
    int strands = 0;
    int maxStrandLen = 0;
    size_t maxNodes = 0;
    int total = 0;

    int totWid = 0;
    int totHi = 0;
    int maxWid = 0;
    int maxHi = 0;
    for (const auto& it : modelNames) {
        Model* m = modelManager[it];
        ModelGroup *grp = dynamic_cast<ModelGroup*>(m);
        if (grp != nullptr) {
            int bw, bh;
            bw = bh = 0;
            models++;
            grp->GetBufferSize(HORIZ_PER_MODELSTRAND, "2D", "None", bw, bh, stagger);
            strands += bw;
            total += m->GetBuiltNodeCount();
            if (m->GetBuiltNodeCount() > maxNodes) {
                maxNodes = m->GetBuiltNodeCount();
            }
            maxWid = std::max(maxWid, m->GetDefaultBufferWi());
            maxHi = std::max(maxHi, m->GetDefaultBufferHt());
            totWid += m->GetDefaultBufferWi();
            totHi += m->GetDefaultBufferHt();
            maxStrandLen = std::max(maxStrandLen, bh);
        } else if (m != nullptr && m->IsActive() && m->GetGroupHeadCount() > 0) {
            // One slot per head: a strand of one pixel each.
            const int heads = m->GetGroupHeadCount();
            models++;
            strands += heads;
            total += heads;
            maxNodes = std::max(maxNodes, (size_t)heads);
            maxStrandLen = std::max(maxStrandLen, 1);
            maxWid = std::max(maxWid, heads);
            maxHi = std::max(maxHi, 1);
            totWid += heads;
            totHi += 1;
        } else if (m != nullptr && m->IsActive()) {
            models++;
            strands += m->GetNumStrands();
            total += m->GetBuiltNodeCount();
            if (m->GetBuiltNodeCount() > maxNodes) {
                maxNodes = m->GetBuiltNodeCount();
            }
            for (int x = 0; x < m->GetNumStrands(); x++) {
                if (m->GetStrandLength(x) > maxStrandLen) {
                    maxStrandLen = m->GetStrandLength(x);
                }
            }

            maxWid = std::max(maxWid, m->GetDefaultBufferWi());
            maxHi = std::max(maxHi, m->GetDefaultBufferHt());
            totWid += m->GetDefaultBufferWi();
            totHi += m->GetDefaultBufferHt();
        }
    }
    if (type == HORIZ_PER_MODEL) {
        BufferWi = models;
        BufferHt = maxNodes;
    } else if (type == VERT_PER_MODEL) {
        BufferHt = models;
        BufferWi = maxNodes;
    } else if (type == HORIZ) {
        BufferHt = maxHi + (models - 1) * stagger;
        BufferWi = totWid;
    } else if (type == VERT) {
        BufferHt = totHi;
        BufferWi = maxWid + (models - 1) * stagger;
    } else if (type == HORIZ_SCALED) {
        BufferHt = maxHi;
        BufferWi = maxWid * models;
        LimitScaledStackSize(BufferWi, BufferHt, models, true);
    } else if (type == VERT_SCALED) {
        BufferHt = maxHi * models;
        BufferWi = maxWid;
        LimitScaledStackSize(BufferWi, BufferHt, models, false);
    } else if (type == SINGLELINE_AS_PIXEL) {
        BufferHt = 1;
        BufferWi = models;
    } else if (type == DEFAULT_AS_PIXEL) {
        Model::GetBufferSize("Per Preview", camera, "None", BufferWi, BufferHt, stagger);
    } else if (type == HORIZ_PER_MODELSTRAND) {
        BufferWi = strands;
        BufferHt = maxStrandLen;
    } else if (type == VERT_PER_MODELSTRAND) {
        BufferHt = strands;
        BufferWi = maxStrandLen;
    } else if (type == SINGLE_LINE) {
        BufferHt = 1;
        BufferWi = total;
    } else if (type == OVERLAY_CENTER || type == OVERLAY_SCALED) {
        BufferHt = maxHi;
        BufferWi = maxWid;
    } else {
        Model::GetBufferSize(type, camera, "None", BufferWi, BufferHt, stagger);
    }
    AdjustForTransform(transform, BufferWi, BufferHt);

    if (BufferWi == 0) BufferWi = 1;
    if (BufferHt == 0) BufferHt = 1;
}

int ModelGroup::CountActiveMembers() const {
    int count = 0;
    for (const auto& it : modelNames) {
        Model* m = modelManager[it];
        if (m != nullptr && m->IsActive()) {
            ++count;
        }
    }
    return count;
}

static inline void SetCoords(NodeBaseClass::CoordStruct &it2, int x, int y, int maxX, int maxY, int scale) {
    if (maxX != -1) {
        x = x * maxX;
        x = x / scale;
    }
    if (maxY != -1) {
        y = y * maxY;
        y = y / scale;
    }
    it2.bufX = x;
    it2.bufY = y;
}

// This code should be uncommented and use to find root cause of model groups that create buffers with different numbers of nodes
//void ModelGroup::TestNodeInit() const
//{
//    int x, y;
//    std::vector<NodeBaseClassPtr> mgNodesDefault;
//    Model::InitRenderBufferNodes("Default", "2D", "None", mgNodesDefault, x, y);

//    std::vector<NodeBaseClassPtr> mgNodesPerPreview;
//    Model::InitRenderBufferNodes("Per Preview", "2D", "None", mgNodesPerPreview, x, y);

//    int totalPerModelDefault = 0;
//    int totalSingleLine = 0;
//    for (const auto& it : modelNames) {
//        Model* m = modelManager[it];
//        if (m != nullptr) {
//            std::vector<NodeBaseClassPtr> nodesDefault;
//            m->InitRenderBufferNodes("Default", "2D", "None", nodesDefault, x, y);
//            totalPerModelDefault += nodesDefault.size();

//            std::vector<NodeBaseClassPtr> nodesSingleLine;
//            m->InitRenderBufferNodes("Single Line", "2D", "None", nodesSingleLine, x, y);
//            totalSingleLine += nodesSingleLine.size();

//            assert(nodesDefault.size() == nodesSingleLine.size());
//        }
//    }
//    assert(mgNodesDefault.size() == mgNodesPerPreview.size());
//    assert(mgNodesDefault.size() == totalPerModelDefault);
//    assert(mgNodesDefault.size() == totalSingleLine);
//}

// Places a member's nodes (from `start`, `memberWi` wide) on the end of a
// single-line group buffer `bufferWi` wide: one pixel per node, or one per
// head for a member whose nodes share head slots.
static void AppendSingleLine(const Model* m, std::vector<NodeBaseClassPtr>& nodes, int start, int memberWi, int& bufferWi) {
    if (m->GetGroupHeadCount() > 0) {
        for (int n = start; n < (int)nodes.size(); ++n) {
            for (auto& it2 : nodes[n]->Coords) {
                it2.bufX += bufferWi;
                it2.bufY = 0;
            }
        }
        bufferWi += memberWi;
        return;
    }
    for (int n = start; n < (int)nodes.size(); ++n) {
        for (auto& it2 : nodes[n]->Coords) {
            it2.bufX = bufferWi;
            it2.bufY = 0;
        }
        bufferWi++;
    }
}

void ModelGroup::InitRenderBufferNodes(const std::string& tp,
                                       const std::string& camera,
                                       const std::string& transform,
                                       std::vector<NodeBaseClassPtr>& Nodes,
                                       int& BufferWi, int& BufferHt, int stagger, bool deep) const
{
    CheckForChanges();
    if (StyleCopiesNodes(tp, false)) {
        EnsureNodes(); // it takes the lock exclusively, so before this does
    }
    CacheReadLock _cacheRead(cacheLock, HoldsCacheWrite());
    std::string type = tp;
    if (type.compare(0, 9, "Per Model") == 0) {
        type = "Default";
    }
    if (type == "Default") {
        type = defaultBufferStyle;
    }
    BufferWi = 0;
    BufferHt = 0;

    if (type == SFX_CHANNELS_BUFFER_STYLE) {
        // The nodes in the order every other style makes them, so the layers
        // line up. A member with heads gives its raw channels. A member group
        // comes back through here, so a group inside itself is walked once.
        BufferHt = 1;
        static thread_local std::set<const ModelGroup*> walking;
        if (!walking.insert(this).second) {
            BufferWi = 1;
            return;
        }
        struct Leave {
            const ModelGroup* g;
            ~Leave() { walking.erase(g); }
        } leave{ this };
        for (const auto& it : modelNames) {
            Model* m = modelManager[it];
            if (m == nullptr || !m->IsActive()) {
                continue;
            }
            const int start = (int)Nodes.size();
            int x = 0;
            int y = 0;
            const bool raw = m->GetSfxHeadCount() > 0 || m->GetDisplayAs() == DisplayAsType::ModelGroup;
            m->InitGroupMemberNodes(raw ? type : "Single Line", "2D", "None", Nodes, x, y, stagger);
            for (int n = start; n < (int)Nodes.size(); ++n) {
                for (auto& c : Nodes[n]->Coords) {
                    c.bufX += BufferWi;
                    c.bufY = 0;
                }
            }
            BufferWi += std::max(x, 1);
        }
        BufferWi = std::max(BufferWi, 1);
        return;
    }
    if (type == HORIZ_PER_MODEL) {
        for (const auto& it : modelNames) {
            Model* m = modelManager[it];
            if (m != nullptr && m->IsActive()) {
                int start = (int)Nodes.size();
                int x, y;
                m->InitGroupMemberNodes("Default", "2D", "None", Nodes, x, y, stagger);
                const bool perHead = m->GetGroupHeadCount() > 0;
                y = 0;
                while (start < (int)Nodes.size()) {
                    for (auto& it2 : Nodes[start]->Coords) {
                        const int slot = perHead ? it2.bufX : y;
                        it2.bufX = BufferWi;
                        it2.bufY = slot;
                    }
                    y++;
                    start++;
                }
                if (perHead) {
                    y = x;
                }
                if (y > BufferHt) {
                    BufferHt = y;
                }
                BufferWi++;
            }
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == HORIZ) {
        int modelX = 0;
        int modelCount = 0;
        for (const auto& it : modelNames) {
            Model* m = modelManager[it];
            if (m != nullptr && m->IsActive()) {
                int start = (int)Nodes.size();
                int x, y;
                m->InitGroupMemberNodes("Default", "2D", "None", Nodes, x, y, stagger);
                while (start < (int)Nodes.size()) {
                    for (auto& it2 : Nodes[start]->Coords) {
                        it2.bufX = it2.bufX + modelX;
                        if (stagger < 0) {
                            it2.bufY += ((int)modelNames.size() - modelCount - 1) * stagger;
                        } else {
                            it2.bufY += modelCount * stagger;
                        }
                    }
                    start++;
                }
                if (stagger < 0) {
                    if (y + ((int)modelNames.size() - modelCount - 1) * stagger > BufferHt) {
                        BufferHt = y + ((int)modelNames.size() - modelCount - 1) * stagger;
                    }
                }
                else
                {
                    if (y + modelCount * stagger > BufferHt) {
                        BufferHt = y + modelCount * stagger;
                    }
                }
                BufferWi += x;
                modelX += x;
            }
            ++modelCount;
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == VERT) {
        int modelY = 0;
        int modelCount = 0;
        for (const auto& it : modelNames) {
            Model* m = modelManager[it];
            if (m != nullptr && m->IsActive()) {
                int start = (int)Nodes.size();
                int x, y;
                m->InitGroupMemberNodes("Default", "2D", "None", Nodes, x, y, stagger);
                while (start < (int)Nodes.size()) {
                    for (auto& it2 : Nodes[start]->Coords) {
                        it2.bufY = it2.bufY + modelY;
                        if (stagger < 0)
                        {
                            it2.bufX += ((int)modelNames.size() - modelCount - 1) * stagger;

                        } else {
                            it2.bufX += modelCount * stagger;
                        }
                    }
                    start++;
                }
                if (stagger < 0) {
                    if (x + ((int)modelNames.size() - modelCount - 1) * stagger > BufferWi) {
                        BufferWi = x + ((int)modelNames.size() - modelCount - 1) * stagger;
                    }
                } else {
                    if (x + modelCount * stagger > BufferWi) {
                        BufferWi = x + modelCount * stagger;
                    }
                }
                BufferHt += y;
                modelY += y;
            }
            ++modelCount;
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == HORIZ_SCALED) {
        int modelX = 0;
        int numOfModels = CountActiveMembers();
        if (numOfModels == 0) {
            BufferWi = 1;
            BufferHt = 1;
        } else {
            GetBufferSize(type, "2D", "None", BufferWi, BufferHt, stagger);
            int modBufferWi = BufferWi / numOfModels;
            for (const auto& it : modelNames) {
                Model* m = modelManager[it];
                if (m != nullptr && m->IsActive()) {
                    int start = (int)Nodes.size();
                    int x, y;
                    m->InitGroupMemberNodes("Default", "2D", "None", Nodes, x, y, stagger);
                    while (start < (int)Nodes.size()) {
                        for (auto& it2 : Nodes[start]->Coords) {
                            it2.bufX = (double)it2.bufX * ((double)modBufferWi / (double)x) + (double)modelX;
                            it2.bufY = (double)it2.bufY * ((double)BufferHt / (double)y);
                        }
                        start++;
                    }
                    modelX += modBufferWi;
                }
            }
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == VERT_SCALED) {
        int modelY = 0;
        int numOfModels = CountActiveMembers();

        if (numOfModels == 0) {
            BufferWi = 1;
            BufferHt = 1;
        } else {
            GetBufferSize(type, "2D", "None", BufferWi, BufferHt, stagger);
            int modBufferHt = BufferHt / numOfModels;
            for (const auto& it : modelNames) {
                Model* m = modelManager[it];
                if (m != nullptr && m->IsActive()) {
                    int start = (int)Nodes.size();
                    int x, y;
                    m->InitGroupMemberNodes("Default", "2D", "None", Nodes, x, y, stagger);
                    while (start < (int)Nodes.size()) {
                        for (auto& it2 : Nodes[start]->Coords) {
                            it2.bufX = (double)it2.bufX * ((double)BufferWi / (double)x);
                            it2.bufY = (double)it2.bufY * ((double)modBufferHt / (double)y) + (double)modelY;
                        }
                        start++;
                    }
                    modelY += modBufferHt;
                }
            }
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == VERT_PER_MODEL) {
        for (const auto& it : modelNames) {
            Model* m = modelManager[it];
            if (m != nullptr && m->IsActive()) {
                int start = (int)Nodes.size();
                int x, y;
                m->InitGroupMemberNodes("Default", "2D", "None", Nodes, x, y, stagger);
                const bool perHead = m->GetGroupHeadCount() > 0;
                y = 0;
                while (start < (int)Nodes.size()) {
                    for (auto& it2 : Nodes[start]->Coords) {
                        const int slot = perHead ? it2.bufX : y;
                        it2.bufY = BufferHt;
                        it2.bufX = slot;
                    }
                    y++;
                    start++;
                }
                if (perHead) {
                    y = x;
                }
                if (y > BufferWi) {
                    BufferWi = y;
                }
                BufferHt++;
            }
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == SINGLELINE_AS_PIXEL) {
        int outx = 0;
        BufferHt = 1;
        for (const auto& it : modelNames) {
            Model* m = modelManager[it];
            if (m != nullptr && m->IsActive()) {
                int start = (int)Nodes.size();
                int x = 0;
                int y = 0;
                m->InitGroupMemberNodes("As Pixel", "2D", "None", Nodes, x, y, stagger);
                while (start < (int)Nodes.size()) {
                    for (auto& it2 : Nodes[start]->Coords) {
                        it2.bufY = 0;
                        it2.bufX = outx;
                    }
                    start++;
                }
                outx++;
            }
        }
        BufferWi = outx;
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == DEFAULT_AS_PIXEL) {
        int start = Nodes.size();
        Model::InitRenderBufferNodes("Per Preview", "2D", "None", Nodes, BufferWi, BufferHt, stagger);
        for (auto modelName : modelNames) {
            Model* c = modelManager.GetModel(modelName);
            if (c != nullptr && c->IsActive()) {
                int cx = 0;
                int cy = 0;
                int cnt = 0;
                // Nodes can be short of the members' count until this group is rebuilt.
                const size_t count = std::min((size_t)c->GetBuiltNodeCount(), Nodes.size() - std::min((size_t)start, Nodes.size()));
                //find the middle
                for (size_t x = 0; x < count; x++) {
                    for (auto& coord : Nodes[start + x]->Coords) {
                        cx += coord.bufX;
                        cy += coord.bufY;
                        cnt++;
                    }
                }
                if (cnt != 0) {
                    cx /= cnt;
                    cy /= cnt;
                    for (size_t x = 0; x < count; x++) {
                        for (auto& coord : Nodes[start + x]->Coords) {
                            coord.bufX = cx;
                            coord.bufY = cy;
                        }
                    }
                }
                start += c->GetBuiltNodeCount();
            }
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == HORIZ_PER_MODELSTRAND || type == VERT_PER_MODELSTRAND) {
        GetBufferSize(type, "2D", "None", BufferWi, BufferHt, stagger);
        bool horiz = type == HORIZ_PER_MODELSTRAND;
        int curS = 0;
        for (const auto& it : modelNames) {
            Model* m = modelManager[it];
            ModelGroup* grp = dynamic_cast<ModelGroup*>(m);
            int startBM = (int)Nodes.size();
            if (grp != nullptr) {
                int bw, bh;
                bw = bh = 0;
                grp->InitRenderBufferNodes(type, "2D", "None", Nodes, bw, bh, stagger);
                for (int x = startBM; x < (int)Nodes.size(); x++) {
                    for (auto& it2 : Nodes[x]->Coords) {
                        if (horiz) {
                            it2.bufX += curS;
                        } else {
                            it2.bufY += curS;
                        }
                    }
                }
                if (horiz) {
                    curS += bw;
                } else {
                    curS += bh;
                }
            } else if (m != nullptr && m->IsActive()) {
                int bw, bh;
                bw = bh = 0;
                m->InitGroupMemberNodes(type, "2D", "None", Nodes, bw, bh, stagger);
                for (int x = startBM; x < (int)Nodes.size(); x++) {
                    for (auto& it2 : Nodes[x]->Coords) {
                        if (horiz) {
                            SetCoords(it2, it2.bufX + curS, it2.bufY, -1, BufferHt, bh);
                        } else {
                            SetCoords(it2, it2.bufX, it2.bufY + curS, BufferWi, -1, bw);
                        }
                    }
                }
                if (horiz) {
                    curS += bw;
                } else {
                    curS += bh;
                }
            }
            if (m != nullptr && m->IsActive()) {
                int endBM = (int)Nodes.size();
                if ((endBM - startBM) != (int)m->GetBuiltNodeCount()) {
                    
                    spdlog::warn("Model group '{}' had problems creating render buffer for Per Strand/Model. Problem model '{}'.",
                                     (const char*)GetFullName().c_str(),
                                     (const char*)m->GetFullName().c_str());
                }
            }
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == SINGLE_LINE) {
        BufferHt = 1;
        BufferWi = 0;
        if (deep) {
            for (const auto& it : GetFlatModels(false, true)) {
                Model* m = it;
                assert(m != nullptr);
                if (!m->IsActive()) continue;
                int start = (int)Nodes.size();
                int x, y;
                m->InitGroupMemberNodes("Single Line", "2D", "None", Nodes, x, y, stagger);
                AppendSingleLine(m, Nodes, start, x, BufferWi);
            }
        } else {
            for (const auto& it : modelNames) {
                Model* m = modelManager[it];
                if (m != nullptr && m->IsActive()) {
                    int start = (int)Nodes.size();
                    int x, y;
                    m->InitGroupMemberNodes("Single Line", "2D", "None", Nodes, x, y, stagger);
                    AppendSingleLine(m, Nodes, start, x, BufferWi);
                }
            }
        }

        // Buffer widths of zero cause crashes elsewhere in effects so force it to be at least 1 wide
        if (BufferWi < 1)
            BufferWi = 1;

        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else if (type == OVERLAY_CENTER || type == OVERLAY_SCALED) {
        bool scale = type == OVERLAY_SCALED;
        GetBufferSize(type, "2D", "None", BufferWi, BufferHt, stagger);
        for (const auto& it : modelNames) {
            Model* m = modelManager[it];
            if (m != nullptr && m->IsActive()) {
                int start = (int)Nodes.size();
                int bw, bh;
                m->InitGroupMemberNodes("Default", "2D", "None", Nodes, bw, bh, stagger);
                if (bw != BufferWi || bh != BufferHt) {
                    //need to either scale or center
                    int offx = (BufferWi - bw) / 2;
                    int offy = (BufferHt - bh) / 2;
                    while (start < (int)Nodes.size()) {
                        for (auto& it2 : Nodes[start]->Coords) {
                            if (scale) {
                                it2.bufX = (double)it2.bufX * ((double)BufferWi / (double)bw);
                                it2.bufY = (double)it2.bufY * ((double)BufferHt / (double)bh);
                            } else {
                                it2.bufX += offx;
                                it2.bufY += offy;
                            }
                        }
                        start++;
                    }
                }
            }
        }
        ApplyTransform(transform, Nodes, BufferWi, BufferHt);
    } else {
        if (camera == "2D" && type == "Per Preview") {
            Nodes.clear();
        }
        Model::InitRenderBufferNodes(type, camera, transform, Nodes, BufferWi, BufferHt, stagger);
    }
    // Buffer needs at least one pixel as several effects will divide by the Width/Height and such
    // which can result in divide by 0.
    // Some of the buffer styles above (several of the PerModel) will result in one of these
    // being 0 as there aren't models to iterate over.   We'll set to the default 1x1 buffer.
    // Note:  this also matches the behavior of GetBufferSize(...) above
    if (BufferWi == 0) {
        BufferWi = 1;
    }
    if (BufferHt == 0) {
        BufferHt = 1;
    }
}
