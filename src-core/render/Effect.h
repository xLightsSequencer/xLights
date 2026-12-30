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
#include <map>
#include <optional>
#include <vector>
#include <string>
#include <mutex>

#include "ColorCurve.h"
#include "UtilClasses.h"
#include "../graphics/xlGraphicsAccumulators.h"
#include "Color.h"
#include "SequenceIds.h"
#include "SequenceMutationGuard.h"

class EffectLayer;
class ValueCurve;
class RenderCacheItem;
class RenderBuffer;
class RenderCache;
class Model;
class RenderableEffect;
class RenderContext;
class EffectManager;
class EffectSymbolManager;
class EffectSymbol;

#define EFFECT_NOT_SELECTED     0
#define EFFECT_LT_SELECTED      1
#define EFFECT_RT_SELECTED      2
#define EFFECT_SELECTED         3

// An effect represents a generic effect
class Effect
{
    static bool backgroundDisplayListsEnabled;
    bool mNoBackgroundDisplayList = false;
    int mID = 0;
    SeqObjectId mUid = SeqIds::Next();
    short mEffectIndex = -1;
    std::string *mName = nullptr;
    int mStartTime = 0;
    int mEndTime = 0;
    int mSelected = 0;
    bool mTagged = false;
    bool mProtected = false;
    EffectLayer* mParentLayer = nullptr;
    xlColor mColorMask = xlBLACK;
    mutable std::recursive_mutex settingsLock;
    SettingsMap mSettings;
    SettingsMap mPaletteMap;
    xlColorVector mColors;
    xlColorCurveVector mCC;
    xlDisplayList background;
    RenderCacheItem *mCache = nullptr;
    int64_t _timeToDelete = 0;
    std::string _linkedSymbolId;

    Effect() {}  //don't allow default or copy constructor
    static void ParseColorMap(const SettingsMap &mPaletteMap, xlColorVector &mColors, xlColorCurveVector& mCC);

public:
    Effect(EffectManager* effectManager, EffectLayer* parent, int id, const std::string & name, const std::string &settings, const std::string &palette,
        int startTimeMS, int endTimeMS, int Selected, bool Protected, bool importing = false);
    Effect(const Effect& e);
    virtual ~Effect();

    int GetID() const { return mID; }
    void SetID(int i) { mID = i; }

    // Stable identity (see SequenceIds.h). GetID() is the position in the layer.
    SeqObjectId GetUid() const { return mUid; }
    // Only for restoring an identity onto a re-created effect (undo). The
    // caller guarantees no live effect already holds `uid`.
    void SetUid(SeqObjectId uid);

    bool IsTimeToDelete() const;
    void SetTimeToDelete();

    int GetEffectIndex() const { return mEffectIndex; }
    void SetEffectIndex(int effectIndex);

    const std::string &GetEffectName() const;
    const std::string &GetEffectName(int index) const;
    void SetEffectName(const std::string & name);

    std::string GetDescription() const;
    std::string GetSetting(const std::string& id) const;
    bool SetSetting(const std::string& id, const std::string &v);

    int GetStartTimeMS() const { return mStartTime; }
    void SetStartTimeMS(int startTimeMS);
    int GetEndTimeMS() const { return mEndTime; }
    void SetEndTimeMS(int endTimeMS);
    bool OverlapsWith(int startTimeMS, int EndTimeMS) const;
    bool FilteredIn(const std::string& filterText, bool isFilterTextRegex) const;

    int GetSelected() const { return mSelected; }
    void SetSelected(int selected) { mSelected = selected; }

    // used to tag effects to aid in making sure they don't get processed twice for some actions
    bool GetTagged() const { return mTagged; }
    void SetTagged(bool tagged) { mTagged = tagged; }

    bool GetProtected() const { return mProtected; }
    void SetProtected(bool Protected) {
        XL_SEQ_MUTATION("Effect::SetProtected");
        mProtected = Protected;
    }

    // Symbol linking - allows effects to be linked to reusable EffectSymbol definitions.
    bool IsLinkedToSymbol() const { return !_linkedSymbolId.empty(); }
    const std::string& GetLinkedSymbolId() const { return _linkedSymbolId; }
    void LinkToSymbol(const std::string& symbolId);
    void UnlinkFromSymbol();
    // Changes only the link (empty unlinks); the effect's type, settings and
    // palette are left alone. An id the sequence has no symbol for unlinks.
    void SetLinkedSymbolId(const std::string& symbolId);
    // Called when the effect is removed from its layer: it stops receiving
    // symbol changes but keeps its link id (an undo re-adds it from its
    // settings, link included).
    void DetachFromSymbolManager();
    void ApplySymbolSettings(const EffectSymbol* symbol);
    void HandlePastedSymbolLink();

    // Suppresses the outward half of symbol propagation (effect -> symbol ->
    // every other linked effect) on this thread. Linking still applies the
    // symbol's settings *to* the effect; only the fan-out is skipped.
    //
    // Sequence load must hold this: effects are linked one at a time, and each
    // link would otherwise fan out to every sibling already registered, making
    // the load O(K^2) in re-parses and, on desktop, posting K(K-1) render
    // events per symbol. The file is already consistent with the symbol, so
    // the fan-out is pure waste. See SequenceElements::LoadEffects.
    class ScopedSymbolPropagationSuppressor {
    public:
        ScopedSymbolPropagationSuppressor();
        ~ScopedSymbolPropagationSuppressor();
        ScopedSymbolPropagationSuppressor(const ScopedSymbolPropagationSuppressor&) = delete;
        ScopedSymbolPropagationSuppressor& operator=(const ScopedSymbolPropagationSuppressor&) = delete;
    private:
        bool _prev;
    };

