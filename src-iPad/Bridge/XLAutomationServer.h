/***************************************************************
 * This source files comes from the xLights project
 * https://www.xlights.org
 * https://github.com/xLightsSequencer/xLights
 * See the github commit history for a record of contributing
 * developers.
 * Copyright claimed based on commit dates recorded in Github
 * License: https://github.com/xLightsSequencer/xLights/blob/master/License.txt
 **************************************************************/

#import <Foundation/Foundation.h>

@class XLSequenceDocument;

NS_ASSUME_NONNULL_BEGIN

// The automation API on the iPad: an HTTP listener on the xFade A / B port
// that serves the live sequence-editing commands (xlDoAutomation and MCP;
// src-core/render/AutomationService.h). Requests are handled on the main
// thread. It runs only while the app is in the foreground: the app stops it
// on backgrounding and starts it again on return.

// A request for the user's approval (src-core/render/SeqAutomationConsent.h).
@interface XLAutomationRequest : NSObject
@property (nonatomic, readonly) NSString* requestId;
@property (nonatomic, readonly) NSString* client;  // the name the client gave
@property (nonatomic, readonly) NSString* purpose;
@property (nonatomic, readonly) NSArray<NSString*>* rows; // empty: the whole sequence
@property (nonatomic, readonly) BOOL layout;               // may also change the layout
@property (nonatomic, readonly) BOOL forLayoutOnly;        // asked with no sequence open: only the layout
@property (nonatomic, readonly) NSString* callerDescription; // "The computer at 192.168.1.20"
@end

// An automation command changed the sequence (one core undo step), or touched
// it and rolled back (no step left: refresh what is shown, register nothing).
@interface XLAutomationEdit : NSObject
@property (nonatomic, readonly) NSString* label; // the undo step's name
@property (nonatomic, readonly) BOOL stepKept;   // the core undo stack gained a step
@property (nonatomic, readonly) BOOL rowsChanged; // rows added, removed, renamed or reordered
@end

typedef NS_ENUM(NSInteger, XLAutomationEvent) {
    XLAutomationEventPrompt,          // payload: XLAutomationRequest
    XLAutomationEventEditApplied,     // payload: XLAutomationEdit
    XLAutomationEventSessionsChanged, // payload: nil
    XLAutomationEventStateChanged,    // payload: nil (listening / statusText changed)
    XLAutomationEventLayoutApplied    // payload: XLAutomationLayoutChange (an automation layout edit or save; refresh the layout UI)
};

// What an automation layout edit removed or renamed (models, groups, view
// objects), so the layout editor's selection can follow.
@interface XLAutomationLayoutChange : NSObject
@property (nonatomic, readonly) NSArray<NSString*>* removed;
@property (nonatomic, readonly) NSArray<NSArray<NSString*>*>* renamed; // pairs of old, new
@end

// One step an automation client made to the open sequence.
@interface XLAutomationAgentStep : NSObject
@property (nonatomic, readonly) NSString* label;
@property (nonatomic, readonly) BOOL undone;
@end

// An automation client with an edit session ("Claude is editing"): who, its
// colour, what it says it is working on and what it has done.
@interface XLAutomationAgent : NSObject
@property (nonatomic, readonly) NSString* token;
@property (nonatomic, readonly) NSString* client;
@property (nonatomic, readonly) NSString* purpose;
@property (nonatomic, readonly) uint32_t colorRGB; // 0xRRGGBB
@property (nonatomic, readonly) BOOL live;          // its edit session is still active
@property (nonatomic, readonly) NSString* message;  // what it says it is doing; may be empty
@property (nonatomic, readonly) NSArray<NSString*>* focusRows;
@property (nonatomic, readonly) NSInteger focusStartMS; // -1: unknown
@property (nonatomic, readonly) NSInteger focusEndMS;
@property (nonatomic, readonly) NSArray<XLAutomationAgentStep*>* steps; // oldest first
@end

