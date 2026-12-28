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

#include <atomic>
#include <chrono>
#include <functional>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <cstdint>
#include <utility>
#include <vector>

#include "SequenceData.h"

class Effect;
class IRenderProgressSink;
class Job;
class PixelBufferClass;
class JobPool;
class Model;
class RenderCache;
class RenderContext;
class RenderProgressInfo;
class RenderTreeData;
class SequenceElements;
class SettingsMap;

// Platform-neutral render orchestration engine.
// Owns the render tree and job tracking.  All effects run on render-pool
// threads; ShaderEffect uses GLContextManager::ExecuteOnGLThread to
// serialize GL work onto a dedicated worker on Windows.
// xLightsFrame creates one of these and delegates all render work to it.
class RenderEngine {
public:
    RenderEngine(RenderContext& ctx, JobPool& pool, RenderCache& cache);
    ~RenderEngine();

    // Render-pool size for this machine: CPU cores + effect renders the GPU
    // can have in flight (those park their thread in waitForRenderCompletion,
    // freeing the core) + slack for render-cache I/O.  Shared by the desktop
    // and iPad pool setup so the heuristic lives in one place.
    static size_t RecommendedPoolSize();

    // Test hook: sets the render memory governor's soft limit in MB as
    // XL_RENDER_MEM_LIMIT_MB would (0 turns the governor off); -1 goes back to
    // the variable or the RAM-based limit. The variable is read once per
    // process, so a test that sets it after an earlier render has no effect.
    static void SetMemoryLimitOverrideMB(long mb);
    // The system has enough memory again: a memory warning wears off now instead
    // of after a minute.
    static void EndMemoryWarning();
    // Bytes render setup keeps between renders for its per-channel row lists, at least.
    uint64_t ChannelMapBytes() const { return _channelMapBytes.load(std::memory_order_relaxed); }
    // Frees those lists, now or when the running setup finishes. The next edit
    // render builds them again.
    void ReleaseSetupMemory();
    // Rows the last render of their frames had to leave out (setup failed, most
    // likely for memory), so their frames hold old or no data. A row leaves the
    // list once a render covering those frames builds it.
    std::vector<std::string> SkippedRows() const;
    void ClearSkippedRows();
    // Test hook: per-row aggregators not yet freed, across all engines.
    static int LiveAggregatorsForTests();

    // ---- render tree ----
    void BuildRenderTree(SequenceElements& elements, unsigned int modelsChangeCount);

    // ---- rendering ----
    // Makes the nodes of the groups Render will need. Render does it too; call
    // this first, on the main thread, when Render will run on another one.
    static void MakeGroupNodes(SequenceElements& seqElements,
                               const std::list<Model*>& models,
                               const std::list<Model*>& restrictToModels,
                               bool clear);

    void Render(SequenceElements& seqElements, SequenceData& seqData,
                const std::list<Model*> models,
                const std::list<Model*>& restrictToModels,
                int startFrame, int endFrame,
                std::unique_ptr<IRenderProgressSink> sink, bool clear,
                std::function<void(bool)>&& callback);

    void RenderDirtyModels(SequenceElements& elements, SequenceData& seqData,
                           bool suspendRender, unsigned int modelsChangeCount);

    void RenderEffectForModel(const std::string& model, int startms, int endms,
                              SequenceElements& elements, SequenceData& seqData,
                              bool suspendRender, unsigned int modelsChangeCount,
                              bool clear = false);

    // Extract a single model's channel data from rendered sequence data into a
    // new SequenceData buffer.  Returns {exportData, chansPerNode} or {nullptr,0} on failure.
    struct ExportedModelData {
        std::unique_ptr<SequenceData> data;
        int chansPerNode = 0;
    };
    ExportedModelData ExportModelData(const std::string& modelName, SequenceData& sourceData);

    void SignalAbort();
    // The system warned that memory is low. Rows give back spare memory and
    // render one frame at a time for a while; the render is only aborted, and
    // true returned, when this process is over its own limit and mayAbort is set.
    // A host the system ends for using too much memory sets it; where it swaps
    // instead, a render that needs that much could then never finish. Walks the
    // render jobs, so hosts go through xLightsShowContext::HandleRenderMemoryWarning.
    bool HandleMemoryWarning(bool mayAbort = true);
    // How many of `want` frames a row may render at once, for tests.
    static int AllowedFrameConcurrency(int want, uint64_t bytesPerFrame);
    bool IsRenderDone() const { return _renderProgressInfo.empty(); }

    // ---- render job support ----
    bool RenderEffectFromMap(bool suppress, Effect* effect, int layer,
                             int period, SettingsMap& settings, PixelBufferClass& buffer,
                             bool& resetEffectState);
    void OnRenderJobComplete(const std::string& modelName);
    void OnAllRenderJobsComplete();

    // Called once per RenderJob as it reaches its Done state (any path:
    // normal, aborted, early-bail). The thread that decrements the last job
    // fires the render-batch completion callback.
    void NotifyJobFinished(RenderProgressInfo* rpi);
    // Channels the models (and the members of groups) hold at a fixed value,
    // and writing them into frames [startFrame, endFrame] of `seqData`.
    static std::vector<std::pair<uint32_t, uint8_t>> CollectHeldChannels(const std::list<Model*>& models);
    static void ApplyHeldChannels(SequenceData& seqData, const std::vector<std::pair<uint32_t, uint8_t>>& held, int startFrame, int endFrame);

