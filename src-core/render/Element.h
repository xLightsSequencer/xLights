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

#include <vector>
#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <utility>

#include "EffectLayer.h"
#include "../effects/EffectManager.h"

enum class ElementType
{
    ELEMENT_TYPE_MODEL,
    ELEMENT_TYPE_SUBMODEL,
    ELEMENT_TYPE_STRAND,
    ELEMENT_TYPE_TIMING
};

class NetInfoClass;
class Element;
class ModelElement;
class Model;
class RenderContext;
class SequenceElements;

class ChangeListener {
public:
    ChangeListener() {}
    virtual ~ChangeListener() {}
    virtual void IncrementChangeCount(Element *el) = 0;
};

class Element {
public:
    Element(SequenceElements *p, const std::string &name);
    virtual ~Element();
    
    virtual ElementType GetType() const = 0;
    std::string GetTypeDescription() const;

    SequenceElements *GetSequenceElements() const {return parent;}

    const std::string &GetName() const;
    void SetName(const std::string &name);
    SeqObjectId GetUid() const { return mUid; }
    // For re-creating an element under its previous id (undo, commands).
    void SetUid(SeqObjectId uid) { mUid = uid; }
    virtual const std::string &GetModelName() const;
    virtual std::string GetFullName() const;
    
    bool GetVisible() const {return mVisible;}
    void SetVisible(bool visible) {mVisible = visible;}

    [[nodiscard]] virtual bool HasEffects() const;
    [[nodiscard]] virtual int GetEffectCount() const;
 
    virtual EffectLayer* GetEffectLayerFromExclusiveIndex(int index);
    // Searches this element's layers and, for models and strands, the
    // submodel/strand/node layers beneath it - same scope as the above.
    virtual EffectLayer* GetEffectLayerFromUid(SeqObjectId uid) const;
    EffectLayer* GetEffectLayer(int index) const;
    const std::vector<EffectLayer*>& GetEffectLayers() const { return mEffectLayers; }
    // Calls fn for this element's layers and, for models and strands, the
    // submodel/strand/node layers beneath it, with the element that owns each.
    using EffectLayerVisitor = std::function<void(Element* owner, EffectLayer* layer)>;
    virtual void ForEachEffectLayer(const EffectLayerVisitor& fn);
    int GetLayerNumberFromIndex(int index);
    virtual NodeLayer* GetNodeEffectLayer(int index) const = 0;
    size_t GetEffectLayerCount() const;
    std::list<std::string> GetFileReferences(RenderContext* ctx, Model* model, EffectManager& em) const;
    std::list<std::string> GetFacesUsed(EffectManager& em) const;
    bool CleanupFileLocations(RenderContext* ctx, EffectManager& em);
    Effect* SelectEffectUsingDescription(std::string description);
    virtual bool IsEffectValid(Effect* e) const;
    Effect* SelectEffectUsingLayerTime(int layer, int time);
	virtual std::vector<int> GetLayersWithEffectsByTime(int startMs, int endMS) const;
    int GetSelectedEffectCount() const;
    int GetFirstSelectedEffectStartMS() const;
    int GetLastSelectedEffectEndMS() const;
    void SetRenderDisabled(bool rd);
    // This row's own flag (a submodel's IsRenderDisabled also reports its model's).
    bool IsRenderDisabledFlag() const { return _renderDisabled; }
    virtual bool IsRenderDisabled() const {
        return _renderDisabled;
    }

    EffectLayer* AddEffectLayer();
    EffectLayer* FindOpenLayer(int startTimeMS, int endTimeMS);
    void RemoveEffectLayer(int index);
    EffectLayer* InsertEffectLayer(int index);
    bool operator==(const Element& e) const;
    bool operator<(const Element& e) const;

    bool GetCollapsed() const { return mCollapsed; }
    void SetCollapsed(bool collapsed) { mCollapsed = collapsed; }
    
    int GetIndex() const {return mIndex;}
    void SetIndex(int index) { mIndex = index;}
    int &Index() { return mIndex;}
    int Index() const { return mIndex;}
    
    std::recursive_timed_mutex &GetChangeLock() { return changeLock; }
    // The lock a render job holds while it reads this row's layers: the row's
    // own, or for a submodel or strand row its model's, which is the one the
    // model's render job takes.
    virtual std::recursive_timed_mutex &GetLayerChangeLock() { return changeLock; }
    virtual void IncrementChangeCount(int startMs, int endMS);
    int getChangeCount() const { return changeCount; }
    