// One automation client as the agent bar shows it: all of its edit sessions
// that aren't closed (an assistant may ask for a new one for each task).
@interface XLAutomationAgentClient : NSObject
@property (nonatomic, readonly) NSString* client;
@property (nonatomic, readonly) uint32_t colorRGB; // 0xRRGGBB
@property (nonatomic, readonly) BOOL live;          // one of its sessions is still active
@property (nonatomic, readonly) NSString* message;  // what its newest session says it is doing; may be empty
@property (nonatomic, readonly) NSArray<XLAutomationAgentStep*>* steps; // oldest first
@end

@interface XLAutomationServer : NSObject

- (instancetype)initWithDocument:(XLSequenceDocument*)document;
- (instancetype)init NS_UNAVAILABLE;

// Main thread.
@property (nonatomic, copy, nullable) void (^eventHandler)(XLAutomationEvent event, id _Nullable payload);
// The automation "undo" / "redo" commands: undo or redo the app's last step;
// YES when something was undone / redone.
@property (nonatomic, copy, nullable) BOOL (^undoRedoHandler)(BOOL redo);
// Why the app can't take commands now (a save or import in progress), or nil.
@property (nonatomic, copy, nullable) NSString* _Nullable (^busyHandler)(void);
// Called on the main thread just before each request runs (the selection's
// indices are still valid then).
@property (nonatomic, copy, nullable) void (^willHandleHandler)(void);
// saveSequence (path nil: under the current name), renderAll (started in the
// background) and lightsOn / lightsOff, done the way the app's own controls
// do them. Each returns nil when it worked, else why it didn't. writeFseq NO saves
// only the sequence file.
@property (nonatomic, copy, nullable) NSString* _Nullable (^saveHandler)(NSString* _Nullable path, BOOL writeFseq);
@property (nonatomic, copy, nullable) NSString* _Nullable (^renderHandler)(void);
@property (nonatomic, copy, nullable) NSString* _Nullable (^lightsHandler)(BOOL on);

// AutomationApproval: 0 Auto, 1 Always, 2 Never.
@property (nonatomic) NSInteger approvalMode;
// Joined to a collaboration session as a client (structural edits are refused).
@property (nonatomic) BOOL collabClient;

// port: 1 = A (49913), 2 = B (49914). allowNetwork NO listens on 127.0.0.1.
- (void)startOnPort:(NSInteger)port allowNetwork:(BOOL)allowNetwork;
- (void)stop;
@property (nonatomic, readonly) BOOL listening;
@property (nonatomic, readonly) NSString* statusText;

// The oldest request still waiting for the user.
- (nullable XLAutomationRequest*)nextPendingRequest;
- (BOOL)isRequestPending:(NSString*)requestId;
// The user's answer; NO when the request had already ended.
- (BOOL)answerRequest:(NSString*)requestId allow:(BOOL)allow;
- (void)endAllSessions;
// The sequence closed: its edit sessions end.
- (void)sequenceClosed;
// Who may edit now (session clients and allowed callers).
- (NSArray<NSString*>*)activeClients;
// The agents with a session or steps on the open sequence.
- (NSArray<XLAutomationAgent*>*)agents;
// Main thread; called whenever an agent, its steps or its focus changes.
@property (nonatomic, copy, nullable) void (^agentsChangedHandler)(void);
// The agent bar's rows, one per client.
- (NSArray<XLAutomationAgentClient*>*)agentClients;
// Takes back the client's newest `count` steps across its sessions (0: all of
// them). YES when at least one was undone; `message` says what happened or why
// it stopped.
- (BOOL)undoAgentClientSteps:(NSString*)client count:(NSInteger)count message:(NSString* _Nullable* _Nullable)message
    NS_SWIFT_NAME(undoAgentClientSteps(client:count:message:));
// Ends the client's edit sessions; its record stays.
- (void)stopAgentClient:(NSString*)client;
// Takes a client with no live session off the list; its changes stay.
- (void)closeAgentClient:(NSString*)client;
// This device's network addresses (IPv4, without loopback or link-local),
// for telling a client where to connect.
+ (NSArray<NSString*>*)localAddresses;

@end

NS_ASSUME_NONNULL_END
