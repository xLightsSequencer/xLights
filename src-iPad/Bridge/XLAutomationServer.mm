/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#import "XLAutomationServer.h"
#import "XLSequenceDocument.h"
#import "XLCollabSession.h"

#include "iPadRenderContext.h"
#include "collab/CollabController.h"
#include "render/AutomationHttp.h"
#include "render/AutomationService.h"
#include "render/SeqAutomation.h"
#include "render/SeqAutomationAgents.h"
#include "render/SeqAutomationConsent.h"
#include "render/SequenceElements.h"
#include "render/SequenceFile.h"
#include "render/UndoManager.h"
#include "render/ShowMergeApply.h"
#include "collab/CollabLayout.h"
#include "utils/ip_utils.h"
#include "xLightsVersion.h"

#include <Network/Network.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <string>

@interface XLAutomationRequest ()
@property (nonatomic, readwrite) NSString* requestId;
@property (nonatomic, readwrite) NSString* client;
@property (nonatomic, readwrite) NSString* purpose;
@property (nonatomic, readwrite) NSArray<NSString*>* rows;
@property (nonatomic, readwrite) BOOL layout;
@property (nonatomic, readwrite) BOOL forLayoutOnly;
@property (nonatomic, readwrite) NSString* callerDescription;
@end
@implementation XLAutomationRequest
@end

@interface XLAutomationEdit ()
@property (nonatomic, readwrite) NSString* label;
@property (nonatomic, readwrite) BOOL rowsChanged;
@property (nonatomic, readwrite) BOOL stepKept;
@end
@implementation XLAutomationEdit
@end

@interface XLAutomationAgentStep ()
@property (nonatomic, readwrite) NSString* label;
@property (nonatomic, readwrite) BOOL undone;
@end
@implementation XLAutomationAgentStep
@end

@interface XLAutomationAgent ()
@property (nonatomic, readwrite) NSString* token;
@property (nonatomic, readwrite) NSString* client;
@property (nonatomic, readwrite) NSString* purpose;
@property (nonatomic, readwrite) uint32_t colorRGB;
@property (nonatomic, readwrite) BOOL live;
@property (nonatomic, readwrite) NSString* message;
@property (nonatomic, readwrite) NSArray<NSString*>* focusRows;
@property (nonatomic, readwrite) NSInteger focusStartMS;
@property (nonatomic, readwrite) NSInteger focusEndMS;
@property (nonatomic, readwrite) NSArray<XLAutomationAgentStep*>* steps;
@end
@implementation XLAutomationAgent
@end

@interface XLAutomationAgentClient ()
@property (nonatomic, readwrite) NSString* client;
@property (nonatomic, readwrite) uint32_t colorRGB;
@property (nonatomic, readwrite) BOOL live;
@property (nonatomic, readwrite) NSString* message;
@property (nonatomic, readwrite) NSArray<XLAutomationAgentStep*>* steps;
@end
@implementation XLAutomationAgentClient
@end

@interface XLAutomationLayoutChange ()
@property (nonatomic, readwrite) NSArray<NSString*>* removed;
@property (nonatomic, readwrite) NSArray<NSArray<NSString*>*>* renamed;
@end
@implementation XLAutomationLayoutChange
- (instancetype)init {
    if ((self = [super init])) {
        _removed = @[];
        _renamed = @[];
    }
    return self;
}
@end

@interface XLAutomationServer ()
- (void)fireEvent:(XLAutomationEvent)event payload:(id _Nullable)payload;
- (void)fireAgentsChanged;
- (void)setListening:(BOOL)listening status:(NSString*)status;
@end

namespace {

int64_t SteadyNowMS() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

NSString* NS(const std::string& s) {
    return [NSString stringWithUTF8String:s.c_str()] ?: @"";
}

XLAutomationRequest* RequestObject(const EditSessionRequest& r) {
    XLAutomationRequest* o = [XLAutomationRequest new];
    o.requestId = NS(r.id);
    o.client = NS(r.client);
    o.purpose = NS(r.purpose);
    NSMutableArray<NSString*>* rows = [NSMutableArray array];
    for (const auto& row : r.rows) {
        [rows addObject:NS(row)];
    }
    o.rows = rows;
    o.layout = r.layout;
    o.forLayoutOnly = r.sequenceFile.empty();
    o.callerDescription = NS(r.callerDescription);
    return o;
}

// Serves the core commands from the iPad's render context. Main thread.
class iPadAutomationHost : public ISeqAutomationHost {
public:
    iPadAutomationHost(XLAutomationServer* server, XLSequenceDocument* doc) :
        _server(server), _doc(doc) {}

