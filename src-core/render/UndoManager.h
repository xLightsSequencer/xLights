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

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "SequenceIds.h"

class SequenceElements;
class SequenceCommand;
enum class CommandType : int;
class Effect;
class EffectLayer;
class Element;

enum UNDO_ACTIONS
{
    UNDO_MARKER,   // use this to mark the beginning of a group of actions that should be undone together
    UNDO_EFFECT_ADDED,
    UNDO_EFFECT_DELETED,
    UNDO_EFFECT_MODIFIED,
    UNDO_EFFECT_MOVED,
    UNDO_LAYER_ADDED,
    UNDO_LAYER_REMOVED,
    UNDO_BATCH,    // part of a labelled CommandExecutor batch
};

// Takes over undo and redo while it is installed (UndoManager::SetRedirect):
// a live collaboration session undoes each participant's own committed edits
// instead of the local history. Labels are the full menu text ("Undo: ...").
class IUndoRedirect {
public:
    virtual ~IUndoRedirect() = default;
    virtual bool RedirectUndo() = 0;
    virtual bool RedirectRedo() = 0;
    virtual bool RedirectCanUndo() = 0;
    virtual bool RedirectCanRedo() = 0;
    virtual std::string RedirectUndoString() = 0;
    virtual std::string RedirectRedoString() = 0;
};

// Undo history of a sequence. Each recorded change is stored as the command
// that reverses it; undoing applies those commands (in lenient mode) and
// keeps their inverses for redo. Changes are grouped into steps by markers.
// CommandExecutor records into it.
// Hears every undo / redo replayed on the local stacks (not those a
// redirect takes over). `stepTag` is the tag the step was given with
// TagCurrentStep, 0 for none.
class IUndoReplayListener {
public:
    virtual ~IUndoReplayListener() = default;
    // One recorded inverse was applied; `inverse` is what undoes that.
    virtual void OnReplayApplied(const SequenceCommand& applied, const SequenceCommand& inverse, uint64_t stepTag) = 0;
    // The whole step was replayed.
    virtual void OnStepReplayed(uint64_t stepTag, bool redo) = 0;
};

class UndoManager
{
    public:
        explicit UndoManager(SequenceElements* parent);
        virtual ~UndoManager();
    
        void Clear();
        void ClearRedo();
        void RemoveUnusedMarkers();
        bool ChangeCaptured();
        // False when refused because an undo/redo is already running.
        bool UndoLastStep();
        // Undoes the newest step recorded here even while a redirect is
        // installed (an edit that was never published, so the redirect's own
        // history doesn't have it).
        bool UndoLastStepLocal();
        bool CanUndoLocal();
        bool RedoLastStep();
        void CreateUndoStep();
        bool CanUndo();
        bool CanRedo();
        // Changes whenever a new undo step is started, so a caller can tell
        // whether an operation recorded one.
        unsigned int GetStepSerial() const { return mStepSerial; }
        void SetCaptureUndo( bool value );
        bool GetCaptureUndo() { return mCaptureUndo; }
        void CancelLastStep();
        std::string GetUndoString();
        std::string GetRedoString();

        // Adds a change to the current step: `inverse` undoes a command of type
        // `appliedType` that has just been applied. CommandExecutor uses this;
        // `label` names a batch (appliedType == Batch).
        void RecordInverse(CommandType appliedType, const std::string& label, std::unique_ptr<SequenceCommand> inverse);

        // Memory-cap support (iPad memory-pressure mitigation).
        // When `maxSteps > 0`, starting a step drops the oldest whole
        // steps until at most `maxSteps` remain. 0
        // disables the cap (the default). The redo list isn't capped
        // separately — it's bounded by the undo history that
        // feeds it.
        void SetMaxSteps(size_t maxSteps) { mMaxSteps = maxSteps; EnforceMaxSteps(); }
        size_t GetMaxSteps() const { return mMaxSteps; }

