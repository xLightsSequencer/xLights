/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "render/xLightsShowContext.h"

#include "render/ValueCurve.h"
#include "render/Element.h"
#include "render/RenderEngine.h"
#include "render/RenderProgressInfo.h"
#include "render/IRenderProgressSink.h"
#include "render/SequenceFile.h"
#include "render/SequenceMutationGuard.h"
#include "render/SequenceElementCommands.h"
#include "models/Model.h"
#include "models/DMX/DmxEmitter.h"
#include "models/DisplayAsType.h"
#include "models/ViewObject.h"
#include "utils/FileUtils.h"
#include "utils/LayoutObjectId.h"
#include "utils/UtilFunctions.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <string_view>
#include <cstdlib>
#include <thread>
#include <vector>

void xLightsShowContext::SetCollaborationLock(bool locked, const std::string& reason) {
    if (locked == _layoutLock.IsLocked() && (!locked || reason.empty() || reason == _layoutLock.GetReason())) {
        return;
    }
    _layoutLock.Set(locked, reason);
    spdlog::info("Layout lock {}{}", locked ? "on: " : "off", locked ? _layoutLock.GetReason() : std::string());
    OnLayoutLockChanged();
}

void xLightsShowContext::SetSequenceSettingsLock(bool locked, const std::string& reason) {
    if (locked == _sequenceSettingsLock.IsLocked() && (!locked || reason.empty() || reason == _sequenceSettingsLock.GetReason())) {
        return;
    }
    _sequenceSettingsLock.Set(locked, reason);
    spdlog::info("Sequence settings lock {}{}", locked ? "on: " : "off", locked ? _sequenceSettingsLock.GetReason() : std::string());
    OnLayoutLockChanged();
}

void xLightsShowContext::ApplyLayoutLockFromEnvironment() {
    const char* e = std::getenv("XL_COLLAB_LAYOUT_LOCK");
    if (e != nullptr && *e != '\0' && std::string_view(e) != "0") {
        _layoutLock.Set(true);
        spdlog::info("Layout lock on from XL_COLLAB_LAYOUT_LOCK: {}", _layoutLock.GetReason());
    }
}

xLightsShowContext::~xLightsShowContext() {
    // jobPool is declared (and so, by plain member-destruction order, would be
    // destroyed) AFTER _renderEngine, meaning ~RenderEngine would otherwise run
    // while the pool could still have a RenderSetupJob queued or in flight
    // against it (Render() now dispatches its setup work onto jobPool as a
    // RenderSetupJob that dereferences the engine). JobPool::Stop() blocks
    // until every worker's current job returns and the queue drains, so
    // stopping it here first — before the engine is torn down below — makes
    // the ordering safe without adding any shutdown flags/condvars to
    // RenderEngine itself.
    jobPool.Stop();
    _renderEngine.reset();
}

xLightsShowContext::MissingModelScan xLightsShowContext::ScanForMissingModels() const {
    MissingModelScan scan;

    for (const auto& it : AllModels) {
        if (it.second != nullptr) {
            scan.availableNames.push_back(it.first);
            if (it.second->GetDisplayAs() != DisplayAsType::ModelGroup) {
                scan.availableModels.push_back(it.first);
            }
        }
    }

    auto removeName = [](std::vector<std::string>& names, const std::string& str) {
        names.erase(std::remove(names.begin(), names.end(), str), names.end());
    };

    for (int x = _sequenceElements.GetElementCount() - 1; x >= 0; x--) {
        Element* element = _sequenceElements.GetElement(x);
        if (element && ElementType::ELEMENT_TYPE_MODEL == element->GetType()) {
            const std::string name = element->GetModelName();
            if (AllModels[name] == nullptr && element->GetEffectCount() > 0) {
                bool renamed = false;
                for (const auto& it : AllModels) {
                    if (it.second != nullptr && it.second->IsAlias(name, true)) {
                        renamed = true; // an "oldname:" alias maps it later
                        break;
                    }
                }
                if (!renamed) {
                    scan.missing.push_back(name + "(" + std::to_string(element->GetEffectCount()) + ")");
                }
            }
            // Drop the models the sequence uses so what remains is the pool of
            // layout models a remap UI can offer as targets.
            removeName(scan.availableNames, name);
            removeName(scan.availableModels, name);
        }
    }
    return scan;
}

