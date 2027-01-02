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
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <spdlog/fmt/fmt.h>
#include <thread>

#include <pugixml.hpp>

#include "../render/UICallbacks.h"
#include "ArchesModel.h"
#include "BaseObject.h"
#include "CandyCaneModel.h"
#include "ChannelBlockModel.h"
#include "CircleModel.h"
#include "CubeModel.h"
#include "CustomModel.h"
#include "utils/AutoReleasePool.h"
#include "utils/ExternalHooks.h"
#include "utils/FileUtils.h"
#include "IciclesModel.h"
#include "ImageModel.h"
#include "LabelModel.h"
#include "Model.h"
#include "ModelGroup.h"
#include "ModelManager.h"
#include "MultiPointModel.h"
#include "models/OutputModelManager.h"
#include "Parallel.h"
#include "PolyLineModel.h"
#include "SingleLineModel.h"
#include "SphereModel.h"
#include "SpinnerModel.h"
#include "StarModel.h"
#include "SubModel.h"
#include "TreeModel.h"
#include "UtilFunctions.h"
#include "../utils/AppCallbacks.h"
#include "../utils/string_utils.h"
#include "../utils/LayoutObjectId.h"
#include "../utils/LayoutRecords.h"
#include "../utils/ModelEditorHelpers.h"
#include "WindowFrameModel.h"
#include "WreathModel.h"
#include "XmlSerializer/XmlSerializer.h"
#include "XmlSerializer/XmlDeserializingModelFactory.h"
#include "XmlSerializer/XmlSerializeFunctions.h"
#include "../graphics/IModelPreview.h"
#include "Pixels.h"
#include "../controllers/ControllerCaps.h"
#include "../render/Element.h"
#include "../render/RenderContext.h"
#include "../render/SequenceElements.h"
#include "../render/SequenceElementCommands.h"
#include "../outputs/OutputManager.h"
#include "DMX/DmxFloodArea.h"
#include "DMX/DmxFloodlight.h"
#include "DMX/DmxFountain.h"
#include "DMX/DmxColdSpark.h"
#include "DMX/DmxFlame.h"
#include "DMX/DmxCO2.h"
#include "DMX/DmxSmoke.h"
#include "DMX/DmxSnow.h"
#include "DMX/DmxBubble.h"
#include "DMX/DmxLightBar.h"
#include "DMX/DmxGeneral.h"
#include "DMX/DmxMovingHead.h"
#include "DMX/DmxMovingHeadAdv.h"
#include "DMX/DmxServo.h"
#include "DMX/DmxServo3D.h"
#include "DMX/DmxSkull.h"
#include "outputs/Controller.h"
#include "outputs/ControllerEthernet.h"
#include "outputs/Output.h"
#include <log.h>

#ifdef GetObject
#undef GetObject  // Windows wingdi.h defines GetObject as GetObjectW
#endif

ModelManager::ModelManager(OutputManager* outputManager, RenderContext* rc) :
    _outputManager(outputManager),
    _renderContext(rc),
    previewWidth(0),
    previewHeight(0),
    _modelsLoading(false)
{
    // ctor
}

UICallbacks* ModelManager::GetUICallbacks() const {
    return _renderContext ? _renderContext->GetUICallbacks() : nullptr;
}

OutputModelManager* ModelManager::GetOutputModelManager() const {
    return _renderContext ? _renderContext->GetOutputModelManager() : nullptr;
}

// A manager used without a render context (unit tests, tools) has nothing to queue work on.
void ModelManager::AddASAPWorkIfAny(uint32_t work, const std::string& from) const {
    if (auto* omm = GetOutputModelManager()) {
        omm->AddASAPWork(work, from);
    }
}

bool ModelManager::IsLowDefinitionRender() const {
    return _renderContext ? _renderContext->IsLowDefinitionRender() : false;
}

std::vector<std::string> ModelManager::GetLayoutGroupNames() const {
    if (_renderContext != nullptr) {
        return _renderContext->GetLayoutGroupNames();
    }
    return {};
}

ModelManager::~ModelManager()
{
    // Because loading models is async we have to ensure this is done before we destroy anything
    while (_modelsLoading)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));

    _destroying = true;
    clear();

    // Nothing can be rendering any more, so anything still parked is freed
    // unconditionally rather than leaked for the life of the process.
    std::vector<Model*> toFree;
    {
        std::lock_guard<std::mutex> lock(_parkedModelMutex);
        toFree.swap(_parkedModels);
    }
    for (auto* m : toFree) {
        delete m;
    }
}

void ModelManager::clearUIObjects()
{
    while (_modelsLoading)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    std::lock_guard<std::recursive_mutex> _lock(_modelMutex);
    for (auto& it : models) {
        if (it.second != nullptr) {
            it.second->ClearRenderCaches();
        }
    }
}

void ModelManager::FreeModel(Model* m)
{
    if (m == nullptr) {
        return;
    }
    // The model is already out of the map, so nothing can look it up again -
    // but a render job that resolved it before the mutation still holds the
    // raw pointer. Freeing it there is the use-after-free; parking it is not.
    if (!_destroying && _renderContext != nullptr && !_renderContext->IsRenderDone()) {
        spdlog::error("ModelManager: '{}' was removed while a render is in flight - parking it rather than freeing it under the render jobs. The caller should have drained the renderer first.", m->GetName());
        std::lock_guard<std::mutex> lock(_parkedModelMutex);
        _parkedModels.push_back(m);
        return;
    }
    delete m;
}

void ModelManager::DrainParkedModels()
{
    {
        // Checked before asking the render context anything: this runs on every
        // mutation, including the per-model AddModel calls of a parallel show
        // load, and parking is the rare case.
        std::lock_guard<std::mutex> lock(_parkedModelMutex);
        if (_parkedModels.empty()) {
            return;
        }
    }
    if (!_destroying && _renderContext != nullptr && !_renderContext->IsRenderDone()) {
        return;
    }
    std::vector<Model*> toFree;
    {
        std::lock_guard<std::mutex> lock(_parkedModelMutex);
        toFree.swap(_parkedModels);
    }
    for (auto* m : toFree) {
        delete m;
    }
}

void ModelManager::clear()
{
    DrainParkedModels();
    std::lock_guard<std::recursive_mutex> _lock(_modelMutex);
    for (auto& it : models) {
        if (it.second != nullptr) {
            FreeModel(it.second);
            it.second = nullptr;
        }
    }
    models.clear();
    _setManager.Clear();
    _renameLog.Reset();
    _modelGeneration++;
}

inline BaseObject* ModelManager::GetObject(const std::string& name) const
{
    return GetModel(name);
}

bool ModelManager::IsModelValid(const Model* m) const
{
    // we do this because it is a BaseObject recast as a Model so it clearly isn't a model and so we assume it is valid
    if (m == nullptr)
        return true;

    std::lock_guard<std::recursive_mutex> lock(_modelMutex);
    for (const auto& it : models) {
        if (it.second == m)
            return true;

        for (auto it2 : it.second->GetSubModels()) {
            if (it2 == m)
                return true;
        }
    }
    return false;
}

bool ModelManager::IsModelSetFrozen(const ModelSet* s) const
{
    if (s == nullptr) return false;
    for (const auto& n : s->GetMembers()) {
        Model* m = GetModel(n);
        if (m != nullptr && (m->IsLocked() || m->IsFromBase())) return true;
    }
    return false;
}

bool ModelManager::ModelsMixBaseAndLocal(const std::vector<std::string>& names) const
{
    bool anyBase = false;
    bool anyLocal = false;
    for (const auto& n : names) {
        Model* m = GetModel(n);
        if (m == nullptr) continue;
        if (m->IsFromBase()) {
            anyBase = true;
        } else {
            anyLocal = true;
        }
    }
    return anyBase && anyLocal;
}

Model* ModelManager::GetModel(const std::string& name) const
{
    std::unique_lock<std::recursive_mutex> lock(_modelMutex);
    // Models are stored under their name as loaded, which a layout file can carry
    // with surrounding whitespace, so an exact match must win over the trimmed one.
    auto it = models.find(name);
    if (it == models.end()) {
        it = models.find(Trim(name));
    }
    lock.unlock();

    if (it == models.end()) {
        size_t pos = name.find("/");
        if (pos != std::string::npos) {
            std::string mname = Trim(name.substr(0, pos));
            std::string smname = Trim(name.substr(pos + 1));
            Model* m = GetModel(mname);
            if (m != nullptr) {
                return m->GetSubModel(smname);
            }
        }
        return nullptr;
    }
    return it->second;
}

Model* ModelManager::operator[](const std::string& name) const
{
    return GetModel(name);
}

Model* ModelManager::GetModelByObjectId(const std::string& id) const
{
    if (id.empty()) {
        return nullptr;
    }
    std::lock_guard<std::recursive_mutex> lock(_modelMutex);
    for (const auto& it : models) {
        if (it.second->GetObjectId() == id) {
            return it.second;
        }
        for (Model* sm : it.second->GetSubModels()) {
            if (sm->GetObjectId() == id) {
                return sm;
            }
        }
    }
    return nullptr;
}

void ModelManager::AssignObjectIds(Model* model, const Model* replaced)
{
    if (model == nullptr) {
        return;
    }
    if (replaced != nullptr && replaced != model && model->GetObjectId().empty()) {
        model->SetObjectId(replaced->GetObjectId());
    }

    // Unique within the model first: the parent and its submodels.
    std::unordered_set<std::string> mine;
    std::string id = model->GetObjectId();
    LayoutObjectId::Claim(id, mine);
    model->SetObjectId(id);
    for (Model* sm : model->GetSubModels()) {
        std::string sid = sm->GetObjectId();
        if (LayoutObjectId::Claim(sid, mine)) {
            sm->SetObjectId(sid);
        }
    }

    // Then against every other record in the file.
    std::unordered_set<std::string> taken;
    for (const auto& it : models) {
        const Model* other = it.second;
        if (other == model || other == replaced || other == nullptr) {
            continue;
        }
        if (mine.count(other->GetObjectId()) != 0) {
            taken.insert(other->GetObjectId());
        }
        for (const Model* sm : other->GetSubModels()) {
            if (mine.count(sm->GetObjectId()) != 0) {
                taken.insert(sm->GetObjectId());
            }
        }
    }
    if (taken.empty()) {
        return;
    }
    std::unordered_set<std::string> used = mine;
    used.insert(taken.begin(), taken.end());
    if (taken.count(model->GetObjectId()) != 0) {
        std::string fresh;
        LayoutObjectId::Claim(fresh, used);
        model->SetObjectId(fresh);
    }
    for (Model* sm : model->GetSubModels()) {
        if (taken.count(sm->GetObjectId()) != 0) {
            std::string fresh;
            LayoutObjectId::Claim(fresh, used);
            sm->SetObjectId(fresh);
        }
    }
}

void ModelManager::ClaimObjectIdsInFileOrder(pugi::xml_node parent, const char* childName, std::unordered_set<std::string>& used)
{
    std::lock_guard<std::recursive_mutex> lock(_modelMutex);
    std::set<Model*> visited;
    for (pugi::xml_node e = parent.child(childName); e; e = e.next_sibling(childName)) {
        auto it = models.find(Trim(e.attribute("name").as_string()));
        if (it == models.end() || !visited.insert(it->second).second) {
            continue;
        }
        Model* m = it->second;
        std::string id = m->GetObjectId();
        if (LayoutObjectId::Claim(id, used)) {
            m->SetObjectId(id);
        }
        for (Model* sm : m->GetSubModels()) {
            std::string sid = sm->GetObjectId();
            if (LayoutObjectId::Claim(sid, used)) {
                sm->SetObjectId(sid);
            }
        }
    }
}

bool ModelManager::Rename(const std::string& oldName, const std::string& newName)
{
    if (LayoutLock::Refuses(_layoutLock, "renaming a model")) {
        return false;
    }
    auto on = Trim(oldName);
    auto nn = Trim(newName);
    Model* model = GetModel(on);
    if (model == nullptr || model->GetDisplayAs() == DisplayAsType::SubModel) {
        return false;
    }
    model->Rename(nn);
    model->name = nn;
    if (dynamic_cast<SubModel*>(model) == nullptr) {
        _renameLog.Record(on, nn, model->GetObjectId());
        std::unique_lock<std::recursive_mutex> lock(_modelMutex);
        bool changed = false;
        std::vector<ModelGroup*> groups;
        for (auto& it2 : models) {
            // Groups are deliberately left to the unlocked pass below:
            // ModelGroup::ModelRenamed resets the group's cache, and that lock
            // must never be taken under _modelMutex (see ModelGroup::cacheLock).
            ModelGroup* mg = dynamic_cast<ModelGroup*>(it2.second);
            if (mg != nullptr) {
                groups.push_back(mg);
            } else {
                changed |= it2.second->ModelRenamed(on, nn);
            }
        }
        models.erase(models.find(on));
        models[nn] = model;
        lock.unlock();

        // go through all the model groups looking for things that might need to be renamed
        for (auto* mg : groups) {
            changed |= mg->ModelRenamed(on, nn);
        }

        // Keep Model Sets coherent with the rename.
        _setManager.OnModelRenamed(on, nn);

        return changed;
    }

    return false;
}

bool ModelManager::RenameSubModel(const std::string& oldName, const std::string& newName)
{
    const auto on = Trim(oldName);
    const auto nn = Trim(newName);
    const size_t slash = on.find('/');
    if (slash == std::string::npos || nn.compare(0, slash + 1, on, 0, slash + 1) != 0) {
        return false;
    }
    return RenameSubModels(on.substr(0, slash), { { { on.substr(slash + 1), nn.substr(slash + 1) } }, {} });
}

bool ModelManager::RenameSubModels(const std::string& model, const ModelEditors::SubModelNameChanges& changes)
{
    if (LayoutLock::Refuses(_layoutLock, "renaming a submodel")) {
        return false;
    }
    if (changes.renamed.empty()) {
        return false;
    }

    bool changed = false;
    const auto names = changes.FullNames(model);
    for (auto& m : *this) {
        changed |= m.second->SubModelsRenamed(names);
    }

    // The submodel's sequence row follows, or its effects stay on a row no
    // submodel has (and the editors drop rows they don't recognise).
    if (_renderContext != nullptr) {
        ElementEdits::RenameSubModelRows(_renderContext->GetSequenceElements(), model, changes);
    }

    return changed;
}

