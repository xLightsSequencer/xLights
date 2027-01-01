/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#include "Effect.h"
#include <set>
#include "EffectLayer.h"
#include "Element.h"
#include "SequenceElements.h"
#include "EffectSymbol.h"
#include "EffectSymbolManager.h"
#include "RenderContext.h"
#include "../effects/EffectManager.h"
#include "ColorCurve.h"
#include "UtilFunctions.h"
#include "ValueCurve.h"
#include "UtilClasses.h"
#include "RenderCache.h"
#include "../models/Model.h"
#include "../effects/RenderableEffect.h"
#include "utils/ExternalHooks.h"

#include <cassert>
#include <filesystem>
#include <chrono>
#include <unordered_map>
#include <map>
#include <algorithm>
#include <regex>

#include <log.h>

class ControlRenameMap
{
public:
    ControlRenameMap()
    {
        data["E_TEXTCTRL_Morph_Start_X1"] = "";
        data["E_TEXTCTRL_Morph_Start_Y1"] = "";
        data["E_TEXTCTRL_Morph_Start_X2"] = "";
        data["E_TEXTCTRL_Morph_Start_Y2"] = "";
        data["E_TEXTCTRL_MorphStartLength"] = "";
        data["E_TEXTCTRL_Morph_End_X1"] = "";
        data["E_TEXTCTRL_Morph_End_Y1"] = "";
        data["E_TEXTCTRL_Morph_End_X2"] = "";
        data["E_TEXTCTRL_Morph_End_Y2"] = "";
        data["E_TEXTCTRL_MorphEndLength"] = "";
        data["E_TEXTCTRL_MorphDuration"] = "";
        data["E_TEXTCTRL_MorphAccel"] = "";
        data["E_TEXTCTRL_Pictures_GifSpeed"] = "";
        data["E_TEXTCTRL_PicturesXC"] = "";
        data["E_TEXTCTRL_PicturesYC"] = "";
        data["E_CHECKBOX_MorphUseHeadStartColor"] = "";
        data["E_CHECKBOX_MorphUseHeadEndColor"] = "";
        data["E_SLIDER_Chase_Spacing1"] = "";
        data["E_CHECKBOX_Shimmer_Blink_Timing"] = "";
        data["E_SLIDER_Shimmer_Blinks_Per_Row"] = "";

        data["E_NOTEBOOK_Text1"] = "";
        data["E_FILEPICKER_Pictures_Filename"] = "E_TEXTCTRL_Pictures_Filename";
        data["E_TEXTCTRL_Text_Font1"] = "E_FONTPICKER_Text_Font1";
        data["E_TEXTCTRL_Text_Font2"] = "E_FONTPICKER_Text_Font2";
        data["E_TEXTCTRL_Text_Font3"] = "E_FONTPICKER_Text_Font3";
        data["E_TEXTCTRL_Text_Font4"] = "E_FONTPICKER_Text_Font4";

        data["E_CHOICE_CoroFaces_Phoneme"] = "E_CHOICE_Faces_Phoneme";
        data["E_CHOICE_CoroFaces_Eyes"] = "E_CHOICE_Faces_Eyes";
        data["E_CHOICE_CoroFaces_EyeBlinkFrequency"] = "E_CHOICE_Faces_EyeBlinkFrequency";
        data["E_CHECKBOX_CoroFaces_Outline"] = "E_CHECKBOX_Faces_Outline";
        data["E_CHECKBOX_CoroFaces_InPapagayo"] = "";
        data["E_CHECKBOX_Faces_InPapagayo"] = "";
        data["E_CHOICE_CoroFaces_TimingTrack"] = "E_CHOICE_Faces_TimingTrack";
        data["E_CHOICE_CoroFaces_FaceDefinition"] = "E_CHOICE_Faces_FaceDefinition";

        data["T_SLIDER_EffectBlur"] = "B_SLIDER_Blur";
        data["B_SLIDER_EffectBlur"] = "B_SLIDER_Blur";
    }
    const void map(std::string &n) const
    {
        std::unordered_map<std::string, std::string>::const_iterator it = data.find(n);
        if (it != data.end())
        {
            n = it->second;
        }
    }
private:
    std::unordered_map<std::string, std::string> data;
};

void SettingsMap::RemapChangedSettingKey(std::string &n,  std::string &value)
{
    static const ControlRenameMap Remaps;
    Remaps.map(n);
}

bool rangesort(const std::pair<int, int> first, const std::pair<int, int> second)
{
    if (first.first == second.first)
    {
        return first.second < second.second;
    }

    return first.first < second.first;
}

void RangeAccumulator::ResolveOverlaps(int minSeparation)
{
    _ranges.sort(rangesort);

    auto it1 = _ranges.begin();
    auto it2 = it1;

    while (it1 != _ranges.end())
    {
        ++it2;
        if (it2 != _ranges.end())
        {
            if (it2->first - minSeparation <= it1->second)
            {
                if (it1->second < it2->second)
                {
                    it1->second = it2->second;
                }
                _ranges.erase(it2);
                it2 = it1;
                continue;
            }
        }
        ++it1;
    }
}

void RangeAccumulator::Add(int low, int high)
{
    _ranges.push_back(std::pair<int, int>(low, high));
}