    SeqAutomationSessions sessions;
    AutomationApproval approval = AutomationApproval::Auto;
    bool collabClient = false;

    iPadRenderContext* Context() const { return static_cast<iPadRenderContext*>([_doc renderContext]); }

    xLightsShowContext& Show() override { return *Context(); }
    bool HasOpenSequence() const override { return Context() != nullptr && Context()->IsSequenceLoaded(); }
    int SequenceDurationMS() const override {
        ::SequenceFile* sf = Context() != nullptr ? Context()->GetSequenceFile() : nullptr;
        return sf != nullptr ? sf->GetSequenceDurationMS() : 0;
    }
    std::string SequenceFile() const override {
        ::SequenceFile* sf = Context() != nullptr ? Context()->GetSequenceFile() : nullptr;
        return sf != nullptr ? sf->GetFullPath() : std::string();
    }
    std::string SequenceName() const override {
        std::string path = SequenceFile();
        size_t slash = path.find_last_of('/');
        std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
        size_t dot = name.rfind('.');
        return dot == std::string::npos ? name : name.substr(0, dot);
    }
    std::string SequenceMedia() const override {
        ::SequenceFile* sf = Context() != nullptr ? Context()->GetSequenceFile() : nullptr;
        return sf != nullptr ? sf->GetMediaFile() : std::string();
    }
    bool UndoRedo(bool redo) override {
        _editsAppliedFired = true; // the handler below does the undo bookkeeping itself
        XLAutomationServer* s = _server;
        BOOL (^handler)(BOOL) = s.undoRedoHandler;
        return handler != nil && handler(redo);
    }
    PhonemeDictionary* Phonemes() override { return Context() != nullptr ? &Context()->GetPhonemeDictionary(false) : nullptr; }
    void ImportedVideos(const std::vector<std::string>& files) override {
        // The import sheet's GIF->Pictures rewrite, so imported GIF Video effects play now.
        if (iPadRenderContext* ctx = Context()) ctx->ConvertUnplayableGifVideoEffects(files);
    }
    bool IsCollabClient() const override { return collabClient; }
    bool RequiresConsent() const override { return approval != AutomationApproval::Off; }
    SeqAutomationSessions* Sessions() override { return &sessions; }
    bool PromptForConsent(const EditSessionRequest& request) override {
        // Shown after this request answers "pending".
        XLAutomationRequest* r = RequestObject(request);
        __weak XLAutomationServer* weakServer = _server;
        dispatch_async(dispatch_get_main_queue(), ^{
          [weakServer fireEvent:XLAutomationEventPrompt payload:r];
        });
        return true;
    }
    int64_t NowMS() const override { return SteadyNowMS(); }
    std::string BusyReason() const override {
        XLAutomationServer* s = _server;
        NSString* _Nullable (^handler)(void) = s.busyHandler;
        NSString* why = handler != nil ? handler() : nil;
        return why != nil ? std::string(why.UTF8String) : std::string();
    }
    void EditsApplied(const Collab::SequenceChange& change) override {
        if (iPadRenderContext* ctx = Context()) {
            ctx->MarkRemoteChange(change.rows, change.everything ? -1 : change.startMS, change.everything ? -1 : change.endMS);
        }
        XLAutomationEdit* e = [XLAutomationEdit new];
        e.label = NS(change.label);
        e.rowsChanged = change.rowsAdded || change.rowsRemoved || change.rowsReordered || change.rowsRenamed;
        e.stepKept = YES;
        _editsAppliedFired = true;
        [_server fireEvent:XLAutomationEventEditApplied payload:e];
    }