bool ModelManager::RenameInListOnly(const std::string& oldName, const std::string& newName)
{
    auto on = Trim(oldName);
    auto nn = Trim(newName);

    Model* model = GetModel(on);
    if (model == nullptr)
        return false;

    std::lock_guard<std::recursive_mutex> lock(_modelMutex);
    models.erase(models.find(on));
    models[nn] = model;
    return true;
}

bool ModelManager::IsModelOverlapping(const Model* model) const
{
    int32_t start = model->GetFirstChannel(); // model->GetNumberFromChannelString(model->ModelStartChannel);
    int32_t end = start + model->GetChanCount() - 1;
    // int32_t sstart = model->GetFirstChannel() + 1;
    // assert(sstart == start);
    // int32_t send = model->GetLastChannel() + 1;
    // assert(send == end);
    for (const auto& it : *this) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup && it.second->GetName() != model->GetName()) {
            int32_t s = it.second->GetFirstChannel(); // GetNumberFromChannelString(it->second->ModelStartChannel);
            int32_t e = s + it.second->GetChanCount() - 1;
            // int32_t ss = it->second->GetFirstChannel() + 1;
            // assert(ss == s);
            // int32_t se = it->second->GetLastChannel() + 1;
            // assert(se == e);
            if (start <= e && end >= s)
                return true;
        }
    }
    return false;
}

void ModelManager::LoadModels(pugi::xml_node modelNode, int previewW, int previewH)
{
    
    // spdlog::debug("ModelManager loading models.");

    _modelsLoading = true;
    clear();
    previewWidth = previewW;
    previewHeight = previewH;
    FileUtils::BulkLookupScope bulkLookup;
    auto timerStart = std::chrono::steady_clock::now();
    std::vector<pugi::xml_node> modelsToLoad;
    for (pugi::xml_node e = modelNode.first_child(); e; e = e.next_sibling()) {
        if (std::string_view(e.name()) == "model") {
            std::string name = Trim(e.attribute("name").as_string());
            if (!name.empty()) {
                XmlDeserializingModelFactory::MigrateLegacyModelNode(e);
                XmlSerialize::UpgradeLegacyScreenLocationNode(e, previewW, previewH);
                modelsToLoad.push_back(e);
            }
        }
    }
    {
        // Deserializing a model posts work (e.g. ControllerConnection::SetProtocol),
        // but OutputModelManager is main-thread only and the loader runs on workers.
        // Nothing a load posts is a real change; the start-channel work it needs is
        // queued below.
        OutputModelManager* omm = GetOutputModelManager();
        const bool asapWasDisabled = omm == nullptr || omm->IsASAPWorkDisabled();
        if (omm != nullptr) {
            omm->DisableASAPWork(true);
        }
        AutoReleasePool pool;
        parallel_for(0, (int)modelsToLoad.size(), [this, &modelsToLoad, previewW, previewH](int idx) {
            // One unloadable model (e.g. a type this version no longer knows) must not abort
            // the whole show load and leave _modelsLoading set forever.
            try {
                createAndAddModelFromFile(modelsToLoad[idx], previewW, previewH);
            } catch (const std::exception& e) {
                spdlog::error("Model '{}' could not be loaded and was skipped: {}",
                              modelsToLoad[idx].attribute("name").as_string(), e.what());
            }
        });
        if (omm != nullptr) {
            omm->DisableASAPWork(asapWasDisabled);
        }
    }
    // Models load in parallel, so ids are settled afterwards, in file order:
    // the later of two records sharing an id is the one that gets a new one.
    {
        std::unordered_set<std::string> usedIds;
        ClaimObjectIdsInFileOrder(modelNode, "model", usedIds);
    }
    // printf("%d Models loaded in %ldms", (int)modelsToLoad.size(), timer.Time());
    auto timerElapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - timerStart).count();
    spdlog::debug("Models loaded in {}ms", timerElapsed);
    _modelsLoading = false;

    // Check all recorded shadow models actually exist
    for (auto& it : models) {
        if (it.second->GetShadowModelFor() != "") {
            auto m = models.find(it.second->GetShadowModelFor());
            if (m == models.end()) {
                // showing model does not exist
                it.second->SetShadowModelFor("");
            }
        }
    }

    // Must recalculate start channels synchronously after parallel loading.
    // During parallel_for, models with chained start channels (>ModelName:1)
    // cannot resolve correctly because their dependency may not be loaded yet.
    // RecalcStartChannels resolves chains in topological order now that all
    // models are loaded.
    RecalcStartChannels();
    AddASAPWorkIfAny(OutputModelManager::WORK_CALCULATE_START_CHANNELS, "ModelManager::LoadModels");
}

uint32_t ModelManager::GetLastChannel() const
{
    std::lock_guard<std::recursive_mutex> lock(_modelMutex);
    unsigned int max = 0;
    for (const auto& it : models) {
        max = std::max(max, it.second->GetLastChannel());
    }
    return max;
}

void ModelManager::ResetModelGroups() const
{
    ResetModelGroups({});
}

void ModelManager::ResetModelGroups(const ReplacedMembers& replaced) const
{
    // 
    // spdlog::debug("ModelManager resetting groups.");

    // This goes through all the model groups which hold model pointers and ensure their model pointers are correct
    //
    // Only the snapshot is taken under _modelMutex.  A render thread reading a
    // group's cache holds that group's cache lock across the GetModel calls it
    // makes to resolve members, so the one safe order is cache lock then
    // _modelMutex - holding _modelMutex across the ResetModels/RebuildBuffers
    // below (which take the cache lock exclusively) is the inversion, and it
    // deadlocks the whole app against a render in progress.  Rebuilding the
    // list of models is a main thread operation, as is this, so the snapshot
    // stays valid once the lock is dropped.
    std::vector<ModelGroup*> groups;
    {
        std::lock_guard<std::recursive_mutex> lock(_modelMutex);
        for (const auto& it : models) {
            if (it.second != nullptr && it.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
                groups.push_back((ModelGroup*)(it.second));
            }
        }
    }
    for (auto* g : groups) {
        g->ResetModels();
    }

    // A group also caches CLONES of its members' nodes, and every clone carries
    // a raw Model* back to the member it came from.  Callers reach here having
    // just replaced or deleted models, so those clones now name models that are
    // about to be freed - and the pointer, not the node data, is what a render
    // dereferences frames later.  CheckForChanges cannot be the thing that
    // rebuilds them: it only fires when the members' change counts move (a
    // replacement can carry the same count) and it refuses to run off the main
    // thread, which is exactly where the base-show merge does its replacing.
    // Rebuild here instead, where the caller has already made it safe to mutate.
    std::set<ModelGroup*> stale;
    for (auto* g : groups) {
        if (g->NodesStale()) {
            stale.insert(g);
        }
    }
    // A group whose member GROUP was rebuilt clones from that group's nodes, so
    // it is stale too.  Fixpoint rather than one pass: nesting can be deeper.
    for (bool grew = true; grew;) {
        grew = false;
        for (auto* g : groups) {
            if (stale.count(g) != 0) {
                continue;
            }
            for (Model* m : g->Models()) {
                if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup
                    && stale.count((ModelGroup*)m) != 0) {
                    stale.insert(g);
                    grew = true;
                    break;
                }
            }
        }
    }
    // Members before the groups that contain them, so an outer group clones
    // nodes that have already been refreshed.  Marking visited before
    // recursing breaks the cycle two groups naming each other would form.
    std::set<ModelGroup*> done;
    std::function<void(ModelGroup*)> rebuild = [&](ModelGroup* g) {
        if (g == nullptr || stale.count(g) == 0 || !done.insert(g).second) {
            return;
        }
        for (Model* m : g->Models()) {
            if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
                rebuild((ModelGroup*)m);
            }
        }
        if (replaced.empty() || !g->TakeReplacedMembers(replaced)) {
            g->RebuildBuffers();
        }
    };
    for (auto* g : stale) {
        rebuild(g);
    }
}

std::string ModelManager::GetLastModelOnPort(const std::string& controllerName, int port, const std::string& excludeModel, const std::string& protocol) const
{
    std::string last = "";
    unsigned int highestEndChannel = 0;
    std::lock_guard<std::recursive_mutex> lock(_modelMutex);

    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup &&
            it.second->GetControllerName() == controllerName &&
            it.second->GetControllerPort() == port &&
            it.second->GetControllerProtocol() == protocol &&
            it.second->GetLastChannel() > highestEndChannel && it.first != excludeModel) {
            last = it.first;
            highestEndChannel = it.second->GetLastChannel();
        }
    }
    return last;
}

std::string ModelManager::GetLastModelOnPort(const std::string& controllerName, int port, const std::string& excludeModel, const std::string& protocol, int smartReceiver) const
{
    std::string last = "";
    unsigned int highestEndChannel = 0;
    std::lock_guard<std::recursive_mutex> lock(_modelMutex);

    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup &&
            it.second->GetControllerName() == controllerName &&
            it.second->GetControllerPort() == port &&
            it.second->GetControllerProtocol() == protocol &&
            it.second->GetSmartRemote() == smartReceiver &&
            it.second->GetLastChannel() > highestEndChannel && it.first != excludeModel) {
            last = it.first;
            highestEndChannel = it.second->GetLastChannel();
        }
    }
    return last;
}

void ModelManager::ReplaceIPInStartChannels(const std::string& oldIP, const std::string& newIP)
{
    std::lock_guard<std::recursive_mutex> lock(_modelMutex);
    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            if (Contains(it.second->ModelStartChannel, oldIP)) {
                it.second->ReplaceIPInStartChannels(oldIP, newIP);
            }
        }
    }
}

// The entry of `names` that `ref` names, alone or followed by `sep` and more:
// the longest one, as a name in a model file can hold the '/' or ':' that
// also separates the parts of a reference.
static const std::pair<const std::string, std::string>* ImportedNameAtStart(const std::map<std::string, std::string>& names,
                                                                            const std::string& ref, char sep)
{
    const std::pair<const std::string, std::string>* best = nullptr;
    for (const auto& entry : names) {
        const std::string& from = entry.first;
        if (from.empty() || !ref.starts_with(from)) {
            continue;
        }
        if (ref.size() != from.size() && ref[from.size()] != sep) {
            continue;
        }
        if (best == nullptr || from.size() > best->first.size()) {
            best = &entry;
        }
    }
    return best;
}

// "Name" / "Name/Submodel" in a model file, by the names the import gave.
static std::string ImportedMemberName(const std::map<std::string, std::string>& names,
                                      const std::map<std::string, std::map<std::string, std::string>>& subModelNames,
                                      const std::string& ref)
{
    const auto* m = ImportedNameAtStart(names, ref, '/');
    if (m == nullptr) {
        return ref;
    }
    if (ref.size() == m->first.size()) {
        return m->second;
    }
    std::string sub = ref.substr(m->first.size() + 1);
    auto subs = subModelNames.find(m->first);
    if (subs != subModelNames.end()) {
        auto s = subs->second.find(sub);
        if (s != subs->second.end()) {
            sub = s->second;
        }
    }
    return m->second + "/" + sub;
}