static std::vector<std::string> CHECKBOX_IDS {
    "C_CHECKBOX_Palette1", "C_CHECKBOX_Palette2", "C_CHECKBOX_Palette3",
    "C_CHECKBOX_Palette4", "C_CHECKBOX_Palette5", "C_CHECKBOX_Palette6",
    "C_CHECKBOX_Palette7", "C_CHECKBOX_Palette8"
};

static std::vector<std::string> BUTTON_IDS {
    "C_BUTTON_Palette1", "C_BUTTON_Palette2", "C_BUTTON_Palette3",
    "C_BUTTON_Palette4", "C_BUTTON_Palette5", "C_BUTTON_Palette6",
    "C_BUTTON_Palette7", "C_BUTTON_Palette8"
};

void Effect::ParseColorMap(const SettingsMap &mPaletteMap, xlColorVector &mColors, xlColorCurveVector& mCC) {
    mColors.clear();
    mCC.clear();
    if (!mPaletteMap.empty()) {
        int sz = BUTTON_IDS.size();
        for (int x = 0; x < sz; ++x) {
            if (mPaletteMap.GetBool(CHECKBOX_IDS[x])) {
                if (ColorCurve::IsColorCurve(mPaletteMap[BUTTON_IDS[x]]))
                {
                    mCC.push_back(ColorCurve(mPaletteMap[BUTTON_IDS[x]]));
                    ColorCurve cv = ColorCurve(mPaletteMap[BUTTON_IDS[x]]);
                    mColors.push_back(cv.GetValueAt(0));
                }
                else
                {
                    mCC.push_back(ColorCurve());
                    mColors.push_back(xlColor(mPaletteMap[BUTTON_IDS[x]]));
                }
            }
        }
    }
}

#pragma region Constructors and Destructors

bool Effect::backgroundDisplayListsEnabled = true;



// Used to create a temp copy of the effect in rendering only
Effect::Effect(const Effect& ef)
{
    mIsCopy = true;
    mID = ef.mID;
    mUid = ef.mUid;
    mEffectIndex = ef.mEffectIndex;
    // Owned: the copy deletes its own name, so it can't share the source's.
    mName = ef.mName != nullptr ? new std::string(*ef.mName) : nullptr;
    mStartTime = ef.mStartTime;
    mEndTime = ef.mEndTime;
    mParentLayer = ef.mParentLayer;
    mColorMask = ef.mColorMask;
    {
        // Made on a render thread while the source can be edited.
        std::unique_lock<std::recursive_mutex> lock(ef.settingsLock);
        mSettings = ef.mSettings;
        mPaletteMap = ef.mPaletteMap;
        mColors = ef.mColors;
        mCC = ef.mCC;
    }

    // Deliberately NOT copying _linkedSymbolId. This copy is a short-lived
    // render temporary (RenderEngine's `new Effect(*ef)`) that is never passed
    // to RegisterLinkedEffect, so it owns no entry in the symbol manager. If it
    // carried the id, ~Effect would call UnregisterLinkedEffect from a render
    // worker thread — mutating the shared multimap for an entry it never owned,
    // and matching a live effect outright whenever the allocator reused the
    // address. It would also let IncrementChangeCount fan symbol changes out
    // off the main thread. Render reads mSettings/mPaletteMap, never the id.
}

Effect::Effect(EffectManager* effectManager, EffectLayer* parent,int id, const std::string & name, const std::string &settings, const std::string &palette, int startTimeMS, int endTimeMS, int Selected, bool Protected, bool importing) :
    mID(id), mEffectIndex(-1), mName(nullptr),
      mStartTime(startTimeMS), mEndTime(endTimeMS), mSelected(Selected), mTagged(false), mProtected(Protected), mParentLayer(parent), mCache(nullptr)
{
    //

    mColorMask = xlColor::NilColor();
    mEffectIndex = (parent->GetParentElement() == nullptr) ? -1 : parent->GetParentElement()->GetSequenceElements()->GetEffectManager().GetEffectIndex(name);
    mSettings.Parse(effectManager, settings, name);

    Element* parentElement = parent->GetParentElement();
    if (!importing && parentElement != nullptr) {
        Model* model = parentElement->GetSequenceElements()->GetRenderContext()->GetModel(parentElement->GetFullName());
        FixBuffer(model);
    }

    // Fixes an erroneous blank settings created by using:
    //  settings["key"] == "test val"
    // code which as a side effect creates a blank value under the key
    // an example of this is fix to issue #622
    if (mSettings.Get("T_CHOICE_Out_Transition_Type", "XXX") == "") {
        mSettings.erase("T_CHOICE_Out_Transition_Type");
    }
    if (mSettings.Get("Converted", "XXX") == "") {
        mSettings.erase("Converted");
    }

    // check for any other odd looking blank settings
    //for (const auto& it : mSettings)
    //{
    //    if (it.second == "")
    //    {
    //        spdlog::warn("Effect '{}' on model '{}' at time '{}' has setting '{}' with a blank value.",
    //            (const char *)name.c_str(),
    //            (const char *)(parent->GetParentElement() == nullptr ? "" : parent->GetParentElement()->GetName().c_str()),
    //            FORMATTIME(startTimeMS),
    //            (const char *)it.first.c_str()
    //            );
    //    }
    //}

    if (mEndTime < mStartTime) {
        //should never happend, but if we load something with invalid times, make sure we can at least
        //show/select/delete the effect
        int tmp = mStartTime;
        mStartTime = mEndTime;
        mEndTime = tmp;
    }
    if (mEffectIndex == -1) {
        mName = new std::string(name);
    }

    mPaletteMap.Parse(effectManager, palette, name);
    ParseColorMap(mPaletteMap, mColors, mCC);
}