        // Changes whenever the undo history changes (a step or entry is
        // added or removed, undo, redo, clear). Code that keeps adding to
        // the step it recorded last can compare this to know nothing else
        // has been recorded or undone since.
        uint64_t GetHistorySerial() const { return mHistorySerial; }
        // How many steps are on the local undo stack. Unlike the serials it
        // tells a step that stayed from one that was recorded and undone.
        size_t GetUndoStepCount() const {
            size_t n = 0;
            for (const Entry& e : mUndoSteps) {
                if (e.kind == UNDO_MARKER) ++n;
            }
            if (!mUndoSteps.empty() && mUndoSteps.back().kind == UNDO_MARKER) --n;
            return n;
        }

        // The document changed outside undo/redo (recorded or not): drops
        // the redo history, which no longer applies to it.
        void DocumentEdited();
        // For a host that orders the steps recorded here among undo steps of
        // its own (the iPad app): set while it undoes or redoes any of them.
        // The edits that makes only step through its history, so they leave
        // the redo steps here valid.
        void SetHostReplaying(bool replaying) { mHostReplaying = replaying; }
        bool IsReplaying() const { return mReplayDepth > 0; }
        // Whether undoing (or redoing) the next step needs the render stopped
        // first, so a host can stop it before the replay, where waiting may
        // still run the event loop.
        bool NextStepNeedsRenderStopped(bool redo);

        // While a redirect is installed, UndoLastStep / RedoLastStep / CanUndo /
        // CanRedo / GetUndoString / GetRedoString go to it, so every undo entry
        // point of the app follows it without knowing. Edits are still
        // recorded here (edit code inspects the current step), but only the
        // last two steps are kept, since they are never replayed. Installing
        // or removing a redirect clears the history.
        void SetRedirect(IUndoRedirect* redirect);
        // Marks the newest undo step; the tag moves with it between the undo
        // and redo stacks.
        void TagCurrentStep(uint64_t tag);
        // The tag of the step Undo would replay locally (0: none, or no step).
        uint64_t TopStepTag() const;
        void SetReplayListener(IUndoReplayListener* listener) { mReplayListener = listener; }
        IUndoReplayListener* GetReplayListener() const { return mReplayListener; }
        IUndoRedirect* GetRedirect() const { return mRedirect; }

        // Commands whose Apply changes something render threads read without
        // a lock; anything applying them should stop the render first.
        static bool CommandNeedsRenderStopped(const SequenceCommand& cmd);
    protected:
        struct Entry {
            UNDO_ACTIONS kind = UNDO_MARKER;
            std::string label;                      // UNDO_BATCH only
            std::unique_ptr<SequenceCommand> inverse; // null for markers
            uint64_t tag = 0;                       // markers only
        };

        void Push(UNDO_ACTIONS kind, std::unique_ptr<SequenceCommand> inverse, const std::string& label = "");
        void ProcessUndoStep(std::vector<Entry> &fromList, std::vector<Entry> &toList, uint64_t tag = 0);
        bool Replay(std::vector<Entry>& fromList, std::vector<Entry>& toList);
        bool StopRenderIfStepNeeds(const std::vector<Entry>& list);
        static bool StepNeedsRenderStopped(const std::vector<Entry>& list);
        // Drop the oldest whole steps while there are more than
        // `mMaxSteps`. No-op when `mMaxSteps == 0`.
        void EnforceMaxSteps();

    private:
        std::vector<Entry> mUndoSteps;
        std::vector<Entry> mRedoSteps;
        SequenceElements* mParentSequence;
        bool mCaptureUndo;
        size_t mMaxSteps = 0;
        IUndoRedirect* mRedirect = nullptr;
        IUndoReplayListener* mReplayListener = nullptr;
        int mReplayDepth = 0;
        bool mHostReplaying = false;
        uint64_t mHistorySerial = 0;
        unsigned int mStepSerial = 0;


    public:
        // A copy of the redo list: an operation that may roll itself back
        // copies it first (its own step clears it) and restores it when the
        // document ends up as it was.
        class RedoSnapshot {
        public:
            RedoSnapshot() = default;
        private:
            friend class UndoManager;
            std::vector<Entry> steps;
        };
        RedoSnapshot CopyRedo() const;
        // Replaces the redo list with the snapshot.
        void RestoreRedo(RedoSnapshot&& snapshot);
};
