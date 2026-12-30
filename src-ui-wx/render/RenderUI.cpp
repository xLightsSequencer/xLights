/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

// UI event handlers and UI-coupled render orchestration — separated from the
// platform-neutral render engine in Render.cpp.

#include "../xLightsMain.h"
#include "render/IRenderProgressSink.h"
#include "render/RenderProgressInfo.h"
#include "../sequencer/RenderCommandEvent.h"
#include "../sequencer/MainSequencer.h"
#include "../diagnostics/RenderProgressDialog.h"
#include "../import_export/FileConverter.h"
#include "../import_export/SeqExportDialog.h"
#include "utils/ExternalHooks.h"
#include "utils/FileUtils.h"
#include "utils/UtilFunctions.h"
#include "models/ModelGroup.h"
#include "render/FSEQFileIO.h"

#include <log.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

// ---------------------------------------------------------------------------
// WxRenderProgressSink — desktop implementation of IRenderProgressSink.
// Creates a RenderProgressDialog with per-job wxGauge widgets.
// ---------------------------------------------------------------------------

class WxRenderProgressSink : public IRenderProgressSink {
    // The dialog and its per-job widgets are built on first Show(), not during
    // render setup. Two reasons. It is only ever opened from
    // OnProgressBarDoubleClick, so in the overwhelmingly common case every one
    // of those widgets was constructed and destroyed without being seen - a
    // wxStaticText and a wxGauge for each of 139 rows on a large sequence. And
    // building them is the one part of Render()'s setup that has to be on the
    // UI thread, which is what stops the rest of the setup from moving off it.
    //
    // What remains during setup is recording a name and a value slot. The
    // render threads write into the slot; UpdateProgress(), called from the
    // render status timer on the UI thread, is what moves it into a gauge - so
    // an open dialog still tracks the render live rather than showing whatever
    // was true when it was opened.
    struct JobSlot {
        std::string name;
        std::atomic<int> value{ 0 };
        std::mutex tipLock;
        std::string tooltip;
        bool tooltipDirty = false;
    };

public:
    explicit WxRenderProgressSink(wxWindow* parent)
        : _parent(parent)
    {}

    ~WxRenderProgressSink() override {
        delete _dialog;
    }

    void SetupJobProgress(IRenderJobStatus* job) override {
        auto slot = std::make_unique<JobSlot>();
        slot->name = job->GetName();
        JobSlot* raw = slot.get();
        {
            std::lock_guard<std::mutex> lock(_slotLock);
            _slots.push_back(std::move(slot));
        }
        // Safe to capture the slot: RenderProgressInfo::CleanupJobs deletes the
        // jobs before it deletes this sink, so no callback can outlive it.
        job->SetProgressCallback([raw](int value, const std::string& tooltip) {
            raw->value.store(value, std::memory_order_relaxed);
            if (!tooltip.empty()) {
                std::lock_guard<std::mutex> lock(raw->tipLock);
                if (raw->tooltip != tooltip) {
                    raw->tooltip = tooltip;
                    raw->tooltipDirty = true;
                }
            }
        });
    }

    void OnRenderSetupComplete() override {
        // Deliberately empty. This is called at the end of Render()'s setup,
        // which runs on a job pool thread - it must not touch widgets. Layout
        // happens in EnsureWidgets, reached only from Show() and
        // UpdateProgress(), both of which are on the UI thread.
    }

    void Show() override {
        EnsureWidgets();
        if (_dialog) _dialog->Show();
    }

    bool IsShown() const override {
        return _dialog && _dialog->IsShown();
    }

    void UpdateProgress() override {
        if (_dialog == nullptr || !_dialog->IsShown()) {
            return;
        }
        // A job whose setup landed after the dialog was opened still needs one.
        EnsureWidgets();
        // The setup job can still be pushing slots from the pool thread, and a
        // push may reallocate the vector, so never index it unlocked. The
        // slots themselves are stable: they are only freed with this sink.
        std::vector<JobSlot*> slots = SnapshotSlots();
        for (size_t i = 0; i < _gauges.size() && i < slots.size(); ++i) {
            JobSlot* slot = slots[i];
            int v = slot->value.load(std::memory_order_relaxed);
            if (_gauges[i]->GetValue() != v) {
                _gauges[i]->SetValue(v);
            }
            std::lock_guard<std::mutex> lock(slot->tipLock);
            if (slot->tooltipDirty) {
                _gauges[i]->SetToolTip(slot->tooltip);
                slot->tooltipDirty = false;
            }
        }
    }

private:
    std::vector<JobSlot*> SnapshotSlots() {
        std::lock_guard<std::mutex> lock(_slotLock);
        std::vector<JobSlot*> out;
        out.reserve(_slots.size());
        for (const auto& s : _slots) {
            out.push_back(s.get());
        }
        return out;
    }