void ModelManager::AddModelGroups(pugi::xml_node n, const std::string& mname, const std::map<std::string, std::string>& subModelNames,
                                  bool& merge, bool& ask) {
    // 
    // spdlog::debug("ModelManager adding groups.");

    std::string grpModels = n.attribute("models").as_string();
    if (grpModels.empty())
    {
        return;
    }
    // The file's submodels can have been renamed as they were read; point at
    // them by the names they were given.
    auto subModelName = [&subModelNames](const std::string& fileName) {
        auto it = subModelNames.find(fileName);
        return it == subModelNames.end() ? fileName : it->second;
    };
    {
        static const std::string exported = "EXPORTEDMODEL/";
        std::string renamed;
        for (const auto& it : Split(grpModels, ',', true)) {
            if (!renamed.empty()) renamed += ",";
            if (it.starts_with(exported)) {
                renamed += exported + subModelName(it.substr(exported.size()));
            } else {
                renamed += it;
            }
        }
        grpModels = renamed;
    }

    // Only a group can take the file's group; a model of the same name
    // leaves it to be made under a free name.
    auto isGroup = [this](const std::string& name) {
        auto it = models.find(name);
        return it != models.end() && it->second->GetDisplayAs() == DisplayAsType::ModelGroup;
    };
    // A group already in the layout keeps the name it has, even one a new
    // group couldn't be given, so look for the file's name as it is first.
    const std::string fileGroupName = n.attribute("name").as_string();
    std::string mgname = fileGroupName;
    if (!isGroup(mgname)) {
        const std::string cleaned = Model::SafeModelName(mgname);
        if (isGroup(cleaned)) {
            mgname = cleaned;
        }
    }
    // A group known by the file's name only as an alias takes the file's group.
    bool alias { false };
    if (!isGroup(mgname)) {
        for (const auto& [name, mm] : models) {
            if (mm->GetDisplayAs() == DisplayAsType::ModelGroup) {
                if (mm->IsAlias(mgname, false)) {
                    mgname = name;
                    alias = true;
                    break;
                }
            }
        }
    }

    if (isGroup(mgname)) {
        if (ask && !alias) {
            if (auto* ui = GetUICallbacks()) {
                if (ui->PromptYesNo("Model contains Model Group(s) that Already Exist.\n Would you Like to Add this Model to the Existing Groups?",
                                    "Model Group(s) Already Exists"))
                    merge = true;
            }
            ask = false;
        }
        if (merge || alias) { // merge
            NoteImportedGroupName(fileGroupName, mgname);
            Model* mg = GetModel(mgname);
            if (mg->GetDisplayAs() == DisplayAsType::ModelGroup) {
                ModelGroup* mmg = dynamic_cast<ModelGroup*>(mg);
                bool found = false;
                std::vector<std::string> prevousNames;
                auto oldModelNames = mmg->ModelNames(); // we copy the name list as we are going to be modifying the group while we iterate over these
                for (const auto& it : oldModelNames) {
                    auto mmnmn = mmg->ModelNames();
                    if (Contains(it, "/")) { // only add new SubModel if the name matches an old SubModel name, I don't understand why?
                        auto slashPos = it.find('/');
                        // a member added by an earlier import of this file has
                        // the submodel's name as it is in the file
                        std::string afterSlash = subModelName((slashPos != std::string::npos) ? it.substr(slashPos + 1) : it);
                        std::string mgmn = mname + "/" + afterSlash;
                        std::string em = "EXPORTEDMODEL/" + afterSlash;
                        if (ContainsBetweenCommas(grpModels, em)) {
                            if (std::find(mmnmn.begin(), mmnmn.end(), mgmn) == mmnmn.end() &&
                                std::find(prevousNames.begin(), prevousNames.end(), mgmn) == prevousNames.end() &&
                                !mmg->DirectlyContainsModel(mgmn)) {
                                mmg->AddModel(mgmn);
                                prevousNames.push_back(mgmn);
                                found = true;
                            }
                        } else { // look for zero padded
                            std::string submodel = it.substr(it.find('/') + 1);
                            size_t pos = submodel.find_last_of(' ');
                            std::string num_str;
                            if (pos != std::string::npos) {
                                std::string before_space = submodel.substr(0, pos);
                                size_t num_start = before_space.find_last_of(' ') + 1;
                                if (num_start == 0 || num_start >= before_space.length()) num_start = 0;
                                size_t i = num_start;
                                while (i < before_space.length() && std::isdigit(before_space[i])) {
                                    num_str += before_space[i];
                                    ++i;
                                }
                            }
                            if (num_str.empty()) {
                                size_t i = 0;
                                while (i < submodel.length() && std::isdigit(submodel[i])) {
                                    num_str += submodel[i];
                                    ++i;
                                }
                            }
                            if (!num_str.empty()) {
                                try {
                                    int num = (int)std::strtol(num_str.c_str(), nullptr, 10);
                                    std::string itZeroPad;
                                    if (pos != std::string::npos) {
                                        size_t num_start = submodel.find_last_of(' ', pos - 1) + 1;
                                        if (num_start >= submodel.length()) num_start = 0;
                                        itZeroPad = it.substr(0, it.find('/') + 1) + submodel.substr(0, num_start) +
                                            (num < 10 ? "0" : "") + std::to_string(num);
                                        size_t num_end = num_start + num_str.length();
                                        if (num_end < submodel.length()) {
                                            itZeroPad += submodel.substr(num_end);
                                        }
                                    } else {
                                        itZeroPad = it.substr(0, it.find('/') + 1) +
                                            (num < 10 ? "0" : "") + std::to_string(num);
                                    }
                                    auto zpSlashPos = itZeroPad.find('/');
                                    std::string zpAfterSlash = subModelName((zpSlashPos != std::string::npos) ? itZeroPad.substr(zpSlashPos + 1) : itZeroPad);
                                    std::string mgmn = mname + "/" + zpAfterSlash;
                                    std::string em = "EXPORTEDMODEL/" + zpAfterSlash;
                                    if (ContainsBetweenCommas(grpModels, em) &&
                                        std::find(mmnmn.begin(), mmnmn.end(), mgmn) == mmnmn.end() &&
                                        std::find(prevousNames.begin(), prevousNames.end(), mgmn) == prevousNames.end() &&
                                        !mmg->DirectlyContainsModel(mgmn)) {
                                        mmg->AddModel(mgmn);
                                        prevousNames.push_back(mgmn);
                                        found = true;
                                    }
                                } catch (const std::exception&) {
                                }
                            }
                        }
                    } else {
                        if (ContainsBetweenCommas(grpModels, it) && std::find(mmnmn.begin(), mmnmn.end(), mname) == mmnmn.end() &&
                            std::find(prevousNames.begin(), prevousNames.end(), mname) == prevousNames.end() &&
                            !mmg->DirectlyContainsModel(mname)) {
                            mmg->AddModel(mname);
                            prevousNames.push_back(mname);
                            found = true;
                        }
                    }
                }

                if (!found) {
                    // Add SubModel if not found with keiths way.
                    // I think it makes sense to add the model if the group is in the xmodel file.
                    // Members name the file's models and submodels as the file
                    // does. They are added by the names given so far, and
                    // RemapImportedReferences puts the file's member in place
                    // once every model of the file has its name (a model of a
                    // <models> file read after this one can be the longer
                    // match: "Arch/Right" rather than "Arch" + "Right").
                    const std::map<std::string, std::string> namedSoFar = ImportedNamesByFileName();
                    const auto& newNames = Split(grpModels, ',', true);
                    for (const auto& it : newNames) {
                        auto& mmnmn = mmg->ModelNames();
                        if (Contains(it, "/")) {
                            std::string mgmn = it;
                            auto expPos = mgmn.find("EXPORTEDMODEL");
                            const bool exported = expPos != std::string::npos;
                            if (exported) {
                                mgmn.replace(expPos, 13, mname);
                            } else {
                                mgmn = ImportedMemberName(namedSoFar, _importedSubModelNames, mgmn);
                            }
                            if (std::find(mmnmn.begin(), mmnmn.end(), mgmn) == mmnmn.end() &&
                                std::find(prevousNames.begin(), prevousNames.end(), mgmn) == prevousNames.end() &&
                                !mmg->DirectlyContainsModel(mgmn)) {
                                prevousNames.push_back(mgmn);
                                mmg->AddModel(mgmn);
                                if (!exported) {
                                    _importedGroupMembers.push_back({ mgname, it, mgmn });
                                }
                            }
                        }
                    }
                }
            }
            return;
        }
    }

    // create new groups
    // A new group can't take a name this import gave a model that isn't in the show yet.
    auto groupNameTaken = [this](const std::string& name) { return models.find(name) != models.end() || IsNameGivenByImport(name); };
    const std::string newName = CleanImportedName("Group", fileGroupName, false, groupNameTaken);
    std::string nn = newName;
    int i = 1;
    while (groupNameTaken(nn)) {
        nn = fmt::format("{}_{}", newName, i++);
    }

    // Create a temporary document with a copy of the node and modified attributes
    pugi::xml_document tempDoc;
    tempDoc.append_copy(n);
    pugi::xml_node tempNode = tempDoc.first_child();
    tempNode.attribute("name").set_value(nn);
    // An imported group is a new record of this show.
    LayoutObjectId::StripFromXml(tempNode);

    // Fix model names by replacing EXPORTEDMODEL with the actual model name
    auto modelsList = Split(grpModels, ',', true);
    std::string fixedModels;
    for (auto& it : modelsList) {
        if (!fixedModels.empty()) fixedModels += ",";
        Replace(it, "EXPORTEDMODEL", mname);
        fixedModels += it;
    }
    tempNode.attribute("models").set_value(fixedModels);

    // Use Deserialize to create the ModelGroup
    XmlDeserializingModelFactory factory;
    Model* model = factory.Deserialize(tempNode, const_cast<ModelManager&>(*this), false);
    if (model != nullptr) {
        ModelGroup* mg = dynamic_cast<ModelGroup*>(model);
        if (mg != nullptr) {
            AddModel(mg);
            NoteImportedGroup(nn);
            NoteImportedGroupName(fileGroupName, nn);
        }
    }
}

// The models a model's start channels refer to with >, < or @: its model start channel's, then
// with individual start channels each string's. A submodel's model stands for the submodel. A name
// that is no model or submodel of the show (a deleted one, a group) never gets channels, so waiting
// for it would only hold the model back.
struct StartChannelDeps {
    char startKind = 0; // '>', '<' or '@' when the model start channel refers to another model
    std::string startOn;
    std::vector<std::string> all;
};

static StartChannelDeps GetStartChannelDeps(const Model* m, const std::map<std::string, Model*>& models)
{
    StartChannelDeps d;
    auto refersTo = [&models](const std::string& sc, char& kind) {
        std::string t = Trim(sc);
        kind = t.empty() ? 0 : t[0];
        if (kind != '>' && kind != '<' && kind != '@') {
            kind = 0;
            return std::string();
        }
        std::string on = Trim(t.substr(1, t.find(':') - 1));
        auto it = models.find(on);
        if (it == models.end() && on.find('/') != std::string::npos) {
            // a submodel gets its channels from its model
            it = models.find(Trim(on.substr(0, on.find('/'))));
            if (it != models.end() && it->second->GetSubModel(Trim(on.substr(on.find('/') + 1))) == nullptr) {
                it = models.end();
            }
            if (it != models.end()) {
                on = it->first;
            }
        }
        if (it == models.end() || it->second->GetDisplayAs() == DisplayAsType::ModelGroup) {
            kind = 0;
            return std::string();
        }
        return on;
    };
    char kind = 0;
    std::string on = refersTo(m->ModelStartChannel, kind);
    if (kind != 0) {
        d.startKind = kind;
        d.startOn = on;
        d.all.push_back(on);
    }
    if (m->HasIndividualStartChannels()) {
        // only the strings the model has: an entry left from a higher string count isn't used. String1 places
        // the first string and can differ from the model start channel.
        size_t strings = std::min(m->IndivStartChannelCount(), (size_t)std::max(m->GetNumStrings(), 1));
        for (size_t i = 0; i < strings; ++i) {
            if (i == 0 && Trim(m->GetIndividualStartChannel(0)) == Trim(m->ModelStartChannel)) {
                continue;
            }
            on = refersTo(m->GetIndividualStartChannel(i), kind);
            if (kind != 0 && on != m->GetName()) {
                d.all.push_back(on);
            }
        }
    }
    return d;
}

bool ModelManager::SetPreviewSize(int w, int h)
{
    if (w == previewWidth && h == previewHeight) {
        return false;
    }
    previewWidth = w;
    previewHeight = h;
    bool resized = false;
    std::lock_guard<std::recursive_mutex> lock(_modelMutex);
    for (const auto& it : models) {
        if (it.second == nullptr || it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            continue;
        }
        auto* g = static_cast<ModelGroup*>(it.second);
        g->SetPreviewSize(w, h);
        if (g->GetLayout() == "grid") {
            g->IncrementChangeCount();
            resized = true;
        }
    }
    return resized;
}

void ModelManager::MarkGroupsWithMovedMembers() const
{
    // Not under _modelMutex, as in ResetModelGroups.
    std::vector<ModelGroup*> groups;
    {
        std::lock_guard<std::recursive_mutex> lock(_modelMutex);
        for (const auto& it : models) {
            if (it.second != nullptr && it.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
                groups.push_back((ModelGroup*)(it.second));
            }
        }
    }
    for (auto* g : groups) {
        if (g->MembersMoved()) {
            g->IncrementChangeCount();
        }
    }
}

bool ModelManager::RecalcStartChannels() const
{

    std::unique_lock<std::recursive_mutex> lock(_modelMutex);

    auto swStart = std::chrono::steady_clock::now();
    bool changed = false;
    std::set<std::string> modelsDone;
    std::set<std::string> modelsOnNoController;
    std::map<std::string, StartChannelDeps> deps;

    for (const auto& it : models) {
        it.second->CouldComputeStartChannel = false;
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            deps[it.first] = GetStartChannelDeps(it.second, models);
        }
    }

    // first go through all models whose start channels are not dependent on other models
    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            if (deps[it.first].all.empty()) {
                modelsDone.emplace(it.first);
                auto oldsc = it.second->GetFirstChannel();
                it.second->RecalcChannels();
                if (oldsc != it.second->GetFirstChannel()) {
                    changed = true;
                }
            }
            if (it.second->GetControllerName() == NO_CONTROLLER) {
                modelsOnNoController.emplace(it.first);
            }
        }
    }

    // now go through all undone models that depend on something, each once every model it refers to is done
    bool workDone = false;
    do {
        workDone = false;

        for (const auto& it : models) {
            if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
                const StartChannelDeps& d = deps[it.first];
                if (!d.all.empty() && !it.second->CouldComputeStartChannel) {
                    if (d.startKind == '>' && modelsOnNoController.find(d.startOn) != modelsOnNoController.end()) {
                        modelsOnNoController.emplace(it.first);
                    }

                    bool ready = d.startKind == 0 || modelsOnNoController.find(d.startOn) == modelsOnNoController.end();
                    for (const auto& on : d.all) {
                        ready &= modelsDone.find(on) != modelsDone.end();
                    }
                    if (ready) {
                        modelsDone.emplace(it.first);
                        auto oldsc = it.second->GetFirstChannel();
                        it.second->RecalcChannels();
                        if (oldsc != it.second->GetFirstChannel()) {
                            changed = true;
                        }
                        if (it.second->CouldComputeStartChannel) {
                            workDone = true;
                        }
                    }
                }
            }
        }

    } while (workDone);

    // now process anything unprocessed
    int countInvalid = 0;
    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            if (!deps[it.first].all.empty() && !it.second->CouldComputeStartChannel) {
                modelsDone.emplace(it.first);
                auto oldsc = it.second->GetFirstChannel();
                it.second->RecalcChannels();
                if (oldsc != it.second->GetFirstChannel()) {
                    changed = true;
                }
            }
            if (!it.second->CouldComputeStartChannel) {
                countInvalid++;
            }
        }
    }

    // Icicles, Custom and MultiPoint models saved before their strings were placed at String2..N packed every
    // string from one channel, and String2..N could hold anything. Now that every model's channels are worked out,
    // their start channels are rewritten to where those strings were, and the channels worked out again. A model
    // saved again carries the current version; one that isn't is rewritten the same way at the next load.
    bool migrated = false;
    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup && it.second->IsSavedBeforeIndivStringsPlaced() &&
            it.second->MigratePackedIndivStrings()) {
            spdlog::info("Model '{}' was saved before each string used its own start channel: the start channels now say where its strings were.", it.first);
            migrated = true;
        }
    }
    if (migrated) {
        lock.unlock();
        return RecalcStartChannels() || changed;
    }

    // Released first: ResetModelGroups takes the group cache locks, which must
    // never be taken under _modelMutex (see ModelGroup::cacheLock), and the
    // recursive mutex would otherwise stay held through it from this frame.
    lock.unlock();
    ResetModelGroups();
    MarkGroupsWithMovedMembers();

    // Commenting out as this doesn't need to happen unless we have changes and when we do it is redundant as the only
    // current caller of this method, xLightsMain>>RecalcStartChannels, already adds RELOAD_MODELLIST work if changes exist
    // GetOutputModelManager()->AddASAPWork(OutputModelManager::WORK_RELOAD_MODELLIST, "RecalcStartChannels");

    auto end = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - swStart).count();
    spdlog::debug("RecalcStartChannels takes {}ms.", end);

    if (countInvalid > 0) {
        DisplayStartChannelCalcWarning();
    }
    return changed;
}