    // Around each request: an edit that failed or was rolled back doesn't
    // reach EditsApplied, but it still touched the sequence (and a failed
    // rollback leaves its step on the undo stack), so the UI is refreshed
    // and its undo bookkeeping kept in step with the core's.
    void BeginRequest() {
        _editsAppliedFired = false;
        if (iPadRenderContext* ctx = Context(); ctx != nullptr && ctx->IsSequenceLoaded()) {
            UndoManager& undo = ctx->GetSequenceElements().get_undo_mgr();
            _historyBefore = undo.GetHistorySerial();
            _stepsBefore = undo.GetUndoStepCount();
            _watching = true;
        } else {
            _watching = false;
        }
    }
    void EndRequest() {
        iPadRenderContext* ctx = Context();
        if (!_watching || _editsAppliedFired || ctx == nullptr || !ctx->IsSequenceLoaded()) return;
        UndoManager& undo = ctx->GetSequenceElements().get_undo_mgr();
        if (undo.GetHistorySerial() == _historyBefore) return;
        const bool kept = undo.GetUndoStepCount() > _stepsBefore;
        ctx->MarkRemoteChange({}, -1, -1);
        XLAutomationEdit* e = [XLAutomationEdit new];
        e.label = kept ? NS(undo.GetUndoString()) : @"";
        e.rowsChanged = YES;
        e.stepKept = kept;
        [_server fireEvent:XLAutomationEventEditApplied payload:e];
    }