    bool IsModelRenderDisabled() const;
    bool IsEffectRenderDisabled() const;
    bool IsRenderDisabled() const;
    void SetEffectRenderDisabled(bool disabled);

    bool IsLocked() const;
    void SetLocked(bool lock);

    EffectLayer* GetParentEffectLayer() const { return mParentLayer; }
    void SetParentEffectLayer(EffectLayer* parent) { mParentLayer = parent; }

    void IncrementChangeCount();

    std::string GetSettingsAsString() const;
    std::string GetSettingsAsJSON() const;
    void SetSettings(const std::string &settings, bool keepxsettings, bool json = false);
    bool SettingsChanged(const std::string& settings);
    void ApplySetting(const std::string& id, const std::string& value, ValueCurve* vc, const std::string& vcid);
    bool UsesColour(const std::string& from);
    int ReplaceColours(RenderContext* ctx, const std::string& from, const std::string& to);
    void PressButton(RenderableEffect* re, const std::string& id);
    const SettingsMap &GetSettings() const { return mSettings; }
    void CopySettingsMap(SettingsMap &target, bool stripPfx = false) const;
    // Both maps as they are now, read under the settings lock.
    void SnapshotMaps(SettingsMap& settings, SettingsMap& palette) const;
    void FixBuffer(const Model* m);
    bool IsPersistent() const;

    const xlColorVector &GetPalette() const { return mColors; }
    int GetPaletteSize() const { return mColors.size(); }
    const SettingsMap &GetPaletteMap() const { return mPaletteMap; }
    std::string GetPaletteAsString() const;
    std::string GetPaletteAsJSON() const;
    void SetPalette(const std::string& i);
    void SetColourOnlyPalette(const std::string& i, bool json = false, bool keepCheckboxes = false);
    void CopyPalette(xlColorVector &target, xlColorCurveVector& newcc) const;
    // Key-level edits: a value sets the key, std::nullopt removes it. Returns
    // true (and marks the effect changed) if anything actually changed.
    bool ApplySettingChanges(const std::map<std::string, std::optional<std::string>>& changes);
    bool ApplyPaletteChanges(const std::map<std::string, std::optional<std::string>>& changes);
    void EraseSettingsStartingWith(const std::string& s);
    void ErasePalette();
    void EraseColourSettings();

    /* Do NOT call these on any thread other than the main thread */
    SettingsMap &GetSettings() { return mSettings; }
    xlColorVector &GetPalette() { return mColors; }
    SettingsMap &GetPaletteMap() { return mPaletteMap; }
    void PaletteMapUpdated();

    xlDisplayList &GetBackgroundDisplayList() { return background; }
    const xlDisplayList &GetBackgroundDisplayList() const { return background; }
    bool HasBackgroundDisplayList() const {
        if (IsBackgroundDisplayListEnabled()) {
            std::lock_guard<std::recursive_mutex> lock(background.lock);
            return !background.empty();
        }
        return false;
    }

    xlColor* GetColorMask() {
        if (mColorMask.IsNilColor()) {
            return nullptr;
        }
        return &mColorMask;
    }
    void SetColorMask(xlColor colorMask) { mColorMask = colorMask; }

    //gets the cached frame.   Returns true if the frame was filled into the buffer
    bool GetFrame(RenderBuffer &buffer, RenderCache &renderCache, const SettingsMap &settings);
    void AddFrame(RenderBuffer &buffer, RenderCache &renderCache);
    void PurgeCache(bool deleteCachefile = false);
    // For readers that must not wait for the settings, such as the render cache's
    // cleanup: a render holding them may be waiting for the cache's lock.
    std::unique_lock<std::recursive_mutex> TryLockSettings() const { return std::unique_lock<std::recursive_mutex>(settingsLock, std::try_to_lock); }
    
    
    // The grid preference: on or off for every effect.
    static void EnableBackgroundDisplayLists(bool b) { backgroundDisplayListsEnabled = b; }
    static bool AreBackgroundDisplayListsEnabled() { return backgroundDisplayListsEnabled; }
    // Turns it off for this effect alone (a render temporary that is deleted after the frame).
    void DisableBackgroundDisplayList() { mNoBackgroundDisplayList = true; }
    bool IsBackgroundDisplayListEnabled() const { return backgroundDisplayListsEnabled && !mNoBackgroundDisplayList; }
};

// A just-added effect with no palette (a key binding, Find Command, the effect wheel or
// the Touch Bar makes one) takes the colours ticked in the Colors panel. A pasted effect
// or one dropped from the toolbar arrives with its palette and keeps it.
[[nodiscard]] inline bool NewEffectNeedsPanelPalette(bool isNew, const Effect& effect) {
    return isNew && effect.GetPaletteMap().empty();
}

bool operator<(const Effect &e1, const Effect &e2);