void ModelManager::DisplayStartChannelCalcWarning() const
{
    static const size_t MAX_MODELS_LISTED = 15;
    static std::string lastwarn = "";
    std::string msg = "Could not calculate start channels for models:\n";
    std::lock_guard<std::recursive_mutex> lock(_modelMutex);
    size_t count = 0;
    size_t total = 0;
    for (const auto& it : models) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup && !it.second->CouldComputeStartChannel) {
            total++;
            if (count < MAX_MODELS_LISTED) {
                msg += it.second->name + " : " + it.second->ModelStartChannel + "\n";
                count++;
            }
        }
    }
    if (total > MAX_MODELS_LISTED) {
        msg += "... and " + std::to_string(total - MAX_MODELS_LISTED) + " more. See Check Sequence for the full list.\n";
    }

    if (msg != lastwarn) {
        DisplayWarning(msg);
        lastwarn = msg;
    }
}

bool ModelManager::IsValidControllerModelChain(Model* m, std::string& tip) const
{
    std::list<Model*> sameOutput;
    tip = "";
    auto controllerName = m->GetControllerName();
    if (controllerName.empty())
        return true; // we dont check these

    auto port = m->GetControllerPort();
    if (port == 0)
        return true; // we dont check these

    auto chain = m->GetModelChain();
    if (StartsWith(chain, ">")) {
        chain = chain.substr(1);
    }
    auto startModel = m->GetName();
    auto smartRemote = m->GetSmartRemote();
    auto isPixel = m->IsPixelProtocol();

    if (!isPixel) {
        // For DMX outputs then beginning is always ok
        if (chain.empty()) {
            return true;
        }
    }

    for (const auto& it : *this) {
        if (it.first != startModel) {
            if (it.second->GetControllerName() == controllerName && it.second->GetControllerPort() == port && it.second->GetSmartRemote() == smartRemote && it.second->IsPixelProtocol() == isPixel) {
                auto c = it.second->GetModelChain();
                if (StartsWith(c, ">")) {
                    c = c.substr(1);
                }

                // valid if no other model shares my chain
                if (chain == c) {
                    tip = "Model shares chain with " + it.second->GetName();
                    return false; // two models chain this place in the chain
                }
                sameOutput.push_back(it.second);
            }
        }
    }

    // if no other models then chain must be blank
    if (sameOutput.size() == 0) {
        if (!chain.empty())
            tip = "Only model on an output must not chain to anything.";
        return (chain.empty());
    }

    if (chain == "")
        return true; // this model is the beginning

    // valid if i can follow the chain to blank
    int checks = 0;
    std::string current = startModel;
    std::string next = chain;
    while (checks <= (int)sameOutput.size()) {
        bool found = false;
        for (const auto& it : sameOutput) {
            if (it->GetName() == next) {
                next = it->GetModelChain();
                if (StartsWith(next, ">")) {
                    next = next.substr(1);
                }
                if (next.empty())
                    return true; // we found the beginning
                found = true;
                current = it->GetName();
                break;
            }
        }

        if (!found) {
            tip = "Chained to " + next + " but that model is not on this port";
            return false; // chained to non existent model
        }

        checks++;
    }
    tip = "Unable to find the beginning of the model chain on this output ... most likely you have a loop.";
    return false;
}

bool ModelManager::ReworkStartChannel() const
{
    auto work_logger = spdlog::get("work");
    work_logger->debug("        ReworkStartChannel.");

    bool outputsChanged = false;

    for (const auto& it : _outputManager->GetControllers()) {
        auto caps = it->GetControllerCaps();

        std::string serialPrefix;
        if (caps && caps->DMXAfterPixels()) {
            serialPrefix = "zzz";
        }

        std::map<std::string, std::list<Model*>> cmodels;
        std::lock_guard<std::recursive_mutex> lock(_modelMutex);
        for (auto itm : models) {
            if (itm.second->GetControllerName() == it->GetName() &&
                ((itm.second->GetControllerPort() != 0 && itm.second->GetControllerProtocol() != "") ||
                 (caps != nullptr && caps->GetMaxPixelPort() == 0 && caps->GetMaxSerialPort() == 0 && caps->GetMaxLEDPanelMatrixPort() == 0 && caps->GetMaxVirtualMatrixPort() == 0))) // we dont muck with unassigned models or no protocol models
            {
                std::string cc;
                if (IsPixelProtocol(itm.second->GetControllerProtocol())) {
                    cc = fmt::format("{}:{:05d}:{:02d}", itm.second->GetControllerProtocol(), itm.second->GetControllerPort(), itm.second->GetSortableSmartRemote());
                } else {
                    cc = fmt::format("{}{}:{:05d}", serialPrefix, itm.second->GetControllerProtocol(), itm.second->GetControllerPort());
                }
                std::transform(cc.begin(), cc.end(), cc.begin(), ::tolower);
                if (cmodels.find(cc) == cmodels.end()) {
                    std::list<Model*> ml;
                    cmodels[cc] = ml;
                }
                cmodels[cc].push_back(itm.second);
            }
        }

        // first of all fix any weirdness ...
        for (const auto& itcc : cmodels) {
            work_logger->debug("Fixing weirdness on {} - {}", (const char*)it->GetName().c_str(), (const char*)itcc.first.c_str());
            work_logger->debug("    Models at start:");

            // build a list of model names on the port
            std::list<std::string> models;
            for (auto& itmm : itcc.second) {
                work_logger->debug("        {} Chained to '{}'", (const char*)itmm->GetName().c_str(), (const char*)itmm->GetModelChain().c_str());
                models.push_back(itmm->GetName());
            }

             work_logger->debug("    Fixing weirdness:");

            // If a model refers to a chained model not on the port then move it to beginning ... so next step can move it again
            bool beginningFound = false;
            for (const auto& itmm : itcc.second) {
                auto ch = itmm->GetModelChain();
                if (ch.empty() || ch == "Beginning") {
                    beginningFound = true;
                } else {
                    ch = ch.substr(1); // string off leading >
                    if (std::find(models.begin(), models.end(), ch) == models.end()) {
                        work_logger->debug("    Model {} set to beginning because the model it is chained to '{}' does not exist.", (const char*)itmm->GetName().c_str(), (const char*)ch.c_str());
                        itmm->SetModelChain("");
                        beginningFound = true;
                        outputsChanged = true;
                    }
                }
            }

            // If no model is set as beginning ... then just make the first one beginning
            if (!beginningFound) {
                work_logger->debug("    Model {} set to beginning because no other model was.", (const char*)itcc.second.front()->GetName().c_str());
                itcc.second.front()->SetModelChain("");
                outputsChanged = true;
            }

            // Now I would love to give any more than the first model a default to chain to but this is
            // not as easy as it looks ... so for now i am going to leave multiple models at the beginning
            // and let the user sort it out rather than creating loops
        }

         work_logger->debug("    Sorting models:");
        int32_t ch = 1;
        std::list<Model*> allSortedModels;
        for (auto itcc = cmodels.begin(); itcc != cmodels.end(); ++itcc) {
            // order the models
            std::list<Model*> sortedmodels;
            std::string last = "";

            int32_t chstart = ch;

            if (itcc->second.size() > 0 && (itcc->second.front()->IsPixelProtocol() || itcc->second.front()->IsVirtualMatrixProtocol())) {
                while ((*itcc).second.size() > 0) {
                    bool pushed = false;
                    for (auto itms = itcc->second.begin(); itms != itcc->second.end(); ++itms) {
                        if ((((*itms)->GetModelChain() == "Beginning" || (*itms)->GetModelChain() == "") && last == "") ||
                            (*itms)->GetModelChain() == last ||
                            (*itms)->GetModelChain() == ">" + last) {
                            sortedmodels.push_back(*itms);
                            pushed = true;
                            last = (*itms)->GetName();
                            itcc->second.erase(itms);
                            break;
                        }
                    }

                    if (!pushed && (*itcc).second.size() > 0) {
                        // chain is broken ... so just put the rest in in the original order
                        // assert(false);
                        work_logger->error("    Model chain is broken so just stuffing the remaining {} models in in their original order.", (*itcc).second.size());
                        while ((*itcc).second.size() > 0) {
                            sortedmodels.push_back(itcc->second.front());
                            itcc->second.pop_front();
                        }
                    }
                }
            } else if (itcc->second.front()->IsLEDPanelMatrixProtocol()) {
                while ((*itcc).second.size() > 0) {
                    sortedmodels.push_back((*itcc).second.front());
                    (*itcc).second.pop_front();
                }
            } else {
                // dmx protocols work differently ... they can be chained or by specified dmx channel
                // A LOR Enhanced port numbers its channels by unit ID, so they run well past 512.
                int maxdmx = 512;
                for (const auto* m : itcc->second) {
                    maxdmx = std::max(maxdmx, m->GetControllerDMXChannel());
                }
                int dmx = 1;
                while ((*itcc).second.size() > 0 && dmx <= maxdmx) {
                    for (auto itms = itcc->second.begin(); itms != itcc->second.end(); ++itms) {
                        if (((*itms)->GetModelChain() == "Beginning" || (*itms)->GetModelChain() == "") && (*itms)->GetControllerDMXChannel() == dmx) {
                            sortedmodels.push_back(*itms);
                            last = (*itms)->GetName();
                            itcc->second.erase(itms);
                            break;
                        } else if (last != "" && ((*itms)->GetModelChain() == last || (*itms)->GetModelChain() == ">" + last)) {
                            sortedmodels.push_back(*itms);
                            last = (*itms)->GetName();
                            itcc->second.erase(itms);
                            break;
                        }
                    }
                    dmx++;
                }

                if ((*itcc).second.size() > 0) {
                    // models left over so stuff them on the end
                    work_logger->error("    DMX Model chain is broken or there are duplicate models so just stuffing the remaining {} models in in their original order.", (*itcc).second.size());
                    while ((*itcc).second.size() > 0) {
                        sortedmodels.push_back(itcc->second.front());
                        itcc->second.pop_front();
                    }
                }
            }

            for (auto itm : sortedmodels) {
                std::string sc = "";
                if (itm->IsPixelProtocol() || itm->IsVirtualMatrixProtocol()) {
                    if (itm->GetModelChain() == last ||
                        itm->GetModelChain() == ">" + last ||
                        ((itm->GetModelChain() == "Beginning" || itm->GetModelChain() == "") && last == "")) {
                        std::string osc = itm->ModelStartChannel;
                        sc = "!" + it->GetName() + ":" + std::to_string(ch);
                        itm->SetStartChannel(sc);
                        itm->ClearIndividualStartChannels();
                        last = itm->GetName();
                        ch += itm->GetChanCount();
                        if (osc != itm->ModelStartChannel) {
                            outputsChanged = true;
                        }
                    } else {
                        std::string osc = itm->ModelStartChannel;
                        sc = "!" + it->GetName() + ":" + std::to_string(chstart);
                        itm->SetStartChannel(sc);
                        itm->ClearIndividualStartChannels();
                        last = itm->GetName();
                        ch = std::max(ch, (int32_t)(chstart + itm->GetChanCount()));
                        if (osc != itm->ModelStartChannel) {
                            outputsChanged = true;
                        }
                    }
                } else if (itm->IsLEDPanelMatrixProtocol()) {
                    // This code only allows one model on a LED Matrix panel ... and I am not sure this is a valid limitation
                    // so if this is a chained model ... move it off the controller
                    if (itm->GetModelChain() != "Beginning" && itm->GetModelChain() != "") {
                        itm->SetControllerName(NO_CONTROLLER);

                        // because we have now moved a model off a controller we really need to do this all again
                        AddASAPWorkIfAny(OutputModelManager::WORK_MODELS_REWORK_STARTCHANNELS, "ReworkStartChannel");

                        spdlog::warn("Attempt to place a second model {} on led panel port when only one is allowed. Only the first model has been retained. The others have been removed.", (const char*)itm->GetName().c_str());

                    } else {
                        std::string osc = itm->ModelStartChannel;
                        sc = "!" + it->GetName() + ":" + std::to_string(chstart);
                        itm->SetStartChannel(sc);
                        itm->ClearIndividualStartChannels();
                        last = itm->GetName();
                        ch = std::max(ch, (int32_t)(chstart + itm->GetChanCount()));
                        if (osc != itm->ModelStartChannel) {
                            outputsChanged = true;
                        }
                    }
                } else {
                    // Handle controllers that must start serial outputs on a new universe and the first model is not DMX port 1
                    // This relies on serial ports being added first to any controller channels
                    if (itm == sortedmodels.front()) {
                        if ((it->GetProtocol() == OUTPUT_E131 || it->GetProtocol() == OUTPUT_ARTNET) && caps && caps->NeedsFullUniverseForDMX()) {
                            ch += itm->GetControllerDMXChannel() - 1;
                        }
                    }

                    // when chained the use next channel
                    if (last != "" && itm->GetControllerDMXChannel() == 0 &&
                        (itm->GetModelChain() == last ||
                         itm->GetModelChain() == ">" + last)) {
                        auto osc = itm->ModelStartChannel;
                        sc = "!" + it->GetName() + ":" + std::to_string(ch);
                        itm->SetStartChannel(sc);
                        itm->ClearIndividualStartChannels();
                        last = itm->GetName();
                        ch += itm->GetSerialChannelSpan(ch - chstart + 1);
                        if (osc != itm->ModelStartChannel) {
                            outputsChanged = true;
                        }
                    } else {
                        // when not chained use dmx channel
                        uint32_t msc = chstart + itm->GetControllerDMXChannel() - 1;
                        std::string osc = itm->ModelStartChannel;
                        sc = "!" + it->GetName() + ":" + std::to_string(msc);
                        itm->SetStartChannel(sc);
                        itm->ClearIndividualStartChannels();
                        last = itm->GetName();
                        ch = std::max(ch, (int32_t)msc + (int32_t)itm->GetSerialChannelSpan(itm->GetControllerDMXChannel()));
                        if (osc != itm->ModelStartChannel) {
                            outputsChanged = true;
                        }
                    }

                    // Handle controllers that must start serial outputs on a new universe last model does not consume the full universe
                    if ((it->GetProtocol() == OUTPUT_E131 || it->GetProtocol() == OUTPUT_ARTNET) && caps && caps->NeedsFullUniverseForDMX()) {
                        if (itm == sortedmodels.back()) {
                            int unisize = it->GetFirstOutput()->GetChannels();
                            if ((ch - 1) % unisize != 0) {
                                ch += unisize - ((ch - 1) % unisize);
                            }
                        }
                    }
                }

                 work_logger->debug("    Model {} on port {} chained to {} start channel {}.",
                                  (const char*)itm->GetName().c_str(),
                                  itm->GetControllerPort(),
                                  (const char*)itm->GetModelChain().c_str(),
                                  (const char*)sc.c_str());
            }

            allSortedModels.splice(allSortedModels.end(), sortedmodels);
        }

        if (it->IsAutoSize()) {
            auto eth = dynamic_cast<const ControllerEthernet*>(it);
            if (it->GetChannels() != std::max((int32_t)1, (int32_t)ch - 1) || (eth != nullptr && eth->SupportsUniversePerString())) {
                work_logger->debug("    Resizing output to {} channels.", std::max((int32_t)1, (int32_t)ch - 1));

                auto oldC = it->GetChannels();
                // Set channel size won't always change the number of channels for some protocols
                it->SetChannelSize(std::max((int32_t)1, (int32_t)ch - 1), allSortedModels);
                if (it->GetChannels() != oldC || (eth != nullptr && eth->IsUniversePerString())) {
                    _outputManager->SomethingChanged();

                    if (it->GetChannels() != oldC || (eth != nullptr && eth->IsUniversePerString() && _renderContext != nullptr && _renderContext->IsSequencerInitialized())) {
                        AddASAPWorkIfAny(OutputModelManager::WORK_NETWORK_CHANGE, "ReworkStartChannel");
                    }
                    AddASAPWorkIfAny(OutputModelManager::WORK_NETWORK_CHANNELSCHANGE, "ReworkStartChannel");
                    AddASAPWorkIfAny(OutputModelManager::WORK_UPDATE_NETWORK_LIST, "ReworkStartChannel");
                    AddASAPWorkIfAny(OutputModelManager::WORK_SAVE_NETWORKS, "ReworkStartChannel");
                    AddASAPWorkIfAny(OutputModelManager::WORK_RESEND_CONTROLLER_CONFIG, "ReworkStartChannel");
                }
            }
        }
    }

    // now we want to deal with any models specified as being on "No Controller"
    // first we need to work out the last used channel by all controllers and models other than those on No Controller
    uint32_t lastChannel = 0;
    for (const auto& it : _outputManager->GetControllers()) {
        lastChannel = std::max(lastChannel, (uint32_t)it->GetEndChannel());
    }

    std::list<std::string> modelsToSet;
    {
        std::lock_guard<std::recursive_mutex> lock(_modelMutex);
        std::map<std::string, bool> known;
        std::unordered_set<std::string> walking;
        for (auto itm : models) {
            if (ModelHasNoDependencyOnNoController(itm.second, known, walking) || itm.second->GetControllerName() == NO_CONTROLLER) {
                if (itm.second->GetControllerName() != NO_CONTROLLER) {
                    lastChannel = std::max(lastChannel, itm.second->GetLastChannel() + 1);
                } else {
                    modelsToSet.push_back(itm.first);
                }
            }
        }
    }

    // now we need to go through the models in a deterministic order and assign them ... so we sort them first
    modelsToSet.sort();
    for (const auto& it : modelsToSet) {
        Model* m = GetModel(it);
        auto osc = m->ModelStartChannel;
        std::string newSC = std::to_string(lastChannel + 1);
        if (newSC != m->ModelStartChannel) {
            // Directly set ModelStartChannel and update internal state without triggering
            // WORK_CALCULATE_START_CHANNELS. ReworkStartChannel is the authoritative source
            // for No Controller model start channels, so the round-trip through
            // RecalcStartChannels is unnecessary and can cause an infinite loop when
            // lastChannel shifts between iterations due to other models' ActChan updates.
            m->ModelStartChannel = newSC;
            m->IncrementChangeCount();
        }
        m->ClearIndividualStartChannels();
        m->RecalcChannels();
        lastChannel += m->GetChanCount();
        if (osc != m->ModelStartChannel) {
            outputsChanged = true;
        }
    }

    MarkGroupsWithMovedMembers();

    return outputsChanged;
}