Effect::~Effect()
{
    if (!_linkedSymbolId.empty() && mParentLayer != nullptr) {
        Element* parentElement = mParentLayer->GetParentElement();
        if (parentElement != nullptr) {
            SequenceElements* seqElements = parentElement->GetSequenceElements();
            if (seqElements != nullptr) {
                seqElements->GetEffectSymbolManager().UnregisterLinkedEffect(this);
            }
        }
    }
    if (mCache) {
        mCache->Delete();
        mCache = nullptr;
    }
    if (mName != nullptr)
    {
        delete mName;
    }
}

#pragma endregion

void Effect::SetUid(SeqObjectId uid)
{
    if (uid == mUid) {
        return;
    }
    SeqObjectId old = mUid;
    mUid = uid;
    if (mParentLayer != nullptr) {
        mParentLayer->EffectUidChanged(this, old);
    }
}

void Effect::SetTimeToDelete()
{
    // we can delete the effect 1 minute later ... this tries to guarantee all dangling pointers are gone at the expense of some memory use
    // I suspect this is a key reason for some of the crashes
    _timeToDelete = GetCurrentTimeMillis() + 60000;
}

bool Effect::IsTimeToDelete() const
{
    assert(_timeToDelete != 0);
    return GetCurrentTimeMillis() > _timeToDelete;
}

void Effect::SetEffectIndex(int effectIndex)
{
    XL_SEQ_MUTATION("Effect::SetEffectIndex");
    if (mEffectIndex != effectIndex) {
        mEffectIndex = effectIndex;
        IncrementChangeCount();
        background.LockedClear();
    }
}

const std::string& Effect::GetEffectName() const
{
    

    if (mName != nullptr) {
        return *mName;
    }

    if (GetParentEffectLayer() == nullptr) {
        spdlog::critical("Call to Effect::GetEffectName() called but parent effect layer was null ... this will crash.");
        assert(false);
    }
    
    return GetParentEffectLayer()->GetParentElement()->GetSequenceElements()->GetEffectManager().GetEffectName(mEffectIndex);
}

const std::string& Effect::GetEffectName(int index) const
{
    
    if (GetParentEffectLayer() == nullptr) {
        // This really should never happen ... we should be digging into why it does
        spdlog::critical("Call to Effect::GetEffectName(int) called but parent effect layer was null ... this will crash.");
        assert(false);
    }

    if (index < 0) {
        return GetParentEffectLayer()->GetParentElement()->GetSequenceElements()->GetEffectManager().GetEffectName(mEffectIndex);
    }
    return GetParentEffectLayer()->GetParentElement()->GetSequenceElements()->GetEffectManager().GetEffectName(index);
}

void Effect::SetEffectName(const std::string & name)
{
    XL_SEQ_MUTATION("Effect::SetEffectName");
    int idx = GetParentEffectLayer()->GetParentElement()->GetSequenceElements()->GetEffectManager().GetEffectIndex(name);
    if (mEffectIndex != idx || mEffectIndex == -1) {
        mEffectIndex = idx;
        if (mName != nullptr) {
            delete mName;
            mName = nullptr;
        }
        if (mEffectIndex == -1) {
            mName = new std::string(name);
        }
        IncrementChangeCount();
        background.LockedClear();
    }
}

std::string Effect::GetSetting(const std::string& id) const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    if (mSettings.Contains(id)) {
        return mSettings[id];
    }
    return "";
}

bool Effect::SetSetting(const std::string& id, const std::string &v)
{
    XL_SEQ_MUTATION("Effect::SetSetting");
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    if (!mSettings.Contains(id) || mSettings[id] != v) {
        mSettings[id] = v;
        IncrementChangeCount();
        return true;
    }
    return false;
}

std::string Effect::GetDescription() const
{
        return GetSetting("X_Effect_Description");
}

// A symbol captures an effect's *settings*, not where it sits on the timeline,
// so moving or resizing an effect must not fan out to its linked siblings.
// Without the suppressor a single drag ran CopyFromEffect plus a full
// settings+palette re-parse on every sibling and posted one render event each,
// twice over (start and end) — seconds of frozen UI per drag on a symbol with
// a few hundred links. The layer's own dirty-marking still happens, so this
// effect re-renders normally.
void Effect::SetStartTimeMS(int startTimeMS)
{
    XL_SEQ_MUTATION("Effect::SetStartTimeMS");
    assert(!IsLocked());

    ScopedSymbolPropagationSuppressor noFanOut;
    if (startTimeMS > mStartTime) {
        IncrementChangeCount();
        mStartTime = startTimeMS;
    } else {
        mStartTime = startTimeMS;
        IncrementChangeCount();
    }
}

void Effect::SetEndTimeMS(int endTimeMS)
{
    XL_SEQ_MUTATION("Effect::SetEndTimeMS");
    assert(!IsLocked());

    ScopedSymbolPropagationSuppressor noFanOut;
    if (endTimeMS < mEndTime) {
        IncrementChangeCount();
        mEndTime = endTimeMS;
    } else {
        mEndTime = endTimeMS;
        IncrementChangeCount();
    }
}