void xLightsShowContext::CollectRenameHints() {
    _renameHints.Absorb(LayoutRenameHints::TYPE_MODEL, AllModels.GetRenameLog().TakeUnpersisted());
    _renameHints.Absorb(LayoutRenameHints::TYPE_VIEW_OBJECT, AllObjects.GetRenameLog().TakeUnpersisted());
    _renameHints.Absorb(LayoutRenameHints::TYPE_CONTROLLER, _outputManager.GetRenameLog().TakeUnpersisted());
    if (size_t dropped = _renameHints.Prune(std::time(nullptr)); dropped > 0) {
        spdlog::debug("Rename hints: dropped {} old entries", dropped);
    }
}

std::vector<std::pair<std::string, std::string>> xLightsShowContext::MapRenamedModels() {
    _autoMappedModels.clear();
    if (_renameHints.Empty()) {
        return {};
    }
    // Reconciling the sequence with the layout is part of opening it.
    SeqMutationGuard::Scope opening;
    auto exists = [this](const std::string& n) { return AllModels.GetModel(n) != nullptr; };
    auto nameForId = [this](const std::string& id) {
        Model* m = AllModels.GetModelByObjectId(id);
        return m != nullptr ? m->GetName() : std::string();
    };
    std::vector<std::pair<std::string, std::string>> mapped;
    for (int x = 0; x < (int)_sequenceElements.GetElementCount(); ++x) {
        Element* el = _sequenceElements.GetElement(x);
        if (el == nullptr || el->GetType() != ElementType::ELEMENT_TYPE_MODEL) {
            continue;
        }
        const std::string name = el->GetName();
        if (AllModels.GetModel(name) != nullptr) {
            continue;
        }
        bool aliased = false;
        for (const auto& it : AllModels) {
            if (it.second != nullptr && it.second->IsAlias(name, true)) {
                aliased = true; // an "oldname:" alias maps it already
                break;
            }
        }
        if (aliased) {
            continue;
        }
        auto r = _renameHints.Resolve(LayoutRenameHints::TYPE_MODEL, name, exists, nameForId);
        if (r.outcome == LayoutRenameHints::Outcome::Ambiguous) {
            spdlog::info("Rename hints: '{}' was renamed to more than one model; asking instead", name);
            continue;
        }
        if (r.outcome != LayoutRenameHints::Outcome::Mapped) {
            continue;
        }
        Model* target = AllModels.GetModel(r.target);
        if (target == nullptr || target->GetDisplayAs() == DisplayAsType::SubModel) {
            continue;
        }
        if (_sequenceElements.GetElement(r.target) != nullptr) {
            spdlog::info("Rename hints: '{}' became '{}', but the sequence already has a row for it; asking instead", name, r.target);
            continue;
        }
        auto result = _sequenceElements.GetCommandExecutor().ExecuteInStep(std::make_unique<RenameModelElementCommand>(el->GetUid(), r.target), false);
        if (!result.Ok() || el->GetName() != r.target) {
            continue;
        }
        static_cast<ModelElement*>(el)->Init(*target);
        spdlog::info("Rename hints: mapped '{}' to '{}'", name, r.target);
        mapped.emplace_back(name, r.target);
    }
    if (!mapped.empty()) {
        _sequenceElements.PopulateRowInformation();
    }
    _autoMappedModels = mapped;
    return mapped;
}