    void EnsureWidgets() {
        size_t have = _gauges.size();
        std::vector<JobSlot*> slots = SnapshotSlots();
        size_t want = slots.size();
        if (_dialog != nullptr && have == want) {
            return;
        }
        if (_dialog == nullptr) {
            _dialog = new RenderProgressDialog(_parent);
        }
        for (size_t i = have; i < want; ++i) {
            wxStaticText* label = new wxStaticText(_dialog->scrolledWindow, wxID_ANY, slots[i]->name);
            _dialog->scrolledWindowSizer->Add(label, 1, wxALL | wxEXPAND, _dialog->FromDIP(3));
            wxGauge* g = new wxGauge(_dialog->scrolledWindow, wxID_ANY, 100);
            g->SetValue(slots[i]->value.load(std::memory_order_relaxed));
            g->SetMinSize(g->FromDIP(wxSize(200, -1)));
            _dialog->scrolledWindowSizer->Add(g, 1, wxALL | wxEXPAND, _dialog->FromDIP(3));
            _gauges.push_back(g);
        }
        LayoutDialog();
    }

    void LayoutDialog() {
        _dialog->scrolledWindow->SetSizer(_dialog->scrolledWindowSizer);
        _dialog->scrolledWindow->FitInside();
        _dialog->scrolledWindow->SetScrollRate(5, 5);
    }

    wxWindow* _parent;
    RenderProgressDialog* _dialog = nullptr;
    std::mutex _slotLock;
    std::vector<std::unique_ptr<JobSlot>> _slots;
    std::vector<wxGauge*> _gauges;
};

// ---------------------------------------------------------------------------
// AbortRender — uses wxYield, must be in UI layer
// ---------------------------------------------------------------------------

bool xLightsFrame::AbortRender(int maxTimeMS) {
    return AbortRender(maxTimeMS, nullptr);
}

bool xLightsFrame::AbortRender(int maxTimeMS, int* numThreadsAborted) {
    static bool inAbort = false;
    if (_renderEngine->IsRenderDone()) {
        return true;
    }
    if (inAbort) {
        return false;
    }
    inAbort = true;
    spdlog::info("Aborting rendering ...");
    _renderEngine->SignalAbort();

    // Yielding runs timers and input while we wait. Inside an edit of the
    // document (a command, an undo replay, an import) that lets a show-file
    // merge or another edit run in the middle of it, so then just wait: all a
    // render job can need from the main thread is in RunMainThreadCalls.
    const bool mayYield = !_sequenceElements.IsEditInProgress();
    int maxLoops = maxTimeMS / 10;
    int loops = 0;
    while (!_renderEngine->IsRenderDone() && loops < maxLoops) {
        loops++;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        RunMainThreadCalls();
        UpdateRenderStatus();
        if (mayYield && !_renderEngine->IsRenderDone() && loops > 25) {
            wxYield();
        }
        if (loops % 200 == 0) {
            spdlog::info("    Waiting for renderers to abort. {} left.", (int)_renderEngine->GetRenderProgressInfo().size());
            _renderEngine->LogUnfinishedRenderJobs("Abort");
        }
    }
    spdlog::info("    Aborting renderers ... Done");
    inAbort = false;
    if (numThreadsAborted != nullptr) {
        *numThreadsAborted = _renderEngine->GetAbortedRenderJobs();
    }
    return _renderEngine->IsRenderDone();
}

// ---------------------------------------------------------------------------
// RenderContext overrides — delegate to RenderEngine
// ---------------------------------------------------------------------------

void xLightsFrame::RenderEffectForModel(const std::string &model, int startms, int endms, bool clear) {
    _renderEngine->RenderEffectForModel(model, startms, endms,
                                        _sequenceElements, _seqData,
                                        _suspendRender, modelsChangeCount, clear);
}

void xLightsFrame::RequestRenderForModel(const std::string &model, int startms, int endms) {
    // Post the render to the event loop instead of running it inline. Callers
    // such as Effect::IncrementChangeCount (effect-symbol propagation) invoke
    // this while holding an effect's settingsLock; rendering synchronously there
    // deadlocks the render workers. EVT_RENDER_RANGE is handled by RenderRange
    // at the top of the event loop once the lock has been released.
    if (_suspendRender) return;
    RenderCommandEvent event(model, startms, endms, false, false);
    wxPostEvent(this, event);
}

// ---------------------------------------------------------------------------
// RenderRange — dispatches RenderCommandEvent to the appropriate engine call
// ---------------------------------------------------------------------------

void xLightsFrame::RenderRange(RenderCommandEvent& evt)
{
    if (evt.deleted) {
        selectedEffect = 0;
    }
    if (evt.model == "") {
        if ((evt.start != -1) && (evt.end != -1)) {
            RenderTimeSlice(evt.start, evt.end);
        } else {
            if (!_suspendRender)
                _renderEngine->RenderDirtyModels(_sequenceElements, _seqData, _suspendRender, modelsChangeCount);
        }
    } else {
        if (!_suspendRender)
            RenderEffectForModel(evt.model, evt.start, evt.end, evt.clear);
    }
}

