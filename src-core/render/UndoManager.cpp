/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "UndoManager.h"

#include <algorithm>
#include "../render/Effect.h"
#include "../render/EffectLayer.h"
#include "../render/Element.h"
#include "../render/SequenceCommands.h"
#include "../render/SequenceElementCommands.h"
#include "../render/SequenceElements.h"
#include "../render/RenderContext.h"
#include <log.h>

namespace {

UNDO_ACTIONS KindFor(CommandType appliedType) {
    switch (appliedType) {
    case CommandType::AddEffect: return UNDO_EFFECT_ADDED;
    case CommandType::DeleteEffect: return UNDO_EFFECT_DELETED;
    case CommandType::MoveEffect: return UNDO_EFFECT_MOVED;
    case CommandType::ModifyEffect:
    case CommandType::SetLayerName:
    case CommandType::ReplaceLayerContents: return UNDO_EFFECT_MODIFIED;
    case CommandType::AddLayer: return UNDO_LAYER_ADDED;
    case CommandType::RemoveLayer: return UNDO_LAYER_REMOVED;
    case CommandType::PutMedia:
    case CommandType::RemoveMedia:
    case CommandType::RenameMedia: return UNDO_EFFECT_MODIFIED;
    case CommandType::Batch:
    case CommandType::AddElement:
    case CommandType::DeleteElement:
    case CommandType::MoveElement:
    case CommandType::RenameTimingTrack:
    case CommandType::SetTimingFixed:
    case CommandType::SetTag:
    case CommandType::SetSequenceFace:
    case CommandType::SetSongStructure:
    case CommandType::SetElementRenderDisabled:
    case CommandType::RenameModelElement:
    case CommandType::SetEffectSymbol:
    case CommandType::SetEffectSymbolLink:
    case CommandType::SetSequenceSettings: return UNDO_BATCH;
    }
    return UNDO_EFFECT_MODIFIED;
}

// Undoing an add leaves a delete to redo, and so on.
UNDO_ACTIONS Opposite(UNDO_ACTIONS kind) {
    switch (kind) {
    case UNDO_EFFECT_ADDED: return UNDO_EFFECT_DELETED;
    case UNDO_EFFECT_DELETED: return UNDO_EFFECT_ADDED;
    case UNDO_LAYER_ADDED: return UNDO_LAYER_REMOVED;
    case UNDO_LAYER_REMOVED: return UNDO_LAYER_ADDED;
    default: return kind;
    }
}

std::string Describe(const std::string& prefix, UNDO_ACTIONS kind, const std::string& label) {
    switch (kind) {
    case UNDO_EFFECT_DELETED: return prefix + ": Effect(s) Deleted";
    case UNDO_EFFECT_ADDED: return prefix + ": Effect(s) Added";
    case UNDO_EFFECT_MOVED: return prefix + ": Effect(s) Moved";
    case UNDO_EFFECT_MODIFIED: return prefix + ": Effect(s) Modified";
    case UNDO_LAYER_ADDED: return prefix + ": Layer(s) Added";
    case UNDO_LAYER_REMOVED: return prefix + ": Layer(s) Removed";
    case UNDO_BATCH: return label.empty() ? prefix : prefix + ": " + label;
    case UNDO_MARKER: break;
    }
    return prefix;
}

} // namespace

UndoManager::UndoManager(SequenceElements* parent)
: mParentSequence(parent), mCaptureUndo(false)
{
}

UndoManager::~UndoManager() = default;

void UndoManager::SetCaptureUndo( bool value )
{
    mCaptureUndo = value;
}

void UndoManager::RemoveUnusedMarkers()
{
    // delete any marker stragglers
    if (!mUndoSteps.empty() && mUndoSteps.back().kind == UNDO_MARKER) {
        mUndoSteps.pop_back();
        ++mHistorySerial;
    }
}

bool UndoManager::ChangeCaptured()
{
    return !mUndoSteps.empty() && mUndoSteps.back().kind != UNDO_MARKER;
}

void UndoManager::Clear() {
    ++mHistorySerial;
    mUndoSteps.clear();
    ClearRedo();
}

UndoManager::RedoSnapshot UndoManager::CopyRedo() const {
    RedoSnapshot snap;
    snap.steps.reserve(mRedoSteps.size());
    for (const Entry& e : mRedoSteps) {
        Entry c;
        c.kind = e.kind;
        c.label = e.label;
        if (e.inverse) c.inverse = e.inverse->Clone();
        snap.steps.push_back(std::move(c));
    }
    return snap;
}

void UndoManager::RestoreRedo(RedoSnapshot&& snapshot) {
    mRedoSteps = std::move(snapshot.steps);
    ++mHistorySerial;
}

void UndoManager::ClearRedo() {
    mRedoSteps.clear();
}