void xLightsShowContext::CheckForValidModels() {
    // Base (headless, iPad) behavior: no interactive remap. Follow the rename
    // hints, then report the rest. The desktop frame overrides this with the
    // SeqElementMismatchDialog flow; the iPad asks after the open.
    MapRenamedModels();
    const MissingModelScan scan = ScanForMissingModels();
    for (const auto& m : scan.missing) {
        spdlog::warn("Sequence references a model that is not in the layout: {}", m);
    }
}

bool xLightsShowContext::LoadSequenceElements(SequenceFile& file, pugi::xml_document& doc) {
    _remoteRenders.Reset();
    const bool profileLoad = std::getenv("XL_LOAD_PROFILE") != nullptr;
    auto phaseStart = std::chrono::steady_clock::time_point{};
    auto profilePhase = [&](const char* phase) {
        if (!profileLoad) return;
        const auto now = std::chrono::steady_clock::now();
        spdlog::info("XL_LOAD_PROFILE phase={} file={} ms={}", phase, file.GetFullPath(),
                     std::chrono::duration_cast<std::chrono::milliseconds>(now - phaseStart).count());
        phaseStart = now;
    };
    if (profileLoad) phaseStart = std::chrono::steady_clock::now();

    // Opening builds the sequence (load, migrations, file resolution); none
    // of it is an edit.
    SeqMutationGuard::Scope loading;
    _autoMappedModels.clear();

    // A fresh open must see fresh filesystem state: a file that was missing on
    // the previous load may have been put in place since, so forget cached
    // existence answers (FixFile's non-existent list and the FileExists memo).
    FileUtils::ClearNonExistentFiles();

    // Frequency must be set BEFORE LoadSequencerFile: that loader rounds every
    // effect start/end to the frame period (RoundToMultipleOfPeriod), and the
    // default 20Hz/50ms grid shifts effects a frame on 40fps sequences.
    _sequenceElements.SetFrequency(file.GetFrequency());

    // Views manager must be set before LoadSequencerFile so rows resolve views.
    _sequenceElements.SetViewsManager(&_sequenceViewManager);

    if (!_sequenceElements.LoadSequencerFile(file, doc, showDirectory)) {
        return false;
    }
    profilePhase("elements");

    // Kick the embedded images off now rather than after LoadEffectFiles: the
    // migration and path-resolution passes below are single-threaded, so the
    // decodes run for free alongside them. Everything lands in the same
    // WaitForImageLoads join further down.
    if (JobPool* pool = GetJobPool(); pool != nullptr) {
        _sequenceElements.GetSequenceMedia().QueueUnloadedImages(*pool);
    }

    // Migrate legacy effect settings to the current format; without this older
    // sequences render with un-migrated settings.
    file.AdjustEffectSettingsForVersion(_sequenceElements, this);
    profilePhase("settings-migration");

    file.LoadEffectFiles(_sequenceElements, this);
    _sequenceElements.GetSequenceMedia().WaitForImageLoads();
    profilePhase("file-load");

    // Resolve any models the sequence references that aren't in the layout. This
    // can add/rename elements (desktop remap), so it must run before PrepareViews.
    CheckForValidModels();
    profilePhase("model-validation");

    // PrepareViews grows mAllViews to one slot per view; without it switching
    // views crashes in PopulateRowInformation.
    _sequenceElements.PrepareViews(file);
    _sequenceElements.PopulateRowInformation();
    profilePhase("views-and-rows");

    OnSequenceElementsLoaded(file);
    profilePhase("host-loaded");

    // Route new timing-track additions through the live in-memory path.
    file.SetSequenceLoaded(true);
    // ValueCurve expressions referencing timing tracks need the elements.
    ValueCurve::SetSequenceElements(&_sequenceElements);
    return true;
}

bool xLightsShowContext::IsInShowFolder(const std::string& file) const {
    return file.find(showDirectory) == 0;
}

bool xLightsShowContext::IsInShowOrMediaFolder(const std::string& file) const {
    if (IsInShowFolder(file)) return true;
    for (const auto& folder : mediaDirectories) {
        if (file.find(folder) == 0) return true;
    }
    return false;
}