    bool SerializeLayout(Collab::LayoutFiles& out) override {
        iPadRenderContext* ctx = Context();
        return ctx != nullptr && ctx->SerializeLayoutFiles(out.rgbEffects, out.networks);
    }
    bool SerializeNetworks(std::string& out) override {
        iPadRenderContext* ctx = Context();
        if (ctx == nullptr || ctx->GetShowDirectory().empty()) return false;
        out = ctx->GetOutputManager().SaveToString();
        return true;
    }
    bool ApplyLayout(const Collab::LayoutFiles& current, const Collab::LayoutFiles& target, std::string& why) override {
        iPadRenderContext* ctx = Context();
        if (ctx == nullptr) {
            why = "No show folder is open.";
            return false;
        }
        ShowMergeApply::LayoutChanges changes;
        if (!ctx->ApplyLiveLayout(current.rgbEffects, target.rgbEffects, current.rgbEffects != target.rgbEffects, target.networks,
                                  current.networks != target.networks, changes)) {
            why = "The layout could not be changed right now (the render is busy or a model is being dragged).";
            return false;
        }
        XLAutomationLayoutChange* c = [XLAutomationLayoutChange new];
        NSMutableArray<NSString*>* removed = [NSMutableArray array];
        for (const auto& n : changes.modelsRemoved) [removed addObject:NS(n)];
        for (const auto& n : changes.objectsRemoved) [removed addObject:NS(n)];
        NSMutableArray<NSArray<NSString*>*>* renamed = [NSMutableArray array];
        for (const auto& [from, to] : changes.modelsRenamed) [renamed addObject:@[ NS(from), NS(to) ]];
        c.removed = removed;
        c.renamed = renamed;
        [_server fireEvent:XLAutomationEventLayoutApplied payload:c];
        return true;
    }
    void PushLayoutUndo(const std::string& label, const Collab::LayoutFiles& before, const Collab::LayoutFiles& after) override {
        (void)label;
        if (iPadRenderContext* ctx = Context()) ctx->PushLayoutFilesUndo(before, after);
    }
    std::string LayoutBusyReason() const override {
        iPadRenderContext* ctx = Context();
        if (ctx == nullptr || !ctx->HasModelManager()) return "no show folder is open";
        if (ctx->IsLayoutLocked()) {
            const std::string why = ctx->GetLayoutLockReason();
            return why.empty() ? std::string("the layout is locked") : why;
        }
        if (ctx->IsLayoutGestureActive() || [XLCollabSession layoutFieldFocused]) {
            return "the user is in the middle of a layout edit; try again in a moment";
        }
        return {};
    }
    bool SaveSequence(const std::string& path, std::string& why) override {
        NSString* _Nullable (^handler)(NSString* _Nullable) = _server.saveHandler;
        if (handler == nil) return ISeqAutomationHost::SaveSequence(path, why);
        NSString* err = handler(path.empty() ? nil : [NSString stringWithUTF8String:path.c_str()]);
        if (err != nil) why = err.UTF8String;
        return err == nil;
    }
    bool RenderAll(bool highDefinition, bool& finished, std::string& why) override {
        NSString* _Nullable (^handler)(void) = _server.renderHandler;
        if (handler == nil) return ISeqAutomationHost::RenderAll(highDefinition, finished, why);
        finished = false; // the iPad renders in the background
        NSString* err = handler();
        if (err != nil) why = err.UTF8String;
        return err == nil;
    }
    std::string ControllerUploadStatusToken(const std::string& controllerName) override {
        NSString* name = [NSString stringWithUTF8String:controllerName.c_str()];
        NSString* token = name != nil ? [_doc controllerUploadStatusToken:name] : nil;
        return token != nil ? std::string(token.UTF8String) : std::string();
    }
    bool LastFullRenderIncomplete() const override {
        iPadRenderContext* ctx = Context();
        return ctx != nullptr && ctx->WasRenderAborted();
    }
    bool IsCheckOptionDisabled(const std::string& option) const override {
        iPadRenderContext* ctx = Context();
        return ctx != nullptr && ctx->IsCheckOptionDisabled(option);
    }
    bool SetOutputToLights(bool on, std::string& why) override {
        NSString* _Nullable (^handler)(BOOL) = _server.lightsHandler;
        if (handler == nil) return ISeqAutomationHost::SetOutputToLights(on, why);
        NSString* err = handler(on);
        if (err != nil) why = err.UTF8String;
        return err == nil;
    }
    bool SaveLayout(std::string& why) override {
        iPadRenderContext* ctx = Context();
        if (ctx == nullptr) {
            why = "No show folder is open.";
            return false;
        }
        if (ctx->RefusesLayoutFileWrite("an automation layout save")) {
            why = ctx->IsLayoutLocked() ? "The layout is locked: " + ctx->GetLayoutLockReason() : "Only the collaboration session host saves the layout.";
            return false;
        }
        if (!ctx->SaveLayoutChanges()) {
            why = ctx->LayoutFilesChangedOnDisk().empty()
                      ? "Saving the layout failed (see the log)."
                      : "The layout files were changed on disk by another app; save from the layout editor to choose what to keep.";
            return false;
        }
        [_server fireEvent:XLAutomationEventLayoutApplied payload:[XLAutomationLayoutChange new]];
        return true;
    }

private:
    __weak XLAutomationServer* _server;
    __unsafe_unretained XLSequenceDocument* _doc; // the server holds it
    bool _editsAppliedFired = false;
    bool _watching = false;
    uint64_t _historyBefore = 0;
    size_t _stepsBefore = 0;
};

// One HTTP request per connection.
struct Connection {
    nw_connection_t connection = nil;
    AutomationHttpParser parser;
    std::string peer;
    NSInteger generation = 0; // the listener generation that accepted it
    std::atomic<bool> answered{ false };
    // Set once the whole request is in: the timeout is only for a client
    // that never finishes sending, not for a slow command (an edit already
    // applied must not lose its reply and be retried).
    std::atomic<bool> received{ false };
    // On the server queue: the body bytes counted against kMaxBufferedBytes,
    // and whether the connection has been counted for its peer.
    size_t reservedBytes = 0;
    bool headChecked = false;
    bool released = false;
};

constexpr int kMaxConnections = 16;
// Connections from one remote address, so a single computer can't hold every
// slot with idle or slow requests.
constexpr int kMaxConnectionsPerRemotePeer = 4;
// Body bytes announced by the requests being received, all connections
// together: each is held in memory until it is whole.
constexpr size_t kMaxBufferedBytes = 64 * 1024 * 1024;
constexpr int64_t kRequestTimeoutSec = 15;

} // namespace

@implementation XLAutomationServer {
    XLSequenceDocument* _document;
    std::unique_ptr<iPadAutomationHost> _host;
    dispatch_queue_t _queue;
    nw_listener_t _listener;
    NSMutableSet* _connections; // nw_connection_t, touched on _queue
    std::map<std::string, int> _peerConnections; // remote address -> open connections, on _queue
    size_t _bufferedBytes; // on _queue
    BOOL _listening;
    NSString* _statusText;
    std::atomic<NSInteger> _generation; // ignores callbacks from a listener already stopped; read on several queues
}