// known caches each model's answer for the pass, so a model many strings refer to
// is walked once. walking holds the models on the current walk; meeting one again
// is a reference loop, which counts as a dependency (as does any model reaching it).
bool ModelManager::ModelHasNoDependencyOnNoController(Model* m, std::map<std::string, bool>& known, std::unordered_set<std::string>& walking) const
{
    const std::string name = m->GetName();
    if (auto it = known.find(name); it != known.end())
        return it->second;
    if (!walking.insert(name).second)
        return false;

    // A string start channel counts too: if one sits relative to a No Controller
    // model, counting this model's channels would place that model after itself,
    // pushing it further out on every pass.
    auto dependsOnNoController = [&](const std::string& start) {
        std::string sc = Trim(start);
        // The same prefixes Model::GetNumberFromChannelString resolves.
        if (sc.empty() || (sc[0] != '>' && sc[0] != '@' && sc[0] != '<'))
            return false;
        Model* mm = GetModel(BeforeFirst(sc.substr(1), ':'));
        if (mm == nullptr)
            return false;
        // A submodel's channels are its parent's, and it carries no controller of its own.
        if (mm->GetDisplayAs() == DisplayAsType::SubModel)
            mm = static_cast<SubModel*>(mm)->GetParent();
        // A string placed on its own model follows the main start channel, checked separately.
        if (mm == m)
            return false;
        if (mm->GetControllerName() == NO_CONTROLLER)
            return true;
        return !ModelHasNoDependencyOnNoController(mm, known, walking);
    };

    bool independent = m->CouldComputeStartChannel && !dependsOnNoController(m->ModelStartChannel);
    if (independent && m->HasIndividualStartChannels()) {
        for (size_t i = 0; i < m->IndivStartChannelCount(); ++i) {
            if (dependsOnNoController(m->GetIndividualStartChannel(i))) {
                independent = false;
                break;
            }
        }
    }

    walking.erase(name);
    known[name] = independent;
    return independent;
}

bool ModelManager::LoadGroups(pugi::xml_node groupNode, int previewW, int previewH)
{
    // 
    // spdlog::debug("ModelManager loading groups.");
    bool changed = false;
    std::list<pugi::xml_node> toBeDone;
    std::set<std::string> allModels;
    XmlDeserializingModelFactory factory;

    // The factory builds each group with these.
    previewWidth = previewW;
    previewHeight = previewH;

    // _modelMutex is only taken around the map itself.  Deserialize and
    // RebuildBuffers take the group cache locks, which must never be taken
    // under _modelMutex (see ModelGroup::cacheLock for the order).  Loading
    // groups is a main thread operation, so nothing else is adding models.
    //
    // Returns false when the record gave no group and nothing else has its name either, so nothing can contain it.
    auto load = [&](pugi::xml_node node) {
        const std::string name = Trim(node.attribute("name").as_string());
        Model* model = nullptr;
        // As in LoadModels, one bad record must not end the whole show load.
        try {
            model = factory.Deserialize(node, *this, false);
        } catch (const std::exception& e) {
            spdlog::error("Model group '{}' could not be loaded and was skipped: {}", name, e.what());
        }
        // The factory goes by DisplayAs first, so a damaged modelGroup record can come back as another model.
        if (model != nullptr && model->GetDisplayAs() != DisplayAsType::ModelGroup) {
            spdlog::error("Model group '{}' could not be loaded and was skipped: it is not a group.", name);
            delete model;
            model = nullptr;
        }
        if (model == nullptr) {
            return GetModel(name) != nullptr;
        }
        // The desktop asks what to do about these before it gets here.
        const Model* existing = GetModel(model->GetName());
        if (existing != nullptr && existing->GetDisplayAs() != DisplayAsType::ModelGroup) {
            DisplayWarning("Model group " + name + " has the same name as a model, so it was not loaded. Rename one of them.");
            delete model;
            return true;
        }
        std::lock_guard<std::recursive_mutex> lock(_modelMutex);
        models[model->name] = model;
        return true;
    };

    // do all the models without embedded groups first or where the model order means everything exists
    for (pugi::xml_node e = groupNode.first_child(); e; e = e.next_sibling()) {
        if (std::string_view(e.name()) == "modelGroup") {
            std::string name = e.attribute("name").as_string();
            if (!name.empty()) {
                allModels.insert(name);
                if (ModelGroup::AllModelsExist(e, *this)) {
                    if (!load(e)) {
                        allModels.erase(name);
                    }
                } else {
                    toBeDone.push_back(e);
                }
            }
        }
    }

    // add in models and SubModels
    {
        std::lock_guard<std::recursive_mutex> lock(_modelMutex);
        for (const auto& it : models) {
            allModels.insert(it.second->GetName());
            for (auto it2 : it.second->GetSubModels()) {
                allModels.insert(it2->GetFullName());
            }
        }
    }

    // remove any totally non existent models from model groups
    // this stops some end conditions which cant be resolved
    for (const auto& it : toBeDone) {
        changed |= ModelGroup::RemoveNonExistentModels(it, allModels);
    }

    // try up to however many models we have left
    auto loadReady = [&]() {
        int maxIter = toBeDone.size();
        while (maxIter > 0 && toBeDone.size() > 0) {
            maxIter--;
            std::list<pugi::xml_node> processing(toBeDone);
            toBeDone.clear();
            bool failed = false;
            for (const auto& it : processing) {
                if (ModelGroup::AllModelsExist(it, *this)) {
                    if (!load(it)) {
                        allModels.erase(it.attribute("name").as_string());
                        failed = true;
                    }
                } else {
                    toBeDone.push_back(it);
                }
            }
            if (failed) {
                // or the groups containing it would never be ready
                for (const auto& it : toBeDone) {
                    changed |= ModelGroup::RemoveNonExistentModels(it, allModels);
                }
            }
        }
    };
    loadReady();

    // Anything left in toBeDone is in a loop of groups containing each other.  Every walk
    // over group members (ResetModels, Get*Channel, node building) recurses forever on a
    // loop, so drop each member group that leads back to the group naming it.  Removing
    // that edge as each group is visited leaves the remaining membership acyclic.
    if (!toBeDone.empty()) {
        std::map<std::string, std::vector<std::string>> members;
        for (const auto& it : toBeDone) {
            Split(it.attribute("models").as_string(), ',', members[it.attribute("name").as_string()], true);
        }
        std::function<bool(const std::string&, const std::string&, std::set<std::string>&)> reaches =
            [&](const std::string& from, const std::string& target, std::set<std::string>& visited) {
                if (from == target) return true;
                auto m = members.find(from);
                if (m == members.end() || !visited.insert(from).second) return false;
                for (const auto& n : m->second) {
                    if (reaches(n, target, visited)) return true;
                }
                return false;
            };
        for (auto& it : toBeDone) {
            std::string name = it.attribute("name").as_string();
            std::vector<std::string> kept;
            std::string removed;
            for (const auto& m : members[name]) {
                std::set<std::string> visited;
                if (members.count(m) != 0 && reaches(m, name, visited)) {
                    if (!removed.empty()) removed += ", ";
                    removed += m;
                } else {
                    kept.push_back(m);
                }
            }
            if (!removed.empty()) {
                members[name] = kept;
                it.remove_attribute("models");
                it.append_attribute("models") = Join(kept, ",");
                changed = true;
                DisplayWarning("Model group " + name + " and " + removed + " contain each other, which is not allowed. " +
                               removed + " has been removed from " + name + ".");
            }
        }
        loadReady();
        for (const auto& it : toBeDone) {
            spdlog::error("Model group {} could not be loaded.", it.attribute("name").as_string());
        }
    }

    // Groups share the id space of the models and submodels already loaded.
    {
        std::unordered_set<std::string> usedIds;
        {
            std::lock_guard<std::recursive_mutex> lock(_modelMutex);
            for (const auto& it : models) {
                if (it.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
                    continue;
                }
                usedIds.insert(it.second->GetObjectId());
                for (const Model* sm : it.second->GetSubModels()) {
                    usedIds.insert(sm->GetObjectId());
                }
            }
        }
        usedIds.erase(std::string());
        ClaimObjectIdsInFileOrder(groupNode, "modelGroup", usedIds);
    }

    return changed;
}

bool ModelManager::RenameController(const std::string& oldName, const std::string& newName)
{
    bool changed = false;

    for (auto& it : *this) {
        changed |= it.second->RenameController(oldName, newName);
    }

    return changed;
}

bool ModelManager::DeleteController(const std::string& name)
{
    bool changed = false;

    for (auto& it : *this) {
        changed |= it.second->DeleteController(name);
    }

    return changed;
}

// generate the next similar model name to the candidateName we are given
void ModelManager::RemapMotionParents(const std::map<std::string, std::string>& renames) {
    for (const auto& [from, to] : renames) {
        Model* m = GetModel(to);
        if (m == nullptr) {
            continue;
        }
        auto it = renames.find(m->GetMotionParent());
        if (it != renames.end() && it->second != m->GetMotionParent()) {
            m->SetMotionParent(it->second, m->GetMotionParentPart());
            m->IncrementChangeCount();
        }
    }
}

std::string ModelManager::GenerateModelName(const std::string& candidateName,
                                            const std::function<bool(const std::string&)>& alsoTaken) const
{
    lastGeneratedModelName = GenerateObjectName(candidateName, alsoTaken);
    return GetLastGeneratedModelName();
}

std::string ModelManager::CleanImportedName(const std::string& kind, const std::string& name, bool allowAt,
                                            const std::function<bool(const std::string&)>& taken) const
{
    // Surrounding spaces are trimmed quietly; only removed characters, or a
    // name that was never there, are worth telling the user about.
    const std::string trimmed = Trim(name);
    std::string clean = Model::SafeModelName(trimmed, allowAt);
    if (clean == trimmed && !clean.empty()) {
        return clean;
    }
    if (clean.empty()) {
        clean = kind;
    }
    if (taken && taken(clean)) {
        std::string base = clean;
        for (int i = 2; taken(clean); ++i) {
            clean = base + "-" + std::to_string(i);
        }
    }
    // A model file can be read more than once for one import (shadow models
    // are); list each change once.
    const ImportedNameChange change{ kind, trimmed, clean };
    if (std::none_of(_importedNameChanges.begin(), _importedNameChanges.end(), [&change](const ImportedNameChange& c) {
            return c.kind == change.kind && c.from == change.from && c.to == change.to;
        })) {
        _importedNameChanges.push_back(change);
    }
    return clean;
}