std::string xLightsShowContext::MakeRelativePath(const std::string& file) const {
    if (file.find(showDirectory) == 0 && file.size() > showDirectory.size() + 1) {
        return file.substr(showDirectory.size() + 1);
    }
    return file;
}

std::vector<std::string> xLightsShowContext::RowsLeftOutOfRender() const {
    return _renderEngine ? _renderEngine->SkippedRows() : std::vector<std::string>();
}

bool xLightsShowContext::IsRenderDone() {
    if (!_renderEngine) return true;
    _renderEngine->CheckForStalledRender();

    // Drain finished progress entries. Any still-pending entry keeps the result
    // false. The list walk has to be serialized: AbortRender() drains from the
    // thread that requested the abort while the host polls this from its own
    // thread, and unsynchronized both can take the same entry and delete it
    // (and the RenderJobs it owns) twice.
    std::vector<RenderProgressInfo*> finished;
    bool allDone = true;
    {
        std::lock_guard<std::mutex> lock(_renderProgressDrainLock);
        auto& list = _renderEngine->GetRenderProgressInfo();
        for (auto it = list.begin(); it != list.end();) {
            RenderProgressInfo* rpi = *it;
            if (rpi->completed.load()) {
                finished.push_back(rpi);
                it = list.erase(it);
            } else {
                allDone = false;
                ++it;
            }
        }
        if (_renderProgressDraining != 0) {
            // Another thread is still cleaning up entries it already removed.
            allDone = false;
        }
        _renderProgressDraining += (int)finished.size();
    }

    // Outside the lock: callback() runs host code that can call back in here.
    for (RenderProgressInfo* rpi : finished) {
        rpi->CleanupJobs();
        // The batch's own flag: the engine's job count covers every batch, misses
        // an abort that landed before this one had jobs, and any Render() resets it.
        _lastBatchStopped = rpi->IsStopped();
        if (rpi->callback) rpi->callback(rpi->IsIncomplete());
        delete rpi;
        std::lock_guard<std::mutex> lock(_renderProgressDrainLock);
        --_renderProgressDraining;
    }
    return allDone;
}

bool xLightsShowContext::HandleRenderMemoryWarning(bool mayAbort) {
    if (!_renderEngine) return false;
    std::lock_guard<std::mutex> lock(_renderProgressDrainLock);
    return _renderEngine->HandleMemoryWarning(mayAbort);
}

void xLightsShowContext::ForEachRenderProgress(const std::function<void(RenderProgressInfo*)>& fn) const {
    if (!_renderEngine || !fn) return;
    std::lock_guard<std::mutex> lock(_renderProgressDrainLock);
    for (RenderProgressInfo* rpi : _renderEngine->GetRenderProgressInfo()) {
        if (rpi) fn(rpi);
    }
}

bool xLightsShowContext::AbortRender(int maxTimeMs) {
    if (!_renderEngine) return true;
    if (IsRenderDone()) return true;
    spdlog::info("Aborting rendering ...");
    _renderEngine->SignalAbort();
    if (maxTimeMs <= 0) maxTimeMs = 60000;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(maxTimeMs);
    int loops = 0;
    while (!IsRenderDone() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (++loops % 200 == 0) {
            spdlog::info("    Waiting for renderers to abort. {} left.", (int)_renderEngine->GetRenderProgressInfo().size());
            _renderEngine->LogUnfinishedRenderJobs("Abort");
        }
    }
    return IsRenderDone();
}