- (instancetype)initWithDocument:(XLSequenceDocument*)document {
    if ((self = [super init])) {
        _document = document;
        _host = std::make_unique<iPadAutomationHost>(self, document);
        _queue = dispatch_queue_create("org.xlights.automation", DISPATCH_QUEUE_SERIAL);
        _connections = [NSMutableSet set];
        _bufferedBytes = 0;
        _statusText = @"Off";
        __weak XLAutomationServer* weakSelf = self;
        _host->sessions.onChanged = [weakSelf]() {
            XLAutomationServer* s = weakSelf;
            if (s == nil) return;
            if ([NSThread isMainThread]) {
                [s fireEvent:XLAutomationEventSessionsChanged payload:nil];
                [s fireAgentsChanged];
            } else {
                dispatch_async(dispatch_get_main_queue(), ^{
                  XLAutomationServer* m = weakSelf;
                  [m fireEvent:XLAutomationEventSessionsChanged payload:nil];
                  [m fireAgentsChanged];
                });
            }
        };
        __weak XLAutomationServer* weakForAgents = self;
        _host->sessions.Agents().onChanged = [weakForAgents]() {
            if ([NSThread isMainThread]) {
                XLAutomationServer* m = weakForAgents;
                [m fireAgentsChanged];
            } else {
                dispatch_async(dispatch_get_main_queue(), ^{
                  XLAutomationServer* m = weakForAgents;
                  [m fireAgentsChanged];
                });
            }
        };
    }
    return self;
}

- (void)dealloc {
    _host->sessions.onChanged = nullptr;
    _host->sessions.Agents().onChanged = nullptr;
    if (_listener != nil) {
        nw_listener_cancel(_listener);
    }
}

- (void)fireAgentsChanged {
    void (^handler)(void) = self.agentsChangedHandler;
    if (handler != nil) handler();
}

- (NSArray<XLAutomationAgent*>*)agents {
    NSMutableArray<XLAutomationAgent*>* out = [NSMutableArray array];
    for (const auto& a : _host->sessions.Agents().All()) {
        if (a.closed) continue;
        XLAutomationAgent* o = [XLAutomationAgent new];
        o.token = NS(a.token);
        o.client = NS(a.client);
        o.purpose = NS(a.purpose);
        o.colorRGB = ((uint32_t)a.colour.Red() << 16) | ((uint32_t)a.colour.Green() << 8) | (uint32_t)a.colour.Blue();
        o.live = _host->sessions.Find(a.token) != nullptr;
        o.message = NS(a.message);
        NSMutableArray<NSString*>* rows = [NSMutableArray array];
        for (const auto& r : a.focusRows) [rows addObject:NS(r)];
        o.focusRows = rows;
        o.focusStartMS = a.focusStartMS;
        o.focusEndMS = a.focusEndMS;
        NSMutableArray<XLAutomationAgentStep*>* steps = [NSMutableArray array];
        for (const auto& st : a.steps) {
            XLAutomationAgentStep* so = [XLAutomationAgentStep new];
            so.label = NS(st.label);
            so.undone = st.undone;
            [steps addObject:so];
        }
        o.steps = steps;
        [out addObject:o];
    }
    return out;
}

- (NSArray<XLAutomationAgentClient*>*)agentClients {
    NSMutableArray<XLAutomationAgentClient*>* out = [NSMutableArray array];
    for (const auto& c : _host->sessions.AgentClients()) {
        XLAutomationAgentClient* o = [XLAutomationAgentClient new];
        o.client = NS(c.client);
        o.colorRGB = ((uint32_t)c.colour.Red() << 16) | ((uint32_t)c.colour.Green() << 8) | (uint32_t)c.colour.Blue();
        o.live = c.live;
        o.message = NS(c.message);
        NSMutableArray<XLAutomationAgentStep*>* steps = [NSMutableArray array];
        for (const auto& st : c.steps) {
            XLAutomationAgentStep* so = [XLAutomationAgentStep new];
            so.label = NS(st.label);
            so.undone = st.undone;
            [steps addObject:so];
        }
        o.steps = steps;
        [out addObject:o];
    }
    return out;
}