    void GetDirtyRange(int &startMs, int &endMs) const {
        startMs = dirtyStart;
        endMs = dirtyEnd;
    }
    void GetAndResetDirtyRange(int &changes, int &startMs, int &endMs) {
        changes = changeCount;
        startMs = dirtyStart;
        endMs = dirtyEnd;
        dirtyStart = dirtyEnd = -1;
    }
    void SetDirtyRange(int start, int end) {
        if (dirtyStart == -1) {
            dirtyStart = start;
            dirtyEnd = end;
        } else {
            if (dirtyEnd < end) {
                dirtyEnd = end;
            }
            if (dirtyStart > start) {
                dirtyStart = start;
            }
        }
    }
    void ClearDirtyFlags() {
        dirtyStart = dirtyEnd = -1;
    }
    virtual void CleanupAfterRender();
    
protected:
    EffectLayer* AddEffectLayerInternal();

    SequenceElements *parent = nullptr;

    std::string mName;
    SeqObjectId mUid = SeqIds::Next();
    int mIndex = 0;
    bool mVisible = true;
    bool mCollapsed = false;
    bool _renderDisabled = false;

    std::vector<EffectLayer*> mEffectLayers;
    std::list<EffectLayer *> mLayersToDelete;
    ChangeListener *listener = nullptr;
    std::atomic<int> changeCount = 0;
    std::atomic<int> dirtyStart = -1;
    std::atomic<int> dirtyEnd = -1;

    std::recursive_timed_mutex changeLock;
};

class TimingElement : public Element
{
public:
    TimingElement(SequenceElements *p, const std::string &name);
    virtual ~TimingElement();
    
    virtual ElementType GetType() const override { return ElementType::ELEMENT_TYPE_TIMING; }
    
    const std::string &GetSubType() const { return subType; }
    void SetSubType(const std::string &st) {
        XL_SEQ_MUTATION("TimingElement::SetSubType");
        subType = st;
    }

    int GetFixedTiming() const { return mFixed; }
    void SetFixedTiming(int fixed) {
        XL_SEQ_MUTATION("TimingElement::SetFixedTiming");
        mFixed = fixed;
    }
    bool IsFixedTiming() const { return mFixed != 0; }
    // What a fixed track holds when it is opened: its interval as whole frames, and
    // the start and end of each mark. The last mark can end after the sequence.
    static int FixedInterval(int intervalMS, double frequency);
    static std::vector<std::pair<int, int>> FixedMarks(int intervalMS, int durationMS, double frequency);
    void Unfix();

    const std::string &GetViews() const { return mViews; }
    void SetViews(const std::string &views) { mViews = views; }

    bool GetActive() const { return mActive; }
    void SetActive(bool active) { mActive = active; }

    std::string GetExport() const;
    std::string GetPapagayoExport(int ms) const;
    virtual NodeLayer* GetNodeEffectLayer(int index) const override { return nullptr; }
    bool HasLyrics(int layer) const;
    bool GetMasterVisible() const { return _masterVisible; }
    void SetMasterVisible(bool visible) { _masterVisible = visible; }

private:
    int mFixed = 0;
    bool mActive = true;
    std::string mViews;
    bool _masterVisible = false;
    std::string subType = "";
};

class SubModelElement : public Element {
public:
    SubModelElement(ModelElement *model, const std::string &name);
    virtual ~SubModelElement();
    
    ModelElement *GetModelElement() const { return mParentModel;}
    
    virtual const std::string &GetModelName() const override;
    virtual ElementType GetType() const override { return ElementType::ELEMENT_TYPE_SUBMODEL; }
    
    virtual std::string GetFullName() const override;
    virtual void IncrementChangeCount(int startMs, int endMS) override;
    virtual NodeLayer* GetNodeEffectLayer(int index) const override { return nullptr; }
    std::recursive_timed_mutex &GetLayerChangeLock() override;

    [[nodiscard]] virtual bool HasEffects() const override;

    virtual bool IsRenderDisabled() const override {
        return _renderDisabled || ((Element*)GetModelElement())->IsRenderDisabled();
    }
protected:
    ModelElement *mParentModel = nullptr;
};

class StrandElement : public SubModelElement {
public:
    StrandElement(ModelElement *model, int strand);
    virtual ~StrandElement();

    void InitFromModel(Model &model);
    
    virtual EffectLayer* GetEffectLayerFromExclusiveIndex(int index) override;
    virtual EffectLayer* GetEffectLayerFromUid(SeqObjectId uid) const override;
    virtual ElementType GetType() const override { return ElementType::ELEMENT_TYPE_STRAND; }
    virtual NodeLayer* GetNodeEffectLayer(int index) const override;
    virtual bool IsEffectValid(Effect* e) const override;