bool Effect::OverlapsWith(int startTimeMS, int EndTimeMS) const
{
    return (startTimeMS < GetEndTimeMS() && EndTimeMS > GetStartTimeMS());
}

bool Effect::FilteredIn(const std::string& filterText, bool isFilterTextRegex) const {
    if (filterText == "")
        return true;

    const std::string name = GetEffectName();

    if (name == "")
        return false;

    if (isFilterTextRegex) {
        std::regex r(filterText, std::regex_constants::extended);
        if (std::regex_search(name, r))
            return true;
    } else {
        // tokenise the label and then check if any match the filter
        const std::string tokens = ": ;,";
        char n[4096] = { 0 };
        strncpy(n, name.c_str(), sizeof(n) - 1);
        const char* token = strtok(n, tokens.c_str());
        while (token != nullptr) {
            if (filterText == token)
                return true;
            token = strtok(nullptr, tokens.c_str());
        }

        const std::string search = ";" + filterText + ";";
        const std::string needle = ";" + name + ";";
        return search.find(needle) != std::string::npos;
    }

    return false;
}

bool Effect::IsModelRenderDisabled() const
{
    Element* e = GetParentEffectLayer()->GetParentElement();
    if (e != nullptr) {
        return e->IsRenderDisabled();
    }
    return false;
}

bool Effect::IsEffectRenderDisabled() const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    return mSettings.Contains("X_Effect_RenderDisabled");
}

bool Effect::IsRenderDisabled() const
{
    if (IsModelRenderDisabled())
        return true;
    return IsEffectRenderDisabled();
}

void Effect::SetEffectRenderDisabled(bool disabled)
{
    XL_SEQ_MUTATION("Effect::SetEffectRenderDisabled");
    std::unique_lock<std::recursive_mutex> getlock(settingsLock);
    if (disabled) {
        mSettings["X_Effect_RenderDisabled"] = "True";
    }
    else {
        mSettings.erase("X_Effect_RenderDisabled");
    }
}

bool Effect::IsLocked() const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    return mSettings.Contains("X_Effect_Locked");
}

void Effect::SetLocked(bool lock)
{
    XL_SEQ_MUTATION("Effect::SetLocked");
    std::unique_lock<std::recursive_mutex> getlock(settingsLock);
    if (lock)
    {
        mSettings["X_Effect_Locked"] = "True";
    }
    else
    {
        mSettings.erase("X_Effect_Locked");
    }
}

// Guard against recursive symbol propagation when an effect's change is mirrored
// to its symbol and back out to other linked effects.
static thread_local bool s_propagatingSymbolChanges = false;

Effect::ScopedSymbolPropagationSuppressor::ScopedSymbolPropagationSuppressor()
    : _prev(s_propagatingSymbolChanges)
{
    s_propagatingSymbolChanges = true;
}

Effect::ScopedSymbolPropagationSuppressor::~ScopedSymbolPropagationSuppressor()
{
    s_propagatingSymbolChanges = _prev;
}

void Effect::IncrementChangeCount()
{
    mParentLayer->IncrementChangeCount(GetStartTimeMS(), GetEndTimeMS());
    {
        std::unique_lock<std::recursive_mutex> lock(settingsLock);
        if (mCache) {
            mCache->Delete();
            mCache = nullptr;
        }
    }

    if (!s_propagatingSymbolChanges && IsLinkedToSymbol() && mParentLayer != nullptr) {
        Element* parentElement = mParentLayer->GetParentElement();
        if (parentElement != nullptr) {
            SequenceElements* seqElements = parentElement->GetSequenceElements();
            if (seqElements != nullptr) {
                EffectSymbolManager& symbolManager = seqElements->GetEffectSymbolManager();
                EffectSymbol* symbol = symbolManager.GetSymbol(_linkedSymbolId);
                if (symbol != nullptr) {
                    // Restore the prior value rather than clearing: the guard now
                    // has a second writer (ScopedSymbolPropagationSuppressor), so
                    // clearing it here would silently drop an outer suppression.
                    bool prevPropagating = s_propagatingSymbolChanges;
                    s_propagatingSymbolChanges = true;

                    symbol->CopyFromEffect(this);

                    std::vector<Effect*> linkedEffects = symbolManager.GetLinkedEffects(_linkedSymbolId);
                    for (Effect* effect : linkedEffects) {
                        if (effect != this && effect != nullptr) {
                            effect->ApplySymbolSettings(symbol);
                        }
                    }

                    s_propagatingSymbolChanges = prevPropagating;

                    // Coalesce the render requests per model rather than per
                    // effect. A symbol reused a few hundred times still spans
                    // only a handful of models, so the naive per-effect loop
                    // queued one render job per linked effect (986 on a real
                    // sequence across 5 models), and each job pays a full
                    // RenderJob + PixelBuffer::InitBuffer setup. That setup
                    // dominates, so one widened job per model is far cheaper
                    // than many narrow ones — this is also what
                    // RenderDirtyModels does for every ordinary edit.
                    RenderContext* ctx = seqElements->GetRenderContext();
                    if (ctx != nullptr) {
                        std::map<std::string, std::pair<int, int>> perModel;
                        for (Effect* effect : linkedEffects) {
                            if (effect != this && effect != nullptr) {
                                EffectLayer* el = effect->GetParentEffectLayer();
                                if (el != nullptr && el->GetParentElement() != nullptr) {
                                    const std::string& mn = el->GetParentElement()->GetModelName();
                                    int s = effect->GetStartTimeMS();
                                    int e = effect->GetEndTimeMS();
                                    auto it = perModel.find(mn);
                                    if (it == perModel.end()) {
                                        perModel.emplace(mn, std::make_pair(s, e));
                                    } else {
                                        it->second.first = std::min(it->second.first, s);
                                        it->second.second = std::max(it->second.second, e);
                                    }
                                }
                            }
                        }
                        for (const auto& [modelName, range] : perModel) {
                            // Async: must NOT render synchronously here — we hold
                            // this effect's settingsLock, and the render workers
                            // would deadlock waiting for it (the indefinite hang
                            // when changing a linked effect's color to a gradient).
                            ctx->RequestRenderForModel(modelName, range.first, range.second);
                        }
                    }
                }
            }
        }
    }
}