- (BOOL)undoAgentClientSteps:(NSString*)client count:(NSInteger)count message:(NSString**)message {
    _host->BeginRequest();
    SeqAutomationResult r = UndoClientSteps(*_host, client.UTF8String, (int)count);
    _host->EndRequest();
    if (message != nullptr) {
        std::string text;
        for (const char* key : { "stoppedAt", "msg" }) {
            if (text.empty() && r.body.is_object() && r.body.contains(key) && r.body[key].is_string()) text = r.body[key].get<std::string>();
        }
        if (text.empty() && r.code >= 400) text = "Nothing was undone.";
        *message = text.empty() ? nil : NS(text);
    }
    return r.code < 400 && r.body.is_object() && r.body.contains("undone") && r.body["undone"].is_array() && !r.body["undone"].empty();
}

- (void)stopAgentClient:(NSString*)client {
    _host->sessions.EndAgentClient(client.UTF8String);
}

- (void)closeAgentClient:(NSString*)client {
    _host->sessions.CloseAgentClient(client.UTF8String);
}

- (void)fireEvent:(XLAutomationEvent)event payload:(id)payload {
    if (self.eventHandler != nil) {
        self.eventHandler(event, payload);
    }
}

- (NSInteger)approvalMode {
    return (NSInteger)_host->approval;
}

- (void)setApprovalMode:(NSInteger)approvalMode {
    _host->approval = AutomationApprovalFromInt((int)approvalMode);
}

- (BOOL)collabClient {
    return _host->collabClient;
}

- (void)setCollabClient:(BOOL)collabClient {
    _host->collabClient = collabClient;
}

- (BOOL)listening {
    return _listening;
}

- (NSString*)statusText {
    return _statusText;
}

- (void)setListening:(BOOL)listening status:(NSString*)status {
    _listening = listening;
    _statusText = status;
    [self fireEvent:XLAutomationEventStateChanged payload:nil];
}

- (void)startOnPort:(NSInteger)port allowNetwork:(BOOL)allowNetwork {
    [self stop];
    const int portNumber = port == 2 ? 49914 : 49913;
    const std::string portText = std::to_string(portNumber);
    nw_parameters_t params = nw_parameters_create_secure_tcp(NW_PARAMETERS_DISABLE_PROTOCOL, NW_PARAMETERS_DEFAULT_CONFIGURATION);
    nw_parameters_set_reuse_local_address(params, true);
    nw_listener_t listener = nil;
    if (allowNetwork) {
        listener = nw_listener_create_with_port(portText.c_str(), params);
    } else {
        nw_parameters_set_local_endpoint(params, nw_endpoint_create_host("127.0.0.1", portText.c_str()));
        listener = nw_listener_create(params);
    }
    if (listener == nil) {
        [self setListening:NO status:@"Could not open the automation port."];
        return;
    }
    const NSInteger generation = _generation.fetch_add(1) + 1;
    __weak XLAutomationServer* weakSelf = self;
    NSString* where = allowNetwork ? @"this iPad and the network" : @"this iPad only";
    nw_listener_set_queue(listener, _queue);
    nw_listener_set_state_changed_handler(listener, ^(nw_listener_state_t state, nw_error_t error) {
      NSString* status = nil;
      BOOL listening = NO;
      if (state == nw_listener_state_ready) {
          listening = YES;
          status = [NSString stringWithFormat:@"Listening on port %d (%@)", portNumber, where];
      } else if (state == nw_listener_state_failed || (state == nw_listener_state_waiting && error != nil)) {
          int code = error != nil ? nw_error_get_error_code(error) : 0;
          status = code == EADDRINUSE ? [NSString stringWithFormat:@"Port %d is in use by another app.", portNumber]
                                      : [NSString stringWithFormat:@"Could not listen on port %d (error %d).", portNumber, code];
          spdlog::warn("automation: listener on port {} failed (error {})", portNumber, code);
      } else {
          return;
      }
      dispatch_async(dispatch_get_main_queue(), ^{
        XLAutomationServer* s = weakSelf;
        if (s == nil || s->_generation != generation) return;
        [s setListening:listening status:status];
      });
    });
    nw_listener_set_new_connection_handler(listener, ^(nw_connection_t c) {
      XLAutomationServer* s = weakSelf;
      if (s == nil || s->_generation != generation) {
          nw_connection_cancel(c);
          return;
      }
      [s acceptConnection:c generation:generation];
    });
    _listener = listener;
    nw_listener_start(listener);
    spdlog::info("automation: starting the listener on port {} ({})", portNumber, allowNetwork ? "network" : "loopback");
}