void UndoManager::DocumentEdited() {
    // Redo entries replay leniently against whatever the document is now, so
    // once it has changed underneath them they could put back effects that
    // overlap the new edit. Edits that undo/redo itself make don't count.
    if (mReplayDepth == 0 && !mHostReplaying && !mRedoSteps.empty()) {
        mRedoSteps.clear();
        ++mHistorySerial;
    }
}

void UndoManager::SetRedirect(IUndoRedirect* redirect)
{
    mRedirect = redirect;
    Clear();
}

bool UndoManager::CanUndo()
{
    if (mRedirect != nullptr) {
        return mRedirect->RedirectCanUndo();
    }
    RemoveUnusedMarkers();
    return !mUndoSteps.empty();
}

bool UndoManager::CanRedo()
{
    if (mRedirect != nullptr) {
        return mRedirect->RedirectCanRedo();
    }
    return !mRedoSteps.empty();
}

void UndoManager::Push(UNDO_ACTIONS kind, std::unique_ptr<SequenceCommand> inverse, const std::string& label)
{
    Entry e;
    e.kind = kind;
    e.label = label;
    e.inverse = std::move(inverse);
    mUndoSteps.push_back(std::move(e));
    ++mHistorySerial;
    // Only a marker (or the first entry) starts a new step.
    if (kind == UNDO_MARKER || mUndoSteps.size() == 1) {
        EnforceMaxSteps();
    }
}

void UndoManager::CreateUndoStep()
{
    if (mReplayDepth > 0) {
        // Starting a step now would put it where the replay is taking entries
        // from (and drop redo), mixing an unrelated edit into the step undone.
        spdlog::warn("UndoManager: ignoring a new undo step started during an undo/redo");
        return;
    }
    ++mStepSerial;
    ClearRedo();
    RemoveUnusedMarkers();
    Push(UNDO_MARKER, nullptr);
}

void UndoManager::RecordInverse(CommandType appliedType, const std::string& label, std::unique_ptr<SequenceCommand> inverse)
{
    Push(KindFor(appliedType), std::move(inverse), label.empty() ? std::string(ElementCommandUndoLabel(appliedType)) : label);
}

void UndoManager::EnforceMaxSteps()
{
    size_t maxSteps = mMaxSteps;
    if (mRedirect != nullptr && (maxSteps == 0 || maxSteps > 2)) {
        maxSteps = 2;
    }
    if (maxSteps == 0) return;  // cap disabled
    // Count and drop whole steps: dropping single entries could cut a step's
    // marker and first entries, and undoing what's left would only revert
    // part of it.
    size_t steps = 0;
    for (size_t i = 0; i < mUndoSteps.size(); ++i) {
        if (i == 0 || mUndoSteps[i].kind == UNDO_MARKER) {
            ++steps;
        }
    }
    while (steps > maxSteps) {
        auto next = std::find_if(mUndoSteps.begin() + 1, mUndoSteps.end(),
                                 [](const Entry& e) { return e.kind == UNDO_MARKER; });
        if (next == mUndoSteps.end()) {
            break;
        }
        mUndoSteps.erase(mUndoSteps.begin(), next);
        --steps;
    }
}

void UndoManager::CancelLastStep() {
    if (!mUndoSteps.empty()) {
        mUndoSteps.pop_back();
        ++mHistorySerial;
    }
}

// Commands whose Apply changes something render threads read without a lock
// (rows they look up by name, names, face definitions). They stop the render
// themselves, but stopping it inside a replay can yield to the event loop
// mid-step (desktop), so the replay stops it once up front instead.
bool UndoManager::CommandNeedsRenderStopped(const SequenceCommand& cmd) {
    switch (cmd.Type()) {
    case CommandType::AddElement:
    case CommandType::DeleteElement:
    case CommandType::RenameTimingTrack:
    case CommandType::RenameModelElement:
    case CommandType::SetSequenceFace:
    case CommandType::RenameMedia:
    case CommandType::SetSequenceSettings: // resizes the render buffer, swaps audio
        return true;
    case CommandType::Batch:
        for (const auto& member : static_cast<const BatchCommand&>(cmd).GetCommands()) {
            if (CommandNeedsRenderStopped(*member)) {
                return true;
            }
        }
        return false;
    default:
        return false;
    }
}

bool UndoManager::StepNeedsRenderStopped(const std::vector<Entry>& list)
{
    for (auto it = list.rbegin(); it != list.rend() && it->kind != UNDO_MARKER; ++it) {
        if (it->inverse && CommandNeedsRenderStopped(*it->inverse)) {
            return true;
        }
    }
    return false;
}

bool UndoManager::NextStepNeedsRenderStopped(bool redo)
{
    if (mRedirect != nullptr) {
        // The redirect stops the render itself, without yielding.
        return false;
    }
    if (!redo) {
        RemoveUnusedMarkers();
    }
    return StepNeedsRenderStopped(redo ? mRedoSteps : mUndoSteps);
}