    int GetStrand() const { return mStrand; }
    
    [[nodiscard]] virtual bool HasEffects() const override;
    [[nodiscard]] int GetEffectCount() const override;
    bool ShowNodes() const { return mShowNodes;}
    void ShowNodes(bool b) { mShowNodes = b;}
    void ForEachEffectLayer(const EffectLayerVisitor& fn) override;
    NodeLayer *GetNodeLayer(int n, bool create);
    NodeLayer *GetNodeLayer(int n) const;
    int GetNodeLayerCount() const {
        return mNodeLayers.size();
    }

    int GetNodeNumber(NodeLayer* nl);
    std::string GetStrandName() const;

    virtual std::string GetFullName() const override;
    
    virtual void CleanupAfterRender() override;

private:
    int mStrand = 0;
    bool mShowNodes = false;
    std::vector<NodeLayer*> mNodeLayers;
};

class ModelElement : public Element
{
    public:
        ModelElement(SequenceElements *p, const std::string &name, bool selected);
        ModelElement(const std::string &name);
        virtual ~ModelElement();
    
        void Init(Model &cls);
        virtual ElementType GetType() const override { return ElementType::ELEMENT_TYPE_MODEL; }

        bool GetSelected();
        void SetSelected(bool selected);

        virtual EffectLayer* GetEffectLayerFromExclusiveIndex(int index) override;
        virtual EffectLayer* GetEffectLayerFromUid(SeqObjectId uid) const override;

        [[nodiscard]] virtual bool HasEffects() const override;
        [[nodiscard]] int GetEffectCount() const override;
        [[nodiscard]] int GetModelEffectCount() const;
        void ForEachEffectLayer(const EffectLayerVisitor& fn) override;
        int GetSubModelAndStrandCount() const;
        int GetSubModelCount() const;
        SubModelElement *GetSubModel(int i) const;
        SubModelElement *GetSubModel(int i);
        SubModelElement *GetSubModel(const std::string &name, bool create = false);
        void RemoveSubModel(const std::string &name);
        void RemoveAllSubModels();
        void AddSubModel(SubModelElement* sme);

        bool ShowStrands() const { return mStrandsVisible;}
        void ShowStrands(bool b) { mStrandsVisible = b;}
        bool ShowSubModels() const { return mSubModelsVisible;}
        void ShowSubModels(bool b) { mSubModelsVisible = b;}
        virtual NodeLayer* GetNodeEffectLayer(int index) const override;

        std::recursive_timed_mutex &GetRenderLock() { return changeLock; }
        // Number of live render jobs bound to this row for their whole
        // lifetime: attached at job construction, detached when the job
        // completes or is destroyed - independent of queued/parked/suspended/
        // owning state.  ~ModelElement spins on this, so any job that may
        // still touch the row in a future slice must be counted.
        int GetWaitCount() const { return waitCount; }
        void AttachRenderJob() { ++waitCount; }
        void DetachRenderJob() { --waitCount; }

        // Render-row ownership: at most one render job renders this row at a
        // time.  A job that finds the row busy is parked instead of blocking
        // a pool thread; the owner's completion returns the next parked job
        // so the engine can reschedule it.  See plans/render-scheduler.md §4.3.
        bool TryTakeRenderOwnership(void* job);
        void* ReleaseRenderOwnership(void* job);
        // "Is a newer render request waiting?" - exact predicate for the
        // bail-fast checks (lifetime waitCount would also count jobs that are
        // merely finishing up and will never re-render).
        bool HasParkedRenderJobs();
        // Abort/rescue path: pull a parked job out of the queue so the caller
        // can reschedule it directly.  Returns false if the job wasn't parked
        // (already handed the row, or never parked).
        bool CancelParkedRenderJob(void* job);
        // Teardown path: forget the job's ownership state without waking
        // anything - the whole batch is being deleted.
        void AbandonRenderOwnership(void* job);

        StrandElement *GetStrand(int strand, bool create = false);
        StrandElement *GetStrand(int strand) const;
        int GetStrandCount() const { return mStrands.size(); }
    
        virtual void CleanupAfterRender() override;

    protected:
    private:
        bool mStrandsVisible = false;
        bool mSubModelsVisible = false;
        bool mSelected = false;
        std::vector<SubModelElement*> mSubModels;
        std::vector<StrandElement*> mStrands;
        std::atomic_int waitCount;

        std::mutex renderOwnerLock;
        void* activeRenderJob = nullptr;
        std::deque<void*> pendingRenderJobs;
};