- (void)stop {
    ++_generation;
    if (_listener != nil) {
        nw_listener_cancel(_listener);
        _listener = nil;
    }
    NSMutableSet* conns = _connections;
    dispatch_async(_queue, ^{
      for (nw_connection_t c in conns) {
          nw_connection_cancel(c);
      }
      [conns removeAllObjects];
    });
    if (_listening || ![_statusText isEqualToString:@"Off"]) {
        [self setListening:NO status:@"Off"];
    }
}

// On _queue.
- (void)acceptConnection:(nw_connection_t)c generation:(NSInteger)generation {
    if ((int)_connections.count >= kMaxConnections) {
        nw_connection_cancel(c);
        return;
    }
    auto conn = std::make_shared<Connection>();
    conn->connection = c;
    conn->generation = generation;
    nw_endpoint_t ep = nw_connection_copy_endpoint(c);
    if (ep != nil && nw_endpoint_get_type(ep) == nw_endpoint_type_address) {
        char* addr = nw_endpoint_copy_address_string(ep);
        if (addr != nullptr) {
            conn->peer = addr;
            free(addr);
        }
    }
    const bool remote = !IsLoopbackAddress(conn->peer);
    if (remote && _peerConnections[conn->peer] >= kMaxConnectionsPerRemotePeer) {
        nw_connection_cancel(c);
        return;
    }
    ++_peerConnections[conn->peer];
    [_connections addObject:c];
    NSMutableSet* conns = _connections;
    nw_connection_set_queue(c, _queue);
    __weak XLAutomationServer* weakSelf = self;
    nw_connection_set_state_changed_handler(c, ^(nw_connection_state_t state, nw_error_t) {
      if (state == nw_connection_state_cancelled || state == nw_connection_state_failed) {
          [conns removeObject:c];
          [weakSelf releaseConnection:conn];
      }
    });
    nw_connection_start(c);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, kRequestTimeoutSec * NSEC_PER_SEC), _queue, ^{
      if (!conn->received.load() && !conn->answered.load()) {
          nw_connection_cancel(c); // a client that never finished its request
      }
    });
    [self receiveOn:conn];
}

// On _queue: gives back what the connection held (its peer slot and body reservation), once.
- (void)releaseConnection:(std::shared_ptr<Connection>)conn {
    if (conn->released) return;
    conn->released = true;
    _bufferedBytes -= std::min(_bufferedBytes, conn->reservedBytes);
    conn->reservedBytes = 0;
    auto it = _peerConnections.find(conn->peer);
    if (it != _peerConnections.end() && --it->second <= 0) _peerConnections.erase(it);
}

// On _queue.
- (void)receiveOn:(std::shared_ptr<Connection>)conn {
    __weak XLAutomationServer* weakSelf = self;
    nw_connection_receive(conn->connection, 1, 256 * 1024, ^(dispatch_data_t content, nw_content_context_t, bool complete, nw_error_t error) {
      if (content != nil) {
          dispatch_data_apply(content, ^bool(dispatch_data_t, size_t, const void* buffer, size_t size) {
            conn->parser.Feed(static_cast<const char*>(buffer), size);
            return conn->parser.GetState() == AutomationHttpParser::State::NeedMore;
          });
      }
      auto state = conn->parser.GetState();
      XLAutomationServer* s = weakSelf;
      if (s == nil) {
          nw_connection_cancel(conn->connection);
          return;
      }
      if (state == AutomationHttpParser::State::NeedMore && conn->parser.HeadReceived() && !conn->headChecked) {
          // The body is announced before it arrives: refuse it unread when
          // the bodies already being held leave no room.
          conn->headChecked = true;
          const size_t want = conn->parser.ContentLength();
          if (s->_bufferedBytes + want > kMaxBufferedBytes) {
              AutomationHttpResponse r;
              r.status = 503;
              r.body = "{\"msg\":\"Too many large requests are being received; try again shortly.\",\"worked\":false}";
              [s send:r on:conn];
              return;
          }
          s->_bufferedBytes += want;
          conn->reservedBytes = want;
      }
      if (state == AutomationHttpParser::State::Error) {
          AutomationHttpResponse r;
          r.status = conn->parser.ErrorStatus();
          r.body = "{\"msg\":\"" + conn->parser.Error() + "\",\"worked\":false}";
          [s send:r on:conn];
      } else if (state == AutomationHttpParser::State::Done) {
          conn->received = true;
          [s handle:conn];
      } else if (complete || error != nil) {
          nw_connection_cancel(conn->connection);
      } else {
          [s receiveOn:conn];
      }
    });
}