std::string Effect::GetSettingsAsString() const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    std::string result = mSettings.AsString();
    if (!_linkedSymbolId.empty()) {
        if (!result.empty()) {
            result += ",";
        }
        result += "X_LinkedSymbolId=" + _linkedSymbolId;
    }
    return result;
}

std::string Effect::GetSettingsAsJSON() const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    return mSettings.AsJSON();
}

void Effect::SetSettings(const std::string& settings, bool keepxsettings, bool json) {
    XL_SEQ_MUTATION("Effect::SetSettings");
    std::unique_lock<std::recursive_mutex> lock(settingsLock);

    auto old = GetSettingsAsString();

    SettingsMap x;
    if (keepxsettings) {
        for (const auto& it : mSettings) {
            if (it.first.size() > 2 && it.first[0] == 'X' && it.first[1] == '_') {
                x[it.first] = it.second;
            }
        }
    }
    json ? mSettings.ParseJson(nullptr, settings, "") : mSettings.Parse(nullptr, settings, "");
    if (keepxsettings) {
        for (const auto& it : x) {
            mSettings[it.first] = it.second;
        }
    }

    if (old != GetSettingsAsString()) {
        IncrementChangeCount();
    }
}

// this is not sensitive to the order of the settings in the string ... it compares the effect settings with the provide settings string and return true if anything has changed
bool Effect::SettingsChanged(const std::string& settings)
{
    SettingsMap x;
    x.Parse(nullptr, settings, "");

    if (mSettings.size() != x.size())
        return true;

    for (const auto& it: mSettings) {
        if (it.second != x[it.first])
            return true;
    }

    return false;
}

void Effect::PressButton(RenderableEffect* re, const std::string& id)
{
    XL_SEQ_MUTATION("Effect::PressButton");
    bool changed = false;
    if (StartsWith(id, "E_"))
    {
        changed = re->PressButton(id, mPaletteMap, mSettings);
    }
    else
    {
        // all other button press changes need to be handled here
    }

    if (changed) IncrementChangeCount();
}

void Effect::ApplySetting(const std::string& id, const std::string& value, ValueCurve* vc, const std::string& vcid)
{
    XL_SEQ_MUTATION("Effect::ApplySetting");
    
    if (StartsWith(id, "C_"))
    {
        if (vc != nullptr && vc->IsActive())
        {
            mPaletteMap[vcid] = vc->Serialise();
        }
        else
        {
            mPaletteMap.erase(vcid);
            mPaletteMap[id] = value;
        }
    }
    else
    {
        if (vc != nullptr && vc->IsActive())
        {
            mSettings[vcid] = vc->Serialise();
        }
        else
        {
            mSettings.erase(vcid);

            if (Contains(id, "FILEPICKER")) {
                std::string realid = id.substr(0, id.length() - 3);
                if (EndsWith(id, "_FN")) {
                    mSettings[realid] = value;
                } else if (EndsWith(id, "_PN")) {
                    if (mSettings.Contains(realid) && mSettings.Get(realid, "") != "") {
                        std::string origName = mSettings[realid];
                        // Normalize Windows backslashes for cross-platform path parsing
                        if (origName.size() > 1 && origName[1] == ':') {
                            Replace(origName, "\\", "/");
                        }
                        std::filesystem::path fn(origName);
                        std::string newName = (std::filesystem::path(value) / fn.filename()).string();
                        mSettings[realid] = newName;
                    }
                }
                else if (EndsWith(id, "_SF")) {
                    if (mSettings.Contains(realid) && mSettings.Get(realid, "") != "") {

                        // This moves through all possible options to locate the file relative to the provided show folder.
                        // This will be the deepest path possible ... so if the file exists in multiple locations it will find the
                        // deepest valid path
                        // This only updates the path if we find the file ... if not found there will be no errors but it will log the issue
                        std::string origName = mSettings[realid];
                        // Normalize Windows backslashes for cross-platform path parsing
                        if (origName.size() > 1 && origName[1] == ':') {
                            Replace(origName, "\\", "/");
                        }
                        std::filesystem::path fn(origName);

                        auto file = fn.filename().string();
                        // Collect directory components (skip root/drive elements)
                        std::vector<std::string> dirs;
                        for (const auto& part : fn.parent_path()) {
                            std::string s = part.string();
                            if (!s.empty() && s != "/" && s.find(':') == std::string::npos) {
                                dirs.push_back(s);
                            }
                        }
                        for (size_t i = 0; i < dirs.size(); i++)
                        {
                            std::filesystem::path pth(value);
                            for (size_t j = i; j < dirs.size(); j++) {
                                pth /= dirs[j];
                            }
                            pth /= file;
                            if (FileExists(pth.string())) {
                                // found it
                                mSettings[realid] = pth.string();
                                break;
                            }
                        }
                        if (origName == mSettings[realid] && !FileExists(origName)) {
                            spdlog::warn("Unable to correct show folder '{}' : '{}' to '{}'", (const char*)realid.c_str(), (const char*)origName.c_str(), (const char*)value.c_str());
                        }
                    }
                }
            } else {
                mSettings[id] = value;
            }
        }
    }
    IncrementChangeCount();
}