void ModelManager::ClearImportRecord()
{
    _importedNameChanges.clear();
    _importedModelNames.clear();
    _importedSubModelNames.clear();
    _importedGroups.clear();
    _importedGroupNames.clear();
    _importedGroupMembers.clear();
}

std::string ModelManager::NameImportedModel(pugi::xml_node node, const std::string& fileName, const std::set<std::string>& namesInFile)
{
    // A model can be read twice (shadow and associated models are), and the
    // model read the first time is never added.
    for (const auto& given : _importedModelNames) {
        if (node && given.node == node && given.fileName == fileName && GetModel(given.name) == nullptr) {
            return given.name;
        }
    }
    const std::string trimmed = Trim(fileName);
    auto taken = [&](const std::string& n) {
        if (GetModel(n) != nullptr) {
            return true;
        }
        if (n != trimmed && namesInFile.count(n) > 0) {
            return true;
        }
        return IsNameGivenByImport(n);
    };
    const std::string name = GenerateModelName(CleanImportedName("Model", trimmed, false, taken), taken);
    _importedModelNames.push_back({ node, fileName, name });
    return name;
}

std::map<std::string, std::string> ModelManager::ImportedNamesByFileName() const
{
    std::map<std::string, std::string> names;
    for (const auto& given : _importedModelNames) {
        // A reference names a model by its trimmed name, as a layout load
        // trims it.
        const std::string fileName = Trim(given.fileName);
        if (!fileName.empty()) {
            names.emplace(fileName, given.name);
        }
    }
    return names;
}

bool ModelManager::IsNameGivenByImport(const std::string& name) const
{
    for (const auto& given : _importedModelNames) {
        if (given.name == name) {
            return true;
        }
    }
    return false;
}

void ModelManager::NoteImportedSubModelNames(const std::string& fileModelName, const std::map<std::string, std::string>& names)
{
    _importedSubModelNames.emplace(Trim(fileModelName), names);
}

void ModelManager::NoteImportedGroup(const std::string& name)
{
    _importedGroups.push_back(name);
}

void ModelManager::NoteImportedGroupName(const std::string& fileGroupName, const std::string& name)
{
    const std::string fileName = Trim(fileGroupName);
    if (!fileName.empty()) {
        _importedGroupNames.emplace(fileName, name);
    }
}

std::vector<std::string> ModelManager::RemapImportedReferences(const std::map<std::string, std::string>& finalNames)
{
    std::map<std::string, std::string> names = ImportedNamesByFileName();
    std::set<std::string> imported;
    for (const auto& given : _importedModelNames) {
        imported.insert(given.name);
    }
    for (const auto& [from, to] : finalNames) {
        imported.insert(to);
        names[Trim(from)] = to;
    }
    // A model with no name in the file is named by nothing that refers to it,
    // and an empty reference means "none", not that model.
    names.erase("");
    std::map<std::string, std::map<std::string, std::string>> subModelNames = std::move(_importedSubModelNames);
    std::vector<std::string> groups = std::move(_importedGroups);
    std::map<std::string, std::string> groupNames = std::move(_importedGroupNames);
    std::vector<ImportedGroupMember> groupMembers = std::move(_importedGroupMembers);
    _importedModelNames.clear();
    _importedSubModelNames.clear();
    _importedGroups.clear();
    _importedGroupNames.clear();
    _importedGroupMembers.clear();

    // ">Name:1" / "@Name:1"
    auto startChannel = [&names](const std::string& sc) {
        if (sc.size() < 2 || (sc[0] != '>' && sc[0] != '@')) {
            return sc;
        }
        const std::string ref = sc.substr(1);
        const auto* m = ImportedNameAtStart(names, ref, ':');
        if (m == nullptr) {
            return sc;
        }
        return sc.substr(0, 1) + m->second + ref.substr(m->first.size());
    };
    // "Name" / "Name/Submodel", or another of the file's groups: a group name
    // can hold a '/' ("Arch/All"), so it is matched whole before a model's
    // submodel is looked for.
    auto member = [&names, &subModelNames, &groupNames](const std::string& ref) {
        if (!names.contains(ref)) {
            if (auto g = groupNames.find(ref); g != groupNames.end()) {
                return g->second;
            }
        }
        return ImportedMemberName(names, subModelNames, ref);
    };

    std::vector<std::string> changed;
    for (const auto& name : imported) {
        Model* m = GetModel(name);
        if (m == nullptr || m->GetDisplayAs() == DisplayAsType::ModelGroup) {
            continue;
        }
        bool modelChanged = false;
        const std::string sc = startChannel(m->GetModelStartChannel());
        if (sc != m->GetModelStartChannel()) {
            m->SetStartChannel(sc);
            modelChanged = true;
        }
        for (size_t i = 0; i < m->IndivStartChannelCount(); ++i) {
            const std::string isc = startChannel(m->GetIndividualStartChannel(i));
            if (isc != m->GetIndividualStartChannel(i)) {
                m->SetIndividualStartChannel((int)i, isc);
                modelChanged = true;
            }
        }
        const std::string chain = m->GetModelChain();
        if (chain.size() > 1 && chain[0] == '>') {
            auto it = names.find(chain.substr(1));
            if (it != names.end() && it->second != chain.substr(1)) {
                m->SetModelChain(">" + it->second);
                modelChanged = true;
            }
        }
        if (auto it = names.find(m->GetMotionParent()); it != names.end() && it->second != m->GetMotionParent()) {
            m->SetMotionParent(it->second, m->GetMotionParentPart());
            modelChanged = true;
        }
        if (auto it = names.find(m->GetShadowModelFor()); it != names.end() && it->second != m->GetShadowModelFor()) {
            m->SetShadowModelFor(it->second, false);
            modelChanged = true;
        }
        if (modelChanged) {
            m->IncrementChangeCount();
            changed.push_back(name);
        }
    }

    for (const auto& name : groups) {
        auto* g = dynamic_cast<ModelGroup*>(GetModel(name));
        if (g == nullptr) {
            continue;
        }
        const std::vector<std::string> members(g->ModelNames().begin(), g->ModelNames().end());
        // A member a later model of the file merged in under its given name
        // is the same member as the file's name for it.
        std::vector<std::string> remapped;
        for (const auto& it : members) {
            std::string to = member(it);
            if (std::find(remapped.begin(), remapped.end(), to) == remapped.end()) {
                remapped.push_back(std::move(to));
            }
        }
        if (remapped != members) {
            g->SetModels(remapped);
            g->IncrementChangeCount();
            changed.push_back(name);
        }
    }

    // Only the members a merge added; the rest of a layout group is the show's.
    for (const auto& [name, inFile, added] : groupMembers) {
        auto* g = dynamic_cast<ModelGroup*>(GetModel(name));
        if (g == nullptr) {
            continue;
        }
        const std::string to = member(inFile);
        if (to == added) {
            continue;
        }
        std::vector<std::string> members(g->ModelNames().begin(), g->ModelNames().end());
        auto it = std::find(members.begin(), members.end(), added);
        if (it == members.end()) {
            continue;
        }
        if (std::find(members.begin(), members.end(), to) != members.end()) {
            members.erase(it);
        } else {
            *it = to;
        }
        g->SetModels(members);
        g->IncrementChangeCount();
        if (std::find(changed.begin(), changed.end(), name) == changed.end()) {
            changed.push_back(name);
        }
    }
    return changed;
}

std::string ModelManager::ImportedNameChangesMessage() const
{
    if (_importedNameChanges.empty()) {
        return "";
    }
    constexpr size_t kMaxListed = 20;
    std::string msg = "Some names in the imported model file were empty or had characters xLights doesn't "
                      "allow in names (such as / , : @), and were changed:\n";
    for (size_t i = 0; i < _importedNameChanges.size() && i < kMaxListed; ++i) {
        const auto& c = _importedNameChanges[i];
        msg += "\n" + c.kind + " '" + c.from + "' is now '" + c.to + "'";
    }
    if (_importedNameChanges.size() > kMaxListed) {
        msg += "\n... and " + std::to_string(_importedNameChanges.size() - kMaxListed) + " more";
    }
    return msg;
}

Model* ModelManager::CreateDefaultModel(const std::string& type, const std::string& startChannel) const
{
    Model* model;

    std::string protocol = "ws2811";

    if (type == "Star") {
        auto* m = new StarModel(*this);
        m->SetNumStarStrings(1);
        m->SetStarNodesPerString(50);
        m->SetStarPoints(5);
        m->SetStarStartLocation("Bottom Ctr-CW");
        model = m;
    } else if (type == "Arches") {
        auto* m = new ArchesModel(*this);
        m->SetNumArches(1);
        m->SetNodesPerArch(50);
        m->SetLightsPerNode(1);
        model = m;
    } else if (type == "Candy Canes") {
        auto* m = new CandyCaneModel(*this);
        m->SetNumCanes(3);
        m->SetNodesPerCane(18);
        m->SetLightsPerNode(1);
        model = m;
    } else if (type == "Channel Block") {
        auto* m = new ChannelBlockModel(*this);
        m->SetNumChannels(16);
        protocol = xlEMPTY_STRING;
        m->SetStringType("Single Color White");
        m->SetPixelSize(12);
        model = m;
    } else if (type == "Circle") {
        auto* m = new CircleModel(*this);
        m->SetNumCircleStrings(1);
        m->SetCircleNodesPerString(50);
        m->SetInsideOut(false);
        model = m;
    } else if (type == "DmxMovingHead") {
        auto* m = new DmxMovingHead(*this);
        protocol = xlEMPTY_STRING;
        m->SetDmxChannelCount(8);
        m->SetDmxStyle("Moving Head Top");
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxFountain") {
        auto* m = new DmxFountain(*this);
        protocol = xlEMPTY_STRING;
        m->SetNumHeads(5);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxColdSpark") {
        auto* m = new DmxColdSpark(*this);
        protocol = xlEMPTY_STRING;
        m->SetNumHeads(2);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxFlame") {
        auto* m = new DmxFlame(*this);
        protocol = xlEMPTY_STRING;
        m->SetNumHeads(2);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxCO2") {
        auto* m = new DmxCO2(*this);
        protocol = xlEMPTY_STRING;
        m->SetNumHeads(2);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxSmoke") {
        auto* m = new DmxSmoke(*this);
        protocol = xlEMPTY_STRING;
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxSnow") {
        auto* m = new DmxSnow(*this);
        protocol = xlEMPTY_STRING;
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxBubble") {
        auto* m = new DmxBubble(*this);
        protocol = xlEMPTY_STRING;
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxLightBar" || type == "DmxBlinder" || type == "DmxStrobeBar" || type == "DmxMovingBar") {
        // One model type; the Add menus offer it set up as the usual fixtures.
        auto* m = new DmxLightBar(*this);
        protocol = xlEMPTY_STRING;
        m->SetChannelsBefore("DS");
        if (type == "DmxBlinder") {
            m->SetColumns(2);
            m->SetRows(2);
            m->SetCellChannels("W");
        } else if (type == "DmxStrobeBar") {
            m->SetColumns(8);
            m->SetCellChannels("W");
        } else if (type == "DmxMovingBar") {
            // a tilting pixel bar: 16 bit tilt, dimmer and strobe, RGBW cells
            m->SetColumns(8);
            m->SetCellChannels("RGBW");
            m->SetChannelsBefore("TFDS");
            m->SetTiltRange(180);
            m->SetTiltTravelMs(1500);
        } else {
            m->SetColumns(8);
            m->SetCellChannels("RGB");
        }
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxGeneral") {
        auto* m = new DmxGeneral(*this);
        protocol = xlEMPTY_STRING;
        m->SetDmxChannelCount(8);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxMovingHeadAdv") {
        auto* m = new DmxMovingHeadAdv(*this);
        protocol = xlEMPTY_STRING;
        m->SetDmxChannelCount(8);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxFloodlight") {
        auto* m = new DmxFloodlight(*this);
        m->SetDmxChannelCount(3);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxFloodArea") {
        auto* m = new DmxFloodArea(*this);
        protocol = xlEMPTY_STRING;
        m->SetDmxChannelCount(3);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxSkull") {
        auto* m = new DmxSkull(*this);
        protocol = xlEMPTY_STRING;
        m->SetDmxChannelCount(26);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxServo") {
        auto* m = new DmxServo(*this);
        protocol = xlEMPTY_STRING;
        m->SetDmxChannelCount(2);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "DmxServo3d" || type == "DmxServo3Axis") {
        auto* m = new DmxServo3d(*this);
        protocol = xlEMPTY_STRING;
        m->SetDmxChannelCount(2);
        m->SetStringType("Single Color White");
        if (type == "DmxServo3Axis") {
            m->SetNumServos(3);
            m->SetNumStatic(1);
            m->SetNumMotion(3);
            m->SetDmxChannelCount(6);
        }
        model = m;
    } else if (type == "Image") {
        model = new ImageModel(*this);
        protocol = xlEMPTY_STRING;
        dynamic_cast<ImageModel*>(model)->SetImageFile("");
        model->SetStringType("Single Color White");
    } else if (type == "Label") {
        auto* m = new LabelModel(*this);
        protocol = xlEMPTY_STRING;
        m->SetLabelText("Label");
        m->SetLabelFontSize(14);
        m->SetLabelTextColor(xlWHITE);
        m->SetStringType("Single Color White");
        model = m;
    } else if (type == "Window Frame") {
        auto* m = new WindowFrameModel(*this);
        m->SetTopNodes(16);
        m->SetSideNodes(50);
        m->SetBottomNodes(16);
        model = m;
    } else if (type == "Wreath") {
        auto* m = new WreathModel(*this);
        m->SetNumWreathStrings(1);
        m->SetWreathNodesPerString(50);
        model = m;
    } else if (type.find("Sphere") == 0) {
        auto* m = new SphereModel(*this);
        m->SetNumMatrixStrings(10);
        m->SetNodesPerString(10);
        m->SetStrandsPerString(1);
        model = m;
    } else if (type == "Single Line") {
        auto* m = new SingleLineModel(*this);
        m->SetNumLines(1);
        m->SetNodesPerLine(50);
        m->SetLightsPerNode(1);
        model = m;
    } else if (type == "Poly Line") {
        auto* m = new PolyLineModel(*this);
        m->SetTotalLightCount(50);
        model = m;
    } else if (type == "MultiPoint") {
        model = new MultiPointModel(*this);
    } else if (type == "Cube") {
        auto* m = new CubeModel(*this);
        m->SetCubeWidth(5);
        m->SetCubeHeight(5);
        m->SetCubeDepth(5);
        m->SetCubeStyle("Horizontal Left/Right");
        model = m;
    } else if (type == "Custom") {
        auto* m = new CustomModel(*this);
        m->SetCustomWidth(5);
        m->SetCustomHeight(5);
        model = m;
    } else if (type.find("Tree") == 0) {
        auto* m = new TreeModel(*this);
        m->SetNumMatrixStrings(16);
        m->SetNodesPerString(50);
        m->SetStrandsPerString(1);
        m->SetVertical(true);
        model = m;
    } else if (type == "Matrix") {
        auto* m = new MatrixModel(*this);
        m->SetNumMatrixStrings(16);
        m->SetNodesPerString(50);
        m->SetStrandsPerString(1);
        m->SetStartSide("T");
        m->SetIsBtoT(false);
        model = m;
    } else if (type == "Spinner") {
        auto* m = new SpinnerModel(*this);
        m->SetNumSpinnerStrings(1);
        m->SetNodesPerArm(10);
        m->SetArmsPerString(5);
        model = m;
    } else if (type == "Icicles") {
        auto* m = new IciclesModel(*this);
        m->SetNumIcicleStrings(1);
        m->SetLightsPerString(80);
        m->SetDropPattern("3,4,5,4");
        model = m;
    } else {
        DisplayError(fmt::format("'{}' is not a valid model type for a model", type));
        return nullptr;
    }

    model->SetControllerProtocol(protocol);
    model->SetControllerName(NO_CONTROLLER);

    model->SetName(GenerateModelName(type));
    model->SetStartChannel(startChannel);

    model->Setup();
    model->AddDefaultSubModels();

    return model;
}