// ---------------------------------------------------------------------------
// RenderDone — UI refresh after a render group completes
// ---------------------------------------------------------------------------

void xLightsFrame::RenderDone()
{
    mainSequencer->PanelEffectGrid->Refresh();
}

// ---------------------------------------------------------------------------
// Progress dialog / status bar management
// ---------------------------------------------------------------------------

void xLightsFrame::OnProgressBarDoubleClick(wxMouseEvent& /*evt*/)
{
    if (_renderEngine->GetRenderProgressInfo().empty()) {
        return;
    }
    for (auto it : _renderEngine->GetRenderProgressInfo()) {
        if (it->progressSink) {
            it->progressSink->Show();
            return;
        }
    }
}

void xLightsFrame::OnRenderStatusTimerTrigger(wxTimerEvent& /*event*/)
{
    UpdateRenderStatus();
}

void xLightsFrame::UpdateRenderStatus()
{
    // A callback below can show a dialog, whose event loop runs the timer that calls this.
    // The batch is still in the list then, and would be finished a second time.
    wxRecursionGuard guard(_inUpdateRenderStatus);
    if (guard.IsInside()) {
        return;
    }
    if (_renderEngine->GetRenderProgressInfo().empty()) {
        RenderStatusTimer.Stop();
        return;
    }

    _renderEngine->CheckForStalledRender();

    for (auto it = _renderEngine->GetRenderProgressInfo().begin(); it != _renderEngine->GetRenderProgressInfo().end();) {
        int countModels = 0;
        int countFrames = 0;

        RenderProgressInfo* rpi = *it;
        bool shown = rpi->progressSink ? rpi->progressSink->IsShown() : false;
        if (shown) {
            // The sink builds its widgets lazily and the render threads only
            // write values into slots, so this is what makes an open dialog
            // track the render rather than freeze at whatever was true when it
            // was opened. UI thread, by virtue of being this timer.
            rpi->progressSink->UpdateProgress();
        }

        int frames = rpi->endFrame - rpi->startFrame + 1;
        if (frames <= 0) frames = 1;

        // Poll per-job frame progress for the UI progress bar.
        for (size_t row = 0; row < (size_t)rpi->numRows; ++row) {
            if (rpi->jobs[row]) {
                int i = rpi->jobs[row]->GetCurrentFrame();
                if (i > rpi->jobs[row]->GetEndFrame()) {
                    i = END_OF_RENDER_FRAME;
                }
                if (rpi->jobs[row]->GetEndFrame() > rpi->endFrame) {
                    frames += rpi->jobs[row]->GetEndFrame() - rpi->endFrame;
                }
                if (rpi->jobs[row]->GetStartFrame() < rpi->startFrame) {
                    frames += rpi->startFrame - rpi->jobs[row]->GetStartFrame();
                }
                ++countModels;
                if (i == END_OF_RENDER_FRAME) {
                    countFrames += rpi->jobs[row]->GetEndFrame() - rpi->jobs[row]->GetStartFrame() + 1;
                    if (shown) {
                        rpi->jobs[row]->UpdateProgress(100);
                    }
                } else {
                    i -= rpi->jobs[row]->GetStartFrame();
                    if (shown) {
                        int val = (i > rpi->endFrame) ? 100 : (100 * i) / frames;
                        rpi->jobs[row]->UpdateProgress(val, rpi->jobs[row]->GetStatusForUser());
                    }
                    countFrames += i;
                }
            }
        }

        if (countFrames > 0 && countModels > 0) {
            int pct = (countFrames * 80) / (countModels * frames);
            static int lastVal = 0;
            if (lastVal != pct) {
                if (ProgressBar->GetValue() != (10 + pct)) {
                    ProgressBar->SetValue(10 + pct);
                    _appProgress->SetValue(10 + pct);
                }
                lastVal = pct;
            }
        }

        // Batch completion is signaled atomically by the last RenderJob
        // reaching Done (see RenderEngine::NotifyJobFinished). The drain
        // runs on the wx main thread, so this is where we invoke the user
        // callback -- it typically touches UI.
        if (rpi->completed.load()) {
            if (IsRenderBell() && !_renderMode && mRendering) {
                wxBell();
            }
            rpi->CleanupJobs();
            _appProgress->SetValue(0);
            _appProgress->Reset();
            RenderDone();
            // The batch's own flag: the engine's count covers every batch and
            // any Render() resets it (see xLightsShowContext::IsRenderDone).
            _lastBatchStopped = rpi->IsStopped();
            rpi->callback(rpi->IsIncomplete());
            delete rpi;
            rpi = nullptr;
            it = _renderEngine->GetRenderProgressInfo().erase(it);
        } else {
            ++it;
        }
    }
}