bool Effect::UsesColour(const std::string& from)
{
    for (auto it : mPaletteMap) {
        if (StartsWith(it.first, "C_BUTTON")) { // only check the colours
            if (Lower(it.second) == Lower(from)) { // check the colours match
                std::string setting = "C_CHECKBOX" + it.first.substr(8);
                if (mPaletteMap.Get(setting, "0") == "1") { // check the colours checkbox is checked
                    return true;
                }
            }
        }
    }
    return false;
}

int Effect::ReplaceColours(RenderContext* ctx, const std::string& from, const std::string& to)
{
    XL_SEQ_MUTATION("Effect::ReplaceColours");
    int res = 0;
    for (auto it : mPaletteMap) {
        if (StartsWith(it.first, "C_BUTTON")) {
            if (Lower(it.second) == Lower(from)) {
                std::string setting = "C_CHECKBOX" + it.first.substr(8);
                if (mPaletteMap.Get(setting, "0") == "1") {
                    mPaletteMap[it.first] = to;
                    res++;
                }
            }
        }
    }

    if (res > 0) {
        ParseColorMap(mPaletteMap, mColors, mCC);

        // we changed so this effect needs to re-render
        if (ctx != nullptr) {
            ctx->RenderEffectForModel(GetParentEffectLayer()->GetParentElement()->GetModelName(),
                                      GetStartTimeMS(),
                                      GetEndTimeMS());
        }
    }

    return res;
}

void Effect::CopySettingsMap(SettingsMap &target, bool stripPfx) const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);

    for (auto &it : mSettings) {
        std::string name = it.first;
        if (stripPfx && name[1] == '_') {
            name = name.substr(2);
        }
        target[name] = it.second;
    }
    for (auto &it : mPaletteMap) {
        std::string name = it.first;
        //only need the slider, checkbox and value curve entries
        if (stripPfx && name[1] == '_'  && (name[2] == 'S' || name[2] == 'C' || name[2] == 'V')) {
            name = name.substr(2);
            target[name] = it.second;
        }
    }
}

void Effect::SnapshotMaps(SettingsMap& settings, SettingsMap& palette) const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    settings = mSettings;
    palette = mPaletteMap;
}

// When an effect is copied between model types the buffer may not be supported so make it valid
void Effect::FixBuffer(const Model* m)
{
    if (m == nullptr) return;
    auto style = mSettings.Get("B_CHOICE_BufferStyle", "Default");
    std::string newStyle = m->AdjustBufferStyle(style);
    if (newStyle != style) {
        mSettings["B_CHOICE_BufferStyle"] = newStyle;
    }
}

bool Effect::IsPersistent() const
{
    return mSettings.GetBool("B_CHECKBOX_OverlayBkg", false);
}

std::string Effect::GetPaletteAsString() const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    return mPaletteMap.AsString();
}

std::string Effect::GetPaletteAsJSON() const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    return mPaletteMap.AsJSON();
}

void Effect::SetPalette(const std::string& i)
{
    XL_SEQ_MUTATION("Effect::SetPalette");
    std::unique_lock<std::recursive_mutex> lock(settingsLock);

    auto old = GetPaletteAsString();

    mPaletteMap.Parse(nullptr, i, "");
    mColors.clear();
    mCC.clear();
    if (!mPaletteMap.empty()) {
        ParseColorMap(mPaletteMap, mColors, mCC);
    }
    if (old != GetPaletteAsString()) {
        IncrementChangeCount();
    }
}

// This only updates the colour palette ... preserving all the other colour settings
void Effect::SetColourOnlyPalette(const std::string& i, bool json, bool keepCheckboxes)
{
    XL_SEQ_MUTATION("Effect::SetColourOnlyPalette");
    std::unique_lock<std::recursive_mutex> lock(settingsLock);

    // save the old palette
    auto oldPalette = mPaletteMap;

    // parse in the new one
    json ? mPaletteMap.ParseJson(nullptr, i, "") : mPaletteMap.Parse(nullptr, i, "");

    if (keepCheckboxes) {
        std::vector<std::string> newChecks;
        for (auto it = mPaletteMap.begin(); it != mPaletteMap.end(); ++it) {
            if (StartsWith(it->first, "C_CHECKBOX_Palette")) {
                newChecks.push_back(it->first);
            }
        }
        for (const auto& k : newChecks) {
            mPaletteMap.erase(k);
        }
    }

    // copy over all the non colour entries
    for (auto it = oldPalette.begin(); it != oldPalette.end(); ++it)
    {
        if (!StartsWith(it->first, "C_BUTTON_Palette") && (keepCheckboxes || !StartsWith(it->first, "C_CHECKBOX_Palette")))
        {
            mPaletteMap[it->first] = it->second;
        }
    }

    mColors.clear();
    mCC.clear();
    IncrementChangeCount();
    if (mPaletteMap.empty())
    {
        return;
    }
    ParseColorMap(mPaletteMap, mColors, mCC);
}