    // Push a render job (back) onto the pool — used by suspended jobs waking
    // up and by row-ownership handoff between jobs.
    void RequeueJob(Job* job);

    // Watchdog: if a batch makes no progress while the pool is idle, a
    // wake-up was lost — requeue suspended jobs so the batch can finish.
    // Called from the platforms' render-status polling.
    void CheckForStalledRender();

    // Logs a per-job breakdown of every render job that has not finished, so a
    // render or abort that never completes names the rows it is waiting on
    // rather than just counting them.  `context` prefixes each line.
    void LogUnfinishedRenderJobs(const std::string& context);

    // ---- state access (for UI layer) ----
    std::list<RenderProgressInfo*>& GetRenderProgressInfo() { return _renderProgressInfo; }
    int GetAbortedRenderJobs() const { return _abortedRenderJobs; }
    void ResetAbortedRenderJobs() { _abortedRenderJobs = 0; }

    // ---- render tree (public for UI layer to query model list) ----
    struct RenderTree {
        RenderTree() = default;
        ~RenderTree() { Clear(); }
        void Clear();
        void Add(Model* el);
        void Print();
        std::list<Model*> GetModels() const;

        unsigned int renderTreeChangeCount = 0;
        std::list<RenderTreeData*> data;
    };
    RenderTree& GetRenderTree() { return _renderTree; }

    // ---- callbacks set by UI layer ----
    void SetOnRenderStatusTimerStart(std::function<void()> fn) { _onRenderStatusTimerStart = std::move(fn); }
    // Whether the frames of an edit or a range can be written without filling the storage. If not, the
    // host is told, and `edited` (may be null) and the dirty rows are no longer waiting but left out
    // (NoteRowSetup). Renders still queued or running keep the storage they have yet to use.
    bool HasStorageFor(SequenceElements& seqElements, const SequenceData& seqData, const std::list<Model*>& rows,
                       const Model* edited, int startFrame, int endFrame);
    // Called on the caller's thread when the render of an edit or a range is left out because its
    // frames could fill the storage (SequenceData::StorageToWrite). A host that renders
    // whole sequences checks that itself, before it clears them.
    void SetOnStorageShort(std::function<void(const SequenceData::Storage&)> fn) { _onStorageShort = std::move(fn); }
    void SetOnRenderJobComplete(std::function<void(const std::string&)> fn) { _onRenderJobComplete = std::move(fn); }
    void SetOnAllRenderJobsComplete(std::function<void()> fn) { _onAllRenderJobsComplete = std::move(fn); }

private:
    // Render()'s setup runs on the job pool, not on the calling thread. The
    // requests are drained by one job at a time so they stay in submission
    // order: RenderEffectForModel aborts the jobs of any overlapping in-flight
    // batch before dispatching, which a setup running out of order could not
    // do - the jobs it needs to abort would not exist yet. A plain mutex would
    // give mutual exclusion but not that ordering.
    friend class RenderSetupJob;
    struct RenderSetupRequest;
    void PerformRenderSetup(RenderSetupRequest& req);
    void DrainRenderSetupQueue();
    std::mutex _setupQueueLock;
    std::deque<std::unique_ptr<RenderSetupRequest>> _setupQueue;
    bool _setupJobRunning = false;

    // PerformRenderSetup's per-channel row lists. The setup job owns them while
    // _setupJobRunning is set; otherwise they are only touched under _setupQueueLock.
    std::vector<std::vector<int>> _channelMaps;
    std::vector<uint32_t> _channelMapTouched;
    size_t _channelMapLists = 0; // lists that own heap storage
    std::atomic<uint64_t> _channelMapBytes{ 0 };
    uint64_t ChannelMapBytesNow() const;
    void FreeChannelMap();
    bool _releaseChannelMap = false; // guarded by _setupQueueLock

    void NoteRowSetup(const std::string& name, int startFrame, int endFrame, bool built);
    mutable std::mutex _skippedRowsLock;
    std::map<std::string, std::pair<int, int>> _skippedRows; // name -> the frames missed

    RenderContext& _ctx;
    JobPool& _jobPool;
    RenderCache& _renderCache;

    RenderTree _renderTree;
    std::list<RenderProgressInfo*> _renderProgressInfo;
    // Incremented from SignalAbort on the caller's thread and from the setup
    // job on the pool when it finds an abort that landed mid-setup.
    std::atomic<int> _abortedRenderJobs{ 0 };
    // Watchdog bookkeeping.  _stallCheckLock serializes CheckForStalledRender:
    // on iPad it is polled from more than one thread (main-actor timer plus
    // background drain loops).  _lastStallCheck throttles the per-job scan.
    std::mutex _stallCheckLock;
    std::chrono::steady_clock::time_point _lastStallCheck{};

    std::function<void()> _onRenderStatusTimerStart;
    std::function<void(const SequenceData::Storage&)> _onStorageShort;
    std::function<void(const std::string&)> _onRenderJobComplete;
    std::function<void()> _onAllRenderJobsComplete;
};