void xLightsFrame::LogRenderStatus()
{
    spdlog::debug("Logging render status ***************");
    spdlog::debug("Render tree size. {} entries.", _renderEngine->GetRenderTree().data.size());
    spdlog::debug("Render Thread status:\n{}", (const char*)GetThreadStatusReport().c_str());
    for (const auto& it : _renderEngine->GetRenderProgressInfo()) {
        int frames = it->endFrame - it->startFrame + 1;
        spdlog::debug("Render progress rows {}, start frame {}, end frame {}, frames {}.", it->numRows.load(), it->startFrame, it->endFrame, frames);
        for (int i = 0; i < it->numRows; i++) {
            if (it->jobs[i] != nullptr) {
                auto job = it->jobs[i];
                int curFrame = job->GetCurrentFrame();
                if (curFrame > it->endFrame || curFrame == END_OF_RENDER_FRAME) {
                    curFrame = it->endFrame;
                }

                spdlog::debug("    Progress {} - {}.", (const char*)job->GetName().c_str(), (long)(curFrame - it->startFrame + 1) * 100 / frames);
                std::string su = job->GetStatusForUser();
                if (!su.empty()) {
                    spdlog::debug("             {}.", (const char*)su.c_str());
                }
                su = job->GetStatus();
                if (!su.empty()) {
                    spdlog::debug("             {}.", (const char*)su.c_str());
                }
            }
        }
    }
    spdlog::debug("*************************************");
}

// ---------------------------------------------------------------------------
// RenderGridToSeqData — full re-render (creates WxRenderProgressSink)
// ---------------------------------------------------------------------------

void xLightsFrame::RenderGridToSeqData(bool clear, std::function<void(bool)>&& done)
{
    std::function<void(bool)> callback = [this, render = ++_wholeRenders, layoutEdits = _seqData.LayoutEdits(), done = std::move(done)](bool aborted) {
        // A render that finished before the next one started says nothing about the frames of that one.
        if (render == _wholeRenders) {
            _wholeRenderPending = false;
            _lastFullRenderIncomplete = aborted;
            if (!aborted) _seqData.RenderedLayoutEdits(layoutEdits);
            _framesIncomplete = aborted && _lastBatchStopped;
            if (!_framesIncomplete) {
                _fseqLoadProblem.clear();
                _wholeRenderUnsaved = true;
            }
        }
        done(aborted);
    };
    _framesIncomplete = true;
    _wholeRenderPending = true;
    _renderEngine->BuildRenderTree(_sequenceElements, modelsChangeCount);
    if (_renderEngine->GetRenderTree().data.empty()) {
        if (clear) {
            ClearSequenceData();
        }
        callback(false);
        return;
    }

    spdlog::debug("Render tree built. {} entries.", _renderEngine->GetRenderTree().data.size());

    const int numRows = _sequenceElements.GetElementCount();
    if (numRows == 0) {
        if (clear) {
            ClearSequenceData();
        }
        callback(false);
        return;
    }
    std::list<Model*> models = _renderEngine->GetRenderTree().GetModels();
    for (auto it : _renderEngine->GetRenderProgressInfo()) {
        if (it->completed.load()) {
            continue; // keeps its result
        }
        // A batch whose setup is still queued owns no jobs yet; the flag is
        // how the cancel reaches it.
        it->abortRequested.store(true);
        for (size_t row = 0; row < (size_t)it->numRows; ++row) {
            if (it->jobs[row]) {
                it->jobs[row]->AbortRender();
            }
        }
    }
    std::list<Model*> restricts;

    spdlog::debug("Rendering {} models {} frames.", models.size(), _seqData.NumFrames());

#ifdef DOTIMING
    auto sw = std::chrono::steady_clock::now();
    _renderEngine->Render(_sequenceElements, _seqData, models, restricts, 0, _seqData.NumFrames() - 1,
           std::make_unique<WxRenderProgressSink>(this), clear,
           [this, models, restricts, sw, callback](bool) {
               printf("%s  Render 1:  %lld ms\n", xlightsFilename.c_str(),
                      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sw).count());
               auto sw2 = std::chrono::steady_clock::now();
               _renderEngine->Render(_sequenceElements, _seqData, models, restricts, 0, _seqData.NumFrames() - 1,
                      std::make_unique<WxRenderProgressSink>(this), false,
                      [this, models, restricts, sw2, callback](bool) {
                          printf("%s  Render 2:  %lld ms\n", xlightsFilename.c_str(),
                                 std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sw2).count());
                          auto sw3 = std::chrono::steady_clock::now();
                          _renderEngine->Render(_sequenceElements, _seqData, models, restricts, 0, _seqData.NumFrames() - 1,
                                 std::make_unique<WxRenderProgressSink>(this), false,
                                 [this, sw3, callback](bool aborted) {
                                     printf("%s  Render 3:  %lld ms\n", xlightsFilename.c_str(),
                                            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sw3).count());
                                     callback(aborted);
                                 });
                      });
           });