Model* ModelManager::CreateModel(pugi::xml_node node, int previewW, int previewH) const
{
    if (std::string_view(node.name()) == "modelGroup") {
        XmlDeserializingModelFactory factory;
        return factory.Deserialize(node, const_cast<ModelManager&>(*this), false);
    }

    Model* model;
    XmlSerializer serializer;
    model = serializer.DeserializeModel(node, const_cast<ModelManager&>(*this), false);
    
    if (model != nullptr) {
        model->GetModelScreenLocation().previewW = previewW;
        model->GetModelScreenLocation().previewH = previewH;
    }

    return model;
}

void ModelManager::AddModel(Model* model)
{
    // Lock before we add models ... this is required because LoadModels loads this in parallel

    DrainParkedModels();
    if (model != nullptr) {
        Model* oldm = nullptr;
        {
            std::lock_guard<std::recursive_mutex> _lock(_modelMutex);
            auto it = models.find(model->name);
            if (it != models.end()) {
                oldm = it->second;
            }
            // A parallel show load settles ids afterwards, in file order.
            if (!_modelsLoading) {
                AssignObjectIds(model, oldm);
            }
            // Publish the replacement before resetting the groups, then free the old
            // model. Resetting while the map still held the old (or a null) entry
            // left every group that names this model pointing at the model we are
            // about to free, or silently dropped it from the group until something
            // else happened to reset them.
            models[model->name] = model;
            // Bumped before the groups are reset, not after: ResetModels stamps
            // whatever generation is current when it runs, so incrementing
            // afterwards left every group looking stale to EnsureModelsCurrent and
            // bought a second, redundant re-resolve at some arbitrary later point.
            _modelGeneration++;
        }
        // Outside _modelMutex: the mutex is recursive, so ResetModelGroups
        // dropping its own hold does nothing while this frame still has one,
        // and the group cache locks it takes must never be taken under
        // _modelMutex (see ModelGroup::cacheLock for the order).
        if (oldm != nullptr) {
            ResetModelGroups();
            FreeModel(oldm);
        }
    }
}

void ModelManager::ReplaceModel(const std::string &name, Model* nm) {
    Replacements r(*this);
    r.Replace(name, nm);
    r.Finish();
}

ModelManager::Replacements::~Replacements()
{
    // Only left to do after an exception.
    try {
        Finish();
    } catch (const std::exception& ex) {
        spdlog::error("ModelManager: the groups could not be reset after replacing models: {}", ex.what());
    }
}

void ModelManager::Replacements::Replace(const std::string& name, Model* nm)
{
    if (nm == nullptr || name.empty()) {
        return;
    }
    if (_models.empty()) {
        _mm.DrainParkedModels();
    }
    // Room for the pair first, and the pair only once the map has the new
    // model: were anything to throw before that, Finish would free an old
    // model that is still in use.
    _models.reserve(_models.size() + 1);
    std::lock_guard<std::recursive_mutex> _lock(_mm._modelMutex);
    auto it = _mm.models.find(name);
    Model* oldm = it != _mm.models.end() ? it->second : nullptr;
    _mm.AssignObjectIds(nm, oldm);
    _mm.models[nm->name] = nm;
    if (it != _mm.models.end() && nm->name != name) {
        // Renamed. The old key has to go or it keeps handing out the model
        // Finish frees - to the groups it resets and to every later lookup of
        // the old name.
        _mm.models.erase(it);
    }
    _mm._modelGeneration++;
    _models.emplace_back(oldm, nm);
}

void ModelManager::Replacements::Finish()
{
    if (_models.empty()) {
        return;
    }
    // Taken out first: if the reset throws, the old models are leaked rather
    // than freed under a group that still points at them.
    const std::vector<std::pair<Model*, Model*>> done = std::move(_models);
    _models.clear();
    ReplacedMembers replaced;
    for (const auto& [oldm, nm] : done) {
        if (oldm == nullptr) {
            continue;
        }
        auto add = [&replaced](const Model* was, Model* now) {
            ReplacedMember r;
            if (now != nullptr && was->GetDisplayAs() != DisplayAsType::ModelGroup && now->LooksToGroupsLike(*was, r.sameNodes)) {
                r.now = now;
            }
            replaced[was] = r;
        };
        add(oldm, nm);
        for (const auto& sm : oldm->GetSubModels()) {
            add(sm, nm->GetSubModel(sm->GetName()));
        }
    }
    // Outside _modelMutex, as in AddModel.
    _mm.ResetModelGroups(replaced);
    for (const auto& [oldm, nm] : done) {
        if (nm->GetDisplayAs() != DisplayAsType::ModelGroup) {
            nm->NoteGroupsHaveCopied();
        }
    }
    for (const auto& [oldm, nm] : done) {
        _mm.FreeModel(oldm);
    }
}

Model* ModelManager::createAndAddModelFromFile(pugi::xml_node node, int previewW, int previewH)
{
    bool hasVersion = (bool)node.attribute("SourceVersion");
    Model* model = createAndAddModel(node, previewW, previewH);
    if (model != nullptr && !hasVersion) {
        model->SetSavedBeforeIndivStringsPlaced();
    }
    return model;
}

Model* ModelManager::createAndAddModel(pugi::xml_node node, int previewW, int previewH)
{
    Model* model = CreateModel(node, previewW, previewH);
    AddModel(model);
    return model;
}

std::string ModelManager::GetModelsOnChannels(uint32_t start, uint32_t end, int perLine) const
{
    std::string res;
    std::string line;

    for (const auto& it : *this) {
        if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            if (perLine > 0 && CountChar(line, ',') >= perLine - 1) {
                if (res != "")
                    res += "\n";
                res += line;
                line = "";
            }
            if (it.second->GetFirstChannel() + 1 <= end && it.second->GetLastChannel() + 1 >= start) {
                if (line != "")
                    line += ", ";
                line += it.first;
            }
        }
    }

    if (line != "") {
        if (res != "")
            res += "\n";
        res += line;
    }

    return res;
}

std::vector<std::string> ModelManager::GetGroupsContainingModel(const Model* model) const
{
    std::vector<std::string> res;
    if (model == nullptr) {
        
        spdlog::error("ModelManager::GetGroupsContainingModel called with nullptr");
        return res;
    }

    std::unordered_set<const Model*> wanted{ model };
    wanted.insert(model->GetSubModels().begin(), model->GetSubModels().end());

    for (const auto& it : *this) {
        if (it.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
            auto mg = dynamic_cast<ModelGroup*>(it.second);
            if (mg == nullptr) {
                
                spdlog::error("ModelManager::GetGroupsContainingModel - Model '{}' claims to be ModelGroup but cast failed", 
                    it.first.c_str());
                continue;
            }
            if (mg->ContainsAnyModel(wanted)) {
                res.push_back(it.first);
            }
        }
    }
    return res;
}

void ModelManager::ReconcileReplacedModelGroups(const std::string& sourceName, const std::vector<std::string>& replacedNames, ReplaceGroupMode mode)
{
    if (mode == ReplaceGroupMode::NoChange || sourceName.empty() || replacedNames.empty()) {
        return;
    }

    const std::string sourcePrefix = sourceName + "/";

    for (const auto& it : *this) {
        if (it.second == nullptr || it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
            continue;
        }
        ModelGroup* g = dynamic_cast<ModelGroup*>(it.second);
        if (g == nullptr || g->IsFromBase()) {
            continue; // never edit base-folder groups
        }

        // Snapshot once: which of this group's direct entries belong to the
        // source model, as either "Source" or a submodel "Source/Strand1".
        // (AddModel/ModelRemoved mutate the live list, so iterate a copy.)
        const std::vector<std::string> names = g->ModelNames();
        std::vector<std::string> sourceOwned;
        for (const auto& n : names) {
            if (n == sourceName || n.starts_with(sourcePrefix)) {
                sourceOwned.push_back(n);
            }
        }

        for (const auto& targetName : replacedNames) {
            if (targetName == sourceName) {
                continue;
            }
            const std::string targetPrefix = targetName + "/";

            if (mode == ReplaceGroupMode::ReplaceWithSource) {
                // The replaced model's direct membership in this group becomes
                // exactly the source's: drop its existing entries first (this
                // also clears stale "Target/OldSub" entries whose submodels no
                // longer exist when submodels weren't kept).
                for (const auto& n : names) {
                    if (n == targetName || n.starts_with(targetPrefix)) {
                        g->ModelRemoved(n);
                    }
                }
            }

            // Add the target-equivalent of each source entry, remapping the
            // prefix so "Source/Strand1" -> "Target/Strand1". AddModel dedupes.
            for (const auto& n : sourceOwned) {
                g->AddModel(targetName + n.substr(sourceName.size()));
            }
        }
    }
}

std::vector<std::string> ModelManager::GetGroupsContainingModelOrSubmodel(const Model* model) const
{
    std::vector<std::string> res;
    for (const auto& it : *this) {
        if (it.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
            auto mg = dynamic_cast<ModelGroup*>(it.second);
            if (mg->ContainsModelOrSubmodel(model)) {
                res.push_back(it.first);
            } else {
                for (const auto& sm : model->GetSubModels()) {
                    if (mg->ContainsModelOrSubmodel(sm)) {
                        res.push_back(it.first);
                        break;
                    }
                }
            }
        }
    }
    return res;
}

std::vector<Model*> ModelManager::GetModelGroups(const Model* model) const {
    std::vector<Model*> res;
    for (const auto& it : *this) {
        if (it.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
            auto mg = dynamic_cast<ModelGroup*>(it.second);
            if (mg->ContainsModel(model)) {
                res.push_back(mg);
            }
        }
    }
    return res;
}

std::string ModelManager::GenerateNewStartChannel(const std::string& lastModel) const
{
    std::string startChannel = "1";

    if (!lastModel.empty() && models.count(lastModel) > 0) {
        startChannel = ">" + lastModel + ":1";
    } else {
        unsigned int highestch = 0;
        Model* highest = nullptr;
        for (const auto& it : models) {
            if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
                if (it.second->GetLastChannel() > highestch) {
                    highestch = it.second->GetLastChannel();
                    highest = it.second;
                }
            }
        }
        if (highest != nullptr) {
            startChannel = ">" + highest->GetName() + ":1";
        }
    }
    return startChannel;
}

// Shared method: merge base XML into current XML, updating currentModelsNode and currentGroupsNode in-place.
// Populates changedModels and changedGroups with names of models/groups that were added or updated.
// Only updates models/groups that are new or have FromBase="1" on the current side.
// A base record saved before 2026.23.2 by a type that packed its strings (Icicles, Custom, MultiPoint) carries string
// start channels that the show's copy has rewritten to where its strings were (Model::MigratePackedIndivStrings):
// String2..N that version never read, and String1 too when the packing didn't start at it (Custom packs from its
// lowest string; right to left MultiPoint's String1 holds the top of the model). They are left out of the
// comparison, or such a record would count as changed at every merge. The start channel itself is the show's own
// (LayoutRecords::IsShowOwnedAttribute); the nodes and everything else still count.
static bool BaseModelRecordChanged(pugi::xml_node local, pugi::xml_node base)
{
    if (!LayoutRecords::PacksIndivStrings(base)) {
        return LayoutRecords::BaseRecordChanged(local, base, LayoutRecords::BaseCompare::Model);
    }
    pugi::xml_document doc;
    pugi::xml_node l = doc.append_copy(local);
    pugi::xml_node b = doc.append_copy(base);
    for (pugi::xml_node n : { l, b }) {
        std::vector<std::string> strings;
        for (pugi::xml_attribute a = n.first_attribute(); a; a = a.next_attribute()) {
            if (LayoutRecords::IsStringStartChannelAttribute(a.name())) {
                strings.push_back(a.name());
            }
        }
        for (const auto& name : strings) {
            n.remove_attribute(name.c_str());
        }
    }
    return LayoutRecords::BaseRecordChanged(l, b, LayoutRecords::BaseCompare::Model);
}

