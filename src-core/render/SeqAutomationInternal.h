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

// Helpers shared by the SeqAutomation*.cpp command modules and their tests.
// Not for use elsewhere.

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "SeqAutomation.h"
#include "SequenceCommands.h"
#include "SequenceIds.h"

#include <pugixml.hpp>

class Effect;
class EffectLayer;
class Element;
class StrandElement;
class NodeLayer;
class SequenceElements;
class CommandExecutor;
class Model;
class OutputModelManager;

namespace SeqAuto {

// ---- results -------------------------------------------------------------
SeqAutomationResult Ok(nlohmann::json body = nlohmann::json::object());
SeqAutomationResult Error(int code, const std::string& msg);
inline SeqAutomationResult BadArgs(const std::string& msg) { return Error(400, msg); }
inline SeqAutomationResult NotFound(const std::string& msg) { return Error(404, msg); }
inline SeqAutomationResult Refused(const std::string& msg) { return Error(409, msg); }

// ---- argument readers ----------------------------------------------------
// Numbers may arrive as JSON numbers or numeric strings (path-style REST sends
// only strings). A present but unparsable value is an error, reported through
// `err` (set to a message) with the default returned.
std::optional<long long> GetInt(const nlohmann::json& args, const char* key, std::string& err);
std::optional<bool> GetBool(const nlohmann::json& args, const char* key, std::string& err);
std::optional<std::string> GetString(const nlohmann::json& args, const char* key, std::string& err);
long long IntOr(const nlohmann::json& args, const char* key, long long def, std::string& err);
// A relative path that stays inside the show folder: no leading / or \,
// drive letter, or ".." part. Callers that may not use file paths
// (CallerMayUseFiles) are held to these, so they can't point xLights at
// arbitrary files to write, or to read back through a picture.
bool PathStaysInShow(const std::string& path);
// A path that stays in the show (above) and names embedded media or a file
// that exists under the show folder or a media folder. What callers that may
// not use file paths are held to for files xLights will read.
bool FileInShow(ISeqAutomationHost& host, const std::string& path);
// The first file setting (a FILEPICKER or Filename key) in `settings` (an
// object of strings, or a native settings string) that isn't FileInShow, or "".
std::string FileSettingOutsideShow(ISeqAutomationHost& host, const nlohmann::json& settings);

// An integer, or a string holding one, that fits an int.
bool JsonToInt(const nlohmann::json& v, int& out);
bool BoolOr(const nlohmann::json& args, const char* key, bool def, std::string& err);
std::string StringOr(const nlohmann::json& args, const char* key, const std::string& def, std::string& err);
// A list of strings: a JSON array of strings, or a single string.
std::optional<std::vector<std::string>> GetStringList(const nlohmann::json& args, const char* key, std::string& err);

// ---- identity -------------------------------------------------------------
std::string UidString(SeqObjectId uid);
// A uid given as a decimal string or a non-negative integer.
std::optional<SeqObjectId> ParseUid(const nlohmann::json& v);

// ---- sequence lookups ----------------------------------------------------
SequenceElements& Seq(ISeqAutomationHost& host);
CommandExecutor& Exec(ISeqAutomationHost& host);
int FrameMS(ISeqAutomationHost& host);
// Round to the nearest frame boundary (no-op if the frame time is unknown).
int SnapMS(ISeqAutomationHost& host, long long ms);

// Model, submodel ("Model/Sub"), strand ("Model/Strand 2") or timing row by
// its full name.
Element* FindRow(ISeqAutomationHost& host, const std::string& fullName);

enum class RowKind { Model, Group, SubModel, Strand, Timing, Node };
const char* RowKindName(RowKind k);
RowKind KindOf(ISeqAutomationHost& host, const Element* row);

// Node rows: the per-node layers a strand row expands into. The address is the
// strand's full name plus "/Node N" (N counts from 1, as the sequencer's row
// heading shows for an unnamed node), e.g. "Model/Strand 1/Node 3". A node the
// model gave a name is also found by that name when it is unique in the strand.
struct NodeRow {
    StrandElement* strand = nullptr;
    int node = -1; // 0-based
    NodeLayer* layer = nullptr;
    explicit operator bool() const { return layer != nullptr; }
};
std::string NodeRowName(const StrandElement* strand, int node);
// Resolves a node row address; empty when `fullName` isn't one.
NodeRow FindNodeRow(ISeqAutomationHost& host, const std::string& fullName);
// True when `fullName` has the shape of a node row address ("<row>/Node N"), found or not.
bool LooksLikeNodeRow(const std::string& fullName);

// Every addressable row in display (master view) order: each model followed by
// its submodel / strand rows when includeSubRows, timing tracks where they sit.
std::vector<Element*> AllRows(ISeqAutomationHost& host, bool includeSubRows, bool includeTiming);

struct EffectRef {
    Element* row = nullptr;
    EffectLayer* layer = nullptr;
    int layerIndex = -1;
    Effect* effect = nullptr;
    // On a node row `row` is the strand, `layer` its node layer, `node` the
    // 0-based node and `layerIndex` 0; -1 everywhere else.
    int node = -1;
    explicit operator bool() const { return effect != nullptr; }
};
// The row an effect lives on as the row commands name it (a node row's address
// for node layers, otherwise the element's full name).
std::string RowNameOf(const EffectRef& ref);
// Finds an effect (or timing mark) anywhere in the sequence by its uid.
EffectRef FindEffect(ISeqAutomationHost& host, SeqObjectId uid);
// The row / layer an effect lives in.
EffectRef RefOf(Effect* effect);

// ---- JSON views ------------------------------------------------------------
struct EffectJsonOptions {
    bool settings = false;
    bool palette = false;
    bool colors = false;
};
// {"uid","row","layer","name","start","end","locked","renderDisabled","selected"}
// plus settings / palette / colors objects as requested.
nlohmann::json EffectToJson(const EffectRef& ref, const EffectJsonOptions& opts = {});
// {"uid","label","start","end"}
nlohmann::json MarkToJson(const Effect* mark);
// The enabled palette colours in order, "#RRGGBB" (a colour curve gives its first colour).
std::vector<std::string> PaletteColors(const Effect* effect);
// Reads "include":["settings","palette","colors"] into options.
EffectJsonOptions IncludeOptions(const nlohmann::json& args, const EffectJsonOptions& def);

// ---- settings / palette arguments ---------------------------------------
// `v` is a JSON object (key -> string|number|bool|null; null removes the key)
// or xLights' native "k=v,k2=v2" string. With replace, the result is the
// complete new map. Returns std::nullopt and sets err when malformed.
std::optional<SettingsChange> ToSettingsChange(const nlohmann::json& v, bool replace, std::string& err);
// The native settings-string form of a JSON object or native string (for
// CommandExecutor::AddEffect).
// A JSON string, number or boolean as attribute / setting text (booleans as
// "1" / "0"); nullopt for anything else.
std::optional<std::string> ScalarToString(const nlohmann::json& v);
std::optional<std::string> ToNativeSettings(const nlohmann::json& v, std::string& err);

// ---- edits ----------------------------------------------------------------
// Runs `body` inside one ScopedCommandBatch labeled `label`. If `body` returns
// an error after it recorded anything, that step is undone (and its redo entry
// dropped) so the command leaves no trace. On success adds "undo":label to the
// result and calls host.AfterEdit(rowsChanged).
// Undoes the step an edit just recorded and clears redo. When the undo
// fails, `r` becomes a 500 saying the sequence may be partly changed.
bool RollBackLastStep(ISeqAutomationHost& host, bool rowsChanged, SeqAutomationResult& r);
SeqAutomationResult RunEdit(ISeqAutomationHost& host, const std::string& label, bool rowsChanged,
                            const std::function<SeqAutomationResult()>& body);
// The "label" argument, or `def`.
std::string LabelOr(const nlohmann::json& args, const std::string& def);

// Nothing is rendering or waiting to; `dirty` gets the rows still waiting.
bool RenderIdle(ISeqAutomationHost& host, std::vector<std::string>* dirty = nullptr);
// What "rendered" says in a reply: idle, and the frames are of the layout as it is.
bool FramesAreCurrent(ISeqAutomationHost& host);
// Adds "incomplete" and "skippedRows" to a reply about a finished render and
// returns whether it is incomplete. SeqAutomationRender.cpp.
bool AddRenderCompleteness(ISeqAutomationHost& host, nlohmann::json& body);

// Whether the caller may read or write arbitrary paths on this computer: a
// program on this computer (or in-process), or approval switched off.
bool CallerMayUseFiles(ISeqAutomationHost& host);

// ---- registration -----------------------------------------------------------
// Each module appends its commands. Implemented in its own SeqAutomation<Module>.cpp.
void RegisterCoreCommands(std::vector<SeqAutomationCommand>& out);   // SeqAutomation.cpp (phase 5)
void RegisterTimingCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationTiming.cpp
void RegisterBatchCommands(std::vector<SeqAutomationCommand>& out);  // SeqAutomationBatch.cpp
void RegisterLayerCommands(std::vector<SeqAutomationCommand>& out);  // SeqAutomationLayers.cpp
void RegisterQueryCommands(std::vector<SeqAutomationCommand>& out);  // SeqAutomationQuery.cpp
void RegisterConsentCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationConsentCommands.cpp
void RegisterRenderCommands(std::vector<SeqAutomationCommand>& out);  // SeqAutomationRender.cpp
void RegisterSongStructureCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationSongStructure.cpp
void RegisterMediaCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationMedia.cpp
void RegisterRowsCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationRows.cpp
void RegisterCopyCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationCopy.cpp
void RegisterMiscCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationMisc.cpp
void RegisterImportCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationImport.cpp
void RegisterLayoutCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationLayout.cpp
void RegisterLayoutLocationCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationLayoutLocation.cpp
void RegisterLayoutModelsCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationLayoutModels.cpp
void RegisterLayoutObjectsCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationLayoutObjects.cpp
void RegisterLayoutWiringCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationLayoutWiring.cpp
void RegisterLayoutControllersCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationLayoutControllers.cpp
void RegisterLayoutSubModelsCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationLayoutSubModels.cpp
void RegisterEffectMetaCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationEffectMeta.cpp
void RegisterSpliceCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationSplice.cpp
void RegisterAudioCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationAudio.cpp
void RegisterAppCommands(std::vector<SeqAutomationCommand>& out);   // SeqAutomationApp.cpp
void RegisterCheckCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationCheck.cpp
void RegisterAgentCommands(std::vector<SeqAutomationCommand>& out); // SeqAutomationAgentCommands.cpp
// The session token of the agent whose command is running (empty: none).
const std::string& CurrentAgentToken();
// Audio analysis cache (SeqAutomationAudio.cpp): how many whole-track analysis
// passes have run, and emptying the cache. For tests.
int AudioAnalysisRuns();
void ClearAudioAnalysisCache();

// ---- layout edits (SeqAutomationLayout.cpp) ----
// A record of xlights_rgbeffects.xml an automation command can address.
enum class LayoutKind { Model, Group, Object };
const char* LayoutKindName(LayoutKind k);
// "model" | "group" | "object" (case-insensitive); nullopt otherwise.
std::optional<LayoutKind> ParseLayoutKind(const std::string& s);
// The section of `root` that holds records of `kind`, created when missing.
pugi::xml_node LayoutSection(pugi::xml_node root, LayoutKind kind);
// The record named `name` (a model, group or view object; only `*kind` when
// given). Sets `found` to its kind.
pugi::xml_node FindLayoutRecord(pugi::xml_node root, const std::string& name, const std::optional<LayoutKind>& kind, LayoutKind& found);
// Model, group and view object names (SeqAutomationLayoutModels.cpp): false,
// with the reason in `why`, for an empty name or one the layout editors would
// change.
bool ValidLayoutName(const std::string& name, std::string& why);
// Builds a model or group from a record without adding it (nullptr when the
// record doesn't make one). The caller deletes it.
Model* ScratchModel(ISeqAutomationHost& host, pugi::xml_node record);

// Making and changing a model queues work in the app (reload the lists, mark
// the layout unsaved) even for one that never joins the layout. While this
// exists none is queued.
class NoAppWork {
public:
    explicit NoAppWork(ISeqAutomationHost& host);
    ~NoAppWork();
    NoAppWork(const NoAppWork&) = delete;
    NoAppWork& operator=(const NoAppWork&) = delete;

private:
    OutputModelManager& _work;
    bool _was;
};

// Writes the named submodels of `model`, as they are now, into its record:
// those already there keep everything but their lines, others are added.
void WriteSubModels(pugi::xml_node record, Model& model, const std::vector<std::string>& names);

// Checks one attribute a caller sets on a layout record before it is written:
// file-valued attributes must stay in the show for callers that may not use
// other files (403), spacings can't be below 1, and counts and group grid
// sizes stay within what the editors allow (400). Returns code 0 when fine.
SeqAutomationResult CheckLayoutAttribute(ISeqAutomationHost& host, LayoutKind kind, const std::string& key, const std::string& value);
// Whether `key` is one CheckLayoutRecordSize looks at.
bool IsModelSizeAttribute(const std::string& key);
// Whether `key` is a view-object size CheckLayoutRecordSize looks at.
bool IsObjectSizeAttribute(const std::string& key);
// Refuses (400) a model record whose counts would make more nodes than the
// editors allow; run before the record is built. Returns code 0 when fine.
SeqAutomationResult CheckLayoutRecordSize(pugi::xml_node rec);

// Runs one layout command: serializes memory's layout, lets `body` edit the
// rgbeffects document (its root element) and, when it succeeded and changed
// any record, applies the result (ISeqAutomationHost::ApplyLayout) and pushes
// one layout undo step labelled `label`. A failing body changes nothing. The
// reply gets "undo" (with "undoHow": it is the layout's undo, not the undo
// command's) and "changed" (the records touched).
//
// `settle`, when given, runs after the edit reached memory: it may bring
// values that follow from the edit up to date in memory (start channels the
// controller ports decide) and sets `settled` to the layout files as they now
// are, returning true. When those differ from what was applied they are
// applied too, and the undo step goes to them.
using LayoutSettle = std::function<bool(const Collab::LayoutFiles& applied, Collab::LayoutFiles& settled)>;
// A LayoutSettle for edits that touch models: works out the start channels
// controller ports decide (ModelManager::ReworkStartChannel, as the app does
// after a wiring or size change in its editors) and writes them, the chains
// and the resized controllers back. SeqAutomationLayoutWiring.cpp.
bool SettleControllerStarts(ISeqAutomationHost& host, const Collab::LayoutFiles& applied, Collab::LayoutFiles& settled);
SeqAutomationResult RunLayoutEdit(ISeqAutomationHost& host, const std::string& label,
                                  const std::function<SeqAutomationResult(pugi::xml_node root)>& body, const LayoutSettle& settle = {});
// RunLayoutEdit for a body that also edits the controllers: `networks` is the
// networks file's text, which it may replace.
SeqAutomationResult RunShowEdit(ISeqAutomationHost& host, const std::string& label,
                                const std::function<SeqAutomationResult(pugi::xml_node root, std::string& networks)>& body, const LayoutSettle& settle = {});
// One thing a layout command sets (a submodel, a face, a group...): its
// arguments checked, and the edit they ask for.
struct LayoutItemEdit {
    std::string name;       // of what it sets, which only one item of a call may set
    std::string label;      // of the undo step when it is the only one
    std::string checkModel; // the model that must still build afterwards, "" for none
    std::function<SeqAutomationResult(pugi::xml_node root)> edit;
};
// Refuses arguments beside the array `key` that belong in its items, where
// they would do nothing; code 0 when there are none. `modelBeside`: 'model' may
// be given once for all items.
SeqAutomationResult CheckBesideArray(const nlohmann::json& args, const char* key, bool modelBeside);
// Runs a command that sets one thing from its arguments, or several from the
// array `key`, whose items take the same arguments. All of them are one undo
// step, or none is made. The reply for several has the replies of the items
// under `key`.
SeqAutomationResult RunLayoutItems(ISeqAutomationHost& host, const nlohmann::json& args, const char* key, const std::string& manyLabel, bool modelBeside,
                                   const std::function<SeqAutomationResult(const nlohmann::json& item, LayoutItemEdit& out)>& prepare);
// Applies one setModelLocation change ({center, rotation, ...}, the same
// fields and meaning) to a model or view object record. "" on success, else
// why not (the record may be partly written then; callers fail the edit).
// SeqAutomationLayoutLocation.cpp.
std::string SetRecordLocation(ISeqAutomationHost& host, pugi::xml_node rec, LayoutKind kind, const nlohmann::json& change, bool& changed);
// Rewrites a location change that carries "units" ("ft" | "in" | "m" | "cm")
// into world units, using the layout's ruler (`root` is the rgbeffects root
// element): center, size, start, end and points are scaled and "units" is
// removed. A change without "units" is left alone. Code 0 when fine; 409 when
// the layout has no usable ruler, 400 for an unknown unit or a scale.
// SeqAutomationLayoutLocation.cpp.
SeqAutomationResult ConvertLocationUnits(pugi::xml_node root, nlohmann::json& change);

// Clears [startMS, endMS) on one layer with clearTimeRange semantics, through
// the executor (call inside RunEdit). mode: "trim" | "overlapping" | "inside".
// Implemented in SeqAutomationLayers.cpp; also used by editEffects
// onOverlap:"trim".
struct ClearStats {
    int deleted = 0;
    int trimmed = 0;
    int split = 0;
    std::vector<SeqObjectId> skippedLocked;
    std::vector<SeqObjectId> created;
};
bool ClearLayerWindow(ISeqAutomationHost& host, EffectLayer* layer, int startMS, int endMS,
                      const std::string& mode, bool includeLocked, ClearStats& stats, std::string& err);

} // namespace SeqAuto