#else
    _renderEngine->Render(_sequenceElements, _seqData, models, restricts, 0, _seqData.NumFrames() - 1,
           std::make_unique<WxRenderProgressSink>(this), clear, std::move(callback));
#endif
}

// ---------------------------------------------------------------------------
// Free disk space — very large sequences are rendered into temporary files
// ---------------------------------------------------------------------------

std::string xLightsFrame::StorageProblemText(const SequenceData::Storage& storage)
{
    return "Not enough free disk space to render. " + storage.Text() + " Free up space, then render again.";
}

bool xLightsFrame::IsCanvasMode() const
{
    return CurrentSeqXmlFile != nullptr && CurrentSeqXmlFile->IsCanvasMode();
}

bool xLightsFrame::KeepSavedRender() const
{
    const bool losesLayer = !_savedRenderLacksLayer && !DataLayerProblem().empty();
    if ((!_framesIncomplete && !losesLayer) || _savedRenderIncomplete || _savedRenderFile.empty()) {
        return false;
    }
    // xlightsFilename follows the FSEQ folder in Preferences.
    return FileUtils::FileExistsNoDownload(_savedRenderFile.utf8_string()) ||
           (!_savedRenderHasOldName && FileUtils::FileExistsNoDownload(xlightsFilename.utf8_string()));
}

bool xLightsFrame::WriteSavedRender()
{
    if (_framesIncomplete && IsCanvasMode()) {
        // The next render would draw on it.
        _fseqProblem = "The sequence is not fully rendered, so no FSEQ file was written. Render All, then save again.";
        spdlog::warn("{}: {}", xlightsFilename.utf8_string(), _fseqProblem);
        return false;
    }
    // Collected instead of shown: this can run in the callback of a render, and nothing that
    // waits for renders could finish while a dialog is open there.
    std::string error;
    ConversionScope scope(this, &error);
    if (!WriteFalconPiFile(xlightsFilename)) {
        _fseqProblem = error.empty() ? "The FSEQ file could not be written." : error;
        if (!IsNonInteractiveSave()) {
            _fseqProblemShown = true;
            CallAfter(&xLightsFrame::ShowProblem, _fseqProblem);
        }
        return false;
    }
    NoteSavedRender();
    CurrentSeqXmlFile->SetOutdatedFseqs({});
    _fseqLoadProblem.clear();
    if (_framesIncomplete) {
        _savedRenderIncomplete = true;
        _fseqProblem = "The sequence is not fully rendered, so parts of the FSEQ file are dark or out of date. Render All, then save again.";
        spdlog::warn("{}: {}", xlightsFilename.utf8_string(), _fseqProblem);
    } else if (const std::string problem = DataLayerProblem(); !problem.empty()) {
        _savedRenderLacksLayer = true;
        _fseqProblem = "The FSEQ file is incomplete. " + problem;
        spdlog::warn("{}: {}", xlightsFilename.utf8_string(), _fseqProblem);
    }
    return true;
}

void xLightsFrame::RunMainThreadCalls()
{
    std::vector<std::function<void()>> calls;
    {
        std::lock_guard<std::mutex> lock(_mainThreadCallsLock);
        calls.swap(_mainThreadCalls);
    }
    for (const auto& call : calls) {
        call();
    }
}