void xLightsShowContext::EnsureSequenceDataSized(bool waitForStorage) {
    if (!_sequenceFile) return;
    const unsigned int numFrames =
        (unsigned int)(_sequenceFile->GetSequenceDurationMS() / _sequenceFile->GetFrameMS());
    // Must match xLightsFrame::GetMaxNumChannels: a model can be mapped past the
    // last channel the controllers define, and the buffer has to cover it. Sizing
    // to the controller total alone truncated those models, and the last node
    // straddling the end wrote its tail into the NEXT frame (frames are exactly
    // adjacent), racing that frame's real writer.
    unsigned int numChannels = std::max((uint32_t)_outputManager.GetTotalChannels(),
                                        (uint32_t)(AllModels.GetLastChannel() + 1));
    if (numChannels == 0) numChannels = 1;
    const unsigned int frameTime = (unsigned int)_sequenceFile->GetFrameMS();

    if (_seqData.IsValidData()
        && _seqData.NumChannels() == (unsigned int)roundTo4(numChannels) // as init rounds it
        && _seqData.NumFrames() == numFrames
        && _seqData.FrameTime() == frameTime) {
        return;
    }
    ReinitSeqData(numChannels, numFrames, frameTime, waitForStorage);
}

void xLightsShowContext::OnSequenceSettingsChanged(bool duration, bool /*altTracks*/) {
    if (duration && _sequenceFile) {
        _sequenceElements.SetSequenceEnd(_sequenceFile->GetSequenceDurationMS());
        EnsureSequenceDataSized();
    }
}

bool xLightsShowContext::ReinitSeqData(unsigned int numChannels, unsigned int numFrames, unsigned int frameTime, bool waitForStorage) {
    if (!AbortRender()) {
        spdlog::error("xLightsShowContext: could not abort in-flight render; skipping the seqData reallocation");
        return false;
    }
    _seqData.init(numChannels, numFrames, frameTime, true, waitForStorage);
    OnSequenceDataReinitialized();
    return true;
}

bool xLightsShowContext::CloseSequence() {
    // Drain any in-flight render before destroying the elements / seq data the
    // render workers read (else a use-after-free when opening the next sequence
    // while the first is still rendering). The abort is best-effort: on timeout
    // the workers are still live and still hold raw pointers into this storage,
    // so leak it rather than free it out from under them.
    if (!AbortRender(5000)) {
        spdlog::error("xLightsShowContext: could not abort in-flight render; leaving the sequence data allocated rather than freeing it under a live render job");
        return false;
    }
    _remoteRenders.Reset();
    _renderCache.DetachSequence(&_sequenceElements);
    _sequenceElements.Clear();
    _seqData.Cleanup();
    _seqData.SetLayoutIsNewer(false);
    if (_renderEngine) {
        _renderEngine->ReleaseSetupMemory();
        _renderEngine->ClearSkippedRows();
    }
    _sequenceDoc.reset();
    _sequenceFile.reset();
    return true;
}

void xLightsShowContext::StampLayoutObjectIds(pugi::xml_node root,
                                              std::function<std::string(const std::string&)> const& layoutGroupIdForName) const
{
    if (!root) {
        return;
    }

    // Models, their submodels and groups share one id space, as they do in ModelManager.
    std::unordered_set<std::string> modelIds;
    for (pugi::xml_node mn = root.child("models").child("model"); mn; mn = mn.next_sibling("model")) {
        Model* m = AllModels.GetModel(mn.attribute("name").as_string(""));
        if (m != nullptr && m->GetDisplayAs() == DisplayAsType::ModelGroup) {
            m = nullptr;
        }
        std::string id = m != nullptr ? m->GetObjectId() : std::string();
        if (id.empty()) {
            id = LayoutObjectId::Read(mn);
        }
        LayoutObjectId::Claim(id, modelIds);
        LayoutObjectId::Write(mn, id);
        LayoutObjectId::StampChildren(
            mn, "subModel",
            [m](const std::string& name) {
                Model* sm = m != nullptr ? m->GetSubModel(name) : nullptr;
                return sm != nullptr ? sm->GetObjectId() : std::string();
            },
            modelIds);
    }
    LayoutObjectId::StampChildren(
        root.child("modelGroups"), "modelGroup",
        [this](const std::string& name) {
            Model* g = AllModels.GetModel(name);
            return g != nullptr && g->GetDisplayAs() == DisplayAsType::ModelGroup ? g->GetObjectId() : std::string();
        },
        modelIds);

    std::unordered_set<std::string> objectIds;
    LayoutObjectId::StampChildren(
        root.child("view_objects"), "view_object",
        [this](const std::string& name) {
            ViewObject* vo = AllObjects.GetViewObject(name);
            return vo != nullptr ? vo->GetObjectId() : std::string();
        },
        objectIds);

    std::unordered_set<std::string> viewIds;
    LayoutObjectId::StampChildren(
        root.child("views"), "view",
        [this](const std::string& name) {
            SequenceView* v = _sequenceViewManager.GetView(name);
            return v != nullptr ? v->GetObjectId() : std::string();
        },
        viewIds);

    std::unordered_set<std::string> layoutGroupIds;
    LayoutObjectId::StampChildren(root.child("layoutGroups"), "layoutGroup", layoutGroupIdForName, layoutGroupIds);

    std::unordered_set<std::string> perspectiveIds;
    LayoutObjectId::StampChildren(root.child("perspectives"), "perspective", {}, perspectiveIds);
}