static bool MergeBaseIntoCurrentXml(pugi::xml_node currentModelsNode, pugi::xml_node currentGroupsNode,
                                    pugi::xml_node baseModelsNode, pugi::xml_node baseGroupsNode,
                                    std::vector<std::string>& changedModels,
                                    std::vector<std::string>& changedGroups)
{
    
    bool changed = false;

    if (baseModelsNode && currentModelsNode) {
        for (pugi::xml_node bm = baseModelsNode.first_child(); bm; bm = bm.next_sibling()) {
            if (std::string_view(bm.name()) != "model") continue;
            std::string name = bm.attribute("name").as_string();
            if (name.empty()) continue;

            pugi::xml_node local = LayoutRecords::FindByName(currentModelsNode, "model", name);

            if (!local) {
                // Model does not exist locally -- add it, as a new record of this show
                pugi::xml_node copy = currentModelsNode.append_copy(bm);
                LayoutRecords::SetAttribute(copy, "FromBase", "1");
                LayoutObjectId::StripFromXml(copy);
                changedModels.push_back(name);
                changed = true;
                spdlog::debug("MergeBase: Adding model from base: '{}'.", name.c_str());
            } else if (std::string_view(local.attribute("FromBase").as_string()) == "1") {
                // Model exists and came from base -- update if changed
                if (BaseModelRecordChanged(local, bm)) {
                    pugi::xml_node copy = currentModelsNode.insert_copy_after(bm, local);
                    LayoutRecords::SetAttribute(copy, "FromBase", "1");
                    LayoutRecords::KeepLocalControllerWiring(local, copy);
                    LayoutObjectId::CopyLocalIds(local, copy, "subModel");

                    currentModelsNode.remove_child(local);
                    changedModels.push_back(name);
                    changed = true;
                    spdlog::debug("MergeBase: Updating model from base: '{}'.", name.c_str());
                }
            }
            // If model exists locally without FromBase, skip silently
        }
    }

    if (baseGroupsNode && currentGroupsNode) {
        for (pugi::xml_node bg = baseGroupsNode.first_child(); bg; bg = bg.next_sibling()) {
            if (std::string_view(bg.name()) != "modelGroup") continue;
            std::string name = bg.attribute("name").as_string();
            if (name.empty()) continue;

            pugi::xml_node local = LayoutRecords::FindByName(currentGroupsNode, "modelGroup", name);

            if (!local) {
                // Group does not exist locally -- add it, as a new record of this show
                pugi::xml_node copy = currentGroupsNode.append_copy(bg);
                LayoutRecords::SetAttribute(copy, "FromBase", "1");
                LayoutObjectId::StripFromXml(copy);
                changedGroups.push_back(name);
                changed = true;
                spdlog::debug("MergeBase: Adding model group from base: '{}'.", name.c_str());
            } else if (std::string_view(local.attribute("FromBase").as_string()) == "1") {
                // Group exists and came from base -- merge model lists and update if changed
                std::string baseModelList = bg.attribute("models").as_string();
                std::string localModelList = local.attribute("models").as_string();
                std::string mergedList = LayoutRecords::UnionMembers(baseModelList, localModelList);

                // Create a temp doc with copy of bg to modify for comparison
                pugi::xml_document tempDoc;
                pugi::xml_node copy = tempDoc.append_copy(bg);
                LayoutRecords::SetAttribute(copy, "models", mergedList);
                LayoutRecords::SetAttribute(copy, "FromBase", "1");
                copy.remove_attribute("selected");
                copy.remove_attribute("BaseModels");

                LayoutRecords::RemoveControllerConnection(copy);

                // Make a local copy for comparison purposes (without ControllerConnection)
                pugi::xml_document localCopyDoc;
                pugi::xml_node localCopy = localCopyDoc.append_copy(local);
                LayoutRecords::RemoveControllerConnection(localCopy);

                if (LayoutRecords::BaseRecordChanged(localCopy, copy, LayoutRecords::BaseCompare::Model)) {
                    LayoutRecords::SetAttribute(copy, "BaseModels", baseModelList);
                    LayoutRecords::KeepLocalGroupSettings(local, copy);
                    LayoutObjectId::CopyLocalIds(local, copy, "subModel");

                    currentGroupsNode.insert_copy_after(copy, local);
                    currentGroupsNode.remove_child(local);
                    changedGroups.push_back(name);
                    changed = true;
                    spdlog::debug("MergeBase: Updating model group from base: '{}'.", name.c_str());
                }
            }
            // If group exists locally without FromBase, skip silently
        }
    }

    return changed;
}

// Load base XML document and find <models> and <modelGroups> nodes
static bool LoadBaseXmlNodes(const std::string& baseShowDir, pugi::xml_document& doc,
                             pugi::xml_node& baseModels, pugi::xml_node& baseGroups)
{
    baseModels = pugi::xml_node();
    baseGroups = pugi::xml_node();
    std::string path = baseShowDir + GetPathSeparator() + XLIGHTS_RGBEFFECTS_FILE;
    pugi::xml_parse_result result = doc.load_file(path.c_str());
    if (!result) return false;

    pugi::xml_node root = doc.document_element();
    if (root) {
        // The base folder stores its file references relative to itself; anchor
        // them before any of these nodes get copied into the current show.
        XmlSerialize::AbsolutizeFileReferences(root, baseShowDir);
        for (pugi::xml_node mm = root.first_child(); mm; mm = mm.next_sibling()) {
            if (std::string_view(mm.name()) == "models") baseModels = mm;
            else if (std::string_view(mm.name()) == "modelGroups") baseGroups = mm;
        }
    }
    return true;
}

bool ModelManager::MergeBaseXml(const std::string& baseShowDir, pugi::xml_node localModelsNode, pugi::xml_node localGroupsNode, bool* changedOut)
{
    pugi::xml_document baseDoc;
    pugi::xml_node baseModels;
    pugi::xml_node baseGroups;
    if (!LoadBaseXmlNodes(baseShowDir, baseDoc, baseModels, baseGroups)) return false;

    std::vector<std::string> changedModels;
    std::vector<std::string> changedGroups;
    bool const changed = MergeBaseIntoCurrentXml(localModelsNode, localGroupsNode,
                                                 baseModels, baseGroups,
                                                 changedModels, changedGroups);
    if (changedOut != nullptr) *changedOut = *changedOut || changed;
    return true;
}

bool ModelManager::MergeFromBase(const std::string& baseShowDir, bool prompt, bool& acceptAll, bool& rejectAll, bool* changedOut)
{
    bool changed = false;

    pugi::xml_document baseDoc;
    pugi::xml_node baseModels;
    pugi::xml_node baseGroups;
    if (!LoadBaseXmlNodes(baseShowDir, baseDoc, baseModels, baseGroups)) return false;
    // Base file loaded but has no models section - nothing to merge, still counts as synced.
    if (!baseModels) return true;

    // Handle prompt mode: ask user about non-FromBase models that clash with base
    if (prompt) {
        for (pugi::xml_node bm = baseModels.first_child(); bm; bm = bm.next_sibling()) {
            if (std::string_view(bm.name()) != "model") continue;
            std::string name = bm.attribute("name").as_string();
            if (name.empty()) continue;
            auto curr = GetModel(name);
            if (curr != nullptr && !curr->IsFromBase()) {
                if (auto* ui = GetUICallbacks()) {
                    if (ui->PromptYesNoAll(fmt::format("Model {} found that clashes with base show directory. Do you want to take the base show directory version?", name),
                                          "Model clash", acceptAll, rejectAll)) {
                        curr->SetFromBase(true);
                    }
                }
            }
        }
        if (baseGroups) {
            for (pugi::xml_node bg = baseGroups.first_child(); bg; bg = bg.next_sibling()) {
                if (std::string_view(bg.name()) != "modelGroup") continue;
                std::string name = bg.attribute("name").as_string();
                if (name.empty()) continue;
                auto curr = GetModel(name);
                if (curr != nullptr && !curr->IsFromBase()) {
                    if (auto* ui = GetUICallbacks()) {
                        if (ui->PromptYesNoAll(fmt::format("Model Group {} found that clashes with base show directory. Do you want to take the base show directory version?", name),
                                              "Model group clash", acceptAll, rejectAll)) {
                            curr->SetFromBase(true);
                        }
                    }
                }
            }
        }
    }

    // Serialize all current models to a temporary XML document for comparison
    pugi::xml_document tempDoc;
    pugi::xml_node currentModelsNode = tempDoc.append_child("models");
    pugi::xml_node currentGroupsNode = tempDoc.append_child("modelGroups");

    {
        XmlSerializingVisitor visitor{currentModelsNode};
        for (auto m = begin(); m != end(); ++m) {
            Model* model = m->second;
            if (model->GetDisplayAs() != DisplayAsType::ModelGroup) {
                model->Accept(visitor);
            }
        }
    }
    {
        XmlSerializingVisitor visitor{currentGroupsNode};
        for (auto m = begin(); m != end(); ++m) {
            Model* model = m->second;
            if (model->GetDisplayAs() == DisplayAsType::ModelGroup) {
                model->Accept(visitor);
            }
        }
    }

    // Run the shared merge
    std::vector<std::string> changedModels;
    std::vector<std::string> changedGroups;
    changed = MergeBaseIntoCurrentXml(currentModelsNode, currentGroupsNode,
                                       baseModels, baseGroups,
                                       changedModels, changedGroups);

    // Apply changes: replace changed models with new ones created from the updated XML
    for (const auto& name : changedModels) {
        pugi::xml_node updatedNode = LayoutRecords::FindByName(currentModelsNode, "model", name);
        if (updatedNode) {
            auto curr = GetModel(name);
            if (curr != nullptr) {
                Model* newm = CreateModel(updatedNode, previewWidth, previewHeight);
                ReplaceModel(name, newm);
            } else {
                createAndAddModel(updatedNode, previewWidth, previewHeight);
            }
            // a base record saved before models carried a SourceVersion (see XmlDeserializingModelFactory::Deserialize)
            if (Model* m = GetModel(name); m != nullptr && !updatedNode.attribute("SourceVersion")) {
                m->SetSavedBeforeIndivStringsPlaced();
            }
        }
    }
    for (const auto& name : changedGroups) {
        pugi::xml_node updatedNode = LayoutRecords::FindByName(currentGroupsNode, "modelGroup", name);
        if (updatedNode) {
            auto curr = GetModel(name);
            if (curr != nullptr) {
                Model* newm = CreateModel(updatedNode, previewWidth, previewHeight);
                ReplaceModel(name, newm);
            } else {
                createAndAddModel(updatedNode, previewWidth, previewHeight);
            }
        }
    }

    if (changed) {
        RecalcStartChannels();
    }

    if (changedOut != nullptr) *changedOut = changed;
    return true;
}

bool ModelManager::Delete(const std::string& name, bool askAboutEffects)
{
    if (LayoutLock::Refuses(_layoutLock, "deleting a model")) {
        return false;
    }
    DrainParkedModels();

    // some layouts end up with illegal names
    std::string mn = Model::SafeModelName(name);

    if (_renderContext != nullptr && _renderContext->IsSequenceLoaded()) {
        Element* elem_to_delete = _renderContext->GetSequenceElements().GetElement(mn);
        if (elem_to_delete != nullptr) {
            // does model have any effects on it
            bool effects_exist = false;
            for (size_t i = 0; i < elem_to_delete->GetEffectLayerCount() && !effects_exist; ++i) {
                auto layer = elem_to_delete->GetEffectLayer(i);
                if (layer->GetEffectCount() > 0) {
                    effects_exist = true;
                }
            }

            if (effects_exist && askAboutEffects) {
                if (auto* ui = GetUICallbacks()) {
                    if (!ui->PromptYesNo("Model '" + name + "' exists in the currently open sequence and has effects on it. Delete all effects and layers on this model?", "Confirm Delete?"))
                        return false;
                }
            }

            // Delete the model from the sequencer grid and views. Follows
            // the layout change, so it isn't a sequence undo step.
            ElementEdits::DeleteElement(_renderContext->GetSequenceElements(), mn, false);
        }
    }

    // now delete the model
    for (auto it = models.begin(); it != models.end(); ++it) {
        if (it->first == mn) {
            Model* model = it->second;

            if (model != nullptr) {
                for (auto& it2 : models) {
                    if (it2.second->GetDisplayAs() == DisplayAsType::ModelGroup) {
                        ModelGroup* group = (ModelGroup*)it2.second;
                        group->ModelRemoved(mn);
                    }
                    if (it2.second->GetMotionParent() == mn) {
                        it2.second->SetMotionParent("", "");
                        it2.second->IncrementChangeCount();
                    }
                }
                _setManager.OnModelDeleted(mn);
                models.erase(it);
                _modelGeneration++;
                ResetModelGroups();

                // If models are chained to us then make their start channel ... our start channel
                std::string chainedtous = ">" + model->GetName() + ":1";
                for (auto it3 : models) {
                    if (it3.second->ModelStartChannel == chainedtous) {
                        it3.second->SetStartChannel(model->ModelStartChannel);
                    }
                    // String start channels relative to us take our place the same way: >us:N and <us:N start N-1
                    // channels into it, @us:N stays where it was
                    if (it3.second->GetDisplayAs() == DisplayAsType::ModelGroup || !it3.second->IndivStartChannelsName(model->GetName())) {
                        continue;
                    }
                    for (size_t s = 0; s < it3.second->IndivStartChannelCount(); ++s) {
                        std::string sc = Trim(it3.second->GetIndividualStartChannel(s));
                        auto colon = sc.find(':');
                        if (sc.empty() || (sc[0] != '>' && sc[0] != '<' && sc[0] != '@') || colon == std::string::npos ||
                            Trim(sc.substr(1, colon - 1)) != model->GetName()) {
                            continue;
                        }
                        long n = std::strtol(sc.substr(colon + 1).c_str(), nullptr, 10);
                        it3.second->SetIndividualStartChannel((int)s, model->OffsetStartChannel(model->ModelStartChannel, (int32_t)n - 1));
                        it3.second->IncrementChangeCount();
                    }
                }

                FreeModel(model);
                if (_renderContext) _renderContext->MarkRgbEffectsChanged();
                return true;
            }
        }
    }
    return false;
}

std::map<std::string, Model*>::const_iterator ModelManager::begin() const
{
    return models.begin();
}

std::map<std::string, Model*>::const_iterator ModelManager::end() const
{
    return models.end();
}

unsigned int ModelManager::size() const
{
    return models.size();
}

bool ModelManager::IsModelShadowing(const Model* m) const
{
    for (const auto& it : models) {
        if (it.second->GetShadowModelFor() == m->GetName()) {
            return true;
        }
    }
    return false;
}

std::list<std::string> ModelManager::GetModelsShadowing(const Model* m) const
{
    std::list<std::string> res;
    for (const auto& it : models) {
        if (it.second->GetShadowModelFor() == m->GetName()) {
            res.push_back(it.first);
        }
    }
    return res;
}