bool xLightsFrame::WaitForRenderedEdits(int maxTimeMS)
{
    // Only waits: finishing the batches is left to UpdateRenderStatus, which may be calling this.
    const auto running = [this]() {
        const auto& batches = _renderEngine->GetRenderProgressInfo();
        return std::any_of(batches.begin(), batches.end(), [](const RenderProgressInfo* rpi) { return !rpi->completed.load(); });
    };
    if (running()) {
        SetStatusText(_("Waiting for the last edits to render."));
        StatusText->Update(); // nothing is drawn while this waits
    }
    for (int waited = 0; running(); waited += 10) {
        _renderEngine->CheckForStalledRender();
        RunMainThreadCalls();
        if (waited >= maxTimeMS) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

std::string xLightsFrame::ReloadCanvas()
{
    const wxString file = FileExists(_savedRenderFile) ? _savedRenderFile : xlightsFilename;
    const std::string name = wxFileName(file).GetFullName().utf8_string();
    std::unique_ptr<FSEQFile> header(FSEQFile::openFSEQFile(file.utf8_string()));
    if (header != nullptr && header->getStepTime() != (int)_seqData.FrameTime()) {
        return fmt::format("This canvas mode sequence draws on {}, which has a frame every {} ms while the sequence has one every {} ms. "
                           "Set the sequence timing back to {} ms, or delete the file to start from black.",
                           name, header->getStepTime(), _seqData.FrameTime(), header->getStepTime());
    }
    header.reset();
    spdlog::info("Canvas mode: loading {} again before the render.", file.utf8_string());
    ClearSequenceData();
    ConvertParameters params(file, _seqData, &_outputManager, ConvertParameters::READ_MODE_NORMAL, this, nullptr, nullptr);
    FileConverter::ReadFalconFile(params);
    if (params.load_problem.empty()) {
        return std::string();
    }
    return params.load_problem + " This canvas mode sequence draws on that file, so it was not rendered. Restore the file, or delete it to start from black.";
}

std::string xLightsFrame::RenderProblem()
{
    const auto storage = _seqData.StorageToWrite(0, INT_MAX, true);
    if (!storage.Enough()) {
        return StorageProblemText(storage);
    }
    if (IsCanvasMode() && _framesIncomplete && !AbortRender()) {
        return "The last render is still stopping. Try again in a moment.";
    }
    if (CurrentSeqXmlFile == nullptr) {
        return "The sequence was closed."; // the wait can handle events
    }
    if (IsCanvasMode() && _framesIncomplete) {
        const bool saved = KeepSavedRender();
        if (_wholeRenderUnsaved) {
            _wholeRenderUnsaved = false; // said once
            return fmt::format("The last complete render was not saved, and its frames have changed since. This canvas mode sequence will start from {} again, "
                               "so anything only that render drew is lost. Put back any effects you replaced since then, or try again to go on without them.",
                               saved ? "the saved FSEQ file" : "black");
        }
        if (saved) {
            // Effects over black would be saved over the only copy of what is under them.
            if (const std::string problem = ReloadCanvas(); !problem.empty()) {
                return problem;
            }
        } else {
            ClearSequenceData();
        }
        _framesIncomplete = false;
        _fseqLoadProblem.clear();
    }
    return std::string();
}

void xLightsFrame::ShowProblem(const std::string& problem)
{
    if (IsNonInteractiveSave()) {
        SetStatusTextWarning(wxString::FromUTF8(problem));
    } else {
        DisplayError(problem, this);
    }
}

std::string xLightsFrame::FramesProblem() const
{
    if (!_framesIncomplete) {
        return "";
    }
    if (_wholeRenderPending) {
        return "The sequence is still rendering. Try again when it is done.";
    }
    return std::string("The sequence is not fully rendered") +
           (_fseqLoadProblem.empty() ? "" : ", and its saved FSEQ file could not be loaded") + ". Render All first.";
}

std::string xLightsFrame::FramesOrLayerProblem() const
{
    const std::string problem = FramesProblem();
    return problem.empty() ? DataLayerProblem() : problem;
}

// ---------------------------------------------------------------------------
// RenderTimeSlice — renders a time range with full UI state management
// ---------------------------------------------------------------------------

void xLightsFrame::RenderTimeSlice(int startms, int endms)
{
    _renderEngine->BuildRenderTree(_sequenceElements, modelsChangeCount);
    spdlog::debug("Render tree built for time slice {}ms-{}ms. {} entries.",
                  startms, endms, _renderEngine->GetRenderTree().data.size());

    if (_renderEngine->GetRenderTree().data.empty()) {
        return;
    }
    const int numRows = _sequenceElements.GetElementCount();
    if (numRows == 0) {
        return;
    }
    std::list<Model*> models = _renderEngine->GetRenderTree().GetModels();
    std::list<Model*> restricts;
    if (startms < 0) startms = 0;
    if (endms < 0)   endms   = 0;

    int startframe = startms / _seqData.FrameTime() - 1;
    if (startframe < 0) startframe = 0;
    int endframe = endms / _seqData.FrameTime() + 1;
    if (endframe >= (int)_seqData.NumFrames()) endframe = _seqData.NumFrames() - 1;
    if (endframe < startframe) return;

    if (!_renderEngine->HasStorageFor(_sequenceElements, _seqData, models, nullptr, startframe, endframe)) {
        return;
    }

    EnableSequenceControls(false);
    mRendering = true;
    ProgressBar->Show();
    GaugeSizer->Layout();
    SetStatusText(_("Rendering all layers for time slice"));
    ProgressBar->SetValue(0);
    _appProgress->SetValue(0);
    _appProgress->Reset();

    auto sw = std::chrono::steady_clock::now();
    // Never clear: the effects render over the data layers
    // RenderIseqData loaded, and rows without effects aren't re-rendered, so a
    // clear would leave the data-layer channels in this slice black.
    _renderEngine->Render(_sequenceElements, _seqData, models, restricts, startframe, endframe,
           std::make_unique<WxRenderProgressSink>(this), false,
           [this, sw](bool /*aborted*/) {
               spdlog::info("   Effects done.");
               ProgressBar->SetValue(100);
               float elapsedTime = std::chrono::duration_cast<std::chrono::milliseconds>(
                                       std::chrono::steady_clock::now() - sw)
                                       .count() /
                                   1000.0f;
               std::string displayBuff = fmt::format("Rendered in {:7.3f} seconds", elapsedTime);
               CallAfter(&xLightsFrame::SetStatusText, wxString(displayBuff), 0);
               mRendering = false;
               EnableControlsAfterRender();
               if (!_wholeRenderPending) {
                   ProgressBar->Hide();
                   _appProgress->SetValue(0);
                   _appProgress->Reset();
                   GaugeSizer->Layout();
               }
           });
}

// ---------------------------------------------------------------------------
// DoExportModel — extract model data via RenderEngine and write to file
// ---------------------------------------------------------------------------

bool xLightsFrame::DoExportModel(unsigned int startFrame, unsigned int endFrame,
                                  const std::string& model, const std::string& fn,
                                  const std::string& fmt, bool doRender, std::string* error)
{
    if (error != nullptr) {
        error->clear();
    }
    // With `error` (automation) it collects the message instead of showing a box nobody may close.
    ConversionScope scope(this, error);
    auto fail = [this](const std::string& msg) {
        ConversionError(msg);
        return false;
    };

    if (!doRender) {
        if (const std::string problem = FramesProblem(); !problem.empty()) {
            return fail("Not exported. " + problem);
        }
    }

    if (endFrame == 0)
        endFrame = _seqData.NumFrames();

    Model* m = GetModel(model);
    if (m == nullptr)
        return fail("Unknown model: " + model);

    std::string filename(fn);
    std::string format(fmt);
    const bool isGroup = m->GetDisplayAs() == DisplayAsType::ModelGroup;
    // Groups have no single buffer, so the sparse fseq is their only format.
    if (isGroup && format.substr(0, 3) != "xLi")
        return fail("A model group can only be exported as an fseq file.");
    // wxYield and the render wait below serve automation requests too; none may
    // change or close the sequence being exported.
    SequenceBusyScope busy(this, "Export Model");

    auto sw = std::chrono::steady_clock::now();
    std::string Out3 = format.substr(0, 3);

    if (Out3 == "LSP") {
        filename = filename + "_USER";
    }
    std::filesystem::path oName(filename);

    if (oName.parent_path().empty()) {
        oName = std::filesystem::path(CurrentDir.ToStdString()) / oName.filename();
    }
    std::string fullpath;

    SetStatusText(fmt::format("Starting Export for {} - {}", format, Out3));
    wxYield();

    if (doRender) {
        std::string problem;
        if (!RenderAll(&problem)) {
            return fail("Not exported. " + problem);
        }
        while (mRendering) {
            wxYield();
        }
        if (_framesIncomplete) {
            return fail("Not exported. The render was stopped before it finished.");
        }
    }
    if (format.substr(0, 3) == "xLi") {
        oName.replace_extension(".fseq");
        fullpath = oName.string();
        // Only a whole-sequence export lines up with the audio.
        std::string media = (startFrame == 0 && endFrame >= _seqData.NumFrames()) ? mediaFilename : std::string();
        bool ok = FSEQFileIO::WriteModel(fullpath, _seqData, m, startFrame, endFrame, media);
        float s = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sw).count();
        s /= 1000;
        if (ok) {
            SetStatusText(fmt::format("Finished writing model: {} in {:.3f}s ", fullpath, s));
        } else {
            SetStatusText(fmt::format("Failed writing model: {}", fullpath));
            ConversionError("Unable to write " + fullpath + ".");
        }
        return ok;
    }

    auto exported = _renderEngine->ExportModelData(model, _seqData);
    if (!exported.data)
        return fail("Unable to get the data of model " + model + ".");

    SequenceData* data = exported.data.get();
    int cpn = exported.chansPerNode;
    bool canceled = false;
    bool written = true; // the writers without a result report through ConversionError

    if (Out3 == "Lcb") {
        oName.replace_extension(".lcb");
        fullpath = oName.string();
        int lcbVer = 1;
        if (format.find("S5") != std::string::npos) {
            lcbVer = 2;
        }
        WriteLcbFile(fullpath, data->NumChannels(), startFrame, endFrame, data, lcbVer, cpn);
    } else if (Out3 == "Vir") {
        oName.replace_extension(".vir");
        fullpath = oName.string();
        WriteVirFile(fullpath, data->NumChannels(), startFrame, endFrame, data);
    } else if (Out3 == "LSP") {
        oName.replace_extension(".xml");
        fullpath = oName.string();
        WriteLSPFile(fullpath, data->NumChannels(), startFrame, endFrame, data, cpn);
    } else if (Out3 == "HLS") {
        oName.replace_extension(".hlsnc");
        fullpath = oName.string();
        WriteHLSFile(fullpath, data->NumChannels(), startFrame, endFrame, data);
    } else if (Out3 == "FPP") {
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        oName.replace_extension(".eseq");
        fullpath = oName.string();
        bool v2 = format.find("Compressed") != std::string::npos;
        WriteFalconPiModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), v2);
    } else if (Out3 == "Com") {
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        oName.replace_extension(".mp4");
        fullpath = oName.string();
        written = WriteVideoModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), GetModel(model), true, false, false, 0, 0, canceled);
    } else if (Out3 == "Hig") {
        // High Quality Compressed Video, *.mp4 — HEVC at a high bitrate (AVFoundation).
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        oName.replace_extension(".mp4");
        fullpath = oName.string();
        written = WriteVideoModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), GetModel(model), true, /*highQuality*/ true, false, 0, 0, canceled);
    } else if (Out3 == "Unc") {
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        fullpath = oName.string();
        written = WriteVideoModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), GetModel(model), false, false, false, 0, 0, canceled);
    } else if (Out3 == "Los") {
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        oName.replace_extension(".mov");
        fullpath = oName.string();
        written = WriteVideoModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), GetModel(model), false, false, false, 0, 0, canceled);
    } else if (Out3 == "Pro") {
        // ProRes 4444 Video, *.mov — 4:4:4 near-lossless, smaller than rawvideo
        // (AVFoundation ProRes 4444 on macOS, prores_ks on FFmpeg elsewhere).
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        oName.replace_extension(".mov");
        fullpath = oName.string();
        written = WriteVideoModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), GetModel(model), false, /*highQuality*/ false, /*forceProRes*/ true, 0, 0, canceled);
    } else if (Out3 == "HD ") {
        // HD ProRes Video, *.mov — ProRes 4444 near-lossless at 1920x1080.
        // The model's native channel count is unchanged; the render is scaled
        // up at export time using nearest-neighbour interpolation.
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        oName.replace_extension(".mov");
        fullpath = oName.string();
        written = WriteVideoModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), GetModel(model),
                                      /*compressed*/ false, /*highQuality*/ false, /*forceProRes*/ true,
                                      /*exportWidth*/ 1920, /*exportHeight*/ 1080, canceled);
    } else if (Out3 == "Min") {
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        oName.replace_extension(".bin");
        fullpath = oName.string();
        WriteMinleonNECModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), GetModel(model));
    } else if (Out3 == "GIF") {
        int stChan = m->GetNumberFromChannelString(m->ModelStartChannel);
        oName.replace_extension(".gif");
        fullpath = oName.string();
        written = WriteGIFModelFile(fullpath, data->NumChannels(), startFrame, endFrame, data, stChan, data->NumChannels(), GetModel(model), _seqData.FrameTime());
    } else {
        return fail("Unknown export format: " + format);
    }

    if (canceled) {
        SetStatusText(fmt::format("Export of model {} canceled.", model));
        if (error != nullptr) {
            *error = "The export was canceled.";
        }
        return false;
    }
    if (!written) {
        return fail("Unable to write " + fullpath + ".");
    }
    if (_conversionFailed) {
        SetStatusText(fmt::format("Failed writing model: {}", fullpath));
        return false;
    }
    float s = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - sw).count();
    s /= 1000;
    SetStatusText(fmt::format("Finished writing model: {} in {:.3f}s ", fullpath, s));

    return true;
}