void xLightsShowContext::RenderRemoteRow(SeqObjectId row, int startMS, int endMS, RemoteRenderScheduler::Reason why) {
    Element* el = _sequenceElements.GetElementFromUid(row);
    if (auto* sub = dynamic_cast<SubModelElement*>(el)) {
        el = sub->GetModelElement();
    }
    // A deleted row has nothing left to render; a timing track's dependent
    // models are queued by SequenceElements when the track changes.
    if (el == nullptr || el->GetType() == ElementType::ELEMENT_TYPE_TIMING) {
        return;
    }
    if (why == RemoteRenderScheduler::Reason::Playback || why == RemoteRenderScheduler::Reason::Flush) {
        // Started before playback shows a frame / before the caller goes on.
        RenderEffectForModel(el->GetModelName(), startMS, endMS);
    } else {
        RequestRenderForModel(el->GetModelName(), startMS, endMS);
    }
}

void xLightsShowContext::MarkRemoteChange(const std::vector<SeqObjectId>& rows, int startMS, int endMS) {
    if (_remoteRenders.Mark(rows, startMS, endMS)) {
        // Desktop: keeps its output timer, which drives RemoteRendersIdle, running.
        StartOutputTimer();
    }
}

void xLightsShowContext::SetVisibleTimeRange(int startMS, int endMS) {
    _remoteRenders.SetVisible(startMS, endMS);
}

void xLightsShowContext::RemoteRendersPlaybackStarted(int startMS, int endMS) {
    _remoteRenders.PlaybackStarted(startMS, endMS);
}

void xLightsShowContext::RemoteRendersPlaybackStopped() {
    _remoteRenders.PlaybackStopped();
}

bool xLightsShowContext::RemoteRendersIdle(uint64_t nowMs) {
    if (!_remoteRenders.HasDeferred()) {
        return false;
    }
    return _remoteRenders.Idle(nowMs, IsRenderDone());
}

void xLightsShowContext::FlushRemoteRenders() {
    _remoteRenders.Flush();
}

OutputManager::ChannelRanges xLightsShowContext::SFXOutputBlockedChannels() const {
    OutputManager::ChannelRanges ranges;
    if (_enableSFXOutput) {
        return ranges;
    }
    for (const auto& [name, m] : AllModels) {
        const auto* e = dynamic_cast<const DmxEmitter*>(m);
        if (e != nullptr && e->IsFireMachine()) {
            ranges.emplace_back((int32_t)e->GetFirstChannel(), (int32_t)e->ComputeChannelCount());
            // An arm channel at its own address is outside the model's range.
            if (const int arm = e->GetArmAddressChannel(); arm >= 0) {
                ranges.emplace_back((int32_t)arm, 1);
            }
        }
    }
    return ranges;
}