bool UndoManager::StopRenderIfStepNeeds(const std::vector<Entry>& list)
{
    if (!StepNeedsRenderStopped(list)) {
        return true;
    }
    RenderContext* rc = mParentSequence->GetRenderContext();
    return rc == nullptr || rc->AbortRender();
}

bool UndoManager::UndoLastStep()
{
    if (mRedirect != nullptr) {
        return mRedirect->RedirectUndo();
    }
    return Replay(mUndoSteps, mRedoSteps);
}

bool UndoManager::CanUndoLocal()
{
    RemoveUnusedMarkers();
    return !mUndoSteps.empty();
}

bool UndoManager::UndoLastStepLocal()
{
    return Replay(mUndoSteps, mRedoSteps);
}

bool UndoManager::RedoLastStep()
{
    if (mRedirect != nullptr) {
        return mRedirect->RedirectRedo();
    }
    return Replay(mRedoSteps, mUndoSteps);
}

bool UndoManager::Replay(std::vector<Entry>& fromList, std::vector<Entry>& toList)
{
    // An undo or redo started while one is running (from an event handled
    // while it waits for the render to stop) would take the rest of the
    // running step and interleave the two histories.
    if (mReplayDepth > 0) {
        spdlog::warn("UndoManager: ignoring an undo/redo requested while one is in progress");
        return false;
    }
    ++mReplayDepth;
    struct EndReplay {
        int& depth;
        ~EndReplay() { --depth; }
    } endReplay{ mReplayDepth };
    // A row added while a render still runs could move the views under it, so
    // a step that needs the render stopped waits for it here rather than in
    // the middle of the step, and isn't replayed at all if it won't stop.
    if (!StopRenderIfStepNeeds(fromList)) {
        spdlog::warn("UndoManager: the render did not stop; not replaying the step");
        return false;
    }
    ++mHistorySerial;
    uint64_t tag = 0;
    for (auto it = fromList.rbegin(); it != fromList.rend(); ++it) {
        if (it->kind == UNDO_MARKER) {
            tag = it->tag;
            break;
        }
    }
    Entry marker;
    marker.tag = tag;
    toList.push_back(std::move(marker));
    ProcessUndoStep(fromList, toList, tag);
    if (mReplayListener != nullptr) {
        mReplayListener->OnStepReplayed(tag, &fromList == &mRedoSteps);
    }
    return true;
}

void UndoManager::TagCurrentStep(uint64_t tag)
{
    for (auto it = mUndoSteps.rbegin(); it != mUndoSteps.rend(); ++it) {
        if (it->kind == UNDO_MARKER) {
            it->tag = tag;
            return;
        }
    }
}

uint64_t UndoManager::TopStepTag() const
{
    for (auto it = mUndoSteps.rbegin(); it != mUndoSteps.rend(); ++it) {
        if (it->kind == UNDO_MARKER) {
            return it->tag;
        }
    }
    return 0;
}

void UndoManager::ProcessUndoStep(std::vector<Entry> &fromList, std::vector<Entry> &toList, uint64_t tag)
{
    while (!fromList.empty()) {
        Entry entry = std::move(fromList.back());
        fromList.pop_back();
        if (entry.kind == UNDO_MARKER) {
            break;
        }
        if (!entry.inverse) {
            continue;
        }
        CommandResult result;
        std::unique_ptr<SequenceCommand> redo = entry.inverse->Apply(*mParentSequence, ApplyMode::Lenient, &result);
        if (!redo) {
            spdlog::warn("UndoManager: could not {} {}: {}", (&fromList == &mUndoSteps) ? "undo" : "redo",
                         CommandTypeName(entry.inverse->Type()), result.message);
            continue;
        }
        Entry back;
        back.kind = Opposite(entry.kind);
        back.label = entry.label;
        back.inverse = std::move(redo);
        if (mReplayListener != nullptr) {
            mReplayListener->OnReplayApplied(*entry.inverse, *back.inverse, tag);
        }
        toList.push_back(std::move(back));
    }
}

std::string UndoManager::GetUndoString()
{
    if (mRedirect != nullptr) {
        return mRedirect->RedirectUndoString();
    }
    if (mUndoSteps.empty()) {
        return "Undo";
    }
    return Describe("Undo", mUndoSteps.back().kind, mUndoSteps.back().label);
}

std::string UndoManager::GetRedoString()
{
    if (mRedirect != nullptr) {
        return mRedirect->RedirectRedoString();
    }
    if (mRedoSteps.empty()) {
        return "Redo";
    }
    return Describe("Redo", mRedoSteps.back().kind, mRedoSteps.back().label);
}