// ---------------------------------------------------------------------------
// ExportModel — UI dialog + export dispatch
// ---------------------------------------------------------------------------

void xLightsFrame::ExportModel(wxCommandEvent& command)
{
    unsigned int startFrame = 0;
    unsigned int endFrame = _seqData.NumFrames();
    std::string cmdStr = command.GetString().ToStdString();
    std::vector<std::string> as;
    Split(cmdStr, '|', as);
    if (as.size() == 3) {
        startFrame = (int)std::strtol(as[1].c_str(), nullptr, 10);
        endFrame   = (int)std::strtol(as[2].c_str(), nullptr, 10);
    }

    std::string model = as[0];
    Model* m = GetModel(model);
    if (m == nullptr)
        return;

    bool isgroup = (m->GetDisplayAs() == DisplayAsType::ModelGroup);

    bool isboxed = false;
    if (dynamic_cast<ModelWithScreenLocation<BoxedScreenLocation>*>(m) != nullptr) {
        isboxed = true;
    }

    SeqExportDialog dialog(this, m->GetName());
    dialog.ModelExportTypes(isgroup || !isboxed, isgroup);
    dialog.SetExportType(command.GetString().Contains('|'), command.GetInt() == 1);

    if (dialog.ShowModal() == wxID_OK) {
        std::string filename = dialog.GetExportFilename();
        ObtainAccessToURL(filename, true);
        EnableSequenceControls(false);
        std::string format = dialog.GetExportFormat().ToStdString();

        DoExportModel(startFrame, endFrame, model, filename, format, command.GetInt() == 1);
        EnableSequenceControls(true);
    }
}