void Effect::CopyPalette(xlColorVector &target, xlColorCurveVector& newcc) const
{
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    target = mColors;
    newcc = mCC;
}

static bool ApplyKeyChanges(SettingsMap& map, const std::map<std::string, std::optional<std::string>>& changes)
{
    bool changed = false;
    for (const auto& [key, value] : changes) {
        const SettingValue* cur = map.FindValue(key);
        if (value.has_value()) {
            if (cur == nullptr || *cur != *value) {
                map[key] = *value;
                changed = true;
            }
        } else if (cur != nullptr) {
            map.erase(key);
            changed = true;
        }
    }
    return changed;
}

bool Effect::ApplySettingChanges(const std::map<std::string, std::optional<std::string>>& changes)
{
    XL_SEQ_MUTATION("Effect::ApplySettingChanges");
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    if (!ApplyKeyChanges(mSettings, changes)) {
        return false;
    }
    // Lock, description and render-disable don't change rendered output;
    // the direct setters never marked the effect dirty for them either.
    static const std::set<std::string> nonRenderKeys = { "X_Effect_Locked", "X_Effect_Description", "X_Effect_RenderDisabled" };
    for (const auto& [key, value] : changes) {
        if (nonRenderKeys.find(key) == nonRenderKeys.end()) {
            IncrementChangeCount();
            break;
        }
    }
    return true;
}

bool Effect::ApplyPaletteChanges(const std::map<std::string, std::optional<std::string>>& changes)
{
    XL_SEQ_MUTATION("Effect::ApplyPaletteChanges");
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    if (!ApplyKeyChanges(mPaletteMap, changes)) {
        return false;
    }
    mColors.clear();
    mCC.clear();
    if (!mPaletteMap.empty()) {
        ParseColorMap(mPaletteMap, mColors, mCC);
    }
    IncrementChangeCount();
    return true;
}

void Effect::EraseSettingsStartingWith(const std::string& s)
{
    XL_SEQ_MUTATION("Effect::EraseSettingsStartingWith");
    auto it = GetSettings().begin();
    while (it != GetSettings().end()) {
        if (StartsWith(it->first, s)) {
            auto next = it;
            ++next;
            GetSettings().erase(it->first);
            it = next;
        } else {
            ++it;
        }
    }
}

void Effect::ErasePalette()
{
    XL_SEQ_MUTATION("Effect::ErasePalette");
    auto it = GetPaletteMap().begin();
    while (it != GetPaletteMap().end()) {
        if (StartsWith(it->first, "C_BUTTON_Palette") || StartsWith(it->first, "C_CHECKBOX_Palette")) {
            auto next = it;
            ++next;
            GetPaletteMap().erase(it->first);
            it = next;
        } else {
            ++it;
        }
    }
}

void Effect::EraseColourSettings()
{
    XL_SEQ_MUTATION("Effect::EraseColourSettings");
    auto it = GetPaletteMap().begin();
    while (it != GetPaletteMap().end()) {
        if (!StartsWith(it->first, "C_BUTTON_Palette") && !StartsWith(it->first, "C_CHECKBOX_Palette")) {
            auto next = it;
            ++next;
            GetPaletteMap().erase(it->first);
            it = next;
        } else {
            ++it;
        }
    }
}

void Effect::PaletteMapUpdated() {
    XL_SEQ_MUTATION("Effect::PaletteMapUpdated");
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    mColors.clear();
    mCC.clear();
    IncrementChangeCount();
    if (mPaletteMap.empty())
    {
        return;
    }
    ParseColorMap(mPaletteMap, mColors, mCC);
}

bool operator<(const Effect &e1, const Effect &e2)
{
    if (e1.GetStartTimeMS() < e2.GetStartTimeMS())
    {
        return true;
    }
    return false;
}

bool Effect::GetFrame(RenderBuffer &buffer, RenderCache &renderCache, const SettingsMap &settings) {
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    if (mCache && mCache->CanRetry()) {
        mCache->Delete();
        mCache = nullptr;
    }
    if (mCache == nullptr) {
        mCache = renderCache.GetItem(this, settings, &buffer);
    }
    return mCache && mCache->GetFrame(&buffer);
}

void Effect::AddFrame(RenderBuffer &buffer, RenderCache &renderCache) {
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    if (mCache) {
        mCache->AddFrame(&buffer);
    }
}

void Effect::DropFrames() {
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    if (mCache) {
        mCache->PurgeFrames();
    }
}

void Effect::PurgeCache(bool deleteCache) {
    std::unique_lock<std::recursive_mutex> lock(settingsLock);
    if (mCache) {
        // Even though delete also calls PurgeFrames we have to call this here otherwise delete removes the cache files
        if (!deleteCache) {
            mCache->PurgeFrames();
        }
        mCache->Delete();
        mCache = nullptr;
    }
}