// On _queue: runs the request on the main thread, then answers.
- (void)handle:(std::shared_ptr<Connection>)conn {
    __weak XLAutomationServer* weakSelf = self;
    const NSInteger generation = conn->generation;
    dispatch_async(dispatch_get_main_queue(), ^{
      XLAutomationServer* s = weakSelf;
      // Stopped since (the app went to the background): an edit now would
      // restart rendering while suspended.
      if (s == nil || s->_generation != generation) {
          nw_connection_cancel(conn->connection);
          return;
      }
      if (s.willHandleHandler) s.willHandleHandler();
      AutomationServiceOptions options;
      options.approval = s->_host->approval;
      options.appVersion = xlights_version_string;
      s->_host->BeginRequest();
      AutomationHttpResponse r = HandleAutomationHttp(*s->_host, conn->parser.Request(), conn->peer, options);
      s->_host->EndRequest();
      dispatch_async(s->_queue, ^{
        [weakSelf send:r on:conn];
      });
    });
}

// On _queue.
- (void)send:(const AutomationHttpResponse&)response on:(std::shared_ptr<Connection>)conn {
    conn->answered = true;
    const std::string bytes = SerializeAutomationHttpResponse(response);
    dispatch_data_t data = dispatch_data_create(bytes.data(), bytes.size(), _queue, DISPATCH_DATA_DESTRUCTOR_DEFAULT);
    nw_connection_t c = conn->connection;
    nw_connection_send(c, data, NW_CONNECTION_FINAL_MESSAGE_CONTEXT, true, ^(nw_error_t) {
      nw_connection_cancel(c);
    });
}

- (XLAutomationRequest*)nextPendingRequest {
    auto r = _host->sessions.NextPending(SteadyNowMS());
    return r ? RequestObject(*r) : nil;
}

- (BOOL)isRequestPending:(NSString*)requestId {
    return _host->sessions.IsPending(requestId.UTF8String, SteadyNowMS());
}

- (BOOL)answerRequest:(NSString*)requestId allow:(BOOL)allow {
    const std::string id = requestId.UTF8String;
    return allow ? _host->sessions.Approve(id, SteadyNowMS()) : _host->sessions.Deny(id, SteadyNowMS());
}

- (void)endAllSessions {
    _host->sessions.EndAll();
}

- (void)sequenceClosed {
    _host->sessions.EndSequenceSessions();
}

- (NSArray<NSString*>*)activeClients {
    NSMutableArray<NSString*>* out = [NSMutableArray array];
    for (const auto& s : _host->sessions.Active(SteadyNowMS())) {
        [out addObject:NS(s.client)];
    }
    for (const auto& g : _host->sessions.ActiveGrants(SteadyNowMS())) {
        [out addObject:NS(g.description)];
    }
    return out;
}

+ (NSArray<NSString*>*)localAddresses {
    NSMutableArray* out = [NSMutableArray array];
    for (const auto& ip : ip_utils::GetLocalIPs()) {
        if (ip.empty() || ip.find(':') != std::string::npos) continue;
        if (ip.rfind("127.", 0) == 0 || ip.rfind("169.254.", 0) == 0) continue;
        NSString* s = [NSString stringWithUTF8String:ip.c_str()];
        if (s != nil && ![out containsObject:s]) [out addObject:s];
    }
    return out;
}

@end