void Effect::LinkToSymbol(const std::string& symbolId)
{
    XL_SEQ_MUTATION("Effect::LinkToSymbol");
    if (_linkedSymbolId == symbolId) return;

    if (!_linkedSymbolId.empty()) {
        UnlinkFromSymbol();
    }

    _linkedSymbolId = symbolId;

    if (!symbolId.empty() && mParentLayer != nullptr) {
        Element* parentElement = mParentLayer->GetParentElement();
        if (parentElement != nullptr) {
            SequenceElements* seqElements = parentElement->GetSequenceElements();
            if (seqElements != nullptr) {
                EffectSymbolManager& symbolManager = seqElements->GetEffectSymbolManager();
                symbolManager.RegisterLinkedEffect(this, symbolId);

                EffectSymbol* symbol = symbolManager.GetSymbol(symbolId);
                if (symbol != nullptr) {
                    ScopedSymbolPropagationSuppressor suppress;
                    SetEffectName(symbol->GetEffectType());
                    SetSettings(symbol->GetSettingsAsString(), true);
                    SetPalette(symbol->GetPalette());
                    // The symbol's settings-string carries no X_LinkedSymbolId,
                    // but a previously-pasted clipboard string parsed into
                    // mSettings may have left one behind — strip it now that
                    // _linkedSymbolId is the source of truth.
                    {
                        std::unique_lock<std::recursive_mutex> lock(settingsLock);
                        mSettings.erase("X_LinkedSymbolId");
                    }
                }
            }
        }
    }
}

void Effect::UnlinkFromSymbol()
{
    XL_SEQ_MUTATION("Effect::UnlinkFromSymbol");
    if (_linkedSymbolId.empty()) return;

    if (mParentLayer != nullptr) {
        Element* parentElement = mParentLayer->GetParentElement();
        if (parentElement != nullptr) {
            SequenceElements* seqElements = parentElement->GetSequenceElements();
            if (seqElements != nullptr) {
                EffectSymbolManager& symbolManager = seqElements->GetEffectSymbolManager();
                symbolManager.UnregisterLinkedEffect(this);
            }
        }
    }

    _linkedSymbolId.clear();
}

void Effect::DetachFromSymbolManager()
{
    if (_linkedSymbolId.empty() || mParentLayer == nullptr || mParentLayer->GetParentElement() == nullptr) return;
    if (SequenceElements* seqElements = mParentLayer->GetParentElement()->GetSequenceElements()) {
        seqElements->GetEffectSymbolManager().UnregisterLinkedEffect(this);
    }
}

void Effect::SetLinkedSymbolId(const std::string& symbolId)
{
    XL_SEQ_MUTATION("Effect::SetLinkedSymbolId");
    if (_linkedSymbolId == symbolId) return;
    UnlinkFromSymbol();
    if (symbolId.empty() || mParentLayer == nullptr || mParentLayer->GetParentElement() == nullptr) return;
    SequenceElements* seqElements = mParentLayer->GetParentElement()->GetSequenceElements();
    if (seqElements == nullptr || !seqElements->GetEffectSymbolManager().SymbolExists(symbolId)) return;
    _linkedSymbolId = symbolId;
    seqElements->GetEffectSymbolManager().RegisterLinkedEffect(this, symbolId);
    {
        std::unique_lock<std::recursive_mutex> lock(settingsLock);
        mSettings.erase("X_LinkedSymbolId");
    }
}

void Effect::ApplySymbolSettings(const EffectSymbol* symbol)
{
    if (symbol == nullptr) return;

    // Save/restore the guard so a nested ApplySymbolSettings call doesn't
    // clobber an outer propagation scope (the outer IncrementChangeCount's
    // for-loop iterates several effects; each one must remain guarded for
    // the full sweep).
    bool savedGuard = s_propagatingSymbolChanges;
    s_propagatingSymbolChanges = true;

    // keepxsettings=true so per-effect X_ state (lock, render-disable,
    // description) survives a symbol update.
    SetSettings(symbol->GetSettings().AsString(), true);
    SetPalette(symbol->GetPalette());
    SetEffectIndex(symbol->GetEffectIndex());

    IncrementChangeCount();

    s_propagatingSymbolChanges = savedGuard;
}

void Effect::HandlePastedSymbolLink()
{
    std::string symbolId;
    {
        std::unique_lock<std::recursive_mutex> lock(settingsLock);
        symbolId = mSettings.Get("X_LinkedSymbolId", "");
        if (!symbolId.empty()) {
            mSettings.erase("X_LinkedSymbolId");
        }
    }

    if (symbolId.empty()) {
        return;
    }

    if (mParentLayer == nullptr) return;

    Element* parentElement = mParentLayer->GetParentElement();
    if (parentElement == nullptr) return;

    SequenceElements* seqElements = parentElement->GetSequenceElements();
    if (seqElements == nullptr) return;

    EffectSymbolManager& symbolManager = seqElements->GetEffectSymbolManager();
    EffectSymbol* symbol = symbolManager.GetSymbol(symbolId);

    if (symbol != nullptr) {
        _linkedSymbolId = symbolId;
        symbolManager.RegisterLinkedEffect(this, symbolId);
    }
}
